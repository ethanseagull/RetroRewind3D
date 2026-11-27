#pragma once
#include <mkw/menu_focus.hpp>
#include <mkw/race_teams.hpp>
#include <mkw/license_records.hpp>
#include <mkw/license_times.hpp>
#include <mkw/license_unlocks.hpp>
#include <mkw/cpu_roster.hpp>
#include <mkw/game_settings.hpp>
#include <mkw/course_cups.hpp>
#include <mkw/rr_multighost.hpp>
#include <array>
#include <algorithm>
#include <vector>
#include <cstdint>
namespace mkw {
enum class UiPage {Title,MainMenu,Mode,Character,Vehicle,Drift,Cup,Course,Confirm,Race,Pause,QuitConfirm,Results,Error,Strap,License,EngineClass,VSMode,BattleMode,BattleCup,BattleStage,Ghost,Intro,DriftHelp,VSRules,TeamConfirm,Settings,LicenseSettings,EraseLicense,RecordsGeneral,RecordsFavorites,RecordsOther,Unlock,BattleRules,
 // Retro Rewind's pages (Pulsar): variant select, transmission, its settings
 // page select and panel, the custom engine-class keypad, its Custom Items page.
 Variant,Transmission,RrSettings,RrSettingsPanel,EngineKeypad,RrItems};
enum class UiAction {None,StartRace,RestartRace,ResumeRace,Exit};
enum class UiMode {GrandPrix,TimeTrials,VS,Battle};
enum class UiEngineClass {CC50,CC100,CC150,Mirror};
struct UiMainMenuControl {unsigned group;float x,y;};
// Seven source child controls in four frames. Centers combine the original
// widescreen BRCTR frame transform and child translation (source canvas units).
inline constexpr std::array<UiMainMenuControl,7> UiMainMenuControls{{
 {0,-135.f,68.8f},{1,86.4f,68.8f},{1,135.f,68.8f},{1,183.6f,68.8f},
 {2,-172.8f,-93.2f},{2,-97.2f,-93.2f},{3,135.f,-93.2f}
}};
// point: the touch screen highlights this cursor slot (~0u: none).
// scroll: a tap on the cup page's arrows (-1 left, 1 right).
// skin: L (-1) or R (1), the character page's skin cycle (Retro Rewind).
struct UiInput {bool up=false,down=false,left=false,right=false,accept=false,back=false,start=false,switchType=false;unsigned point=~0u;int scroll=0;int skin=0;};
inline constexpr unsigned UiBattleWinCounts[]={2,3,4,5,8,10}; // original808a6d58
inline constexpr unsigned UiVsRaceCounts[]={2,3,4,5,8,10,12,16,32};
struct UiSelection {
 unsigned driver=0,vehicle=0,course=0;bool automatic=false;
 unsigned miiWeight=1,miiCharacter=30;bool miiSelected=false;
 UiMode mode=UiMode::GrandPrix;UiEngineClass engineClass=UiEngineClass::CC150;
 unsigned vsClass=2,vsCpu=1,vsVehicles=2,vsCourses=0,vsItems=0,vsRaces=4;
 unsigned battleCpu=1,battleVehicles=2,battleCourses=0,battleItems=0,battleWins=2;
 RaceTeam humanTeam=RaceTeam::Red;
 unsigned license=0,battleStage=0;bool teams=false,coinRunners=false;
 // The retail unlocked engine-class page switches both 50cc/100cc entries
 // together between their restricted type and the combined kart/bike list.
 bool mixedEngineTypes=false;
 // Per-license port options, separate from retail RKSD (license-options-N.dat).
 unsigned ledMode=0,ledBrightness=100;
 // Dynamic Shadows (License Settings, byte 17; files from before it hold 0: Off).
 // The player's and Lakitu's projected shadows (Renderer::drawPlayerShadow)
 // instead of their shadow volumes. Old 3DS: always Off (row "Not available").
 bool dynamicShadows=false;
 // Speedometer at the start of a race; SELECT still switches it during one.
 bool speedometer=false;
 // The race timer on the lower screen (License Settings: Timer):
 // 0 Off, 1 Minimal (digits only), 2 Full (with the TIME label).
 unsigned raceTimer=1;
 // Retro Rewind: Time Trials mode (rr::TTMode: 150, 200, 150 Feather, 200
 // Feather), transmission (rr::Transmission, Inside by default as in
 // TransmissionSelect.cpp), VS custom engine class chosen (Class: Custom).
 unsigned ttMode=0,transmission=1;bool customEngine=false;
 // Retro Rewind skins: each retail driver's skin slot (Driver::selectedSlots,
 // not saved), by driver index; 0 is the retail look.
 std::array<std::uint8_t,24> skins{};
 bool operator==(const UiSelection&)const=default;
};
struct UiCharacterInfo {const char* name;unsigned retailId,weight;};
// A record's character face (SKIN-5): retail character id + 1 (0: none) | skin slot << 8.
inline std::uint16_t uiFaceCode(unsigned character,unsigned skin){return character<42?std::uint16_t((character+1)|(std::min(skin,255u)<<8)):std::uint16_t(0);}
// The first 24 entries are the cooked retail race roster. Mii identity models
// require the separate profile-rendering path before they can enter a race.
// Driver 26: Retro Rewind's Mii Outfit C (Extra/MiiOutfitC.cpp: the retail
// page's third Mii button), raced only when it is cooked (MiiOutfitCount 3);
// its name is outfit A's, as Retro Rewind maps C's name message to A's.
inline constexpr std::array<UiCharacterInfo,27> UiCharacters{{
 {"Mario",0,1},{"Luigi",7,1},{"Peach",16,1},{"Yoshi",10,1},
 {"Baby Mario",6,0},{"Baby Peach",1,0},{"Toad",8,0},{"Koopa Troopa",14,0},
 {"Wario",11,2},{"Waluigi",2,2},{"Donkey Kong",9,2},{"Bowser",3,2},
 {"Baby Daisy",4,0},{"Baby Luigi",12,0},{"Birdo",17,1},{"Daisy",15,1},
 {"Diddy Kong",18,1},{"Dry Bones",5,0},{"Dry Bowser",21,2},{"Funky Kong",22,2},
 {"King Boo",19,2},{"Rosalina",23,2},{"Toadette",13,0},{"Bowser Jr.",20,1},
 {"Mii Outfit A",24,1},{"Mii Outfit B",26,1},{"Mii Outfit A",28,1}
}};
// Full retail roster in screen row order; race storage order is independent.
inline constexpr std::array<unsigned,27> UiCharacterDrivers{{
 4,13,5,12, 6,22,7,17, 0,1,2,15, 3,14,16,23, 8,9,10,11, 20,21,19,18, 24,25,26
}};
// Choices match GarageChoices (VehiclesPerDriver per driver) and the vehicle sprite keys.
inline constexpr const char* UiVehicleNames[3][12]={
 {"Standard Kart S","Booster Seat","Mini Beast","Standard Bike S","Bullet Bike","Bit Bike","Cheep Charger","Tiny Titan","Blue Falcon","Quacker","Magikruiser","Jet Bubble"},
 {"Standard Kart M","Classic Dragster","Wild Wing","Standard Bike M","Mach Bike","Sugarscoot","Super Blooper","Daytripper","Sprinter","Zip Zip","Sneakster","Dolphin Dasher"},
 {"Standard Kart L","Offroader","Flame Flyer","Standard Bike L","Flame Runner","Wario Bike","Piranha Prowler","Jetsetter","Honeycoupe","Shooting Star","Spear","Phantom"}
};
inline constexpr const char* UiBattleStageNames[]={"Block Plaza","Delfino Pier","Funky Stadium","Chain Chomp Wheel","Thwomp Desert","SNES Battle Course 4","GBA Battle Course 3","N64 Skyscraper","GCN Cookie Land","DS Twilight House"};
// Platform-independent navigation. Scene mutation is exclusively handled by main.
class MenuState {
public:
 UiPage page=UiPage::Strap;UiSelection selection{};
 UiSettings settings{}; // Settings page; saved by main when the page is left
 bool old3dsSettings=false; // Old 3DS: every row locked (lockOld3dsSettings)
 // Old 3DS profile (old3ds_profile.hpp): skins off; the character page shows
 // the retail look and answers L/R with "Not available".
 bool skinsLocked=false;
 unsigned shownSkin(unsigned driver) const {return skinsLocked||driver>=24?0u:selection.skins[driver];}
 // The opening movie after the strap page (user, Nov 22: removed). Only DIAG
 // autoplay keeps it, so recorded menu scripts (one A for the movie) still match.
 bool introMovie=false;
 unsigned cursor=0,age=0,focusAge=0;bool unavailable=false;
 // Retro Rewind's cup page (ExpCupSelect.cpp): its eight buttons, two to a
 // column (button 2k top, 2k+1 bottom), show eight cups of one circular
 // list in a row; its arrows move the list a column (two cups). cupFirst is
 // the list position at button 0, cupButton the button last chosen.
 unsigned cupFirst=~0u,cupButton=0;
 // Offline battle with Retro Rewind's arenas (BattleExpansion.cpp: the drift
 // page leads to the cup page): its battle cups' list position at button 0
 // (~0u: not shown yet); battleStage holds the arena's number.
 unsigned battleCupFirst=~0u;
 bool rrBattle()const{return RetroBattle&&selection.mode==UiMode::Battle;}
 unsigned menuCourse()const{return rrBattle()?RetroArenaFirst+selection.battleStage:selection.course;}
 // Track Selection "Regular Tracks" (D2; CupsConfig::ToggleCTs offline, not battle: ctsCupCount 0,
 // hasRegs; GetNextCupId's regs branch): the page lists the eight retail cups only, one page
 // with no arrows (ExpCupSelect: GetTotalCupCount <= 8) and the cursor wrapping round it.
 bool regsCups()const;
 unsigned pageCup(unsigned slot)const{if(regsCups())return retailCupAtPosition(slot);const bool b=rrBattle();const unsigned first=b?battleCupFirst:cupFirst;return cupAtPosition((first==~0u?0:first)+slot,b);}
 // A cup's courses as the menus list them: with Retro Rewind's alphabetical
 // layout (SETTING_LAYOUT) its Custom cups hold the custom tracks A-Z
 // (CupsConfig::ConvertTrack_PulsarCupToTrack); else course_cups.hpp's order.
 static unsigned cupCourse(unsigned cup,unsigned slot);
 static unsigned courseCupOf(unsigned course);
 static unsigned courseSlotOf(unsigned course);
 static unsigned firstCustomCup(); // Retro Rewind's first Custom (CT) cup
 void turnCupPage(int direction);
 // The arrow last used (-1, 1) and when (age), for its press animation.
 int cupArrow=0;unsigned cupArrowAge=~0u;
 // Retro Rewind settings pages: the page shown (rrPages), its sub-page of
 // six rows, and the values being edited (saved on Back or Save).
 unsigned rrPage=0,rrSubPage=0;std::array<std::uint8_t,66> rrValues{};
 // RadioButtonControl (USA HandleSelect 0x805e19f8, HandleRightPress / HandleLeftPress
 // 0x805e1df4 / 0x805e1eb0, HandleClick 0x805e1d40): a radio row's highlighted option
 // starts on its chosen one when the cursor enters the row, left and right move only the
 // highlight, A chooses it. rrHighlightRow: the row the highlight belongs to (~0u: none).
 unsigned rrHighlightRow=~0u;std::uint8_t rrHighlight=0;
 // The option a row shows highlighted: rrHighlight on the cursor's row, else its value.
 unsigned rrShownOption(unsigned row)const;
 // Engine-class keypad: the digits typed (0-4).
 unsigned keypadValue=0,keypadDigits=0;UiPage keypadReturn=UiPage::VSRules;
 // Variant page: the main track whose variants are listed, and each
 // track's last chosen variant button (VariantSelect, per session).
 unsigned variantCourse=0;std::array<std::uint8_t,512> lastVariant{};
 int previewCourse=-1;
 LicenseRecords licenseRecords{};
 std::array<CourseBestTimes,4> licenseBestTimes{};
 unsigned unlockCondition=~0u,unlockBit=~0u;
 bool unlockNextRequested=false;
 unsigned titleLicense=~0u; // transient card shown when returning from license browsing
 unsigned titleArtwork=0,lastTitleArtwork=~0u;
 std::uint32_t titleRandom=0x731f29a5u;
 std::array<bool,4> licenseOccupied{};std::array<std::array<std::uint32_t,32>,4> licenseCups{};bool saveFailed=false;int eraseLicenseRequest=-1;
 std::array<std::array<std::uint16_t,10>,4> licenseNames{};
 std::array<LicenseUnlockFlags,4> licenseUnlocks{};
 const LicenseUnlockFlags& unlocks()const{return licenseUnlocks[std::min(selection.license,3u)];}
 // Time Trials staff ghosts: finish times (ms) of the disc's normal/expert
 // ghost per course, 0 while not read or not on the SD card (main fills a
 // cup's four courses before its Course page). Bit n: course n's staff ghost
 // beaten, which unlocks its expert staff ghost (retail RKPD +0x0c).
 std::array<std::array<std::uint32_t,2>,32> staffGhostTimes{};
 std::array<std::uint32_t,4> licenseExpertGhosts{};
 bool expertGhostUnlocked(unsigned course)const{return course<32&&(licenseExpertGhosts[std::min(selection.license,3u)]>>course&1);}
 // The license's own ghost per course: its finish time (ms), 0 for none
 // (main reads a cup's four with the staff ghosts).
 std::array<std::array<std::uint32_t,32>,4> ownGhostTimes{};
 std::uint32_t ownGhostTime(unsigned course)const{return course<32?ownGhostTimes[std::min(selection.license,3u)][course]:0;}
 // Retro Rewind (Ghost/UI/ExpGhostSelect.cpp, GhostManager.cpp): a custom
 // track's expert ghost in the chosen TT mode (CupsConfig::GetExpertPath),
 // its finish time (ms), 0 for none; main fills it for the Ghost page.
 std::uint32_t rrExpertTime=0;
 // Retro Rewind's ghost list (Mgr::Init + InsertCustomGroupToList): the
 // expert and the saved ghosts of the track and TT mode, by time; main fills
 // it (rrGhostKey = course * 4 + mode it was read for). The Ghost page shows
 // one at a time (GhostSelect's sheets, left/right); START stars it as the
 // mode's favourite (ExpGhostSelect::OnStartPress), main saves that.
 struct RrGhostRow {std::uint32_t ms=0;std::uint8_t character=0,vehicle=0,skin=0;bool expert=false;char file[20]{};};
 std::array<RrGhostRow,38> rrGhosts{};unsigned rrGhostCount=0,rrGhostKey=~0u,rrGhostSheet=0;int rrFavGhost=-1;
 // Multi-ghost Time Trials (rr_multighost.hpp): the rows marked by the Select Ghost toggle
 // (the page's row 1 on a Retro Rewind track; the SelectGhost button is not cooked).
 rr_multighost::Selection rrGhostSel;
 bool rrFavChanged=false;
 // MODE-7: the shown ghost's RKG details for its info panel (GhostInfoControl::UpdateInfo), read by main
 // when the ghost page shows another row (row: rrGhostKey * 64 + sheet they describe, ~0u none): its Mii's
 // name (UTF-8) and face (portrait: license portrait slot UiGhostPortraitSlot for its own Mii; a ghost saved
 // without one, as the port saves them, the license's, as a Watch Replay takes it; ~0u none), and its
 // machine's icon: the MenuVehicleIcons set (driver, Mii 24 + character, skin + 128 * slot; -1 none), slot, weight.
 struct RrGhostInfo {unsigned row=~0u;char name[32]{};unsigned portrait=~0u;int iconSet=-1;unsigned iconSlot=~0u,iconWeight=0;};
 RrGhostInfo rrGhostInfo;
 // The leaderboard (ldb.pul) of the track and mode: top ten and fastest lap (ms, 0 none).
 std::array<std::uint32_t,11> rrLeaderboard{};
 // Each row's character and skin slot (PULLdbEntry character, customCharacterSlot; uiFaceCode).
 std::array<std::uint16_t,11> rrLeaderboardFaces{};
 // TT trophies per Retro Rewind course (bit n: TT mode n), from Trophies/.
 std::array<std::uint8_t,512> rrTrophies{};
 bool rrTrophy(unsigned course,unsigned mode)const{return course<rrTrophies.size()&&(rrTrophies[course]>>(mode&3)&1);}
 // Grand Prix trophy | rank << 2 per Retro Rewind cup and class slot (0xFF none).
 std::array<std::array<std::uint8_t,4>,96> rrGp{};
 // Ghost page choice: 0 alone, 1 staff ghost, 2 expert staff ghost, 3 own ghost.
 unsigned ghostChoice=0;bool watchGhost=false; // Y on a ghost row: watch its replay
 int selectRaceMiiRequest=-1;unsigned selectedMiiVoice=0;
 void confirmRaceMii(unsigned weight,unsigned character);
 unsigned driverWeight()const{return selection.driver<24?UiCharacters[selection.driver].weight:std::min(selection.miiWeight,2u);}
 bool driverUnlocked(unsigned driver)const;
 bool vehicleUnlocked(unsigned choice)const;
 bool cupUnlocked(unsigned cup)const;
 bool choiceVisible(unsigned slot)const;
 unsigned visibleChoiceIndex(unsigned slot)const;
 unsigned visibleChoiceCount()const;
 bool engineUnlocked(unsigned cc)const{return cc<3||(cc==3&&licenseCompleted(unlocks(),52));}
 // Retro Rewind's 500cc and 200cc are karts and bikes (GrandPrix.cpp).
 bool mixedTypesUnlocked(unsigned cc)const{return cc>=2||RetroMainCount||(cc<2&&licenseCompleted(unlocks(),30+cc));}
 int editLicenseRequest=-1;
 unsigned auxiliaryReturnCursor=0;UiPage rulesReturn=UiPage::VSMode;
 UiSelection rulesEntry{};
 std::array<unsigned,32> vsCourseDeck{};unsigned vsCourseIndex=0;
 std::array<unsigned,64> battleStageDeck{};unsigned battleStageIndex=0;
 static constexpr unsigned battleStageCount(){return RetroBattle?RetroArenaCount:10u;}
 void prepareBattleStages();void nextBattleStage();
 bool rulePage()const{return page==UiPage::VSRules||page==UiPage::BattleRules;}
 unsigned ruleCountRow()const{return page==UiPage::BattleRules?4:5;}
 // Retro Rewind's Single Player page: GP, 150cc TTs, VS, Battle, 200cc TTs
 // (150/200 Feather when its pack enables Feather), Settings (ExpSinglePlayer.cpp).
 unsigned modeCount()const;
 unsigned ruleOkRow()const{return ruleCountRow()+1;}
 unsigned vsRandom=0x4d4b5756;
 CpuRoster cpuRoster;CpuRosterRandom cpuRandom;
 void prepareVsCourses();
 void nextVsCourse();
 // The corner control is an independent PushButton, outside the main grid.
 unsigned auxiliarySlot()const{return page==UiPage::MainMenu?7:page==UiPage::License?4:(page==UiPage::Drift||page==UiPage::VSMode||page==UiPage::BattleMode)?2:page==UiPage::Mode&&modeCount()>4?modeCount()-1:~0u;}
 // Results is the retail VS end-of-race menu (VSRaceEnd): Next Race / Quit
 // Game, or only Next after the final race of a VS set (IsFinalRace).
 // GP/VS/BT match the retail PauseMenu: Continue Game / Quit Game. TT adds
 // Restart,ChangeCourse,ChangeCharacter before Quit (USA808a84a8..d0).
 // Watching a ghost: PauseMenuGhostWatch (USA list 808a8534: Continue, Restart,
 // BattleGhost, Quit; texts 0x404, 0x406, 0x3fe, 0x405). ChangeGhost is unused.
 bool watchingGhost()const{return selection.mode==UiMode::TimeTrials&&watchGhost;}
 // Retro Rewind's Enhanced Pause Menu (Race/PauseMenu.cpp): VS and Battle
 // create the Time Trials pause page (0x19): Continue, Restart, Change Course,
 // Change Character, Quit. Leaving the race this way keeps its race number
 // (EnhancedPauseMenu1 decrements it): pauseLeftRace tells main.
 bool ttPause()const{return selection.mode==UiMode::TimeTrials||(RetroMainCount&&(selection.mode==UiMode::VS||selection.mode==UiMode::Battle));}
 bool pauseLeftRace=false;
 unsigned pauseCount()const{return watchingGhost()?4u:ttPause()?5u:2u;}
 unsigned pauseQuitSlot()const{return pauseCount()-1;}
 const char* pauseVariant(unsigned i)const{
  static constexpr const char* tt[]={"ButtonContinue","ButtonRestart","ButtonChangeCourse","ButtonChangeCharacter","ButtonQuit"};
  static constexpr const char* watch[]={"ButtonContinue","ButtonRestart","ButtonBattleGhost","ButtonQuit"};
  if(watchingGhost())return watch[std::min(i,3u)];
  return ttPause()?tt[std::min(i,4u)]:i==0?"ButtonContinue":"ButtonQuit";
 }
 const char* pauseLabel(unsigned i)const{
  static constexpr const char* tt[]={"Continue","Restart","Change Course","Change Character","Quit"};
  static constexpr const char* watch[]={"Continue Replay","Restart Replay","Start Race","Quit Replay"};
  if(watchingGhost())return watch[std::min(i,3u)];
  return ttPause()?tt[std::min(i,4u)]:i==0?"Continue Game":"Quit Game";
 }
 bool finalRace=false;
 // Retro Rewind settings were changed (rr::settings()): main saves them.
 bool rrSaveRequested=false;void saveRrSettings();
 // Custom Items page (CustomItemPage.cpp): it edits rrItemBits (read from
 // rr::customItems() on entry); main stores and saves them (rr::saveCustomItems)
 // when the page is left. MenuState never writes the rr:: globals itself:
 // main's prefetch runs input() on copies of the state.
 bool rrItemsSaveRequested=false;std::uint32_t rrItemsSeed=0,rrItemBits=0x7FFFF;
 // Pending writes to rr::settings() that main applies with rrSaveRequested:
 // the panel's values, the keypad's engine class (0: none).
 bool rrValuesCommit=false;unsigned keypadCommit=0;
 // Retro Rewind settings page: its rows (radios, then scrollers) on the
 // shown sub-page, and the sub-page count.
 unsigned rrRowCount()const;unsigned rrSubPageCount()const;unsigned licenseRow(unsigned slot)const;
 // The setting at a row of the shown sub-page, and whether it is a scroller.
 unsigned rrRowSetting(unsigned row,bool* scroller=nullptr)const;
 // A panel row's place from the top (an involution): SettingsPanel::CreateControl loads
 // scroller k as UpDownBase "UpDown<k>" (SettingsPanel.cpp:198-204), and UpDown0 sits
 // below UpDown1 (y -100, -70), so a sub-page's second scroller shows above its first.
 // The spatial manipulator moves by those places. Other indices map to themselves.
 unsigned rrVisualRow(unsigned row)const;
 // Variant page: the catalog course of its slot (0: the main track).
 unsigned variantChoice(unsigned slot)const;
 UiFocusState focus{};
 UiAction input(UiInput);
 void advance(unsigned ticks);
 void toggleSetting(unsigned row);
 // Settings: the preset rows (Performance, Purist, Retro, Fidelity, Custom), or with
 // settingsCustom each option (Custom's page). enter() clears it.
 bool settingsCustom=false;
 void chooseSettingsPreset(unsigned row);
 void enter(UiPage);
 void raceStarted(){enter(UiPage::Race);}
 void finish(bool last=false){finalRace=last;enter(UiPage::Results);}
 // The race keeps running behind its end-of-race menu.
 bool simulates()const{return page==UiPage::Race||page==UiPage::Results;}
 // Logical Race is selected before the pause exit animation completes.
 // Its assets must survive every frame of that transition back to gameplay.
 bool retainsRaceAssets()const{return simulates()||page==UiPage::Pause||page==UiPage::QuitConfirm;}
 unsigned count()const;unsigned columns()const;
 unsigned characterDriver(unsigned slot)const;
 unsigned vehicleChoice(unsigned slot)const;
 unsigned vehicleSlot(unsigned choice)const;
 unsigned engineClassMovie(unsigned slot)const;
 // The race runtime starts races with all 24 retail drivers and all twelve
 // machines each. Other choices stay browsable, but accepting one reports
 // "Not available" on its own page rather than at the final confirmation.
 static bool raceMode(UiMode mode){return mode==UiMode::VS||mode==UiMode::GrandPrix||mode==UiMode::TimeTrials||mode==UiMode::Battle;}
 // Mirror shares source physics coordinates with a reflected race camera/input.
 static bool raceEngineClass(UiEngineClass c){return unsigned(c)<=unsigned(UiEngineClass::Mirror);}
 // The retail drivers and the Mii outfits cooked: driver 26 (Retro Rewind's
 // outfit C) when main.cpp finds it cooked (mii_garage.hpp MiiOutfitCount 3).
 static inline bool miiOutfitC=false;
 static bool raceDriver(unsigned driver){return driver<26||(driver==26&&miiOutfitC);}
 static bool raceVehicle(unsigned choice){return choice<12;}
 bool supportsRace()const;
};
// A control keeps its source animation and a stable layout rectangle. Layout
// uses the latter, never the animated bounds, so slide/focus tracks cannot
// move neighbouring controls. Modal underlays retain their own page tags.
enum class UiMenuRole : uint8_t {Content,Background,Header,Footer,Title,Description,Back,Choice,Auxiliary,Name,Statistics,Preview,PreviewLabel,Information,Shade,Dialog,Notice,TitleCard,CupRecord,TimeTrialRecord};
struct UiMenuLayout {
 UiPage page=UiPage::Race;UiMenuRole role=UiMenuRole::Content;
 unsigned group=0;float x=0,y=0,w=400,h=240;bool preserveAspect=false,selected=false;uint8_t columns=0;
};
struct UiQuad {unsigned sprite;float x,y,w,h,alpha=1;uint32_t tint=0xffffffff;bool bottom=false;float u0=0,v0=0,u1=1,v1=1;unsigned movie=~0u;std::array<uint32_t,4> corners{{0xffffffff,0xffffffff,0xffffffff,0xffffffff}};bool additive=false;unsigned vehicleIcon=~0u;uint32_t vehicleColor0=0,vehicleColor1=0xffffffff;bool fontRemap=false;uint32_t fontColor0=0,fontColor1=0xffffffff;bool affine=false;std::array<std::array<float,2>,4> positions{};UiMenuLayout menu{};float screenSlide=0;float titleTransfer=0;float previewFullAlpha=-1;unsigned licensePortrait=~0u;};
struct UiRacer {unsigned driver=0,rank=1,lap=1;bool finished=false;float x=0,z=0;};
// pauseControls: this SD card has the pause controls diagram
// (Renderer::pauseControlsAvailable); without it the pause page leaves out
// the diagram's labels.
struct UiRaceView {std::array<UiRacer,12> racers{};unsigned count=0;unsigned milliseconds=0;bool pauseControls=true;};
// The same command list is consumed by Citro3D and the host layout preview.
struct UiTransitionView;
void composeMenu(const MenuState&,const UiRaceView&,std::vector<UiQuad>&);
void composeMenu(const MenuState&,const UiRaceView&,std::vector<UiQuad>&,const UiTransitionView&);
// The top backdrop is drawn separately before the 3D preview. This returns
// top foreground and the entire bottom page, with bottom flags ready for
// MenuRenderer::draw. Strap/Intro and race output keep their old layout.
void layoutMenuScreens(const MenuState&,const std::vector<UiQuad>& source,
                       std::vector<UiQuad>& top,std::vector<UiQuad>& bottom);
// Allocation size of the actual sprite-index set requested by MenuRenderer.
// Does not read or retain textures; movies and live vehicle icons are excluded.
std::uint32_t uiResidentTextureBytes(const std::vector<UiQuad>&);
// DIAG: the same set as "key KB" pairs (runtime.log).
void uiResidentTextureList(const std::vector<UiQuad>&,char* out,std::size_t size);
std::vector<UiQuad> composeMenu(const MenuState&,const UiRaceView&);
// SKIN-5 (UI/CustomCharacters.cpp FillTTLeaderboardCharacterIcon, SetGhostInfoCharacterIcon):
// the ghost page's record rows and ghost rows show the character face. DIAG A/B off-file
// no-tt-faces.txt (main clears it). uiFaceQuads: the faces in a composed set, and the
// texture bytes of their distinct sprites.
inline bool uiTtFaces=true;
// MODE-7 / MENU-16 (ExpGhostSelect.cpp PULGhostInfo): a Retro Rewind track's ghost page shows the shown
// ghost in RR's ghost info panel above its buttons. DIAG A/B off-file no-ghost-info.txt (main clears it).
inline bool uiRrGhostInfo=true;
// Its license portrait slot (MenuRenderer: slots 0-3 the licenses' Miis, 4 the shown ghost's Mii).
inline constexpr unsigned UiGhostPortraitSlot=4;
// Parity Phase 4 menus, DIAG A/B off-files (main clears them): no-p4-menus.txt restores the
// small settings-page/label items (MENU-8/9/11/12/18/19, HIST-90); no-menu-uicolor.txt the
// retail button border palette (MENU-3, UI/UIColor.cpp).
inline bool uiP4Menus=true,uiMenuUiColor=true;
// Retro Rewind menus on two screens (user, Nov 26: the tile names "look bad", the settings menu "far
// too small and only properly utilizes one screen"). uiRrMainHeadings: the main menu's Retro WFC and
// Retro Rewind Channel tile names at full opacity with the font's own advances (as the baked names),
// the Channel name fitted to its frame. uiRrDualPanel: the settings panel's lower screen lists the
// sub-page's settings as a name and its value; the upper screen shows the focused setting's choices
// and description; Left/Right (or a tap) changes a value at once. DIAG off-files no-rr-main-headings.txt,
// no-rr-dual-panel.txt (main clears them).
inline bool uiRrMainHeadings=true,uiRrDualPanel=true;
// D2 A/B (DIAG no-regs-cups.txt: false): MenuState::regsCups.
inline bool uiRegsCups=true;
// Time Trials on a retail course in Retro Rewind's menus (user, Nov 26: "follow rr"): its own records,
// ghost list, leaderboard and trophies, keyed by CupsConfig::RegsCRC32 (CupsConfig.cpp:375-377,
// GetTrackGhostFolder :386-387), not the base game's staff ghosts or license records (kept as they are).
// DIAG no-rr-regs-tt.txt (uiRrRegsTt false): the base game's retail Time Trials, as before.
inline bool uiRrRegsTt=true;
inline bool rrRegsRecords(unsigned course){return course<32&&RetroMainCount&&uiRrRegsTt;}
// A course with Retro Rewind's Time Trial records (its tracks, arenas, and rrRegsRecords).
inline bool rrRecordsCourse(unsigned course){return course>=32||rrRegsRecords(course);}
unsigned uiFaceQuads(const std::vector<UiQuad>&,std::uint32_t* bytes=nullptr,unsigned* sprites=nullptr);
}
