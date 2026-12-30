#include "starflow.h"
#include "ui_state/ui_state.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cfloat>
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
Col blend(Col a,Col b,float t){
    auto f=[=](int k){return by(mix(float(a>>k&255),float(b>>k&255),sat(t)))<<k;};
    return f(0)|f(8)|f(16)|f(24);
}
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
// 我方新增：顶栏刷新按钮、详情页控制台按钮、历史页 7D/30D 切换的命中区域
constexpr float RefreshX=1013, RefreshY=HeaderY;
constexpr float ConsoleX=848, ConsoleY=274, ConsoleW=140, ConsoleH=24;
constexpr float RangeX=893, RangeY=274, RangeW=44, RangeH=24, RangeGap=8;
constexpr float AddBtnX=868, AddBtnY=272, AddBtnW=120, AddBtnH=26;
constexpr float AlertSliderY=428;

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

V Projection::project(V p)const{
    float x=p.x-CX,y=p.y-CY,k=scale/(1+x*xTilt/450+y*yTilt/225);
    return {center.x+x*k,center.y+y*k};
}
V Projection::inverse(V p)const{
    float x=(p.x-center.x)/scale,y=(p.y-center.y)/scale;
    float k=1/std::max(.25f,1-x*xTilt/450-y*yTilt/225);
    return {CX+x*k,CY+y*k};
}
Projection Layout(const State&s,V size){
    float fit=fitFor(size,s.zoom);
    V center=origin(size,fit,s.zoom);
    center.x+=s.dx;
    center.y+=s.dy+(s.opt.on[Float]?3.2f*fit*sinf(s.time*1.25f):0);
    float depth=std::abs(s.tiltX)+std::abs(s.tiltY);
    // Leave a margin for the near edge on narrow phones or when dragged.
    float room=std::min(std::min(center.x,size.x-center.x)/(430*fit),
                        std::min(center.y,size.y-center.y)/(205*fit));
    float guard=std::min(1.f,(1-depth)*room);
    return {center,fit*(.81f+.19f*smooth(s.enter))*guard,s.tiltX,s.tiltY};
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
    ImDrawList*d; ImFont*f; float scale,alpha=1,shift=0;
    V p(float x,float y)const{return {(x+shift-225)*scale,(y-130)*scale};}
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
        d->AddText(f,h,{q.x+.34f*scale,q.y+1*scale},c(0x01081d,.65f*a),str);
        d->AddText(f,h,q,c(col,a),str);
    }
    void toggle(float x,float y,float t){
        // Brushed almond silhouette, recessed glass and a small moon-shaped thumb.
        V a=p(x-16,y-6.8f),b=p(x+16,y+6.8f);
        d->AddRectFilled(a,b,blend(c(0x153466),c(0x854e20),t),7*scale);
        d->AddRect(a,b,blend(c(0x5273a5),c(0xe5b66a),t),7*scale,1.07f*scale);
        int gl=t>.5f?0xffd86e:0x84b5e2;
        float k=t>.5f?-1.f:1.f;
        for(int i=0;i<2;i++){
            float a=i?1.f:-1.f;
            d->AddBezierCubic(p(x-17*k,y-1*a),p(x-22*k,y+10*a),
                p(x+7*k,y+6*a),p(x+15*k,y+6.8f*a),c(gl,.55f),scale*.85f,12);
        }
        float cx=x+mix(-8.4f,8.4f,t);
        if(t>.03f)halo(d,p(cx,y),13*scale,0xffb82c,.52f*t*alpha);
        dot(cx,y+.5f,6.1f,0x030c27,.7f);
        dot(cx,y,5.7f,0x92b4d9);
        dot(cx,y,5.9f,0xffed9c,t);
        dot(cx-.6f,y-.6f,4.3f,0xfff9cc,.89f*t);
        dot(cx-1.6f,y-1.8f,1.8f,0xffffff,.42f);
    }
    void icon(int i,float x,float y,int ink,float size=1){
        auto seg=[&](float a,float b,float u,float v){
            line(x+a*size,y+b*size,x+u*size,y+v*size,ink,1.5f*size);};
        auto circle=[&](float a,float b,float r){
            ring(x+a*size,y+b*size,r*size,ink,1,1.45f*size);};
        if(i==0){
            for(int k:{-1,1})d->AddBezierCubic(p(x-9*size,y),p(x-3*size,y+7*size*k),
                p(x+3*size,y+7*size*k),p(x+9*size,y),c(ink),1.4f*scale*size,12);
            circle(0,0,2.7f);
        }
        if(i==1)for(int j=-1;j<=1;j++){
            float v=j*5.5f,u=j==0?3.f:(j<0?-4.f:-2.f);
            seg(-8,v,u-2.3f,v);seg(u+2.3f,v,8,v);circle(u,v,2);
        }
        if(i==2){
            circle(0,0,7.9f);
            for(int k=0;k<4;k++)dot(x+cosf(k*1.36f-2.8f)*4.6f*size,y+sinf(k*1.36f-2.8f)*4.6f*size,1.6f*size,ink);
            dot(x-1.3f*size,y+2*size,2*size,ink);
        }
        if(i==3){circle(0,0,6.2f);circle(0,0,2.5f);
            for(int j=0;j<8;j++){float a=pi*j/4;seg(6*cosf(a),6*sinf(a),9*cosf(a),9*sinf(a));}}
        if(i==4){circle(-1,-1,5.8f);seg(3,3,8,8);seg(-4,-1,2,-1);seg(-1,-4,-1,2);}
        if(i==5){circle(0,0,5.7f);for(int j=0;j<8;j++){float a=pi*j/4;seg(7*cosf(a),7*sinf(a),9.5f*cosf(a),9.5f*sinf(a));}}
        if(i==6){
            circle(0,0,8);seg(-8,0,8,0);
            d->AddEllipse(p(x,y),{3.7f*size*scale,8*size*scale},c(ink),0,24,size*scale*1.45f);
        }
        if(i==7){circle(0,0,5.8f);dot(x,y,2.1f*size,ink);seg(-9,0,-5,0);seg(9,0,5,0);seg(0,-9,0,-5);seg(0,9,0,5);}
        if(i==8)seg(-7,0,7,0);
        if(i==9){
            // 我方新增：刷新箭头（沿用原笔触粗细与金色/冷色描边风格）
            d->AddBezierCubic(p(x-6.4f*size,y-1.2f*size),p(x-6.6f*size,y-8.2f*size),
                p(x+4.4f*size,y-9.4f*size),p(x+6.4f*size,y-2.4f*size),c(ink),1.5f*scale*size,14);
            d->AddBezierCubic(p(x+6.4f*size,y+1.2f*size),p(x+6.6f*size,y+8.2f*size),
                p(x-4.4f*size,y+9.4f*size),p(x-6.4f*size,y+2.4f*size),c(ink),1.5f*scale*size,14);
            seg(4.2f,-7.2f,7.0f,-4.0f);seg(7.0f,-4.0f,3.6f,-1.6f);
            seg(-4.2f,7.2f,-7.0f,4.0f);seg(-7.0f,4.0f,-3.6f,1.6f);
        }
    }
    void orbit(float x,float y,float a,float time){
        float old=alpha;alpha*=a;
        halo(d,p(x,y),32*scale,0xffc033,.35f*alpha);
        dot(x,y,18.4f,0x0b1d42,.82f);
        for(int j=0;j<4;j++){
            float rot=-.62f+j*.18f;
            d->AddEllipse(p(x,y),{scale*(16+j*1.55f),scale*(23.5f-j*.51f)},c(j==2?0xffed8f:0xfbc340,.65f),rot,52,(j==1?2.9f:1.5f)*scale);
        }
        for(int j=0;j<112;j++){
            float t=R*j/112+.24f*time;
            float radius=20.6f+2.7f*sinf(t*3+time)+5*(hash(j)-.5f);
            float u=cosf(t),v=sinf(t),px=x+radius*(u+.21f*v),py=y+radius*(v+.12f*u);
            line(px,py,px-v*(1.5f+hash(j+13)*4),py+u*3.1f,
                 j%4==0?0xf09625:(j%3?0xffdd60:0xfff6b3),.66f+hash(j+71)*1.34f,.45f+hash(j+83)*.54f);
        }
        alpha=old;
    }
    void layer(ImTextureID id,Col color){
        d->PushTexture(id);
        for(int iy=0;iy<12;iy++)for(int ix=0;ix<24;ix++){
            float u=ix/24.f,v=iy/12.f,U=(ix+1)/24.f,V=(iy+1)/12.f;
            d->AddImage(id,p(225+900*u,130+450*v),p(225+900*U,130+450*V),{u,v},{U,V},color);
        }
        d->PopTexture();
    }
    void current(const Resources& res,ImTextureID id,int tint,float a,float phase){
        if(a<.001f||res.points.empty())return;
        // Two overlapping advections. A path resets only while its contribution
        // is zero. Normalise over-compositing so resting parts never blink.
        float bPhase=phase+.5f;if(bPhase>=1)bPhase-=1;
        float B=smooth(std::abs(phase-.5f)*2);
        int nv=(int)res.points.size(),ni=(int)res.triangles.size();
        // A host may already have added geometry to the foreground list.
        // Leave room for the controls on renderers without base-vertex support.
        if(d->_VtxCurrentIdx+2*nv>39900u)return;
        d->PushTexture(id);
        for(int pass=0;pass<2;pass++){
            if((pass?B:1-B)<.0001f)continue;
            float k=(pass?bPhase:phase)*(Keys-1);
            int n=std::min(Keys-2,int(k));float f=k-n;
            d->PrimReserve(ni,nv);
            unsigned first=d->_VtxCurrentIdx;
            for(ImDrawIdx ix:res.triangles)d->PrimWriteIdx((ImDrawIdx)(first+ix));
            for(const auto&v:res.points){
                float w=v.weight*a*alpha;
                float opacity=pass?w*B:w*(1-B)/std::max(.00001f,1-w*B);
                V l=v.uv[n],r=v.uv[n+1];
                d->PrimWriteVtx(p(v.at.x,v.at.y),{mix(l.x,r.x,f),mix(l.y,r.y,f)},rgb(tint,opacity));
            }
        }
        d->PopTexture();
    }
};
float* value(Options&o,int j){return j==0?&o.amount:j==1?&o.speed:j==2?&o.depth:&o.light;}
int locate(V a,int page,bool closed){
    if(closed)return len(a,nav[0])<38?90:-1;
    if(a.x<345&&a.x>254&&a.y>=243&&a.y<463)return 10+int((a.y-243)/44);
    if(a.y>=215&&a.y<257&&a.x>=HeaderX-16&&a.x<RefreshX+16)
        return 20+int((a.x-(HeaderX-16))/HeaderStep);
    if(page==1&&a.x>=ConsoleX&&a.x<ConsoleX+ConsoleW&&a.y>=ConsoleY&&a.y<ConsoleY+ConsoleH)
        return 110;
    if(page==2&&a.y>=RangeY&&a.y<RangeY+RangeH){
        if(a.x>=RangeX&&a.x<RangeX+RangeW)return 120;
        if(a.x>=RangeX+RangeW+RangeGap&&a.x<RangeX+2*RangeW+RangeGap)return 121;
    }
    if(page==2&&a.x>=TrackX-10&&a.x<TrackX+TrackW+10&&a.y>=AlertSliderY-12&&a.y<AlertSliderY+12)
        return 130;
    if(page==3){
        if(a.x>=TrackX-10&&a.x<TrackX+TrackW+10&&a.y>=280&&a.y<346)
            return a.y<314?140:141;
        if(a.x>=940&&a.x<992){
            if(a.y>=342&&a.y<370)return 150;
            if(a.y>=372&&a.y<400)return 151;
            if(a.y>=402&&a.y<430)return 152;
            if(a.y>=432&&a.y<460)return 153;
        }
    }
    if(page==4){
        if(a.x>=AddBtnX&&a.x<AddBtnX+AddBtnW&&a.y>=AddBtnY&&a.y<AddBtnY+AddBtnH)return 160;
        if(a.x>=574&&a.x<990&&a.y>=300&&a.y<460)return 161+int((a.y-300)/32);
    }
    if(a.x>=GridX&&a.x<GridX+3*ColW&&a.y>=GridY-1&&a.y<GridY+5*RowH+1){
        if(page==0)return 30+std::clamp(int((a.y-GridY)/RowH),0,4)*3+int((a.x-GridX)/ColW);
    }
    if(a.x>355&&a.x<1042&&a.y>187&&a.y<492)return 100;
    return -1;
}
void action(State&s,int id){
    Options&o=s.opt;
    if(id>=10&&id<14&&s.page!=id-10){s.page=id-10;s.fade=0;}
    // 我方修改：第 5 个导航项映射为第 5 个页面（账号管理）
    if(id==14&&s.page!=4){s.page=4;s.fade=0;}
    if(id==20)o.palette=(o.palette+1)%3;
    if(id==21||id==71)o.english=!o.english;
    if(id==22||id==72)s.dx=s.dy=0;
    if(id==23||id==90)s.closed=!s.closed;
    if(id>=30&&id<30+EffectCount)o.on[id-30]=!o.on[id-30];
    if(id>=60&&id<63)o.palette=id-60;
    if(id==70)o.fixed=!o.fixed;
    if(id==73){o=Options{};s.dx=s.dy=0;s.page=0;s.fade=0;}
    if(id==150)s.bootAutoStart=!s.bootAutoStart;
    if(id==151)s.preventScreenshot=!s.preventScreenshot;
    if(id==152)s.introAnimation=!s.introAnimation;
    if(id==153)s.alertEnabled=!s.alertEnabled;
}
// 我方新增：总览页账号卡片网格，数据来自 Kotlin 推送的 UiState。
void paintAccounts(Panel&b,State&s,const quota::UiState& ui){
    const Options&o=s.opt;
    int label=o.on[Contrast]?0xffffff:0xdde5ee;
    auto tr=[&](const char*cn,const char*en){return o.english?en:cn;};
    const int count=std::min<int>(static_cast<int>(ui.accounts.size()),EffectCount);
    std::string info=ui.refreshing
        ?tr("正在刷新...","Refreshing...")
        :(ui.lastRefreshText.empty()?std::string():std::string(tr("最近刷新 ","Last refresh "))+ui.lastRefreshText);
    if(!info.empty())b.text(GridX+4,GridY-14,info.c_str(),11,0xa9bdd8,.85f,0,300);
    if(count==0){
        b.text(GridX+12,GridY+16,tr("暂无账号","No accounts yet"),18,label,.85f);
        b.text(GridX+12,GridY+40,tr("点击月牙底部图标管理账号","Tap the bottom nav icon to manage accounts"),12,0xa9bdd8,.8f,0,330);
        return;
    }
    constexpr int statusColor[4]={0x5fe3c2,0xffb84d,0xff6b8a,0x8a94a6};
    for(int i=0;i<count;i++){
        const quota::UiAccount& acc=ui.accounts[i];
        float x=GridX+(i%3)*ColW,y=GridY+(i/3)*RowH;
        int id=30+i;
        if(s.held==id)b.box(x+1,y+1,143,30,0xfce599,.14f,10);
        int col=statusColor[std::clamp(acc.status,0,3)];
        halo(b.d,b.p(x+11,y+16),b.scale*8,col,.28f*b.alpha);
        b.dot(x+11,y+16,3.3f,col);
        b.text(x+21,y+10,acc.platform.c_str(),13,label,.94f,0,72);
        if(!acc.alias.empty())b.text(x+139,y+10,acc.alias.c_str(),10,0xa9bdd8,.9f,1,42);
        b.text(x+21,y+23,acc.primaryValue.c_str(),14,0xffdf99,1,0,76);
        if(!acc.secondaryValue.empty())b.text(x+139,y+23,acc.secondaryValue.c_str(),10,0xa9bdd8,.85f,1,38);
    }
}
// 我方新增：平台详情页（余额/额度窗口/数据来源/打开控制台），数据由 Kotlin 格式化。
void paintDetail(Panel&b,State&s,const quota::UiState&ui){
    const Options&o=s.opt;
    int label=o.on[Contrast]?0xffffff:0xdde5ee;
    const quota::UiDetail& d=ui.detail;
    if(!d.present){
        b.text(GridX+8,GridY+24,o.english?"No account selected":"未选择账号",16,label,.85f);
        return;
    }
    constexpr int statusColor[4]={0x5fe3c2,0xffb84d,0xff6b8a,0x8a94a6};
    int col=statusColor[std::clamp(d.status,0,3)];
    b.text(GridX+4,286,d.alias.c_str(),18,label,.96f,0,220);
    halo(b.d,b.p(GridX+8,309),b.scale*8,col,.28f*b.alpha);
    b.dot(GridX+8,309,3.2f,col);
    b.text(GridX+18,309,d.platform.c_str(),12,0xa9bdd8,.9f,0,230);
    if(!d.consoleUrl.empty()){
        if(s.held==110)b.box(ConsoleX,ConsoleY,ConsoleW,ConsoleH,0xfce599,.16f,12);
        b.rect(ConsoleX,ConsoleY,ConsoleW,ConsoleH,0x779fca,.62f,12,1);
        b.text(ConsoleX+ConsoleW*.5f,ConsoleY+ConsoleH*.5f,o.english?"Open console":"打开控制台",12,0xffdf99,1,.5f,ConsoleW-12);
    }
    float y=334;
    int rows=std::min<int>(static_cast<int>(d.balances.size()),2);
    if(rows==0){
        b.text(GridX+8,y,o.english?"No balance data":"暂无余额数据",13,0xa9bdd8,.82f,0,380);
        y+=28;
    } else {
        for(int i=0;i<rows;i++){
            const quota::UiBalance& bal=d.balances[i];
            b.text(GridX+8,y,bal.currency.c_str(),14,0xffdf99,1,0,70);
            b.text(GridX+80,y,bal.total.c_str(),15,label,.97f,0,160);
            std::string sub=std::string(o.english?"granted ":"赠金 ")+(bal.granted.empty()?"--":bal.granted)
                +(o.english?"  top-up ":"  充值 ")+(bal.toppedUp.empty()?"--":bal.toppedUp);
            b.text(GridX+8,y+16,sub.c_str(),10,0xa9bdd8,.85f,0,420);
            y+=38;
        }
    }
    int winRows=std::min<int>(static_cast<int>(d.windows.size()),2);
    for(int i=0;i<winRows;i++){
        const quota::UiWindow& w=d.windows[i];
        char pct[16];
        if(w.remainingPercent>=0)std::snprintf(pct,sizeof(pct),"%.0f%%",w.remainingPercent);
        else std::snprintf(pct,sizeof(pct),"--");
        std::string line=w.label+"  "+pct+(w.resetText.empty()?std::string():"  "+w.resetText);
        b.text(GridX+8,y,line.c_str(),11,label,.9f,0,420);
        y+=18;
    }
    float metaY=std::max(426.f,y+4);
    if(!d.errorText.empty()){
        b.text(GridX+8,metaY,d.errorText.c_str(),11,0xff8fa6,.95f,0,424);
        metaY+=15;
    }
    std::string meta=std::string(o.english?"Last refresh ":"最近刷新 ")+(d.lastRefreshText.empty()?"--":d.lastRefreshText);
    b.text(GridX+8,metaY,meta.c_str(),10,0xa9bdd8,.85f,0,420);
    if(!d.sourceNote.empty())b.text(GridX+8,metaY+14,d.sourceNote.c_str(),9,0xa9bdd8,.72f,0,424);
}
// 我方新增：历史与告警页（自绘折线 + 渐变填充 + 日均消耗/预计可用天数）。
void paintHistory(Panel&b,State&s,const quota::UiState&ui){
    const Options&o=s.opt;
    int label=o.on[Contrast]?0xffffff:0xdde5ee;
    const quota::UiHistory& h=ui.history;
    if(!h.present){
        b.text(GridX+8,GridY+24,o.english?"No account selected":"未选择账号",16,label,.85f);
        return;
    }
    b.text(GridX+4,286,o.english?"History":"历史",18,label,.96f,0,160);
    if(ui.detail.present)b.text(GridX+4,307,ui.detail.alias.c_str(),11,0xa9bdd8,.85f,0,220);
    auto range=[&](float x,int days,bool sel){
        int id=days==7?120:121;
        if(sel||s.held==id)b.box(x,RangeY,RangeW,RangeH,0xfce599,sel?.15f:.10f,10);
        b.text(x+RangeW*.5f,RangeY+RangeH*.5f,days==7?"7D":"30D",12,sel?0xffdf99:0x9fb4cf,sel?1:.8f,.5f);
    };
    range(RangeX,7,h.rangeDays==7);
    range(RangeX+RangeW+RangeGap,30,h.rangeDays==30);
    float left=575,right=985,top=306,bottom=378;
    b.box(left,top,right-left,bottom-top,0x030c25,.32f,12);
    for(int i=0;i<=3;i++){
        float gy=top+(bottom-top)*i/3.f;
        b.line(left+8,gy,right-8,gy,0x92c5ff,1,.13f);
    }
    int n=static_cast<int>(h.points.size());
    if(n>=2){
        double minV=h.points[0].value,maxV=minV;
        for(const auto&p:h.points){minV=std::min(minV,p.value);maxV=std::max(maxV,p.value);}
        if(maxV-minV<1e-9){maxV+=1.0;minV-=1.0;}
        float padX=10,padY=12;
        float cw=right-left-2*padX,ch=bottom-top-2*padY;
        auto px=[&](int i){return left+padX+cw*(i/float(n-1));};
        auto py=[&](double v){return bottom-padY-ch*float((v-minV)/(maxV-minV));};
        // 曲线下方渐变填充：按 2px 列宽近似
        for(int i=0;i<n-1;i++){
            float x0=px(i),x1=px(i+1),y0=py(h.points[i].value),y1=py(h.points[i+1].value);
            for(float x=x0;x<x1;x+=2.f){
                float t=(x-x0)/std::max(1.f,x1-x0);
                float y=y0+(y1-y0)*std::clamp(t,0.f,1.f);
                float x2=std::min(x+2.f,x1);
                b.d->AddRectFilledMultiColor(b.p(x,y),b.p(x2,bottom-padY),b.c(0x5fb8ff,.20f),b.c(0x5fb8ff,.20f),b.c(0x5fb8ff,0.f),b.c(0x5fb8ff,0.f));
            }
        }
        for(int i=0;i<n-1;i++)b.d->AddLine(b.p(px(i),py(h.points[i].value)),b.p(px(i+1),py(h.points[i+1].value)),b.c(0xffd47a,.95f),1.6f*b.scale);
        if(n<=40)for(int i=0;i<n;i++)b.dot(px(i),py(h.points[i].value),2.0f,0xffe9a9);
    } else {
        b.text((left+right)*.5f,(top+bottom)*.5f,o.english?"Not enough data for chart":"数据不足，暂无可绘制曲线",12,0xa9bdd8,.85f,.5f,360);
    }
    float sy=392;
    if(!h.hasAverage){
        b.text(GridX+8,sy,o.english?"Not enough data to estimate daily usage":"数据不足，暂无法计算日均消耗与预计可用天数",11,0xa9bdd8,.85f,0,424);
    } else if(h.averagePerDay<=0.0){
        b.text(GridX+8,sy,o.english?"No consumption in this period":"所选区间内暂无消耗",12,label,.9f,0,380);
    } else {
        char line[128];
        std::snprintf(line,sizeof(line),"%s %.2f %s",o.english?"Avg/day":"日均消耗",h.averagePerDay,h.currency.c_str());
        b.text(GridX+8,sy,line,12,label,.92f,0,260);
        if(h.hasEstimate){
            std::snprintf(line,sizeof(line),"%s %.1f %s",o.english?"Est. days":"预计可用",h.estimatedDaysRemaining,o.english?"days":"天");
            b.text(GridX+8,sy+16,line,12,0xffdf99,1,0,280);
        } else {
            b.text(GridX+8,sy+16,o.english?"Balance is not decreasing":"余额未下降，暂不估算",11,0xa9bdd8,.8f,0,300);
        }
    }
    // 告警阈值滑条（0~50%）
    float threshold=s.alertThreshold;
    float ratio=std::clamp(threshold/50.f,0.f,1.f);
    float tx=TrackX+TrackW*ratio;
    b.text(579,AlertSliderY,o.english?"Alert threshold":"告警阈值",13,label);
    b.box(TrackX,AlertSliderY-1.6f,TrackW,3.2f,0x718ec7,.61f,1.6f);
    if(ratio>0)b.box(TrackX,AlertSliderY-1.6f,TrackW*ratio,3.2f,0xf4c373,1,1.6f);
    halo(b.d,b.p(tx,AlertSliderY),b.scale*13,0xf7c368,b.alpha*.45f);
    b.dot(tx,AlertSliderY,s.slider==6?7.2f:5.4f,0xffe9a9);
    char thresholdText[16];
    std::snprintf(thresholdText,sizeof(thresholdText),"%.0f%%",threshold);
    b.text(989,AlertSliderY,thresholdText,12,0xffdf99,1,1);
    char meta[96];
    std::snprintf(meta,sizeof(meta),"%s %dD  %s %d",o.english?"Range":"区间",h.rangeDays,o.english?"Points":"数据点",n);
    b.text(GridX+8,448,meta,10,0xa9bdd8,.75f,0,320);
}
// 我方新增：第 4 个内容页 —— 自动刷新/浮窗设置。
void paintSettings(Panel&b,State&s,const quota::UiState&ui){
    const Options&o=s.opt;
    int label=o.on[Contrast]?0xffffff:0xdde5ee;
    auto tr=[&](const char*cn,const char*en){return o.english?en:cn;};
    // 自动刷新间隔：1/5/15/30 分钟/手动
    const int choices[5]={1,5,15,30,0};
    int interval=s.refreshInterval;
    int idx=0;
    for(int i=0;i<5;i++)if(choices[i]==interval){idx=i;break;}
    float t=idx/4.f;
    float x=TrackX+TrackW*t;
    b.text(579,292,tr("自动刷新间隔","Auto refresh"),15,label);
    b.box(TrackX,290.4f,TrackW,3.2f,0x718ec7,.61f,1.6f);
    if(t>0)b.box(TrackX,290.4f,TrackW*t,3.2f,0xf4c373,1,1.6f);
    halo(b.d,b.p(x,292),b.scale*15,0xf7c368,b.alpha*.52f);
    b.dot(x,292,s.slider==4?7.8f:5.8f,0xffe9a9);
    char text[40];
    if(interval<=0)std::snprintf(text,sizeof(text),"%s",tr("手动","Manual"));
    else std::snprintf(text,sizeof(text),"%d%s",interval,tr(" 分钟"," min"));
    b.text(989,292,text,13,0xffdf99,1,1,70);
    // 浮窗透明度 30%~100%
    float opacity=std::clamp(s.overlayOpacity,0.3f,1.f);
    t=(opacity-0.3f)/0.7f;
    x=TrackX+TrackW*t;
    b.text(579,324,tr("浮窗透明度","Overlay opacity"),15,label);
    b.box(TrackX,322.4f,TrackW,3.2f,0x718ec7,.61f,1.6f);
    if(t>0)b.box(TrackX,322.4f,TrackW*t,3.2f,0xf4c373,1,1.6f);
    halo(b.d,b.p(x,324),b.scale*15,0xf7c368,b.alpha*.52f);
    b.dot(x,324,s.slider==5?7.8f:5.8f,0xffe9a9);
    std::snprintf(text,sizeof(text),"%d%%",int(opacity*100+.5f));
    b.text(989,324,text,13,0xffdf99,1,1);
    // 四个开关项
    struct Row{float y;const char*cn;const char*en;bool on;int id;};
    const Row rows[4]={
        {352,tr("开机自动启动","Start on boot"),nullptr,s.bootAutoStart,150},
        {382,tr("防止截屏","Prevent screenshots"),nullptr,s.preventScreenshot,151},
        {412,tr("开场动画","Intro animation"),nullptr,s.introAnimation,152},
        {442,tr("低额度提醒","Low quota alerts"),nullptr,s.alertEnabled,153},
    };
    for(int i=0;i<4;i++){
        const Row& row=rows[i];
        if(s.held==row.id)b.box(568,row.y-14,424,28,0xfce599,.14f,12);
        b.text(586,row.y,row.cn,15,label);
        b.toggle(966,row.y,row.on?1.f:0.f);
        if(i<3)b.line(577,row.y+15,982,row.y+15,0x92c5ff,.7f,.21f);
    }
}
// 我方新增：第 5 个内容页 —— 账号管理列表与添加入口。
void paintAccountPage(Panel&b,State&s,const quota::UiState&ui){
    const Options&o=s.opt;
    int label=o.on[Contrast]?0xffffff:0xdde5ee;
    auto tr=[&](const char*cn,const char*en){return o.english?en:cn;};
    b.text(GridX+4,288,tr("账号管理","Accounts"),18,label,.96f,0,200);
    if(s.held==160)b.box(AddBtnX,AddBtnY,AddBtnW,AddBtnH,0xfce599,.16f,12);
    b.rect(AddBtnX,AddBtnY,AddBtnW,AddBtnH,0x779fca,.62f,12,1);
    b.text(AddBtnX+AddBtnW*.5f,AddBtnY+AddBtnH*.5f,tr("+ 添加账号","+ Add account"),12,0xffdf99,1,.5f,AddBtnW-10);
    int count=std::min<int>(static_cast<int>(ui.accounts.size()),5);
    if(count==0){
        b.text((GridX+997)*.5f,380,tr("暂无账号，点击右上角添加","No accounts yet"),14,0xa9bdd8,.85f,.5f,360);
    } else {
        constexpr int statusColor[4]={0x5fe3c2,0xffb84d,0xff6b8a,0x8a94a6};
        for(int i=0;i<count;i++){
            const quota::UiAccount& acc=ui.accounts[i];
            float y=312+i*32;
            int id=161+i;
            if(s.held==id)b.box(574,y-14,416,28,0xfce599,.14f,12);
            int col=statusColor[std::clamp(acc.status,0,3)];
            halo(b.d,b.p(586,y),b.scale*8,col,.26f*b.alpha);
            b.dot(586,y,3.2f,col);
            b.text(600,y,acc.platform.c_str(),12,label,.94f,0,68);
            b.text(672,y,acc.alias.c_str(),14,label,.96f,0,120);
            b.text(978,y,acc.primaryValue.c_str(),13,0xffdf99,1,0,140);
        }
    }
    b.text(GridX+4,468,tr("点击账号可编辑/删除/启停/排序","Tap an account to edit/delete/enable/sort"),10,0xa9bdd8,.72f,0,420);
}
void paintPage(Panel&b,State&s,const quota::UiState* ui){
    Options&o=s.opt;
    const auto tr=[&](Label l){return o.english?l.en:l.cn;};
    int label=o.on[Contrast]?0xffffff:0xdde5ee;
    auto row=[&](float x,float y,float w,int id){
        if(s.held==id)b.box(x,y-14,w,28,0xfce599,.14f,12);
    };
    if(s.page==0&&ui){
        paintAccounts(b,s,*ui);
    } else if(s.page==0)for(int i=0;i<EffectCount;i++){
        float x=GridX+(i%3)*ColW,y=GridY+16+(i/3)*RowH,t=s.pos[i];
        row(x+1,y,143,30+i);
        // Small metallic signet at the head of each label.
        glint(b.d,b.p(x+15,y),b.scale*7.2f,b.c(t>.48f?0xffdf80:0xa8bcdb,.84f));
        b.ring(x+15,y,3.7f,t>.48f?0xffea98:0xa9bfda,.84f,.87f);
        b.text(x+27,y,tr(effects[i]),o.english?18:17,label,o.on[Contrast]?1:.91f,0,80);
        b.toggle(x+125,y,t);
    }
    if(s.page==1&&ui){
        paintDetail(b,s,*ui);
    } else if(s.page==1)for(int i=0;i<4;i++){
        float y=300+40.f*i,t=*value(o,i),x=TrackX+TrackW*t;
        char val[24];std::snprintf(val,sizeof(val),"%d%%",int(t*100+.5f));
        b.text(579,y,tr(sliderName[i]),18,label);
        b.box(TrackX,y-1.6f,TrackW,3.2f,0x718ec7,.61f,1.6f);
        if(t>0)b.box(TrackX,y-1.6f,TrackW*t,3.2f,0xf4c373,1,1.6f);
        halo(b.d,b.p(x,y),b.scale*15,0xf7c368,b.alpha*.52f);
        b.dot(x,y,s.slider==i?7.8f:5.8f,0xffe9a9);
        b.text(989,y,val,17,0xffdf99,1,1);
    }
    if(s.page==2&&ui){
        paintHistory(b,s,*ui);
    } else if(s.page==2)for(int i=0;i<3;i++){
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
    if(s.page==3&&ui){
        paintSettings(b,s,*ui);
    } else if(s.page==3){
        constexpr Label items[]={{"锁定面板位置","Lock position"},{"英文界面","English interface"},{"面板居中","Center panel"},{"恢复默认设置","Restore defaults"}};
        for(int i=0;i<4;i++){
            float y=300+40.f*i;row(570,y,422,i+70);
            b.text(586,y,tr(items[i]),18,label);
            if(i<2)b.toggle(966,y,float(i?o.english:o.fixed));
            else {b.line(963,y-5,969,y,0xffd58a,1.8f);b.line(969,y,963,y+5,0xffd58a,1.8f);}
            if(i!=3)b.line(577,y+20,982,y+20,0x92c5ff,.7f,.21f);
        }
    }
    if(s.page==4&&ui){
        paintAccountPage(b,s,*ui);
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
void Draw(State&s,const Resources&res,bool backdrop,const quota::UiState* ui,
          UiEventCallback onEvent,void* user){
    ImGuiIO&io=GetIO();V sz=io.DisplaySize;
    if(sz.x<20||sz.y<20||!res.font)return;
    ImDrawList*d=GetForegroundDrawList();
    Options&o=s.opt;
    auto emit=[&](quota::UiEventType type,const char* target,double value){
        if(onEvent)onEvent(user,static_cast<int>(type),target,value);
    };
    // 同步设置页本地状态（拖动中不覆盖，松手后由 Kotlin 回写 UiState）
    if(ui&&ui->settings.present){
        if(!s.settingsLoaded){
            s.refreshInterval=float(ui->settings.refreshIntervalMinutes);
            s.overlayOpacity=float(ui->settings.overlayOpacity);
            s.alertThreshold=float(ui->settings.alertThresholdPercent);
            s.bootAutoStart=ui->settings.bootAutoStart;
            s.preventScreenshot=ui->settings.preventScreenshot;
            s.introAnimation=ui->settings.introAnimation;
            s.alertEnabled=ui->settings.alertEnabled;
            s.settingsLoaded=true;
        }
    }
    if(!s.introAnimation)s.enter=1.f;
    float dt=std::clamp(io.DeltaTime,.0001f,.0667f);
    if(!s.initialized){
        s.initialized=true;s.tab[s.page]=1;
        for(int j=0;j<EffectCount;j++)s.pos[j]=o.on[j]?1.f:0.f;
        s.theme=float(o.palette==2);s.dark=float(o.palette==1);s.zoom=float(o.zoom);
        for(auto&q:s.trail)q=V(-400,-400);
    }
    bool calm=o.on[Calm];
    float step=calm?0:dt*o.speed*2;
    s.time+=step;
    // Independent of pointer motion. The field is integrated over 1.216 seconds.
    if(o.on[Stream]&&s.fold<1)s.phase=std::fmod(s.phase+step/1.216f,1.f);
    s.enter=calm?1:sat(s.enter+dt*1.82f);
    s.fade=calm?1:sat(s.fade+dt*5.1f);
    s.pulse=sat(s.pulse+dt*2.06f);
    s.theme=follow(s.theme,float(o.palette==2),12,dt);s.dark=follow(s.dark,float(o.palette==1),12,dt);
    s.zoom=calm?float(o.zoom):follow(s.zoom,float(o.zoom),15,dt);
    if(std::abs(s.zoom-float(o.zoom))<.001f)s.zoom=float(o.zoom);
    float fit=fitFor(sz,s.zoom);
    V originPt=origin(sz,fit,s.zoom),pad=padding(sz,fit);
    V lo{sz.x*.5f-originPt.x-pad.x,sz.y*.5f-originPt.y-pad.y};
    V hi{lo.x+2*pad.x,lo.y+2*pad.y};
    s.dx=std::clamp(s.dx,lo.x,hi.x);s.dy=std::clamp(s.dy,lo.y,hi.y);
    bool down=IsMouseDown(0),valid=IsMousePosValid(&io.MousePos);
    V mouse=valid?io.MousePos:s.last;
    if(valid)s.last=mouse;
    // Use the projection of the previous frame for the initial press: a touch
    // at the rim must not miss its target on the first tilted frame.
    V local=Layout(s,sz).inverse(mouse);
    if(IsMouseClicked(0)&&valid){
        s.held=locate(local,s.page,s.closed);
        s.press=mouse;s.anchor={s.dx,s.dy};s.wave=mouse;s.pulse=0;
        if(s.held>=50&&s.held<=53)s.slider=s.held-50;
        if(s.held==140)s.slider=4;
        if(s.held==141)s.slider=5;
        if(s.held==130)s.slider=6;
        for(auto&q:s.trail)q=mouse;
    }
    if(down&&s.slider>=0&&s.slider<=3)*value(o,s.slider)=sat((local.x-TrackX)/TrackW);
    if(down&&s.slider>=4){
        float t=sat((local.x-TrackX)/TrackW);
        if(s.slider==4){
            const int choices[5]={1,5,15,30,0};
            s.refreshInterval=float(choices[std::clamp(int(t*4+.5f),0,4)]);
        } else if(s.slider==5){
            s.overlayOpacity=0.3f+0.7f*t;
        } else if(s.slider==6){
            s.alertThreshold=50.f*t;
        }
    }
    if(down&&(s.held==100||s.held==90)&&!o.fixed&&len(mouse,s.press)>fit*5)s.drag=true;
    if(s.drag&&down){
        s.dx=std::clamp(s.anchor.x+mouse.x-s.press.x,lo.x,hi.x);
        s.dy=std::clamp(s.anchor.y+mouse.y-s.press.y,lo.y,hi.y);
    }
    if(IsMouseReleased(0)){
        if(s.slider>=0){
            if(s.slider<=3){
                char target[8];std::snprintf(target,sizeof(target),"%d",s.slider);
                emit(quota::UiEventType::SliderChanged,target,*value(o,s.slider));
            } else if(s.slider==4){
                emit(quota::UiEventType::SettingsChanged,"refreshInterval",s.refreshInterval);
            } else if(s.slider==5){
                emit(quota::UiEventType::SettingsChanged,"overlayOpacity",s.overlayOpacity);
            } else if(s.slider==6){
                emit(quota::UiEventType::SettingsChanged,"alertThreshold",s.alertThreshold);
            }
        } else if(!s.drag&&s.held>=0&&len(mouse,s.press)<=fit*16){
            const int id=s.held;
            if(ui&&s.page==0&&id>=30&&id<30+EffectCount){
                // 总览页卡片：点击发出账号选中事件，不再切换原上游的假动效开关。
                const int index=id-30;
                if(index<static_cast<int>(ui->accounts.size())){
                    emit(quota::UiEventType::AccountSelected,ui->accounts[index].id.c_str(),index);
                    s.page=1;s.fade=0;
                }
            } else if(ui&&s.page==1&&id==110){
                if(!ui->detail.consoleUrl.empty())
                    emit(quota::UiEventType::OpenConsoleRequested,ui->detail.consoleUrl.c_str(),0);
            } else if(ui&&s.page==2&&(id==120||id==121)){
                emit(quota::UiEventType::HistoryRangeChanged,nullptr,id==120?7:30);
            } else if(ui&&s.page==4&&id==160){
                emit(quota::UiEventType::AccountAddRequested,nullptr,0);
            } else if(ui&&s.page==4&&id>=161&&id<166){
                const int index=id-161;
                if(index<static_cast<int>(ui->accounts.size()))
                    emit(quota::UiEventType::AccountManageRequested,ui->accounts[index].id.c_str(),index);
            } else {
                int previousPage=s.page;
                bool previousEnglish=o.english;
                action(s,id);
                // 我方新增：把面板操作转成事件交给 Kotlin 业务层（这里不做业务）。
                if(s.page!=previousPage){
                    char target[8];std::snprintf(target,sizeof(target),"%d",s.page);
                    emit(quota::UiEventType::PageChanged,target,s.page);
                }
                if(id==20||(id>=60&&id<63))emit(quota::UiEventType::PaletteChanged,nullptr,s.opt.palette);
                if(id==21||id==71||o.english!=previousEnglish)emit(quota::UiEventType::LanguageChanged,nullptr,s.opt.english?1:0);
                if(id==22||id==72)emit(quota::UiEventType::PanelCentered,nullptr,0);
                if(id==23)emit(quota::UiEventType::OverlayHideRequested,nullptr,s.closed?1:0);
                if(id==70)emit(quota::UiEventType::ToggleChanged,"lockPosition",s.opt.fixed?1:0);
                if(id==73)emit(quota::UiEventType::ResetRequested,nullptr,0);
                if(id==150)emit(quota::UiEventType::SettingsChanged,"bootAutoStart",s.bootAutoStart?1:0);
                if(id==151)emit(quota::UiEventType::SettingsChanged,"preventScreenshot",s.preventScreenshot?1:0);
                if(id==152)emit(quota::UiEventType::SettingsChanged,"introAnimation",s.introAnimation?1:0);
                if(id==153)emit(quota::UiEventType::SettingsChanged,"alertEnabled",s.alertEnabled?1:0);
                if(id==24){
                    const char* target=(ui&&s.page!=0)?ui->selectedAccountId.c_str():"";
                    emit(quota::UiEventType::RefreshRequested,target,0);
                }
            }
        }
        s.Cancel();
    }
    bool tilt=valid&&!s.closed&&o.on[Parallax]&&!o.on[Calm]&&(down||io.MouseSource==ImGuiMouseSource_Mouse);
    float tx=std::clamp((mouse.x-originPt.x-s.dx)/(fit*400),-1.f,1.f);
    float ty=std::clamp((mouse.y-originPt.y-s.dy)/(fit*195),-1.f,1.f);
    float power=tilt?o.depth*(s.slider>=0?.25f:1.f):0;
    s.tiltX=follow(s.tiltX,-tx*power*.162f,11,dt);
    s.tiltY=follow(s.tiltY,-ty*power*.087f,11,dt);
    if(!tilt&&std::abs(s.tiltX)+std::abs(s.tiltY)<.00015f)s.tiltX=s.tiltY=0;
    Projection map=Layout(s,sz);
    if(backdrop&&res.wall)background(d,sz,s,res);
    int first=d->VtxBuffer.Size;
    float ease=smooth(s.enter);
    Panel b{d,res.font,fit,ease};
    s.fold=o.on[Calm]?float(s.closed):sat(s.fold+(s.closed?1.f:-1.f)*dt*3.7f);
    float fold=smooth(s.fold);
    if(fold<1){
        ease*=1-fold;b.alpha=ease;
        for(int i=0;i<EffectCount;i++)s.pos[i]=follow(s.pos[i],float(o.on[i]),19,dt);
        float light=(.55f+.49f*o.light)*(1-.65f*s.dark);
        int tint=by(255*light)*0x10101;
        if(s.theme<.998f){
            b.layer(res.blue,b.c(tint));
            b.current(res,res.blue,tint,s.pos[Stream],s.phase);
        }
        if(s.theme>.002f){
            float mixV=s.theme>.998f?1:s.theme;
            b.layer(res.violet,b.c(tint,mixV));
            b.current(res,res.violet,tint,s.pos[Stream]*mixV,s.phase);
        }
        if(o.on[Contrast])b.box(554,271,452,178,0x020921,.79f,18);
        for(auto q:{V(459,251),V(501,367),V(410,338),V(494,214),V(579,222),V(382,314)}){
            float strength=.5f+.5f*sinf(s.time*2.18f+q.x*.68f);
            if(o.on[Glow])halo(d,b.p(q.x,q.y),31*fit,0xffca47,.39f*ease*light);
            if(o.on[Star]){
                halo(d,b.p(q.x,q.y),18*fit,0xffefa2,.16f*ease*light*strength);
                glint(d,b.p(q.x,q.y),fit*(2.2f+strength*4),b.c(0xfffee3,.46f*light*strength));
            }
        }
        // Faint moving reflection on the hammered crescent. The icons above
        // it stay fixed, even with very fast flow or reduced motion.
        if(o.on[Stream]){
            for(int k=0;k<7;k++){
                float u=std::fmod(s.time*.074f+hash(k+347),1.f);
                float angle=(u-.5f)*pi;
                float x=400-137*cosf(angle),y=355+189*sinf(angle);
                halo(d,b.p(x,y),8*fit,0xffe1a4,.26f*ease*light*sinf(u*pi));
            }
        }
        b.alpha=ease*smooth((s.enter-.34f)/.66f);
        for(int i=0;i<5;i++){
            float x=nav[i].x,y=nav[i].y;
            s.tab[i]=follow(s.tab[i],float(s.page==i),19,dt);
            float t=s.tab[i];
            if(t>.005f)b.orbit(x,y,t,s.time);
            if(s.held==10+i)b.dot(x,y,17,0xffffff,.12f);
            b.icon(i,x,y,t>.5f?0xffe59c:0xb9c8df,1.02f);
        }
        for(int i=0;i<4;i++){
            float x=HeaderX+i*HeaderStep;
            if(s.held==20+i)b.dot(x,HeaderY,12,0xffe9ad,.17f);
            b.icon(i+5,x,HeaderY,0xd1dced,.86f);
        }
        // 我方新增：刷新按钮（点击发 RefreshRequested，由 Kotlin 执行刷新）
        if(s.held==24)b.dot(RefreshX,RefreshY,12,0xffe9ad,.17f);
        b.icon(9,RefreshX,RefreshY,(ui&&ui->refreshing)?0xffe59c:0xd1dced,.86f);
        b.alpha*=smooth(s.fade);
        b.shift=(1-smooth(s.fade))*9;
        paintPage(b,s,ui);
    }
    int end=d->VtxBuffer.Size;
    if(fold>0){
        b.shift=0;b.alpha=fold;
        halo(d,b.p(307,265),fit*42,0x419cf9,.68f*fold);
        b.dot(307,265,23,0x0d2354);b.orbit(307,265,1,s.time);
        b.icon(0,307,265,0xffdd91);
    }
    for(int j=first;j<d->VtxBuffer.Size;j++){
        V &v=d->VtxBuffer[j].pos;
        float k=(j<end?fold*.96f:0);
        v=map.project({mix(v.x/fit+225,307,k),mix(v.y/fit+130,265,k)});
    }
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
