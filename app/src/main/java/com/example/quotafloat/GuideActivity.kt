package com.example.quotafloat

import android.Manifest
import android.app.Activity
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.content.Intent
import android.net.Uri
import android.content.pm.PackageManager
import android.widget.Button
import android.widget.TextView

// 首次启动引导：悬浮窗权限、通知权限、ColorOS 保活设置与权限状态展示。
class GuideActivity : Activity() {
    private lateinit var overlayStatus: TextView
    private lateinit var notifyStatus: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_guide)
        overlayStatus = findViewById(R.id.guideOverlayStatus)
        notifyStatus = findViewById(R.id.guideNotifyStatus)
        findViewById<Button>(R.id.btnGuideOverlay).setOnClickListener {
            try {
                startActivity(
                    Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:$packageName")),
                )
            } catch (_: Throwable) {
            }
        }
        findViewById<Button>(R.id.btnGuideNotify).setOnClickListener {
            if (Build.VERSION.SDK_INT >= 33 &&
                checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
            ) {
                requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 100)
            } else {
                try {
                    startActivity(Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, packageName))
                } catch (_: Throwable) {
                }
            }
        }
        findViewById<Button>(R.id.btnGuideKeepAlive).setOnClickListener {
            try {
                startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:$packageName")))
            } catch (_: Throwable) {
            }
        }
        findViewById<Button>(R.id.btnGuideDone).setOnClickListener {
            getSharedPreferences("app_prefs", MODE_PRIVATE).edit().putBoolean("onboarding_done", true).apply()
            finish()
        }
    }

    override fun onResume() {
        super.onResume()
        val overlay = Settings.canDrawOverlays(this)
        overlayStatus.text = if (overlay) "悬浮窗权限：已授权" else "悬浮窗权限：未授权（点击下方按钮开启）"
        val notify = Build.VERSION.SDK_INT < 33 ||
            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED
        notifyStatus.text = if (notify) "通知权限：已授权" else "通知权限：未授权（用于悬浮窗常驻通知与低额度告警）"
    }
}
