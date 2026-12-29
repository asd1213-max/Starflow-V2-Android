#pragma once
#include "imgui.h"
#include <cstdint>
#include <vector>
namespace starflow {
constexpr int W=1800,H=900,Bytes=W*H*4; // four 900x450 paint tiles
constexpr int WallW=1920,WallH=1080,WallBytes=WallW*WallH*3;
constexpr int AtlasW=256,AtlasH=256,AtlasBytes=AtlasW*AtlasH*4;
constexpr int NX=201,NY=101,Keys=9,Stride=1+Keys*2;
constexpr int FlowBytes=NX*NY*Stride,EdgeBytes=NX*NY*53;
constexpr int BloomW=2048,BloomH=2048,BloomBytes=BloomW*BloomH*4;
// Draw/clip in design units. Only the texture upload uses physical texels.
// The small atlas also fits GLES 3 devices with a 2048 texture limit.
constexpr int GlyphW=680,GlyphH=520,GlyphDensity=3;
constexpr int InkWidth=GlyphW*GlyphDensity,InkHeight=GlyphH*GlyphDensity;
constexpr int GlyphBytes=InkWidth*InkHeight*4;
static_assert(InkWidth<=2048 && InkHeight<=2048);
inline ImFontConfig TextConfig(){
    ImFontConfig config;
    config.FontDataOwnedByAtlas=false;
    config.OversampleH=2;
    config.OversampleV=2;
    config.RasterizerMultiply=1.13f;
    return config;
}
constexpr int MotionSteps=898,TrackWidth=17,AnchorCount=49;
constexpr int OilSheets=8,Mx=151,My=76,FieldBytes=Mx*My*8;
struct Brush {int a,b,left,right,count;size_t offset;};
struct Petal {
    int k,x,y,w,h,u,v,tw,th,n,m;
    std::vector<unsigned char> travel;
};
constexpr float Opening=104.f/30;
void MakeViolet(const unsigned char* src,unsigned char* dst);
struct FlowPoint { ImVec2 at;float weight;ImVec2 uv[Keys]; };
struct Resources {
    ImTextureID blue=0,violet=0,wall=0,marks=0,bloom=0,glyphs=0;
    ImFont* font=nullptr;
    std::vector<FlowPoint> points;
    std::vector<ImDrawIdx> triangles;
    std::vector<unsigned char> edge,advection,glass;
    ImTextureID oils[OilSheets]={};
    unsigned char matte[Mx*My]={};
    float mobility[Mx*My]={};
    std::vector<Brush> strips;
    bool LoadField(std::vector<unsigned char> bytes,const unsigned char* rgba);
    const Brush& brush(float frame)const;
    float wet(float frame,float x,float y)const;
    std::vector<Petal> petals;
    std::vector<float> track;
    std::vector<unsigned char> anchors;
    bool LoadAnchors(std::vector<unsigned char> data);
    ImVec2 offset(float tick,int slot)const;
    bool LoadRig(const std::vector<unsigned char>& mesh,const std::vector<unsigned char>& camera);
    float coverage(float frame,int vertex)const;
    bool LoadCurrent(const unsigned char* data,int bytes);
};
enum Effect {
    Stream,Dust,Parallax,Lines,Mist,Star,Trail,Ripple,Meteor,
    Glow,Float,Orbit,Dim,Calm,Contrast,EffectCount
};
struct Options {
    bool on[EffectCount]={true,false,true, false,false,true, false,false,false,
                          false,false,false, false,false,false};
    float amount=.54f,speed=.5f,depth=.67f,light=.74f;
    int palette=0;
    bool english=true,fixed=false,zoom=false;
};
struct State {
    Options opt;
    int page=0,previous=0,held=-1,slider=-1;
    bool closed=false,drag=false,initialized=false,landing=false;
    float tiltX=0,tiltY=0,dx=0,dy=0,enter=0,theme=0,dark=0,zoom=0;
    float pulse=1,time=0,phase=0,fold=0,pos[EffectCount]={},hold=0;
    float lightFrom=1,lightTo=1,lightT=1,lighting=1;
    float pageAge=20;
    bool rapid=false;
    double demo=-1,demoEnd=898./30; // <0: interactive. Otherwise time within the reference choreography.
    float camera[TrackWidth]={};
    float crestTime=176;
    ImVec2 press,last,anchor,wave,trail[14]={};
    void Cancel(){ held=slider=-1;drag=false;hold=0; }
};
struct Projection {
    ImVec2 center;
    float scale,xTilt,yTilt;
    float xx=1,xy=0,yx=0,yy=1;
    ImVec2 project(ImVec2 position)const;
    ImVec2 inverse(ImVec2 screen)const;
};
Projection Instruments(const State& state);
Projection Layout(const State& state,ImVec2 size);
void Draw(State& state,const Resources& resources,bool backdrop=true);
} // namespace starflow
