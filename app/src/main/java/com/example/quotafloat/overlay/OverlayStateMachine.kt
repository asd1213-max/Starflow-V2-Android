package com.example.quotafloat.overlay

import android.os.Handler
import android.os.Looper

enum class OverlayState { BALL, EXPANDING, FULL_PANEL, COLLAPSING }

// 悬浮窗四态状态机：BALL -> EXPANDING -> FULL_PANEL -> COLLAPSING -> BALL。
// 所有窗口参数变更都由 OverlayService 在对应回调里统一执行，避免散落在多处。
class OverlayStateMachine(
    private val listener: Listener,
) {
    interface Listener {
        fun onExpandStart()
        fun onCollapseStart()
        fun onCollapseEnd()
    }

    var state: OverlayState = OverlayState.BALL
        private set

    private val handler = Handler(Looper.getMainLooper())
    private val expandDone = Runnable {
        if (state == OverlayState.EXPANDING) state = OverlayState.FULL_PANEL
    }

    fun onBallClicked(): Boolean {
        if (state != OverlayState.BALL) return false
        state = OverlayState.EXPANDING
        listener.onExpandStart()
        handler.removeCallbacks(expandDone)
        handler.postDelayed(expandDone, EXPAND_ANIMATION_MS)
        return true
    }

    fun requestCollapse(): Boolean {
        return when (state) {
            OverlayState.BALL, OverlayState.COLLAPSING -> false
            OverlayState.EXPANDING, OverlayState.FULL_PANEL -> {
                state = OverlayState.COLLAPSING
                handler.removeCallbacks(expandDone)
                listener.onCollapseStart()
                true
            }
        }
    }

    fun onFoldAnimationDone() {
        if (state == OverlayState.COLLAPSING) {
            state = OverlayState.BALL
            listener.onCollapseEnd()
        }
    }

    fun forceBall() {
        handler.removeCallbacks(expandDone)
        state = OverlayState.BALL
    }

    fun destroy() {
        handler.removeCallbacks(expandDone)
    }

    companion object {
        const val EXPAND_ANIMATION_MS = 650L
    }
}
