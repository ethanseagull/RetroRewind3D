#pragma once
// Retro Rewind's multi-ghost Time Trials (Pulsar 5211cdce, Ghost/UI/
// ExpGhostSelect.cpp OnSelectGhostChange / OnNewPage / Reset, Ghost/
// GhostManager.cpp EnableGhost / DisableGhost / LoadAllGhosts): the ghost
// page's "Select Ghost" toggle marks up to three ghosts of the list besides
// the one raced or watched (the main ghost, the page's shown ghost). The race
// adds the first two marked (LoadAllGhosts(2, true): players 2 and 3), a
// replay the three (LoadAllGhosts(3, false): players 1 to 3). Rows here are
// the port's list rows (one per ghost file: RR's file index).
#include <algorithm>
#include <array>
#include <cstdint>
namespace mkw::rr_multighost {
inline constexpr std::uint8_t None=0xFF;
struct Selection {
    std::array<std::uint8_t,3> index{None,None,None}; // Mgr::selGhostsIndex
    std::array<int,3> pages{-1,-1,-1};                // ExpGhostSelect::selectedGhostsPages
    unsigned lastUsed=0;                              // Mgr::lastUsedSlot
    unsigned count=0;                                 // selectedGhostsCount (the title's n/3)
    bool titled=false;                                // the title shows n/3 since the first press
    // ExpGhostSelect::Reset and Mgr::Reset: on every activation of the page.
    void reset(){*this=Selection{};}
    // OnNewPage: the toggle shows "Ghost Selected" on a page in the list.
    bool selected(unsigned page)const{const int p=int(page);return p==pages[0]||p==pages[1]||p==pages[2];}
    // OnSelectGhostChange, after A flipped the toggle: on EnableGhost(entry, false)
    // writes the ring slot lastUsedSlot (a fourth selection replaces the oldest
    // slot, whose page then shows unselected); off DisableGhost clears every slot
    // holding the row (lastUsedSlot = the last one) and the page of that slot.
    void press(unsigned page){
        titled=true; // BMG_GHOST_SELECTED_COUNTER replaces BMG_CHOOSE_GHOST_DATA
        if(!selected(page)){
            const unsigned slot=lastUsed;index[slot]=std::uint8_t(page);lastUsed=(lastUsed+1)%3;
            pages[slot]=int(page);count=std::min(count+1,3u);
        }else{
            for(unsigned i=0;i<3;++i)if(index[i]==page){lastUsed=i;index[i]=None;}
            pages[lastUsed]=-1;if(count)--count;
        }
    }
    // LoadAllGhosts(maxGhosts): the marked rows of the first maxGhosts slots, in
    // slot order (the main ghost may be marked too: it is then loaded twice, as in RR).
    unsigned rows(unsigned maxGhosts,std::array<unsigned,3>& out)const{
        unsigned n=0;
        for(unsigned i=0;i<maxGhosts&&i<3;++i)if(index[i]!=None)out[n++]=index[i];
        return n;
    }
};
}
