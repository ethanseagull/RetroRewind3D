// Host checks of Retro Rewind's item rules (include/mkw/rr_items.hpp) and of the
// item draws they change (RaceItems::choose), against the retail and RR tables.
// Usage: rr_items <retail ItemSlot.bin> <RR CommonAssets.szs>
#include "mkw/race_items.hpp"
#include "mkw/rr_items.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
using namespace mkw;

static std::vector<uint8_t> readAll(const char* path){
    std::ifstream f(path,std::ios::binary);assert(f);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)),{});
}
// Table t, row r (1-based) of an ItemSlot.bin, item-major as stored.
static std::array<uint16_t,19> row(const std::vector<uint8_t>& bin,unsigned t,unsigned r){
    size_t o=1;
    for(unsigned i=0;i<t;++i)o+=2+size_t(bin[o])*bin[o+1];
    const unsigned ranks=bin[o];o+=2;std::array<uint16_t,19> w{};
    for(unsigned it=0;it<19;++it)w[it]=bin[o+it*ranks+(r-1)];
    return w;
}
static RaceItems::ItemRoll lastRoll;
// Object types at their limit before the draw: the racers before it in this frame still spin
// their roulettes, and a spinning prize counts toward the limits (USA 0x8078ff00).
static std::array<bool,15> blockedTypes{};
// Draws for each of `count` racers; racer i is in position i+1.
static void draws(RaceItems& items,unsigned count,const std::vector<uint8_t>& bin,bool grandPrix,
                  void (*check)(unsigned player,const RaceItems::ItemRoll&,const std::vector<uint8_t>&,bool)){
    items.reset({},count);
    assert(items.loadOdds(bin.data(),bin.size(),0,false,false,grandPrix));
    std::array<ItemRacer,12> racers{};
    for(unsigned i=0;i<count;++i){racers[i].progress=float(100-i);racers[i].grounded=true;}
    std::array<ItemInput,12> inputs{};
    items.beforeStep(racers.data(),inputs.data(),count,true);
    items.afterStep(racers.data(),count,nullptr);
    RaceItems::rollLog=[](const RaceItems::ItemRoll& r){lastRoll=r;};
    for(unsigned i=0;i<count;++i){
        for(unsigned t=0;t<15;++t)blockedTypes[t]=items.objectCount(t)>=items.objectLimit(t);
        assert(items.startRoulette(i));check(i,lastRoll,bin,grandPrix);
    }
    RaceItems::rollLog=nullptr;
}
// The draw's weights: the table row, less the items the spawn timers hold back at the start
// (Lightning, Blue, Blooper, POW).
static void expectRow(unsigned player,const RaceItems::ItemRoll& r,const std::vector<uint8_t>& bin,bool grandPrix){
    const bool cpu=player!=0;
    auto w=row(bin,grandPrix?(cpu?1:0):(cpu?3:2),player+1);
    w[8]=w[7]=w[12]=w[13]=0;
    for(unsigned i=0;i<19;++i)if(blockedTypes[ItemObjects[i].type])w[i]=0;
    assert(r.position==player+1&&r.row==player+1);
    for(unsigned i=0;i<19;++i)assert(r.weights[i]==w[i]);
}
static ItemSurface flatGround(Vec3,Vec3 p,float radius){
    ItemSurface s{};
    // A road floor (KCL type 0): a floor with no type would count as item road only and start
    // the 180-frame solid-fall countdown of a landed item (0x807965dc).
    if(p.y<radius){s.correction.y=radius-p.y;s.floorNormal={0,1,0};s.floorTypes=1;s.collided=true;}
    return s;
}
static void stepAll(RaceItems& items,std::array<ItemRacer,12>& racers,unsigned count){
    std::array<ItemInput,12> inputs{};
    items.beforeStep(racers.data(),inputs.data(),count,true);
    items.afterStep(racers.data(),count,flatGround);
}
static unsigned rained(const RaceItems& items){
    unsigned n=0;for(const auto& a:items.actors())if(a.active&&a.rainFrame)++n;return n;
}
// Item Rain / Storm (ItemRain.cpp): spawns every 6 race frames per local racer (1, Storm 3),
// 4500-12500 ahead and up to 8000 aside, 2500 up; no Lightning before frame 1800; gone after 300.
static void rainChecks(bool storm){
    rr::Settings s;s.set(rr::SETTING_ITEMMODE,storm?rritems::ItemModeStorm:rritems::ItemModeRain);
    rritems::Context vs;rrItemRules()=rritems::rules(true,s,rritems::AllItems,vs);
    assert(rrItemRules().rain!=storm&&rrItemRules().storm==storm&&rrItemRules().allItemsCanLand);
    RaceItems items;items.reset({},12);
    std::array<ItemRacer,12> racers{};
    // The other racers far away and out of play; racer 0 drives along +z from the origin.
    for(unsigned i=0;i<12;++i){racers[i].progress=float(100-i);racers[i].grounded=true;racers[i].position={float(i)*30000.f,0,-50000.f*float(i)};racers[i].unavailable=i!=0;}
    racers[0].position={0,0,0};racers[0].forward={0,0,1};racers[0].up={0,1,0};
    unsigned spawned=0,lightning=0;bool sawAir=false;
    for(unsigned frame=1;frame<=2400;++frame){
        const unsigned before=rained(items);
        racers[0].position.z+=200.f;
        stepAll(items,racers,12);
        const unsigned after=rained(items);
        for(const auto& a:items.actors())if(a.active&&a.rainFrame){
            assert(a.rainFrame<=frame&&frame-a.rainFrame<=rritems::RainLife);
            assert(a.scattered&&a.ownerImmunity==0);
            if(a.rainFrame==frame){
                // Spawned this frame (beforeStep), moved once by afterStep.
                assert(a.kind!=ItemKind::ThunderCloud&&a.kind!=ItemKind::Blooper);
                assert(frame>=rritems::RainLightningFrame||a.kind!=ItemKind::Lightning);
                lightning+=a.kind==ItemKind::Lightning;
                sawAir|=a.position.y>2000.f;
                const float ahead=a.position.z-(racers[0].position.z),aside=a.position.x;
                assert(ahead>=rritems::RainForward-1&&ahead<=rritems::RainForward+rritems::RainRange+1&&std::fabs(aside)<=rritems::RainRange+1);
                if(a.kind==ItemKind::Bobomb)assert(a.fuse<=int(rritems::RainBombFuse));
                ++spawned;
            }
        }
        if(frame%6)assert(after<=before);
    }
    std::printf("rain storm=%d: air=%d lightning=%u spawned=%u\n",int(storm),int(sawAir),lightning,spawned);
    assert(sawAir);
    // Five draws per spawn rarely all meet a full holder: most periods spawn.
    const unsigned expected=2400/6*rritems::rainSpawns(storm);
    std::printf("rain storm=%d: %u spawns of %u draws\n",int(storm),spawned,expected);
    assert(spawned>expected*7/10&&spawned<=expected);
    rrItemRules()={};
}
// Item Rain's +0x164 stamp stays with the pool object: a Mushroom a struck racer drops reuses a
// pool object a rained Mushroom left (the last freed is taken first), keeps that old stamp, and
// OnTimerUpdate removes it at once when the stamp is over 300 frames old. Returns the frames the
// dropped Mushroom stayed (rain=false: Rain off, it stays).
static unsigned droppedMushroomLife(bool rain){
    rr::Settings s;s.set(rr::SETTING_ITEMMODE,rain?rritems::ItemModeRain:0);
    rritems::Context vs;rrItemRules()=rritems::rules(true,s,rritems::AllItems,vs);
    RaceItems items;items.reset({},12);
    std::array<ItemRacer,12> racers{};
    for(unsigned i=0;i<12;++i){racers[i].progress=float(100-i);racers[i].grounded=true;racers[i].position={float(i)*30000.f,0,-50000.f*float(i)};racers[i].unavailable=i!=0;}
    racers[0].position={0,0,0};racers[0].forward={0,0,1};racers[0].up={0,1,0};
    // Rain for 1500 frames, racer 0 standing still: rained Mushrooms land ahead and leave.
    unsigned frame=0;
    for(;frame<1500;++frame)stepAll(items,racers,12);
    std::array<bool,RaceItems::MaxActors> before{};
    for(unsigned i=0;i<RaceItems::MaxActors;++i)before[i]=items.actors()[i].active;
    assert(items.give(0,ItemKind::Mushroom));
    {std::array<ItemInput,12> inputs{};items.beforeStep(racers.data(),inputs.data(),12,true);
     assert(items.karts().lightning(0,60,false,false));items.afterStep(racers.data(),12,flatGround);++frame;}
    int slot=-1;
    for(unsigned f=0;f<40&&slot<0;++f){
        for(unsigned i=0;i<RaceItems::MaxActors;++i){const auto& a=items.actors()[i];
            if(a.active&&a.kind==ItemKind::Mushroom&&std::fabs(a.position.z)<2000.f&&std::fabs(a.position.x)<2000.f)slot=int(i);}
        if(slot<0){stepAll(items,racers,12);++frame;}
    }
    assert(slot>=0);
    if(rain)assert(items.actors()[slot].rainFrame!=0); // a used pool object's stamp
    else assert(items.actors()[slot].rainFrame==0);
    unsigned life=0;
    const uint32_t stamp=items.actors()[slot].rainFrame;const unsigned found=frame;
    while(life<400&&items.actors()[slot].active&&items.actors()[slot].kind==ItemKind::Mushroom){stepAll(items,racers,12);++frame;++life;}
    // Gone on the first race frame more than 300 after its stamp (that step's frame is `frame`).
    if(rain)assert(frame==std::max<unsigned>(found+1,stamp+301));
    std::printf("dropped mushroom rain=%d: stamp %u found at frame %u, gone after %u frames\n",int(rain),unsigned(stamp),found,life);
    rrItemRules()={};return life;
}
// All Items Can Land (AllItemsCanLand.cpp): a struck racer drops its Lightning, and the racer
// that touches it uses the Lightning; under retail rules the Lightning is lost.
static unsigned lightningDropAndTouch(bool rr){
    rr::Settings s;s.set(rr::SETTING_ALLITEMSCANLAND,1);
    rritems::Context vs;rrItemRules()=rritems::rules(rr,s,rritems::AllItems,vs);
    RaceItems items;items.reset({},3);
    std::array<ItemRacer,12> racers{};
    for(unsigned i=0;i<3;++i){racers[i].progress=float(100-i);racers[i].grounded=true;racers[i].position={float(i)*5000.f,0,0};racers[i].forward={0,0,1};}
    assert(items.give(0,ItemKind::Lightning));
    {std::array<ItemInput,12> inputs{};items.beforeStep(racers.data(),inputs.data(),3,true);
     assert(items.karts().lightning(0,60,false,false));items.afterStep(racers.data(),3,flatGround);}
    int slot=-1;
    for(unsigned f=0;f<40&&slot<0;++f){
        for(unsigned i=0;i<RaceItems::MaxActors;++i)if(items.actors()[i].active&&items.actors()[i].kind==ItemKind::Lightning)slot=int(i);
        if(slot<0)stepAll(items,racers,3);
    }
    if(!rr){assert(slot<0);rrItemRules()={};return 0;}
    assert(slot>=0&&items.actors()[slot].scattered);
    for(unsigned f=0;f<60;++f)stepAll(items,racers,3); // it lands and grows
    assert(items.actors()[slot].active);
    racers[2].position=items.actors()[slot].position;
    unsigned flashes=0;
    for(unsigned f=0;f<3&&items.actors()[slot].active;++f){
        stepAll(items,racers,3);
        for(const auto& e:items.events())if(e.effect==ItemEffect::LightningFlash&&e.player==2)++flashes;
    }
    assert(!items.actors()[slot].active);
    rrItemRules()={};return flashes;
}
int main(int argc,char** argv){
    assert(argc==3);
    const auto retail=readAll(argv[1]);
    const auto szs=readAll(argv[2]);
    std::vector<uint8_t> u8,rrTable,random,blast,spd,act;
    assert(rrassets::expand(szs.data(),szs.size(),u8));
    assert(rrassets::find(u8,"ItemSlotRR.bin",rrTable)&&rrTable.size()==1811);
    assert(rrassets::find(u8,"ItemSlotRandom.bin",random)&&random.size()==1811);
    assert(rrassets::find(u8,"ItemSlotBlast.bin",blast)&&blast.size()==1811);
    assert(rrassets::find(u8,"kartAISpdParamRR.bin",spd)&&spd.size()==4992);
    assert(rrassets::find(u8,"kartAIActionParam.bin",act)&&act.size()==1152);
    std::vector<uint8_t> none;assert(!rrassets::find(u8,"ItemSlot.bin",none));

    // Settings -> rules (Pulsar defaults: every option 0).
    rr::Settings s;rritems::Context vs;
    auto r=rritems::rules(false,s,rritems::AllItems,vs);
    assert(!r.active&&r.table==rritems::Table::Retail&&!r.megaCloud&&r.boxRespawn==150&&r.limits==ItemObjectLimits);
    r=rritems::rules(true,s,rritems::AllItems,vs);
    assert(r.active&&r.table==rritems::Table::RR&&r.megaCloud&&!r.hardAi&&r.actionParam&&r.specialReceiveSound&&
           r.blueCooldown&&!r.allItemsCanLand&&!r.rain&&r.boxRespawn==150&&r.limits==ItemObjectLimits&&r.fallback);
    rritems::Context cc200=vs;cc200.engineClass=1;
    assert(rritems::rules(true,s,rritems::AllItems,cc200).boxRespawn==75);
    cc200.mirror=true;assert(rritems::rules(true,s,rritems::AllItems,cc200).boxRespawn==150);
    s.set(rr::SETTING_ITEMBOXRESPAWN,1);assert(rritems::rules(true,s,rritems::AllItems,vs).boxRespawn==75);
    s.set(rr::SETTING_ITEMMODE,rritems::ItemModeNone);assert(rritems::rules(true,s,rritems::AllItems,vs).table==rritems::Table::Retail);
    s.set(rr::SETTING_ITEMMODE,rritems::ItemModeRandom);assert(rritems::rules(true,s,rritems::AllItems,vs).table==rritems::Table::Random);
    s.set(rr::SETTING_ITEMMODE,rritems::ItemModeBlast);assert(rritems::rules(true,s,rritems::AllItems,vs).table==rritems::Table::Blast);
    s.set(rr::SETTING_ITEMMODE,rritems::ItemModeRain);r=rritems::rules(true,s,rritems::AllItems,vs);
    assert(r.table==rritems::Table::RR&&r.rain&&!r.storm&&r.allItemsCanLand&&!r.blueCooldown);
    rritems::Context tt;tt.vs=false;tt.timeTrial=true;r=rritems::rules(true,s,rritems::AllItems,tt);
    assert(!r.rain&&r.allItemsCanLand&&r.blueCooldown);
    s.set(rr::SETTING_ITEMMODE,0);s.set(rr::SETTING_THUNDERCLOUD,1);s.set(rr::SETTING_HARDAI,1);s.set(rr::SETTING_SPECIALITEMRECEIVE,1);
    r=rritems::rules(true,s,rritems::AllItems,vs);assert(!r.megaCloud&&r.hardAi&&!r.specialReceiveSound);
    // Feather: TT 150F/200F only.
    tt.ttMode=rr::TTMODE_200_FEATHER;assert(rritems::rules(true,rr::Settings{},rritems::AllItems,tt).feather);
    assert(!rritems::rules(false,rr::Settings{},rritems::AllItems,tt).feather);
    vs.ttMode=rr::TTMODE_150_FEATHER;assert(!rritems::rules(true,rr::Settings{},rritems::AllItems,vs).feather);vs.ttMode=0;
    // ItemBehaviour.cpp limits: Blue 12 for five or fewer items, Blooper/POW/Cloud 16 for any custom set.
    auto l=rritems::objectLimits(0x7);assert(l[5]==12&&l[10]==16&&l[11]==16&&l[14]==16&&l[13]==1&&l[9]==3&&l[0]==12);
    l=rritems::objectLimits(0x3F);assert(l[5]==1&&l[10]==16);
    assert(rritems::objectLimits(rritems::AllItems)==ItemObjectLimits);

    RaceItems items;
    // Retail: VS draws tables 2/3, Grand Prix 0/1, unchanged by an inactive rule set.
    rrItemRules()=rritems::rules(false,rr::Settings{},rritems::AllItems,vs);
    draws(items,12,retail,false,expectRow);
    draws(items,12,retail,true,expectRow);
    // RR rules: ItemSlotRR.bin rows, same draw gates.
    rrItemRules()=rritems::rules(true,rr::Settings{},rritems::AllItems,vs);
    draws(items,12,rrTable,false,expectRow);
    draws(items,12,rrTable,true,expectRow);
    draws(items,12,random,false,expectRow);
    draws(items,12,blast,true,expectRow);
    // RR's VS tables are retail's; its GP, online and battle tables differ.
    for(unsigned rk=1;rk<=12;++rk){assert(row(rrTable,2,rk)==row(retail,2,rk)&&row(rrTable,3,rk)==row(retail,3,rk));}
    assert(row(rrTable,0,1)!=row(retail,0,1)&&row(rrTable,1,12)!=row(retail,1,12));
    // A custom set of Bananas only: every draw is a Banana; rows without one move to the
    // nearest row with one (AdjustPlacement).
    rrItemRules()=rritems::rules(true,rr::Settings{},1u<<2,vs);
    draws(items,12,retail,false,[](unsigned player,const RaceItems::ItemRoll& r,const std::vector<uint8_t>& bin,bool){
        const bool cpu=player!=0;unsigned want=player+1;
        auto bananaRow=[&](unsigned rk){return row(bin,cpu?3:2,rk)[2]>0;};
        if(!bananaRow(want)){for(unsigned d=1;d<12;++d){if(want>d&&bananaRow(want-d)){want-=d;break;}if(want+d<=12&&bananaRow(want+d)){want+=d;break;}}}
        assert(r.row==want&&r.result==ItemKind::Banana);
        for(unsigned i=0;i<19;++i)assert(i==2?r.weights[i]==row(bin,cpu?3:2,want)[2]:r.weights[i]==0);
    });
    // No items at all: the roulette gives nothing.
    rrItemRules()=rritems::rules(true,rr::Settings{},0,vs);
    draws(items,3,retail,false,[](unsigned,const RaceItems::ItemRoll& r,const std::vector<uint8_t>&,bool){assert(r.total==0&&r.result==ItemKind::None);});
    // Fallback: Lightning alone, held back by its timer, falls back to the row's own items
    // (set of one, so restricted items are not excluded): Lightning.
    rrItemRules()=rritems::rules(true,rr::Settings{},1u<<8,vs);
    draws(items,12,retail,false,[](unsigned,const RaceItems::ItemRoll& r,const std::vector<uint8_t>&,bool){assert(r.total==0&&r.result==ItemKind::Lightning);});
    // pickFromRow: restricted items left out for the full set.
    std::array<uint16_t,19> w{};w[8]=50;w[0]=1;
    unsigned got=rritems::pickFromRow(w,rritems::AllItems,true,[](unsigned){return true;},[](unsigned){return 0u;});
    assert(got==0);
    // Balloon Battle item columns: retail gaps (1,3)/(1,4)/(2,5) by player count, RR (0,3).
    std::array<uint16_t,12> scores{};std::array<RaceTeam,12> teams{};teams.fill(RaceTeam::None);
    scores[1]=1;assert(battleItemColumn(false,0,4,scores,teams)==1&&battleItemColumn(false,0,4,scores,teams,true)==2);
    scores[1]=4;assert(battleItemColumn(false,0,12,scores,teams)==2&&battleItemColumn(false,0,12,scores,teams,true)==3);
    scores[1]=0;assert(battleItemColumn(false,0,12,scores,teams,true)==1);
    scores[1]=5;assert(battleItemColumn(true,0,12,scores,teams)==battleItemColumn(true,0,12,scores,teams,true)); // coins unchanged
    // Item Rain / Storm box prizes (DecideItemHook): a thrown or trailed item becomes a Mushroom.
    {rr::Settings rain;rain.set(rr::SETTING_ITEMMODE,rritems::ItemModeRain);
     rrItemRules()=rritems::rules(true,rain,1u<<0,vs);
     draws(items,4,retail,false,[](unsigned,const RaceItems::ItemRoll& r,const std::vector<uint8_t>&,bool){assert(r.result==ItemKind::GreenShell&&r.given==ItemKind::Mushroom);});
     rrItemRules()=rritems::rules(true,rain,1u<<9,vs);
     draws(items,4,retail,false,[](unsigned player,const RaceItems::ItemRoll& r,const std::vector<uint8_t>&,bool){
         // The Star's capacity is 3 and the three spinning Stars before count (0x80790bdc -> 0x8078ff00):
         // the fourth roulette's prize is a Mushroom.
         assert(r.result==ItemKind::Star&&r.given==(player<3?ItemKind::Star:ItemKind::Mushroom));});}
    for(unsigned i=0;i<19;++i)assert(rritems::rainBoxReplaced(i)==(i<=3||i==6||i==7||i>=16));
    assert(rritems::landedUse(6)==8&&rritems::landedUse(8)==11&&rritems::landedUse(11)==13&&rritems::landedUse(12)==4&&rritems::landedUse(13)==15&&rritems::landedUse(10)==20);
    rainChecks(false);rainChecks(true);
    assert(droppedMushroomLife(true)<=300);assert(droppedMushroomLife(false)>=60);
    assert(lightningDropAndTouch(true)==1);lightningDropAndTouch(false);
    rrItemRules()={};
    std::puts("rr_items: ok");
}
