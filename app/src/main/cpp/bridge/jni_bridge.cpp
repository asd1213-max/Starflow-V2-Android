#include <android/log.h>
#include <android/asset_manager_jni.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <algorithm>
#include <string>

#include "platform/render_core.h"
#include "platform/touch_event.h"
#include "ui_state/app_state.h"
#include "ui_state/ui_state_json.h"

namespace {

constexpr const char* kLogTag = "QuotaFloat";

std::string toString(JNIEnv* env, jstring value) {
    if (!value) return {};
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) return {};
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

struct OverlayHandle {
    quota::RenderCore* core = nullptr;
    ANativeWindow* window = nullptr;
};

} // namespace

// JNI 桥（状态快照 ↓ / 事件队列 ↑）。
// Kotlin 侧对应 com.example.quotafloat.bridge.NativeBridge（阶段③创建）。
extern "C" {

// 接收 Kotlin 推送的 UiState JSON；解析失败返回 JNI_FALSE 且保留旧快照。
JNIEXPORT jboolean JNICALL
Java_com_example_quotafloat_bridge_NativeBridge_nativeSetUiState(JNIEnv* env, jobject, jstring json) {
    std::string text = toString(env, json);
    if (text.empty()) return JNI_FALSE;
    std::string error;
    bool ok = quota::applyUiStateJson(text, quota::AppState::instance().uiState, &error);
    if (!ok) {
        // 仅记录错误原因，不记录完整 JSON（可能包含账号信息）。
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "nativeSetUiState rejected: %s", error.c_str());
        return JNI_FALSE;
    }
    return JNI_TRUE;
}

// Kotlin 轮询消费原生事件队列，返回 JSON 数组字符串（空队列为 "[]"）。
JNIEXPORT jstring JNICALL
Java_com_example_quotafloat_bridge_NativeBridge_nativePollEvents(JNIEnv* env, jobject) {
    std::vector<quota::UiEvent> events = quota::AppState::instance().events.drain();
    std::string json = quota::eventsToJson(events);
    return env->NewStringUTF(json.c_str());
}

// ---- 阶段⑤：悬浮窗 SurfaceView 渲染桥（所有调用必须在 GL 渲染线程） ----
JNIEXPORT jlong JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeInit(JNIEnv* env, jobject, jobject surface, jobject assetManager) {
    if (!surface || !assetManager) return 0;
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) return 0;
    AAssetManager* assets = AAssetManager_fromJava(env, assetManager);
    if (!assets) {
        ANativeWindow_release(window);
        return 0;
    }
    quota::AppState& state = quota::AppState::instance();
    auto* core = new quota::RenderCore(state.uiState, state.events);
    if (!core->init(window, assets)) {
        core->destroy();
        delete core;
        ANativeWindow_release(window);
        return 0;
    }
    int w = ANativeWindow_getWidth(window);
    int h = ANativeWindow_getHeight(window);
    if (w > 0 && h > 0) core->resize(w, h);
    auto* handle = new OverlayHandle{core, window};
    return reinterpret_cast<jlong>(handle);
}

JNIEXPORT void JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeResize(JNIEnv*, jobject, jlong handle, jint width, jint height) {
    auto* h = reinterpret_cast<OverlayHandle*>(handle);
    if (h && h->core) h->core->resize(width, height);
}

JNIEXPORT void JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeTouch(
        JNIEnv*, jobject, jlong handle, jint action, jfloat x, jfloat y, jint pointerId) {
    auto* h = reinterpret_cast<OverlayHandle*>(handle);
    if (!h || !h->core) return;
    quota::TouchEvent event;
    event.action = static_cast<quota::TouchAction>(std::clamp(static_cast<int>(action), 0, 3));
    event.x = x;
    event.y = y;
    event.pointerId = pointerId;
    h->core->onTouch(event);
}

JNIEXPORT jfloat JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeRender(JNIEnv*, jobject, jlong handle, jfloat dt) {
    // 返回值：1 正常；0 需要调用方重建渲染器；-1 初始化/已销毁
    auto* h = reinterpret_cast<OverlayHandle*>(handle);
    if (!h || !h->core) return -1.f;
    return h->core->renderFrame(dt) ? 1.f : 0.f;
}

JNIEXPORT void JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeDestroy(JNIEnv*, jobject, jlong handle) {
    auto* h = reinterpret_cast<OverlayHandle*>(handle);
    if (!h) return;
    if (h->core) {
        h->core->destroy();
        delete h->core;
    }
    if (h->window) ANativeWindow_release(h->window);
    delete h;
}

JNIEXPORT void JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeSetClosed(JNIEnv*, jobject, jlong handle, jboolean closed) {
    auto* h = reinterpret_cast<OverlayHandle*>(handle);
    if (h && h->core) h->core->setPanelClosed(closed == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_example_quotafloat_bridge_NativeOverlay_nativeFoldDone(JNIEnv*, jobject, jlong handle) {
    auto* h = reinterpret_cast<OverlayHandle*>(handle);
    return (h && h->core && h->core->panelFoldDone()) ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
