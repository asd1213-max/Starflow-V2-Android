#pragma once

#include <string>
#include <vector>

#include "ui_state.h"
#include "ui_state_store.h"

namespace quota {

// 解析 Kotlin 推送的 UiState JSON；失败时不修改 out。
bool parseUiStateJson(const std::string& json, UiState& out, std::string* error = nullptr);

// 解析并写入 store；失败时保留旧快照。
bool applyUiStateJson(const std::string& json, UiStateStore& store, std::string* error = nullptr);

// 调试/测试用：把 UiState 序列化回 JSON。
std::string uiStateToJson(const UiState& state);

// 事件队列 → JSON 数组字符串，供 JNI 返回给 Kotlin。
std::string eventsToJson(const std::vector<UiEvent>& events);

// 稳定事件名（Kotlin 侧按字符串消费）。
const char* eventTypeName(UiEventType type);

} // namespace quota
