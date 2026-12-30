package com.example.quotafloat

import android.app.NativeActivity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.widget.Toast
import com.example.quotafloat.bridge.NativeBridge
import com.example.quotafloat.bridge.NativeEventDto
import com.example.quotafloat.di.AppContainer
import com.example.quotafloat.ui.AccountDialogs
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.json.Json

// 继承 NativeActivity：保留原生主界面渲染与生命周期，同时用 Kotlin 负责原生对话框与事件消费。
class MainActivity : NativeActivity() {
    private val handler = Handler(Looper.getMainLooper())
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val json = Json {
        ignoreUnknownKeys = true
        isLenient = true
    }
    private var polling = false
    private var dialogs: AccountDialogs? = null

    private val container: AppContainer
        get() = (application as QuotaApp).container

    private val pollEvents = object : Runnable {
        override fun run() {
            if (!polling) return
            drainNativeEvents()
            handler.postDelayed(this, POLL_INTERVAL_MS)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        dialogs = AccountDialogs(this, container) { refreshUiState() }
    }

    override fun onResume() {
        super.onResume()
        polling = true
        handler.removeCallbacks(pollEvents)
        handler.post(pollEvents)
        refreshUiState()
        maybeAutoRefresh()
    }

    override fun onPause() {
        polling = false
        handler.removeCallbacks(pollEvents)
        super.onPause()
    }

    override fun onDestroy() {
        dialogs?.dismissAll()
        scope.cancel()
        super.onDestroy()
    }

    // 把 Room 中的账号状态推送给原生总览（阶段④会一起推送额度快照）。
    fun refreshUiState() {
        scope.launch {
            try {
                container.uiStatePublisher.publish()
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "publish ui state failed", e)
            }
        }
    }

    // 在 IO 线程执行 block，结果回到主线程；供对话框做网络测活/数据库写入。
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

    private fun drainNativeEvents() {
        val raw = try {
            NativeBridge.nativePollEvents()
        } catch (e: Throwable) {
            Log.w(TAG, "nativePollEvents failed", e)
            return
        }
        if (raw.isBlank() || raw == "[]") return
        val events = try {
            json.decodeFromString(ListSerializer(NativeEventDto.serializer()), raw)
        } catch (e: Throwable) {
            Log.w(TAG, "parse native events failed", e)
            return
        }
        for (event in events) {
            when (event.type) {
                "account_manage_requested" -> dialogs?.showAccountManager()
                "account_selected" -> scope.launch { container.uiStatePublisher.selectAccount(event.target) }
                "refresh_requested" -> scope.launch {
                    container.uiStatePublisher.refresh(event.target.ifBlank { null })
                }
                "history_range_changed" -> scope.launch {
                    container.uiStatePublisher.setHistoryRange(event.value.toInt())
                }
                "open_console_requested" -> openConsole(event.target)
                else -> Unit
            }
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
                if (stale) container.uiStatePublisher.refresh(null)
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                Log.w(TAG, "auto refresh failed", e)
            }
        }
    }

    private fun openConsole(url: String) {
        if (!url.startsWith("https://")) {
            Toast.makeText(this, "无效的控制台链接", Toast.LENGTH_SHORT).show()
            return
        }
        try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
        } catch (e: Throwable) {
            Log.w(TAG, "open console failed", e)
            Toast.makeText(this, "无法打开浏览器", Toast.LENGTH_SHORT).show()
        }
    }

    private companion object {
        const val TAG = "QuotaFloat"
        const val POLL_INTERVAL_MS = 100L
    }
}
