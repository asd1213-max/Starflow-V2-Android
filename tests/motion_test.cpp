#include "../app/src/main/cpp/motion.h"
#include <cassert>
#include <cstdio>
using namespace starflow;
int main(){
    for(int rate:{30,60,90,120,144,240}){
        for(int a=0;a<5;a++)for(int b=0;b<5;b++)if(a!=b){
            for(bool quick:{false,true}){
                PageMotion prev=PageMotion::sample(a,b,0,quick);
                for(int k=1;k<=rate;++k){
                    auto m=PageMotion::sample(a,b,k*30.f/rate,quick);
                    for(float t:{m.incoming,m.outgoing,m.toRing,m.fromRing,m.rail,m.scroll})
                        assert(t>=0&&t<=1);
                    assert(m.outgoing<=prev.outgoing&&m.incoming>=prev.incoming);
                    assert(m.fromRing<=prev.fromRing&&m.toRing>=prev.toRing);
                    prev=m;
                }
                assert(prev.incoming==1&&prev.outgoing==0&&prev.toRing==1);
            }
        }
        for(int k=0;k<rate*30;k++){
            float f=k*30.f/rate;
            SearchMotion m=SearchMotion::sample(f);
            assert(m.length>=12&&m.length<=176&&m.alpha>=0&&m.alpha<=1);
            assert((m.candidate>=0)==(f>=513&&f<549));
            assert(m.hits==(f>=515&&f<517));
            assert(m.empty==(f>=517&&f<586));
            assert(!(m.empty&&m.hits));
            assert(m.field>=0&&m.field<=4);
            TitleLight l(f);
            assert(l.x>=875&&l.x<=952&&l.y>=227&&l.y<=243);
            assert(l.energy>=0&&l.energy<=1);
            if(f>=176||f<=59||(f>=85&&f<149))assert(l.energy==0);
            FocusMotion s(f);
            assert(s.controls>=0&&s.controls<=1&&s.orbit>=0&&s.orbit<=1);
            assert(s.cut>=0&&s.cut<=1&&s.flare>=0&&s.flare<=.223f);
            if(f>86&&f<144)assert(s.orbit==0&&s.flare==0&&s.cut==1);
            if(f<76||f>=152)assert(s.controls==1&&s.orbit==1&&s.flare==0);
        }
    }
    assert(PageMotion::sample(3,4,0).rail==0);
    assert(PageMotion::sample(3,4,1).rail<.5f);
    assert(PageMotion::sample(0,1,2,true).incoming<PageMotion::sample(0,1,2).incoming);
    assert(SearchMotion::sample(466).length<176&&SearchMotion::sample(466).dy>7);
    assert(SearchMotion::sample(602).length<100&&SearchMotion::sample(604).alpha==0);
    assert(FocusMotion(141).controls>.7f&&FocusMotion(141).orbit==0);
    assert(TitleLight(71).x<890&&TitleLight(168).x>945);
    assert(TitleLight(70).energy==1&&TitleLight(176).energy==0);
    assert(FocusMotion(146).orbit>.4f&&FocusMotion(146).cut>.75f);
    assert(FocusMotion(148).flare>.2f&&FocusMotion(150).flare<.02f);
    assert(FocusMotion(81).flare>FocusMotion(82).flare);
    puts("PASS page changes, orbit, focus, search, composition and rail curves at six rates.");
}
