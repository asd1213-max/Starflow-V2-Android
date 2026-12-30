package com.example.quotafloat.overlay

import android.content.res.AssetManager
import android.os.Handler
import android.os.Looper
import android.view.Surface
import com.example.quotafloat.bridge.NativeOverlay
import java.util.concurrent.ConcurrentLinkedQueue

// 悬浮窗专用 GL 线程：只做渲染与触摸转发，不碰网络/存储/JNI 回调进 Kotlin。
class OverlayRenderThread(
    private val surface: Surface,
    private val assets: AssetManager,
) : Thread("QuotaOverlayGL") {
    private data class TouchCmd(val action: Int, val x: Float, val y: Float, val pointerId: Int)

    private val touches = ConcurrentLinkedQueue<TouchCmd>()
    @Volatile private var running = true
    @Volatile private var pendingWidth = 0
    @Volatile private var pendingHeight = 0
    @Volatile private var collapseRequested = false
    private var collapsing = false
    private var collapseCallback: (() -> Unit)? = null
    private val mainHandler = Handler(Looper.getMainLooper())

    fun resize(width: Int, height: Int) {
        pendingWidth = width
        pendingHeight = height
    }

    fun touch(action: Int, x: Float, y: Float, pointerId: Int) {
        touches.offer(TouchCmd(action, x, y, pointerId))
    }

    fun shutdown() {
        running = false
    }

    fun requestCollapse(onFolded: () -> Unit) {
        collapseCallback = onFolded
        collapseRequested = true
    }

    override fun run() {
        val handle = try {
            NativeOverlay.nativeInit(surface, assets)
        } catch (e: Throwable) {
            0L
        }
        if (handle == 0L) return
        var last = System.nanoTime()
        try {
            while (running) {
                val w = pendingWidth
                val h = pendingHeight
                if (w > 0 && h > 0) {
                    NativeOverlay.nativeResize(handle, w, h)
                    pendingWidth = 0
                    pendingHeight = 0
                }
                while (true) {
                    val cmd = touches.poll() ?: break
                    NativeOverlay.nativeTouch(handle, cmd.action, cmd.x, cmd.y, cmd.pointerId)
                }
                if (collapseRequested) {
                    collapseRequested = false
                    collapsing = true
                    NativeOverlay.nativeSetClosed(handle, true)
                }
                val now = System.nanoTime()
                var dt = (now - last) / 1_000_000_000f
                last = now
                if (dt <= 0f) dt = 1f / 60f
                val result = try {
                    NativeOverlay.nativeRender(handle, dt)
                } catch (e: Throwable) {
                    -1f
                }
                if (result < 0f) break
                if (collapsing && NativeOverlay.nativeFoldDone(handle)) {
                    collapsing = false
                    val callback = collapseCallback
                    collapseCallback = null
                    mainHandler.post { callback?.invoke() }
                }
                Thread.sleep(4)
            }
        } catch (e: InterruptedException) {
            // 正常退出
        } finally {
            val pending = collapseCallback
            collapseCallback = null
            if (pending != null) mainHandler.post { pending.invoke() }
            try {
                NativeOverlay.nativeDestroy(handle)
            } catch (_: Throwable) {
            }
        }
    }
}
