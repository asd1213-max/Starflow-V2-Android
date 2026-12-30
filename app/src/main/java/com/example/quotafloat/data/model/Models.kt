package com.example.quotafloat.data.model

import java.math.BigDecimal

enum class AuthType { BEARER, RAW_KEY }

enum class ProviderCapability { BALANCE, QUOTA_WINDOWS, MCP_QUOTA }

enum class InterfaceTrust { OFFICIAL, COMMUNITY, MANUAL }

data class ProviderDefinition(
    val id: String,
    val displayName: String,
    val consoleUrl: String,
    val authType: AuthType,
    val capabilities: Set<ProviderCapability>,
    val trust: InterfaceTrust,
    val dataSourceNote: String,
)

data class Account(
    val id: String,
    val providerId: String,
    val alias: String,
    val enabled: Boolean,
    val sortOrder: Int,
    val alertThresholdPercent: Float? = null,
    val keyFingerprint: String = "",
    val createdAt: Long = 0L,
)

// 加密后的 API Key（AES-256-GCM 密文与 IV 分开保存）与脱敏指纹
data class Credential(
    val ciphertext: String,
    val iv: String,
    val fingerprint: String,
)

data class AccountInfo(
    val label: String,
    val detail: String? = null,
)

data class Balance(
    val currency: String,
    val total: BigDecimal? = null,
    val granted: BigDecimal? = null,
    val toppedUp: BigDecimal? = null,
    val used: BigDecimal? = null,
)

data class QuotaWindow(
    val id: String,
    val label: String,
    val total: Double? = null,
    val used: Double? = null,
    val remainingPercent: Double? = null,
    val resetAt: Long? = null,
)

data class UsageRecord(
    val accountId: String,
    val recordedAt: Long,
    val totalBalance: Double? = null,
    val currency: String? = null,
)

enum class SnapshotStatus { Success, Unavailable, Error }

data class QuotaSnapshot(
    val balances: List<Balance> = emptyList(),
    val windows: List<QuotaWindow> = emptyList(),
    val fetchedAt: Long,
    val status: SnapshotStatus = SnapshotStatus.Success,
    val sourceNote: String? = null,
)

data class AppSettings(
    val refreshIntervalMinutes: Int = 5,
    val alertEnabled: Boolean = true,
    val alertThresholdPercent: Float = 15f,
    val english: Boolean = true,
    val palette: Int = 0,
    val overlayOpacity: Float = 1f,
    val bootAutoStart: Boolean = false,
    val preventScreenshot: Boolean = false,
    val introAnimation: Boolean = true,
)
