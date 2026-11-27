#pragma once
// Retro Rewind custom skin driver clips in a race (Race/LoadCustomAnimations.cpp, 5211cdce):
// the clips play through DriverController (setCustomClip, its customTick is
// UpdateCustomAnimations) for every racer whose bank has them (one screen: no racer is
// isCpu, mkw/skin_anims.hpp), and HideShockSpin goes to Kinoko once per race.
// DIAG off-file no-skin-anims.txt: neither (exactly the behaviour before).
#include <mkw/skin_anims.hpp>
#include <mkw/animation.hpp>
#include <mkw/driver_controller.hpp>
#include <game/kart/KartMove.hh>
#include <game/kart/KartObject.hh>
#include <game/kart/Status.hh>
#include <game/system/RaceManager.hh>
#include <game/system/RetroRewind.hh>
#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace mkw::skinanims {
#ifndef MKW_RELEASE
inline bool enabled(){
 static const bool on=[]{std::FILE* f=std::fopen("sdmc:/3ds/RetroRewind3D/no-skin-anims.txt","rb");if(f)std::fclose(f);return f==nullptr;}();
 return on;
}
#else
constexpr bool enabled(){return true;}
#endif
// LoadCustomAnimations: the bank's clips of the five names (CHR0 as a clip, PAT0 as a face),
// each with the longest of its types' frame counts. Call after setDuration.
inline void setupClips(DriverController& controller,const DriverAnimation& bank){
 for(unsigned i=0;i<DriverController::CustomCount;++i){
  if(!enabled()||!bank.ready){controller.setCustomClip(i,false,false,0);continue;}
  const char* name=DriverController::customNames[i];
  const int clip=bank.find(name),face=bank.face(name);
  const unsigned length=std::max(clip>=0?unsigned(bank.duration(unsigned(clip))):0u,face>=0?bank.faceDuration(face):0u);
  controller.setCustomClip(i,clip>=0,face>=0,length);
 }
}
// UpdateCustomAnimations' inputs: status bitfield2 0x80 / bitfield1 0x80000000 / bitfield2
// 0x8000, PlayShockDodgeStarAnimation's dodges, and the course preview (intro held).
inline void clipSignals(DriverSignals& s,const Kinoko::Kart::KartObject& kart){
 using S=Kinoko::Kart::eStatus;const auto& status=kart.status();
 s.shocked=status.onBit(S::Shocked);s.star=status.onBit(S::Star);s.mega=status.onBit(S::Mega);
 s.starDodges=kart.move()->starLightningDodges();
 s.preview=Kinoko::System::RaceManager::Instance()->introHeld();
}
// Every racer's HideShockSpin bit (src/racer_visuals.cpp: each racer's character, vehicle and
// racerSkinSlot, the slot its race archive is drawn with).
std::uint16_t raceHideShockSpinMask();
// Once per race, before its first physics tick (the frontend's configure resets the rules).
// True on the tick it decided (the caller may log Kinoko RetroRewindRules::hideShockSpin).
inline bool applyRaceRules(){
 auto& rules=Kinoko::System::RetroRewindRules::Get();
 if(rules.hideShockSpinKnown)return false;
 rules.hideShockSpin=enabled()?raceHideShockSpinMask():0;rules.hideShockSpinKnown=true;
 return true;
}
}
