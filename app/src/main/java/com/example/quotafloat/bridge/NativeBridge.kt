package com.example.quotafloat.bridge

// 与 app/src/main/cpp/bridge/jni_bridge.cpp 的导出函数一一对应。
object NativeBridge {
    init {
        System.loadLibrary("starflow")
    }

    external fun nativeSetUiState(json: String): Boolean

    external fun nativePollEvents(): String
}
