#include "starflow.h"
#include "imgui_impl_android.h"
#include "imgui_impl_opengl3.h"
#include <android_native_app_glue.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/keycodes.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <vector>
#include <cstdio>
#include <utility>
#include <cfloat>

namespace {
struct App {
    android_app* sys=nullptr;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLSurface surface=EGL_NO_SURFACE;
    EGLContext context=EGL_NO_CONTEXT;
    bool ready=false, focused=false, resumed=false, platform=false, renderer=false;
    int primary=-1;
    starflow::Resources resources;
    starflow::State state;
    std::vector<unsigned char> font;
    bool load(const char* name,std::vector<unsigned char>& out){
        AAsset* asset=AAssetManager_open(sys->activity->assetManager,name,AASSET_MODE_STREAMING);
        if(!asset)return false;
        size_t n=AAsset_getLength(asset),off=0;out.resize(n);
        while(off<n){
            int count=AAsset_read(asset,out.data()+off,n-off);
            if(count<=0)break;
            off+=count;
        }
        AAsset_close(asset);return n&&off==n;
    }
    GLuint texture(const unsigned char* pixels,int width=starflow::W,int height=starflow::H,bool wall=false){
        GLuint name=0;glGenTextures(1,&name);glBindTexture(GL_TEXTURE_2D,name);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,wall?GL_RGB8:GL_RGBA8,width,height,0,wall?GL_RGB:GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        glBindTexture(GL_TEXTURE_2D,0);return name;
    }
    bool init(){
        if(ready)return true;
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if(display==EGL_NO_DISPLAY||!eglInitialize(display,nullptr,nullptr))return false;
        const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,0x0040,
          EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
        EGLConfig cfg;EGLint count=0,format=0;
        if(!eglChooseConfig(display,attrs,&cfg,1,&count)||count<1)return false;
        if(!eglGetConfigAttrib(display,cfg,EGL_NATIVE_VISUAL_ID,&format))return false;
        ANativeWindow_setBuffersGeometry(sys->window,0,0,format);
        const EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        context=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ca);
        surface=eglCreateWindowSurface(display,cfg,sys->window,nullptr);
        if(!context||!surface||!eglMakeCurrent(display,surface,surface,context))return false;
        eglSwapInterval(display,1);
        IMGUI_CHECKVERSION();ImGui::CreateContext();
        auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;
        platform=ImGui_ImplAndroid_Init(sys->window);
        renderer=ImGui_ImplOpenGL3_Init("#version 300 es");
        if(!platform||!renderer||!load("flow.otf",font))return false;
        ImFontConfig fontCfg=starflow::TextConfig();
        resources.font=io.Fonts->AddFontFromMemoryTTF(font.data(),(int)font.size(),28.f,&fontCfg);
        if(!resources.font)return false;
        std::vector<unsigned char> image;
        if(!load("sky.rgba",image)||image.size()!=starflow::Bytes)return false;
        resources.blue=texture(image.data());
        starflow::MakeViolet(image.data(),image.data());
        resources.violet=texture(image.data());
        if(!load("backdrop.rgb",image)||image.size()!=starflow::WallBytes)return false;
        resources.wall=texture(image.data(),starflow::WallW,starflow::WallH,true);
        if(!load("current.bin",image)||!resources.LoadCurrent(image.data(),(int)image.size()))return false;
        if(!load("ornaments.rgba",image)||image.size()!=starflow::AtlasBytes)return false;
        resources.marks=texture(image.data(),starflow::AtlasW,starflow::AtlasH);
        for(int i=0;i<starflow::OilSheets;++i){
            char path[32];std::snprintf(path,sizeof(path),"oil%d.rgba",i);
            if(!load(path,image)||image.size()!=starflow::Bytes)return false;
            resources.oils[i]=texture(image.data());
            if(!resources.oils[i]||glGetError()!=GL_NO_ERROR)return false;
        }
        std::vector<unsigned char> field;
        if(!load("advection.bin",field)||!resources.LoadField(std::move(field),image.data()))return false;
        if(!load("glass.bin",resources.glass)||resources.glass.size()!=starflow::Mx*starflow::My)return false;
        if(!load("edge.bin",resources.edge)||resources.edge.size()!=starflow::EdgeBytes)return false;
        if(!load("glyphs.rgba",image)||image.size()!=starflow::GlyphBytes)return false;
        resources.glyphs=texture(image.data(),starflow::InkWidth,starflow::InkHeight);
        if(!load("bloom.rgba",image)||image.size()!=starflow::BloomBytes)return false;
        resources.bloom=texture(image.data(),starflow::BloomW,starflow::BloomH);
        std::vector<unsigned char> camera;
        if(!load("damped.bin",camera)||!load("petals.bin",image)||!resources.LoadRig(image,camera))return false;
        if(!load("anchors.bin",image)||!resources.LoadAnchors(std::move(image)))return false;
        if(!resources.glyphs||!resources.bloom)return false;
        if(!resources.marks||!resources.blue||!resources.violet||!resources.wall||glGetError()!=GL_NO_ERROR)return false;
        if(!state.initialized)state.enter=0;ready=true;return true;
    }
    void release(){
        ready=false;primary=-1;state.Cancel();
        if(renderer)ImGui_ImplOpenGL3_Shutdown();
        if(platform)ImGui_ImplAndroid_Shutdown();
        platform=renderer=false;
        if(ImGui::GetCurrentContext())ImGui::DestroyContext();
        font.clear();
        if(display!=EGL_NO_DISPLAY){
            GLuint textures[]={(GLuint)resources.blue,(GLuint)resources.violet,(GLuint)resources.wall,(GLuint)resources.marks,(GLuint)resources.bloom,(GLuint)resources.glyphs};
            if(eglGetCurrentContext()!=EGL_NO_CONTEXT){
                glDeleteTextures(6,textures);
                for(auto tex:resources.oils){GLuint n=GLuint(tex);glDeleteTextures(1,&n);}
            }
            eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(surface)eglDestroySurface(display,surface);
            if(context)eglDestroyContext(display,context);
            eglTerminate(display);
        }
        resources={};context=EGL_NO_CONTEXT;surface=EGL_NO_SURFACE;display=EGL_NO_DISPLAY;
    }
    void cancel(){
        primary=-1;state.Cancel();
        if(!ready)return;
        auto& io=ImGui::GetIO();
        io.AddMouseButtonEvent(0,false);io.AddMousePosEvent(-FLT_MAX,-FLT_MAX);
    }
    bool frame(){
        ImGui_ImplOpenGL3_NewFrame();ImGui_ImplAndroid_NewFrame();
        ImVec2 size=ImGui::GetIO().DisplaySize;
        if(size.x<=0||size.y<=0)return true;
        ImGui::NewFrame();starflow::Draw(state,resources);ImGui::Render();
        glViewport(0,0,(int)size.x,(int)size.y);
        glClearColor(.01f,.02f,.055f,1.f);glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        return eglSwapBuffers(display,surface)==EGL_TRUE;
    }
    void fail(){
        __android_log_print(ANDROID_LOG_ERROR,"Starflow","Surface or resource error (EGL %x)",eglGetError());
        release();ANativeActivity_finish(sys->activity);
    }
    void command(int cmd){
        switch(cmd){
        case APP_CMD_INIT_WINDOW: if(sys->window&&!init())fail();break;
        case APP_CMD_TERM_WINDOW: release();break;
        case APP_CMD_GAINED_FOCUS: focused=true;break;
        case APP_CMD_LOST_FOCUS: focused=false;cancel();break;
        case APP_CMD_RESUME:resumed=true;break;
        case APP_CMD_PAUSE:resumed=false;cancel();break;
        }
    }
    int32_t input(AInputEvent* e){
        if(!ready)return 0;
        if(AInputEvent_getType(e)!=AINPUT_EVENT_TYPE_MOTION){
            if(AInputEvent_getType(e)==AINPUT_EVENT_TYPE_KEY&&AKeyEvent_getKeyCode(e)==AKEYCODE_BACK)return 0;
            return ImGui_ImplAndroid_HandleInputEvent(e);
        }
        if((AInputEvent_getSource(e)&AINPUT_SOURCE_TOUCHSCREEN)!=AINPUT_SOURCE_TOUCHSCREEN)
            return ImGui_ImplAndroid_HandleInputEvent(e);
        int raw=AMotionEvent_getAction(e),a=raw&AMOTION_EVENT_ACTION_MASK;
        if(a==AMOTION_EVENT_ACTION_CANCEL){cancel();return 1;}
        size_t idx=(raw&AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        size_t n=AMotionEvent_getPointerCount(e);if(idx>=n)return 1;
        if(a==AMOTION_EVENT_ACTION_DOWN)primary=AMotionEvent_getPointerId(e,idx);
        if(a==AMOTION_EVENT_ACTION_MOVE){
            idx=0;while(idx<n&&AMotionEvent_getPointerId(e,idx)!=primary)++idx;
        }
        if(idx>=n||primary<0||AMotionEvent_getPointerId(e,idx)!=primary)return 1;
        auto&io=ImGui::GetIO();
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMousePosEvent(AMotionEvent_getX(e,idx),AMotionEvent_getY(e,idx));
        if(a==AMOTION_EVENT_ACTION_DOWN)io.AddMouseButtonEvent(0,true);
        if(a==AMOTION_EVENT_ACTION_UP||a==AMOTION_EVENT_ACTION_POINTER_UP){
            io.AddMouseButtonEvent(0,false);primary=-1;
        }
        return 1;
    }
    bool running()const{return ready&&resumed&&focused;}
};
}

void android_main(android_app* sys){
    App a;a.sys=sys;sys->userData=&a;
    sys->onAppCmd=[](android_app* app,int32_t cmd){static_cast<App*>(app->userData)->command(cmd);};
    sys->onInputEvent=[](android_app* app,AInputEvent* e){return static_cast<App*>(app->userData)->input(e);};
    while(!sys->destroyRequested){
        android_poll_source* source=nullptr;
        int result=ALooper_pollOnce(a.running()?0:-1,nullptr,nullptr,(void**)&source);
        if(result>=0&&source)source->process(sys,source);
        if(sys->destroyRequested)break;
        if(a.running()&&result<0&&!a.frame()){
            a.release();
            if(sys->window&&!a.init())a.fail();
        }
    }
    a.release();
}

