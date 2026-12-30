package com.example.quotafloat.receiver

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.provider.Settings
import com.example.quotafloat.QuotaApp
import com.example.quotafloat.overlay.OverlayService
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch

// 开机自启：设置里开启且已有悬浮窗权限时，重启后尝试恢复悬浮球。
class BootReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_BOOT_COMPLETED) return
        val pending = goAsync()
        CoroutineScope(Dispatchers.IO).launch {
            try {
                val app = context.applicationContext as? QuotaApp ?: return@launch
                val settings = app.container.settingsRepository.settings.first()
                if (settings.bootAutoStart && Settings.canDrawOverlays(context)) {
                    context.startForegroundService(Intent(context, OverlayService::class.java))
                }
            } catch (_: Throwable) {
            } finally {
                pending.finish()
            }
        }
    }
}
