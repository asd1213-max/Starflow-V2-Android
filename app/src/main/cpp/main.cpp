#include "platform/render_core.h"
#include "platform/touch_event.h"
#include "ui_state/app_state.h"
#include "ui_state/fake_ui_state.h"

#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>

#include <ctime>
#include <vector>

namespace {

double nowSeconds() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) / 1e9;
}

// NativeActivity 薄宿主：只负责 android_app 生命周期与输入转换，
// 渲染/EGL/ImGui/资源全部交给 quota::RenderCore（悬浮窗路径复用同一实现）。
struct App {
    android_app* sys = nullptr;
    quota::RenderCore renderer{quota::AppState::instance().uiState, quota::AppState::instance().events};
    bool focused = false;
    bool resumed = false;
    double lastFrame = 0;

    void cancelInput() {
        quota::TouchEvent event;
        event.action = quota::TouchAction::Cancel;
        renderer.onTouch(event);
    }

    void resize() {
        if (!sys->window || !renderer.ready()) return;
        int width = ANativeWindow_getWidth(sys->window);
        int height = ANativeWindow_getHeight(sys->window);
        if (width > 0 && height > 0) renderer.resize(width, height);
    }

    void fail() {
        __android_log_print(ANDROID_LOG_ERROR, "QuotaFloat", "Surface or resource error (EGL %x)", eglGetError());
        renderer.destroy();
        ANativeActivity_finish(sys->activity);
    }

    void command(int cmd) {
        switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (sys->window) {
                if (!renderer.init(sys->window, sys->activity->assetManager)) {
                    fail();
                } else {
                    resize();
                }
            }
            break;
        case APP_CMD_TERM_WINDOW:
            renderer.destroy();
            break;
        case APP_CMD_GAINED_FOCUS:
            focused = true;
            break;
        case APP_CMD_LOST_FOCUS:
            focused = false;
            cancelInput();
            break;
        case APP_CMD_RESUME:
            resumed = true;
            lastFrame = nowSeconds();
            break;
        case APP_CMD_PAUSE:
            resumed = false;
            cancelInput();
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONTENT_RECT_CHANGED:
            resize();
            break;
        default:
            break;
        }
    }

    int32_t input(AInputEvent* event) {
        if (!renderer.ready()) return 0;
        const int32_t type = AInputEvent_getType(event);
        if (type != AINPUT_EVENT_TYPE_MOTION) {
            // 面板内不直接使用系统键盘/IME；文本输入统一走 Kotlin 原生对话框。
            // 保留 BACK 键不被消费，交给系统处理。
            if (type == AINPUT_EVENT_TYPE_KEY && AKeyEvent_getKeyCode(event) == AKEYCODE_BACK) return 0;
            return 0;
        }
        if ((AInputEvent_getSource(event) & AINPUT_SOURCE_TOUCHSCREEN) != AINPUT_SOURCE_TOUCHSCREEN) {
            return 0;
        }

        const int raw = AMotionEvent_getAction(event);
        const int action = raw & AMOTION_EVENT_ACTION_MASK;
        const size_t index = (raw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        const size_t count = AMotionEvent_getPointerCount(event);
        if (index >= count) return 1;

        auto send = [&](quota::TouchAction touchAction, size_t pointerIndex) {
            quota::TouchEvent touch;
            touch.action = touchAction;
            touch.pointerId = AMotionEvent_getPointerId(event, pointerIndex);
            touch.x = AMotionEvent_getX(event, pointerIndex);
            touch.y = AMotionEvent_getY(event, pointerIndex);
            renderer.onTouch(touch);
        };

        switch (action) {
        case AMOTION_EVENT_ACTION_DOWN:
            send(quota::TouchAction::Down, index);
            break;
        case AMOTION_EVENT_ACTION_MOVE:
            // 多指时逐个上报，由 RenderCore 只接受主指针；等价于上游的主指针追踪逻辑。
            for (size_t i = 0; i < count; ++i) send(quota::TouchAction::Move, i);
            break;
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            // 非主指针按下：以 Move 上报，RenderCore 会因 pointerId 不匹配而忽略。
            send(quota::TouchAction::Move, index);
            break;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            send(quota::TouchAction::Up, index);
            break;
        case AMOTION_EVENT_ACTION_CANCEL:
            cancelInput();
            break;
        default:
            break;
        }
        return 1;
    }

    bool running() const {
        return renderer.ready() && resumed && focused;
    }
};

} // namespace

void android_main(android_app* sys) {
    App app;
    app.sys = sys;
    sys->userData = &app;
    sys->onAppCmd = [](android_app* state, int32_t cmd) {
        static_cast<App*>(state->userData)->command(cmd);
    };
    sys->onInputEvent = [](android_app* state, AInputEvent* event) {
        return static_cast<App*>(state->userData)->input(event);
    };

    // 阶段②临时：Android 侧还没有 Kotlin 业务层推状态时，先注入假数据驱动总览面板。
    // 阶段③④接入 Kotlin 后，会由 NativeBridge.nativeSetUiState 推送真实状态。
    quota::seedFakeUiStateIfEmpty();
    app.lastFrame = nowSeconds();

    while (!sys->destroyRequested) {
        android_poll_source* source = nullptr;
        int result = ALooper_pollOnce(app.running() ? 0 : -1, nullptr, nullptr, reinterpret_cast<void**>(&source));
        if (result >= 0 && source) source->process(sys, source);
        if (sys->destroyRequested) break;
        if (app.running() && result < 0) {
            double now = nowSeconds();
            float dt = static_cast<float>(now - app.lastFrame);
            app.lastFrame = now;
            if (dt <= 0) dt = 1.f / 60.f;
            if (!app.renderer.renderFrame(dt)) {
                app.renderer.destroy();
                if (sys->window && app.renderer.init(sys->window, sys->activity->assetManager)) {
                    app.resize();
                } else {
                    app.fail();
                }
            }
        }
    }
    app.renderer.destroy();
}
