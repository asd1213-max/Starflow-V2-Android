package com.example.quotafloat.data

import com.example.quotafloat.data.model.Account
import com.example.quotafloat.data.model.QuotaSnapshot
import com.example.quotafloat.data.model.SnapshotStatus
import com.example.quotafloat.data.model.UsageRecord
import java.math.BigDecimal
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

// 主界面/发布器共用的展示与状态计算（保持 UI 与原生总览一致）。
object DashboardMath {
    data class HistorySummary(
        val points: List<Pair<Long, Double>>,
        val currency: String,
        val averagePerDay: Double?,
        val estimatedDaysRemaining: Double?,
    )

    fun computeStatus(account: Account, snapshot: QuotaSnapshot?, error: String?, threshold: Float): Int {
        if (!account.enabled) return 3
        if (error != null) return 3
        if (snapshot == null) return 3
        if (snapshot.status == SnapshotStatus.Unavailable) return 2
        val minWindow = snapshot.windows.mapNotNull { it.remainingPercent }.minOrNull()
        if (minWindow != null) {
            return when {
                minWindow <= threshold * 0.5 -> 2
                minWindow <= threshold -> 1
                else -> 0
            }
        }
        val totals = snapshot.balances.mapNotNull { it.total }
        if (totals.isEmpty()) return 3
        val sum = totals.fold(BigDecimal.ZERO) { acc, value -> acc + value }
        return if (sum <= BigDecimal.ZERO) 2 else 0
    }

    fun primaryText(snapshot: QuotaSnapshot?): String {
        val balance = snapshot?.balances?.firstOrNull()
        if (balance != null) {
            val total = balance.total?.toPlainString() ?: "--"
            return if (balance.currency.isNotEmpty()) "$total ${balance.currency}" else total
        }
        val minWindow = snapshot?.windows?.mapNotNull { it.remainingPercent }?.minOrNull()
        if (minWindow != null) return "${minWindow.toInt()}%"
        return "--"
    }

    fun statusText(status: Int, enabled: Boolean = true): String = when {
        !enabled -> "已停用"
        status == 0 -> "正常"
        status == 1 -> "偏低"
        status == 2 -> "告警"
        else -> "失效"
    }

    fun formatTime(epochMs: Long): String =
        Instant.ofEpochMilli(epochMs).atZone(ZoneId.systemDefault())
            .format(DateTimeFormatter.ofPattern("HH:mm"))

    fun summarizeHistory(records: List<UsageRecord>): HistorySummary {
        val valid = records.mapNotNull { record ->
            record.totalBalance?.let { value -> Triple(record.recordedAt, value, record.currency ?: "") }
        }
        var average: Double? = null
        var estimate: Double? = null
        if (valid.size >= 2) {
            val first = valid.first()
            val last = valid.last()
            val elapsedDays = (last.first - first.first) / 86_400_000.0
            // 跨度不足 1 天不估算，避免误导
            if (elapsedDays >= 1.0) {
                val consumption = (first.second - last.second) / elapsedDays
                average = consumption
                if (consumption > 0.0 && last.second > 0.0) {
                    estimate = last.second / consumption
                }
            }
        }
        return HistorySummary(
            points = valid.map { it.first to it.second },
            currency = valid.lastOrNull()?.third ?: "",
            averagePerDay = average,
            estimatedDaysRemaining = estimate,
        )
    }
}
