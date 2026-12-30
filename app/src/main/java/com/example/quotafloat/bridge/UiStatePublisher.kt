package com.example.quotafloat.bridge

import android.util.Log
import com.example.quotafloat.data.db.AccountRepository
import com.example.quotafloat.data.provider.ProviderRegistry
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import java.util.concurrent.atomic.AtomicLong

@Serializable
data class NativeEventDto(
    val type: String = "",
    val target: String = "",
    val value: Double = 0.0,
    val text: String = "",
)

@Serializable
private data class UiAccountDto(
    val id: String,
    val platform: String,
    val alias: String,
    val primaryValue: String,
    val secondaryValue: String,
    val status: Int,
)

@Serializable
private data class UiStateDto(
    val revision: Long,
    val refreshing: Boolean,
    val lastRefreshText: String,
    val accounts: List<UiAccountDto>,
)

// 阶段③：先把 Room 中的账号列表同步给原生总览；额度/详情/历史在阶段④接入。
class UiStatePublisher(
    private val accounts: AccountRepository,
    private val providers: ProviderRegistry,
) {
    private val json = Json { encodeDefaults = true }
    private val mutex = Mutex()
    private val revision = AtomicLong(0)

    suspend fun publish() {
        mutex.withLock {
            val list = accounts.listAccounts()
            val dto = UiStateDto(
                revision = revision.incrementAndGet(),
                refreshing = false,
                lastRefreshText = "",
                accounts = list.map { account ->
                    val platform = providers.get(account.providerId)?.definition?.displayName ?: account.providerId
                    UiAccountDto(
                        id = account.id,
                        platform = platform,
                        alias = account.alias,
                        primaryValue = "--",
                        secondaryValue = if (account.enabled) "not fetched" else "disabled",
                        status = 3,
                    )
                },
            )
            try {
                NativeBridge.nativeSetUiState(json.encodeToString(dto))
            } catch (e: Throwable) {
                Log.w(TAG, "nativeSetUiState failed", e)
            }
        }
    }

    private companion object {
        const val TAG = "QuotaFloat"
    }
}
