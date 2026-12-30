#pragma once
#include "imgui.h"
#include <cstdint>
#include <vector>

namespace quota { struct UiState; }
namespace starflow {
// Coordinates are expressed on the 1280 x 720 reference canvas.
// The non-rectangular panel occupies a 900 x 450 transparent subrectangle.
constexpr int W=1800, H=900, Bytes=W*H*4;
constexpr int WallW=640, WallH=360, WallBytes=WallW*WallH*3;
constexpr int NX=201, NY=101, Keys=9, Stride=1+Keys*2;
constexpr int FlowBytes=NX*NY*Stride;
void MakeViolet(const unsigned char* src,unsigned char* dst);

struct FlowPoint {
    ImVec2 at;                        // panel-space position
    float weight;                     // 0 at fixed features and outside the matte
    ImVec2 uv[Keys];                  // integrated positions along a streamline
};
struct Resources {
    ImTextureID blue=0, violet=0, wall=0;
    ImFont* font=nullptr;
    std::vector<FlowPoint> points;
    std::vector<ImDrawIdx> triangles;
    bool LoadCurrent(const unsigned char* data,int bytes);
};
enum Effect {
    Stream, Dust, Parallax, Lines, Mist, Star, Trail, Ripple, Meteor,
    Glow, Float, Orbit, Dim, Calm, Contrast, EffectCount
};
struct Options {
    bool on[EffectCount]={true,false,true, false,false,true, false,false,false,
                          false,false,false, false,false,false};
    float amount=.54f, speed=.5f, depth=.67f, light=.91f;
    int palette=0;
    // 我方修改：默认中文界面（原上游默认英文），仍保留顶栏语言切换
    bool english=false, fixed=false, zoom=false;
};
struct State {
    Options opt;
    int page=0, held=-1, slider=-1;
    bool closed=false, drag=false, initialized=false;
    // 我方新增：设置页本地状态（由 UiState.settings 同步，拖动/切换时即时预览并上报）
    float refreshInterval=5, overlayOpacity=1.f, alertThreshold=15.f;
    bool bootAutoStart=false, preventScreenshot=false, introAnimation=true, alertEnabled=true;
    bool settingsLoaded=false;
    float tiltX=0, tiltY=0, dx=0, dy=0, enter=0, fade=1, theme=0, dark=0, zoom=0;
    float pulse=1, time=0, phase=0, fold=0, pos[EffectCount]={}, tab[5]={};
    ImVec2 press, last, anchor, wave, trail[14]={};
    void Cancel(){ held=slider=-1; drag=false; }
};
struct Projection {
    ImVec2 center;
    float scale,xTilt,yTilt;
    ImVec2 project(ImVec2 position) const;
    ImVec2 inverse(ImVec2 screen) const;
};
Projection Layout(const State& state,ImVec2 size);
// 我方新增：ui 为空时保持上游原样行为；ui 非空时总览页由业务快照驱动。
// onEvent 由渲染层把用户操作放入事件队列（不直接做业务处理）。
using UiEventCallback=void(*)(void* user,int type,const char* target,double value);
void Draw(State& state,const Resources& resources,bool backdrop=true,
          const quota::UiState* ui=nullptr,UiEventCallback onEvent=nullptr,void* user=nullptr);
} // namespace starflow
