#pragma once
// Retro Rewind's settings (Pulsar 5211cdce, Settings/SettingsParam.hpp) and
// the per-race choices its pages make (transmission, TT mode). The menus
// write them, the race reads them. Every setting defaults to option 0 as in
// Pulsar (Settings::Mgr::Init); the custom engine class to 150.
// Saved to sd:/3ds/RetroRewind3D/rr-settings.dat: "MKRR0001", the 66 option
// bytes in Pulsar's settingDefs order, the custom engine class (u16 LE), a
// spare byte pair, then a CRC-32 of everything before it.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace rr {
// Each id is the setting title's BMG id in Retro Rewind's text.
enum SettingId : std::uint32_t {
 SETTING_BRAKEDRIFT=0x63000,SETTING_HARDAI=0x63001,SETTING_INPUTDISPLAY=0x63002,SETTING_MIIHEADS=0x63003,
 SETTING_SPEEDOMETER=0x63004,SETTING_AUTOACCELERATION=0x63005,SETTING_BATTLEGLITCH=0x64000,SETTING_FPS=0x64001,
 SETTING_BLOOM=0x64002,SETTING_FOV=0x64003,SETTING_NAMETAG=0x64004,SETTING_LIGHTNINGFLASH=0x64005,
 SETTING_FASTMENUS=0x65000,SETTING_LAYOUT=0x65001,SETTING_BOOT=0x65A00,SETTING_HUDCOLOR=0x65A01,
 SETTING_ONLINERANDOMBUTTON=0x66000,SETTING_PREDICTIONREMOVAL=0x66001,SETTING_STREAMERMODE=0x66002,
 SETTING_INFINITEMATCHMAKINGTIMEOUT=0x66003,SETTING_DISPLAYCUSTOMSKINS=0x66004,SETTING_CTMUSIC=0x67000,
 SETTING_MUSIC=0x67001,SETTING_MUSICSPEEDUP=0x67002,SETTING_SPECIALITEMRECEIVE=0x67003,SETTING_BATTLETEAMS=0x68000,
 SETTING_BATTLEELIMINATION=0x68001,SETTING_FROOMCC=0x69000,SETTING_KARTSELECT=0x69001,SETTING_CHARSELECT=0x69002,
 SETTING_RANKINGS=0x69003,SETTING_VR=0x69004,SETTING_RACECOUNT=0x69A00,SETTING_ITEMMODE=0x69A01,
 SETTING_TRACKSELECTION=0x69A02,SETTING_HOSTWINS=0x6A000,SETTING_ALLOWMIIHEADS=0x6A001,SETTING_ITEMBOXRESPAWN=0x6A002,
 SETTING_THUNDERCLOUD=0x6A003,SETTING_FORCETRANSMISSION=0x6A004,SETTING_ALLITEMSCANLAND=0x6A005,
 SETTING_VANILLAMODE=0x6A006,SETTING_MIRROR=0x6A007,SETTING_ALLOWBRAKEDRIFT=0x6A008,SETTING_ALLOWUMTS=0x6A009,
 SETTING_ALLOWHYBRIDDRIFT=0x6A00A,SETTING_OTTONLINE=0x6B000,SETTING_OTTOFFLINE=0x6B001,
 SETTING_OTTALLOWCHANGECOMBO=0x6B002,SETTING_OTTALLOWUMTS=0x6B003,SETTING_OTTMUTEPTANDPLAYERS=0x6B004,
 SETTING_KOENABLED=0x6C000,SETTING_KOFINAL=0x6C001,SETTING_KO1V1FINALE=0x6C002,SETTING_KOPERRACE=0x6CA00,
 SETTING_RACESPERKO=0x6CA01,SETTING_KOELIMTHRESHOLD=0x6CA02,SETTING_KOELIMCHANGE=0x6CA03,
 SETTING_KOROYALEENABLED=0x70000,SETTING_KOROYALEBALLOONS=0x70A00,SETTING_KOROYALELAPMULTIPLIER=0x70A01,
 SETTING_EXTENDEDTEAMSENABLED=0x6D000,SETTING_EXTENDEDTEAMSLINE=0x6D001,SETTING_EXTENDEDTEAMSPLAYERS=0x6DA00,
 SETTING_LOOSEARCHIVEOVERRIDES=0x6E000,SETTING_LANGUAGE=0x6EA00,
};
inline constexpr unsigned SettingCount=66;
struct SettingDef{SettingId id;std::uint8_t optionCount;};
// Pulsar's Params::settingDefs, in its order (the save file's byte order).
inline constexpr SettingDef settingDefs[SettingCount]={
 {SETTING_BRAKEDRIFT,2},{SETTING_HARDAI,2},{SETTING_INPUTDISPLAY,3},{SETTING_MIIHEADS,2},{SETTING_SPEEDOMETER,4},
 {SETTING_BATTLEGLITCH,2},{SETTING_FPS,2},{SETTING_BLOOM,2},{SETTING_FOV,3},{SETTING_NAMETAG,2},{SETTING_FASTMENUS,2},
 {SETTING_LAYOUT,2},{SETTING_BOOT,5},{SETTING_HUDCOLOR,12},{SETTING_ONLINERANDOMBUTTON,2},{SETTING_PREDICTIONREMOVAL,2},
 {SETTING_STREAMERMODE,2},{SETTING_INFINITEMATCHMAKINGTIMEOUT,2},{SETTING_DISPLAYCUSTOMSKINS,2},{SETTING_CTMUSIC,2},
 {SETTING_MUSIC,3},{SETTING_MUSICSPEEDUP,2},{SETTING_SPECIALITEMRECEIVE,2},{SETTING_BATTLETEAMS,2},
 {SETTING_BATTLEELIMINATION,2},{SETTING_FROOMCC,4},{SETTING_KARTSELECT,2},{SETTING_CHARSELECT,2},{SETTING_RANKINGS,2},
 {SETTING_VR,2},{SETTING_RACECOUNT,7},{SETTING_ITEMMODE,6},{SETTING_TRACKSELECTION,4},{SETTING_HOSTWINS,2},
 {SETTING_ALLOWMIIHEADS,2},{SETTING_ITEMBOXRESPAWN,2},{SETTING_THUNDERCLOUD,2},{SETTING_FORCETRANSMISSION,4},
 {SETTING_ALLITEMSCANLAND,2},{SETTING_VANILLAMODE,2},{SETTING_OTTONLINE,2},{SETTING_OTTOFFLINE,2},
 {SETTING_OTTALLOWCHANGECOMBO,2},{SETTING_OTTALLOWUMTS,2},{SETTING_OTTMUTEPTANDPLAYERS,2},{SETTING_KOENABLED,3},
 {SETTING_KOFINAL,2},{SETTING_KO1V1FINALE,2},{SETTING_KOPERRACE,4},{SETTING_RACESPERKO,5},{SETTING_KOELIMTHRESHOLD,7},
 {SETTING_KOELIMCHANGE,4},{SETTING_KOROYALEENABLED,2},{SETTING_KOROYALEBALLOONS,4},{SETTING_KOROYALELAPMULTIPLIER,3},
 {SETTING_EXTENDEDTEAMSENABLED,2},{SETTING_EXTENDEDTEAMSLINE,2},{SETTING_EXTENDEDTEAMSPLAYERS,4},
 {SETTING_LOOSEARCHIVEOVERRIDES,2},{SETTING_LANGUAGE,13},{SETTING_LIGHTNINGFLASH,2},{SETTING_MIRROR,2},
 {SETTING_AUTOACCELERATION,2},{SETTING_ALLOWBRAKEDRIFT,2},{SETTING_ALLOWUMTS,2},{SETTING_ALLOWHYBRIDDRIFT,2},
};
inline constexpr unsigned settingIndex(SettingId id){
 for(unsigned i=0;i<SettingCount;++i)if(settingDefs[i].id==id)return i;
 return SettingCount;
}
// Pulsar's Settings::Transmission (per player, chosen on its transmission page).
enum Transmission : std::uint8_t {TRANSMISSION_DEFAULT=0,TRANSMISSION_INSIDE=1,TRANSMISSION_INSIDEBIKE=2,TRANSMISSION_OUTSIDE=3};
// Pulsar's TTMode (Config.hpp).
enum TTMode : std::uint8_t {TTMODE_150=0,TTMODE_200=1,TTMODE_150_FEATHER=2,TTMODE_200_FEATHER=3};
struct Settings {
 std::array<std::uint8_t,SettingCount> value{};
 std::uint16_t customEngineClass=150;
 std::uint8_t get(SettingId id)const{const unsigned i=settingIndex(id);return i<SettingCount?value[i]:0;}
 void set(SettingId id,std::uint8_t option){const unsigned i=settingIndex(id);if(i<SettingCount&&option<settingDefs[i].optionCount)value[i]=option;}
};
// Choices for the race being set up (not saved): the menus fill them before
// the race starts.
struct RaceChoices {
 std::array<Transmission,4> transmission{}; // per local player
 TTMode ttMode=TTMODE_150;
 // Offline VS custom engine class (CustomEngineClassPage: Pulsar's
 // System::offlineCustomEngineClass), 0 unless the VS page's custom button
 // was chosen; 100-9999 then (the race runs in the 150cc slot).
 std::uint16_t offlineCustomEngineClass=0;
 // Character skins (Race/CustomCharacters.cpp racePlayerSlots): each race
 // player's skin slot, the local player's from the character page, the
 // CPUs' drawn at a set's first race (RandomizeCPUCharacterTables). The race
 // shows a CPU's only with Display Custom Skins on and one local player.
 std::array<std::uint8_t,12> skinSlot{};
};
inline Settings& settings(){static Settings s;return s;}
inline RaceChoices& raceChoices(){static RaceChoices c;return c;}
inline constexpr const char* SettingsPath="sdmc:/3ds/RetroRewind3D/rr-settings.dat";
namespace settings_file {
inline constexpr unsigned Size=8+SettingCount+2+2+4;
inline std::uint32_t crc(const unsigned char* b,unsigned n){
 std::uint32_t c=~0u;
 for(unsigned i=0;i<n;++i){c^=b[i];for(unsigned k=0;k<8;++k)c=(c>>1)^(0xedb88320u&-(c&1));}
 return ~c;
}
inline bool read(const char* path,Settings& out){
 std::array<unsigned char,Size> b{};
 FILE* f=std::fopen(path,"rb");if(!f)return false;
 const size_t n=std::fread(b.data(),1,b.size(),f);const bool end=std::fgetc(f)==EOF;std::fclose(f);
 constexpr unsigned at=Size-4;
 const std::uint32_t stored=std::uint32_t(b[at])|std::uint32_t(b[at+1])<<8|std::uint32_t(b[at+2])<<16|std::uint32_t(b[at+3])<<24;
 if(n!=Size||!end||std::memcmp(b.data(),"MKRR0001",8)||stored!=crc(b.data(),at))return false;
 Settings s;
 for(unsigned i=0;i<SettingCount;++i)s.value[i]=b[8+i]<settingDefs[i].optionCount?b[8+i]:0;
 s.customEngineClass=std::uint16_t(b[8+SettingCount]|b[9+SettingCount]<<8);
 if(s.customEngineClass<100||s.customEngineClass>9999)s.customEngineClass=150;
 out=s;return true;
}
// Written to a temporary file and renamed, keeping the previous file as .bak.
inline bool write(const char* path,const Settings& s){
 std::array<unsigned char,Size> b{};
 std::memcpy(b.data(),"MKRR0001",8);
 for(unsigned i=0;i<SettingCount;++i)b[8+i]=s.value[i];
 b[8+SettingCount]=std::uint8_t(s.customEngineClass);b[9+SettingCount]=std::uint8_t(s.customEngineClass>>8);
 const std::uint32_t c=crc(b.data(),Size-4);
 for(unsigned k=0;k<4;++k)b[Size-4+k]=std::uint8_t(c>>(8*k));
 char tmp[160],bak[160];std::snprintf(tmp,sizeof tmp,"%s.tmp",path);std::snprintf(bak,sizeof bak,"%s.bak",path);
 FILE* f=std::fopen(tmp,"wb");if(!f)return false;
 const bool ok=std::fwrite(b.data(),1,b.size(),f)==b.size();
 if(std::fclose(f)!=0||!ok){std::remove(tmp);return false;}
 std::remove(bak);std::rename(path,bak);
 return std::rename(tmp,path)==0;
}
}
// The saved settings, or the backup of the last good file; defaults otherwise.
inline void loadSettings(){
 char bak[160];std::snprintf(bak,sizeof bak,"%s.bak",SettingsPath);
 if(!settings_file::read(SettingsPath,settings()))settings_file::read(bak,settings());
}
inline bool saveSettings(){return settings_file::write(SettingsPath,settings());}
// Added by the items worker: Pulsar's MiscParams customItemsBitfield (the
// Custom Items page; bit n = ItemId n, 19 bits; 0x7FFFF = every item, the
// default from SettingsBinary.cpp). Its own file so the settings file above
// keeps its layout: "MKRI0001", the u32 LE, CRC-32 of both.
inline constexpr std::uint32_t AllCustomItems=0x7FFFF;
inline std::uint32_t& customItems(){static std::uint32_t v=AllCustomItems;return v;}
inline constexpr const char* CustomItemsPath="sdmc:/3ds/RetroRewind3D/rr-items.dat";
inline void loadCustomItems(){
 unsigned char b[16]{};FILE* f=std::fopen(CustomItemsPath,"rb");if(!f)return;
 const size_t n=std::fread(b,1,sizeof b,f);std::fclose(f);
 if(n!=16||std::memcmp(b,"MKRI0001",8))return;
 const std::uint32_t v=std::uint32_t(b[8])|std::uint32_t(b[9])<<8|std::uint32_t(b[10])<<16|std::uint32_t(b[11])<<24;
 const std::uint32_t c=std::uint32_t(b[12])|std::uint32_t(b[13])<<8|std::uint32_t(b[14])<<16|std::uint32_t(b[15])<<24;
 if(c==settings_file::crc(b,12))customItems()=v&AllCustomItems;
}
inline bool saveCustomItems(){
 unsigned char b[16]{};std::memcpy(b,"MKRI0001",8);const std::uint32_t v=customItems()&AllCustomItems;
 for(unsigned k=0;k<4;++k)b[8+k]=std::uint8_t(v>>(8*k));
 const std::uint32_t c=settings_file::crc(b,12);for(unsigned k=0;k<4;++k)b[12+k]=std::uint8_t(c>>(8*k));
 FILE* f=std::fopen(CustomItemsPath,"wb");if(!f)return false;
 const bool ok=std::fwrite(b,1,16,f)==16;return std::fclose(f)==0&&ok;
}
}
