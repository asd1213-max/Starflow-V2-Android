package com.example.quotafloat

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.util.Log
import android.view.LayoutInflater
import android.view.View
import android.view.WindowInsets
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import com.example.quotafloat.data.DashboardMath
import com.example.quotafloat.data.QuotaAlerts
import com.example.quotafloat.data.model.Account
import com.example.quotafloat.data.model.QuotaSnapshot
import com.example.quotafloat.di.AppContainer
import com.example.quotafloat.overlay.OverlayService
import com.example.quotafloat.ui.AccountDialogs
import com.example.quotafloat.ui.HistoryDialog
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.util.Locale

// 正常的中文安卓主界面（账号卡片列表/详情/历史/悬浮窗开关）；星流面板保留给悬浮窗使用。
class MainActivity : Activity() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val container: AppContainer
        get() = (application as QuotaApp).container
    private val statusColors = intArrayOf(
        0xFF5FE3C2.toInt(),
        0xFFFFB84D.toInt(),
        0xFFFF6B8A.toInt(),
        0xFF8A94A6.toInt(),
    )

    private lateinit var dialogs: AccountDialogs
    private lateinit var accountList: LinearLayout
    private lateinit var tvEmpty: TextView
    private lateinit var tvStatus: TextView
    private lateinit var btnRefresh: Button
    private lateinit var btnOverlay: Button
    private var refreshing = false

    private data class DashboardItem(
        val account: Account,
        val snapshot: QuotaSnapshot?,
        val error: String?,
        val status: Int,
    )

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        applySystemBarInsets()
        accountList = findViewById(R.id.accountList)
        tvEmpty = findViewById(R.id.tvEmpty)
        tvStatus = findViewById(R.id.tvStatus)
        btnRefresh = findViewById(R.id.btnRefresh)
        btnOverlay = findViewById(R.id.btnOverlay)
        dialogs = AccountDialogs(this, container) { onAccountsChanged() }
        btnRefresh.setOnClickListener { refresh(null) }
        findViewById<Button>(R.id.btnAdd).setOnClickListener { dialogs.showAddAccount() }
        findViewById<Button>(R.id.btnManage).setOnClickListener { dialogs.showAccountManager() }
        btnOverlay.setOnClickListener { toggleOverlay() }
        if (!getSharedPreferences("app_prefs", MODE_PRIVATE).getBoolean("onboarding_done", false)) {
            startActivity(Intent(this, GuideActivity::class.java))
        }
        handleIntent(intent)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        handleIntent(intent)
    }

    private fun handleIntent(intent: Intent?) {
        if (intent == null) return
        val add = intent.getBooleanExtra("add_account", false)
        val manage = intent.getBooleanExtra("open_account_manager", false)
        val editId = intent.getStringExtra("edit_account_id")
        if (!add && !manage && editId == null) return
        intent.removeExtra("add_account")
        intent.removeExtra("open_account_manager")
        intent.removeExtra("edit_account_id")
        val action: () -> Unit = when {
            editId != null -> { { dialogs.showEditAccount(editId) } }
            add -> { { dialogs.showAddAccount() } }
            else -> { { dialogs.showAccountManager() } }
        }
        window.decorView.post(action)
    }

    override fun onResume() {
        super.onResume()
        updateOverlayButton()
        scope.launch {
            try {
                val settings = container.settingsRepository.settings.first()
                if (settings.preventScreenshot) {
                    window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
                } else {
                    window.clearFlags(WindowManager.LayoutParams.FLAG_SECURE)
                }
            } catch (_: Throwable) {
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
        reloadDashboard()
        maybeAutoRefresh()
    }

    override fun onDestroy() {
        dialogs.dismissAll()
        scope.cancel()
        super.onDestroy()
    }

    // targetSdk 35 强制 edge-to-edge：给根布局补上状态栏/导航栏安全区
    private fun applySystemBarInsets() {
        val root = findViewById<View>(R.id.root)
        val baseLeft = root.paddingLeft
        val baseTop = root.paddingTop
        val baseRight = root.paddingRight
        val baseBottom = root.paddingBottom
        root.setOnApplyWindowInsetsListener { view, insets ->
            val top: Int
            val bottom: Int
            if (Build.VERSION.SDK_INT >= 30) {
                val bars = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
                top = bars.top
                bottom = bars.bottom
            } else {
                @Suppress("DEPRECATION")
                top = insets.systemWindowInsetTop
                @Suppress("DEPRECATION")
                bottom = insets.systemWindowInsetBottom
            }
            view.setPadding(baseLeft, baseTop + top, baseRight, baseBottom + bottom)
            insets
        }
        root.requestApplyInsets()
    }

    // 供账号对话框/历史对话框在 IO 线程执行耗时段并回到主线程
    fun <T> runAsync(block: suspend () -> T, onResult: (Result<T>) -> Unit) {
        scope.launch {
            val result = withContext(Dispatchers.IO) {
                try {
                    Result.success(block())
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Throwable) {
                    Result.failure(e)
                }
            }
            onResult(result)
        }
    }

    private fun onAccountsChanged() {
        scope.launch {
            try {
                container.uiStatePublisher.publish()
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "publish state failed", e)
            }
            reloadDashboard()
        }
    }

    private fun reloadDashboard() {
        scope.launch {
            val accounts = container.accountRepository.listAccounts()
            val threshold = container.settingsRepository.settings.first().alertThresholdPercent
            val items = accounts.map { account ->
                val snapshot = container.quotaRepository.latestSnapshot(account.id)
                val error = container.quotaRepository.lastError(account.id)
                DashboardItem(account, snapshot, error, DashboardMath.computeStatus(account, snapshot, error, threshold))
            }
            render(items)
        }
    }

    private fun render(items: List<DashboardItem>) {
        val latest = items.mapNotNull { it.snapshot?.fetchedAt }.maxOrNull()
        tvStatus.text = when {
            refreshing -> "正在刷新…"
            latest != null -> "最近刷新：${DashboardMath.formatTime(latest)}"
            else -> "尚未刷新"
        }
        accountList.removeAllViews()
        tvEmpty.visibility = if (items.isEmpty()) View.VISIBLE else View.GONE
        updateRefreshButton()
        val inflater = LayoutInflater.from(this)
        for (item in items) {
            val account = item.account
            val snapshot = item.snapshot
            val card = inflater.inflate(R.layout.item_quota_card, accountList, false)
            val platform = container.providers.get(account.providerId)?.definition?.displayName ?: account.providerId
            val color = statusColors[item.status.coerceIn(0, 3)]
            card.findViewById<View>(R.id.statusDot).background = GradientDrawable().apply {
                shape = GradientDrawable.OVAL
                setColor(color)
            }
            card.findViewById<TextView>(R.id.tvPlatform).text = platform
            card.findViewById<TextView>(R.id.tvAlias).text = account.alias
            val statusView = card.findViewById<TextView>(R.id.tvCardStatus)
            statusView.text = if (!account.enabled) "已停用" else DashboardMath.statusText(item.status)
            statusView.setTextColor(color)
            card.findViewById<TextView>(R.id.tvBalance).text = DashboardMath.primaryText(snapshot)
            card.findViewById<TextView>(R.id.tvSecondary).text = when {
                !account.enabled -> "已停用"
                item.error != null -> "刷新失败：${item.error}"
                snapshot != null -> "最近刷新 ${DashboardMath.formatTime(snapshot.fetchedAt)}"
                else -> "尚未刷新"
            }
            card.setOnClickListener { showDetail(item, platform) }
            card.findViewById<Button>(R.id.btnDetail).setOnClickListener { showDetail(item, platform) }
            card.findViewById<Button>(R.id.btnHistory).setOnClickListener {
                HistoryDialog(this, container, account).show()
            }
            card.findViewById<Button>(R.id.btnCardRefresh).setOnClickListener { refresh(account.id) }
            accountList.addView(card)
        }
    }

    private fun updateRefreshButton() {
        btnRefresh.isEnabled = !refreshing
        btnRefresh.text = if (refreshing) "刷新中…" else "刷新"
    }

    private fun refresh(targetAccountId: String?) {
        if (refreshing) return
        refreshing = true
        updateRefreshButton()
        tvStatus.text = "正在刷新…"
        scope.launch {
            try {
                container.uiStatePublisher.refresh(targetAccountId)
                try {
                    QuotaAlerts.checkAndNotify(this@MainActivity, container, container.settingsRepository.settings.first())
                } catch (_: Throwable) {
                }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "refresh failed", e)
            }
            refreshing = false
            reloadDashboard()
        }
    }

    private fun maybeAutoRefresh() {
        scope.launch {
            try {
                val accounts = container.accountRepository.listAccounts().filter { it.enabled }
                if (accounts.isEmpty()) return@launch
                val intervalMs = container.settingsRepository.settings.first().refreshIntervalMinutes * 60_000L
                val now = System.currentTimeMillis()
                val stale = accounts.any { account ->
                    val last = container.quotaRepository.latestFetchedAt(account.id)
                    last == null || now - last >= intervalMs
                }
                if (stale && !refreshing) refresh(null)
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "auto refresh failed", e)
            }
        }
    }

    private fun showDetail(item: DashboardItem, platform: String) {
        val content = LayoutInflater.from(this).inflate(R.layout.dialog_account_detail, null)
        val account = item.account
        val snapshot = item.snapshot
        val definition = container.providers.get(account.providerId)?.definition
        val color = statusColors[item.status.coerceIn(0, 3)]
        content.findViewById<TextView>(R.id.detailTitle).text = "${account.alias} · $platform"
        val statusView = content.findViewById<TextView>(R.id.detailStatus)
        statusView.text = "状态：${if (!account.enabled) "已停用" else DashboardMath.statusText(item.status)} · ${account.keyFingerprint}"
        statusView.setTextColor(color)
        val balancesView = content.findViewById<TextView>(R.id.detailBalances)
        balancesView.text = if (snapshot == null || snapshot.balances.isEmpty()) {
            "暂无余额数据"
        } else {
            snapshot.balances.joinToString("\n\n") { balance ->
                val head = "${balance.currency}  总额 ${balance.total?.toPlainString() ?: "--"}"
                val sub = "赠金 ${balance.granted?.toPlainString() ?: "--"} · 充值 ${balance.toppedUp?.toPlainString() ?: "--"}" +
                    (balance.used?.let { " · 已用 ${it.toPlainString()}" } ?: "")
                "$head\n$sub"
            }
        }
        val windowsView = content.findViewById<TextView>(R.id.detailWindows)
        if (snapshot != null && snapshot.windows.isNotEmpty()) {
            windowsView.visibility = View.VISIBLE
            windowsView.text = "额度窗口：\n" + snapshot.windows.joinToString("\n") { window ->
                val percent = window.remainingPercent?.let {
                    String.format(Locale.getDefault(), "%.1f%%", it)
                } ?: "--"
                val reset = window.resetAt?.let { " · 重置 ${DashboardMath.formatTime(it)}" } ?: ""
                "${window.label}：剩余 $percent$reset"
            }
        } else {
            windowsView.visibility = View.GONE
        }
        val errorView = content.findViewById<TextView>(R.id.detailError)
        if (!item.error.isNullOrEmpty()) {
            errorView.visibility = View.VISIBLE
            errorView.text = "最近错误：${item.error}"
        } else {
            errorView.visibility = View.GONE
        }
        val consoleUrl = definition?.consoleUrl ?: ""
        content.findViewById<TextView>(R.id.detailMeta).text = buildString {
            append("最近刷新：").append(snapshot?.let { DashboardMath.formatTime(it.fetchedAt) } ?: "--")
            append("\n数据来源：").append(definition?.dataSourceNote ?: "未知")
            append("\n控制台：").append(consoleUrl.ifEmpty { "无" })
        }
        val dialog = AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert)
            .setTitle("账号详情")
            .setView(content)
            .setPositiveButton("打开控制台", null)
            .setNeutralButton("历史", null)
            .setNegativeButton("关闭", null)
            .create()
        dialog.setOnShowListener {
            val openButton = dialog.getButton(AlertDialog.BUTTON_POSITIVE)
            openButton.isEnabled = consoleUrl.startsWith("https://")
            openButton.setOnClickListener { openUrl(consoleUrl) }
            dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener {
                dialog.dismiss()
                HistoryDialog(this, container, account).show()
            }
        }
        dialog.show()
    }

    private fun openUrl(url: String) {
        if (!url.startsWith("https://")) {
            Toast.makeText(this, "无效的链接", Toast.LENGTH_SHORT).show()
            return
        }
        try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
        } catch (e: Throwable) {
            Log.w(TAG, "open url failed", e)
            Toast.makeText(this, "无法打开浏览器", Toast.LENGTH_SHORT).show()
        }
    }

    private fun toggleOverlay() {
        if (!Settings.canDrawOverlays(this)) {
            Toast.makeText(this, "请先授予“显示在其他应用上层”权限", Toast.LENGTH_LONG).show()
            try {
                startActivity(
                    Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:$packageName")),
                )
            } catch (e: Throwable) {
                Log.w(TAG, "open overlay settings failed", e)
            }
            return
        }
        if (OverlayService.isRunning) {
            stopService(Intent(this, OverlayService::class.java))
            Toast.makeText(this, "已关闭悬浮窗", Toast.LENGTH_SHORT).show()
            btnOverlay.postDelayed({ updateOverlayButton() }, 250)
            return
        }
        if (Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 100)
        }
        try {
            startForegroundService(Intent(this, OverlayService::class.java))
            Toast.makeText(this, "悬浮窗已开启", Toast.LENGTH_SHORT).show()
        } catch (e: Throwable) {
            Log.w(TAG, "start overlay service failed", e)
            Toast.makeText(this, "启动悬浮窗失败", Toast.LENGTH_SHORT).show()
        }
        btnOverlay.postDelayed({ updateOverlayButton() }, 400)
    }

    private fun updateOverlayButton() {
        btnOverlay.text = if (OverlayService.isRunning) "关闭悬浮窗" else "显示悬浮窗"
    }

    private companion object {
        const val TAG = "QuotaFloat"
    }
}
