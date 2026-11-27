#pragma once
// Retro Rewind's item and CPU rules (Pulsar engine 5211cdce), offline: what a
// race takes from RR's settings, and the pure parts of its item changes. The
// race code (race_items.cpp, item_native.cpp, race_grid.cpp) applies them;
// tools/tests/rr_items.cpp checks them on the host.
//
// Sources (RR repo, PulsarEngine/): PulsarSystem.cpp UpdateContext (offline
// branch: roomType NONE, so "isNotPublic" holds), Race/BinLoader.cpp,
// Race/ItemBehaviour.cpp ("from VP"), Race/CustomItems.cpp, Race/MegaTC.cpp,
// RetroRewind.cpp ItemBoxRespawn, Extra/Extra.cpp "Blue Shell Cooldown [ZPL]",
// Sound/MiscSound.cpp special item receive sound, Gamemodes/ItemRain.
// Retail addresses in comments are USA (RMCE) StaticR RAM.
#include <mkw/item_rules.hpp>
#include <mkw/rr_settings.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mkw {
namespace rritems {
inline constexpr std::uint32_t AllItems=rr::AllCustomItems;

// Pulsar's GameMode option of SETTING_ITEMMODE (SettingsParam.hpp).
enum ItemModeOption : std::uint8_t {ItemModeDefault=0,ItemModeRandom=1,ItemModeBlast=2,ItemModeRain=3,ItemModeStorm=4,ItemModeNone=5};

// BinLoader GetCustomItemSlot: which ItemSlot table the race loads.
enum class Table : std::uint8_t {Retail,RR,Random,Blast};
inline const char* tableFile(Table t){
    switch(t){case Table::RR:return "ItemSlotRR.bin";case Table::Random:return "ItemSlotRandom.bin";
    case Table::Blast:return "ItemSlotBlast.bin";default:return "ItemSlot.bin";}
}

// The race being set up, in Kinoko's RaceConfig terms.
struct Context {
    bool grandPrix=false,vs=true,battle=false,timeTrial=false,mirror=false;
    unsigned engineClass=2; // Kinoko RaceConfig: 0 50cc, 1 100cc, 2 150cc
    std::uint8_t ttMode=rr::TTMODE_150; // rr::raceChoices().ttMode
    bool ott=false; // offline Online-TT-style VS (PULSAR_MODE_OTT, rr_ott.hpp)
};
// Race::Is200cc (200ccParams.hpp), offline: the 100cc slot is 200cc unless
// mirror, the 50cc slot is 500cc; never in battle. (The gameplay worker's
// 200cc follows the same slots.)
inline bool is200cc(const Context& c){
    if(c.battle)return false;
    return c.engineClass==0||(c.engineClass==1&&!c.mirror);
}

struct Rules {
    bool active=false;            // Retro Rewind rules; false = the retail game unchanged
    Table table=Table::Retail;
    bool actionParam=false;       // RR's kartAIActionParam.bin (CommonAssets.szs overrides Common.szs)
    bool hardAi=false;            // kartAISpdParamRR.bin
    bool megaCloud=false;         // Thunder Cloud strike gives a Mega (MegaTC.cpp)
    bool allItemsCanLand=false;
    bool rain=false,storm=false;  // Item Rain / Item Storm spawning (VS and GP only)
    bool specialReceiveSound=false;
    bool blueCooldown=false;      // a Blue Shell blast resets the Blue timer to 900
    bool fallback=false;          // CustomItems.cpp DecideItemFallback replaces the zero-sum Mushroom
    bool feather=false;           // Feather.cpp (PULSAR_FEATHER): the Blooper slot is a Feather (TT 150F/200F)
    std::uint16_t boxRespawn=150; // item box respawn frames
    std::uint32_t customItems=AllItems;
    std::array<std::uint8_t,15> limits=ItemObjectLimits;
    // Battle Royale (BattleRoyale.cpp DisableItemPoof): no object leaves for excess
    // (ObjHolder's TryDisappearDueToExcess) unless it touches a fall boundary.
    bool noExcessPoof=false;
    // Battle Royale's item bubbles (ItemBubble.cpp): the local team's shells and bananas show
    // item_light, and its Fake Item Boxes their frame-1 look.
    bool royale=false;
    // Offline Online-TT-style VS (SETTING_OTTOFFLINE; OnlineTT.cpp): item objects vanish
    // (ItemVanish), no Item Rain, the player starts with a Triple Mushroom.
    bool ott=false;
    bool custom()const{return customItems!=AllItems;}
};

inline unsigned enabledCount(std::uint32_t bits){unsigned n=0;for(;bits;bits>>=1)n+=bits&1;return n;}

// ItemBehaviour.cpp, offline: the Random/Blast limits apply in friend rooms
// only, Battle Royale (a mode not ported) is off. Object types: Blue 5,
// Bob-omb 9, Blooper 10, POW 11, Bullet 13, Thunder Cloud 14.
inline std::array<std::uint8_t,15> objectLimits(std::uint32_t customItems){
    auto l=ItemObjectLimits;
    const bool custom=customItems!=AllItems;
    l[5]=custom&&enabledCount(customItems)<=5?12:1;
    l[13]=1;l[9]=3;
    l[10]=l[11]=l[14]=custom?16:1;
    return l;
}

// PulsarSystem::UpdateContext with roomType NONE, then the readers of each
// context bit.
inline Rules rules(bool active,const rr::Settings& s,std::uint32_t customItems,const Context& c){
    Rules r;r.active=active;
    if(!active)return r;
    const unsigned mode=s.get(rr::SETTING_ITEMMODE);
    r.table=mode==ItemModeRandom?Table::Random:mode==ItemModeBlast?Table::Blast:mode==ItemModeNone?Table::Retail:Table::RR;
    r.actionParam=true;
    r.hardAi=s.get(rr::SETTING_HARDAI)==1;              // HARDAI_ENABLED
    r.megaCloud=s.get(rr::SETTING_THUNDERCLOUD)==0;     // THUNDERCLOUD_MEGA (THUNDERCLOUD_NORMAL = 1)
    const bool rainBit=mode==ItemModeRain,stormBit=mode==ItemModeStorm;
    // ItemRain::IsItemRainEnabled: the bit and a VS or GP race, not Online-TT-style VS.
    const bool raceMode=(c.vs||c.grandPrix)&&!c.battle&&!c.timeTrial;
    r.ott=raceMode&&c.ott;
    r.rain=rainBit&&raceMode&&!r.ott;r.storm=stormBit&&raceMode&&!r.ott;
    // AllItemsCanLand.cpp: the setting, or the rain/storm bits (any mode).
    r.allItemsCanLand=s.get(rr::SETTING_ALLITEMSCANLAND)==1||rainBit||stormBit;
    r.specialReceiveSound=s.get(rr::SETTING_SPECIALITEMRECEIVE)==0; // SPECIALITEMRECEIVE_ENABLED
    r.blueCooldown=!(r.rain||r.storm);
    r.fallback=true;
    // PULSAR_FEATHER: the pack's INFO has Feather off, so only the port's TT Feather modes.
    r.feather=c.timeTrial&&(c.ttMode==rr::TTMODE_150_FEATHER||c.ttMode==rr::TTMODE_200_FEATHER);
    r.boxRespawn=s.get(rr::SETTING_ITEMBOXRESPAWN)==1||is200cc(c)?75:150;
    r.customItems=customItems&AllItems;
    r.limits=objectLimits(r.customItems);
    return r;
}

// CustomItems.cpp IsRestrictedFallbackItem / ShouldExcludeRestrictedFallbackItems.
inline bool restrictedFallback(unsigned item){return item==8||item==15||item==13||item==12||item==7;}
inline bool excludeRestricted(std::uint32_t bits){return bits==AllItems||enabledCount(bits)>6;}

// CustomItems.cpp GetRandomItemFromRow over one weight row. available(item):
// IsItemAvailable (an enabled item of a custom set always is; otherwise the
// item's whole use must fit its object capacity). random(total) returns
// [0,total). Returns 20 (none) only for an empty set.
template<class Available,class Random>
inline unsigned pickFromRow(const std::array<std::uint16_t,19>& row,std::uint32_t bits,bool excludeRestrictedItems,Available&& available,Random&& random){
    if(!bits)return 20;
    unsigned total=0;
    for(unsigned i=0;i<19;++i)if((bits>>i&1)&&row[i]&&!(excludeRestrictedItems&&restrictedFallback(i))&&available(i))total+=row[i];
    if(total){
        unsigned roll=random(total);
        for(unsigned i=0;i<19;++i)if((bits>>i&1)&&row[i]&&!(excludeRestrictedItems&&restrictedFallback(i))&&available(i)){
            if(roll<row[i])return i;roll-=row[i];
        }
    }
    for(unsigned i=0;i<19;++i)if((bits>>i&1)&&available(i))return i;
    return 4; // Mushroom
}

// CustomItems.cpp GetBestPlacement (AdjustPlacement at 0x807acbb4): with a
// custom set, the nearest row (same, then above, then below, widening) that
// holds an enabled, available item. rows(r) gives row r (0-based).
template<class Rows,class Available>
inline unsigned bestRow(unsigned row,unsigned rowCount,std::uint32_t bits,Rows&& rows,Available&& available){
    if(!rowCount||bits==AllItems||!bits)return row;
    if(row>=rowCount)row=rowCount-1;
    for(int d=0;d<int(rowCount);++d){
        const int cand[2]={int(row)-d,int(row)+d};
        for(int side=0;side<2;++side){
            if(side==1&&cand[0]==cand[1])continue;
            const int p=cand[side];if(p<0||p>=int(rowCount))continue;
            const auto& w=rows(unsigned(p));
            for(unsigned i=0;i<19;++i)if((bits>>i&1)&&w[i]&&available(i))return unsigned(p);
        }
    }
    return row;
}

// Special item receive sound (MiscSound.cpp, "[_Ro]"): the decide sound of
// Lightning, Star, Golden, Mega and Bullet is SE 0xE3 at pitch 1.15; with the
// Mega Thunder Cloud the cloud's 0xE4 becomes the same.
inline bool specialReceive(unsigned item){return (item>=8&&item<=11)||item==15;}

// Item Rain (ItemRain.cpp): object-type thresholds over NextLimited(0x8000).
struct RainWeight{std::uint16_t threshold;std::uint8_t objectType;};
inline constexpr std::array<RainWeight,13> RainWeights{{
    {0x199A,3},{0x2B86,2},{0x3ADA,8},{0x47AF,0},{0x5334,4},{0x5D71,7},{0x6667,12},
    {0x7005,1},{0x747B,13},{0x7852,9},{0x7C29,11},{0x7FAE,5},{0x8000,6}}};
inline unsigned rainObject(unsigned roll){for(const auto& w:RainWeights)if(roll<w.threshold)return w.objectType;return 6;}
inline constexpr float RainHeight=2500.f,RainRange=8000.f,RainForward=4500.f;
inline constexpr unsigned RainLightningFrame=1800,RainPeriod=6,RainLife=300;
// TryGenerateItemSpawn: a full holder still spawns (evicting its oldest object, ObjHolder::Spawn
// 0x8078cdf8) once that oldest object is this many frames old.
inline constexpr unsigned RainWait=180,StormWait=90,RainBombAge=20;
inline constexpr unsigned RainBombFuse=90; // DoSpawnItem: ObjBomb timer 90, ticking
// ItemRain.cpp's RNG is RaceTimerMgr's Random (seeded from the clock on the Wii; never reset in
// practice: its frame-2 reset sits behind the frame % 6 test). Same generator as the retail Random
// (Kinoko System::Random): NextLimited(n) = (next high word * n) >> 32.
struct RainRandom {
    std::uint64_t x=1;
    void seed(std::uint32_t s){x=s;}
    std::uint32_t next(std::uint32_t limit){x=0x690379B2B2E3D431ull*x+0x508EBDu;return std::uint32_t(((x>>32)*limit)>>32);}
};
// LapKOMisc.cpp DecideItemHook (0x807ba160): during Item Rain/Storm a box never gives an item that
// becomes a thrown or trailed object; those draws give a Mushroom (ItemId numbering).
inline bool rainBoxReplaced(unsigned item){return item<=3||item==6||item==7||(item>=16&&item<=18);}
// AllItemsCanLand.cpp: a racer that touches a landed Lightning, Mega, POW, Golden (as a Mushroom)
// or Bullet uses that item (inventory count +1, then the item's use function, which takes it back).
// Returns the ItemId used for a retail object type, or 20 (none) where the retail handler stays.
inline unsigned landedUse(unsigned objectType){
    switch(objectType){case 6:return 8;case 8:return 11;case 11:return 13;case 12:return 4;case 13:return 15;default:return 20;}
}
// Spawn draws per local human racer every RainPeriod race frames (ItemRain.cpp OnTimerUpdate).
inline unsigned rainSpawns(bool storm){return storm?3u:1u;}
}

// The rules of the race being played (set by main before RaceItems/RaceGrid reset).
inline rritems::Rules& rrItemRules(){static rritems::Rules r;return r;}

// Retro Rewind's CommonAssets.szs (Pulsar adds it to the Common archive holder
// after Common.szs, and the holder searches newest first, so its files replace
// Common.szs's: USA 0x805262ec). Read from the packs as Race/CommonAssets.szs,
// else from sdmc:/3ds/RetroRewind3D/Race/CommonAssets.szs.
namespace rrassets {
// Yaz0 -> raw bytes; plain U8 is copied. False if malformed.
inline bool expand(const std::uint8_t* in,std::size_t n,std::vector<std::uint8_t>& out){
    if(n>=4&&std::memcmp(in,"Yaz0",4)){out.assign(in,in+n);return true;}
    if(n<16)return false;
    const std::size_t size=std::size_t(in[4])<<24|std::size_t(in[5])<<16|std::size_t(in[6])<<8|in[7];
    out.clear();out.reserve(size);std::size_t at=16;
    while(out.size()<size){
        if(at>=n)return false;const std::uint8_t flags=in[at++];
        for(int bit=7;bit>=0&&out.size()<size;--bit){
            if(flags>>bit&1){if(at>=n)return false;out.push_back(in[at++]);continue;}
            if(at+1>=n)return false;
            const unsigned b1=in[at],b2=in[at+1];at+=2;
            const std::size_t back=((b1&15)<<8|b2)+1;std::size_t count=(b1>>4)+2;
            if(count==2){if(at>=n)return false;count=in[at++]+0x12u;}
            if(back>out.size())return false;
            for(std::size_t k=0;k<count&&out.size()<size;++k)out.push_back(out[out.size()-back]);
        }
    }
    return true;
}
// A file of a U8 archive by its name (any folder); false if absent.
inline bool find(const std::vector<std::uint8_t>& u8,const char* name,std::vector<std::uint8_t>& out){
    auto be=[&](std::size_t o)->std::uint32_t{return o+4<=u8.size()?std::uint32_t(u8[o])<<24|std::uint32_t(u8[o+1])<<16|std::uint32_t(u8[o+2])<<8|u8[o+3]:0;};
    if(u8.size()<32||be(0)!=0x55AA382Du)return false;
    const std::size_t root=be(4),count=be(root+8),strings=root+count*12;
    if(!count||strings>u8.size())return false;
    for(std::size_t i=1;i<count;++i){
        const std::uint32_t info=be(root+i*12),offset=be(root+i*12+4),size=be(root+i*12+8);
        if(info>>24)continue;
        const std::size_t s=strings+(info&0xffffff);if(s>=u8.size())continue;
        const char* entry=reinterpret_cast<const char*>(u8.data()+s);
        const std::size_t max=u8.size()-s;if(strnlen(entry,max)==max||std::strcmp(entry,name))continue;
        if(std::size_t(offset)+size>u8.size())return false;
        out.assign(u8.begin()+offset,u8.begin()+offset+size);return true;
    }
    return false;
}
// The named file of RR's CommonAssets.szs (cached per session); false when the
// player's RR import is not in the packs. Target builds only (rr_assets.cpp).
bool commonFile(const char* name,std::vector<std::uint8_t>& out);
bool available();
}
}
