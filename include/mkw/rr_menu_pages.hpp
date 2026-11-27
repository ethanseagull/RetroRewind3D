#pragma once
// Retro Rewind's offline settings pages (Pulsar 5211cdce, Settings/
// SettingsParam.cpp offlinePages): each page's name (BMG id), its radio rows
// and its scrollers, by setting id (rr_settings.hpp). The panel shows six
// radios and two scrollers at a time (Params::maxRadioCount/maxScrollerCount),
// with arrows between its sub-pages. The Items page has no rows: it opens the
// Custom Items page (CustomItemPage.cpp). The Region button (the online
// profile's country, chosen on the Wi-Fi globe) is not ported: no Wi-Fi.
#include <mkw/rr_settings.hpp>
namespace mkw {
struct RrSettingsPage {unsigned nameBmg;const rr::SettingId* radios;unsigned radioCount;const rr::SettingId* scrollers;unsigned scrollerCount;};
namespace rr_pages {
using namespace rr;
// SETTINGS_PAGE_RACE_OFFLINE: every race radio and the race scrollers.
inline constexpr SettingId raceRadios[]={SETTING_BRAKEDRIFT,SETTING_HARDAI,SETTING_INPUTDISPLAY,SETTING_MIIHEADS,SETTING_SPEEDOMETER,SETTING_AUTOACCELERATION,
 SETTING_BATTLEGLITCH,SETTING_FPS,SETTING_BLOOM,SETTING_FOV,SETTING_NAMETAG,SETTING_LIGHTNINGFLASH,SETTING_THUNDERCLOUD,SETTING_DISPLAYCUSTOMSKINS,
 SETTING_ITEMBOXRESPAWN,SETTING_ALLITEMSCANLAND};
inline constexpr SettingId raceScrollers[]={SETTING_TRACKSELECTION,SETTING_ITEMMODE};
inline constexpr SettingId menuRadios[]={SETTING_FASTMENUS,SETTING_LAYOUT};
inline constexpr SettingId menuScrollers[]={SETTING_BOOT,SETTING_HUDCOLOR};
inline constexpr SettingId soundRadios[]={SETTING_CTMUSIC,SETTING_MUSIC,SETTING_MUSICSPEEDUP,SETTING_SPECIALITEMRECEIVE};
inline constexpr SettingId battleRadios[]={SETTING_BATTLETEAMS,SETTING_BATTLEELIMINATION};
inline constexpr SettingId ottOfflineRadios[]={SETTING_OTTOFFLINE,SETTING_OTTALLOWCHANGECOMBO,SETTING_OTTALLOWUMTS,SETTING_OTTMUTEPTANDPLAYERS};
inline constexpr SettingId koRadios[]={SETTING_KOENABLED,SETTING_KOFINAL,SETTING_KO1V1FINALE};
inline constexpr SettingId koScrollers[]={SETTING_KOELIMCHANGE,SETTING_KOPERRACE,SETTING_RACESPERKO,SETTING_KOELIMTHRESHOLD};
inline constexpr SettingId royaleRadios[]={SETTING_KOROYALEENABLED,SETTING_ALLITEMSCANLAND};
inline constexpr SettingId royaleScrollers[]={SETTING_KOROYALEBALLOONS,SETTING_KOROYALELAPMULTIPLIER};
inline constexpr SettingId teamsRadios[]={SETTING_EXTENDEDTEAMSENABLED,SETTING_EXTENDEDTEAMSLINE};
inline constexpr SettingId teamsScrollers[]={SETTING_EXTENDEDTEAMSPLAYERS};
inline constexpr SettingId miscRadios[]={SETTING_LOOSEARCHIVEOVERRIDES};
inline constexpr SettingId miscScrollers[]={SETTING_LANGUAGE};
}
inline constexpr RrSettingsPage rrSettingsPages[]={
 {0x62F01,rr_pages::raceRadios,16,rr_pages::raceScrollers,2},
 {0x62F03,rr_pages::menuRadios,2,rr_pages::menuScrollers,2},
 {0x62F05,rr_pages::soundRadios,4,nullptr,0},
 {0x62F06,rr_pages::battleRadios,2,nullptr,0},
 {0x62F09,rr_pages::ottOfflineRadios,4,nullptr,0},
 {0x62F0A,rr_pages::koRadios,3,rr_pages::koScrollers,4},
 {0x62F0E,rr_pages::royaleRadios,2,rr_pages::royaleScrollers,2},
 {0x62F0B,rr_pages::teamsRadios,2,rr_pages::teamsScrollers,1},
 {0x62F0C,rr_pages::miscRadios,1,rr_pages::miscScrollers,1},
 {0x62F0D,nullptr,0,nullptr,0}, // SETTINGS_PAGE_ITEMS
};
inline constexpr unsigned RrItemsPage=9;
// CustomItemPage: 19 item buttons (item_window_new CustomItem_0-18, ItemId
// order) and Enable All, Disable All, Random (SettingsPageSelect CustomItem_19-21).
inline constexpr unsigned RrItemButtons=22;
inline constexpr const char* RrItemIcons[19]={"tt_item_kame_green","tt_item_kame_red","tt_item_banana","tt_item_dummybox","tt_item_kinoko",
 "tt_item_kinoko_3","tt_item_bomb_hei","tt_item_kame_wing","tt_item_thunder","tt_item_star","tt_item_GoldenKinoko","fm_item_kinoko_l","fm_item_gesso",
 "fm_item_pow","fm_item_pikakumo","tt_item_killer","tt_item_kame_green_3","tt_item_kame_red_3","item_banana_3"};
// The page's buttons by direction (up, down, left, right), from their BRCTR
// positions: the nearest button that way.
inline constexpr unsigned char RrItemMoves[4][RrItemButtons]={
 {0,1,2,3,0,16,5,10,15,2,1,17,11,9,3,18,16,17,18,6,12,8},
 {4,10,9,14,19,6,19,20,21,13,7,12,20,20,21,8,5,11,15,19,20,21},
 {0,16,17,18,4,4,19,6,13,11,5,10,7,12,15,9,0,1,2,19,19,20},
 {16,17,18,3,5,10,7,12,21,15,11,9,13,8,14,14,1,2,3,20,21,21}};
inline constexpr unsigned RrSettingsPageCount=sizeof(rrSettingsPages)/sizeof(rrSettingsPages[0]);
// D4 (user, Nov 26: "hide the Language row for now"): only English is ported, so the Misc page
// (SETTINGS_PAGE_MISC) leaves out its Language scroller; the saved value is kept as it is (the
// panel saves only what it edits). DIAG no-hide-language.txt (false) shows the row again.
inline constexpr unsigned RrMiscPage=8;
static_assert(rrSettingsPages[RrMiscPage].nameBmg==0x62F0C&&rrSettingsPages[RrMiscPage].scrollers[0]==rr::SETTING_LANGUAGE,"Misc page");
inline bool rrLanguageRowHidden=true;
inline unsigned rrPageScrollerCount(unsigned page){
 page=page<RrSettingsPageCount?page:RrSettingsPageCount-1;
 return page==RrMiscPage&&rrLanguageRowHidden?0u:rrSettingsPages[page].scrollerCount;
}
// Overlap with the port's own options (user, Nov 26: "compare retro rewind settings to license settings
// and resolve any overlap"). Two settings were on two pages:
// - Bloom: the Race page's Sun Filter row (SETTING_BLOOM) is the Settings page's Bloom (main keeps the two
//   equal). The Race page leaves the row out; the Settings page and its presets own it.
// - Speedometer: License Settings' Speedometer (the port's own, RaceHud::speedometer, SELECT in a race)
//   and the Race page's (SETTING_SPEEDOMETER, with decimals) could both show. Retro Rewind's stays: the
//   License Settings row and the port's speedometer are left out (MenuState::licenseRow).
// DIAG no-rr-overlap.txt (false) restores both rows.
inline bool rrOverlapResolved=true;
inline bool rrRadioShown(rr::SettingId id){return !(rrOverlapResolved&&id==rr::SETTING_BLOOM);}
inline unsigned rrPageRadioCount(unsigned page){
 page=page<RrSettingsPageCount?page:RrSettingsPageCount-1;
 unsigned n=0;for(unsigned i=0;i<rrSettingsPages[page].radioCount;++i)n+=rrRadioShown(rrSettingsPages[page].radios[i]);
 return n;
}
// The page's k-th shown radio setting.
inline rr::SettingId rrPageRadio(unsigned page,unsigned k){
 page=page<RrSettingsPageCount?page:RrSettingsPageCount-1;const auto& p=rrSettingsPages[page];
 for(unsigned i=0;i<p.radioCount;++i)if(rrRadioShown(p.radios[i])&&k--==0)return p.radios[i];
 return p.radioCount?p.radios[p.radioCount-1]:rr::SettingId(0);
}
// Params::GetOptionBmg / GetDescriptionBmg.
constexpr unsigned rrOptionBmg(unsigned setting,unsigned option){return (setting&~0xFu)+((setting&0xFu)+1)*0x10u+option;}
constexpr unsigned rrDescriptionBmg(unsigned setting,unsigned option){return (setting&~0xFu)+((setting&0xFu)+1)*0x100u+option;}
}
