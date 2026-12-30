package com.example.quotafloat.data.db

import com.example.quotafloat.data.model.Balance
import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.data.model.QuotaSnapshot
import com.example.quotafloat.data.model.QuotaWindow
import com.example.quotafloat.data.model.SnapshotStatus
import com.example.quotafloat.data.model.UsageRecord
import com.example.quotafloat.data.provider.ProviderRegistry
import kotlinx.serialization.Serializable
import kotlinx.serialization.decodeFromString
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import java.math.BigDecimal
import java.util.concurrent.ConcurrentHashMap

@Serializable
private data class BalancePayload(
    val currency: String,
    val total: String? = null,
    val granted: String? = null,
    val toppedUp: String? = null,
    val used: String? = null,
)

@Serializable
private data class WindowPayload(
    val id: String,
    val label: String,
    val total: Double? = null,
    val used: Double? = null,
    val remainingPercent: Double? = null,
    val resetAt: Long? = null,
)

@Serializable
private data class SnapshotPayload(
    val balances: List<BalancePayload> = emptyList(),
    val windows: List<WindowPayload> = emptyList(),
    val sourceNote: String? = null,
)

// 额度查询编排：调用平台适配器、写 Room 快照/历史、记录最近错误（仅内存）。
class QuotaRepository(
    private val accounts: AccountRepository,
    private val providers: ProviderRegistry,
    private val snapshotDao: QuotaSnapshotDao,
    private val usageDao: UsageRecordDao,
    private val clock: () -> Long = System::currentTimeMillis,
) {
    private val json = Json { ignoreUnknownKeys = true }
    private val lastErrors = ConcurrentHashMap<String, String>()

    fun lastError(accountId: String): String? = lastErrors[accountId]

    suspend fun refresh(accountId: String): Result<QuotaSnapshot> {
        val account = accounts.findAccount(accountId)
            ?: return Result.failure(QuotaError.Unknown())
        val provider = providers.get(account.providerId)
            ?: return Result.failure(QuotaError.Unknown())
        val apiKey = try {
            accounts.decryptKey(accountId)
        } catch (e: Throwable) {
            lastErrors[accountId] = "API Key 解密失败，请重新添加账号"
            return Result.failure(QuotaError.Unknown(e))
        }
        if (apiKey == null) {
            lastErrors[accountId] = "API Key 解密失败，请重新添加账号"
            return Result.failure(QuotaError.Unknown())
        }
        val result = provider.fetchQuota(apiKey)
        result.fold(
            onSuccess = { snapshot ->
                lastErrors.remove(accountId)
                snapshotDao.insert(
                    QuotaSnapshotEntity(
                        accountId = accountId,
                        fetchedAt = snapshot.fetchedAt,
                        status = snapshot.status.name,
                        payload = json.encodeToString(snapshot.toPayload()),
                    ),
                )
                // 历史点按首个币种记录余额；多币种的历史曲线细化留待后续。
                val primary = snapshot.balances.firstOrNull()
                usageDao.insert(
                    UsageRecordEntity(
                        accountId = accountId,
                        recordedAt = snapshot.fetchedAt,
                        totalBalance = primary?.total?.toDouble(),
                        currency = primary?.currency,
                    ),
                )
            },
            onFailure = { error ->
                lastErrors[accountId] = (error as? QuotaError)
                    ?.let { "${it.userMessage}；${it.suggestion}" }
                    ?: (error.message ?: "刷新失败")
            },
        )
        return result
    }

    suspend fun refreshAll(): List<Pair<String, Result<QuotaSnapshot>>> =
        accounts.listAccounts().filter { it.enabled }.map { it.id to refresh(it.id) }

    suspend fun latestSnapshot(accountId: String): QuotaSnapshot? {
        val entity = snapshotDao.latest(accountId) ?: return null
        return try {
            val payload = json.decodeFromString<SnapshotPayload>(entity.payload)
            QuotaSnapshot(
                balances = payload.balances.map {
                    Balance(
                        currency = it.currency,
                        total = it.total?.toBigDecimalOrNull(),
                        granted = it.granted?.toBigDecimalOrNull(),
                        toppedUp = it.toppedUp?.toBigDecimalOrNull(),
                        used = it.used?.toBigDecimalOrNull(),
                    )
                },
                windows = payload.windows.map {
                    QuotaWindow(it.id, it.label, it.total, it.used, it.remainingPercent, it.resetAt)
                },
                fetchedAt = entity.fetchedAt,
                status = runCatching { SnapshotStatus.valueOf(entity.status) }.getOrDefault(SnapshotStatus.Success),
                sourceNote = payload.sourceNote,
            )
        } catch (e: Throwable) {
            null
        }
    }

    suspend fun latestFetchedAt(accountId: String): Long? = snapshotDao.latest(accountId)?.fetchedAt

    suspend fun history(accountId: String, days: Int, now: Long = clock()): List<UsageRecord> {
        val since = now - days * 24L * 60L * 60L * 1000L
        return usageDao.since(accountId, since).map {
            UsageRecord(it.accountId, it.recordedAt, it.totalBalance, it.currency)
        }
    }

    private fun QuotaSnapshot.toPayload() = SnapshotPayload(
        balances = balances.map {
            BalancePayload(
                currency = it.currency,
                total = it.total?.toPlainString(),
                granted = it.granted?.toPlainString(),
                toppedUp = it.toppedUp?.toPlainString(),
                used = it.used?.toPlainString(),
            )
        },
        windows = windows.map {
            WindowPayload(it.id, it.label, it.total, it.used, it.remainingPercent, it.resetAt)
        },
        sourceNote = sourceNote,
    )
}
