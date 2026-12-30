package com.example.quotafloat.data.provider

import com.example.quotafloat.data.model.QuotaError
import kotlinx.coroutines.CancellationException
import kotlinx.serialization.SerializationException
import java.io.IOException
import java.net.SocketTimeoutException

// 适配器通用错误映射：401/402/403/429/5xx 走 quotaErrorForHttp，超时/断网/解析失败统一分类。
internal suspend fun <T> safeCall(block: suspend () -> T): Result<T> = try {
    Result.success(block())
} catch (e: CancellationException) {
    throw e
} catch (e: QuotaError) {
    Result.failure(e)
} catch (e: SocketTimeoutException) {
    Result.failure(QuotaError.Timeout(e))
} catch (e: SerializationException) {
    Result.failure(QuotaError.Parse(e.message))
} catch (e: IOException) {
    Result.failure(QuotaError.Network(e))
} catch (e: Throwable) {
    Result.failure(QuotaError.Unknown(e))
}
