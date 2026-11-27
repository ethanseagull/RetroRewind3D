#pragma once
// Retro Rewind's character skins (Driver/CustomCharacters.cpp,
// Race/CustomCharacters.cpp): per character up to 100 skin slots, chosen on
// the character page with L and R; a race draws a racer's skin when its
// vehicle archive exists for that slot (tools/cook_rr_skins.py cooks them as
// garage choices, skin_garage.hpp), else the retail racer. Without an
// imported Retro Rewind pack there are no slots and everything is retail.
#include <mkw/skin_garage.hpp>
#include <cstdint>
#include <cstdio>

namespace mkw {
// characterTables[character][slot]: slot 0 always, others when the skin's menu model exists.
constexpr bool skinSlotExists(unsigned character,unsigned slot){
 if(slot==0)return true;
 if(character>=SkinSlots.size()||slot>SkinMaxSlot)return false;
 const auto& list=SkinSlots[character];
 for(unsigned i=0;i<list.count;++i)if(list.slots[i]==slot)return true;
 return false;
}
// A skin with a cooked character-page model (by menu driver index, which is
// the roster order; tools/cook_rr_skins.py cook_menu).
constexpr bool skinMenuModel(unsigned driver,unsigned slot){
 for(const auto key:SkinMenuModels)if(key==driver*128+slot)return true;
 return false;
}
// A skin with its own vehicle-page machine for choice 0-11 (its allkart vehicle
// differs from the retail one; tools/cook_rr_skins.py cook_menu_machine).
constexpr bool skinMenuMachine(unsigned driver,unsigned slot,unsigned choice){
 for(const auto key:SkinMenuMachines)if(key==(driver*128+slot)*16+choice)return true;
 return false;
}
// The skin's race vehicle, or null (the retail one races).
inline const GarageChoice* skinGarageChoice(unsigned character,unsigned vehicle,unsigned slot){
 if(!slot)return nullptr;
 for(const auto& entry:SkinChoices)if(entry.slot==slot&&entry.choice.character==character&&entry.choice.vehicle==vehicle)return &entry.choice;
 return nullptr;
}
// PageAfterControlUpdate: the next existing slot in a direction, wrapping
// through 0 and SkinMaxSlot.
constexpr unsigned skinNextSlot(unsigned character,unsigned slot,int direction){
 for(unsigned tries=0;tries<=SkinMaxSlot;++tries){
  if(direction<0)slot=slot==0?SkinMaxSlot:slot-1;
  else slot=slot==SkinMaxSlot?0:slot+1;
  if(skinSlotExists(character,slot))break;
 }
 return slot;
}
// A skin's portrait (Race/Portrait/<c>-<slot>-css.tpl; the character
// page's button picture, menu sprite driver_<i>_s<slot>): its texture path
// in menu.pak, or false (the retail icon shows).
inline bool skinPortraitPath(unsigned character,unsigned slot,char* path,unsigned size){
 if(!slot||character>=SkinMenuDriverOfCharacter.size())return false;
 const unsigned driver=SkinMenuDriverOfCharacter[character];
 bool found=false;for(const auto key:SkinPortraits)found|=key==driver*128+slot;
 if(!found)return false;
 std::snprintf(path,size,"textures/ui_driver_%u_s%u.t3x",driver,slot);return true;
}
// A skin's name and author (CharaRR.bmg; UI/CustomCharacters.cpp
// GetCharacterNameBMGId, GetCharacterAuthorBMGId), by retail character id:
// null when it has none, and then the retail name shows (no author line).
inline const char* skinName(unsigned character,unsigned slot){
 if(!slot)return nullptr;
 for(const auto& t:SkinTexts)if(t.key==character*128+slot)return *t.name?t.name:nullptr;
 return nullptr;
}
inline const char* skinAuthor(unsigned character,unsigned slot){
 if(!slot)return nullptr;
 for(const auto& t:SkinTexts)if(t.key==character*128+slot)return *t.author?t.author:nullptr;
 return nullptr;
}
// The skin name's race name-balloon texture (textures/skinname_<character>_<slot>.t3x), or null.
inline const SkinBalloonName* skinBalloonName(unsigned character,unsigned slot){
 if(!slot)return nullptr;
 for(const auto& t:SkinBalloonNames)if(t.key==character*128+slot)return &t;
 return nullptr;
}
// A race player's skin slot as Retro Rewind shows it (0: retail); defined in
// src/racer_visuals.cpp, from rr::raceChoices().skinSlot and the race scenario.
unsigned racerSkinSlot(unsigned player);
// The same for a racer known by its race index and character (result and
// award rows): local true for the human racer.
unsigned racerSkinSlotFor(unsigned player,unsigned character,bool local);
// DIAG (src/racer_visuals.cpp; nothing in release builds): a line in
// skin-racers.log (each racer's selection, resolved choice, load result),
// and the skin-sweep.txt load of garage choices [first, first+count)
// (retail GarageChoices, then SkinChoices) into skin-sweep.csv.
void skinRacerLog(const char* format,...);
void skinLoadSweep(unsigned first,unsigned count);
// RandomizeCPUCharacterTables: one of the character's slots (0 included),
// each equally likely; random is any uniform 32-bit value.
constexpr unsigned skinRandomSlot(unsigned character,std::uint32_t random){
 const unsigned count=1+(character<SkinSlots.size()?SkinSlots[character].count:0u);
 const unsigned pick=unsigned((std::uint64_t(random)*count)>>32);
 return pick==0?0u:SkinSlots[character].slots[pick-1];
}
}
