package com.example.quotafloat.data

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import com.example.quotafloat.MainActivity
import com.example.quotafloat.R
import com.example.quotafloat.data.model.AppSettings
import com.example.quotafloat.di.AppContainer
import java.math.BigDecimal

// 低额度系统通知告警：每账号阈值（账号覆盖或全局默认）+ 冷却时间。
object QuotaAlerts {
    private const val PREFS = "quota_alerts"
    private const val CHANNEL_ID = "quota_alerts"
    private const val COOLDOWN_MS = 30 * 60 * 1000L

    suspend fun checkAndNotify(context: Context, container: AppContainer, settings: AppSettings) {
        if (!settings.alertEnabled) return
        if (Build.VERSION.SDK_INT >= 33 &&
            context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        val accounts = container.accountRepository.listAccounts().filter { it.enabled }
        if (accounts.isEmpty()) return
        ensureChannel(context)
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val now = System.currentTimeMillis()
        for (account in accounts) {
            val snapshot = container.quotaRepository.latestSnapshot(account.id) ?: continue
            val threshold = (account.alertThresholdPercent ?: settings.alertThresholdPercent).toDouble()
            val minWindow = snapshot.windows.mapNotNull { it.remainingPercent }.minOrNull()
            val low = if (minWindow != null) {
                minWindow <= threshold
            } else {
                val totals = snapshot.balances.mapNotNull { it.total }
                totals.isNotEmpty() && totals.fold(BigDecimal.ZERO) { acc, value -> acc + value } <= BigDecimal.ZERO
            }
            if (!low) continue
            val last = prefs.getLong(account.id, 0L)
            if (now - last < COOLDOWN_MS) continue
            prefs.edit().putLong(account.id, now).apply()
            val detail = if (minWindow != null) {
                "剩余额度 ${String.format("%.0f", minWindow)}%（阈值 ${String.format("%.0f", threshold)}%）"
            } else {
                "账户余额不足，请及时充值或检查 Key"
            }
            notify(context, account.id, "${account.alias} 低额度提醒", detail)
        }
    }

    private fun ensureChannel(context: Context) {
        val manager = context.getSystemService(NotificationManager::class.java)
        if (manager.getNotificationChannel(CHANNEL_ID) == null) {
            val channel = NotificationChannel(CHANNEL_ID, "额度告警", NotificationManager.IMPORTANCE_DEFAULT)
            channel.description = "账号余额/额度低于阈值时提醒"
            manager.createNotificationChannel(channel)
        }
    }

    private fun notify(context: Context, accountId: String, title: String, text: String) {
        val intent = PendingIntent.getActivity(
            context,
            2000,
            Intent(context, MainActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
        val notification = Notification.Builder(context, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_starflow)
            .setContentTitle(title)
            .setContentText(text)
            .setAutoCancel(true)
            .setContentIntent(intent)
            .build()
        context.getSystemService(NotificationManager::class.java).notify(3000 + accountId.hashCode(), notification)
    }
}
