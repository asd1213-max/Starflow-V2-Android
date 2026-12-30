package com.example.quotafloat.data.provider

import com.example.quotafloat.data.model.AccountInfo
import com.example.quotafloat.data.model.ProviderDefinition
import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.data.model.QuotaSnapshot

// 平台适配器契约：新增平台只加新文件 + 在注册表注册，不改核心。
interface QuotaProvider {
    val definition: ProviderDefinition
    suspend fun validateCredential(apiKey: String): Result<AccountInfo>
    suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot>
}

class ProviderRegistry(providers: List<QuotaProvider>) {
    private val byId: Map<String, QuotaProvider> = providers.associateBy { it.definition.id }
    private val ordered: List<ProviderDefinition> = providers.map { it.definition }

    fun get(id: String): QuotaProvider? = byId[id]

    fun definitions(): List<ProviderDefinition> = ordered
}

internal fun quotaErrorForHttp(code: Int, retryAfterSeconds: Long? = null): QuotaError = when (code) {
    401 -> QuotaError.Unauthorized()
    402 -> QuotaError.PaymentRequired()
    403 -> QuotaError.Forbidden()
    429 -> QuotaError.RateLimited(retryAfterSeconds)
    in 500..599 -> QuotaError.Server(code)
    else -> QuotaError.Unknown()
}
