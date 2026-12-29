#include "starflow.h"
#include "reveal.h"
#include "motion.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cfloat>
#include <cstring>
#include <utility>
using namespace ImGui;
namespace starflow {
namespace {
using V=ImVec2;
using Col=ImU32;
constexpr float pi=3.14159265f;
constexpr float R=pi*2;
float sat(float x){return std::clamp(x,0.f,1.f);}
float mix(float a,float b,float k){return a+(b-a)*k;}
float smooth(float a){a=sat(a);return a*a*(3-2*a);}
float follow(float a,float b,float rate,float dt){return mix(a,b,1-std::exp(-dt*rate));}
float len(V a,V b){return std::hypot(a.x-b.x,a.y-b.y);}
unsigned by(float v){return (unsigned)std::clamp(v+.5f,0.f,255.f);}
Col rgb(int color,float a=1){return IM_COL32((color>>16)&255,(color>>8)&255,color&255,by(a*255));}
float hash(int i){
    uint32_t n=uint32_t(i)*1597334677u+3812015801u;
    n=(n^(n>>16))*2246822519u;n=(n^(n>>13))*3266489917u;
    return float(n&65535)/65535.f;
}
struct Label {const char* cn; const char* en;};
constexpr Label effects[]={
    {"流动笔触","Brush Flow"},{"星尘","Star Dust"},{"视差","Parallax"},
    {"星座连线","Sky Lines"},{"云雾","Soft Mist"},{"星芒","Starlight"},
    {"指尖轨迹","Finger Trail"},{"涟漪","Ripples"},{"流星","Meteors"},
    {"辉光","Bloom"},{"浮动","Drift"},{"星轨","Orbits"},
    {"背景暗化","Dim Sky"},{"减少动态","Still Mode"},{"高对比","Contrast"}
};
static_assert(sizeof(effects)/sizeof(Label)==EffectCount);
constexpr Label sliderName[]={{"星尘密度","Star density"},{"流动速度","Flow speed"},{"视差幅度","Tilt depth"},{"画面亮度","Brightness"}};
constexpr Label swatch[]={{"钴蓝","Cobalt"},{"夜幕","Midnight"},{"暮紫","Twilight"}};
constexpr float CX=675, CY=355;
const V nav[]={{307,265},{297,309},{294,353},{296,397},{307,441}};
constexpr float HeaderY=236, HeaderX=885, HeaderStep=32;
constexpr float GridX=563, GridY=280, ColW=145, RowH=32;
constexpr float TrackX=716, TrackW=219;

void glint(ImDrawList* d,V o,float sz,Col color){
    V pts[8];for(int i=0;i<8;i++){
        float a=i*pi/4, r=sz*(i%2?.23f:1.f);
        pts[i]={o.x+cosf(a)*r*.76f,o.y+sinf(a)*r};
    }
    for(int i=0;i<8;i++)d->AddTriangleFilled(o,pts[i],pts[(i+1)%8],color);
}
void halo(ImDrawList*d,V v,float rad,int col,float a){
    for(int i=5;i>0;i--)d->AddCircleFilled(v,rad*i/5,rgb(col,a*(6-i)/16),18);
}
void background(ImDrawList*d,V sz,const State&s,const Resources&sky){
    auto fx=[&](Effect i){return s.opt.on[i];};
    float w=sz.x,h=sz.y,t=s.time,L=fx(Dim)?.43f:1;
    d->AddImage(sky.wall,{0,0},sz,{0,0},{1,1},rgb(fx(Dim)?0x737380:0xffffff));
    if(fx(Mist))for(int j=0;j<12;j++)for(int i=0;i<16;i++){
        auto color=[&](float x,float y){
            return rgb(0xb1ceff,L*(.08f+.08f*sinf(7*x+2.5f*sinf(y*10)+t*.36f)));
        };
        float x=i/16.f,y=j/12.f,r=(i+1)/16.f,b=(j+1)/12.f;
        d->AddRectFilledMultiColor({x*w,y*h},{r*w,b*h},color(x,y),color(r,y),color(r,b),color(x,b));
    }
    // Constellations in the margin, with no permanent overlap on the panel.
    if(fx(Lines)){
        for(int k=0;k<2;k++)for(int i=0;i<8;i++){
            auto pt=[&](int n){return V(w*(k?.88f:0)+w*hash(n+76*k)*.12f,h*(.15f+n*.085f));};
            d->AddLine(pt(i),pt(i+1),rgb(0xa5ceff,.42f*L),1.1f);
            d->AddCircleFilled(pt(i),2.4f,rgb(0xffdc9a,.85f*L));
        }
    }
    if(fx(Orbit)){
        for(int i=0;i<5;i++){
            float r=.89f+i*.036f;
            d->AddEllipse({w*.50f,h*.50f},{w*.58f*r,h*.377f*r},rgb(0x84acff,.23f*L),-.25f+i*.014f,128,1.15f);
        }
    }
    int n=fx(Dust)?int(48+290*s.opt.amount):0;
    for(int i=0;i<n;i++){
        float z=hash(i+405),p=R*hash(i+900),l=.34f+.22f*sinf(t*(.5f+z)+p)+z*.35f;
        float x=w*hash(i+9)+sinf(t*.15f+p)*10*z,y=h*hash(i+568)-cosf(t*.18f+p)*8*z;
        float radius=(.4f+z*z*1.1f)*h/880;
        if(i%27==0&&fx(Star))glint(d,{x,y},radius*3.25f,rgb(0xffe7ba,l*L));
        else d->AddCircleFilled({x,y},std::max(.62f,radius),rgb(i%6?0xa5caff:0xffce7c,l*L),7);
    }
    if(fx(Meteor))for(int k=0;k<3;k++){
        float phase=fmodf(t*.135f+.33f*k+.04f,1.f);
        if(phase>.27f) continue;
        float p=phase/.27f;
        V o{w*(.27f+.3f*k-.24f*p),h*(-.04f+.33f*p)};
        float a=sinf(p*pi)*L;
        for(int j=0;j<22;j++){
            float xx=o.x+w*.004f*j,yy=o.y-h*.0055f*j;
            d->AddLine({xx,yy},{xx+w*.004f,yy-h*.0055f},rgb(0xb3d9ff,a*(1-j/22.f)*.77f),1.6f);
        }
        glint(d,o,4,rgb(0xffecb5,a));
    }
}

float fitFor(V size,float zoom){
    float original=std::min(size.x/1280,size.y/720);
    float mobile=std::min(size.x/969,size.y/488);
    return mix(original,mobile,zoom);
}
V padding(V size,float fit){
    return {std::max(0.f,(size.x-882*fit)*.5f),std::max(0.f,(size.y-433*fit)*.5f)};
}
V origin(V size,float fit,float zoom){
    V border=padding(size,fit);
    return {size.x*.5f+std::min(border.x,35.f*fit*(1-zoom)),
            size.y*.5f-std::min(border.y,5.f*fit*(1-zoom))};
}
} // anonymous namespace

struct StarKey {float frame,scale,x,y;};
struct Arrival { float scale,x,y; };
Arrival opening(float t){
    static constexpr StarKey keys[]={
        {176,1.95f,670,345},{177,1.95f,670,345},{178,1.95f,672,338},
        {179,1.945f,678,340},{180,1.94f,680,346},{181,1.93f,675,352},
        {182,1.92f,670,355},{183,1.915f,663,355},{184,1.91f,659,353},
        {185,1.90f,657,349},{186,1.895f,658,346},{187,1.89f,661,345},
        {188,1.88f,662,347},{189,1.875f,664,350},{190,1.87f,662,356},
        {191,1.86f,657,363},{192,1.85f,648,367},{193,1.84f,642,368},
        {194,1.83f,636,366},{195,1.82f,636,356},{196,1.81f,632,357},
        {200,1.77f,618,358},{205,1.72f,599,360},{210,1.67f,580,360},
        {215,1.62f,563,362},{220,1.565f,546,364},{225,1.52f,531,364},
        {230,1.46f,516,366},{235,1.42f,503,367},{240,1.38f,493,368},
        {245,1.35f,484,369},{250,1.31f,478,369},{255,1.26f,474,369},
        {260,1.21f,474,369},{265,1.16f,478,369},{270,1.10f,485,369},
        {275,1.04f,494,368},{280,1.f,500,367}
    };
    float frame=176+104*sat(t);
    int i=0;
    while(keys[i+1].frame<frame)++i;
    auto a=keys[i],b=keys[i+1];
    float w=sat((frame-a.frame)/(b.frame-a.frame));
    return {mix(a.scale,b.scale,w),mix(a.x,b.x,w),mix(a.y,b.y,w)};
}
V Projection::project(V p)const{
    float x=p.x-CX,y=p.y-CY,k=scale/std::max(.35f,1+x*xTilt/450+y*yTilt/225);
    return {center.x+(xx*x+xy*y)*k,center.y+(yx*x+yy*y)*k};
}
V Projection::inverse(V p)const{
    float d=scale*(xx*yy-yx*xy);
    float u=p.x-center.x,v=p.y-center.y;
    float x=(yy*u-xy*v)/d,y=(xx*v-yx*u)/d;
    float k=1/std::max(.25f,1-x*xTilt/450-y*yTilt/225);
    return {CX+x*k,CY+y*k};
}
// The ink rig is a collection of transparent brush cut-outs and velocity
// lattices, not a movie. Coordinates are uint16, velocities are quarter pixels.
bool Resources::LoadRig(const std::vector<unsigned char>& mesh,const std::vector<unsigned char>& camera){
    petals.clear();track.clear();
    if(mesh.size()<2||camera.size()!=sizeof(float)*MotionSteps*TrackWidth)return false;
    size_t off=0;
    auto get=[&](){int v=mesh[off]+256*mesh[off+1];off+=2;return v;};
    int count=get();if(count<2||count>90)return false;
    std::vector<Petal> fresh;
    for(int i=0;i<count;++i){
        if(off+22>mesh.size())return false;
        Petal p{get(),get(),get(),get(),get(),get(),get(),get(),get(),get(),get(),{}};
        if(!p.w||!p.h||!p.tw||!p.th||p.u+p.tw>BloomW||p.v+p.th>BloomH||
           p.x+p.w>1280||p.y+p.h>720||p.n<1||p.n>115||p.m<1||p.m>99||
           (!i?p.k!=177:p.k<=fresh.back().k))return false;
        size_t end=off+6*(p.m+1)*(p.n+1);
        if(end>mesh.size())return false;
        p.travel.assign(mesh.begin()+off,mesh.begin()+end);off=end;
        fresh.push_back(std::move(p));
    }
    if(off!=mesh.size()||fresh.back().k!=240)return false;
    std::vector<float> poses(MotionSteps*TrackWidth);
    std::memcpy(poses.data(),camera.data(),camera.size());
    for(float x:poses)if(!std::isfinite(x))return false;
    petals.swap(fresh);track.swap(poses);
    return true;
}
bool Resources::LoadAnchors(std::vector<unsigned char> data){
    if(data.size()!=MotionSteps*AnchorCount*2)return false;
    anchors=std::move(data);
    return true;
}
ImVec2 Resources::offset(float tick,int slot)const{
    if(tick<0||slot<0||slot>=AnchorCount||anchors.size()!=MotionSteps*AnchorCount*2)return {};
    float t=std::min(tick,float(MotionSteps-1));
    int k=std::min(int(t),MotionSteps-2),i=(k*AnchorCount+slot)*2;
    auto read=[&](int j){int v=anchors[j];return (v<128?v:v-256)*.125f;};
    auto interp=[&](int j){return mix(read(j),read(j+2*AnchorCount),t-k);};
    return {interp(i),interp(i+1)};
}
float Resources::coverage(float frame,int vertex)const{
    if(edge.size()!=EdgeBytes||frame<228||vertex<0||vertex>=NX*NY)return 0;
    if(frame>=279.999f)return 1;
    float u=frame-228;
    int layer=std::min(51,int(u));
    int n=layer*NX*NY+vertex;
    return mix(edge[n],edge[n+NX*NY],u-layer)*(1.f/255);
}
// Bounds-check once, before exposing any offset to the rendering thread.
bool Resources::LoadField(std::vector<unsigned char> bytes,const unsigned char* rgba){
    if(!rgba||bytes.size()<8)return false;
    size_t pos=0;
    auto next=[&](){auto v=int(bytes[pos])+int(bytes[pos+1])*256;pos+=2;return v;};
    if(next()!=Mx||next()!=My||next()!=OilSheets*4)return false;
    int n=next();
    if(n<2||n>80)return false;
    std::vector<Brush> loaded;
    for(int i=0;i<n;++i){
        if(pos+10>bytes.size())return false;
        Brush t{next(),next(),next(),next(),next(),pos};
        if(t.a>=OilSheets*4||t.b>=OilSheets*4||!t.count||t.count>64||
           t.left>t.right||t.right>=MotionSteps||(i&&t.left<loaded.back().right))return false;
        pos+=size_t(t.count+1)*FieldBytes;
        if(pos>bytes.size())return false;
        loaded.push_back(t);
    }
    if(pos!=bytes.size()||loaded.front().left!=0||loaded.back().right!=MotionSteps-1)return false;
    for(int y=0;y<My;++y)for(int x=0;x<Mx;++x){
        int offset=4*(std::min(y*6,449)*W+std::min(x*6,899));
        matte[y*Mx+x]=rgba[offset+3];
    }
    // Pigment moves; the silhouette is the plate's, not the fluid's.
    // Anchor a narrow ring of nodes along every transparent contour.
    for(int y=1;y<My-1;++y)for(int x=1;x<Mx-1;++x){
        int v=y*Mx+x;
        int a=std::min({matte[v],matte[v-Mx],matte[v+Mx],matte[v-1],matte[v+1]});
        mobility[v]=smooth((a-70)/176.f);
    }
    strips.swap(loaded);advection.swap(bytes);
    return true;
}
const Brush& Resources::brush(float frame)const{
    if(frame<14.5f)return strips.front();
    auto it=std::lower_bound(strips.begin(),strips.end(),frame,
        [](const Brush& b,float t){return b.right<t;});
    return it==strips.end()?strips.back():*it;
}
float Resources::wet(float frame,float x,float y)const{
    int i=std::min(int(x),NX-2),j=std::min(int(y),NY-2);
    auto row=[&](int off){return mix(coverage(frame,off),coverage(frame,off+1),x-i);};
    return mix(row(NX*j+i),row(NX*j+i+NX),y-j);
}

static Projection calibrated(const float* val,V center,float scale){
    return {{center.x+val[2]*scale,center.y+val[5]*scale},scale,
            val[6],val[7],val[0],val[1],val[3],val[4]};
}
// The controls sit above the pigment. Parallax between these planes is
// as large as one full row; inversion for hit testing uses both transforms.
Projection Instruments(const State& s){
    if(s.closed)return {{CX,CY},1,0,0};
    if(s.enter<1){
        if(s.enter>.71f&&s.camera[8]>.4f)return calibrated(s.camera+8,{CX,CY},1);
        return {{CX,CY},1,0,0};
    }
    if(s.demo>=0||s.landing)return calibrated(s.camera+8,{CX,CY},1);
    float tx=s.tiltX,ty=s.tiltY;
    return {{CX+tx*278,CY+ty*467},1,0,0,1,-tx*.13f,0,1};
}

Projection Layout(const State&s,V size){
    float fit=fitFor(size,s.zoom);
    V center=origin(size,fit,s.zoom);
    center.x+=s.dx;center.y+=s.dy+(s.opt.on[Float]?3.2f*fit*sinf(s.time*1.25f):0);
    if(s.enter<1&&!s.closed){
        if(s.enter>=57.f/104&&s.camera[0]>.4f)return calibrated(s.camera,center,fit);
        auto a=opening(s.enter);
        return {{center.x+(a.x-CX+175*a.scale)*fit,center.y+(a.y-CY-12*a.scale)*fit},
                fit*a.scale,0,0};
    }
    float tx=s.tiltX,ty=s.tiltY,z=1;
    float depth=std::abs(tx)+std::abs(ty);
    float room=std::min(std::min(center.x,size.x-center.x)/(430*fit),
                        std::min(center.y,size.y-center.y)/(205*fit));
    float guard=std::min(1.f,(1-depth-.016f)*room);
    if(s.demo>=0||s.landing){
        return calibrated(s.camera,center,fit);
    }
    // Projective foreshortening plus roll from coupled pitch and yaw.
    return {center,fit*guard*z,tx,ty,1-2.46f*tx*tx,0,-10.2f*tx*ty,1-9.6f*ty*ty};
}
bool Resources::LoadCurrent(const unsigned char* data,int bytes){
    points.clear();triangles.clear();
    if(!data||bytes!=FlowBytes)return false;
    // Compact only nonzero quads and their one-vertex border. Works with
    // GLES3's 16-bit indices, also while blending between two palettes.
    std::vector<int> slot(NX*NY,-1);
    auto add=[&](int i){
        if(slot[i]<0){
            const unsigned char*p=data+i*Stride;
            FlowPoint v;float x=(i%NX)*4.5f,y=(i/NX)*4.5f;
            v.at={225+x,130+y};v.weight=p[0]/255.f;
            for(int k=0;k<Keys;k++){
                float du=p[0]?(p[1+2*k]-128)/3.f:0;
                float dv=p[0]?(p[2+2*k]-128)/3.f:0;
                v.uv[k]={(x+du)/900,(y+dv)/450};
            }
            slot[i]=(int)points.size();points.push_back(v);
        }
        triangles.push_back((ImDrawIdx)slot[i]);
    };
    for(int y=0;y<NY-1;y++)for(int x=0;x<NX-1;x++){
        int i=y*NX+x,j=i+NX;
        if(data[i*Stride]|data[(i+1)*Stride]|data[j*Stride]|data[(j+1)*Stride]){
            add(i);add(i+1);add(j+1);add(i);add(j+1);add(j);
        }
    }
    if(points.empty()||points.size()>11200){points.clear();triangles.clear();return false;}
    return true;
}
namespace {
struct Panel {
    ImDrawList*d; ImFont*f; float scale,alpha=1;
    V p(float x,float y)const{return {(x-225)*scale,(y-130)*scale};}
    Col c(int col,float a=1)const{return rgb(col,a*alpha);}
    void line(float x,float y,float X,float Y,int col,float w=1,float a=1){
        d->AddLine(p(x,y),p(X,Y),c(col,a),w*scale);
    }
    void box(float x,float y,float w,float h,int col,float a,float rad){
        d->AddRectFilled(p(x,y),p(x+w,y+h),c(col,a),rad*scale);
    }
    void rect(float x,float y,float w,float h,int col,float a,float rad,float width=1){
        d->AddRect(p(x,y),p(x+w,y+h),c(col,a),rad*scale,width*scale);
    }
    void dot(float x,float y,float rad,int col,float a=1){
        d->AddCircleFilled(p(x,y),rad*scale,c(col,a),26);
    }
    void ring(float x,float y,float rad,int col,float a=1,float width=1){
        d->AddCircle(p(x,y),rad*scale,c(col,a),36,width*scale);
    }
    void text(float x,float y,const char*str,float size,int col,float a=1,float align=0,float maxW=999){
        float h=std::max(6.f,roundf(size*scale));
        float width=f->CalcTextSizeA(h,FLT_MAX,0,str).x;
        if(width>maxW*scale)h=std::max(5.f,h*maxW*scale/width);
        V b=f->CalcTextSizeA(h,FLT_MAX,0,str),q=p(x,y);
        q.x-=b.x*align;q.y-=h*.5f;
        int start=d->VtxBuffer.Size;
        d->PushDrawFlag(ImDrawFlags_TextNoPixelSnap,true);
        d->AddText(f,h,{q.x+.34f*scale,q.y+1*scale},c(0x01081d,.65f*a),str);
        d->AddText(f,h,q,c(col,a),str);
        d->PopDrawFlag();
        if((unsigned char)str[0]<128){
            for(int i=start;i<d->VtxBuffer.Size;i++){auto& v=d->VtxBuffer[i];v.pos.x+=(q.y+h*.52f-v.pos.y)*.13f;}
        }
    }
    // A continuous, feathered ink ground follows the controls, not the
    // moving pigment. Suppress only the crest that can cross the first
    // column. No screen-space filter or additional render target.
    void shade(float opacity,float violet){
        if(opacity<=.001f)return;
        const float xs[]={528,548,568,616,668,740,985,1010,1030};
        const float shade[]={0,.22f,.54f,.54f,.28f,.11f,.11f,.06f,0};
        const float ys[]={257,272,286,437,458,478};
        const float falloff[]={0,.42f,1,1,.46f,0};
        auto color=[&](int i,int j){
            return rgb(0x081637,opacity*shade[i]*falloff[j]*(1+.19f*violet));
        };
        for(int j=0;j<5;++j)for(int i=0;i<8;++i)
            d->AddRectFilledMultiColor(p(xs[i],ys[j]),p(xs[i+1],ys[j+1]),
                color(i,j),color(i+1,j),color(i+1,j+1),color(i,j+1));
    }
    // Tracks and thumbs are independent high-density plates. Endpoints
    // and in-between states share exactly the same silhouette and colour.
    void toggle(float x,float y,float t,int tint=0xffffff){
        t=t<.015f?0:t>.985f?1:t;
        if(t<1)print(x,y,408,252,44,24,1,0,tint);
        if(t>0)print(x,y,456,252,44,24,t,0,tint);
        float k=x+mix(-9,9,t);
        if(t<1)print(k,y,504,252,20,20,1,0,tint);
        if(t>0)print(k,y,528,252,20,20,t,0,tint);
    }
    void icon(int i,float x,float y,float night){
        unsigned v=by(255-38*night);
        print(x,y,408+28*i,224,24,24,1,0,v*0x10101);
    }
    void orbit(float x,float y,float a,float time,float strength){
        float old=alpha;alpha*=a;
        int icon=std::clamp(int((y-265)/44+.5f),0,4);
        float night=icon?0:smooth((.88f-strength)/.48f);
        float k=std::clamp(1-strength,0.f,.64f);
        if(night<1)print(x,y,icon*68,224,64,64,1-night,0,by(255*(icon?1-k:1))*0x10101);
        if(night>0)print(x,y,340,224,64,64,night);
        // Fine flecks move around the ink instead of rotating the icon itself.
        for(int i=0;i<11;i++){
            float t=hash(i)*R+time*.55f;
            float radius=19.2f+2.2f*sinf(i*4.7f+time);
            float u=cosf(t),v=sinf(t),qx=x+radius*u,qy=y+radius*v;
            line(qx,qy,qx-v*(1+hash(i+15)*3),qy+u*2.3f,0xffffba,.8f,
                 strength*(.16f+.13f*sinf(i+time*3)));
        }
        alpha=old;
    }
    ImTextureID glyphs;
    // Only active during unfolding. Subdivide at the two edges of the
    // antialias band, not across a whole row. Coordinates and UVs are cut
    // together so that a half-covered word never stretches into the gap.
    const Reveal* sweep=nullptr;
    enum Plane { Crescent, Title, Body } plane=Body;
    const Resources* res=nullptr;
    float frame=-1;
    V reg(int i)const{return res?res->offset(frame,i):V();}
    // Deform only the range owned by this control. Adjacent glyphs have
    // different depths; UI registration never moves the paper silhouette.
    void move(int first,V delta){
        for(int j=first;j<d->VtxBuffer.Size;j++){
            auto& q=d->VtxBuffer[j].pos;
            q.x+=delta.x*scale;q.y+=delta.y*scale;
        }
    }
    // A thin reflective band follows the curve of the tab strip. Vary
    // its width near the tips, not the scale of the symbols underneath.
    void flash(float power){
        if(power<=.0001f)return;
        constexpr float xs[]={-43,-36,-28,22,29,37};
        constexpr float gains[]={0,.55f,1,1,.56f,0};
        auto point=[&](int i,int j){
            float y=192+10.f*j;
            float center=294+.00162f*(y-353)*(y-353);
            float w=std::sqrt(std::max(0.f,1.f-std::pow(std::max(0.f,std::abs(y-353)-100)/60.f,2.f)));
            auto v=p(center+w*xs[i],y);
            float a=gains[i]*smooth((y-192)/32)*smooth((512-y)/39);
            d->PrimWriteVtx(v,GetFontTexUvWhitePixel(),c(0xffccae,a*power));
        };
        d->PrimReserve(32*5*6,33*6);
        const unsigned first=d->_VtxCurrentIdx;
        for(int j=0;j<32;j++)for(int i=0;i<5;i++){
            unsigned u=first+j*6+i;
            d->PrimWriteIdx(u);d->PrimWriteIdx(u+1);d->PrimWriteIdx(u+7);
            d->PrimWriteIdx(u);d->PrimWriteIdx(u+7);d->PrimWriteIdx(u+6);
        }
        for(int j=0;j<=32;j++)for(int i=0;i<6;i++)point(i,j);
    }
    void scroll(float opacity,int variant){
        if(opacity<.001f)return;
        V a=reg(34),b=reg(35);
        if(b.x==0&&b.y==0)b=a;
        if(std::abs(a.y-b.y)>3)b.y=a.y;
        const int tint=variant==1||variant==5?0xdadac4:0xffffff;
        for(int j=0;j<6;j++){
            float t=(j+.5f)/6;
            float y0=166.f*j/6,y1=166.f*(j+1)/6;
            print(1006+mix(a.x,b.x,t),281+(y0+y1)*.5f+mix(a.y,b.y,t),
                  0,292+y0,16,y1-y0,opacity,0,tint);
        }
    }
    void search(const SearchMotion& m){
        if(m.alpha<=.001f)return;
        float x=303+m.dx,y=220+m.dy;
        float width=m.length-12;
        int u=20+(m.field%2)*180,v=292+(m.field/2)*42;
        print(x+width*.5f,y,u,v,width,38,m.alpha);
        print(x+width+6,y,u+164,v,12,38,m.alpha);
        if(m.candidate>=0)print(485,249.5f,384,292+33*m.candidate,272,29);
    }
    void track(bool speed,float t,float strength){
        if(strength<.001f)return;
        const float y=speed?463:460,w=speed?317:303;
        V a=reg(42),z=reg(43),l=reg(44),r=reg(45);
        int v=speed?462:490;
        print(605+l.x,y+l.y,0,v,80,24,strength);
        print(980+r.x,y+r.y,84,v,46,24,strength);
        // Paint one continuous thin strip, split exactly under the moving
        // thumb. The end caps, thumb and contact centre are not stretched.
        auto strip=[&](float u0,float u1,int slot){
            if(u1-u0<.001f)return;
            int n=std::max(1,int(ceilf((u1-u0)*w/18)));
            for(int j=0;j<n;j++){
                float k=mix(u0,u1,(j+.5f)/n),width=w*(u1-u0)/n;
                float cx=647+w*k,cy=y+mix(a.y,z.y,k);
                if(sweep){
                    float right=std::min(cx+width*.5f,sweep->body);
                    float left=cx-width*.5f;width=right-left;
                    if(width<=0)continue;
                    cx=(left+right)*.5f;
                }
                float x0=cx-width*.5f,x1=cx+width*.5f;
                float u=(210+12*slot)/float(GlyphW);
                d->AddImage(glyphs,p(x0,cy-5),p(x1,cy+5),{u,462.f/GlyphH},{u,472.f/GlyphH},c(0xffffff,strength));
            }
        };
        strip(0,t,speed?0:2);strip(t,1,speed?1:3);
        print(647+w*t,y+mix(a.y,z.y,t),speed?142:166,462,18,18,strength);
    }
    void printCut(float x,float y,float u,float v,float w,float h,float a,int tint){
        const float l=x-.5f*w,top=y-.5f*h;
        float front=plane==Body?sweep->body:plane==Title?sweep->title:1200.f;
        const float soft=.78f;
        float end=std::min(w,front+soft-l);
        if(end<=0)return;
        float limit=std::clamp(front-soft-l,0.f,end);
        float span=plane==Body?32.f:4.f;
        int n=int(ceilf(limit/span)),m=int(ceilf(h/span));
        int cols=n+1+int(end>limit);
        d->PushTexture(glyphs);
        d->PrimReserve((cols-1)*m*6,cols*(m+1));
        unsigned first=d->_VtxCurrentIdx;
        for(int j=0;j<m;j++)for(int i=0;i<cols-1;i++){
            unsigned p=first+j*cols+i,q=p+cols;
            d->PrimWriteIdx(p);d->PrimWriteIdx(p+1);d->PrimWriteIdx(q+1);
            d->PrimWriteIdx(p);d->PrimWriteIdx(q+1);d->PrimWriteIdx(q);
        }
        for(int j=0;j<=m;j++)for(int i=0;i<cols;i++){
            float dx=i>n?end:limit*i/std::max(1,n),dy=h*j/m;
            float k=sat(.5f+(front-l-dx)/(2*soft));
            d->PrimWriteVtx(p(l+dx,top+dy),{(u+dx)/GlyphW,(v+dy)/GlyphH},c(tint,a*k));
        }
        d->PopTexture();
    }
    // Wetness lives on the painting; titles and controls live on the
    // instrument plane. Reproject once here, before the final screen pass.
    // This includes vector marks, Chinese type and rails, not just atlas ink.
    void wetInk(int first,const Resources& res,const Projection& hud){
        if(!sweep)return;
        for(int j=first;j<d->VtxBuffer.Size;j++){
            auto& vertex=d->VtxBuffer[j];
            V q={vertex.pos.x/scale+225,vertex.pos.y/scale+130};
            float k=1;
            if(plane==Crescent)k=sweep->crescent(q.y);
            else q=hud.project(q);
            float wet=res.wet(sweep->tick,std::clamp((q.x-225)/4.5f,0.f,float(NX-1)),
                             std::clamp((q.y-130)/4.5f,0.f,float(NY-1)));
            k*=smooth((wet-.035f)/.70f);
            auto& col=vertex.col;
            col=(col&0xffffffu)|(by((col>>24)*k)<<24);
        }
    }
    void print(float x,float y,float u,float v,float w,float h,float a=1,float turns=0,int tint=0xffffff){
        if(alpha*a<.001f)return;
        if(sweep&&turns==0){printCut(x,y,u,v,w,h,a,tint);return;}
        if(w>42&&turns==0){
            // Subdivide long lines before the final perspective pass. A single
            // pair of affine triangles would slide small letters by up to a pixel.
            int n=int(ceilf(w/32));
            float step=w/n;
            d->PushTexture(glyphs);
            for(int i=0;i<n;i++){
                float x1=x-w*.5f+i*step,u1=u+i*step;
                d->AddImage(glyphs,p(x1,y-h*.5f),p(x1+step,y+h*.5f),
                    {u1/GlyphW,v/GlyphH},{(u1+step)/GlyphW,(v+h)/GlyphH},c(tint,a));
            }
            d->PopTexture();
            return;
        }
        V quad[4];int j=0;
        for(auto dir:{V(-1,-1),V(1,-1),V(1,1),V(-1,1)}){
            float dx=.5f*dir.x*w,dy=.5f*dir.y*h;
            quad[j++]=p(x+dx*cosf(turns)-dy*sinf(turns),y+dx*sinf(turns)+dy*cosf(turns));
        }
        float l=u/GlyphW,r=(u+w)/GlyphW,t=v/GlyphH,b=(v+h)/GlyphH;
        d->AddImageQuad(glyphs,quad[0],quad[1],quad[2],quad[3],{l,t},{r,t},{r,b},{l,b},c(tint,a));
    }
    void blossom(const Resources&res,float enter,int tint){
        if(res.petals.size()<2)return;
        float frame=176+104*enter;
        if(frame>240.001f)return;
        auto a=opening(enter);
        size_t j=0;
        while(j+2<res.petals.size()&&res.petals[j+1].k<frame)++j;
        auto& left=res.petals[j];auto& right=res.petals[j+1];
        float k=sat((frame-left.k)/(right.k-left.k));
        float start=smooth(frame-176);
        d->PushTexture(res.bloom);
        for(int pass=0;pass<2;++pass){
            float v=pass?k:1-k;
            if(v<.0001f)continue;
            auto& q=pass?right:left;
            const int stride=q.n+1;
            d->PrimReserve(q.n*q.m*6,stride*(q.m+1));
            unsigned first=d->_VtxCurrentIdx;
            for(int y=0;y<q.m;y++)for(int x=0;x<q.n;x++){
                unsigned b=first+y*stride+x,n=b+stride;
                d->PrimWriteIdx(b);d->PrimWriteIdx(b+1);d->PrimWriteIdx(n+1);
                d->PrimWriteIdx(b);d->PrimWriteIdx(n+1);d->PrimWriteIdx(n);
            }
            const auto* motion=q.travel.data()+(pass?0:3);
            for(int y=0;y<=q.m;y++)for(int x=0;x<=q.n;x++,motion+=6){
                float u=x/float(q.n),w=y/float(q.m);
                float fx=q.x+u*q.w+(motion[0]-128)*.25f*(1-v);
                float fy=q.y+w*q.h+(motion[1]-128)*.25f*(1-v);
                float opacity=pass?v:v/std::max(.0001f,1-k*motion[2]/255);
                d->PrimWriteVtx(p(500+(fx-a.x)/a.scale,367+(fy-a.y)/a.scale),
                      {(q.u+u*q.tw)/BloomW,(q.v+w*q.th)/BloomH},c(tint,start*opacity));
            }
        }
        d->PopTexture();
    }
    // Transport the paint in its own coordinates. Each node stores two UV offsets,
    // an optical blend weight and three colour transmissions. No screen-space
    // samples are decoded by the Android application.
    void pigment(const Resources& res,float tick,float power,float light){
        if(res.strips.empty()||alpha<.001f)return;
        const auto& strip=res.brush(tick);
        float step=sat((tick-strip.left)/std::max(1.f,float(strip.right-strip.left)))*strip.count;
        int li=std::min(strip.count-1,int(step));
        const auto* table=res.advection.data()+strip.offset+li*FieldBytes;
        float frac=step-li;
        int passes=(strip.a==strip.b||step<.0001f)?1:2;
        // The two poses meet at a zero-displacement knot. Draw the knot only once.
        bool atEnd=step>=strip.count-.0001f;
        // In the darker palette the small opening beside the crescent
        // transmits the wall rather than becoming black pigment. Preserve
        // the rest of the matte, including the anchored lower-right corner.
        float clear=res.glass.size()==Mx*My?smooth((.91f-light)/.53f):0;
        V drift[3]={reg(46),reg(47),reg(48)};
        for(int pass=atEnd?1:0;pass<(atEnd?2:passes);pass++){
            int tile=pass?strip.b:strip.a;
            int ox=(tile&1)*900,oy=(tile&2)*225;
            d->PushTexture(res.oils[tile/4]);
            d->PrimReserve((Mx-1)*(My-1)*6,Mx*My);
            unsigned first=d->_VtxCurrentIdx;
            for(int y=0;y<My-1;++y)for(int x=0;x<Mx-1;++x){
                unsigned i=first+y*Mx+x,j=i+Mx;
                d->PrimWriteIdx(i);d->PrimWriteIdx(i+1);d->PrimWriteIdx(j+1);
                d->PrimWriteIdx(i);d->PrimWriteIdx(j+1);d->PrimWriteIdx(j);
            }
            for(int y=0;y<My;++y)for(int x=0;x<Mx;++x){
                int v=y*Mx+x;
                auto* values=table+v*8;
                auto get=[&](int i){return mix(values[i],values[i+FieldBytes],frac);};
                float u=std::clamp(6*x+(get(2*pass)-128)*.25f*res.mobility[v],.5f,899.5f);
                float z=std::clamp(6*y+(get(2*pass+1)-128)*.25f*res.mobility[v],.5f,449.5f);
                float k=atEnd?1.f:passes==1?0.f:get(4)/255.f;
                float opacity=power*alpha;
                float transmission=clear>0?1-clear*res.glass[v]/255.f:1.f;
                opacity*=transmission;
                if(tick>=228&&tick<280)opacity*=res.wet(tick,x*4.f/3,y*4.f/3);
                // Straight-alpha, with transmittance of the upper sheet included.
                float b=opacity*k;
                float a=pass?b:opacity*(1-k)/std::max(.0001f,1-b*res.matte[v]*transmission/255.f);
                Col tint=IM_COL32(by(get(5)*light),by(get(6)*light),by(get(7)*light),by(255*a));
                float uY=std::clamp((130+6*y-234)/120.f,0.f,2.f);
                int j=std::min(1,int(uY));
                float local=smooth((554-225-6*x)/206.f);
                float dx=local*mix(drift[j].x,drift[j+1].x,uY-j);
                float dy=local*mix(drift[j].y,drift[j+1].y,uY-j);
                d->PrimWriteVtx(p(225+6*x+dx,130+6*y+dy),{(ox+u)/W,(oy+z)/H},tint);
            }
            d->PopTexture();
        }
    }

    void spark(float t,const Projection& map,V size,float zoom){
        if(t<=276.01f||t>=280.f)return;
        struct Point {float x,y,energy;};
        static constexpr Point tip[]={{870,461,0},{901,461,.84f},{940,459,1.f},{972,452,1.f},{972,452,0}};
        int i=std::clamp(int(t)-276,0,3);
        float f=t-(i+276);
        auto& a=tip[i];auto& b=tip[i+1];
        float cx=mix(a.x,b.x,f),cy=mix(a.y,b.y,f);
        V center=origin(size,scale,zoom);
        V q=map.inverse({center.x+(cx-CX)*scale,center.y+(cy-CY)*scale});
        float blend=smooth(t-278);
        float amount=mix(a.energy,b.energy,smooth(f));
        print(q.x,q.y,300,460,64,48,amount*(1-blend));
        print(q.x,q.y,368,460,64,48,amount*blend);
    }
    void reveal(const Resources&res,ImTextureID id,int tint,float enter){
        float frame=176+104*enter;
        if(frame<228||res.edge.size()!=EdgeBytes)return;
        d->PushTexture(id);
        d->PrimReserve((NX-1)*(NY-1)*6,NX*NY);
        unsigned first=d->_VtxCurrentIdx;
        for(int y=0;y<NY-1;y++)for(int x=0;x<NX-1;x++){
            unsigned i=first+y*NX+x,j=i+NX;
            d->PrimWriteIdx(i);d->PrimWriteIdx(i+1);d->PrimWriteIdx(j+1);
            d->PrimWriteIdx(i);d->PrimWriteIdx(j+1);d->PrimWriteIdx(j);
        }
        for(int y=0;y<NY;y++)for(int x=0;x<NX;x++){
            float w=res.coverage(frame,y*NX+x);
            d->PrimWriteVtx(p(225+4.5f*x,130+4.5f*y),{x*.0025f,y*.005f},c(tint,w));
        }
        d->PopTexture();
    }

    void layer(ImTextureID id,Col color,float du=.5f,float dv=.5f,float v0=0){
        d->PushTexture(id);
        for(int iy=0;iy<12;iy++)for(int ix=0;ix<24;ix++){
            float u=ix/24.f,v=iy/12.f,U=(ix+1)/24.f,V=(iy+1)/12.f;
            d->AddImage(id,p(225+900*u,130+450*v),p(225+900*U,130+450*V),{u*du,v0+v*dv},{U*du,v0+V*dv},color);
        }
        d->PopTexture();
    }
    void current(const Resources&res,ImTextureID id,int tint,float a,float phase,float enter=1){
        if(a<.001f||res.points.empty())return;
        // Adjacent samples share a motion field. Sample k arrives unwarped
        // before it leaves; at each boundary its neighbour is invisible.
        int tile=int(phase);
        float frac=phase-tile;
        float B=smooth(frac);
        int nv=(int)res.points.size(),ni=(int)res.triangles.size();
        if(d->_VtxCurrentIdx+2*nv>45000u)return;
        d->PushTexture(id);
        for(int pass=0;pass<2;pass++){
            if((pass?B:1-B)<.0001f)continue;
            float k=(1+frac-pass)*4;
            int n=std::min(Keys-2,int(k));float f=k-n;
            int sample=(tile+pass)%4;
            float X=(sample%2)*.5f,Y=(sample/2)*.5f;
            d->PrimReserve(ni,nv);
            unsigned first=d->_VtxCurrentIdx;
            for(ImDrawIdx ix:res.triangles)d->PrimWriteIdx((ImDrawIdx)(first+ix));
            for(const auto&v:res.points){
                float w=v.weight*a*alpha;
                if(enter<1){
                    int x=int((v.at.x-225)/4.5f+.5f),y=int((v.at.y-130)/4.5f+.5f);
                    float q=res.coverage(176+104*enter,y*NX+x);
                    w*=smooth((q-.87f)/.13f)*smooth((104*enter-61)/9);
                }
                float opacity=pass?w*B:w*(1-B)/std::max(.00001f,1-w*B);
                V l=v.uv[n],r=v.uv[n+1];
                d->PrimWriteVtx(p(v.at.x,v.at.y),{X+.5f*sat(mix(l.x,r.x,f)),Y+.5f*sat(mix(l.y,r.y,f))},rgb(tint,opacity));
            }
        }
        d->PopTexture();
    }
};
float remapAround(float t,float pivot,float target){
    t=sat(t);
    return t<pivot?t*target/pivot:target+(t-pivot)*(1-target)/(1-pivot);
}
float footer(float value,bool speed,bool inverse=false){
    float p=speed?.5f:.54f,q=speed?309.f/317:139.f/303;
    return inverse?remapAround(value,q,p):remapAround(value,p,q);
}
float* value(Options&o,int j){return j==0?&o.amount:j==1?&o.speed:j==2?&o.depth:&o.light;}
// Compact pages and detail panels share the same hit-test and effect IDs.
constexpr int groups[][8]={
    {Dust,Trail,Meteor,Float,Orbit,Ripple,Glow,Lines},
    {Star,Parallax,Dust,Glow,Stream,Mist+EffectCount,Contrast+EffectCount,Lines+EffectCount},
    {Stream,Mist,Parallax,Star,Ripple+EffectCount,Trail,Dust+EffectCount,Lines+EffectCount},
    {Dust,Lines,Mist,Trail,Ripple,Meteor,Star,Glow}
};
int tabFor(int page){return page>4?page-4:page;}
int cellFor(int page,int j){
    return page?groups[page-1][j]:j;
}
int locate(V a,int page,bool closed){
    if(closed)return len(a,{690,337})<38?90:-1;
    if(a.x>=307&&a.x<353&&a.y>=201&&a.y<242)return 92;
    if(a.x<345&&a.x>254&&a.y>=243&&a.y<463)return 10+int((a.y-243)/44);
    if(a.y>=215&&a.y<257&&a.x>=HeaderX-16&&a.x<HeaderX+112)
        return 20+int((a.x-HeaderX+16)/HeaderStep);
    if((page==3||page==4)&&a.x>=637&&a.x<973&&a.y>=446&&a.y<=476)
        return page==3?55:54;
    if(a.x>=GridX&&a.x<GridX+3*ColW&&a.y>=GridY-1&&a.y<GridY+5*RowH+1){
        if(page==0)return 30+std::clamp(int((a.y-GridY)/RowH),0,4)*3+int((a.x-GridX)/ColW);
        if(page>0&&page<=4){
            if(a.y>=401)return page==4?80:80+page;
            int j=std::clamp(int((a.y-GridY)/RowH),0,4)*3+int((a.x-GridX)/ColW);
            if(j>=8)return 100;
            return 30+cellFor(page,j)%EffectCount;
        }
        if(page==5)return 50+std::clamp(int((a.y-GridY)/40),0,3);
        if(page==6)return 60+int((a.x-GridX)/ColW);
        if(page==7)return 70+std::clamp(int((a.y-GridY)/40),0,3);
    }
    if(a.x>355&&a.x<1042&&a.y>187&&a.y<492)return 100;
    return -1;
}
void switchPage(State&s,int next){
    if(next==s.page)return;
    s.rapid=s.pageAge<25&&s.previous!=s.page;
    s.pageAge=s.opt.on[Calm]?30:0;
    s.previous=s.page;
    s.page=next;
}
void action(State&s,int id){
    Options&o=s.opt;
    if(id>=10&&id<=14)switchPage(s,id-10);
    if(id>=81&&id<=83)switchPage(s,id-80+4);
    if(id==80){o.zoom=!o.zoom;s.dx=s.dy=0;}
    if(id==20)o.palette=(o.palette+1)%3;
    if(id==21||id==71)o.english=!o.english;
    if(id==22||id==72)s.dx=s.dy=0;
    if(id==23)s.closed=true;
    if(id==92){s.demo=461./30;s.demoEnd=606./30;}
    if(id==90){s.closed=false;s.enter=0;s.fold=0;}
    if(id>=30&&id<30+EffectCount)o.on[id-30]=!o.on[id-30];
    if(id>=60&&id<63)o.palette=id-60;
    if(id==70)o.fixed=!o.fixed;
    if(id==73){o=Options{};s.dx=s.dy=0;switchPage(s,0);}
}
void paintPage(Panel&b,State&s,int specimen=0){
    Options&o=s.opt;
    const auto tr=[&](Label l){return o.english?l.en:l.cn;};
    int label=o.on[Contrast]?0xffffff:0xeaf1ff;
    // Keep exposure changes on the ink, not in five compressed copies
    // of the same string. All 47 captions retain the original sweep, depth
    // and local registration of the page that owns them.
    constexpr int exposure[]={0xffffff,0xeceffb,0xf3f5ff,0xfff4e1,0xfff3d8,0xfff9ef};
    float night=smooth((.90f-s.lighting)/.47f);
    int tint=specimen?exposure[specimen]:int(0xff0000|(by(255-8*night)<<8)|by(255-42*night));
    int metal=specimen?exposure[specimen]:by(255-16*night)*0x10101;
    auto row=[&](float x,float y,float w,int id){
        if(s.held==id)b.box(x,y-14,w,28,0xfce599,.14f,12);
    };
    if(s.page<=4){
        const bool compact=s.page!=0;
        for(int j=0;j<(compact?8:EffectCount);j++){
            int i=cellFor(s.page,j);
            bool inverse=i>=EffectCount;
            i%=EffectCount;
            float x=GridX+(j%3)*ColW,y=GridY+16+(j/3)*RowH;
            float t=inverse?1-s.pos[i]:s.pos[i];
            if(!o.english)row(x+1,y,143,30+i);
            int start=b.d->VtxBuffer.Size;
            if(o.english){
                int run=compact?15+8*(s.page-1)+j:j;
                float ink=1;
                if(b.sweep){
                    float tick=b.sweep->tick;
                    float pool=sat(1-std::abs(tick-262));
                    if(j>=9)ink+=.19f*pool;
                    if(j==3)ink-=.16f*pool;
                    if(j==1)ink-=.13f*sat(1-std::abs(tick-266));
                }
                int u=(run%6)*106,v=(run/6)*28;
                if(b.sweep&&(j==0||j==6)){
                    float first=1-(j==0?.30f:.43f)*sat(1-std::abs(b.sweep->tick-263));
                    b.print(x+18,y,u,v,30,24,first,0,tint);
                    b.print(x+69,y,u+30,v,72,24,1,0,tint);
                }else b.print(x+54,y,u,v,102,24,ink,0,tint);
            }else{
                b.print(x+15,y+1,560,252,16,16,.97f);
                b.text(x+27,y+.7f,tr(effects[i]),18,label,o.on[Contrast]?1:.94f,0,76);
            }
            b.move(start,b.reg(j*2));start=b.d->VtxBuffer.Size;
            b.toggle(x+125,y,t,metal);
            b.move(start,b.reg(j*2+1));
        }
        if(compact&&!o.english){
            constexpr Label links[]={{"调整动态参数","Motion controls"},{"选择画面配色","Choose palette"},{"界面与位置设置","Panel preferences"},{"切换面板大小","Change panel size"}};
            b.text(782,423,tr(links[s.page-1]),17,label,.97f,.5f);
            b.line(867,420,871,423,0xf4d29b,1.1f,.85f);
            b.line(871,423,867,426,0xf4d29b,1.1f,.85f);
        }
    }
    if(s.page==5)for(int i=0;i<4;i++){
        float y=300+40.f*i,t=*value(o,i),x=TrackX+TrackW*t;
        char val[24];std::snprintf(val,sizeof(val),"%d%%",int(t*100+.5f));
        b.text(579,y,tr(sliderName[i]),18,label);
        b.box(TrackX,y-1.6f,TrackW,3.2f,0x718ec7,.61f,1.6f);
        if(t>0)b.box(TrackX,y-1.6f,TrackW*t,3.2f,0xf4c373,1,1.6f);
        halo(b.d,b.p(x,y),b.scale*15,0xf7c368,b.alpha*.52f);
        b.dot(x,y,s.slider==i?7.8f:5.8f,0xffe9a9);
        b.text(989,y,val,17,0xffdf99,1,1);
    }
    if(s.page==6)for(int i=0;i<3;i++){
        float x=GridX+72+i*ColW,y=336;bool sel=o.palette==i;
        int dark[]={0x0a295b,0x060e21,0x302e69},mid[]={0x488ccf,0x284577,0x979add};
        b.box(x-60,285,120,145,dark[i],.67f,18);
        b.rect(x-60,285,120,145,sel?0xffda8c:0x779fca,sel?.95f:.56f,18,sel?1.4f:1);
        for(int j=8;j>=1;j--)b.dot(x,y,4.4f*j,mid[i],.13f);
        for(int j=0;j<18;j++)b.dot(x-48+hash(j+16)*96,y-35+hash(j)*72,.4f+1.1f*hash(j+3),0xe2f3ff,.92f);
        b.dot(x,y,17,0xffda8c);b.dot(x+7,y-5,16,mid[i]);glint(b.d,b.p(x+12,y-6),10*b.scale,b.c(0xfff4c1));
        b.text(x,394,tr(swatch[i]),18,sel?0xffe1a4:label,1,.5f);
        if(sel)b.box(x-9,415,18,2,0xffdd95,1,1);
    }
    if(s.page==7){
        constexpr Label items[]={{"锁定面板位置","Lock position"},{"英文界面","English interface"},{"面板居中","Center panel"},{"恢复默认设置","Restore defaults"}};
        for(int i=0;i<4;i++){
            float y=300+40.f*i;row(570,y,422,i+70);
            b.text(586,y,tr(items[i]),18,label);
            if(i<2)b.toggle(966,y,float(i?o.english:o.fixed));
            else {b.line(963,y-5,969,y,0xffd58a,1.8f);b.line(969,y,963,y+5,0xffd58a,1.8f);}
            if(i!=3)b.line(577,y+20,982,y+20,0x92c5ff,.7f,.21f);
        }
    }
}
} // namespace
void MakeViolet(const unsigned char* p,unsigned char* dst){
    for(int i=0;i<Bytes;i+=4){
        float r=p[i],g=p[i+1],b=p[i+2];
        float cool=sat((b-r)/44.f);
        dst[i]=by(r+cool*(b*.43f+9));dst[i+1]=by(g+cool*(b*.22f+5));
        dst[i+2]=by(b+cool*(b*.17f+13));dst[i+3]=p[i+3];
    }
}
void camera(State& s,const Resources& res,float f){
    f=std::clamp(f,0.f,897.f);
    int i=std::min(MotionSteps-2,int(f));
    const float* key=res.track.data()+TrackWidth*i;
    for(int j=0;j<TrackWidth;j++)s.camera[j]=mix(key[j],key[j+TrackWidth],f-i);
}
void choreography(State&s,const Resources&res,float f){
    f=std::clamp(f,0.f,897.f);
    camera(s,res,f);
    s.closed=false;
    s.fold=float(s.closed);
    s.enter=f<176?1:sat((f-176)/104);
    s.lighting=s.camera[16];
    s.phase=std::fmod(40.f+(f-667.f)/(30*.608f),4.f);
    s.time=f/30;s.crestTime=f;
    int current=0,pre=0;
    float at=-100;
    // Transitions are resampled in seconds, independent of refresh rate.
    struct Cue {int frame,tab;};
    constexpr Cue cues[]={{0,4},{15,0},{305,1},{331,0},{354,1},{361,2},{377,3},{392,4},{515,0}};
    for(auto cue:cues)if(f>=cue.frame){pre=current;current=cue.tab;at=float(cue.frame);}
    s.previous=pre;s.page=current;
    s.rapid=at==354;
    s.pageAge=at<=15?20:f-at;
}
void Draw(State&live,const Resources&res,bool backdrop){
    ImGuiIO&io=GetIO();V sz=io.DisplaySize;
    if(sz.x<20||sz.y<20||!res.font||res.track.size()!=MotionSteps*TrackWidth)return;
    ImDrawList*d=GetForegroundDrawList();
    float dt=std::clamp(io.DeltaTime,.0001f,.0667f);
    bool down=IsMouseDown(0),valid=IsMousePosValid(&io.MousePos),click=IsMouseClicked(0)&&valid;
    // Keep the choreography separate: leaving it restores the user's choices.
    if(live.demo>=0&&(click||live.demo+.000001>=live.demoEnd)){
        live.demo=-1;live.demoEnd=898./30;live.Cancel();click=false;
    }
    bool replay=live.demo>=0;
    State stage;
    float playback=0;
    if(replay){
        float tick=float(live.demo*30);
        if(std::abs(tick-roundf(tick))<.00025f)tick=roundf(tick);
        playback=tick;
        float surface=tick<=14?0:std::max(15.f,tick);
        stage.demo=surface/30.;choreography(stage,res,surface);
        live.demo+=dt;
    }
    State&s=replay?stage:live;
    Options&o=s.opt;
    if(!s.initialized){
        s.initialized=true;
        for(int j=0;j<EffectCount;j++)s.pos[j]=o.on[j]?1.f:0.f;
        s.theme=float(o.palette==2);s.dark=float(o.palette==1);s.zoom=float(o.zoom);
        for(auto&q:s.trail)q=V(-400,-400);
    }
    bool calm=o.on[Calm];
    float step=calm?0:dt*o.speed*2;
    if(!replay){
        s.time+=step;
        if(o.on[Stream]&&s.fold<1){
            s.phase=std::fmod(s.phase+step/.608f,4.f);
            s.crestTime+=step*30;
            if(s.crestTime>=685)s.crestTime=300+std::fmod(s.crestTime-685,385.f);
        }
        // Snap roundoff only. A held camera and a fresh unfold reach
        // exactly the same knot at an integer sample, including landing.
        bool unfolding=s.enter<1&&!calm;
        float tick=std::min(280.f,176+104*s.enter+dt*30);
        if(std::abs(tick-roundf(tick))<.0002f)tick=roundf(tick);
        s.landing=unfolding&&tick==280;
        s.enter=unfolding?(tick-176)/104:1;
        if(unfolding){
            s.crestTime=tick;
            s.phase=std::fmod(40.f+(s.crestTime-667.f)/(30*.608f),4.f);
            camera(s,res,s.crestTime);
            if(click){s.enter=1;s.landing=false;s.crestTime=300;click=false;}
        }
        if(s.enter>=1&&s.crestTime<280)s.crestTime=280;
        s.pageAge=calm?30:std::min(30.f,s.pageAge+dt*30);
        s.pulse=sat(s.pulse+dt*2.06f);
        s.theme=calm?float(o.palette==2):follow(s.theme,float(o.palette==2),12,dt);
        s.dark=calm?float(o.palette==1):follow(s.dark,float(o.palette==1),12,dt);
        float target=(.50f+.50f*o.light/.74f)*(1-.61f*float(o.palette==1));
        if(std::abs(target-s.lightTo)>.0001f){
            s.lightFrom=s.lighting;s.lightTo=target;s.lightT=0;
        }
        s.lightT=calm?1:sat(s.lightT+dt*(s.slider>=0?12:3.20f));
        s.lighting=mix(s.lightFrom,s.lightTo,smooth(s.lightT));
        s.zoom=calm?float(o.zoom):follow(s.zoom,float(o.zoom),15,dt);
        if(std::abs(s.zoom-float(o.zoom))<.001f)s.zoom=float(o.zoom);
    }
    float fit=fitFor(sz,s.zoom);
    V originPt=origin(sz,fit,s.zoom),pad=padding(sz,fit);
    V lo{sz.x*.5f-originPt.x-pad.x,sz.y*.5f-originPt.y-pad.y};
    V hi{lo.x+2*pad.x,lo.y+2*pad.y};
    s.dx=std::clamp(s.dx,lo.x,hi.x);s.dy=std::clamp(s.dy,lo.y,hi.y);
    V mouse=valid?io.MousePos:s.last;
    if(valid)s.last=mouse;
    V paper=Layout(s,sz).inverse(mouse);
    V local=Instruments(s).inverse(paper);
    if(!replay){
        if(click){
            s.held=locate(paper.x<352?paper:local,s.page,s.closed);
            if(s.held==-1&&!s.closed)s.held=91;
            s.press=mouse;s.anchor={s.dx,s.dy};s.wave=mouse;s.pulse=s.hold=0;
            if(s.held>=50&&s.held<=55)s.slider=s.held-50;
            for(auto&q:s.trail)q=mouse;
        }
        if(down&&s.held>=0){
            s.hold+=dt;
            if(s.slider>=4)*value(o,s.slider-4)=footer((local.x-647)/(s.slider==5?317.f:303.f),s.slider==5,true);
            else if(s.slider>=0)*value(o,s.slider)=sat((local.x-TrackX)/TrackW);
            float moved=len(mouse,s.press);
            if((s.held==100||s.held==90)&&!o.fixed&&moved>fit*5)s.drag=true;
            if(s.drag){
                s.dx=std::clamp(s.anchor.x+mouse.x-s.press.x,lo.x,hi.x);
                s.dy=std::clamp(s.anchor.y+mouse.y-s.press.y,lo.y,hi.y);
            }
            if(s.held==14&&s.hold>.5f&&moved<fit*14){
                action(s,80);s.Cancel();
            }else if(s.held==91&&s.hold>.72f&&moved<fit*14){
                s.Cancel();s.demoEnd=898./30;s.demo=0;
            }
        }
        if(IsMouseReleased(0)){
            if(!s.drag&&s.held>=0&&len(mouse,s.press)<=fit*16)action(s,s.held);
            s.Cancel();
        }
        bool tilt=valid&&!s.closed&&s.enter>=1&&o.on[Parallax]&&!o.on[Calm]&&
            ((down&&s.held>=0)||io.MouseSource==ImGuiMouseSource_Mouse);
        float tx=std::clamp((mouse.x-originPt.x-s.dx)/(fit*365),-1.f,1.f);
        float ty=std::clamp((mouse.y-originPt.y-s.dy)/(fit*190),-1.f,1.f);
        float power=tilt?o.depth*(s.slider>=0?.16f:1.f):0;
        s.tiltX=follow(s.tiltX,tx*power*.158f,13,dt);
        s.tiltY=follow(s.tiltY,ty*power*.061f,13,dt);
        if(!tilt&&std::abs(s.tiltX)+std::abs(s.tiltY)<.00015f)s.tiltX=s.tiltY=0;
        s.fold=o.on[Calm]?float(s.closed):sat(s.fold+(s.closed?1.f:-1.f)*dt*4.4f);
        for(int i=0;i<EffectCount;i++)s.pos[i]=follow(s.pos[i],float(o.on[i]),23,dt);
    }
    double pendingDemo=live.demo;
    if(!replay)live.demo=-1;
    float transition=replay?sat((playback-14)/9):1;
    if(transition<.00005f)transition=0;
    if(transition>.99995f)transition=1;
    if(backdrop&&res.wall){
        if(transition<1){
            // The wallpaper belongs to the shot too: the first camera is zoomed.
            d->AddImage(res.wall,{0,0},sz,{.090f,.063f},{.974f,.948f});
            d->AddImage(res.wall,{0,0},sz,{0,0},{1,1},rgb(0xffffff,transition));
        }else background(d,sz,s,res);
    }
    auto renderPanel=[&](State& s,float opacity,bool outgoing){
    Options& o=s.opt;
    Projection map=Layout(s,sz);
    int first=d->VtxBuffer.Size;
    float fold=smooth(s.fold),ease=(1-fold)*opacity;
    Panel b{d,res.font,fit,ease,res.glyphs};
    int heads=-1,paintEnd=-1;
    Projection hud=Instruments(s);
    float f=replay?s.crestTime:-1;
    FocusMotion inspection(f);
    float focus=inspection.cut;
    b.res=&res;b.frame=f;
    SearchMotion query=SearchMotion::sample(f);
    auto motion=PageMotion::sample(s.previous,s.page,s.pageAge,s.rapid);
    if(s.previous>4||s.page>4)motion=PageMotion{};
    if(f>=515&&f<525){
        motion=PageMotion{};
        motion.fromRing=.53f*sat(516-f);
        motion.toRing=knots(std::array<float,4>{.46f,.82f,.96f,1.f},f-515);
    }
    if(fold<1){
        float light=s.lighting;
        int tint=by(255*light)*0x10101;
        float clock=s.crestTime;
        if(replay&&clock>174.f&&clock<176.f)clock=std::min(clock,175.f);
        if(s.enter<1){
            if(s.enter>=57.f/104){
                float k=smooth((104*s.enter-57)/3);
                if(s.theme<.5f)b.pigment(res,clock,k,light);
                else{
                    b.alpha=ease*k;b.reveal(res,res.violet,tint,s.enter);
                    if(s.enter>.595f)b.current(res,res.violet,tint,s.pos[Stream],s.phase,s.enter);
                    b.alpha=ease;
                }
            }
            if(s.enter<=64.001f/104){
                b.alpha=ease*(1-smooth((104*s.enter-60)/4));
                b.blossom(res,s.enter,tint);b.alpha=ease;
            }
        }else{
            if(s.theme<.998f){
                if(!replay&&clock>667){
                    // Rejoin the free-running cycle over 600 ms. Avoid an abrupt
                    // texture reset while a static user is reading the panel.
                    float t=smooth((clock-667)/18);
                    b.pigment(res,667,1,light);
                    b.pigment(res,282+clock-667,t,light);
                }else b.pigment(res,clock,1,light);
            }
            if(s.theme>.002f){
                b.layer(res.violet,b.c(tint,s.theme));
                b.current(res,res.violet,tint,s.pos[Stream]*s.theme,s.phase);
                if(light>1.001f)b.layer(res.marks,b.c(0xffffff,s.theme*sat((light-1)/.17f)),225.f/256,112.f/256,.5f);
            }
        }
        if(s.theme<.5f)b.spark(clock,map,sz,s.zoom);
        Reveal stroke(s.enter);
        float glow=ease*stroke.crescent(265);
        float ink=std::min(1.f,light);
        
        if(s.enter>=1&&!s.landing&&!replay&&(o.on[Glow]||o.on[Dust]))for(auto q:{V(459,251),V(501,367),V(410,338),V(494,214),V(579,222),V(382,314)}){
            float strength=.5f+.5f*sinf(s.time*2.18f+q.x*.68f);
            if(o.on[Glow])halo(d,b.p(q.x,q.y),31*fit,0xffca47,.39f*glow*light);
            if(o.on[Star]){
                halo(d,b.p(q.x,q.y),18*fit,0xffefa2,.23f*glow*light*strength);
                glint(d,b.p(q.x,q.y),fit*(2.2f+strength*4),b.c(0xfffee3,.31f*light*strength*glow));
            }
        }
        if(ease>.001f&&stroke.tick>248){
            // The outgoing orbit is extinguished in place, not slid over other icons.
            int orbitStart=d->VtxBuffer.Size;paintEnd=orbitStart;
            b.sweep=stroke.active()?&stroke:nullptr;
            b.plane=Panel::Crescent;
            b.alpha=ease*inspection.orbit;
            int dst=tabFor(s.page),src=tabFor(s.previous);
            float night=smooth((.9f-light)/.47f);
            for(int i=0;i<5;i++){
                float x=nav[i].x,y=nav[i].y;
                float strength=i==dst?motion.toRing:i==src?motion.fromRing:0;
                if(!o.english&&s.held==10+i)b.dot(x,y,16,0xffffff,.11f);
                if(strength<1){
                    V off=b.reg(36+i);float old=b.alpha;b.alpha*=1-strength;
                    b.icon(i,x+off.x,y+off.y,i?night:0);
                    b.alpha=old;
                }
                if(strength>0){
                    V off=b.reg(41);
                    float clock=stroke.active()||s.landing?s.crestTime/30:s.time;
                    b.orbit(x+off.x,y+off.y,strength,clock,ink);
                }
            }
            b.wetInk(orbitStart,res,hud);
            b.alpha=ease;
            b.flash(inspection.flare);
            heads=d->VtxBuffer.Size;
            b.plane=Panel::Title;
            b.alpha=ease*inspection.controls;
            TitleLight shine(f);
            if(shine.energy>0){
                // A soft, cool wash and a warm highlight. Neither a
                // system pointer nor a copied desktop element is drawn.
                for(int j=6;j>=1;j--){
                    float w=75+3*j,h=10+2.5f*j;
                    b.box(932-w,236-h,2*w,2*h,0x99caff,.0105f*shine.energy,h);
                }
                for(int j=9;j>=1;j--){
                    float radius=5+3.5f*j;
                    b.dot(shine.x,shine.y,radius,0xfff4dd,.022f*shine.energy);
                }
            }
            for(int i=0;i<4;i++){
                V dxy=b.reg(30+i);
                float x=HeaderX+i*HeaderStep+dxy.x,y=HeaderY+dxy.y;
                if(!o.english&&s.held==20+i)b.dot(x,y,11,0xffe9ad,.16f);
                float gain=1;
                if(b.sweep&&i==1)gain=smooth((stroke.tick-259.45f)/3.3f);
                if(b.sweep&&i==3)gain=1-.68f*sat(1-std::abs(stroke.tick-267));
                b.alpha=ease*inspection.controls*gain;
                b.icon(i+5,x,y,night);
            }
            b.alpha=ease;
            b.search(query);
            b.wetInk(heads,res,hud);
            int bodyStart=d->VtxBuffer.Size;
            b.plane=Panel::Body;
            float content=ease*stroke.gain;
            // Vector widgets (including language alternatives and extension
            // pages) share the same cut as the textured runs. The scissor
            // follows the projected front even after moving or zooming.
            bool cut=b.sweep&&stroke.body<1024;
            if(cut){
                auto at=[&](float y){return map.project(hud.project({stroke.body+.8f,y})).x;};
                d->PushClipRect({0,0},{std::max(at(270),at(481)),sz.y},true);
            }
            if(o.on[Contrast]&&content>0){
                b.alpha=content*inspection.controls;
                b.box(554,271,452,178,0x020921,.79f*ease,18);
            }
            else if(!query.empty)b.shade(content*inspection.controls,s.theme);
            content*=inspection.controls;
            if(content>0){
                if(query.empty){
                    b.alpha=content;
                    b.print(787.5f,360.5f,20,420,181,31);
                }else{
                    int page=s.page;
                    if(motion.outgoing>.001f){
                        s.page=s.previous;b.alpha=content*motion.outgoing;
                        int start=d->VtxBuffer.Size;
                        // Retire the footer immediately. Only the old lettering
                        // is in flight; the old slider must not reappear.
                        paintPage(b,s);
                        if(s.page==0&&s.pageAge<1)b.scroll(unit(1-s.pageAge),light<.62f?1:0);
                        if(!replay)b.move(start,{0,motion.lift});
                        s.page=page;
                    }
                    int specimen=query.hits?1:(f>=586&&f<599)?2:0;
                    if(f>=669&&f<741)specimen=f<673?5:f<729?3:4;
                    if(motion.incoming>.001f){
                        b.alpha=content*motion.incoming;
                        paintPage(b,s,specimen);
                        b.alpha=content;
                        if(page==3||page==4){
                            bool speed=page==3;
                            b.track(speed,footer(speed?o.speed:o.amount,speed),motion.rail);
                        }else if(page==0)b.scroll(motion.scroll,specimen?specimen+1:light<.62f?1:0);
                    }else if(page==0&&motion.scroll>.001f){
                        b.alpha=content;b.scroll(motion.scroll,0);
                    }
                }
            }
            if(cut)d->PopClipRect();
            b.wetInk(bodyStart,res,hud);
            b.sweep=nullptr;
        }
    }
    int end=d->VtxBuffer.Size;
    if(fold>0){
        b.alpha=fold;
        halo(d,b.p(690,337),fit*34,0xfccc65,.46f*fold);
        b.dot(690,337,19,0x0d2354);
        b.orbit(690,337,1,s.time,1);
        glint(d,b.p(690,337),fit*11,b.c(0xffdf93));
    }
    for(int j=first;j<d->VtxBuffer.Size;j++){
        V &v=d->VtxBuffer[j].pos;
        if(outgoing){
            auto& vx=d->VtxBuffer[j];
            V q=Layout(stage,sz).inverse(map.project({v.x/fit+225,v.y/fit+130}));
            int x=std::clamp(int((q.x-222)/6),0,Mx-1),y=std::clamp(int((q.y-127)/6),0,My-1);
            float mask=res.matte[y*Mx+x]/255.f;
            float gain=(1-transition)/std::max(.001f,1-mask*transition);
            vx.col=(vx.col&0xffffffu)|(by((vx.col>>24)*gain)<<24);
        }
        if(focus>0&&j<paintEnd){
            float y=v.y/fit+130,x=v.x/fit+225;
            float boundary=345+.0023f*(y-352)*(y-352);
            auto& c=d->VtxBuffer[j].col;
            float coverage=1-focus*smooth((boundary-x+4)/10);
            c=(c&0xffffffu)|(by((c>>24)*coverage)<<24);
        }
        float k=(j<end?fold*.96f:0);
        V q{v.x/fit+225,v.y/fit+130};
        if(heads>=0&&j>=heads&&j<end)q=hud.project(q);
        v=map.project({mix(q.x,690,k),mix(q.y,337,k)});
    }
    };
    if(transition>0&&transition<1){
        State old;old.demo=0;choreography(old,res,0);
        for(int i=0;i<EffectCount;i++)old.pos[i]=float(old.opt.on[i]);
        renderPanel(old,1,true);
    }
    renderPanel(s,transition>0?transition:1,false);
    if(replay&&s.demo*30>884){
        constexpr float opacity[]={0,.089f,.178f,.274f,.362f,.460f,.545f,.626f,.708f,.786f,.850f,.911f,.947f,.977f};
        float t=std::clamp(float(s.demo*30-884),0.f,13.f);int k=std::min(12,int(t));
        d->AddRectFilled({0,0},sz,rgb(0,mix(opacity[k],opacity[k+1],t-k)));
    }
    if(!replay)live.demo=pendingDemo;
    if(o.on[Ripple]&&s.pulse<1&&!o.on[Calm])
        d->AddCircle(s.wave,fit*(6+34*smooth(s.pulse)),rgb(0xffe4a9,.73f*(1-s.pulse)),40,fit*1.4f);
    if(o.on[Trail]&&down&&!o.on[Calm]){
        s.trail[0]=mouse;
        for(int i=1;i<14;i++){
            auto&v=s.trail[i];auto&u=s.trail[i-1];v.x=follow(v.x,u.x,53,dt);v.y=follow(v.y,u.y,53,dt);
            glint(d,v,fit*(6-i*.34f),rgb(0xffdc95,.85f-i*.052f));
        }
    }
}
}
