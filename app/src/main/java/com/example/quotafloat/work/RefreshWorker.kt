package com.example.quotafloat.work

import android.content.Context
import androidx.work.BackoffPolicy
import androidx.work.Constraints
import androidx.work.CoroutineWorker
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.NetworkType
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import com.example.quotafloat.QuotaApp
import com.example.quotafloat.data.QuotaAlerts
import kotlinx.coroutines.flow.first
import java.util.concurrent.TimeUnit

// WorkManager 后台兜底刷新：最少 15 分钟一次，失败指数退避。
class RefreshWorker(
    appContext: Context,
    params: WorkerParameters,
) : CoroutineWorker(appContext, params) {
    override suspend fun doWork(): Result {
        val app = applicationContext as? QuotaApp ?: return Result.failure()
        return try {
            val results = app.container.quotaRepository.refreshAll()
            val settings = app.container.settingsRepository.settings.first()
            QuotaAlerts.checkAndNotify(applicationContext, app.container, settings)
            val failed = results.any { it.second.isFailure }
            if (failed) Result.retry() else Result.success()
        } catch (e: Throwable) {
            Result.retry()
        }
    }

    companion object {
        const val UNIQUE_NAME = "quota-periodic-refresh"

        fun schedule(context: Context) {
            val constraints = Constraints.Builder()
                .setRequiredNetworkType(NetworkType.CONNECTED)
                .build()
            val request = PeriodicWorkRequestBuilder<RefreshWorker>(15, TimeUnit.MINUTES)
                .setConstraints(constraints)
                .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 30, TimeUnit.SECONDS)
                .build()
            WorkManager.getInstance(context).enqueueUniquePeriodicWork(
                UNIQUE_NAME,
                ExistingPeriodicWorkPolicy.KEEP,
                request,
            )
        }
    }
}
