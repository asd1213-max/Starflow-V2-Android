package com.example.quotafloat.data.provider.zhipu

import com.example.quotafloat.data.model.AccountInfo
import com.example.quotafloat.data.model.AuthType
import com.example.quotafloat.data.model.InterfaceTrust
import com.example.quotafloat.data.model.ProviderCapability
import com.example.quotafloat.data.model.ProviderDefinition
import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.data.model.QuotaSnapshot
import com.example.quotafloat.data.model.QuotaWindow
import com.example.quotafloat.data.model.SnapshotStatus
import com.example.quotafloat.data.provider.QuotaProvider
import com.example.quotafloat.data.provider.quotaErrorForHttp
import com.example.quotafloat.data.provider.safeCall
import kotlinx.serialization.Serializable
import retrofit2.Response
import retrofit2.http.GET
import retrofit2.http.Header
import kotlin.math.min

// 智谱 GLM Coding Plan 用量接口（社区监控端点，非官方接口，字段可能变更）：
// GET https://bigmodel.cn/api/monitor/usage/quota/limit
// authorization: <完整 API Key>（不加 Bearer）
@Serializable
data class ZhipuQuotaResponse(
    val code: Int = 0,
    val msg: String = "",
    val data: ZhipuQuotaData? = null,
    val success: Boolean = false,
)

@Serializable
data class ZhipuQuotaData(
    val limits: List<ZhipuLimit> = emptyList(),
    val level: String? = null,
)

@Serializable
data class ZhipuLimit(
    val type: String = "",
    val unit: Int = 0,
    val number: Int = 0,
    val percentage: Double? = null,
    val nextResetTime: Long? = null,
    val usage: Double? = null,
    val currentValue: Double? = null,
    val remaining: Double? = null,
)

interface ZhipuApi {
    @GET("api/monitor/usage/quota/limit")
    suspend fun getQuota(
        @Header("Authorization") authorization: String,
        @Header("Accept") accept: String = "application/json",
    ): Response<ZhipuQuotaResponse>
}

class ZhipuProvider(
    private val api: ZhipuApi,
    private val clock: () -> Long = System::currentTimeMillis,
) : QuotaProvider {

    override val definition = ProviderDefinition(
        id = "zhipu",
        displayName = "智谱 GLM",
        consoleUrl = "https://open.bigmodel.cn/",
        authType = AuthType.RAW_KEY,
        capabilities = setOf(ProviderCapability.QUOTA_WINDOWS),
        trust = InterfaceTrust.COMMUNITY,
        dataSourceNote = "智谱 Coding Plan 监控接口（非官方，可能变更）",
    )

    override suspend fun validateCredential(apiKey: String): Result<AccountInfo> =
        fetchQuota(apiKey).map { AccountInfo(label = definition.displayName, detail = it.sourceNote) }

    override suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot> = safeCall {
        if (apiKey.isBlank()) throw QuotaError.Unauthorized()
        val response = api.getQuota(apiKey)
        if (!response.isSuccessful) {
            throw quotaErrorForHttp(response.code(), response.headers()["Retry-After"]?.trim()?.toLongOrNull())
        }
        val body = response.body() ?: throw QuotaError.Parse("empty body")
        if (!body.success || body.code != 200) {
            if (body.code == 401) throw QuotaError.Unauthorized()
            if (body.code == 429) throw QuotaError.RateLimited()
            throw QuotaError.Parse("智谱返回异常 code=${body.code} msg=${body.msg}")
        }
        val data = body.data ?: throw QuotaError.Parse("缺少 data")
        val windows = ArrayList<QuotaWindow>()
        for (limit in data.limits) {
            when {
                limit.type == "TOKENS_LIMIT" && limit.unit == 3 && limit.number == 5 -> {
                    windows += percentWindow(
                        id = "prompt-5h",
                        label = "5 小时 Prompt 池",
                        percentage = limit.percentage,
                        resetAt = limit.nextResetTime,
                    )
                }
                limit.type == "TOKENS_LIMIT" && limit.unit == 6 && limit.number == 1 -> {
                    windows += percentWindow(
                        id = "prompt-week",
                        label = "周 Prompt 池",
                        percentage = limit.percentage,
                        resetAt = limit.nextResetTime,
                    )
                }
                limit.type == "TIME_LIMIT" && limit.unit == 5 && limit.number == 1 -> {
                    val total = limit.usage
                    val used = limit.currentValue
                    val remaining = limit.remaining
                    val usedPercent = limit.percentage
                    val remainingPercent = when {
                        usedPercent != null -> 100.0 - usedPercent
                        total != null && total > 0.0 && used != null -> 100.0 * (total - used) / total
                        else -> null
                    }
                    val label = buildString {
                        append("MCP / 工具月额度")
                        if (remaining != null && total != null) {
                            append("（剩余 ${trimNumber(remaining)}/${trimNumber(total)}）")
                        } else if (remaining != null) {
                            append("（剩余 ${trimNumber(remaining)}）")
                        }
                    }
                    windows += QuotaWindow(
                        id = "mcp-month",
                        label = label,
                        total = total,
                        used = used,
                        remainingPercent = remainingPercent?.let { min(100.0, it.coerceAtLeast(0.0)) },
                        resetAt = limit.nextResetTime,
                    )
                }
                else -> Unit // 未识别的额度项按文档要求隐藏，不用数组下标兜底
            }
        }
        if (windows.isEmpty()) {
            throw QuotaError.Parse("未返回可识别的 Coding Plan 额度项（按量付费账号请用控制台/手动记录）")
        }
        val level = data.level?.takeIf { it.isNotBlank() }
        QuotaSnapshot(
            balances = emptyList(),
            windows = windows,
            fetchedAt = clock(),
            status = SnapshotStatus.Success,
            sourceNote = definition.dataSourceNote + (level?.let { "，套餐 $it" } ?: ""),
        )
    }

    private fun percentWindow(id: String, label: String, percentage: Double?, resetAt: Long?): QuotaWindow =
        QuotaWindow(
            id = id,
            label = label,
            total = null,
            used = null,
            remainingPercent = percentage?.let { min(100.0, (100.0 - it).coerceAtLeast(0.0)) },
            resetAt = resetAt,
        )

    private fun trimNumber(value: Double): String =
        if (value == value.toLong().toDouble()) value.toLong().toString() else String.format("%.1f", value)
}
