#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <cstddef>

namespace starflow {
// Times here are expressed in 30 Hz reference units, not display frames.
inline float unit(float a){return std::clamp(a,0.f,1.f);}
template<std::size_t N> inline float knots(const float (&v)[N],float t){
    float s=std::clamp(t,0.f,float(N-1));
    int j=std::min(int(s),int(N-2));
    return v[j]+(v[j+1]-v[j])*(s-j);
}
template<std::size_t N> inline float knots(const std::array<float,N>& v,float t){
    float s=std::clamp(t,0.f,float(N-1));
    int j=std::min(int(s),int(N-2));
    return v[j]+(v[j+1]-v[j])*(s-j);
}
struct PageMotion {
    float outgoing=0,incoming=1,fromRing=0,toRing=1,rail=1,scroll=1;
    float lift=0;
    static PageMotion sample(int from,int to,float age,bool shortTap=false){
        PageMotion m;
        if(from==to||age>=10)return m;
        // Exit and arrival are consecutive, not complementary cross-fades.
        // Text has inertia. The track and the scroll indicator are different
        // children, independently latched to the new page.
        const float regular[]={0,0,.61f,.78f,.90f,.95f,.975f,1};
        const float back[]={0,0,.45f,.75f,.86f,.91f,.965f,.99f,1};
        const float rapid[]={0,0,.20f,.74f,.93f,.97f,.99f,1};
        const float third[]={0,0,.57f,.80f,.86f,.91f,.94f,.97f,1};
        const float fourth[]={0,.50f,.73f,.83f,.90f,.94f,.98f,1};
        const float fifth[]={0,.56f,.79f,.88f,.92f,.95f,.97f,.99f,1};
        const float ring[]={0,.63f,.85f,.94f,.98f,1};
        const float railIn[]={0,.30f,.51f,.65f,.76f,.85f,.91f,.95f,.98f,1};
        m.outgoing=knots(std::array<float,3>{1,.52f,0},age);
        m.fromRing=knots(std::array<float,3>{1,.04f,0},age);
        m.toRing=knots(ring,age);
        m.incoming=knots(regular,age);
        m.rail=m.scroll=0;
        m.lift=-7*unit(age);
        if(to==0){
            m.incoming=knots(back,age);m.scroll=unit(age);
            m.fromRing=knots(std::array<float,3>{1,.19f,0},age);
            m.lift=2*unit(age);
        }else if(to==1&&shortTap){
            m.outgoing=knots(std::array<float,4>{1,.77f,.36f,0},age);
            m.fromRing=knots(std::array<float,3>{1,.38f,0},age);
            m.toRing=knots(std::array<float,5>{0,.50f,.73f,.92f,1},age);
            m.incoming=knots(rapid,age);m.lift=-7*unit(age-1);
        }else if(to==2){
            m.outgoing=knots(std::array<float,3>{1,.68f,0},age);
            m.fromRing=knots(std::array<float,4>{1,.51f,.06f,0},age);
            m.toRing=knots(std::array<float,6>{0,.19f,.59f,.87f,.96f,1},age);
            m.incoming=knots(third,age);
        }else if(to==3||to==4){
            bool last=to==4;
            m.outgoing=(last?.65f:.84f)*unit(1-age);
            m.fromRing=knots(std::array<float,3>{last?.45f:.69f,last?0.f:.12f,0},age);
            m.toRing=knots(std::array<float,6>{last?.26f:0.f,.54f,.79f,.9f,.97f,1},age);
            m.incoming=last?knots(fifth,age):knots(fourth,age);
            m.rail=knots(railIn,age);
            m.lift=last?-6.6f:0.f;
        }
        return m;
    }
};
struct SearchMotion {
    float dx=0,dy=0,length=176,alpha=0;
    int field=0,candidate=-1;
    bool hits=false,empty=false;
    static SearchMotion sample(float f){
        SearchMotion m;
        if(f<0 || (f>=15&&f<461) || f>=604)return m;
        m.alpha=1;
        if(f>=461&&f<482){
            // The input stays anchored to the moving lens while the right
            // cap extends. Width never scales the lettering.
            constexpr float left[]={23,21,18.7f,15.8f,10.9f,12.9f,7.7f,10.1f,6.3f,6.9f,6,4.3f,4.3f,4,1.2f,1.1f,.9f,.7f,.4f,.3f,.2f,0};
            constexpr float top[]={16,15,12.1f,10.2f,8.1f,7.3f,5.1f,5.1f,3.6f,3.2f,2.7f,1.9f,1.4f,1.1f,.7f,.4f,.3f,.1f,.2f,.1f,0};
            constexpr float alpha[]={0,.22f,.49f,.67f,.76f,.84f,.9f,.93f,.96f,.975f,.985f,1};
            constexpr float width[]={44,111,145,158,165,169,172,173,174,175,176};
            float t=f-461;
            m.dx=knots(left,t);m.dy=knots(top,t);m.length=knots(width,t);m.alpha=knots(alpha,t);
        }
        m.hits=f>=515&&f<517;
        m.empty=f>=517&&f<586;
        m.field=m.hits?4:f>=517&&f<549?1:f>=549&&f<579?2:f>=579&&f<586?3:0;
        if(f>=513&&f<549)m.candidate=f<515?0:f<517?1:f<529?2:3;
        if(f>=598){
            float t=f-598;
            constexpr float close[]={176,168,138,97,61,40,32};
            constexpr float opacity[]={1,.99f,.76f,.48f,.27f,.12f,0};
            constexpr float x[]={0,0,2,4,6,8,9};
            constexpr float y[]={0,0,.8f,2.7f,3.9f,5.3f,6};
            m.length=knots(close,t);m.alpha=knots(opacity,t);
            m.dx=knots(x,t);m.dy=knots(y,t);
            if(f>=599)m.field=4; // cleared field, no placeholder
        }
        return m;
    }
};
// Broad reflection over the title strip. Position is in instrument
// coordinates, independently of the paper tilt and of the cursor.
struct TitleLight {
    float x=885,y=236,energy=0;
    explicit TitleLight(float f){
        if(f>=59&&f<85){
            constexpr float centers[]={916,912,906,899,891,885,884,884,879,877};
            constexpr float height[]={236,232,232,239,242,240,239,239,232,229};
            x=knots(centers,(f-59)/2);
            y=knots(height,(f-59)/2);
            energy=unit(f-59)*unit((85-f)/9);
        }else if(f>=149&&f<176){
            x=951;y=228+13*unit((f-156)/9);
            energy=unit((f-149)/11);
        }
    }
};
struct FocusMotion {
    float controls=1,orbit=1,cut=0,flare=0;
    explicit FocusMotion(float f){
        if(f<76||f>=152)return;
        constexpr float exit[]={1,.58f,.29f,.20f,.15f,.05f,0};
        constexpr float enter[]={0,.21f,.55f,.82f,.91f,.96f,.99f,1};
        constexpr float off[]={1,1,.74f,.37f,.11f,0};
        constexpr float on[]={0,.095f,.405f,.79f,1};
        // Gold leaf briefly catches light before it folds out of view.
        // The wash over the crescent and the cut in the paint are not
        // additional opacity factors on the orbit itself.
        constexpr float fall[]={0,.025f,.218f,.161f,.064f,.014f,0};
        constexpr float rise[]={0,.016f,.074f,.165f,.222f,.089f,.018f,0};
        controls=knots(exit,f-76)+knots(enter,f-138);
        orbit=knots(off,f-80)+knots(on,f-144);
        cut=1-knots(std::array<float,5>{1,1,.69f,.14f,0},f-80)
             -knots(std::array<float,4>{0,.21f,.81f,1},f-145);
        flare=knots(fall,f-79)+knots(rise,f-144);
    }
};
} // namespace starflow

