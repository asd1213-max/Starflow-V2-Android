#include "fake_ui_state.h"

#include "app_state.h"
#include "ui_state_json.h"

namespace quota {

const char* fakeUiStateJson() {
    // 阶段②临时假数据：账号/额度均为演示值，阶段③④由 Kotlin 真实推送替换。
    // 文本刻意使用 ASCII，避免超出上游 flow.otf 的子集字形范围。
    return R"JSON({
  "revision": 1,
  "refreshing": false,
  "lastRefreshText": "21:30",
  "accounts": [
    {"id": "deepseek-main", "platform": "DeepSeek", "alias": "Main Key", "primaryValue": "12.34 CNY", "secondaryValue": "granted", "status": 0},
    {"id": "glm-coding", "platform": "GLM Coding", "alias": "Coding Plan", "primaryValue": "72%", "secondaryValue": "5h window", "status": 0},
    {"id": "kimi-main", "platform": "Moonshot", "alias": "Kimi", "primaryValue": "3.20 CNY", "secondaryValue": "low", "status": 1},
    {"id": "siliconflow", "platform": "SiliconFlow", "alias": "Default", "primaryValue": "0.85 CNY", "secondaryValue": "alert", "status": 2},
    {"id": "openrouter", "platform": "OpenRouter", "alias": "Credits", "primaryValue": "5.10 USD", "secondaryValue": "error", "status": 3}
  ]
})JSON";
}

bool seedFakeUiStateIfEmpty() {
    AppState& state = AppState::instance();
    if (state.uiState.revision() != 0) return false;
    return applyUiStateJson(fakeUiStateJson(), state.uiState, nullptr);
}

} // namespace quota
