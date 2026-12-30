package com.example.quotafloat.data.db

import android.content.Context
import androidx.room.Database
import androidx.room.Room
import androidx.room.RoomDatabase

@Database(
    entities = [AccountEntity::class, QuotaSnapshotEntity::class, UsageRecordEntity::class],
    version = 1,
    exportSchema = true,
)
abstract class QuotaDatabase : RoomDatabase() {
    abstract fun accountDao(): AccountDao
    abstract fun snapshotDao(): QuotaSnapshotDao
    abstract fun usageRecordDao(): UsageRecordDao

    companion object {
        fun create(context: Context): QuotaDatabase =
            Room.databaseBuilder(context.applicationContext, QuotaDatabase::class.java, "quota.db")
                .build()
    }
}
