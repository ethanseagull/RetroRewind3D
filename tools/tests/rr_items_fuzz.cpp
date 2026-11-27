// Host fuzz of Retro Rewind's Item Storm / All Items Can Land with twelve racers driving
// through the rain, using items and taking hits. Build with -D_GLIBCXX_ASSERTIONS
// -fsanitize=address,undefined where available. Usage: rr_items_fuzz <ItemSlot.bin> [frames]
#include "mkw/race_items.hpp"
#include "mkw/rr_items.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>
using namespace mkw;
static ItemSurface ground(Vec3,Vec3 p,float radius){
    ItemSurface s{};
    // A road floor (KCL type 0): a floor with no type would count as item road only and start
    // the 180-frame solid-fall countdown of a landed item (0x807965dc).
    if(p.y<radius){s.correction.y=radius-p.y;s.floorNormal={0,1,0};s.floorTypes=1;s.collided=true;}
    return s;
}
int main(int argc,char** argv){
    assert(argc>=2);
    std::ifstream f(argv[1],std::ios::binary);std::vector<uint8_t> bin((std::istreambuf_iterator<char>(f)),{});
    const unsigned frames=argc>2?unsigned(std::atoi(argv[2])):30000;
    for(unsigned mode:{rritems::ItemModeStorm,rritems::ItemModeRain}){
        rr::Settings s;s.set(rr::SETTING_ITEMMODE,uint8_t(mode));rritems::Context vs;
        rrItemRules()=rritems::rules(true,s,rritems::AllItems,vs);
        RaceItems items;std::vector<ItemBox> boxes;
        for(unsigned i=0;i<20;++i){ItemBox b;b.position={float(i%5)*600.f,180,float(i/5)*9000.f};boxes.push_back(b);}
        items.reset(boxes,12,mode*77+1);
        assert(items.loadOdds(bin.data(),bin.size(),0,false,false,false));
        std::array<ItemRacer,12> racers{};
        uint32_t rng=12345;auto rnd=[&](){rng=rng*1103515245u+12345u;return rng>>8;};
        for(unsigned i=0;i<12;++i){auto& r=racers[i];r.grounded=true;r.position={float(i%4)*400.f,0,float(i/4)*300.f};r.forward={0,0,1};r.up={0,1,0};r.speed=80;r.haveVelocity=true;}
        for(unsigned t=0;t<frames;++t){
            std::array<ItemInput,12> in{};
            for(unsigned i=0;i<12;++i){auto& r=racers[i];
                // Drive a lap of a 40000-long loop with some weaving, so the racers meet what fell.
                const float a=float(rnd()%1000)/1000.f*.2f-.1f;r.forward=normalized(Vec3{r.forward.x+a,0,r.forward.z},{0,0,1});
                r.velocity=r.forward*r.speed;r.position+=r.velocity;
                if(r.position.z>40000.f)r.position.z-=40000.f;if(std::fabs(r.position.x)>3000.f)r.forward.x=-r.forward.x;
                r.progress=r.position.z/40000.f+float(t/500);
                r.finished=t>frames-600&&i%3==0;r.unavailable=(rnd()%500)==0;r.inCannon=false;
                in[i]=items.autoItemInput(i);if(rnd()%7==0)in[i].use=true;
            }
            items.beforeStep(racers.data(),in.data(),12,true);
            if(rnd()%40==0)(void)items.karts().lightning(rnd()%12,60,false,false);
            items.afterStep(racers.data(),12,ground);
        }
        unsigned live=0;for(const auto& a:items.actors())live+=a.active;
        std::printf("mode %u: %u frames, %u live objects, rain %u, landed uses %u\n",mode,frames,live,
            [&]{unsigned n=0;for(auto v:items.qaRainSpawns)n+=v;return n;}(),[&]{unsigned n=0;for(auto v:items.qaLandedUses)n+=v;return n;}());
    }
    rrItemRules()={};
    std::puts("rr_items_fuzz: ok");
}
