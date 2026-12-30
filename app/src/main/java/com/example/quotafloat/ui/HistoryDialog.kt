package com.example.quotafloat.ui

import android.app.AlertDialog
import android.view.LayoutInflater
import android.widget.Button
import android.widget.TextView
import com.example.quotafloat.MainActivity
import com.example.quotafloat.R
import com.example.quotafloat.data.DashboardMath
import com.example.quotafloat.data.model.Account
import com.example.quotafloat.di.AppContainer
import java.util.Locale

class HistoryDialog(
    private val activity: MainActivity,
    private val container: AppContainer,
    private val account: Account,
) {
    private var dialog: AlertDialog? = null
    private lateinit var chart: LineChartView
    private lateinit var stats: TextView
    private lateinit var meta: TextView
    private lateinit var btn7: Button
    private lateinit var btn30: Button

    fun show() {
        val content = LayoutInflater.from(activity).inflate(R.layout.dialog_history, null)
        chart = content.findViewById(R.id.historyChart)
        stats = content.findViewById(R.id.historyStats)
        meta = content.findViewById(R.id.historyMeta)
        btn7 = content.findViewById(R.id.btnRange7)
        btn30 = content.findViewById(R.id.btnRange30)
        content.findViewById<TextView>(R.id.historyTitle).text = "${account.alias} · 历史"
        btn7.setOnClickListener { load(7) }
        btn30.setOnClickListener { load(30) }
        dialog = AlertDialog.Builder(activity, android.R.style.Theme_Material_Dialog_Alert)
            .setView(content)
            .setNegativeButton("关闭", null)
            .create()
        dialog?.show()
        load(7)
    }

    private fun load(days: Int) {
        btn7.alpha = if (days == 7) 1f else 0.45f
        btn30.alpha = if (days == 30) 1f else 0.45f
        stats.text = "正在加载…"
        activity.runAsync({
            val records = container.quotaRepository.history(account.id, days, System.currentTimeMillis())
            DashboardMath.summarizeHistory(records)
        }) { result ->
            val summary = result.getOrNull()
            if (dialog?.isShowing != true) return@runAsync
            if (summary == null) {
                stats.text = "读取历史失败"
                return@runAsync
            }
            chart.setPoints(summary.points)
            val avg = summary.averagePerDay
            val est = summary.estimatedDaysRemaining
            stats.text = when {
                avg == null -> "数据不足，暂无法计算日均消耗与预计可用天数（需要至少 1 天、2 个以上的成功刷新记录）"
                avg <= 0.0 -> "所选区间内暂无消耗"
                est != null -> String.format(Locale.getDefault(), "日均消耗：%.2f %s    预计可用：%.1f 天", avg, summary.currency, est)
                else -> String.format(Locale.getDefault(), "日均消耗：%.2f %s    余额未下降，暂不估算可用天数", avg, summary.currency)
            }
            meta.text = "区间：近${days}天 · 数据点：${summary.points.size} 个"
        }
    }
}
