#include <android/log.h>
#include <jni.h>

#include <string>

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

} // extern "C"
