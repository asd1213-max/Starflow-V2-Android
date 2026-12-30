#pragma once

#include "event_queue.h"
#include "ui_state_store.h"

namespace quota {

// 进程级单例：主界面与悬浮窗共享同一份 UiState 与事件队列。
struct AppState {
    UiStateStore uiState;
    EventQueue events;

    static AppState& instance() {
        static AppState state;
        return state;
    }
};

} // namespace quota
