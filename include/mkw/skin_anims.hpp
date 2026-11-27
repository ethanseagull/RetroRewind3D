#pragma once
// Retro Rewind's custom skin driver clips (Race/LoadCustomAnimations.cpp, 5211cdce): shockHit,
// starUse, megaUse, waitBeforeStart and shockDodgeStar (CHR0, SRT0 or PAT0) in a skin's race
// archive's driver_model.brres. tools/cook_rr_skins.py lists the race choices that carry any
// (SkinCustomClips, skin_garage.hpp). Data only: the game and the PC Kinoko replay
// (vendor/kinoko/source/host/KReplaySystem.cc) read the same table, so HideShockSpin (a
// physics change, Kinoko RetroRewindRules::hideShockSpin) follows the same skins in both.
#include <mkw/skin_garage.hpp>

namespace mkw::skinanims {
// Bits of SkinCustomClip::mask, in LoadCustomAnimations' CustomAnimation order.
enum Bit : unsigned {ShockHit=1,StarUse=2,MegaUse=4,WaitBeforeStart=8,ShockDodgeStar=16};
// The custom clips of the race archive a racer of this retail character, vehicle and skin
// slot races with (Race/Kart/<vehicle>-<character>-<slot>.szs); 0 for slot 0 or none.
constexpr unsigned clipMask(unsigned character,unsigned vehicle,unsigned slot){
 if(!slot||slot>SkinMaxSlot||character>=128||vehicle>=64)return 0;
 const unsigned key=(character*128+slot)*64+vehicle;
 for(const auto& c:SkinCustomClips)if(c.key==key)return c.mask;
 return 0;
}
// HideShockSpin's condition (Race/LoadCustomAnimations.cpp:220): the racer has a shockHit clip
// and its DriverController is not isCpu, which in a one-screen race holds for every racer
// (retail DriverController::Load, PAL 807c883c: isCpu needs a screen count other than 1).
constexpr bool hidesShockSpin(unsigned character,unsigned vehicle,unsigned slot){
 return (clipMask(character,vehicle,slot)&ShockHit)!=0;
}
// A ghost file's racer (RKG header: vehicle 0x08 bits 7-2, character 0x08-0x09 bits 1-0/7-4)
// and Retro Rewind skin slot (u32 at 0x38, GhostManager.cpp SaveGhost; main.cpp ghostSkin).
constexpr bool ghostHidesShockSpin(const unsigned char* rkg,unsigned long size){
 if(!rkg||size<0x3c)return false;
 const unsigned vehicle=rkg[8]>>2,character=unsigned(rkg[8]&3)<<4|rkg[9]>>4;
 const unsigned long slot=(unsigned long)rkg[0x38]<<24|(unsigned long)rkg[0x39]<<16|(unsigned long)rkg[0x3a]<<8|rkg[0x3b];
 return slot<=SkinMaxSlot&&hidesShockSpin(character,vehicle,unsigned(slot));
}
}
