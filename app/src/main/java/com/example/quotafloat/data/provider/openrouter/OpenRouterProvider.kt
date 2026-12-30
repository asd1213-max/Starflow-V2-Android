package com.example.quotafloat.data.provider.openrouter

import com.example.quotafloat.data.model.AccountInfo
import com.example.quotafloat.data.model.AuthType
import com.example.quotafloat.data.model.Balance
import com.example.quotafloat.data.model.InterfaceTrust
import com.example.quotafloat.data.model.ProviderCapability
import com.example.quotafloat.data.model.ProviderDefinition
import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.data.model.QuotaSnapshot
import com.example.quotafloat.data.model.SnapshotStatus
import com.example.quotafloat.data.provider.QuotaProvider
import com.example.quotafloat.data.provider.quotaErrorForHttp
import com.example.quotafloat.data.provider.safeCall
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import retrofit2.Response
import retrofit2.http.GET
import retrofit2.http.Header
import java.math.BigDecimal

// OpenRouter 官方额度接口：
// GET https://openrouter.ai/api/v1/credits，Bearer 鉴权
// 剩余 = total_credits − total_usage
@Serializable
data class OpenRouterCreditsResponse(
    val data: OpenRouterCreditsData? = null,
)

@Serializable
data class OpenRouterCreditsData(
    @SerialName("total_credits") val totalCredits: Double? = null,
    @SerialName("total_usage") val totalUsage: Double? = null,
)

interface OpenRouterApi {
    @GET("credits")
    suspend fun getCredits(
        @Header("Authorization") authorization: String,
        @Header("Accept") accept: String = "application/json",
    ): Response<OpenRouterCreditsResponse>
}

class OpenRouterProvider(
    private val api: OpenRouterApi,
    private val clock: () -> Long = System::currentTimeMillis,
) : QuotaProvider {

    override val definition = ProviderDefinition(
        id = "openrouter",
        displayName = "OpenRouter",
        consoleUrl = "https://openrouter.ai/",
        authType = AuthType.BEARER,
        capabilities = setOf(ProviderCapability.BALANCE),
        trust = InterfaceTrust.OFFICIAL,
        dataSourceNote = "OpenRouter 官方接口 GET /api/v1/credits（剩余 = total_credits − total_usage）",
    )

    override suspend fun validateCredential(apiKey: String): Result<AccountInfo> =
        fetchQuota(apiKey).map { AccountInfo(definition.displayName, it.sourceNote) }

    override suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot> = safeCall {
        if (apiKey.isBlank()) throw QuotaError.Unauthorized()
        val response = api.getCredits("Bearer $apiKey")
        if (!response.isSuccessful) {
            throw quotaErrorForHttp(response.code(), response.headers()["Retry-After"]?.trim()?.toLongOrNull())
        }
        val data = response.body()?.data ?: throw QuotaError.Parse("缺少 data")
        val totalCredits = data.totalCredits ?: throw QuotaError.Parse("缺少 total_credits")
        val totalUsage = data.totalUsage ?: 0.0
        val remaining = (totalCredits - totalUsage).coerceAtLeast(0.0)
        val balance = Balance(
            currency = "USD",
            total = BigDecimal.valueOf(remaining),
            toppedUp = BigDecimal.valueOf(totalCredits),
            used = BigDecimal.valueOf(totalUsage),
        )
        QuotaSnapshot(
            balances = listOf(balance),
            windows = emptyList(),
            fetchedAt = clock(),
            status = SnapshotStatus.Success,
            sourceNote = definition.dataSourceNote,
        )
    }
}
