// Standalone C++17 test. Does not need Android or ImGui.
#include "../app/src/main/cpp/reveal.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using starflow::Reveal;
static Reveal at(float frame){return Reveal((frame-176)/104);}
static void near(float a,float b){assert(std::abs(a-b)<.002f);}
int main(){
    assert(at(176).gain==0 && at(176).active());
    assert(!at(280).active() && at(280).gain==1 && at(280).body>1024);
    near(at(264).body,692);near(at(270).body,832);near(at(275).body,984.3f);
    near(at(255).title,884);near(at(262).title,937);
    // The left and right halves of the same toggle must never pop in together.
    for(int col=0;col<3;++col){
        int frame=col==0?264:col==1?270:275;
        float cx=688+145*col;
        assert(at(frame-1).body<cx-14);
        assert(at(frame).body>cx-14 && at(frame).body<cx+14);
        assert(at(frame+1).body>cx+14);
    }
    assert(at(275).body<998 && at(276).body>1014);
    assert(at(259).crescent(265)>.7f && at(259).crescent(441)==0);
    for(int rate : {30,60,90,120,144,240,1920}){
        Reveal prior(0);
        float crossed[3]={0,0,0};
        for(int i=0;i<=104*rate/30;++i){
            float enter=(30.f*i)/(104.f*rate);
            Reveal a(enter),b(enter);
            assert(a.body>=prior.body-.0002f && a.title>=prior.title-.0002f);
            assert(a.gain>=prior.gain-.00001f && a.gain<=1);
            for(float y=233;y<=473;y+=8){
                float v=a.crescent(y);
                assert(v>=0 && v<=1 && v>=prior.crescent(y)-.00001f);
            }
            for(int j=0;j<3;++j)
                if(!crossed[j] && a.body>=688+145*j)crossed[j]=a.tick;
            assert(a.body==b.body && a.gain==b.gain && a.title==b.title);
            prior=a;
        }
        for(int j=0;j<3;++j){
            float f=j==0?264:j==1?270:275;
            assert(std::abs(crossed[j]-f)<=30.f/rate+.3f);
        }
    }
    std::puts("PASS: monotone reveal, five-row switch frontier, title, crescent, rail and 7 sample rates.");
}
