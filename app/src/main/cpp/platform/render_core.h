#pragma once

#include <android/asset_manager.h>
#include <android/native_window.h>

#include <memory>

#include "platform/touch_event.h"

namespace quota {

class UiStateStore;
class EventQueue;

// 平台无关渲染核心：负责 EGL/ImGui/OpenGL ES 与星流面板绘制。
// NativeActivity 主界面与悬浮窗 SurfaceView 共用同一套实现，
// 调用方只需提供 ANativeWindow*、AAssetManager*，并驱动以下接口：
//   init(surface, assets) / resize(w, h) / onTouch(event) / renderFrame(dt) / destroy()
// 所有方法都必须在持有该 RenderCore 的渲染线程调用（onTouch 由宿主在渲染线程转发）。
class RenderCore {
public:
    RenderCore(UiStateStore& stateStore, EventQueue& events);
    ~RenderCore();
    RenderCore(const RenderCore&) = delete;
    RenderCore& operator=(const RenderCore&) = delete;

    bool init(ANativeWindow* window, AAssetManager* assets);
    void resize(int width, int height);
    void onTouch(const TouchEvent& event);
    bool renderFrame(float dt);
    void destroy();
    // 我方新增：悬浮窗模式 —— 透明背景且不绘制整屏壁纸，窗口只显示星流面板本身
    void setTransparentBackground(bool transparent);
    // 我方新增：悬浮窗收起动画控制（复用 Starflow 原有 fold 时间轴）
    void setPanelClosed(bool closed);
    bool panelFoldDone() const;

    bool ready() const;
    int width() const;
    int height() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace quota
