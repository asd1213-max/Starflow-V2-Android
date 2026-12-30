package com.example.quotafloat.data.db

import androidx.room.Dao
import androidx.room.Insert
import androidx.room.OnConflictStrategy
import androidx.room.Query
import kotlinx.coroutines.flow.Flow

@Dao
interface AccountDao {
    @Query("SELECT * FROM accounts ORDER BY sort_order ASC, created_at ASC")
    fun observeAll(): Flow<List<AccountEntity>>

    @Query("SELECT * FROM accounts ORDER BY sort_order ASC, created_at ASC")
    suspend fun getAll(): List<AccountEntity>

    @Query("SELECT * FROM accounts WHERE id = :id LIMIT 1")
    suspend fun getById(id: String): AccountEntity?

    @Insert(onConflict = OnConflictStrategy.REPLACE)
    suspend fun upsert(account: AccountEntity)

    @Query("DELETE FROM accounts WHERE id = :id")
    suspend fun deleteById(id: String)

    @Query("UPDATE accounts SET enabled = :enabled WHERE id = :id")
    suspend fun setEnabled(id: String, enabled: Boolean)

    @Query("UPDATE accounts SET alias = :alias WHERE id = :id")
    suspend fun setAlias(id: String, alias: String)

    @Query("UPDATE accounts SET sort_order = :order WHERE id = :id")
    suspend fun setSortOrder(id: String, order: Int)

    @Query("SELECT COALESCE(MAX(sort_order), -1) FROM accounts")
    suspend fun maxSortOrder(): Int
}

@Dao
interface QuotaSnapshotDao {
    @Insert(onConflict = OnConflictStrategy.REPLACE)
    suspend fun insert(snapshot: QuotaSnapshotEntity)

    @Query("SELECT * FROM quota_snapshots WHERE account_id = :accountId ORDER BY fetched_at DESC LIMIT 1")
    suspend fun latest(accountId: String): QuotaSnapshotEntity?

    @Query("SELECT * FROM quota_snapshots WHERE account_id = :accountId ORDER BY fetched_at DESC LIMIT :limit")
    suspend fun recent(accountId: String, limit: Int): List<QuotaSnapshotEntity>

    @Query("DELETE FROM quota_snapshots WHERE account_id = :accountId")
    suspend fun clearForAccount(accountId: String)
}

@Dao
interface UsageRecordDao {
    @Insert(onConflict = OnConflictStrategy.REPLACE)
    suspend fun insert(record: UsageRecordEntity)

    @Query("SELECT * FROM usage_records WHERE account_id = :accountId ORDER BY recorded_at ASC LIMIT :limit")
    suspend fun recent(accountId: String, limit: Int): List<UsageRecordEntity>

    @Query("SELECT * FROM usage_records WHERE account_id = :accountId AND recorded_at >= :since ORDER BY recorded_at ASC")
    suspend fun since(accountId: String, since: Long): List<UsageRecordEntity>

    @Query("DELETE FROM usage_records WHERE account_id = :accountId")
    suspend fun clearForAccount(accountId: String)
}
