package com.example.quotafloat.overlay

import android.app.AlertDialog
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.graphics.PixelFormat
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.provider.Settings
import android.util.Log
import android.view.Gravity
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowManager
import android.widget.ImageView
import android.widget.Toast
import com.example.quotafloat.MainActivity
import com.example.quotafloat.QuotaApp
import com.example.quotafloat.R
import com.example.quotafloat.bridge.NativeBridge
import com.example.quotafloat.bridge.NativeEventDto
import com.example.quotafloat.di.AppContainer
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.json.Json
import kotlin.math.hypot

// 悬浮窗前台服务：星章悬浮球（拖动/贴边/长按菜单）+ 展开的星流面板（SurfaceView + 独立 GL 线程）。
class OverlayService : Service() {
    private val handler = Handler(Looper.getMainLooper())
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val json = Json {
        ignoreUnknownKeys = true
        isLenient = true
    }
    private val container: AppContainer
        get() = (application as QuotaApp).container

    private lateinit var windowManager: WindowManager
    private var ballView: ImageView? = null
    private var ballParams: WindowManager.LayoutParams? = null
    private var panelView: SurfaceView? = null
    private var panelParams: WindowManager.LayoutParams? = null
    private var renderThread: OverlayRenderThread? = null
    private var panelVisible = false
    private var positionLocked = false
    private var hiddenByMenu = false
    private var active = false
    private var screenW = 0
    private var screenH = 0
    private var ballSize = 0
    private var touchSlop = 0
    private var longPressed = false
    private var moved = false
    private var downRawX = 0f
    private var downRawY = 0f
    private var startX = 0
    private var startY = 0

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

    override fun onCreate() {
        super.onCreate()
        windowManager = getSystemService(Context.WINDOW_SERVICE) as WindowManager
        val dm = resources.displayMetrics
        screenW = dm.widthPixels
        screenH = dm.heightPixels
        ballSize = dp(56)
        touchSlop = dp(6)
        createChannel()
        if (!Settings.canDrawOverlays(this)) {
            stopSelf()
            return
        }
        addBall()
        isRunning = true
        active = true
        handler.post(pollRunnable)
        scope.launch {
            try {
                container.uiStatePublisher.publish()
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "publish state failed", e)
            }
        }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        startForeground(NOTIF_ID, buildNotification())
        if (intent?.action == ACTION_STOP || !Settings.canDrawOverlays(this)) {
            stopSelf()
            return START_NOT_STICKY
        }
        return START_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onDestroy() {
        active = false
        handler.removeCallbacks(pollRunnable)
        handler.removeCallbacks(longPressRunnable)
        handler.removeCallbacks(hideRunnable)
        hidePanel()
        ballView?.let {
            try {
                windowManager.removeView(it)
            } catch (_: Throwable) {
            }
        }
        ballView = null
        scope.cancel()
        isRunning = false
        super.onDestroy()
    }

    private fun addBall() {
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
        val params = WindowManager.LayoutParams(
            ballSize,
            ballSize,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT,
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = (screenW - ballSize - dp(12)).coerceAtLeast(0)
            y = screenH / 3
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
                } else if (event.actionMasked == MotionEvent.ACTION_UP) {
                    togglePanel()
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
                        Toast.makeText(this, if (positionLocked) "位置已锁定" else "位置已解锁", Toast.LENGTH_SHORT).show()
                    }
                    1 -> {
                        hidePanel()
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

    private fun togglePanel() {
        if (panelVisible) hidePanel() else showPanel()
    }

    private fun showPanel() {
        if (panelVisible || !Settings.canDrawOverlays(this)) return
        val width = (screenW * 0.94f).toInt().coerceAtLeast(dp(300))
        val height = (width * 0.5f).toInt().coerceAtMost((screenH * 0.8f).toInt()).coerceAtLeast(dp(170))
        val view = SurfaceView(this).apply {
            setZOrderOnTop(true)
            setBackgroundColor(Color.TRANSPARENT)
            isClickable = true
            holder.setFormat(PixelFormat.TRANSLUCENT)
            holder.addCallback(object : SurfaceHolder.Callback {
                override fun surfaceCreated(holder: SurfaceHolder) {
                    startRenderThread(holder.surface)
                }

                override fun surfaceChanged(holder: SurfaceHolder, format: Int, w: Int, h: Int) {
                    renderThread?.resize(w, h)
                }

                override fun surfaceDestroyed(holder: SurfaceHolder) {
                    stopRenderThread()
                }
            })
            setOnTouchListener { _, event -> handlePanelTouch(event) }
        }
        val params = WindowManager.LayoutParams(
            width,
            height,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT,
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = ((screenW - width) / 2).coerceAtLeast(0)
            y = ((screenH - height) / 2).coerceAtLeast(0)
        }
        try {
            windowManager.addView(view, params)
        } catch (e: Throwable) {
            Log.w(TAG, "add overlay panel failed", e)
            return
        }
        panelView = view
        panelParams = params
        panelVisible = true
    }

    private fun hidePanel() {
        val view = panelView ?: return
        panelVisible = false
        panelView = null
        stopRenderThread()
        try {
            windowManager.removeView(view)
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
            // 多指时逐个上报，由原生层只接受主指针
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
                    container.uiStatePublisher.refresh(event.target.ifBlank { null })
                }
                "account_selected" -> scope.launch {
                    container.uiStatePublisher.selectAccount(event.target)
                }
                "history_range_changed" -> scope.launch {
                    container.uiStatePublisher.setHistoryRange(event.value.toInt())
                }
                "open_console_requested" -> openConsole(event.target)
                "overlay_hide_requested" -> hidePanel()
                "account_manage_requested" -> openApp()
                else -> Unit
            }
        }
    }

    private fun openApp() {
        try {
            startActivity(
                Intent(this, MainActivity::class.java)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP),
            )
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
        val stopIntent = PendingIntent.getService(
            this, 1,
            Intent(this, OverlayService::class.java).setAction(ACTION_STOP),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
        return Notification.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_starflow)
            .setContentTitle("星额浮窗正在运行")
            .setContentText("点按打开应用，点悬浮球展开面板")
            .setOngoing(true)
            .setContentIntent(openIntent)
            .addAction(
                Notification.Action.Builder(
                    android.R.drawable.ic_menu_close_clear_cancel,
                    "关闭悬浮窗",
                    stopIntent,
                ).build(),
            )
            .build()
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()
    private fun dp(value: Float): Int = (value * resources.displayMetrics.density).toInt()

    companion object {
        const val ACTION_STOP = "com.example.quotafloat.overlay.STOP"
        private const val CHANNEL_ID = "quota_overlay"
        private const val NOTIF_ID = 1001
        private const val TAG = "QuotaFloat"

        @Volatile
        var isRunning = false
    }
}
