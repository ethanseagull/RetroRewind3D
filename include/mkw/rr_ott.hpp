#pragma once
// Retro Rewind's offline Online-TT-style VS (Pulsar 5211cdce, Gamemodes/
// OnlineTT/OnlineTT.cpp, VSGhosts.cpp; PulsarSystem.cpp UpdateContext offline
// branch). On with SETTING_OTTOFFLINE in offline VS or a Grand Prix; Battle
// Royale is then off. What it changes, and where the port does it:
//  - kart rules (Kinoko RetroRewindRules::ott): no kart-to-kart collision
//    (CondCollisions), no slipstream (CondSlipstream), every racer from the
//    TT start point (CondStartPos), ObjectsMgr's time-trial flag
//    (CondTTObjects: no item boxes, the TT behaviour of objects reading it),
//    the Cataquack throws only the local racer (CondPoihanaStopOnHit), brake
//    drifting from the setting off (200cc.cpp), UMTs by SETTING_OTTALLOWUMTS;
//  - items (rritems::Rules::ott): item objects vanish (ItemVanish), no Item
//    Rain, the player starts with a Triple Mushroom (MiscRace.cpp
//    SetStartingItem; CPUs get none), no item boxes in RaceItems;
//  - auto-acceleration off (AutoAcceleration.cpp);
//  - the other racers drawn see-through like ghosts (CondOpacity) and, with
//    SETTING_OTTMUTEPTANDPLAYERS 0, their kart and voice sounds muted
//    (MuteKartSounds, MuteCharSounds).
// Pack INFO has Feather off, so isFeather stays off whatever the Feather
// option (isFeather &= ...). The race RNG seeds (CondTTSeed) and the
// Raceinfo random hold (CondRaceinfoRandom) change nothing here: the port
// seeds both race generators with fixed values and its countdown follows the
// intro at once. CondTTCycles and the vote/combo pages are online only.
#include <mkw/rr_settings.hpp>
#include <game/system/RetroRewind.hh>
namespace mkw::rr_ott {
struct Setup {
    bool on=false;
    bool umts=true;        // SETTING_OTTALLOWUMTS != OTTSETTING_UMTS_DISABLED (1)
    bool muteOthers=true;  // !SETTING_OTTMUTEPTANDPLAYERS: others' karts count as ghosts
};
// offlineRace: offline VS or Grand Prix (not Time Trials, not battle).
inline Setup setup(bool offlineRace,const rr::Settings& s){
    Setup o;
    o.on=offlineRace&&s.get(rr::SETTING_OTTOFFLINE)!=0;
    o.umts=s.get(rr::SETTING_OTTALLOWUMTS)!=1;
    o.muteOthers=s.get(rr::SETTING_OTTMUTEPTANDPLAYERS)==0;
    return o;
}
// After applyRetroRewindRules: the mode's kart rules (any track; the UMT
// choice replaces the pack's only on Retro Rewind tracks, where the rules run).
inline void applyKartRules(const Setup& o,Kinoko::System::RetroRewindRules& r){
    r.ott=o.on;
    if(o.on&&r.enabled)r.umts=o.umts;
}
}
