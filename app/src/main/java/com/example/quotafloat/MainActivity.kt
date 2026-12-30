package com.example.quotafloat

import android.app.NativeActivity
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import com.example.quotafloat.bridge.NativeBridge
import com.example.quotafloat.bridge.NativeEventDto
import com.example.quotafloat.di.AppContainer
import com.example.quotafloat.ui.AccountDialogs
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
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
                // account_selected 在阶段④接入详情页；其余事件按阶段逐步消费。
                else -> Unit
            }
        }
    }

    private companion object {
        const val TAG = "QuotaFloat"
        const val POLL_INTERVAL_MS = 100L
    }
}
