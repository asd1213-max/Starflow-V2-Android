package com.example.quotafloat.data.db

import androidx.room.ColumnInfo
import androidx.room.Entity
import androidx.room.Index
import androidx.room.PrimaryKey

@Entity(tableName = "accounts")
data class AccountEntity(
    @PrimaryKey val id: String,
    @ColumnInfo(name = "provider_id") val providerId: String,
    val alias: String,
    @ColumnInfo(name = "encrypted_key") val encryptedKey: String,
    @ColumnInfo(name = "key_iv") val keyIv: String,
    val fingerprint: String,
    val enabled: Boolean,
    @ColumnInfo(name = "sort_order") val sortOrder: Int,
    @ColumnInfo(name = "alert_threshold_percent") val alertThresholdPercent: Float?,
    @ColumnInfo(name = "created_at") val createdAt: Long,
)

// 阶段③先建表与 schema；阶段④写入真实快照/历史。
@Entity(
    tableName = "quota_snapshots",
    indices = [Index(value = ["account_id", "fetched_at"])],
)
data class QuotaSnapshotEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    @ColumnInfo(name = "account_id") val accountId: String,
    @ColumnInfo(name = "fetched_at") val fetchedAt: Long,
    val status: String,
    val payload: String,
)

@Entity(
    tableName = "usage_records",
    indices = [Index(value = ["account_id", "recorded_at"])],
)
data class UsageRecordEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    @ColumnInfo(name = "account_id") val accountId: String,
    @ColumnInfo(name = "recorded_at") val recordedAt: Long,
    @ColumnInfo(name = "total_balance") val totalBalance: Double?,
    val currency: String?,
)
