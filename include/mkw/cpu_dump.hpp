#pragma once
// Per-tick CPU race state dump: the same bytes from the game (DIAG builds,
// switch file sdmc:/3ds/RetroRewind3D/cpu-dump.txt -> cpu-dump-N.bin per race load)
// and from the PC CPU simulator (tools/cpu_sim, env CPUSIM_DUMP=<file>), so
// the two can be compared tick for tick (with a host comparison script).
// Behaviour-neutral: it only reads state. Release builds compile it out.
//
// File: Header, then per simulation tick one TickRecord followed by
// TickRecord::count RacerRecords (written by CpuAi::step before it runs), and
// EventRecords where they happen. Little-endian (3DS and PC alike).
#include <mkw/rr_items.hpp>
#include <mkw/rr_settings.hpp>
#include <game/kart/KartObjectManager.hh>
#include <game/system/KPadDirector.hh>
#include <game/system/RaceConfig.hh>
#include <game/system/RaceManager.hh>
#include <game/system/ResourceManager.hh>
#include <game/system/RetroRewind.hh>
#include <game/field/ObjectDirector.hh>
#include <game/field/obj/ObjectBase.hh>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mkw::cpudump {
constexpr std::uint32_t HeaderMagic=0x50435544u;  // "DUCP"
constexpr std::uint32_t TickMagic=0x4b434954u;    // "TICK"
constexpr std::uint32_t EventMagic=0x544e5645u;   // "EVNT"
constexpr std::uint32_t DetailMagic=0x4c544544u;  // "DETL"
constexpr std::uint32_t Version=3;
// QaRoulette: a roulette started from outside the item step (main's QA autopilot
// roll for player 0, RaceItems::startRoulette without a box): a = racer.
// ForceFinish: RaceManager::qaForceFinish (a = racer).
enum Event : std::uint32_t { QaRoulette=1, ForceFinish=2 };

struct PlayerInfo { std::uint8_t type,character,vehicle,startPosition,driftIsAuto,team,pad0,pad1; };
struct Header {
    std::uint32_t magic=HeaderMagic,version=Version,size=sizeof(Header),race=0;
    std::uint8_t course,engineClass,mirror,cpuDifficulty,cpuVehicles,itemMode,gameMode,playerCount;
    std::uint8_t teams,humanTeam,battleType,count;
    std::uint32_t aiEngineClass,aiCpuMode,aiSeed,aiMirror;
    float courseLength;
    PlayerInfo players[12];
    char courseArchive[64];
    // RetroRewindRules / rritems::Rules as raw bytes with their sizes (PODs of
    // fixed-size members, the same layout on ARM and x86-64: checked by size).
    std::uint32_t kartRulesSize,itemRulesSize;
    std::uint8_t kartRules[64],itemRules[64];
    std::uint8_t settings[rr::SettingCount];std::uint8_t pad2[2];
    std::uint16_t customEngineClass,offlineCustomEngineClass;
    std::uint32_t customItems;
    std::uint8_t transmission[4];std::uint8_t ttMode,pad3[3];
    std::uint32_t aiFrame;   // CpuAi frame counter at the race's reset (carried over from the session's earlier races)
};
struct TickRecord {
    std::uint32_t magic=TickMagic,tick=0;
    std::uint8_t stage=0,introHeld=0,count=0,host0Trick=0;
    std::uint32_t raceTimer=0,driveMask=0;
    std::uint16_t host0Buttons=0,pad=0;
    float host0StickX=0,host0StickY=0;
    std::uint32_t aiRng=0,hazards=0;
    // FNV-1a hashes: the AI's landed hazards (this tick's), the course objects' poses and the
    // item system (actors, item windows, random numbers) after the previous tick.
    std::uint32_t hazardHash=0,objectHash=0,itemHash=0,pad2=0;
};
struct RacerRecord {
    float pos[3],vel[3],rot[4],speed,completion;
    std::uint16_t point,cmdButtons;
    std::uint8_t item,heldKind,heldCount,flags;   // flags: 1 roulette, 2 held, 4 inked, 8 itemCmd.use, 16 forwards, 32 backwards
    std::uint8_t lap,stuck,avoid,itemState;
    float cmdStick,baseSpeed;
    std::uint32_t status[4];                      // the kart's status bits (first 128)
};
struct EventRecord { std::uint32_t magic=EventMagic,tick=0,kind=0,a=0,b=0; };

struct State { std::FILE* file=nullptr; std::uint32_t tick=0,races=0,itemHash=0,detailFrom=0,detailTo=0; };
inline State& state(){static State s;return s;}
inline bool active(){return state().file!=nullptr;}

inline void event(Event kind,std::uint32_t a,std::uint32_t b=0);
// Opens the next dump file (game: per race load while the switch file exists; PC: CPUSIM_DUMP).
inline bool open(){
    auto& s=state();
    if(s.file){std::fclose(s.file);s.file=nullptr;}
    s.tick=0;s.itemHash=0;   // (dumps before this fix carry the previous race's last item hash into tick 0)
#if defined(__3DS__)
#ifndef MKW_RELEASE
    // cpu-dump.txt may hold "FROM TO": ticks whose item, object and hazard details are dumped too.
    if(std::FILE* f=std::fopen("sdmc:/3ds/RetroRewind3D/cpu-dump.txt","r")){
        unsigned a=0,b=0;if(std::fscanf(f,"%u %u",&a,&b)==2){s.detailFrom=a;s.detailTo=b;}std::fclose(f);
        char path[96];std::snprintf(path,sizeof path,"sdmc:/3ds/RetroRewind3D/cpu-dump-%u.bin",unsigned(s.races));
        s.file=std::fopen(path,"wb");
        if(s.file)std::setvbuf(s.file,nullptr,_IOFBF,64*1024);
    }
#endif
#else
    if(const char* d=std::getenv("CPUSIM_DETAIL")){unsigned a=0,b=0;if(std::sscanf(d,"%u %u",&a,&b)==2){s.detailFrom=a;s.detailTo=b;}}
    if(const char* path=std::getenv("CPUSIM_DUMP");path&&*path){
        s.file=std::fopen(path,"wb");
        if(s.file)std::setvbuf(s.file,nullptr,_IOFBF,1<<20);
    }
#endif
    ++s.races;
    Kinoko::System::RaceManager::s_qaForceFinishHook=[](std::uint32_t idx){event(ForceFinish,idx);};
    return s.file!=nullptr;
}
// Detail records (kind 1 items after the item step, 2 course objects, 3 hazards), only inside
// the FROM..TO tick window: magic, tick, kind, byte count, then the bytes.
inline bool detail(){const auto& s=state();return s.file&&s.tick>=s.detailFrom&&s.tick<s.detailTo;}
inline void detailRecord(std::uint32_t kind,const void* data,std::uint32_t bytes){
    auto& s=state();if(!s.file)return;
    const std::uint32_t head[4]={DetailMagic,s.tick,kind,bytes};std::fwrite(head,sizeof head,1,s.file);if(bytes)std::fwrite(data,bytes,1,s.file);
}
inline void close(){auto& s=state();if(s.file){std::fclose(s.file);s.file=nullptr;}}

// At CpuAi::reset (after the race scene is built and configured).
inline void begin(unsigned count,unsigned engineClass,unsigned cpuMode,std::uint32_t seed,bool mirror,float courseLength,std::uint32_t aiFrame){
    if(!open())return;
    using namespace Kinoko;
    Header h{};
    const auto& sc=System::RaceConfig::Instance()->raceScenario();
    h.race=state().races-1;
    h.course=std::uint8_t(sc.course);h.engineClass=sc.engineClass;h.mirror=sc.mirror;h.cpuDifficulty=sc.cpuDifficulty;h.cpuVehicles=sc.cpuVehicles;
    h.itemMode=sc.itemMode;h.gameMode=std::uint8_t(sc.gameMode);h.playerCount=std::uint8_t(sc.playerCount);
    h.teams=sc.teams;h.humanTeam=sc.humanTeam;h.battleType=sc.battleType;h.count=std::uint8_t(count);
    h.aiFrame=aiFrame;h.aiEngineClass=engineClass;h.aiCpuMode=cpuMode;h.aiSeed=seed;h.aiMirror=mirror;h.courseLength=courseLength;
    for(unsigned i=0;i<12;++i){const auto& p=sc.players[i];
        h.players[i]={std::uint8_t(p.type),std::uint8_t(p.character),std::uint8_t(p.vehicle),std::uint8_t(p.startPosition),std::uint8_t(p.driftIsAuto),std::uint8_t(p.team),0,0};}
    if(const char* a=System::ResourceManager::courseArchive())std::snprintf(h.courseArchive,sizeof h.courseArchive,"%s",a);
    const auto& kr=System::RetroRewindRules::Get();const auto& ir=rrItemRules();
    static_assert(sizeof kr<=sizeof h.kartRules&&sizeof ir<=sizeof h.itemRules);
    h.kartRulesSize=sizeof kr;std::memcpy(h.kartRules,&kr,sizeof kr);
    h.itemRulesSize=sizeof ir;std::memcpy(h.itemRules,&ir,sizeof ir);
    std::memcpy(h.settings,rr::settings().value.data(),rr::SettingCount);h.customEngineClass=rr::settings().customEngineClass;
    const auto& c=rr::raceChoices();h.offlineCustomEngineClass=c.offlineCustomEngineClass;h.customItems=rr::customItems();
    for(unsigned i=0;i<4;++i)h.transmission[i]=std::uint8_t(c.transmission[i]);h.ttMode=std::uint8_t(c.ttMode);
    std::fwrite(&h,sizeof h,1,state().file);
}

// The tick's head: race stage, the human's input for this tick, the AI mask.
struct Hash{std::uint32_t h=2166136261u;void add(const void* p,std::size_t n){auto* b=static_cast<const unsigned char*>(p);for(std::size_t i=0;i<n;++i){h^=b[i];h*=16777619u;}}
    template<class T>void operator()(const T& v){add(&v,sizeof v);}};
inline void tick(unsigned count,std::uint32_t driveMask,std::uint32_t aiRng,unsigned hazards,std::uint32_t hazardHash){
    auto& s=state();if(!s.file)return;
    using namespace Kinoko;
    const auto* race=System::RaceManager::Instance();
    TickRecord t{};t.tick=s.tick;t.count=std::uint8_t(count);t.driveMask=driveMask;t.aiRng=aiRng;t.hazards=hazards;t.hazardHash=hazardHash;t.itemHash=s.itemHash;
    if(const auto* objects=Field::ObjectDirector::Instance()){Hash h;for(const auto* o:objects->objects()){const auto& p=o->pos();h(p.x);h(p.y);h(p.z);}t.objectHash=h.h;
        if(detail()){struct O{std::uint32_t id;float x,y,z;};static O buf[1024];std::uint32_t n=0;
            for(const auto* o:objects->objects()){if(n>=1024)break;const auto& p=o->pos();buf[n++]={std::uint32_t(o->id()),p.x,p.y,p.z};}
            detailRecord(2,buf,n*sizeof(O));}}
    if(race){t.stage=std::uint8_t(race->stage());t.introHeld=race->introHeld();t.raceTimer=race->timer();}
    if(auto* host=System::KPadDirector::Instance()->hostController(0)){const auto& in=host->raceInputState();
        t.host0Buttons=in.buttons;t.host0StickX=in.stick.x;t.host0StickY=in.stick.y;t.host0Trick=std::uint8_t(in.trick);}
    std::fwrite(&t,sizeof t,1,s.file);
}
// A racer's kart and race fields; the caller adds the AI's and writes it.
inline void kart(unsigned i,RacerRecord& r){
    using namespace Kinoko;
    const auto* k=Kart::KartObjectManager::Instance()->object(i);
    const auto& p=k->pos();const auto& v=k->velocity();const auto& q=k->fullRot();
    r.pos[0]=p.x;r.pos[1]=p.y;r.pos[2]=p.z;r.vel[0]=v.x;r.vel[1]=v.y;r.vel[2]=v.z;
    r.rot[0]=q.v.x;r.rot[1]=q.v.y;r.rot[2]=q.v.z;r.rot[3]=q.w;r.speed=k->speed();
    const auto& pl=System::RaceManager::Instance()->player(i);r.completion=pl.raceCompletion();r.lap=std::uint8_t(pl.currentLap());
    const auto& st=k->status();std::memcpy(r.status,&st,std::min(sizeof r.status,sizeof st));
}
inline void racer(const RacerRecord& r){auto& s=state();if(s.file)std::fwrite(&r,sizeof r,1,s.file);}
inline void endTick(){auto& s=state();if(s.file&&++s.tick%600==0)std::fflush(s.file);}

// An outside intervention the simulator repeats at the same tick.
inline void event(Event kind,std::uint32_t a,std::uint32_t b){
    auto& s=state();if(!s.file)return;
    EventRecord e{};e.tick=s.tick;e.kind=kind;e.a=a;e.b=b;
    std::fwrite(&e,sizeof e,1,s.file);std::fflush(s.file);
}
}
