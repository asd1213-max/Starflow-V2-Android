package com.example.quotafloat.data.security

// 纯函数：生成克制的 Key 脱敏指纹，避免完整 Key 进入 UI/日志/数据库明文列。
object KeyMasking {
    fun fingerprint(apiKey: String): String {
        val trimmed = apiKey.trim()
        if (trimmed.length <= 8) return "****"
        return trimmed.take(3) + "****" + trimmed.takeLast(4)
    }
}
