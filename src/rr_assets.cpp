#include "mkw/rr_items.hpp"
#include "mkw/asset_pack.hpp"
#include <cstdio>
#include <string>
#include <utility>

// Retro Rewind's CommonAssets.szs: its ItemSlot tables and CPU parameter files
// (rr_items.hpp). Expanded once per session; only the files asked for are kept.
namespace mkw::rrassets {
namespace {
struct Cache {
    bool tried=false,present=false;
    std::vector<std::pair<std::string,std::vector<std::uint8_t>>> files;
};
// Everything the race reads from it (~13 KB, with purpleMT.brseq for the UMT sound); the expanded archive (~320 KB) is not kept.
constexpr const char* Wanted[]={"ItemSlotRR.bin","ItemSlotRandom.bin","ItemSlotBlast.bin","kartAISpdParamRR.bin","kartAIActionParam.bin","purpleMT.brseq",
    // Offline battle: free-for-all and elimination scoring (BattleFFA.cpp), balloon anchors for every vehicle.
    "Rinigame.kmg","Einigame.kmg","kartPartsDispParam.bin","bikePartsDispParam.bin"};
Cache& cache(){static Cache c;return c;}
bool loadArchive(Cache& c){
    if(c.tried)return c.present;
    c.tried=true;
    std::vector<std::uint8_t> raw;
    if(!pack::read("Race/CommonAssets.szs",raw)){
        raw.clear();
        if(std::FILE* f=std::fopen("sdmc:/3ds/RetroRewind3D/Race/CommonAssets.szs","rb")){
            std::fseek(f,0,SEEK_END);const long n=std::ftell(f);std::fseek(f,0,SEEK_SET);
            if(n>0&&n<(8<<20)){raw.resize(size_t(n));if(std::fread(raw.data(),1,raw.size(),f)!=raw.size())raw.clear();}
            std::fclose(f);
        }
    }
    std::vector<std::uint8_t> archive,file;
    c.present=!raw.empty()&&expand(raw.data(),raw.size(),archive);
    if(c.present)for(const char* name:Wanted)if(find(archive,name,file))c.files.emplace_back(name,file);
    return c.present;
}
}
bool available(){return loadArchive(cache());}
bool commonFile(const char* name,std::vector<std::uint8_t>& out){
    auto& c=cache();
    loadArchive(c);
    for(const auto& f:c.files)if(f.first==name){out=f.second;return true;}
    return false;
}
}
