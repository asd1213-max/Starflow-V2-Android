#include "platform/render_core.h"

#include "starflow/starflow.h"
#include "starflow/imgui/imgui.h"
#include "starflow/imgui/backends/imgui_impl_android.h"
#include "starflow/imgui/backends/imgui_impl_opengl3.h"
#include "ui_state/event_queue.h"
#include "ui_state/ui_state.h"
#include "ui_state/ui_state_store.h"

#include <android/asset_manager.h>
#include <android/log.h>
#include <android/native_window.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <cfloat>
#include <utility>
#include <vector>

namespace quota {
namespace {

constexpr const char* kLogTag = "QuotaFloat";

void emitEventTrampoline(void* user, int type, const char* target, double value) {
    auto* queue = static_cast<EventQueue*>(user);
    if (!queue) return;
    UiEvent event;
    event.type = static_cast<UiEventType>(type);
    if (target) event.target = target;
    event.value = value;
#ifndef NDEBUG
    // 仅调试构建记录事件名/标识，便于真机排查；Release 不输出。
    __android_log_print(ANDROID_LOG_DEBUG, kLogTag, "ui event type=%d target=%s value=%.3f",
                        type, target ? target : "", value);
#endif
    queue->push(std::move(event));
}

} // namespace

struct RenderCore::Impl {
    ANativeWindow* window = nullptr;
    AAssetManager* assets = nullptr;
    UiStateStore* stateStore = nullptr;
    EventQueue* events = nullptr;

    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    bool ready = false;
    bool platformBackend = false;
    bool rendererBackend = false;
    bool transparent = false;
    int eglFormat = 0;

    int width = 0;
    int height = 0;
    int32_t primaryPointer = -1;

    starflow::Resources resources;
    starflow::State state;
    std::vector<unsigned char> font;
    std::vector<unsigned char> cjkFont;

    bool loadAsset(const char* name, std::vector<unsigned char>& out) {
        AAsset* asset = AAssetManager_open(assets, name, AASSET_MODE_STREAMING);
        if (!asset) return false;
        size_t size = AAsset_getLength(asset);
        size_t offset = 0;
        out.resize(size);
        while (offset < size) {
            int count = AAsset_read(asset, out.data() + offset, size - offset);
            if (count <= 0) break;
            offset += static_cast<size_t>(count);
        }
        AAsset_close(asset);
        return size && offset == size;
    }

    GLuint texture(const unsigned char* pixels, bool wall = false) {
        GLuint name = 0;
        glGenTextures(1, &name);
        glBindTexture(GL_TEXTURE_2D, name);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, wall ? GL_RGB8 : GL_RGBA8,
                     wall ? starflow::WallW : starflow::W,
                     wall ? starflow::WallH : starflow::H, 0,
                     wall ? GL_RGB : GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glBindTexture(GL_TEXTURE_2D, 0);
        return name;
    }

    void cancelInput() {
        primaryPointer = -1;
        state.Cancel();
        if (!ready) return;
        ImGuiIO& io = ImGui::GetIO();
        io.AddMouseButtonEvent(0, false);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    }

    bool init(ANativeWindow* win, AAssetManager* assetManager) {
        if (ready) return true;
        window = win;
        assets = assetManager;
        if (!window || !assets || !stateStore || !events) return false;

        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
            display = EGL_NO_DISPLAY;
            return false;
        }
        const EGLint attrs[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, 0x0040,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint count = 0, format = 0;
        if (!eglChooseConfig(display, attrs, &config, 1, &count) || count < 1 ||
            !eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format)) {
            destroy();
            return false;
        }
        ANativeWindow_setBuffersGeometry(window, 0, 0, format);
        eglFormat = format;
        const EGLint contextAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttrs);
        surface = eglCreateWindowSurface(display, config, window, nullptr);
        if (!context || !surface || !eglMakeCurrent(display, surface, surface, context)) {
            destroy();
            return false;
        }
        eglSwapInterval(display, 1);

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        platformBackend = ImGui_ImplAndroid_Init(window);
        rendererBackend = ImGui_ImplOpenGL3_Init("#version 300 es");
        if (!platformBackend || !rendererBackend || !loadAsset("flow.otf", font)) {
            destroy();
            return false;
        }
        ImFontConfig fontCfg;
        fontCfg.FontDataOwnedByAtlas = false;
        resources.font = io.Fonts->AddFontFromMemoryTTF(font.data(), static_cast<int>(font.size()), 28.f, &fontCfg);
        if (!resources.font) {
            destroy();
            return false;
        }
        // 我方新增：合并开源思源黑体作为 CJK 回退字体（上游 flow.otf 只保留原有文案子集），
        // 仅覆盖常用简体字，保持原字体为主字体、不删改上游素材。
        if (loadAsset("SourceHanSansCN-Regular.otf", cjkFont)) {
            ImFontConfig cjkCfg;
            cjkCfg.MergeMode = true;
            cjkCfg.FontDataOwnedByAtlas = false;
            io.Fonts->AddFontFromMemoryTTF(cjkFont.data(), static_cast<int>(cjkFont.size()), 28.f, &cjkCfg,
                                           io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
        }

        std::vector<unsigned char> image;
        if (!loadAsset("sky.rgba", image) || image.size() != starflow::Bytes) {
            destroy();
            return false;
        }
        resources.blue = texture(image.data());
        starflow::MakeViolet(image.data(), image.data());
        resources.violet = texture(image.data());
        if (!loadAsset("backdrop.rgb", image) || image.size() != starflow::WallBytes) {
            destroy();
            return false;
        }
        resources.wall = texture(image.data(), true);
        if (!loadAsset("current.bin", image) ||
            !resources.LoadCurrent(image.data(), static_cast<int>(image.size()))) {
            destroy();
            return false;
        }
        if (!resources.blue || !resources.violet || !resources.wall || glGetError() != GL_NO_ERROR) {
            destroy();
            return false;
        }

        width = ANativeWindow_getWidth(window);
        height = ANativeWindow_getHeight(window);
        state.enter = 0;
        ready = true;
        return true;
    }

    void destroy() {
        ready = false;
        primaryPointer = -1;
        state.Cancel();
        if (rendererBackend) ImGui_ImplOpenGL3_Shutdown();
        if (platformBackend) ImGui_ImplAndroid_Shutdown();
        platformBackend = rendererBackend = false;
        if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
        font.clear();
        cjkFont.clear();
        if (display != EGL_NO_DISPLAY) {
            GLuint textures[] = {
                static_cast<GLuint>(resources.blue),
                static_cast<GLuint>(resources.violet),
                static_cast<GLuint>(resources.wall)
            };
            if (eglGetCurrentContext() != EGL_NO_CONTEXT) glDeleteTextures(3, textures);
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (surface) eglDestroySurface(display, surface);
            if (context) eglDestroyContext(display, context);
            eglTerminate(display);
        }
        resources = starflow::Resources{};
        context = EGL_NO_CONTEXT;
        surface = EGL_NO_SURFACE;
        display = EGL_NO_DISPLAY;
        window = nullptr;
        assets = nullptr;
        width = height = 0;
        eglFormat = 0;
    }

    bool frame(float dt) {
        if (!ready) return false;
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplAndroid_NewFrame();

        ImGuiIO& io = ImGui::GetIO();
        if (width > 0 && height > 0) {
            io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
            io.DisplayFramebufferScale = ImVec2(1.f, 1.f);
        }
        if (io.DisplaySize.x <= 0 || io.DisplaySize.y <= 0) return true;
        if (dt > 0) io.DeltaTime = dt;

        ImGui::NewFrame();
        std::shared_ptr<const UiState> snapshot = stateStore->get();
        starflow::Draw(state, resources, !transparent, snapshot.get(), &emitEventTrampoline, events);
        ImGui::Render();

        const int viewW = width > 0 ? width : static_cast<int>(io.DisplaySize.x);
        const int viewH = height > 0 ? height : static_cast<int>(io.DisplaySize.y);
        glViewport(0, 0, viewW, viewH);
        if (transparent) {
            glClearColor(0.f, 0.f, 0.f, 0.f);
        } else {
            glClearColor(.01f, .02f, .055f, 1.f);
        }
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        return eglSwapBuffers(display, surface) == EGL_TRUE;
    }
};

RenderCore::RenderCore(UiStateStore& stateStore, EventQueue& events)
    : impl_(std::make_unique<Impl>()) {
    impl_->stateStore = &stateStore;
    impl_->events = &events;
}

RenderCore::~RenderCore() {
    if (impl_) impl_->destroy();
}

bool RenderCore::init(ANativeWindow* window, AAssetManager* assets) {
    return impl_->init(window, assets);
}

void RenderCore::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    impl_->width = width;
    impl_->height = height;
    // 我方修改：旋转/窗口尺寸变化时同步 ANativeWindow 缓冲几何，避免 SurfaceFlinger 按旧竖屏尺寸拒绝缓冲导致黑屏
    if (impl_->ready && impl_->window) {
        ANativeWindow_setBuffersGeometry(impl_->window, width, height, impl_->eglFormat);
    }
}

void RenderCore::onTouch(const TouchEvent& event) {
    if (!impl_->ready) return;
    switch (event.action) {
    case TouchAction::Cancel:
        impl_->cancelInput();
        return;
    case TouchAction::Down:
        impl_->primaryPointer = event.pointerId;
        break;
    case TouchAction::Move:
    case TouchAction::Up:
        if (impl_->primaryPointer < 0 || event.pointerId != impl_->primaryPointer) return;
        break;
    }
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(event.x, event.y);
    if (event.action == TouchAction::Down) io.AddMouseButtonEvent(0, true);
    if (event.action == TouchAction::Up) {
        io.AddMouseButtonEvent(0, false);
        impl_->primaryPointer = -1;
    }
}

bool RenderCore::renderFrame(float dt) {
    return impl_->frame(dt);
}

void RenderCore::destroy() {
    impl_->destroy();
}

void RenderCore::setTransparentBackground(bool transparent) {
    impl_->transparent = transparent;
}

void RenderCore::setPanelClosed(bool closed) {
    impl_->state.closed = closed;
}

bool RenderCore::panelFoldDone() const {
    return impl_->state.fold >= 0.995f;
}

bool RenderCore::ready() const {
    return impl_->ready;
}

int RenderCore::width() const {
    return impl_->width;
}

int RenderCore::height() const {
    return impl_->height;
}

} // namespace quota
