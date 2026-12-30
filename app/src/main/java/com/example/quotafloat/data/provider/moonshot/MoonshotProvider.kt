package com.example.quotafloat.data.provider.moonshot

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

// Moonshot / Kimi 官方余额接口（https://platform.kimi.com/docs/api/balance）：
// GET https://api.moonshot.cn/v1/users/me/balance，Bearer 鉴权
@Serializable
data class MoonshotBalanceResponse(
    val code: Int = 0,
    val data: MoonshotBalanceData? = null,
    val status: Boolean = false,
)

@Serializable
data class MoonshotBalanceData(
    @SerialName("available_balance") val availableBalance: Double? = null,
    @SerialName("voucher_balance") val voucherBalance: Double? = null,
    @SerialName("cash_balance") val cashBalance: Double? = null,
)

interface MoonshotApi {
    @GET("v1/users/me/balance")
    suspend fun getBalance(
        @Header("Authorization") authorization: String,
        @Header("Accept") accept: String = "application/json",
    ): Response<MoonshotBalanceResponse>
}

class MoonshotProvider(
    private val api: MoonshotApi,
    private val clock: () -> Long = System::currentTimeMillis,
) : QuotaProvider {

    override val definition = ProviderDefinition(
        id = "moonshot",
        displayName = "Moonshot / Kimi",
        consoleUrl = "https://platform.moonshot.cn/",
        authType = AuthType.BEARER,
        capabilities = setOf(ProviderCapability.BALANCE),
        trust = InterfaceTrust.OFFICIAL,
        dataSourceNote = "Moonshot 官方接口 GET /v1/users/me/balance",
    )

    override suspend fun validateCredential(apiKey: String): Result<AccountInfo> =
        fetchQuota(apiKey).map { AccountInfo(definition.displayName, it.sourceNote) }

    override suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot> = safeCall {
        if (apiKey.isBlank()) throw QuotaError.Unauthorized()
        val response = api.getBalance("Bearer $apiKey")
        if (!response.isSuccessful) {
            throw quotaErrorForHttp(response.code(), response.headers()["Retry-After"]?.trim()?.toLongOrNull())
        }
        val body = response.body() ?: throw QuotaError.Parse("empty body")
        if (!body.status || body.code != 0) {
            throw QuotaError.Parse("Moonshot 返回异常 code=${body.code}")
        }
        val data = body.data ?: throw QuotaError.Parse("缺少 data")
        val balance = Balance(
            currency = "CNY",
            total = data.availableBalance?.toBigDecimal(),
            granted = data.voucherBalance?.toBigDecimal(),
            toppedUp = data.cashBalance?.toBigDecimal(),
        )
        QuotaSnapshot(
            balances = listOf(balance),
            windows = emptyList(),
            fetchedAt = clock(),
            status = SnapshotStatus.Success,
            sourceNote = definition.dataSourceNote,
        )
    }

    private fun Double.toBigDecimal(): BigDecimal = BigDecimal.valueOf(this)
}
