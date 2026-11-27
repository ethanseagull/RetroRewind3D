#pragma once
// Retro Rewind's own offline records (Pulsar 5211cdce), kept on the SD card in
// its Wii file formats (big-endian), apart from the retail rksys.dat:
//  Ghosts/<crc32>[/<variant>]/<150|200|150F|200F>/<m>m<ss>s<mmm>.rkg: every
//    Time Trial run's ghost (GhostManager.cpp SaveGhost, CreateAndSaveFiles);
//  Ghosts/<crc32>[/<variant>]/ldb.pul: the track's top 10 and fastest lap per
//    TT mode, trophies and favourite ghost (Ghost/PULLeaderboard.hpp);
//  Trophies/<crc32>[/<variant>]/Trophy.pul: the track's TT trophies
//    (Settings.cpp WriteTrophyFile), one per mode, for beating its expert;
//  rr-gp.dat: Grand Prix trophy and rank per Retro Rewind cup and class
//    (SettingsBinary.hpp GPSection: trophy | rank << 2, 0xFF none).
// Trophies, ghosts and GP results are global, not per license, as in Pulsar.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>
namespace rr {
inline constexpr const char* ModFolder="sdmc:/3ds/RetroRewind3D";
inline constexpr const char* TTModeFolders[4]={"150","200","150F","200F"}; // System::ttModeFolders
namespace be {
inline std::uint32_t r32(const std::uint8_t* p){return std::uint32_t(p[0])<<24|std::uint32_t(p[1])<<16|std::uint32_t(p[2])<<8|p[3];}
inline std::uint16_t r16(const std::uint8_t* p){return std::uint16_t(p[0]<<8|p[1]);}
inline void w32(std::uint8_t* p,std::uint32_t v){p[0]=std::uint8_t(v>>24);p[1]=std::uint8_t(v>>16);p[2]=std::uint8_t(v>>8);p[3]=std::uint8_t(v);}
inline void w16(std::uint8_t* p,std::uint16_t v){p[0]=std::uint8_t(v>>8);p[1]=std::uint8_t(v);}
}
inline bool readFile(const char* path,std::vector<std::uint8_t>& out,std::size_t limit=0x10000){
 FILE* f=std::fopen(path,"rb");if(!f)return false;
 std::fseek(f,0,SEEK_END);const long n=std::ftell(f);std::fseek(f,0,SEEK_SET);
 bool ok=n>0&&std::size_t(n)<=limit;if(ok){out.resize(std::size_t(n));ok=std::fread(out.data(),1,out.size(),f)==out.size();}
 std::fclose(f);return ok;
}
// Written to a temporary file and renamed over the old one.
inline bool writeFile(const char* path,const std::uint8_t* data,std::size_t size){
 char tmp[200];std::snprintf(tmp,sizeof tmp,"%s.tmp",path);
 FILE* f=std::fopen(tmp,"wb");if(!f)return false;
 bool ok=std::fwrite(data,1,size,f)==size;ok=std::fclose(f)==0&&ok;
 if(ok){std::remove(path);ok=std::rename(tmp,path)==0;}
 if(!ok)std::remove(tmp);
 return ok;
}
// The Wii Timer as milliseconds (0 = inactive): Timer::operator> holds when
// this one is inactive or the other is not slower.
inline bool timerAbove(std::uint32_t thisMs,std::uint32_t otherMs){return !thisMs||otherMs<=thisMs;}
// CupsConfig::RegsCRC32 (CupsConfig.cpp:822-860): the retail tracks' keys (GetCRC32 for a regular
// track), in Pulsar id order (cups Mushroom, Shell, Flower, Banana, Star, Leaf, Special, Lightning):
// each track's abbreviation in ASCII, which GetTrackGhostFolder prints as its folder name.
inline constexpr std::array<std::uint32_t,32> RegsCrc32={0x4C430000,0x4D4D4D00,0x4D470000,0x54460000,0x72504200,0x72594600,0x72475600,0x724D5200,0x4D430000,0x434D0000,0x444B5300,0x57474D00,0x72534C00,0x53474200,0x72445300,0x72575300,0x44430000,0x4B430000,0x4D540000,0x47560000,0x72444800,0x42433300,0x72444B00,0x724D4300,0x44445200,0x4D480000,0x42430000,0x52520000,0x4D433300,0x72504700,0x444B4D00,0x72424300};
inline bool regsCrc(std::uint32_t crc){for(auto c:RegsCrc32)if(c==crc)return true;return false;}
// CupsConfig::GetTrackGhostFolder (variant folders inside the main track's).
inline void trackFolder(char* out,std::size_t size,const char* kind,std::uint32_t crc,unsigned variant){
 // A regular track (GetTrackGhostFolder IsReg): "%s" of its key's bytes, no variant folder.
 if(regsCrc(crc)){const char n[5]={char(crc>>24),char(crc>>16),char(crc>>8),char(crc),0};std::snprintf(out,size,"%s/%s/%s",ModFolder,kind,n);return;}
 if(variant)std::snprintf(out,size,"%s/%s/%08x/%u",ModFolder,kind,unsigned(crc),variant);
 else std::snprintf(out,size,"%s/%s/%08x",ModFolder,kind,unsigned(crc));
}
inline void makeFolders(const char* kind,std::uint32_t crc,unsigned variant){
 char p[160];std::snprintf(p,sizeof p,"%s/%s",ModFolder,kind);mkdir(p,0777);
 trackFolder(p,sizeof p,kind,crc,0);mkdir(p,0777);
 if(variant){trackFolder(p,sizeof p,kind,crc,variant);mkdir(p,0777);}
}
// PULLdbEntry (0x64 bytes): RFL::StoreData mii (0x4C), rkg CRC-32, timer,
// isActive, skin slot, character, kart, controller.
struct LdbEntry {
 std::array<std::uint8_t,0x4C> mii{};std::uint32_t rkgCrc32=0;std::uint32_t ms=0; // 0: not active
 std::uint8_t skin=0;std::uint32_t character=0,kart=0,controller=0;
};
// Pulsar's Leaderboard file ("PULL" v1, 0x11C0 bytes).
struct Leaderboard {
 static constexpr std::size_t Size=0x11C0,EntryAt=0x50,FavAt=0x50+4*11*0x64;
 std::uint32_t crc32=0;std::array<char,48> name{};std::array<bool,4> trophy{};
 std::array<std::array<LdbEntry,11>,4> entries{}; // [mode][0..9 top ten, 10 = fastest lap]
 std::array<std::array<char,16>,4> favGhost{};
 static void path(char* out,std::size_t size,std::uint32_t crc,unsigned variant){char f[160];trackFolder(f,sizeof f,"Ghosts",crc,variant);std::snprintf(out,size,"%s/ldb.pul",f);}
 // Leaderboard(folder, id, createNew): a missing, foreign or damaged file reads as empty.
 bool load(std::uint32_t crc,unsigned variant){
  *this=Leaderboard{};crc32=crc;
  char p[200];path(p,sizeof p,crc,variant);std::vector<std::uint8_t> b;
  if(!readFile(p,b)||b.size()<Size||std::memcmp(b.data(),"PULL",4)||be::r32(&b[4])!=1||be::r32(&b[8])!=crc)return false;
  std::memcpy(name.data(),&b[0xC],48);name[47]=0;
  for(unsigned m=0;m<4;++m)trophy[m]=b[0x3C+m]!=0;
  for(unsigned m=0;m<4;++m)for(unsigned i=0;i<11;++i){
   const std::uint8_t* e=&b[EntryAt+(m*11+i)*0x64];auto& d=entries[m][i];
   std::memcpy(d.mii.data(),e,0x4C);d.rkgCrc32=be::r32(e+0x4C);
   const unsigned mi=be::r16(e+0x50),s=e[0x52],ms=be::r16(e+0x54);
   d.ms=e[0x56]?(mi*60+s)*1000+ms:0;if(e[0x56]&&!d.ms)d.ms=1;
   d.skin=e[0x57];d.character=be::r32(e+0x58);d.kart=be::r32(e+0x5C);d.controller=be::r32(e+0x60);
  }
  for(unsigned m=0;m<4;++m){std::memcpy(favGhost[m].data(),&b[FavAt+m*16],16);favGhost[m][15]=0;}
  return true;
 }
 bool save(unsigned variant)const{
  std::vector<std::uint8_t> b(Size,0);std::memcpy(b.data(),"PULL",4);be::w32(&b[4],1);be::w32(&b[8],crc32);
  std::memcpy(&b[0xC],name.data(),47);
  for(unsigned m=0;m<4;++m)b[0x3C+m]=trophy[m];
  for(unsigned m=0;m<4;++m)for(unsigned i=0;i<11;++i){
   std::uint8_t* e=&b[EntryAt+(m*11+i)*0x64];const auto& d=entries[m][i];
   std::memcpy(e,d.mii.data(),0x4C);be::w32(e+0x4C,d.rkgCrc32);
   be::w16(e+0x50,std::uint16_t(d.ms/60000));e[0x52]=std::uint8_t(d.ms/1000%60);be::w16(e+0x54,std::uint16_t(d.ms%1000));
   e[0x56]=d.ms!=0;e[0x57]=d.skin;be::w32(e+0x58,d.character);be::w32(e+0x5C,d.kart);be::w32(e+0x60,d.controller);
  }
  for(unsigned m=0;m<4;++m)std::memcpy(&b[FavAt+m*16],favGhost[m].data(),16);
  makeFolders("Ghosts",crc32,variant);
  char p[200];path(p,sizeof p,crc32,variant);return writeFile(p,b.data(),b.size());
 }
 // GetPosition: the first of the ten whose time is above (slower than, equal
 // to or missing) the new one, -1 when all ten are faster.
 int position(unsigned mode,std::uint32_t ms)const{
  for(int i=0;i<10;++i)if(timerAbove(entries[mode][unsigned(i)].ms,ms))return i;
  return -1;
 }
 // Update: shifts the rows below down, then fills the row (10 = the lap).
 void update(unsigned mode,unsigned at,const LdbEntry& e){
  if(at!=10){for(unsigned i=9;i>at;--i)entries[mode][i]=entries[mode][i-1];}
  entries[mode][at]=e;if(at==10)entries[mode][at].rkgCrc32=0xFFFFFFFFu;
 }
 // GetRepeatCount: rows of the mode with this exact time.
 unsigned repeats(unsigned mode,std::uint32_t ms)const{unsigned n=0;for(const auto& e:entries[mode])n+=e.ms==ms;return n;}
};
// A ghost in the track's mode folder (Mgr::Init): its file name (or "?" for
// the expert) and header time, character, vehicle, skin.
struct GhostListEntry {std::string file;std::uint32_t ms=0;unsigned character=0,vehicle=0,skin=0,year=0,month=0,day=0;bool expert=false;};
inline void modeFolder(char* out,std::size_t size,std::uint32_t crc,unsigned variant,unsigned mode){
 char f[160];trackFolder(f,sizeof f,"Ghosts",crc,variant);std::snprintf(out,size,"%s/%s",f,TTModeFolders[mode&3]);
}
// RKG header checks as RKG::CheckValidity does for the list (magic, time,
// character, vehicle) and the RKG's CRC-32 (its last four bytes). Mii racers
// count (SaveGhost saves any character): the Mii outfits with garage models, 24-41.
inline bool ghostHeader(const std::vector<std::uint8_t>& b,GhostListEntry& out,std::uint32_t* crc=nullptr){
 if(b.size()<0x8C||std::memcmp(b.data(),"RKGD",4))return false;
 const std::uint32_t t=be::r32(&b[4]),ids=be::r32(&b[8]);
 const unsigned m=t>>25,s=(t>>18)&127,ms=(t>>8)&1023;
 if(s>=60||ms>=1000||((ids>>20)&63)>=42||(ids>>26)>=36)return false;
 out.ms=(m*60+s)*1000+ms;out.vehicle=ids>>26;out.character=(ids>>20)&63;
 out.year=(ids>>13)&127;out.month=(ids>>9)&15;out.day=(ids>>4)&31;out.skin=be::r32(&b[0x38])<=100?be::r32(&b[0x38]):0;
 if(crc)*crc=be::r32(&b[b.size()-4]);
 return out.ms!=0;
}
// The own ghosts of a track and mode, unsorted (at most 37, Mgr's list size
// less the expert), skipping one with the expert's CRC.
inline std::vector<GhostListEntry> listGhosts(std::uint32_t crc,unsigned variant,unsigned mode,std::uint32_t expertCrc=0){
 std::vector<GhostListEntry> out;char folder[200];modeFolder(folder,sizeof folder,crc,variant,mode);
 DIR* d=opendir(folder);if(!d)return out;
 while(dirent* e=readdir(d)){
  const std::size_t n=std::strlen(e->d_name);if(n<5||std::strcmp(e->d_name+n-4,".rkg"))continue;
  char p[300];std::snprintf(p,sizeof p,"%s/%s",folder,e->d_name);
  std::vector<std::uint8_t> b;GhostListEntry g;std::uint32_t c=0;
  if(!readFile(p,b,0x2800)||!ghostHeader(b,g,&c)||(expertCrc&&c==expertCrc))continue;
  g.file=e->d_name;out.push_back(g);if(out.size()>=37)break;
 }
 closedir(d);return out;
}
// CreateAndSaveFiles: "%01dm%02ds%03d.rkg", or with a repeated time
// "%01dm%02ds%02d%c.rkg" (centiseconds and '?' + repeats).
inline std::string ghostFileName(std::uint32_t ms,unsigned repeats){
 char n[40];
 if(repeats>1)std::snprintf(n,sizeof n,"%01um%02us%02u%c.rkg",ms/60000,ms/1000%60,ms%1000/10,char('?'+repeats));
 else std::snprintf(n,sizeof n,"%01um%02us%03u.rkg",ms/60000,ms/1000%60,ms%1000);
 return n;
}
inline bool saveGhost(std::uint32_t crc,unsigned variant,unsigned mode,const std::string& name,const std::vector<std::uint8_t>& rkg){
 makeFolders("Ghosts",crc,variant);char p[260];modeFolder(p,sizeof p,crc,variant,mode);mkdir(p,0777);
 std::snprintf(p+std::strlen(p),sizeof p-std::strlen(p),"/%s",name.c_str());
 return writeFile(p,rkg.data(),rkg.size());
}
inline bool readGhost(std::uint32_t crc,unsigned variant,unsigned mode,const std::string& name,std::vector<std::uint8_t>& out){
 char p[260];modeFolder(p,sizeof p,crc,variant,mode);std::snprintf(p+std::strlen(p),sizeof p-std::strlen(p),"/%s",name.c_str());
 return readFile(p,out,0x2800);
}
// TrophyFile ("TRPH" v1, 0x18 bytes): crc32, variant, a flag per TT mode.
struct Trophy {
 static void path(char* out,std::size_t size,std::uint32_t crc,unsigned variant){char f[160];trackFolder(f,sizeof f,"Trophies",crc,variant);std::snprintf(out,size,"%s/Trophy.pul",f);}
 static std::array<bool,4> read(std::uint32_t crc,unsigned variant){
  std::array<bool,4> t{};char p[200];path(p,sizeof p,crc,variant);std::vector<std::uint8_t> b;
  if(readFile(p,b)&&b.size()>=0x18&&!std::memcmp(b.data(),"TRPH",4)&&be::r32(&b[4])==1&&be::r32(&b[0xC])==crc&&b[0x10]==variant)
   for(unsigned m=0;m<4;++m)t[m]=b[0x11+m]!=0;
  return t;
 }
 static bool write(std::uint32_t crc,unsigned variant,const std::array<bool,4>& t){
  std::uint8_t b[0x18]{};std::memcpy(b,"TRPH",4);be::w32(b+4,1);be::w32(b+8,0x18);be::w32(b+0xC,crc);b[0x10]=std::uint8_t(variant);
  for(unsigned m=0;m<4;++m)b[0x11+m]=t[m];
  makeFolders("Trophies",crc,variant);char p[200];path(p,sizeof p,crc,variant);return writeFile(p,b,sizeof b);
 }
};
// GPSection: a byte per cup and engine-class slot, trophy (0 gold, 1 silver,
// 2 bronze) | rank << 2 (0 three stars .. 7 E), 0xFF none. "GP\0\0" v1.
struct GpStatus {
 static constexpr const char* Path="sdmc:/3ds/RetroRewind3D/rr-gp.dat";
 std::vector<std::array<std::uint8_t,4>> cups;
 void load(unsigned count){
  cups.assign(count,{0xFF,0xFF,0xFF,0xFF});std::vector<std::uint8_t> b;
  if(!readFile(Path,b)||b.size()<12||std::memcmp(b.data(),"GP\0\0",4)||be::r32(&b[4])!=1)return;
  const std::size_t n=std::min<std::size_t>(count,(std::min<std::size_t>(be::r32(&b[8]),b.size())-12)/4);
  for(std::size_t i=0;i<n;++i)for(unsigned k=0;k<4;++k)cups[i][k]=b[12+i*4+k];
 }
 bool save()const{
  std::vector<std::uint8_t> b(12+cups.size()*4);std::memcpy(b.data(),"GP\0\0",4);be::w32(&b[4],1);be::w32(&b[8],std::uint32_t(b.size()));
  for(std::size_t i=0;i<cups.size();++i)for(unsigned k=0;k<4;++k)b[12+i*4+k]=cups[i][k];
  return writeFile(Path,b.data(),b.size());
 }
 // SaveGPResult: kept when there was none, the trophy is better, or the same
 // trophy with a better rank. True when it changed.
 bool result(unsigned cup,unsigned cc,unsigned trophy,unsigned rank){
  if(cup>=cups.size()||cc>=4||trophy>2||rank>7)return false;
  auto& s=cups[cup][cc];const std::uint8_t now=std::uint8_t(trophy|rank<<2);
  const bool better=s==0xFF||trophy<(s&3u)||(trophy==(s&3u)&&rank<(s>>2));
  if(better)s=now;
  return better;
 }
};
}
