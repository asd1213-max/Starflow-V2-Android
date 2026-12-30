package com.example.quotafloat.ui

import android.content.Context
import android.graphics.Canvas
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Shader
import android.util.AttributeSet
import android.view.View

class LineChartView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
) : View(context, attrs) {
    private var points: List<Pair<Long, Double>> = emptyList()
    private val density = resources.displayMetrics.density
    private val gridPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0x2B6FA8FF.toInt()
        strokeWidth = 1f * density
    }
    private val linePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFFFD47A.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 2.4f * density
        strokeJoin = Paint.Join.ROUND
        strokeCap = Paint.Cap.ROUND
    }
    private val dotPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFFFE9A9.toInt() }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF9FB4CF.toInt()
        textSize = 12f * density
        textAlign = Paint.Align.CENTER
    }
    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }

    fun setPoints(values: List<Pair<Long, Double>>) {
        points = values
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val w = width.toFloat()
        val h = height.toFloat()
        if (w <= 0f || h <= 0f) return
        val left = 12f * density
        val right = w - 12f * density
        val top = 10f * density
        val bottom = h - 10f * density
        for (i in 0..3) {
            val y = top + (bottom - top) * i / 3f
            canvas.drawLine(left, y, right, y, gridPaint)
        }
        if (points.size < 2) {
            canvas.drawText("暂无足够历史数据", w / 2f, h / 2f, textPaint)
            return
        }
        var minV = points.minOf { it.second }
        var maxV = points.maxOf { it.second }
        if (maxV - minV < 1e-9) {
            maxV += 1.0
            minV -= 1.0
        }
        val chartW = right - left
        val chartH = bottom - top
        val xOf = { i: Int -> left + chartW * i / (points.size - 1).toFloat() }
        val yOf = { v: Double -> bottom - chartH * ((v - minV) / (maxV - minV)).toFloat() }
        val linePath = Path()
        points.forEachIndexed { i, p ->
            val x = xOf(i)
            val y = yOf(p.second)
            if (i == 0) linePath.moveTo(x, y) else linePath.lineTo(x, y)
        }
        val fillPath = Path(linePath).apply {
            lineTo(xOf(points.lastIndex), bottom)
            lineTo(xOf(0), bottom)
            close()
        }
        fillPaint.shader = LinearGradient(
            0f, top, 0f, bottom,
            0x665FB8FF.toInt(), 0x005FB8FF.toInt(),
            Shader.TileMode.CLAMP,
        )
        canvas.drawPath(fillPath, fillPaint)
        canvas.drawPath(linePath, linePaint)
        if (points.size <= 40) {
            points.forEachIndexed { i, p ->
                canvas.drawCircle(xOf(i), yOf(p.second), 2.4f * density, dotPaint)
            }
        }
    }
}
