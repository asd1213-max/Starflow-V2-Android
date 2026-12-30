package com.example.quotafloat.overlay

import android.content.Context
import android.view.KeyEvent
import android.view.SurfaceView

// 全屏悬浮面板视图：拦截返回键/返回手势 -> 收起面板。
class OverlayPanelView(context: Context) : SurfaceView(context) {
    var onBackPressed: (() -> Unit)? = null

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.keyCode == KeyEvent.KEYCODE_BACK) {
            if (event.action == KeyEvent.ACTION_UP) onBackPressed?.invoke()
            return true
        }
        return super.dispatchKeyEvent(event)
    }
}
