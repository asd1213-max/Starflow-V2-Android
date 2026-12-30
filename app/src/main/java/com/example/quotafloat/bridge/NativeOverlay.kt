package com.example.quotafloat.bridge

import android.content.res.AssetManager
import android.view.Surface

// 悬浮窗渲染桥：对应 cpp/bridge/jni_bridge.cpp 中的 NativeOverlay_* 导出函数。
// 所有方法必须在悬浮窗专用 GL 渲染线程调用。
object NativeOverlay {
    init {
        System.loadLibrary("starflow")
    }

    external fun nativeInit(surface: Surface, assets: AssetManager): Long
    external fun nativeResize(handle: Long, width: Int, height: Int)
    external fun nativeTouch(handle: Long, action: Int, x: Float, y: Float, pointerId: Int)
    external fun nativeRender(handle: Long, dt: Float): Float
    external fun nativeDestroy(handle: Long)
    external fun nativeSetClosed(handle: Long, closed: Boolean)
    external fun nativeFoldDone(handle: Long): Boolean
}
