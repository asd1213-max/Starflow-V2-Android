package com.example.quotafloat.bridge

import android.util.Log
import com.example.quotafloat.data.db.AccountRepository
import com.example.quotafloat.data.db.QuotaRepository
import com.example.quotafloat.data.model.Account
import com.example.quotafloat.data.model.QuotaSnapshot
import com.example.quotafloat.data.model.SnapshotStatus
import com.example.quotafloat.data.provider.ProviderRegistry
import com.example.quotafloat.data.settings.SettingsRepository
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import java.math.BigDecimal
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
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
private data class UiBalanceDto(
    val currency: String,
    val total: String,
    val granted: String,
    val toppedUp: String,
)

@Serializable
private data class UiWindowDto(
    val label: String,
    val remainingPercent: Double,
    val resetText: String,
)

@Serializable
private data class UiDetailDto(
    val accountId: String,
    val platform: String,
    val alias: String,
    val status: Int,
    val consoleUrl: String,
    val sourceNote: String,
    val lastRefreshText: String,
    val errorText: String,
    val balances: List<UiBalanceDto>,
    val windows: List<UiWindowDto>,
)

@Serializable
private data class UiHistoryPointDto(
    val t: Long,
    val v: Double,
)

@Serializable
private data class UiHistoryDto(
    val accountId: String,
    val rangeDays: Int,
    val currency: String,
    val points: List<UiHistoryPointDto>,
    val averagePerDay: Double? = null,
    val estimatedDaysRemaining: Double? = null,
)

@Serializable
private data class UiStateDto(
    val revision: Long,
    val refreshing: Boolean,
    val lastRefreshText: String,
    val selectedAccountId: String,
    val accounts: List<UiAccountDto>,
    val detail: UiDetailDto? = null,
    val history: UiHistoryDto? = null,
    val settings: UiSettingsDto? = null,
)

@Serializable
private data class UiSettingsDto(
    val refreshIntervalMinutes: Int = 5,
    val alertThresholdPercent: Double = 15.0,
    val alertEnabled: Boolean = true,
    val overlayOpacity: Double = 1.0,
    val bootAutoStart: Boolean = false,
    val preventScreenshot: Boolean = false,
    val introAnimation: Boolean = true,
)

// 阶段④：账号卡片/详情/历史全部来自 Room 快照与历史表；渲染线程只读 JSON 快照。
class UiStatePublisher(
    private val accounts: AccountRepository,
    private val providers: ProviderRegistry,
    private val quota: QuotaRepository,
    private val settings: SettingsRepository,
    private val clock: () -> Long = System::currentTimeMillis,
) {
    private val json = Json {
        ignoreUnknownKeys = true
        encodeDefaults = true
    }
    private val mutex = Mutex()
    private val revision = AtomicLong(0)
    private var selectedAccountId: String? = null
    private var historyRangeDays: Int = 7
    private var refreshing: Boolean = false

    suspend fun publish() {
        mutex.withLock { publishLocked() }
    }

    suspend fun selectAccount(accountId: String) {
        mutex.withLock {
            selectedAccountId = accountId
            publishLocked()
        }
    }

    suspend fun setHistoryRange(days: Int) {
        mutex.withLock {
            historyRangeDays = if (days == 30) 30 else 7
            publishLocked()
        }
    }

    suspend fun refresh(targetAccountId: String?): Boolean {
        mutex.withLock {
            refreshing = true
            publishLocked()
        }
        var success = false
        try {
            success = withContext(Dispatchers.IO) {
                if (targetAccountId != null) {
                    quota.refresh(targetAccountId).isSuccess
                } else {
                    quota.refreshAll().all { it.second.isSuccess }
                }
            }
        } finally {
            mutex.withLock {
                refreshing = false
                publishLocked()
            }
        }
        return success
    }

    private suspend fun publishLocked() {
        val accountList = accounts.listAccounts()
        val appSettings = settings.settings.first()
        val threshold = appSettings.alertThresholdPercent
        if (selectedAccountId == null || accountList.none { it.id == selectedAccountId }) {
            selectedAccountId = accountList.firstOrNull()?.id
        }
        val snapshots = accountList.associate { it.id to quota.latestSnapshot(it.id) }
        val cards = accountList.map { account ->
            val snapshot = snapshots[account.id]
            val error = quota.lastError(account.id)
            val platform = providers.get(account.providerId)?.definition?.displayName ?: account.providerId
            UiAccountDto(
                id = account.id,
                platform = platform,
                alias = account.alias,
                primaryValue = primaryTextFor(snapshot),
                secondaryValue = secondaryTextFor(account, snapshot, error),
                status = computeStatus(account, snapshot, error, threshold),
            )
        }
        val selected = accountList.firstOrNull { it.id == selectedAccountId }
        val detail = selected?.let { account ->
            buildDetail(account, snapshots[account.id], quota.lastError(account.id), threshold)
        }
        val history = selected?.let { account -> buildHistory(account) }
        val latest = snapshots.values.filterNotNull().maxOfOrNull { it.fetchedAt }
        val dto = UiStateDto(
            revision = revision.incrementAndGet(),
            refreshing = refreshing,
            lastRefreshText = latest?.let(::formatTime) ?: "",
            selectedAccountId = selectedAccountId ?: "",
            accounts = cards,
            detail = detail,
            history = history,
            settings = UiSettingsDto(
                refreshIntervalMinutes = appSettings.refreshIntervalMinutes,
                alertThresholdPercent = appSettings.alertThresholdPercent.toDouble(),
                alertEnabled = appSettings.alertEnabled,
                overlayOpacity = appSettings.overlayOpacity.toDouble(),
                bootAutoStart = appSettings.bootAutoStart,
                preventScreenshot = appSettings.preventScreenshot,
                introAnimation = appSettings.introAnimation,
            ),
        )
        try {
            NativeBridge.nativeSetUiState(json.encodeToString(dto))
        } catch (e: Throwable) {
            Log.w(TAG, "nativeSetUiState failed", e)
        }
    }

    private suspend fun buildDetail(
        account: Account,
        snapshot: QuotaSnapshot?,
        error: String?,
        threshold: Float,
    ): UiDetailDto {
        val definition = providers.get(account.providerId)?.definition
        return UiDetailDto(
            accountId = account.id,
            platform = definition?.displayName ?: account.providerId,
            alias = account.alias,
            status = computeStatus(account, snapshot, error, threshold),
            consoleUrl = definition?.consoleUrl ?: "",
            sourceNote = definition?.dataSourceNote ?: "",
            lastRefreshText = snapshot?.let { formatTime(it.fetchedAt) } ?: "",
            errorText = error ?: "",
            balances = snapshot?.balances?.map {
                UiBalanceDto(
                    currency = it.currency,
                    total = it.total?.toPlainString() ?: "--",
                    granted = it.granted?.toPlainString() ?: "--",
                    toppedUp = it.toppedUp?.toPlainString() ?: "--",
                )
            } ?: emptyList(),
            windows = snapshot?.windows?.map {
                UiWindowDto(
                    label = it.label,
                    remainingPercent = it.remainingPercent ?: -1.0,
                    resetText = it.resetAt?.let(::formatTime) ?: "",
                )
            } ?: emptyList(),
        )
    }

    private suspend fun buildHistory(account: Account): UiHistoryDto {
        val now = clock()
        val records = quota.history(account.id, historyRangeDays, now)
        val valid = records.mapNotNull { record ->
            record.totalBalance?.let { value -> Triple(record.recordedAt, value, record.currency ?: "") }
        }
        var average: Double? = null
        var estimate: Double? = null
        if (valid.size >= 2) {
            val first = valid.first()
            val last = valid.last()
            val elapsedDays = (last.first - first.first) / 86_400_000.0
            // 数据跨度不足 1 天时不估算，避免给出误导性结论
            if (elapsedDays >= 1.0) {
                val consumption = (first.second - last.second) / elapsedDays
                average = consumption
                if (consumption > 0.0 && last.second > 0.0) {
                    estimate = last.second / consumption
                }
            }
        }
        return UiHistoryDto(
            accountId = account.id,
            rangeDays = historyRangeDays,
            currency = valid.lastOrNull()?.third ?: "",
            points = valid.map { UiHistoryPointDto(it.first, it.second) },
            averagePerDay = average,
            estimatedDaysRemaining = estimate,
        )
    }

    private fun computeStatus(
        account: Account,
        snapshot: QuotaSnapshot?,
        error: String?,
        threshold: Float,
    ): Int {
        if (!account.enabled) return 3
        if (error != null) return 3
        if (snapshot == null) return 3
        if (snapshot.status == SnapshotStatus.Unavailable) return 2
        val minWindow = snapshot.windows.mapNotNull { it.remainingPercent }.minOrNull()
        if (minWindow != null) {
            return when {
                minWindow <= threshold * 0.5 -> 2
                minWindow <= threshold -> 1
                else -> 0
            }
        }
        val totals = snapshot.balances.mapNotNull { it.total }
        if (totals.isEmpty()) return 3
        val sum = totals.fold(BigDecimal.ZERO) { acc, value -> acc + value }
        return if (sum <= BigDecimal.ZERO) 2 else 0
    }

    private fun primaryTextFor(snapshot: QuotaSnapshot?): String {
        val balance = snapshot?.balances?.firstOrNull()
        if (balance != null) {
            val total = balance.total?.toPlainString() ?: "--"
            return if (balance.currency.isNotEmpty()) "$total ${balance.currency}" else total
        }
        val minWindow = snapshot?.windows?.mapNotNull { it.remainingPercent }?.minOrNull()
        if (minWindow != null) return "${minWindow.toInt()}%"
        return "--"
    }

    private fun secondaryTextFor(account: Account, snapshot: QuotaSnapshot?, error: String?): String = when {
        !account.enabled -> "disabled"
        error != null -> "error"
        snapshot != null -> formatTime(snapshot.fetchedAt)
        else -> "not fetched"
    }

    private fun formatTime(epochMs: Long): String =
        Instant.ofEpochMilli(epochMs).atZone(ZoneId.systemDefault())
            .format(DateTimeFormatter.ofPattern("HH:mm"))

    private companion object {
        const val TAG = "QuotaFloat"
    }
}
