package com.example.quotafloat.data.model

// 统一错误分类：每种错误带中文提示与下一步建议，UI 直接展示。
sealed class QuotaError(
    val userMessage: String,
    val suggestion: String,
    cause: Throwable? = null,
) : Exception(userMessage, cause) {

    class Network(cause: Throwable? = null) : QuotaError(
        "网络连接失败",
        "请检查网络后重试",
        cause,
    )

    class Timeout(cause: Throwable? = null) : QuotaError(
        "请求超时",
        "请检查网络或稍后重试",
        cause,
    )

    class Unauthorized : QuotaError(
        "API Key 无效或已失效",
        "请到平台控制台确认 Key 是否正确",
    )

    class PaymentRequired : QuotaError(
        "账户余额不足或未开通服务",
        "请充值或检查套餐状态",
    )

    class Forbidden : QuotaError(
        "无权访问该接口",
        "请确认 Key 的权限范围",
    )

    class RateLimited(val retryAfterSeconds: Long? = null) : QuotaError(
        "请求过于频繁（HTTP 429）",
        if (retryAfterSeconds != null) "请在 $retryAfterSeconds 秒后重试" else "请稍后再试",
    )

    class Server(val code: Int) : QuotaError(
        "平台服务异常（HTTP $code）",
        "请稍后重试",
    )

    class Parse(val detail: String? = null) : QuotaError(
        "响应格式解析失败",
        "平台接口可能已变更，请检查更新",
        detail?.let { RuntimeException(it) },
    )

    class Unknown(cause: Throwable? = null) : QuotaError(
        "未知错误",
        "请检查网络与 Key 后重试",
        cause,
    )

}
