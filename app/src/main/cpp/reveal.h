#pragma once
#include <algorithm>
#include <cstddef>

namespace starflow {
// The leading wash, the title and the lettering are three parts of the
// same opening stroke. All distances below are measured BEFORE projection.
// Each knot advances one sample at 30 Hz; the clock itself is continuous.
struct Reveal {
    float tick, body, title, gain;
    explicit Reveal(float enter) : tick(176.f+104.f*enter) {
        // Local x at the actual letter / track cut, not the blue outer rim.
        // In gaps with no ink, constrain interpolation by the adjacent runs.
        constexpr float lettering[] = {
            548,565,582,603,625,648,669,692,711,730,758,
            781.75f,804,832,855,884,921,954,984.3f,1015,1045
        };
        constexpr float top[] = {
            861,873,884,893,899,904,907,910,915,937,954,962,973,988,996,1000
        };
        constexpr float exposure[] = {0,.04f,.15f,.265f,.415f,.56f,1.f};
        body=curve(lettering,tick-257);
        title=curve(top,tick-253);
        gain=curve(exposure,tick-258);
    }
    bool active() const {return tick<280;}
    // A soft wave down the crescent. Interpolate the delay from the y of
    // each point, not an icon ID: one side can be wet while the other is dry.
    float crescent(float y) const {
        constexpr float centers[]={253.0f,256.8f,261.0f,262.0f,265.45f,270.0f,274.3f};
        float mid=curve(centers,(y-221.f)/44.f);
        float span=std::clamp((y-265.f)/44.f,0.f,1.f);
        return smooth(.5f+(tick-mid)/(10.2f-2.75f*span));
    }
    static float smooth(float t) {
        t=std::clamp(t,0.f,1.f);
        return t*t*(3-2*t);
    }
private:
    // Monotone Hermite interpolation. Avoid a velocity step at every knot,
    // without overshooting a short or nearly stationary interval.
    template<std::size_t N> static float curve(const float (&p)[N],float t) {
        if(t<=0)return p[0];
        if(t>=N-1)return p[N-1];
        int i=int(t);
        float u=t-i, d=p[i+1]-p[i];
        auto slope=[](float a,float b){return a*b>0?2*a*b/(a+b):0.f;};
        float a=i?slope(p[i]-p[i-1],d):d;
        float b=i+2<int(N)?slope(d,p[i+2]-p[i+1]):d;
        return p[i]+smooth(u)*d+u*(1-u)*((1-u)*a-u*b);
    }
};
} // namespace starflow
