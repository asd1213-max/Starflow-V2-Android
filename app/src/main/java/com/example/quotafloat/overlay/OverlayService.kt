package com.example.quotafloat.overlay

import android.app.AlertDialog
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.graphics.PixelFormat
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.provider.Settings
import android.util.Log
import android.view.Gravity
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.widget.ImageView
import android.widget.Toast
import com.example.quotafloat.MainActivity
import com.example.quotafloat.QuotaApp
import com.example.quotafloat.R
import com.example.quotafloat.bridge.NativeBridge
import com.example.quotafloat.bridge.NativeEventDto
import com.example.quotafloat.data.QuotaAlerts
import com.example.quotafloat.data.model.AppSettings
import com.example.quotafloat.di.AppContainer
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.collect
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.json.Json
import kotlin.math.hypot

// 悬浮窗前台服务：BALL 悬浮球（零渲染）/ 全屏横屏星流面板；状态机集中管理切换。
class OverlayService : Service(), OverlayStateMachine.Listener {
    private val handler = Handler(Looper.getMainLooper())
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val json = Json {
        ignoreUnknownKeys = true
        isLenient = true
    }
    private val container: AppContainer
        get() = (application as QuotaApp).container

    private lateinit var windowManager: WindowManager
    private lateinit var stateMachine: OverlayStateMachine
    private var ballView: ImageView? = null
    private var ballParams: WindowManager.LayoutParams? = null
    private var panelView: OverlayPanelView? = null
    private var panelParams: WindowManager.LayoutParams? = null
    private var renderThread: OverlayRenderThread? = null
    private var latestSettings: AppSettings? = null
    private var active = false
    private var screenW = 0
    private var screenH = 0
    private var ballSize = 0
    private var touchSlop = 0
    private var positionLocked = false
    private var hiddenByMenu = false
    private var longPressed = false
    private var moved = false
    private var downRawX = 0f
    private var downRawY = 0f
    private var startX = 0
    private var startY = 0
    private var pendingAction: (() -> Unit)? = null
    private var collapseFallback: Runnable? = null
    private var consecutiveFailures = 0

    private val longPressRunnable = Runnable {
        longPressed = true
        showQuickMenu()
    }
    private val hideRunnable = Runnable {
        hiddenByMenu = false
        ballView?.visibility = View.VISIBLE
    }
    private val pollRunnable = object : Runnable {
        override fun run() {
            if (!active) return
            pollEvents()
            handler.postDelayed(this, 100L)
        }
    }
    private val screenReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            if (intent.action == Intent.ACTION_SCREEN_OFF && stateMachine.state != OverlayState.BALL) {
                // 锁屏立即收起并释放渲染线程，避免锁屏后残留/耗电
                stateMachine.forceBall()
                removePanel()
                addBall()
            }
        }
    }

    override fun onCreate() {
        super.onCreate()
        windowManager = getSystemService(Context.WINDOW_SERVICE) as WindowManager
        updateScreenMetrics()
        ballSize = dp(56)
        touchSlop = dp(6)
        createChannel()
        stateMachine = OverlayStateMachine(this)
        if (!Settings.canDrawOverlays(this)) {
            stopSelf()
            return
        }
        addBall()
        isRunning = true
        active = true
        registerScreenReceiver()
        handler.post(pollRunnable)
        scope.launch {
            container.settingsRepository.settings.collect { settings ->
                latestSettings = settings
                applySettings(settings)
            }
        }
        scope.launch {
            try {
                container.uiStatePublisher.publish()
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "publish state failed", e)
            }
        }
        startPeriodicRefresh()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        startForeground(NOTIF_ID, buildNotification())
        when (intent?.action) {
            ACTION_STOP -> {
                stopSelf()
                return START_NOT_STICKY
            }
            ACTION_RESTORE -> {
                if (Settings.canDrawOverlays(this) && stateMachine.state == OverlayState.BALL) {
                    addBall()
                }
                return START_STICKY
            }
        }
        if (!Settings.canDrawOverlays(this)) {
            stopSelf()
            return START_NOT_STICKY
        }
        return START_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        updateScreenMetrics()
        if (stateMachine.state == OverlayState.BALL) {
            val view = ballView
            val params = ballParams
            if (view != null && params != null) {
                params.x = params.x.coerceIn(0, (screenW - ballSize).coerceAtLeast(0))
                params.y = params.y.coerceIn(0, (screenH - ballSize).coerceAtLeast(0))
                try {
                    windowManager.updateViewLayout(view, params)
                } catch (_: Throwable) {
                }
                saveBallPosition()
            }
        } else {
            panelView?.let { applyImmersive(it) }
        }
    }

    override fun onDestroy() {
        active = false
        handler.removeCallbacks(pollRunnable)
        handler.removeCallbacks(longPressRunnable)
        handler.removeCallbacks(hideRunnable)
        collapseFallback?.let { handler.removeCallbacks(it) }
        collapseFallback = null
        unregisterScreenReceiver()
        stateMachine.destroy()
        removePanel()
        removeBall()
        scope.cancel()
        isRunning = false
        super.onDestroy()
    }

    // ---- 状态机回调 ----
    override fun onExpandStart() {
        showFullscreenPanel()
    }

    override fun onCollapseStart() {
        if (panelView == null) {
            handler.post { stateMachine.onFoldAnimationDone() }
            return
        }
        collapseFallback?.let { handler.removeCallbacks(it) }
        val fallback = Runnable {
            if (stateMachine.state == OverlayState.COLLAPSING) stateMachine.onFoldAnimationDone()
        }
        collapseFallback = fallback
        handler.postDelayed(fallback, 900L)
        val thread = renderThread
        if (thread != null) {
            thread.requestCollapse { stateMachine.onFoldAnimationDone() }
        } else {
            handler.postDelayed({ stateMachine.onFolderDoneSafe() }, 150L)
        }
    }

    override fun onCollapseEnd() {
        collapseFallback?.let { handler.removeCallbacks(it) }
        collapseFallback = null
        removePanel()
        addBall()
        val action = pendingAction
        pendingAction = null
        action?.invoke()
    }

    private fun OverlayStateMachine.onFolderDoneSafe() {
        if (state == OverlayState.COLLAPSING) onFoldAnimationDone()
    }

    // ---- 悬浮球 ----
    private fun addBall() {
        if (ballView != null || !Settings.canDrawOverlays(this)) return
        val prefs = getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        positionLocked = prefs.getBoolean("locked", false)
        val view = ImageView(this).apply {
            setImageResource(R.drawable.ic_starflow)
            scaleType = ImageView.ScaleType.CENTER_INSIDE
            background = GradientDrawable().apply {
                shape = GradientDrawable.OVAL
                setColor(0xCC12224A.toInt())
                setStroke(dp(1.5f).coerceAtLeast(1), 0xFFD9AC63.toInt())
            }
            setPadding(dp(9), dp(9), dp(9), dp(9))
            contentDescription = "星额浮窗"
        }
        val savedX = prefs.getInt("ball_x", Int.MIN_VALUE)
        val savedY = prefs.getInt("ball_y", Int.MIN_VALUE)
        val params = WindowManager.LayoutParams(
            ballSize,
            ballSize,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT,
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = if (savedX == Int.MIN_VALUE) (screenW - ballSize - dp(12)).coerceAtLeast(0)
            else savedX.coerceIn(0, (screenW - ballSize).coerceAtLeast(0))
            y = if (savedY == Int.MIN_VALUE) screenH / 3
            else savedY.coerceIn(0, (screenH - ballSize).coerceAtLeast(0))
        }
        view.setOnTouchListener { _, event -> handleBallTouch(event, view, params) }
        try {
            windowManager.addView(view, params)
        } catch (e: Throwable) {
            Log.w(TAG, "add floating ball failed", e)
            stopSelf()
            return
        }
        ballView = view
        ballParams = params
    }

    private fun removeBall() {
        saveBallPosition()
        val view = ballView ?: return
        ballView = null
        ballParams = null
        try {
            windowManager.removeView(view)
        } catch (_: Throwable) {
        }
    }

    private fun saveBallPosition() {
        val params = ballParams ?: return
        getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
            .putInt("ball_x", params.x)
            .putInt("ball_y", params.y)
            .putBoolean("locked", positionLocked)
            .apply()
    }

    private fun handleBallTouch(event: MotionEvent, view: View, params: WindowManager.LayoutParams): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                if (hiddenByMenu) return false
                downRawX = event.rawX
                downRawY = event.rawY
                startX = params.x
                startY = params.y
                moved = false
                longPressed = false
                handler.postDelayed(longPressRunnable, 550L)
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                val dx = event.rawX - downRawX
                val dy = event.rawY - downRawY
                if (!moved && hypot(dx.toDouble(), dy.toDouble()) > touchSlop) {
                    moved = true
                    handler.removeCallbacks(longPressRunnable)
                }
                if (moved && !positionLocked) {
                    params.x = (startX + dx).toInt().coerceIn(0, (screenW - ballSize).coerceAtLeast(0))
                    params.y = (startY + dy).toInt().coerceIn(0, (screenH - ballSize).coerceAtLeast(0))
                    try {
                        windowManager.updateViewLayout(view, params)
                    } catch (_: Throwable) {
                    }
                }
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                handler.removeCallbacks(longPressRunnable)
                if (longPressed) return true
                if (moved) {
                    if (!positionLocked) {
                        params.x = if (params.x + ballSize / 2 < screenW / 2) 0 else (screenW - ballSize).coerceAtLeast(0)
                        try {
                            windowManager.updateViewLayout(view, params)
                        } catch (_: Throwable) {
                        }
                    }
                    saveBallPosition()
                } else if (event.actionMasked == MotionEvent.ACTION_UP) {
                    stateMachine.onBallClicked()
                }
                return true
            }
        }
        return false
    }

    private fun showQuickMenu() {
        val options = arrayOf(
            if (positionLocked) "解锁位置" else "锁定位置",
            "隐藏 10 分钟",
            "关闭浮窗",
        )
        val dialog = AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert)
            .setTitle("悬浮球")
            .setItems(options) { _, which ->
                when (which) {
                    0 -> {
                        positionLocked = !positionLocked
                        saveBallPosition()
                        Toast.makeText(this, if (positionLocked) "位置已锁定" else "位置已解锁", Toast.LENGTH_SHORT).show()
                    }
                    1 -> {
                        stateMachine.forceBall()
                        removePanel()
                        ballView?.visibility = View.GONE
                        hiddenByMenu = true
                        handler.removeCallbacks(hideRunnable)
                        handler.postDelayed(hideRunnable, 10 * 60 * 1000L)
                    }
                    2 -> stopSelf()
                }
            }
            .create()
        try {
            dialog.window?.setType(WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY)
            dialog.show()
        } catch (e: Throwable) {
            Log.w(TAG, "quick menu failed", e)
        }
    }

    // ---- 全屏横屏面板 ----
    private fun showFullscreenPanel() {
        if (panelView != null || !Settings.canDrawOverlays(this)) {
            if (panelView == null) {
                stateMachine.forceBall()
                addBall()
            }
            return
        }
        updateScreenMetrics()
        saveBallPosition()
        removeBall()
        val view = OverlayPanelView(this).apply {
            setZOrderOnTop(true)
            setBackgroundColor(0xFF071022.toInt())
            isFocusable = true
            isFocusableInTouchMode = true
            holder.setFormat(PixelFormat.OPAQUE)
            holder.addCallback(object : SurfaceHolder.Callback {
                override fun surfaceCreated(holder: SurfaceHolder) {
                    applyImmersive(this@apply)
                    startRenderThread(holder.surface)
                }

                override fun surfaceChanged(holder: SurfaceHolder, format: Int, w: Int, h: Int) {
                    renderThread?.resize(w, h)
                    applyImmersive(this@apply)
                }

                override fun surfaceDestroyed(holder: SurfaceHolder) {
                    stopRenderThread()
                }
            })
            onBackPressed = { stateMachine.requestCollapse() }
            setOnTouchListener { _, event -> handlePanelTouch(event) }
        }
        val settings = latestSettings
        val params = WindowManager.LayoutParams(
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN or WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.OPAQUE,
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = 0
            y = 0
            screenOrientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE
            if (Build.VERSION.SDK_INT >= 30) {
                layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
            } else if (Build.VERSION.SDK_INT >= 28) {
                layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
            }
            softInputMode = WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN
            alpha = (settings?.overlayOpacity ?: 1f).coerceIn(0.3f, 1f)
            if (settings?.preventScreenshot == true) {
                flags = flags or WindowManager.LayoutParams.FLAG_SECURE
            }
        }
        try {
            windowManager.addView(view, params)
        } catch (e: Throwable) {
            Log.w(TAG, "add fullscreen panel failed", e)
            stateMachine.forceBall()
            addBall()
            return
        }
        panelView = view
        panelParams = params
        view.requestFocus()
        view.post { applyImmersive(view) }
        view.postDelayed({ applyImmersive(view) }, 300L)
    }

    private fun removePanel() {
        collapseFallback?.let { handler.removeCallbacks(it) }
        collapseFallback = null
        val view = panelView
        panelView = null
        panelParams = null
        stopRenderThread()
        if (view != null) {
            try {
                windowManager.removeView(view)
            } catch (_: Throwable) {
            }
        }
    }

    private fun applyImmersive(view: View) {
        if (Build.VERSION.SDK_INT >= 30) {
            val controller = view.windowInsetsController
            controller?.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            controller?.hide(WindowInsets.Type.statusBars() or WindowInsets.Type.navigationBars())
        } else {
            @Suppress("DEPRECATION")
            view.systemUiVisibility = (
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                    View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                    View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                    View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                    View.SYSTEM_UI_FLAG_FULLSCREEN or
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                )
        }
    }

    private fun applySettings(settings: AppSettings) {
        val view = panelView ?: return
        val params = panelParams ?: return
        params.alpha = settings.overlayOpacity.coerceIn(0.3f, 1f)
        params.flags = if (settings.preventScreenshot) {
            params.flags or WindowManager.LayoutParams.FLAG_SECURE
        } else {
            params.flags and WindowManager.LayoutParams.FLAG_SECURE.inv()
        }
        view.alpha = settings.overlayOpacity.coerceIn(0.3f, 1f)
        try {
            windowManager.updateViewLayout(view, params)
        } catch (_: Throwable) {
        }
    }

    private fun startRenderThread(surface: android.view.Surface) {
        stopRenderThread()
        val thread = OverlayRenderThread(surface, applicationContext.assets)
        renderThread = thread
        thread.start()
    }

    private fun stopRenderThread() {
        val thread = renderThread ?: return
        renderThread = null
        thread.shutdown()
        try {
            thread.join(600)
        } catch (_: InterruptedException) {
        }
    }

    private fun handlePanelTouch(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_MOVE) {
            for (i in 0 until event.pointerCount) {
                renderThread?.touch(1, event.getX(i), event.getY(i), event.getPointerId(i))
            }
        } else {
            val index = event.actionIndex
            val action = when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> 0
                MotionEvent.ACTION_POINTER_DOWN -> 1
                MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> 2
                MotionEvent.ACTION_CANCEL -> 3
                else -> return true
            }
            renderThread?.touch(action, event.getX(index), event.getY(index), event.getPointerId(index))
        }
        return true
    }

    // ---- 事件消费 ----
    private fun pollEvents() {
        val raw = try {
            NativeBridge.nativePollEvents()
        } catch (e: Throwable) {
            return
        }
        if (raw.isBlank() || raw == "[]") return
        val events = try {
            json.decodeFromString(ListSerializer(NativeEventDto.serializer()), raw)
        } catch (e: Throwable) {
            return
        }
        for (event in events) {
            when (event.type) {
                "refresh_requested" -> scope.launch {
                    val ok = try {
                        container.uiStatePublisher.refresh(event.target.ifBlank { null })
                    } catch (e: CancellationException) {
                        throw e
                    } catch (e: Throwable) {
                        false
                    }
                    if (ok) consecutiveFailures = 0 else consecutiveFailures++
                    try {
                        QuotaAlerts.checkAndNotify(this@OverlayService, container, container.settingsRepository.settings.first())
                    } catch (_: Throwable) {
                    }
                }
                "account_selected" -> scope.launch {
                    container.uiStatePublisher.selectAccount(event.target)
                }
                "history_range_changed" -> scope.launch {
                    container.uiStatePublisher.setHistoryRange(event.value.toInt())
                }
                "open_console_requested" -> openConsole(event.target)
                "overlay_hide_requested" -> stateMachine.requestCollapse()
                "settings_changed" -> handleSettingsEvent(event.target, event.value)
                "account_add_requested" -> requestCollapseAndOpen {
                    openApp(add = true)
                }
                "account_manage_requested" -> requestCollapseAndOpen {
                    val editId = event.target.takeIf { it.isNotBlank() }
                    openApp(manage = editId == null, editId = editId)
                }
                else -> Unit
            }
        }
    }

    private fun handleSettingsEvent(target: String, value: Double) {
        scope.launch {
            when (target) {
                "refreshInterval" -> container.settingsRepository.setRefreshIntervalMinutes(value.toInt())
                "overlayOpacity" -> container.settingsRepository.setOverlayOpacity(value.toFloat())
                "bootAutoStart" -> container.settingsRepository.setBootAutoStart(value != 0.0)
                "preventScreenshot" -> container.settingsRepository.setPreventScreenshot(value != 0.0)
                "introAnimation" -> container.settingsRepository.setIntroAnimation(value != 0.0)
                "alertThreshold" -> container.settingsRepository.setAlertThresholdPercent(value.toFloat())
                "alertEnabled" -> container.settingsRepository.setAlertEnabled(value != 0.0)
            }
            try {
                container.uiStatePublisher.publish()
            } catch (_: Throwable) {
            }
        }
    }

    private fun requestCollapseAndOpen(action: () -> Unit) {
        if (stateMachine.state == OverlayState.BALL) {
            action()
            return
        }
        pendingAction = action
        if (!stateMachine.requestCollapse()) {
            pendingAction = null
        }
    }

    private fun openApp(manage: Boolean = false, add: Boolean = false, editId: String? = null) {
        val intent = Intent(this, MainActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP)
        if (manage) intent.putExtra("open_account_manager", true)
        if (add) intent.putExtra("add_account", true)
        if (editId != null) intent.putExtra("edit_account_id", editId)
        try {
            startActivity(intent)
        } catch (e: Throwable) {
            Log.w(TAG, "open app failed", e)
        }
    }

    private fun openConsole(url: String) {
        if (!url.startsWith("https://")) return
        try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        } catch (e: Throwable) {
            Log.w(TAG, "open console failed", e)
        }
    }

    // ---- 定期刷新（前台服务）+ 失败指数退避 ----
    private fun startPeriodicRefresh() {
        scope.launch {
            while (active) {
                delay(15_000L)
                val settings = latestSettings ?: continue
                val minutes = settings.refreshIntervalMinutes
                if (minutes <= 0) continue
                val baseMs = minutes * 60_000L
                val backoff = 1L shl consecutiveFailures.coerceAtMost(4)
                val intervalMs = (baseMs * backoff).coerceAtMost(60 * 60_000L)
                val accounts = container.accountRepository.listAccounts().filter { it.enabled }
                if (accounts.isEmpty()) continue
                val latest = accounts.mapNotNull { container.quotaRepository.latestFetchedAt(it.id) }.maxOrNull() ?: 0L
                if (System.currentTimeMillis() - latest < intervalMs) continue
                val ok = try {
                    container.uiStatePublisher.refresh(null)
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Throwable) {
                    false
                }
                if (ok) consecutiveFailures = 0 else consecutiveFailures++
                try {
                    QuotaAlerts.checkAndNotify(this@OverlayService, container, container.settingsRepository.settings.first())
                } catch (_: Throwable) {
                }
            }
        }
    }

    private fun updateScreenMetrics() {
        if (Build.VERSION.SDK_INT >= 30) {
            val bounds = windowManager.currentWindowMetrics.bounds
            screenW = bounds.width()
            screenH = bounds.height()
        } else {
            val dm = resources.displayMetrics
            screenW = dm.widthPixels
            screenH = dm.heightPixels
        }
    }

    private fun registerScreenReceiver() {
        val filter = IntentFilter(Intent.ACTION_SCREEN_OFF)
        if (Build.VERSION.SDK_INT >= 33) {
            registerReceiver(screenReceiver, filter, Context.RECEIVER_NOT_EXPORTED)
        } else {
            @Suppress("UnspecifiedRegisterReceiverFlag")
            registerReceiver(screenReceiver, filter)
        }
    }

    private fun unregisterScreenReceiver() {
        try {
            unregisterReceiver(screenReceiver)
        } catch (_: Throwable) {
        }
    }

    private fun createChannel() {
        val manager = getSystemService(NotificationManager::class.java)
        if (manager.getNotificationChannel(CHANNEL_ID) == null) {
            val channel = NotificationChannel(CHANNEL_ID, "额度悬浮窗", NotificationManager.IMPORTANCE_LOW)
            channel.description = "保持悬浮窗与额度刷新运行"
            manager.createNotificationChannel(channel)
        }
    }

    private fun buildNotification(): Notification {
        val openIntent = PendingIntent.getActivity(
            this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
        val restoreIntent = PendingIntent.getService(
            this, 2,
            Intent(this, OverlayService::class.java).setAction(ACTION_RESTORE),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
        val stopIntent = PendingIntent.getService(
            this, 1,
            Intent(this, OverlayService::class.java).setAction(ACTION_STOP),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
        return Notification.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_starflow)
            .setContentTitle("星额浮窗正在运行")
            .setContentText("点按打开应用，点悬浮球全屏展开")
            .setOngoing(true)
            .setContentIntent(openIntent)
            .addAction(
                Notification.Action.Builder(
                    android.R.drawable.ic_menu_close_clear_cancel,
                    "关闭悬浮窗",
                    stopIntent,
                ).build(),
            )
            .addAction(
                Notification.Action.Builder(
                    android.R.drawable.ic_menu_revert,
                    "恢复悬浮球",
                    restoreIntent,
                ).build(),
            )
            .build()
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()
    private fun dp(value: Float): Int = (value * resources.displayMetrics.density).toInt()

    companion object {
        const val ACTION_STOP = "com.example.quotafloat.overlay.STOP"
        const val ACTION_RESTORE = "com.example.quotafloat.overlay.RESTORE"
        private const val CHANNEL_ID = "quota_overlay"
        private const val NOTIF_ID = 1001
        private const val PREFS = "overlay_prefs"
        private const val TAG = "QuotaFloat"

        @Volatile
        var isRunning = false
    }
}
