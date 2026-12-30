package com.example.quotafloat.data.provider.siliconflow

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

// 硅基流动官方用户信息接口：
// GET https://api.siliconflow.cn/v1/user/info，Bearer 鉴权
// 余额字段为字符串：balance（赠金/余额）、chargeBalance（充值）、totalBalance（总可用）
@Serializable
data class SiliconFlowResponse(
    val code: Int = 0,
    val message: String = "",
    val status: Boolean = false,
    val data: SiliconFlowData? = null,
)

@Serializable
data class SiliconFlowData(
    val balance: String? = null,
    @SerialName("chargeBalance") val chargeBalance: String? = null,
    @SerialName("totalBalance") val totalBalance: String? = null,
)

interface SiliconFlowApi {
    @GET("v1/user/info")
    suspend fun getUserInfo(
        @Header("Authorization") authorization: String,
        @Header("Accept") accept: String = "application/json",
    ): Response<SiliconFlowResponse>
}

class SiliconFlowProvider(
    private val api: SiliconFlowApi,
    private val clock: () -> Long = System::currentTimeMillis,
) : QuotaProvider {

    override val definition = ProviderDefinition(
        id = "siliconflow",
        displayName = "硅基流动",
        consoleUrl = "https://cloud.siliconflow.cn/",
        authType = AuthType.BEARER,
        capabilities = setOf(ProviderCapability.BALANCE),
        trust = InterfaceTrust.OFFICIAL,
        dataSourceNote = "硅基流动官方接口 GET /v1/user/info",
    )

    override suspend fun validateCredential(apiKey: String): Result<AccountInfo> =
        fetchQuota(apiKey).map { AccountInfo(definition.displayName, it.sourceNote) }

    override suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot> = safeCall {
        if (apiKey.isBlank()) throw QuotaError.Unauthorized()
        val response = api.getUserInfo("Bearer $apiKey")
        if (!response.isSuccessful) {
            throw quotaErrorForHttp(response.code(), response.headers()["Retry-After"]?.trim()?.toLongOrNull())
        }
        val body = response.body() ?: throw QuotaError.Parse("empty body")
        if (!body.status || body.code != 20000) {
            throw QuotaError.Parse("硅基流动返回异常 code=${body.code} ${body.message}")
        }
        val data = body.data ?: throw QuotaError.Parse("缺少 data")
        val balance = Balance(
            currency = "CNY",
            total = data.totalBalance?.toBigDecimalOrNull(),
            granted = data.balance?.toBigDecimalOrNull(),
            toppedUp = data.chargeBalance?.toBigDecimalOrNull(),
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
