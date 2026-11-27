#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <vector>
#include <mkw/race_teams.hpp>
namespace mkw {
// Original ItemSlot.bin: count, then [rank count, item count, item-major bytes].
// Copy the selected 12-racer tables so no race-heap/archive pointer escapes reset.
// RMCU807ae914..807aeb50: compare this racer's score with the highest
// opposing individual's score. Team totals are not the selection input.
// Retro Rewind ("Edit Battle Item Point Probabilities", Extra.cpp; 0x807aea34/48/54 become
// li r0,0 / li r5,3): Balloon Battle uses gaps 0 and 3 at every player count.
inline unsigned battleItemColumn(bool coin,unsigned player,unsigned count,
        const std::array<uint16_t,12>& scores,const std::array<RaceTeam,12>& teams,bool rrBalloon=false){
    if(player>=count||player>=12)return 1;
    unsigned highest=0;
    for(unsigned i=0;i<std::min(count,12u);++i)
        if(!sameRaceTeam(teams[player],teams[i]))highest=std::max(highest,unsigned(scores[i]));
    const int gap=int(highest)-int(scores[player]);
    int low=coin?3:count<=8?1:2,high=coin?7:count<=4?3:count<=8?4:5;
    if(rrBalloon&&!coin){low=0;high=3;}
    return gap<=low?1:gap<=high?2:3;
}
// ItemSlotData::PostProcessVSTable (USA 0x807ac2c0, table 0x808a1608): with
// n racers, position p draws from the 12-racer row VsRowMap[n-1][p-1] - 1;
// rows past n are empty. SetupVSProbabilities (USA 0x807ad498) applies it to
// the human and the CPU table; SetupGPProbabilities does not.
inline constexpr uint8_t VsRowMap[12][12]={
    {1},{1,4},{1,3,6},{1,3,6,9},{1,3,5,7,10},{1,3,5,7,9,11},
    {1,3,5,7,9,10,12},{1,2,4,6,7,9,10,12},{1,2,4,5,7,8,9,11,12},
    {1,2,3,5,6,7,8,10,11,12},{1,2,3,4,5,7,8,9,10,11,12},
    {1,2,3,4,5,6,7,8,9,10,11,12},
};
class ItemOdds {
public:
    bool load(const void* bytes,std::size_t size,unsigned localTable,unsigned cpuTable,unsigned mode=0){
        tables_={};rows_={12,12};ready_=false;
        if(!bytes||size<1)return false;
        const auto* data=static_cast<const uint8_t*>(bytes);std::size_t offset=1;unsigned found=0;
        if(data<raw_.data()||data>=raw_.data()+raw_.size())raw_.assign(data,data+size);
        mode_=mode;
        for(unsigned table=0;table<data[0];++table){
            if(size-offset<2)return false;
            const unsigned ranks=data[offset++],items=data[offset++];
            if(!ranks||!items||std::size_t(ranks)*items>size-offset)return false;
            for(unsigned role=0;role<2;++role)if(table==(role?cpuTable:localTable)){
                if((ranks!=12&&ranks!=3)||items!=19)return false;
                rows_[role]=ranks;
                for(unsigned item=0;item<19;++item)for(unsigned rank=0;rank<ranks;++rank)
                    tables_[role][rank][item]=adjust(data[offset+item*ranks+rank],item,mode);
                ++found;
            }
            offset+=std::size_t(ranks)*items;
        }
        ready_=found==2&&offset==size;return ready_;
    }
    bool ready() const{return ready_;}
    // The VS tables rescaled for n racers (PostProcessVSTable); n = 12 keeps them.
    void rescaleVs(unsigned n){
        if(!n||n>=12)return;
        for(unsigned role=0;role<2;++role){
            if(rows_[role]!=12)continue;
            auto rows=tables_[role];tables_[role]={};
            for(unsigned i=0;i<n;++i)tables_[role][i]=rows[VsRowMap[n-1][i]-1];
        }
    }
    // SetupVSProbabilities from the file last loaded (Retro Rewind Lap KO /
    // Battle Royale ReweightItemProbabilitiesNow): tables 2/3, rescaled for n racers.
    bool loadVs(unsigned n){
        if(raw_.empty())return false;
        if(!load(raw_.data(),raw_.size(),2,3,mode_))return false;
        rescaleVs(n);return true;
    }
    unsigned rows(bool cpu)const{return rows_[cpu?1:0];}
    const std::array<uint16_t,19>& weights(bool cpu,unsigned rank)const{return tables_[cpu?1:0][std::clamp(rank,1u,rows_[cpu?1:0])-1];}
private:
    static uint16_t adjust(unsigned weight,unsigned item,unsigned mode){
        // RMCU 807AE080 initializes these categories; 808A15D0/E4 supplies
        // the Aggressive/Strategic multipliers and offsets, then truncates.
        constexpr unsigned category[]={0,1,0,1,0,1,1,2,2,2,2,2,1,1,1,2,1,2,0};
        constexpr float scale[2][3]={{.25f,1,4},{8,.25f,0}};
        constexpr unsigned bias[2][3]={{3,0,0},{0,3,0}};
        if(mode==3)return 0;
        if(mode==1||mode==2)return uint16_t((weight+bias[mode-1][category[item]])*scale[mode-1][category[item]]);
        return uint16_t(weight);
    }
    std::array<std::array<std::array<uint16_t,19>,12>,2> tables_{};
    std::array<unsigned,2> rows_{12,12};
    bool ready_=false;
    std::vector<uint8_t> raw_;unsigned mode_=0;
};
// Special item boxes (GOBJ itembox setting 2 player / 3 CPU = type 1..16): ItemSlotData
// DecideItem (PAL 0x807bb42c, 0x807bb5e4) reads row type-1 of the 16-column table 5 (+0x20,
// loaded with ProcessTable r7=1: no Aggressive/Strategic multipliers) instead of the
// position's row; the rest of the draw is a normal box's.
class SpecialOdds {
public:
    bool load(const void* bytes,std::size_t size){
        ready_=false;rows_={};
        if(!bytes||size<1)return false;
        const auto* data=static_cast<const uint8_t*>(bytes);std::size_t offset=1;
        for(unsigned table=0;table<data[0];++table){
            if(size-offset<2)return false;
            const unsigned columns=data[offset++],items=data[offset++];
            if(!columns||!items||std::size_t(columns)*items>size-offset)return false;
            if(table==5){
                if(columns!=16||items!=19)return false;
                for(unsigned item=0;item<19;++item)for(unsigned c=0;c<16;++c)rows_[c][item]=data[offset+item*columns+c];
                ready_=true;
            }
            offset+=std::size_t(columns)*items;
        }
        ready_=ready_&&offset==size;return ready_;
    }
    bool ready()const{return ready_;}
    /// Box type 1..16; types out of range draw as a normal box (255 is cleared at 0x807b9fc4).
    static bool special(unsigned type){return type>=1&&type<=16;}
    const std::array<uint16_t,19>& weights(unsigned type)const{return rows_[std::clamp(type,1u,16u)-1];}
private:
    std::array<std::array<uint16_t,19>,16> rows_{};
    bool ready_=false;
};
// Shipped woodboxes use object table5, setting1=6. This table bypasses the
// VS Aggressive/Strategic multipliers (ProcessTable r7=1, USA807ac740).
class WoodboxOdds {
public:
    bool load(const void* bytes,std::size_t size){
        ready_=false;weights_={};
        if(!bytes||size<1)return false;
        const auto* data=static_cast<const uint8_t*>(bytes);std::size_t offset=1;bool found=false;
        for(unsigned table=0;table<data[0];++table){
            if(size-offset<2)return false;
            const unsigned columns=data[offset++],items=data[offset++];
            if(!columns||!items||std::size_t(columns)*items>size-offset)return false;
            if(table==5){
                if(columns!=16||items!=19)return false;
                for(unsigned item=0;item<19;++item){
                    const unsigned w=data[offset+item*columns+5];
                    if(item==2)weights_[0]=w;
                    else if(item==4)weights_[1]=w;
                    else if(w)return false; // other customized item kinds are not this verified row
                }
                found=true;
            }
            offset+=std::size_t(columns)*items;
        }
        ready_=found&&offset==size;return ready_;
    }
    bool ready()const{return ready_;}
    std::array<unsigned,2> weights()const{return weights_;}
private:
    std::array<unsigned,2> weights_{};
    bool ready_=false;
};

}
