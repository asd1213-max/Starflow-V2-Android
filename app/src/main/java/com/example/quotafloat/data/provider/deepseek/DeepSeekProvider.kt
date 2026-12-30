package com.example.quotafloat.data.provider.deepseek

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
import kotlinx.coroutines.CancellationException
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.SerializationException
import retrofit2.Response
import retrofit2.http.GET
import retrofit2.http.Header
import java.io.IOException
import java.net.SocketTimeoutException

// DeepSeek 官方余额接口（核对自 https://api-docs.deepseek.com/api/get-user-balance）：
// GET https://api.deepseek.com/user/balance
// Authorization: Bearer <KEY>
@Serializable
data class DeepSeekBalanceResponse(
    @SerialName("is_available") val isAvailable: Boolean = false,
    @SerialName("balance_infos") val balanceInfos: List<DeepSeekBalanceInfo> = emptyList(),
)

@Serializable
data class DeepSeekBalanceInfo(
    val currency: String = "",
    @SerialName("total_balance") val totalBalance: String? = null,
    @SerialName("granted_balance") val grantedBalance: String? = null,
    @SerialName("topped_up_balance") val toppedUpBalance: String? = null,
)

interface DeepSeekApi {
    @GET("user/balance")
    suspend fun getBalance(
        @Header("Authorization") authorization: String,
        @Header("Accept") accept: String = "application/json",
    ): Response<DeepSeekBalanceResponse>
}

class DeepSeekProvider(
    private val api: DeepSeekApi,
    private val clock: () -> Long = System::currentTimeMillis,
) : QuotaProvider {

    override val definition = ProviderDefinition(
        id = "deepseek",
        displayName = "DeepSeek",
        consoleUrl = "https://platform.deepseek.com/",
        authType = AuthType.BEARER,
        capabilities = setOf(ProviderCapability.BALANCE),
        trust = InterfaceTrust.OFFICIAL,
        dataSourceNote = "DeepSeek 官方接口 GET /user/balance",
    )

    override suspend fun validateCredential(apiKey: String): Result<AccountInfo> =
        fetchQuota(apiKey).map { snapshot ->
            AccountInfo(
                label = definition.displayName,
                detail = snapshot.balances.firstOrNull()?.currency,
            )
        }

    override suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot> = guarded {
        if (apiKey.isBlank()) throw QuotaError.Unauthorized()
        val response: Response<DeepSeekBalanceResponse> = try {
            api.getBalance("Bearer $apiKey")
        } catch (e: SocketTimeoutException) {
            throw QuotaError.Timeout(e)
        } catch (e: IOException) {
            throw QuotaError.Network(e)
        } catch (e: SerializationException) {
            throw QuotaError.Parse(e.message)
        }
        if (!response.isSuccessful) {
            throw quotaErrorForHttp(response.code(), response.headers()["Retry-After"]?.trim()?.toLongOrNull())
        }
        val body = response.body() ?: throw QuotaError.Parse("empty body")
        val balances = body.balanceInfos.map { info ->
            Balance(
                currency = info.currency,
                total = info.totalBalance?.toBigDecimalOrNull(),
                granted = info.grantedBalance?.toBigDecimalOrNull(),
                toppedUp = info.toppedUpBalance?.toBigDecimalOrNull(),
                used = null,
            )
        }
        QuotaSnapshot(
            balances = balances,
            windows = emptyList(),
            fetchedAt = clock(),
            status = if (body.isAvailable) SnapshotStatus.Success else SnapshotStatus.Unavailable,
            sourceNote = definition.dataSourceNote,
        )
    }

    private inline fun <T> guarded(block: () -> T): Result<T> = try {
        Result.success(block())
    } catch (e: CancellationException) {
        throw e
    } catch (e: QuotaError) {
        Result.failure(e)
    } catch (e: Throwable) {
        Result.failure(QuotaError.Unknown(e))
    }
}
