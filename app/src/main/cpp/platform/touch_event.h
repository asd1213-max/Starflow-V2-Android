#pragma once

#include <cstdint>

namespace quota {

// 平台无关触摸事件：NativeActivity 与悬浮窗 SurfaceView 都转换成本结构。
enum class TouchAction : int32_t {
    Down = 0,
    Move = 1,
    Up = 2,
    Cancel = 3,
};

struct TouchEvent {
    TouchAction action = TouchAction::Cancel;
    float x = 0;
    float y = 0;
    int32_t pointerId = 0;
};

} // namespace quota
