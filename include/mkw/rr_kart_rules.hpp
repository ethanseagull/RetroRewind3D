#pragma once
// Retro Rewind's kart rules for one race (Kinoko System::RetroRewindRules)
// from the RR settings and the menus' per-race choices (rr_settings.hpp), and
// the input side of those rules (brake drifting, auto-acceleration).
// Which races get them: retroRewindRace below.
#include <mkw/rr_settings.hpp>
#include <mkw/retro_rewind_courses.hpp>
#include <game/system/RetroRewind.hh>
#include <algorithm>
#include <cstdint>
namespace mkw {
// Pack 6.13.5's INFO flags (Info.hpp): 200cc on, UMTs on, Feather off.
inline constexpr bool RetroRewindHas200cc=true,RetroRewindHasUMTs=true,RetroRewindHasFeather=false;

// D1 (user, Nov 26: "follow how RR applies its rules"): Pulsar's rule code has no track check
// (200ccParams.hpp Is200cc, LapSpeedModifier.cpp, UltraMiniTurbos.cpp IsUMTEnabled,
// HybridDrift.cpp, Transmission.cpp, BinLoader.cpp GetCustomItemSlot, MegaTC.cpp, Extra.cpp,
// RetroRewind.cpp:68-82, the position-shake blr, MiscSound.cpp), so every race of Retro Rewind's
// menus (RetroMainCount: the build holds its tracks) gets them, the retail courses that Track
// Selection "Regular Tracks" reaches included. Without its tracks the game is retail. DIAG
// no-rr-rules-retail.txt (rrRulesOnRetail false): the rules on its own tracks only (before D1).
inline bool rrRulesOnRetail=true;
inline bool retroRewindRace(bool rrTrack){return rrTrack||(RetroMainCount>0&&rrRulesOnRetail);}

// Fills the rules before the race is built and returns the engine class slot
// the race runs in (Time Trials: the TT mode picks it as ExpSinglePlayer.cpp
// SetCC does; offline VS custom class: the 150cc slot). rules: retroRewindRace.
inline unsigned applyRetroRewindRules(bool rules,bool timeTrial,bool offlineVS,unsigned engineClass){
 auto& r=Kinoko::System::RetroRewindRules::Get();
 r=Kinoko::System::RetroRewindRules{};
 if(!rules)return engineClass;
 const auto& s=rr::settings();const auto& c=rr::raceChoices();
 r.enabled=true;
 r.umts=RetroRewindHasUMTs;
 r.hybridDrift=true; // offline: HybridDrift.cpp turns it off only online
 r.brakeDriftSetting=s.get(rr::SETTING_BRAKEDRIFT)==1;
 // Feather.cpp's PULSAR_FEATHER comes from the pack's INFO (off) or offline
 // OTT; the port's TT Feather modes (150F/200F) turn it on.
 r.feather=RetroRewindHasFeather||(timeTrial&&(c.ttMode==rr::TTMODE_150_FEATHER||c.ttMode==rr::TTMODE_200_FEATHER));
 r.customEngineClass=offlineVS&&c.offlineCustomEngineClass>=100?std::min<std::uint16_t>(c.offlineCustomEngineClass,9999):0;
 for(unsigned i=0;i<c.transmission.size();++i)r.transmission[i]=c.transmission[i];
 if(timeTrial)return c.ttMode==rr::TTMODE_200||c.ttMode==rr::TTMODE_200_FEATHER?(RetroRewindHas200cc?1u:2u):2u;
 if(r.customEngineClass)return 2u;
 return engineClass;
}

// AutoAcceleration.cpp: in a race (not Time Trials) with the setting on, a
// press of accelerate toggles holding it; the hop/drift needs the held
// accelerate, so the caller treats accelerate as held for it.
struct AutoAcceleration{
 bool on=false,held=false;
 // Returns whether accelerate is held this tick (after the toggle).
 bool step(bool active,bool pressed){
  if(!active)on=false;
  else if(pressed&&!held)on=!on;
  held=pressed;
  return on;
 }
 // AutoAcceleration.cpp:28 runs on paused frames too (accelerateHeld = pressed): the A that
 // picks the pause menu's Continue, still held as the race resumes, is no new press.
 void resume(bool pressed){held=pressed;}
};
inline AutoAcceleration& autoAcceleration(){static AutoAcceleration a;return a;}
inline bool autoAccelerationActive(bool rules,bool timeTrial,bool racing){
 return rules&&!timeTrial&&racing&&rr::settings().get(rr::SETTING_AUTOACCELERATION)!=0;
}
}
