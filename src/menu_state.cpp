#include <mkw/menu_ui.hpp>
#include <mkw/roster.hpp>
#include <mkw/rr_settings.hpp>
#include <mkw/rr_menu_pages.hpp>
#include <mkw/menu_assets.hpp>
#include <mkw/skins.hpp>
#include <algorithm>
#include <cmath>

namespace mkw {
namespace {
constexpr unsigned KartChoices[]={0,1,2,6,7,8};
constexpr unsigned BikeChoices[]={3,4,5,9,10,11};
// Each row pairs a kart and bike, in the original machine family order.
constexpr unsigned AllVehicleChoices[]={0,3,1,4,2,5,6,9,7,10,8,11};

bool kartsOnly(const MenuState& m){const auto& s=m.selection;return s.mode==UiMode::GrandPrix&&s.engineClass==UiEngineClass::CC50&&(!s.mixedEngineTypes||!m.mixedTypesUnlocked(0));}
bool bikesOnly(const MenuState& m){const auto& s=m.selection;return s.mode==UiMode::GrandPrix&&s.engineClass==UiEngineClass::CC100&&(!s.mixedEngineTypes||!m.mixedTypesUnlocked(1));}

unsigned moveMainMenu(unsigned cursor,const UiInput& key){
 const auto& origin=UiMainMenuControls[cursor];
 if(key.up||key.down){
  // There are two visual rows, with different child counts. Choose the
  // closest child in the other row using original control centers.
  unsigned best=cursor;float distance=1e9f;
  for(unsigned i=0;i<UiMainMenuControls.size();++i){
   const auto& target=UiMainMenuControls[i];
   if(target.y==origin.y)continue;
   const float delta=std::fabs(target.x-origin.x);
   if(delta<distance){distance=delta;best=i;}
  }
  return best;
 }
 const unsigned first=cursor<4?0:4,last=cursor<4?3:6;
 return key.left?(cursor==first?last:cursor-1):(cursor==last?first:cursor+1);
}

void normalize(UiSelection& s){
 if(s.driver>=UiCharacters.size())s.driver=0;
 if(s.vehicle>=12)s.vehicle=0;
 if(!raceCourse(s.course))s.course=0; // retail races 0-31, Retro Rewind tracks from 42
 if(s.battleStage>=MenuState::battleStageCount())s.battleStage=0;
 if(s.license>=4)s.license=0;
 if(s.ledMode>3)s.ledMode=0;
 s.ledBrightness=std::clamp(s.ledBrightness/10,5u,10u)*10;
 s.battleCpu=std::min(s.battleCpu,2u);s.battleVehicles=std::min(s.battleVehicles,2u);
 s.battleCourses=std::min(s.battleCourses,2u);s.battleItems=std::min(s.battleItems,2u);
 if(std::find(std::begin(UiBattleWinCounts),std::end(UiBattleWinCounts),s.battleWins)==std::end(UiBattleWinCounts))s.battleWins=2;
 if(unsigned(s.mode)>unsigned(UiMode::Battle))s.mode=UiMode::GrandPrix;
 if(unsigned(s.engineClass)>unsigned(UiEngineClass::Mirror))s.engineClass=UiEngineClass::CC150;
}

unsigned gridColumn(UiPage page,unsigned slot,unsigned count,unsigned columns){
 // Match the reflowed character row, including profiles with locked choices.
 const unsigned rowStart=(slot/columns)*columns;
 return slot%columns+(page==UiPage::Character?columns-std::min(columns,count-rowStart):0);
}
unsigned moveGrid(UiPage page,unsigned cursor,unsigned count,unsigned columns,const UiInput& key){
 if(count<=1)return 0;
 const bool vertical=key.up||key.down;
 const int direction=(key.up||(!vertical&&key.left))?-1:1;
 const unsigned rows=(count+columns-1)/columns;
 const unsigned column=gridColumn(page,cursor,count,columns),row=cursor/columns;
 const unsigned limit=vertical?rows:columns;
 // Search along one axis only. This preserves spatial navigation and skips the
 // two empty slots preceding the Mii buttons instead of selecting a phantom.
 for(unsigned step=1;step<=limit;++step){
  const unsigned target=(int(vertical?row:column)+int(limit)+direction*int(step))%limit;
  for(unsigned candidate=0;candidate<count;++candidate){
   const unsigned cr=candidate/columns,cc=gridColumn(page,candidate,count,columns);
   if(vertical?(cc==column&&cr==target):(cr==row&&cc==target))return candidate;
  }
 }
 return cursor;
}
}

void MenuState::prepareBattleStages(){
 // Random: a shuffled deck of every arena (Retro Rewind's 40, else the ten
 // retail stages); In Order: the arenas in their cups' order.
 const unsigned n=battleStageCount();
 battleStageIndex=0;for(unsigned i=0;i<n;++i)battleStageDeck[i]=i;
 if(selection.battleCourses==1)for(unsigned k=n;k>1;--k)std::swap(battleStageDeck[k-1],battleStageDeck[cpuRandom.next(k)]);
 selection.battleStage=battleStageDeck[0];
}
void MenuState::nextBattleStage(){selection.battleStage=battleStageDeck[++battleStageIndex%battleStageCount()];}
void MenuState::saveRrSettings(){
 // SettingsPanel::SaveSettings: the page's values into the settings, saved by main.
 rrValuesCommit=true;rrSaveRequested=true;
}
bool MenuState::regsCups()const{
 return uiRegsCups&&RetroCupsOnly&&!rrBattle()&&rr::settings().get(rr::SETTING_TRACKSELECTION)==3;
}
void MenuState::turnCupPage(int direction){
 if(regsCups())return; // no arrows: the eight cups are all shown
 // ExpCupSelect::OnArrowSelect: every button moves two cups (one column);
 // the highlighted button stays and shows the cup two along.
 const int n=int(cupListCount(rrBattle()));
 unsigned& first=rrBattle()?battleCupFirst:cupFirst;
 if(first==~0u)first=0;
 first=unsigned(((int(first)+2*direction)%n+n)%n);
 cupArrow=direction;cupArrowAge=age;
 focusAge=0;unavailable=false;
 uiFocusSelect(*this,cursor);
}
namespace {
bool alphabeticalCups(){return RrCtAlphabeticalCount&&rr::settings().get(rr::SETTING_LAYOUT)==1;}
// The list position of a main custom track, or ~0u.
unsigned alphabeticalPosition(unsigned course){
 for(unsigned p=0;p<RrCtAlphabeticalCount;++p)if(RrCtAlphabetical[p]==course)return p;
 return ~0u;
}
}
unsigned MenuState::cupCourse(unsigned cup,unsigned slot){
 if(alphabeticalCups()&&cup>=RrCtFirstCup&&cup<RaceCupCount){const unsigned p=(cup-RrCtFirstCup)*4+slot;if(p<RrCtAlphabeticalCount)return RrCtAlphabetical[p];}
 return cupFirstCourse(cup)+slot;
}
unsigned MenuState::firstCustomCup(){return RrCtFirstCup;}
unsigned MenuState::courseCupOf(unsigned course){
 if(alphabeticalCups()){const unsigned p=alphabeticalPosition(mainCourse(course));if(p!=~0u)return RrCtFirstCup+p/4;}
 return courseCup(course);
}
unsigned MenuState::courseSlotOf(unsigned course){
 if(alphabeticalCups()){const unsigned p=alphabeticalPosition(mainCourse(course));if(p!=~0u)return p%4;}
 return courseCupSlot(course);
}
void MenuState::prepareVsCourses(){
 vsCourseIndex=0;
 for(unsigned i=0;i<32;++i)vsCourseDeck[i]=i;
 if(RetroMainCount){
  // Retro Rewind (SlotExpansion.cpp VSRaceRandomFix, CupsConfig::RandomizeTrack):
  // 32 different tracks from its cups, each with a random variant; In Order
  // (VSRaceOrderedFix) plays every variant of its cups' tracks in order.
  vsRandom^=age+selection.driver*0x9e3779b9u;
  auto next=[&](unsigned n){vsRandom=vsRandom*1664525u+1013904223u;return (vsRandom>>8)%n;};
  // Random draws by "Track Selection" (SETTING_TRACKSELECTION; PulsarSystem.cpp PULSAR_RETROS/
  // CTS/REGS offline): 0 Retro Tracks (the default) from the retros only, 1 Custom Tracks from
  // the customs only, 2 All Tracks from both, 3 Regular Tracks from the 32 retail tracks.
  const unsigned retroCount=RetroMainCount>RrCtAlphabeticalCount?RetroMainCount-RrCtAlphabeticalCount:RetroMainCount;
  const unsigned pick=rr::settings().get(rr::SETTING_TRACKSELECTION);
  const unsigned poolFirst=pick==0?RetroFirstCourse:pick==1&&retroCount<RetroMainCount?RetroFirstCourse+retroCount:pick==3?0:RetroFirstCourse;
  const unsigned poolCount=pick==0?retroCount:pick==1&&retroCount<RetroMainCount?RetroMainCount-retroCount:pick==3?32:RetroMainCount;
  if(selection.vsCourses==1)for(unsigned i=0;i<32;++i){
   unsigned main=0;bool repeat=true;
   while(repeat){main=poolFirst+next(poolCount);repeat=false;
    for(unsigned j=0;j<i;++j)repeat|=mainCourse(vsCourseDeck[j])==main;}
   vsCourseDeck[i]=courseVariant(main,next(courseVariantCount(main)+1));
  }else{
   // In Order (SlotExpansion.cpp:228-249 VSRaceOrderedFix): from the last chosen track and
   // variant (GetSelected, else GetWinning: here selection.course; before any, the first
   // track), that track's variants from the chosen one, then every variant of each next
   // track in cup order (AdvanceOrderedVSTrack, GetNextCupId offline: every Retro Rewind
   // race cup, the alphabetical layout's order included; the retail cups with Regular
   // Tracks), 32 races.
   const bool regs=pick==3;
   unsigned start=selection.course;
   if(regs?start>=32:!retroCourse(start))start=regs?0:cupCourse(cupAtPosition(0),0);
   const unsigned first=mainCourse(start);unsigned variant=0;
   for(unsigned k=1;k<=courseVariantCount(first);++k)if(courseVariant(first,k)==start)variant=k;
   unsigned cup=regs?first/4:courseCupOf(first),slot=regs?first%4:courseSlotOf(first),n=0;
   for(unsigned guard=0;n<32&&guard<4*AllCupCount;++guard){
    const unsigned track=regs?cup*4+slot:cupCourse(cup,slot);
    if(slot<(regs?4u:cupCourseCount(cup))&&(regs||retroCourse(track))){
     const unsigned count=regs?1u:courseVariantCount(track)+1u;
     for(unsigned v=guard?0u:(variant<count?variant:0u);v<count&&n<32;++v)vsCourseDeck[n++]=courseVariant(track,v);
    }
    if(++slot==4){slot=0;cup=regs?(cup+1)%RetailCupCount:cupAtPosition(cupPosition(cup)+1);}
   }
   for(;n<32;++n)vsCourseDeck[n]=n?vsCourseDeck[0]:start;
  }
  selection.course=vsCourseDeck[0];return;
 }
 if(selection.vsCourses==1){
  vsRandom^=age+selection.driver*0x9e3779b9u;
  for(unsigned n=32;n>1;--n){vsRandom=vsRandom*1664525u+1013904223u;std::swap(vsCourseDeck[n-1],vsCourseDeck[vsRandom%n]);}
 }
 selection.course=vsCourseDeck[0];
}
// License Settings' row in a slot: Change Miis, Erase License, LED, LED Brightness, Speedometer,
// Timer, Dynamic Shadows. With Retro Rewind's data its Race page owns the speedometer (rr_menu_pages.hpp
// rrOverlapResolved): the Speedometer row is left out and the rows after it move up a slot.
unsigned MenuState::licenseRow(unsigned slot)const{return slot>=4&&RetroMainCount&&rrOverlapResolved?slot+1:slot;}
unsigned MenuState::modeCount()const{return RetroMainCount?4u+RrHas200cc+RrHasFeather+(RrHas200cc&&RrHasFeather)+1u:4u;}
unsigned MenuState::rrRowCount()const{
 const unsigned radioCount=rrPageRadioCount(rrPage);
 const unsigned radios=radioCount>rrSubPage*6?std::min(6u,radioCount-rrSubPage*6):0;
 const unsigned scrollerCount=rrPageScrollerCount(rrPage),scrollers=scrollerCount>rrSubPage*2?std::min(2u,scrollerCount-rrSubPage*2):0;
 return radios+scrollers;
}
unsigned MenuState::rrSubPageCount()const{
 return std::max(1u,std::max((rrPageRadioCount(rrPage)+5)/6,(rrPageScrollerCount(rrPage)+1)/2));
}
unsigned MenuState::rrRowSetting(unsigned row,bool* scroller)const{
 const auto& p=rrSettingsPages[std::min(rrPage,RrSettingsPageCount-1)];
 const unsigned radioCount=rrPageRadioCount(rrPage),radios=radioCount>rrSubPage*6?std::min(6u,radioCount-rrSubPage*6):0;
 if(scroller)*scroller=row>=radios;
 return row<radios?rrPageRadio(rrPage,rrSubPage*6+row):p.scrollers[rrSubPage*2+row-radios];
}
unsigned MenuState::rrVisualRow(unsigned row)const{
 const unsigned rows=rrRowCount();
 const unsigned radioCount=rrPageRadioCount(rrPage),radios=radioCount>rrSubPage*6?std::min(6u,radioCount-rrSubPage*6):0;
 if(!uiP4Menus||row<radios||row>=rows)return row;
 return radios+(rows-1-row);
}
unsigned MenuState::rrShownOption(unsigned row)const{
 bool scroller=false;const unsigned index=rr::settingIndex(rr::SettingId(rrRowSetting(row,&scroller)));
 if(index>=rr::SettingCount)return 0;
 return !scroller&&page==UiPage::RrSettingsPanel&&row==cursor&&row==rrHighlightRow?rrHighlight:rrValues[index];
}
unsigned MenuState::variantChoice(unsigned slot)const{return courseVariant(variantCourse,slot);}
void MenuState::nextVsCourse(){selection.course=vsCourseDeck[++vsCourseIndex%32];}
unsigned MenuState::count()const{
 switch(page){
 case UiPage::License:return 4;
 case UiPage::Drift:case UiPage::VSMode:return 3;
 case UiPage::Settings:return settingsCustom?6:SettingsPresetCount+1;
 case UiPage::LicenseSettings:return licenseRow(6)==6?7:6;
 case UiPage::VSRules:return 7;
 case UiPage::BattleRules:return 6;
 case UiPage::Mode:return modeCount()>4?modeCount()-1:4;
 case UiPage::Variant:return std::min(4u,1+courseVariantCount(variantCourse));
 case UiPage::Transmission:return 2;
 // Its pages, then the Region button (SettingsPageSelect: offline, single player).
 case UiPage::RrSettings:return RrSettingsPageCount+1;
 // Its rows, Save, and the page arrows when the page has more than one.
 case UiPage::RrSettingsPanel:return rrRowCount()+1+(rrSubPageCount()>1?2:0);
 // Keys 0-9, backspace, OK.
 case UiPage::EngineKeypad:return 12;
 case UiPage::RrItems:return RrItemButtons;
 case UiPage::EngineClass:return engineUnlocked(3)?4:3;
 case UiPage::Results:return finalRace?1:2;
 case UiPage::MainMenu:return unsigned(UiMainMenuControls.size())+1;
 case UiPage::Character:return unsigned(UiCharacterDrivers.size());
 // Retro Rewind allows every vehicle in battle (BattleExpansion.cpp, "Allow All
 // Vehicles in Battle Mode": IsBattle is false, the kart page is the VS one).
 case UiPage::Vehicle:return selection.mode==UiMode::Battle&&!RetroBattle?2:kartsOnly(*this)||bikesOnly(*this)?6:12;
 case UiPage::TeamConfirm:return 1;
 case UiPage::BattleMode:return 3;
 case UiPage::BattleCup:case UiPage::QuitConfirm:case UiPage::EraseLicense:return 2;
 case UiPage::Cup:return CupsPerPage;
 case UiPage::Course:return std::max(1u,cupCourseCount(courseCupOf(menuCourse())));
 case UiPage::BattleStage:return 5;
 case UiPage::Ghost:return 4;
 case UiPage::Pause:return pauseCount();
 default:return 1;
 }
}

bool MenuState::choiceVisible(unsigned slot)const{
 if(slot>=count())return false;
 switch(page){
 case UiPage::Character:return driverUnlocked(characterDriver(slot))&&raceDriver(characterDriver(slot));
 case UiPage::Vehicle:return vehicleUnlocked(vehicleChoice(slot))&&raceVehicle(vehicleChoice(slot));
 case UiPage::Cup:return cupUnlocked(pageCup(slot));
 case UiPage::EngineClass:return engineUnlocked(slot)&&raceEngineClass(UiEngineClass(slot));
 // Staff Ghost, Expert Staff Ghost (once unlocked), Solo Time Trials.
 // Retro Rewind tracks: the ghost list's shown ghost (its expert and the
 // saved ghosts, GhostManager.cpp) and solo.
 // Retro Rewind tracks: the list's ghost, its Select Ghost toggle (row 1), solo.
 // Retro Rewind tracks (ExpGhostSelect): Run (race the shown ghost), Watch, Alone, the
 // Select Ghost toggle; without ghosts only Alone.
 case UiPage::Ghost:{if(rrRecordsCourse(selection.course))return slot==2||rrGhostCount!=0;const unsigned course=std::min(selection.course,31u);
  // Staff ghost, expert staff ghost, the license's own ghost, solo.
  return slot==3||(slot==2?ownGhostTime(course)!=0:staffGhostTimes[course][slot]&&(slot==0||expertGhostUnlocked(course)));}
 default:return true;
 }
}
unsigned MenuState::visibleChoiceIndex(unsigned slot)const{
 unsigned n=0;for(unsigned i=0;i<slot&&i<count();++i)n+=choiceVisible(i);return n;
}
unsigned MenuState::visibleChoiceCount()const{
 unsigned n=0;for(unsigned i=0;i<count();++i)n+=choiceVisible(i);return n;
}

unsigned MenuState::columns()const{
 switch(page){
 case UiPage::License:case UiPage::MainMenu:return 2;
 case UiPage::Character:case UiPage::Cup:return 4;
 case UiPage::RrSettings:return 3;case UiPage::EngineKeypad:return 3;
 case UiPage::Vehicle:return kartsOnly(*this)||bikesOnly(*this)?1:2;
 case UiPage::BattleCup:return 2;
 default:return 1;
 }
}

unsigned MenuState::characterDriver(unsigned slot)const{
 return UiCharacterDrivers[std::min(slot,unsigned(UiCharacterDrivers.size()-1))];
}

unsigned MenuState::vehicleChoice(unsigned slot)const{
 if(selection.mode==UiMode::Battle&&!RetroBattle)return slot?3:0;
 if(kartsOnly(*this))return KartChoices[std::min(slot,5u)];
 if(bikesOnly(*this))return BikeChoices[std::min(slot,5u)];
 return AllVehicleChoices[std::min(slot,11u)];
}

unsigned MenuState::vehicleSlot(unsigned choice)const{
 const unsigned limit=selection.mode==UiMode::Battle&&!RetroBattle?2:kartsOnly(*this)||bikesOnly(*this)?6:12;
 for(unsigned i=0;i<limit;++i)if(vehicleChoice(i)==choice)return i;
 return 0;
}

unsigned MenuState::engineClassMovie(unsigned slot)const{
 slot=std::min(slot,3u);
 return selection.mixedEngineTypes&&slot<2&&mixedTypesUnlocked(slot)?slot+4:slot;
}

bool MenuState::driverUnlocked(unsigned driver)const{
 // Mii Outfit C (driver 26) opens with outfit A: Retro Rewind adds no unlock for it.
 const unsigned id=driver<StarterDrivers.size()?StarterDrivers[driver].character:driver==26?24:driver;
 return driver<27&&licenseCharacterUnlocked(unlocks(),id);
}
bool MenuState::vehicleUnlocked(unsigned choice)const{
 constexpr unsigned base[]={0,3,6,18,21,24,9,12,15,27,30,33};
 return choice<12&&selection.driver<27&&licenseVehicleUnlocked(unlocks(),base[choice]+driverWeight());
}
bool MenuState::cupUnlocked(unsigned cup)const{
 // Retro Rewind opens every cup from the start; its battle cups are battle's.
 if(battleCup(cup))return selection.mode==UiMode::Battle;
 if(cup>=RaceCupCount)return false;
 if(RaceCupCount>RetailCupCount)return true;
 if(selection.mode==UiMode::GrandPrix)return licenseCupUnlocked(unlocks(),cup,unsigned(selection.engineClass));
 // SectionParams::IsCupUnlockedInOneCC, USA805cd9d4.
 for(unsigned cc=0;cc<4;++cc)if(licenseCupUnlocked(unlocks(),cup,cc))return true;
 return false;
}
bool MenuState::supportsRace()const{
 // Browsing a retail menu does not silently change the chosen race rules or
 // substitute a different character/machine when that runtime is unavailable.
 const bool arena=selection.mode==UiMode::Battle;
 return (!arena||(selection.battleStage<battleStageCount()&&(RetroBattle||selection.vehicle==0||selection.vehicle==3)))&&(!kartsOnly(*this)||(selection.vehicle<3||(selection.vehicle>=6&&selection.vehicle<9)))&&
  (!bikesOnly(*this)||(selection.vehicle>=3&&selection.vehicle<6)||selection.vehicle>=9)&&
  driverUnlocked(selection.driver)&&vehicleUnlocked(selection.vehicle)&&(selection.driver<24||selection.miiSelected)&&
  (selection.mode!=UiMode::GrandPrix||engineUnlocked(unsigned(selection.engineClass)))&&
  (arena||(selection.mode==UiMode::VS&&selection.vsCourses)||cupUnlocked(courseCupOf(selection.course)))&&raceMode(selection.mode)&&(selection.mode!=UiMode::GrandPrix||raceEngineClass(selection.engineClass))&&(!selection.teams||selection.mode==UiMode::VS||arena)&&raceDriver(selection.driver)&&raceVehicle(selection.vehicle)&&(arena||raceCourse(selection.course));
}

void MenuState::confirmRaceMii(unsigned weight,unsigned character){
 if(selectRaceMiiRequest<24||selectRaceMiiRequest>26||weight>2)return;
 selection.driver=unsigned(selectRaceMiiRequest);selectRaceMiiRequest=-1;
 selection.miiWeight=weight;selection.miiCharacter=character;selection.miiSelected=true;
 cpuRoster.characters(selection.driver,unlocks(),cpuRandom,weight);
 // Retro Rewind's Extended Teams skip the red/blue page (CharacterSelect_LoadNextPage):
 // VS only (ExtendedTeamSelectMisc.cpp:62-91 IsExtendedTeamVSSelected); team battle keeps it. The page's frame
 // count mixes into the team draw: a session's first team is not always Red.
 if(selection.teams&&!(RetroMainCount&&selection.mode==UiMode::VS)){vsRandom=(vsRandom^age)*1664525u+1013904223u;selection.humanTeam=RaceTeam((vsRandom>>16)&1);enter(UiPage::TeamConfirm);}
 else enter(UiPage::Vehicle);
}

void MenuState::toggleSetting(unsigned row){
 // Old 3DS: every setting is fixed (Texture Quality Low, Bloom Off, Opponent
 // Detail Low, 800px Mode Off, CRT Off).
 if(old3dsSettings){unavailable=true;return;}
 switch(row){
 case 0:settings.textureQuality=settings.textureQuality?0:1;break;
 case 1:settings.bloom=!settings.bloom;break;
 case 2:settings.opponentDetail=settings.opponentDetail?0:1;break;
 // 800px Mode and the CRT look are independent (CRT works at 400px too, user Nov 26).
 case 3:settings.wide800=!settings.wide800;break;
 // Row 4, the Minimap's 30/60fps: removed Nov 26, back Nov 27 (user), 60fps in every preset.
 case 4:settings.minimap60=!settings.minimap60;break;
 case 5:settings.crt=!settings.crt;break;
 default:break;
 }
}
void MenuState::chooseSettingsPreset(unsigned row){
 if(row>=SettingsPresetCount){
  // Custom: every option on its own page, from its first row.
  enter(UiPage::Settings);settingsCustom=true;cursor=0;uiFocusReset(*this);return;
 }
 // Old 3DS keeps its fixed values (Performance's, with Low textures and opponents).
 if(old3dsSettings){unavailable=row!=0;return;}
 // A preset sets the options; the race lower screen's remembered view (standingsView) is not one of them.
 const bool view=settings.standingsView;settings=settingsPreset(row);settings.standingsView=view;
}
void MenuState::advance(unsigned ticks){age+=ticks;focusAge+=ticks;uiFocusAdvance(*this,ticks);}

void MenuState::enter(UiPage next){
 if((next==UiPage::VSRules||next==UiPage::BattleRules)&&!rulePage())rulesEntry=selection;
 normalize(selection);
 page=next;age=focusAge=0;unavailable=false;cursor=0;settingsCustom=false;rrHighlightRow=~0u;
 if(next==UiPage::MainMenu||next==UiPage::Mode)pauseLeftRace=false;
 // Settings opens on the preset these values are (Custom when none).
 if(page==UiPage::Settings)cursor=settingsPresetOf(settings);
 switch(page){
 case UiPage::Title:{
  // Retail 806098c0..9990: any occupied license's completion bit56
  // enables five alternate pictures; reject the immediately preceding one.
  bool alternate=false;
  for(unsigned i=0;i<4;++i)alternate|=licenseOccupied[i]&&licenseCompleted(licenseUnlocks[i],56);
  titleArtwork=0;
  if(alternate){
   do{titleRandom^=titleRandom<<13;titleRandom^=titleRandom>>17;titleRandom^=titleRandom<<5;
      titleArtwork=1+titleRandom%5;}while(titleArtwork==lastTitleArtwork);
   lastTitleArtwork=titleArtwork;
  }
  break;
 }

 case UiPage::License:cursor=selection.license;break;
 case UiPage::Mode:cursor=unsigned(selection.mode);if(selection.mode==UiMode::TimeTrials&&selection.ttMode&&modeCount()>4)cursor=3+selection.ttMode;break;
 case UiPage::EngineClass:cursor=engineUnlocked(unsigned(selection.engineClass))?unsigned(selection.engineClass):2;if(RetroMainCount)selection.mixedEngineTypes=true;break;
 case UiPage::VSMode:cursor=selection.teams?1:0;break;
 case UiPage::BattleMode:cursor=selection.coinRunners?1:0;break;
 case UiPage::Character:
  for(unsigned i=0;i<UiCharacterDrivers.size();++i)if(characterDriver(i)==selection.driver){cursor=i;break;}
  break;
 case UiPage::Vehicle:cursor=vehicleSlot(selection.vehicle);break;
 case UiPage::Drift:cursor=selection.automatic?0:1;break;
 case UiPage::Cup:if(rrBattle()){
  // ExtCupSelectCupInitSelf with CupsConfig::GetNextCupId's battle branch:
  // shown first from a race cup, button i holds battle cup
  // (idx - first battle idx + (i - button) + count) % count in u32
  // arithmetic, idx = 8 + the race cup's list position (PULSARCUPID_FIRSTCT
  // with button 0 before any cup was chosen). The list then stays consecutive.
  const unsigned n=BattleCupCount,cup=courseCupOf(menuCourse()),b=std::min(cupButton,7u);
  if(battleCupFirst==~0u){
   const std::uint32_t idx=8u+(cupFirst==~0u?0u:(cupFirst+b)%CupListCount);
   battleCupFirst=std::uint32_t(idx-RaceCupCount-b+n)%n;
   if(pageCup(b)!=cup)selection.battleStage=cupFirstCourse(pageCup(b))-RetroArenaFirst;
  }else if(pageCup(b)!=cup){
   unsigned found=~0u;for(unsigned k=0;k<8;++k)if(pageCup(k)==cup){found=k;break;}
   if(found!=~0u)cupButton=found;else battleCupFirst=(cupPosition(cup,true)+n-b)%n;
  }
  cursor=std::min(cupButton,7u);break;
 }else if(regsCups()){
  // ExtCupSelectCupInitSelf with the regs branch: button i holds cup (selected + i - button) % 8,
  // which ToggleCTs leaves at the first cup and button 0 coming from a Retro Rewind cup.
  if(selection.course<32)cupButton=retailCupPosition(courseCup(selection.course));else cupButton=0;
  cursor=cupButton;break;
 }else{
  // ExtCupSelectCupInitSelf: the buttons around the last chosen cup, on the
  // button it was chosen from. Retro Rewind opens on its first cup.
  const unsigned n=CupListCount,cup=courseCupOf(selection.course);
  if(cupFirst==~0u&&RetroCupsOnly&&selection.course<32){cupFirst=0;cupButton=0;}
  else if(cupFirst==~0u||pageCup(std::min(cupButton,7u))!=cup){
   unsigned found=~0u;for(unsigned k=0;k<8&&cupFirst!=~0u;++k)if(pageCup(k)==cup){found=k;break;}
   if(found!=~0u)cupButton=found;else cupFirst=(cupPosition(cup)+n-std::min(cupButton,7u))%n;
  }
  cursor=std::min(cupButton,7u);break;
 }
 // VariantSelect::OnActivate: the variant last chosen for this track
 // (CupsConfig lastVariantIdxByTrack, kept for the session; 0 at first).
 case UiPage::Variant:cursor=variantCourse<lastVariant.size()?std::min(unsigned(lastVariant[variantCourse]),count()-1):0;break;
 case UiPage::Transmission:cursor=selection.transmission==rr::TRANSMISSION_OUTSIDE?0:1;break;
 case UiPage::RrSettingsPanel:rrSubPage=std::min(rrSubPage,rrSubPageCount()-1);cursor=rrRowCount();break;
 // CustomEngineClassPage::OnActivate: the box starts with the saved class
 // (150 when unset), the cursor on 1.
 case UiPage::EngineKeypad:{cursor=1;unsigned cc=rr::settings().customEngineClass;if(cc<100||cc>9999)cc=150;
  keypadValue=cc;keypadDigits=cc>=1000?4:3;break;}
 case UiPage::Course:cursor=courseSlotOf(menuCourse());break;
 case UiPage::BattleCup:cursor=selection.battleStage/5;break;
 case UiPage::BattleStage:cursor=selection.battleStage%5;break;
 // ExpGhostSelect::OnActivate -> Reset (and Ghosts::Mgr's): no ghost marked.
 case UiPage::Ghost:cursor=rrRecordsCourse(selection.course)?(ghostChoice==1&&rrGhostCount?(watchGhost?1:0):2):ghostChoice==1?0:ghostChoice==2?1:ghostChoice==3?2:3;rrGhostSel.reset();
  if(rrRecordsCourse(selection.course)&&cursor==1)cursor=0;break;
 case UiPage::EraseLicense:case UiPage::QuitConfirm:cursor=1;break;
 default:break;
 }
 if(!choiceVisible(cursor))for(unsigned i=0;i<count();++i)if(choiceVisible(i)){cursor=i;break;}
 uiFocusReset(*this);
}

UiAction MenuState::input(UiInput key){
 normalize(selection);
 if(page==UiPage::Unlock){if(key.accept)unlockNextRequested=true;return UiAction::None;}
 // The license screen's Settings button is slot 4, past its four licenses
 // (count()): keep it, or the cursor drops to license 3 the next frame.
 if(cursor!=auxiliarySlot())cursor=std::min(cursor,count()-1);
 // HandleDeselect: a radio row left by the cursor drops its highlight (it starts on the
 // chosen option again when the cursor comes back).
 if(page!=UiPage::RrSettingsPanel||cursor!=rrHighlightRow)rrHighlightRow=~0u;
 if(page==UiPage::Race){if(key.start)enter(UiPage::Pause);return UiAction::None;}
 if(page==UiPage::Pause&&(key.start||key.back)){enter(UiPage::Race);return UiAction::ResumeRace;}
 // The stylus highlights the button under it, as the Wii pointer does.
 if(key.point!=~0u&&key.point!=cursor&&(key.point==auxiliarySlot()||choiceVisible(key.point))){
  const unsigned previousCursor=cursor;
  if(key.point==auxiliarySlot())auxiliaryReturnCursor=cursor;
  cursor=key.point;focusAge=0;uiFocusSelect(*this,previousCursor);unavailable=false;rrHighlightRow=~0u;
 }
 if(key.back){
  switch(page){
  case UiPage::Intro:enter(UiPage::Title);break;
  case UiPage::License:titleLicense=cursor;enter(UiPage::Title);break;
  case UiPage::MainMenu:enter(UiPage::License);break;
  case UiPage::Settings:
   // Custom's page goes back to the presets, with Custom (or the preset its
   // values now make) chosen.
   if(settingsCustom){enter(UiPage::Settings);uiFocusReset(*this);break;}
   enter(UiPage::License);cursor=auxiliarySlot();uiFocusReset(*this);break;
  case UiPage::RecordsGeneral:case UiPage::RecordsFavorites:case UiPage::RecordsOther:enter(UiPage::LicenseSettings);break;
  case UiPage::EraseLicense:enter(UiPage::LicenseSettings);cursor=1;uiFocusReset(*this);break;
  case UiPage::LicenseSettings:enter(UiPage::MainMenu);cursor=7;uiFocusReset(*this);break;
  case UiPage::Mode:enter(UiPage::MainMenu);break;
  case UiPage::EngineClass:case UiPage::VSMode:case UiPage::BattleMode:enter(UiPage::Mode);break;
  case UiPage::Character:
   enter(selection.mode==UiMode::GrandPrix?UiPage::EngineClass:selection.mode==UiMode::VS?UiPage::VSMode:selection.mode==UiMode::Battle?UiPage::BattleMode:UiPage::Mode);break;
  case UiPage::TeamConfirm:enter(UiPage::Character);break;
  case UiPage::Vehicle:enter(selection.teams&&!(RetroMainCount&&selection.mode==UiMode::VS)?UiPage::TeamConfirm:UiPage::Character);break;
  case UiPage::BattleRules:case UiPage::VSRules:enter(rulesReturn);cursor=auxiliarySlot();uiFocusReset(*this);break;
  case UiPage::DriftHelp:enter(UiPage::Drift);cursor=2;uiFocusReset(*this);break;
  case UiPage::Drift:enter(RetroMainCount?UiPage::Transmission:UiPage::Vehicle);break;
  case UiPage::Cup:case UiPage::BattleCup:enter(UiPage::Drift);break;
  case UiPage::Course:enter(UiPage::Cup);break;
  case UiPage::Variant:enter(UiPage::Course);cursor=courseSlotOf(variantCourse);uiFocusReset(*this);break;
  case UiPage::Transmission:enter(UiPage::Vehicle);break;
  case UiPage::RrSettings:enter(UiPage::Mode);cursor=auxiliarySlot();uiFocusReset(*this);break;
  // VariantSelect/SettingsPanel::OnBackPress: Back saves the page's values.
  case UiPage::RrSettingsPanel:{const unsigned shown=rrPage;saveRrSettings();enter(UiPage::RrSettings);cursor=shown;uiFocusReset(*this);break;}
  // CustomItemPage::OnBackPress: back to the page select (the bitfield is
  // already set; main saves it).
  case UiPage::RrItems:rrItemsSaveRequested=true;enter(UiPage::RrSettings);cursor=RrItemsPage;uiFocusReset(*this);break;
  case UiPage::EngineKeypad:
   // CustomEngineClassPage::OnBackPress: B first removes a digit.
   if(keypadDigits){keypadValue/=10;--keypadDigits;focusAge=0;break;}
   enter(keypadReturn);cursor=0;uiFocusReset(*this);break;
  case UiPage::BattleStage:enter(UiPage::BattleCup);break;
  case UiPage::Ghost:if(courseVariantCount(mainCourse(selection.course))){variantCourse=mainCourse(selection.course);enter(UiPage::Variant);break;}enter(UiPage::Course);break;
  case UiPage::Confirm:case UiPage::Error:
   if((selection.mode==UiMode::VS&&selection.vsCourses)||(selection.mode==UiMode::Battle&&selection.battleCourses)){enter(UiPage::Drift);break;}
   if(selection.mode==UiMode::VS&&courseVariantCount(mainCourse(selection.course))){variantCourse=mainCourse(selection.course);enter(UiPage::Variant);break;}
   enter(selection.mode==UiMode::GrandPrix?UiPage::Cup:selection.mode==UiMode::Battle&&!RetroBattle?UiPage::BattleStage:selection.mode==UiMode::TimeTrials?UiPage::Ghost:UiPage::Course);break;
  case UiPage::QuitConfirm:enter(UiPage::Pause);cursor=pauseQuitSlot();break;
  default:break;
  }
  return UiAction::None;
 }
 // Retro Rewind's ghost list (GhostSelect sheets): left/right show the next or
 // previous ghost (the page's SheetSelectControl, whatever button is selected);
 // START stars it as the mode's favourite or clears the star (ExpGhostSelect::OnStartPress).
 if(page==UiPage::Ghost&&rrRecordsCourse(selection.course)&&rrGhostCount){
  if(key.left||key.right){rrGhostSheet=(rrGhostSheet+(key.left?rrGhostCount-1:1))%rrGhostCount;focusAge=0;return UiAction::None;}
  if(key.start){rrFavGhost=rrFavGhost==int(rrGhostSheet)?-1:int(rrGhostSheet);rrFavChanged=true;focusAge=0;return UiAction::None;}
 }
 // Y on a ghost's row watches its replay; A races it.
 if(key.switchType&&page==UiPage::Ghost){
  if(rrRecordsCourse(selection.course)){if(cursor<=1&&rrGhostCount){ghostChoice=1;watchGhost=true;enter(UiPage::Confirm);}return UiAction::None;}
  if(cursor>=3||!choiceVisible(cursor))return UiAction::None;
  ghostChoice=cursor+1;watchGhost=true;enter(UiPage::Confirm);return UiAction::None;
 }
 if(key.switchType&&page==UiPage::EngineClass&&!RetroMainCount){
  if(!mixedTypesUnlocked(0)&&!mixedTypesUnlocked(1))return UiAction::None;
  // GPClassSelect::OnStartPress (USA 80825168) uses one toggle for both
  // unlocked classes. The current highlighted class does not limit it.
  selection.mixedEngineTypes=!selection.mixedEngineTypes;
  focusAge=0;unavailable=false;
  return UiAction::None;
 }
 if(page==UiPage::LicenseSettings&&cursor>=2&&cursor<count()&&(key.left||key.right)){
  const unsigned row=licenseRow(cursor);
  if(row==2)selection.ledMode=(selection.ledMode+(key.left?3:1))%4;
  else if(row==3)selection.ledBrightness=unsigned(std::clamp(int(selection.ledBrightness)+(key.left?-10:10),50,100));
  else if(row==4)selection.speedometer=!selection.speedometer;
  else if(row==5)selection.raceTimer=(selection.raceTimer+(key.left?2:1))%3;
  else if(row==6){if(old3dsSettings)unavailable=true;else selection.dynamicShadows=!selection.dynamicShadows;}
  focusAge=0;return UiAction::None;
 }
 // Custom's rows are two-way choices: left, right and A switch them. The
 // preset rows take only A.
 if(page==UiPage::Settings&&(key.left||key.right)){if(settingsCustom){toggleSetting(cursor);focusAge=0;}return UiAction::None;}
 if(rulePage()&&(key.left||key.right)&&cursor<ruleOkRow()){
  if(page==UiPage::BattleRules){
   if(cursor==4){unsigned i=0;while(i+1<std::size(UiBattleWinCounts)&&UiBattleWinCounts[i]!=selection.battleWins)++i;
    selection.battleWins=UiBattleWinCounts[(i+std::size(UiBattleWinCounts)+(key.left?-1:1))%std::size(UiBattleWinCounts)];
   }else{unsigned* values[]={&selection.battleCpu,&selection.battleVehicles,&selection.battleCourses,&selection.battleItems};
    auto& value=*values[cursor];value=(value+3+(key.left?-1:1))%3;}
   focusAge=0;return UiAction::None;
  }
  if(cursor==5){
   unsigned i=0;while(i+1<std::size(UiVsRaceCounts)&&UiVsRaceCounts[i]!=selection.vsRaces)++i;
   selection.vsRaces=UiVsRaceCounts[(i+std::size(UiVsRaceCounts)+(key.left?-1:1))%std::size(UiVsRaceCounts)];focusAge=0;return UiAction::None;
  }
  unsigned* values[]={&selection.vsClass,&selection.vsCpu,&selection.vsVehicles,&selection.vsCourses,&selection.vsItems,&selection.vsRaces};
  const unsigned counts[]={4,3,3,3,4,32};
  const unsigned base=cursor==5?1:0;auto& value=*values[cursor];
  value=base+(value-base+counts[cursor]+(key.left?-1:1))%counts[cursor];
  focusAge=0;return UiAction::None;
 }
 // Retro Rewind's cup page (ExpCupSelect.cpp): buttons two to a column;
 // past the first or last column the arrows move the cups a column.
 if(page==UiPage::Cup&&key.scroll){turnCupPage(key.scroll);return UiAction::None;}
 // Retro Rewind (Driver/CustomCharacters.cpp PageAfterControlUpdate): L and
 // R cycle the hovered retail driver's skin slots (0, the retail look, too).
 if(page==UiPage::Character&&key.skin){
  const unsigned driver=characterDriver(cursor);
  if(cursor<UiCharacterDrivers.size()&&driver<24&&driverUnlocked(driver)){
   auto& slot=selection.skins[driver];
   const auto next=std::uint8_t(skinNextSlot(UiCharacters[driver].retailId,slot,key.skin));
   if(skinsLocked){if(next!=slot)unavailable=true;}
   else slot=next;
  }
  return UiAction::None;
 }
 if(page==UiPage::Cup&&(key.left||key.right||key.up||key.down)&&cursor<8){
  const unsigned previousCursor=cursor;
  if(key.up||key.down)cursor^=1;
  // Regular Tracks: the retail page's distance function wraps the row (CupSelectDistanceFunc
  // turns wrapping off only with custom cups).
  else if(key.left){if(cursor<2){if(!regsCups()){turnCupPage(-1);return UiAction::None;}cursor+=6;}else cursor-=2;}
  else{if(cursor>=6){if(!regsCups()){turnCupPage(1);return UiAction::None;}cursor-=6;}else cursor+=2;}
  focusAge=0;uiFocusSelect(*this,previousCursor);unavailable=false;
  if(!key.accept)return UiAction::None;
 }
 // Retro Rewind's Single Player page: Grand Prix, the Time Trials row
 // split in two (150cc, 200cc TTs), VS, Battle; Settings at the corner.
 if(page==UiPage::Mode&&modeCount()>4&&(key.left||key.right||key.up||key.down)){
  const unsigned previousCursor=cursor,aux=auxiliarySlot(),row=cursor==4?1:cursor;
  if(cursor==aux){if(key.down||key.left)cursor=std::min(auxiliaryReturnCursor,aux-1);}
  else if(key.up||key.down){
   if(key.up&&row==0){auxiliaryReturnCursor=cursor;cursor=aux;}
   else{const unsigned next=(row+(key.up?3:1))%4;cursor=next==1?(cursor==4?4:1):next;}
  }else if(row==1&&!(key.right&&cursor==4))cursor=cursor==1?4:1;
  else if(key.right){auxiliaryReturnCursor=cursor;cursor=aux;}
  if(cursor!=previousCursor)focusAge=0;
  uiFocusSelect(*this,previousCursor);unavailable=false;
  if(!key.accept)return UiAction::None;
 }
 // Retro Rewind's settings panel: left and right move a radio row's highlight
 // (RadioButtonControl; A chooses it) and change a scroller's value (UpDownControl);
 // on the arrows they turn its sub-pages.
 if(page==UiPage::RrSettingsPanel&&(key.left||key.right)&&cursor<rrRowCount()){
  bool scroller=false;const unsigned id=rrRowSetting(cursor,&scroller),index=rr::settingIndex(rr::SettingId(id));
  if(index<rr::SettingCount){const unsigned n=rr::settingDefs[index].optionCount;
   // The two-screen panel (uiRrDualPanel) shows one value a row: a radio row changes at once too.
   if(scroller||uiRrDualPanel){rrValues[index]=std::uint8_t((rrValues[index]+n+(key.left?n-1:1))%n);rrHighlightRow=~0u;}
   else{const unsigned shown=rrShownOption(cursor);rrHighlightRow=cursor;rrHighlight=std::uint8_t((shown+n+(key.left?n-1:1))%n);}}
  focusAge=0;return UiAction::None;
 }
 if(page==UiPage::RrSettingsPanel&&(key.left||key.right)&&cursor>=rrRowCount()){
  const unsigned previousCursor=cursor,save=rrRowCount();
  if(rrSubPageCount()>1)cursor=cursor==save?(key.left?save+1:save+2):cursor==save+1?(key.left?save+2:save):(key.left?save:save+1);
  if(cursor!=previousCursor)focusAge=0;
  uiFocusSelect(*this,previousCursor);return UiAction::None;
 }
 if(page==UiPage::EngineKeypad&&(key.left||key.right||key.up||key.down)){
  // RegisterFriendKeyboard: 1 2 3 and backspace, 4 5 6, 7 8 9 and OK, 0.
  static constexpr int cx[12]={1,0,1,2,0,1,2,0,1,2,3,3},cy[12]={3,0,0,0,1,1,1,2,2,2,0,2};
  const unsigned previousCursor=cursor;const unsigned at=std::min(cursor,11u);
  const bool vertical=key.up||key.down;const int dir=key.up||key.left?-1:1;
  for(int step=1;step<=4;++step){
   const int x=vertical?cx[at]:(cx[at]+dir*step+8)%4,y=vertical?(cy[at]+dir*step+8)%4:cy[at];
   unsigned found=~0u;for(unsigned k=0;k<12;++k)if(cx[k]==x&&cy[k]==y)found=k;
   if(found!=~0u){cursor=found;break;}
  }
  if(cursor!=previousCursor)focusAge=0;
  uiFocusSelect(*this,previousCursor);if(!key.accept)return UiAction::None;
 }
 // Custom Items: the nearest button in the pressed direction.
 if(page==UiPage::RrItems&&(key.left||key.right||key.up||key.down)){
  const unsigned previousCursor=cursor;
  cursor=RrItemMoves[key.up?0:key.down?1:key.left?2:3][std::min(cursor,RrItemButtons-1)];
  if(cursor!=previousCursor)focusAge=0;
  uiFocusSelect(*this,previousCursor);if(!key.accept)return UiAction::None;
 }
 if(page==UiPage::EngineClass&&RetroMainCount&&(key.up||key.down)){std::swap(key.up,key.down);}
 if(key.up||key.down||key.left||key.right){
  const unsigned previousCursor=cursor;
  const unsigned auxiliary=auxiliarySlot();
  const bool hasAuxiliary=auxiliary!=~0u;
  const bool topRow=page==UiPage::License?cursor<2:page==UiPage::MainMenu?cursor<4:cursor==0;
  const bool rightEdge=page==UiPage::License?cursor%2==1:page==UiPage::MainMenu?(cursor==3||cursor==6):true;
  if(page==UiPage::Character||page==UiPage::Vehicle||page==UiPage::Cup||page==UiPage::EngineClass||page==UiPage::Ghost||page==UiPage::RrSettings){
   std::array<unsigned,UiCharacterDrivers.size()> visible{};unsigned n=0,current=0;
   for(unsigned i=0;i<count()&&n<visible.size();++i)if(choiceVisible(i)){if(i==cursor)current=n;visible[n++]=i;}
   if(n){
    unsigned next=0;
    if(columns()==1){const int step=key.up||(!key.down&&key.left)?-1:1;next=(int(current)+int(n)+step)%n;}
    else next=moveGrid(page,current,n,columns(),key);
    cursor=visible[next];
   }
  }else if(hasAuxiliary&&cursor==auxiliary){
   // The license screen's Settings button sits above and right of the
   // licenses: only Down or Left lead back to them, so a held Up/Right
   // (direction repeat) stays on the button instead of bouncing off it.
   if(page!=UiPage::License||key.down||key.left)cursor=std::min(auxiliaryReturnCursor,auxiliary-1);
  }else if(hasAuxiliary&&((key.up&&topRow)||(key.right&&rightEdge))){
   auxiliaryReturnCursor=cursor;cursor=auxiliary;
  }else if(page==UiPage::MainMenu)cursor=moveMainMenu(cursor,key);
  else if(page==UiPage::RrSettingsPanel){
   // Up/down in the panel's top-to-bottom order (rrVisualRow), wrapping as before.
   const int step=key.up||(!key.down&&key.left)?-1:1;
   cursor=rrVisualRow(unsigned((int(rrVisualRow(cursor))+int(count())+step)%int(count())));
  }else if(columns()==1){
   // Horizontal input also traverses a one-column control group, as it does
   // when navigating the same controls with the Wii controller sideways.
   const int step=key.up||(!key.down&&key.left)?-1:1;
   const unsigned controls=hasAuxiliary?auxiliary:count();
   cursor=(int(cursor)+int(controls)+step)%controls;
  }else cursor=moveGrid(page,cursor,hasAuxiliary?auxiliary:count(),columns(),key);
  if(cursor!=previousCursor)focusAge=0;
  uiFocusSelect(*this,previousCursor);unavailable=false;
 }
 if(!key.accept&&!(key.start&&(page==UiPage::Title||page==UiPage::Strap||page==UiPage::Intro)))return UiAction::None;
 // Corner destinations are handled separately from the grid: never turn
 // a settings/help activation into a license choice or manual-drift selection.
 if(cursor==auxiliarySlot()){
  if(page==UiPage::MainMenu)enter(UiPage::LicenseSettings);
  // Old 3DS: every setting is fixed, so the page has nothing to change.
  else if(page==UiPage::License){if(old3dsSettings)unavailable=true;else enter(UiPage::Settings);}
  else if(page==UiPage::Drift)enter(UiPage::DriftHelp);
  else if(page==UiPage::VSMode||page==UiPage::BattleMode){rulesReturn=page;enter(page==UiPage::BattleMode?UiPage::BattleRules:UiPage::VSRules);}
  // Retro Rewind's Settings1P button: its settings page select (offline).
  else if(page==UiPage::Mode){enter(UiPage::RrSettings);}
  else unavailable=true;
  return UiAction::None;
 }
 switch(page){
 case UiPage::Strap:enter(introMovie?UiPage::Intro:UiPage::Title);break;
 case UiPage::Intro:enter(UiPage::Title);break;
 case UiPage::Title:enter(UiPage::License);if(titleLicense<4)cursor=titleLicense;uiFocusReset(*this);break;
 case UiPage::License:selection.license=cursor;enter(UiPage::MainMenu);break;
 // The Wii's page held GameCube rumble, Wi-Fi and Channel installation;
 // this one holds the port's whole-game options instead.
 case UiPage::Settings:if(settingsCustom)toggleSetting(cursor);else chooseSettingsPreset(cursor);break;
 case UiPage::RecordsGeneral:enter(UiPage::RecordsFavorites);break;
 case UiPage::RecordsFavorites:enter(UiPage::RecordsOther);break;
 case UiPage::RecordsOther:enter(UiPage::RecordsGeneral);break;
 case UiPage::LicenseSettings:{
  const unsigned row=licenseRow(cursor);
  if(row==0)editLicenseRequest=int(selection.license);
  else if(row==1)enter(UiPage::EraseLicense);
  else if(row==2)selection.ledMode=(selection.ledMode+1)%4;
  else if(row==3)selection.ledBrightness=selection.ledBrightness>=100?50:selection.ledBrightness+10;
  else if(row==4)selection.speedometer=!selection.speedometer;
  else if(row==5)selection.raceTimer=(selection.raceTimer+1)%3;
  // Old 3DS: Dynamic Shadows stays Off.
  else if(row==6){if(old3dsSettings)unavailable=true;else selection.dynamicShadows=!selection.dynamicShadows;}
  break;}
 case UiPage::EraseLicense:if(cursor==0){eraseLicenseRequest=int(selection.license);enter(UiPage::License);}else{enter(UiPage::LicenseSettings);cursor=1;uiFocusReset(*this);}break;
 case UiPage::MainMenu:if(cursor==0)enter(UiPage::Mode);else unavailable=true;break;
 case UiPage::Mode:
  // ExpSinglePlayer::OnButtonClick: the second TT button is 200cc (or 150cc
  // Feather without 200cc); with both, 150 Feather and 200 Feather follow.
  if(cursor>3){selection.mode=UiMode::TimeTrials;selection.ttMode=RrHas200cc&&RrHasFeather?cursor-3:RrHas200cc?1:2;selection.teams=false;enter(UiPage::Character);break;}
  if(!raceMode(UiMode(cursor))){unavailable=true;break;}
  if(UiMode(cursor)==UiMode::TimeTrials)selection.ttMode=0;
  selection.mode=UiMode(cursor);selection.teams=false;
  if(selection.mode==UiMode::GrandPrix)selection.engineClass=UiEngineClass::CC50;
  enter(selection.mode==UiMode::GrandPrix?UiPage::EngineClass:selection.mode==UiMode::VS?UiPage::VSMode:selection.mode==UiMode::Battle?UiPage::BattleMode:UiPage::Character);break;
 case UiPage::EngineClass:
  if(!engineUnlocked(cursor)||!raceEngineClass(UiEngineClass(cursor))){unavailable=true;break;}
  selection.engineClass=UiEngineClass(cursor);enter(UiPage::Character);break;
 case UiPage::BattleRules:case UiPage::VSRules:
  // Retro Rewind's offline VS Class: Custom opens its engine-class keypad
  // (CustomEngineClassPage.cpp, OfflineVSSettingsOnRadioClick).
  if(page==UiPage::VSRules&&cursor==0&&selection.vsClass==3&&RetroMainCount){selection.customEngine=true;keypadReturn=page;enter(UiPage::EngineKeypad);break;}
  if(cursor==ruleOkRow()){enter(rulesReturn);cursor=auxiliarySlot();uiFocusReset(*this);}break;
 case UiPage::VSMode:
  selection.teams=cursor==1;enter(UiPage::Character);break;
 // Retro Rewind's free-for-all (SETTING_BATTLETEAMS 0, its default) has no team page.
 case UiPage::BattleMode:selection.coinRunners=cursor==1;selection.teams=!RetroBattle||rr::settings().get(rr::SETTING_BATTLETEAMS)!=0;enter(UiPage::Character);break;
 case UiPage::Character:
  // Includes the two Mii outfits, which also need Mii data.
  if(!driverUnlocked(characterDriver(cursor))||!raceDriver(characterDriver(cursor))){unavailable=true;break;}
  if(characterDriver(cursor)>=24){selectRaceMiiRequest=int(characterDriver(cursor));break;}
  selection.driver=characterDriver(cursor);
  // A VS set's changed character keeps the set's CPUs (drawn at its first race).
  if(!pauseLeftRace)cpuRoster.characters(selection.driver,unlocks(),cpuRandom);
  // Retro Rewind's Extended Teams skip the red/blue page (CharacterSelect_LoadNextPage):
  // VS only (ExtendedTeamSelectMisc.cpp:62-91 IsExtendedTeamVSSelected); team battle keeps it. The page's frame
  // count mixes into the team draw: a session's first team is not always Red.
  if(selection.teams&&!(RetroMainCount&&selection.mode==UiMode::VS)){vsRandom=(vsRandom^age)*1664525u+1013904223u;selection.humanTeam=RaceTeam((vsRandom>>16)&1);enter(UiPage::TeamConfirm);}
  else enter(UiPage::Vehicle);break;
 case UiPage::TeamConfirm:enter(UiPage::Vehicle);break;
 case UiPage::Vehicle:
  if(!vehicleUnlocked(vehicleChoice(cursor))||!raceVehicle(vehicleChoice(cursor))){unavailable=true;break;}
  selection.vehicle=vehicleChoice(cursor);
  // Retail engine-class buttons (USA 808a6fc8+192) also limit the CPUs:
  // 50cc karts, 100cc bikes, unless Karts and Bikes is on.
  if(!pauseLeftRace)cpuRoster.vehicles(selection.vehicle,selection.mode==UiMode::VS?selection.vsVehicles:selection.mode==UiMode::Battle?selection.battleVehicles:kartsOnly(*this)?0u:bikesOnly(*this)?1u:2u,selection.mode==UiMode::Battle&&!RetroBattle,unlocks(),cpuRandom);
  // TransmissionSelect.cpp: Retro Rewind asks for the transmission first.
  enter(RetroMainCount?UiPage::Transmission:UiPage::Drift);break;
 case UiPage::Transmission:selection.transmission=cursor==0?rr::TRANSMISSION_OUTSIDE:rr::TRANSMISSION_INSIDE;enter(UiPage::Drift);break;
 case UiPage::RrSettings:
  // SettingsPageSelect::OnButtonClick: the Items page opens CustomItemPage.
  if(cursor==RrItemsPage){rrItemBits=rr::customItems()&rr::AllCustomItems;enter(UiPage::RrItems);break;}
  // Region (RegionPage: the online profile's display country on the globe) has
  // no offline effect and needs Wi-Fi's globe: not available here.
  if(cursor>=RrSettingsPageCount){unavailable=true;break;}
  rrPage=cursor;rrSubPage=0;rrValues=rr::settings().value;enter(UiPage::RrSettingsPanel);break;
 case UiPage::RrItems:{
  // CustomItemPage::OnButtonClick: an item toggles its bit; Enable All,
  // Disable All, Random (an LCG, seeded once; RR seeds it from the clock).
  auto& bits=rrItemBits;
  if(cursor==19)bits=rr::AllCustomItems;
  else if(cursor==20)bits=0;
  else if(cursor==21){if(!rrItemsSeed)rrItemsSeed=(titleRandom^age*2654435761u)|1u;rrItemsSeed=rrItemsSeed*1103515245u+12345u;bits=(rrItemsSeed>>13)&0x7FFFFu;}
  else if(cursor<19)bits^=1u<<cursor;
  focusAge=0;break;
 }
 case UiPage::RrSettingsPanel:{
  const unsigned save=rrRowCount();
  if(cursor<save){bool scroller=false;const unsigned index=rr::settingIndex(rr::SettingId(rrRowSetting(cursor,&scroller)));
   // SettingsPanel::OnRadioButtonClick: the row takes its highlighted option.
   if(index<rr::SettingCount&&!scroller)rrValues[index]=std::uint8_t(rrShownOption(cursor));
   // OnUpDownClick: A on a scroller selects Save (externControls[0]->Select).
   else if(scroller){const unsigned previousCursor=cursor;cursor=save;focusAge=0;uiFocusSelect(*this,previousCursor);}
   break;}
  if(cursor==save){const unsigned shown=rrPage;saveRrSettings();enter(UiPage::RrSettings);cursor=shown;uiFocusReset(*this);break;}
  // SettingsPanel::OnSaveButtonClick: the arrows turn the sub-pages.
  const unsigned pages=rrSubPageCount();rrSubPage=(rrSubPage+(cursor==save+1?pages-1:1))%pages;
  // SettingsPanel::OnSaveButtonClick (SettingsPanel.cpp:403-410): an arrow selects Save
  // (externControls[0]->Select) before the sub-page turns.
  if(uiP4Menus){const unsigned previousCursor=cursor;cursor=rrRowCount();if(cursor!=previousCursor)uiFocusSelect(*this,previousCursor);}
  else cursor=rrRowCount()+(cursor-save);
  focusAge=0;break;
 }
 case UiPage::EngineKeypad:{
  if(cursor<10){if(keypadDigits<4){keypadValue=keypadValue*10+cursor;++keypadDigits;}break;}
  if(cursor==10){if(keypadDigits){keypadValue/=10;--keypadDigits;}break;}
  // OK only with three or more digits and 100cc or more (UpdateOkButton).
  if(keypadDigits<3||keypadValue<100){unavailable=true;break;}
  keypadCommit=std::clamp(keypadValue,100u,9999u);rrSaveRequested=true;
  selection.customEngine=true;enter(keypadReturn);cursor=0;uiFocusReset(*this);break;
 }
 case UiPage::DriftHelp:enter(UiPage::Drift);cursor=2;uiFocusReset(*this);break;
 case UiPage::Drift:selection.automatic=cursor==0;
  // Battle Change Character (Enhanced Pause Menu) races the same arena again, as VS below.
  if(selection.mode==UiMode::Battle&&pauseLeftRace&&page==UiPage::Drift){enter(UiPage::Confirm);break;}
  if(selection.mode==UiMode::Battle&&selection.battleCourses){prepareBattleStages();enter(UiPage::Confirm);break;}
  // VS Change Character (section 0x49) races the same course again.
  if(selection.mode==UiMode::VS&&pauseLeftRace&&page==UiPage::Drift){enter(UiPage::Confirm);break;}
  if(selection.mode==UiMode::VS&&selection.vsCourses){prepareVsCourses();enter(UiPage::Confirm);}
  else enter(selection.mode==UiMode::Battle&&!RetroBattle?UiPage::BattleCup:UiPage::Cup);break;
 case UiPage::Cup:
  if(!cupUnlocked(pageCup(cursor))){unavailable=true;break;}
  cupButton=cursor;
  if(rrBattle()){
   // UpdateLastSelCup: the battle cup is the last chosen cup; the race cup
   // page then lists from it (GetNextCupId's race branch wraps it to the
   // race cup at the same list position).
   const unsigned k=pageCup(cursor)-RaceCupCount;
   if(courseCupOf(menuCourse())!=pageCup(cursor))selection.battleStage=cupFirstCourse(pageCup(cursor))-RetroArenaFirst;
   cupFirst=(k+CupListCount*8-cursor)%CupListCount;
   enter(UiPage::Course);break;
  }
  battleCupFirst=~0u;
  // A Grand Prix selects the whole cup. VS and Time Trials select a course.
  if(courseCupOf(selection.course)!=pageCup(cursor)||selection.mode==UiMode::GrandPrix)selection.course=cupCourse(pageCup(cursor),0);
  enter(selection.mode==UiMode::GrandPrix?UiPage::Confirm:UiPage::Course);break;
 case UiPage::Course:
  // CourseSelect::LoadNextPage with the Offline Battle Expansion: battle goes
  // on as VS does (here: the Confirm page).
  if(rrBattle()){selection.battleStage=cupCourse(courseCupOf(menuCourse()),cursor)-RetroArenaFirst;enter(UiPage::Confirm);break;}
  selection.course=cupCourse(courseCupOf(selection.course),cursor);
  // VariantSelectHooks.cpp: a track with variants opens the variant page.
  if(courseVariantCount(selection.course)){variantCourse=selection.course;enter(UiPage::Variant);break;}
  enter(selection.mode==UiMode::TimeTrials?UiPage::Ghost:UiPage::Confirm);break;
 case UiPage::Variant:if(variantCourse<lastVariant.size())lastVariant[variantCourse]=std::uint8_t(cursor);selection.course=variantChoice(cursor);enter(selection.mode==UiMode::TimeTrials?UiPage::Ghost:UiPage::Confirm);break;
 case UiPage::Ghost:if(!choiceVisible(cursor)){unavailable=true;break;}
  // OnSelectGhostChange: the toggle marks or clears the shown ghost; the page stays.
  // Run races the shown ghost, Watch its replay (OnChallengeGhostPress / OnWatchReplayPress), Alone solo.
  if(rrRecordsCourse(selection.course)){
   if(cursor==3){rrGhostSel.press(std::min(rrGhostSheet,rrGhostCount-1));focusAge=0;break;}
   ghostChoice=cursor<=1?1:0;watchGhost=cursor==1;enter(UiPage::Confirm);break;
  }
  ghostChoice=cursor==0?1:cursor==1?2:cursor==2?3:0;watchGhost=false;enter(UiPage::Confirm);break;
 case UiPage::BattleCup:
  if(selection.battleStage/5!=cursor)selection.battleStage=cursor*5;
  enter(UiPage::BattleStage);break;
 case UiPage::BattleStage:selection.battleStage=selection.battleStage/5*5+cursor;enter(UiPage::Confirm);break;
 case UiPage::Confirm:if(supportsRace())return UiAction::StartRace;unavailable=true;break;
 case UiPage::Pause:
  if(cursor==0){enter(UiPage::Race);return UiAction::ResumeRace;}
  if(watchingGhost()){
   if(cursor==1)return UiAction::RestartRace;
   // Start Race: race the ghost just watched, as "Race This Ghost" does.
   if(cursor==2){watchGhost=false;return UiAction::RestartRace;}
  }else if(ttPause()&&selection.mode!=UiMode::TimeTrials){
   // Enhanced Pause Menu: Change Course opens the next race's course choice
   // (the next-race section; Random and In Order take the deck's next one),
   // Change Character the character page; the race number stays.
   if(cursor==1)return UiAction::RestartRace;
   if(cursor==2){pauseLeftRace=true;
    if(selection.mode==UiMode::Battle&&selection.battleCourses){nextBattleStage();enter(UiPage::Confirm);break;}
    if(selection.mode==UiMode::VS&&selection.vsCourses){nextVsCourse();enter(UiPage::Confirm);break;}
    enter(selection.mode==UiMode::Battle&&!RetroBattle?UiPage::BattleCup:UiPage::Cup);break;}
   if(cursor==3){pauseLeftRace=true;enter(UiPage::Character);break;}
  }else if(selection.mode==UiMode::TimeTrials){
   if(cursor==1)return UiAction::RestartRace;
   if(cursor==2){enter(UiPage::Cup);break;}
   if(cursor==3){enter(UiPage::Character);break;}
  }
  enter(UiPage::QuitConfirm);break;
 case UiPage::QuitConfirm:
  if(cursor==0)enter(UiPage::MainMenu);else{enter(UiPage::Pause);cursor=pauseQuitSlot();}break;
 case UiPage::Results:
  // RaceMenu::OnButtonClick (USA 0x80838664): Next goes to the VS course
  // choice (section 0x4B); Quit (and, without the award scene, the final
  // race's Next) returns to the menus (section 0x41).
  // A Grand Prix goes straight on to the cup's next course.
  if(cursor==0&&!finalRace&&selection.mode==UiMode::GrandPrix){const unsigned cup=courseCupOf(selection.course);
   selection.course=cupCourse(cup,std::min(courseSlotOf(selection.course)+1,std::max(1u,cupCourseCount(cup))-1));enter(UiPage::Confirm);return UiAction::StartRace;}
  if(cursor==0&&!finalRace&&selection.mode==UiMode::Battle&&selection.battleCourses){nextBattleStage();enter(UiPage::Confirm);return UiAction::StartRace;}
  if(cursor==0&&!finalRace&&selection.mode==UiMode::VS&&selection.vsCourses){nextVsCourse();enter(UiPage::Confirm);return UiAction::StartRace;}
  if(cursor==0&&!finalRace)enter(selection.mode==UiMode::Battle&&!RetroBattle?UiPage::BattleCup:UiPage::Cup);
  else enter(UiPage::MainMenu);
  break;
 case UiPage::Error:enter(selection.mode==UiMode::GrandPrix?UiPage::Cup:selection.mode==UiMode::Battle&&!RetroBattle?UiPage::BattleStage:selection.mode==UiMode::TimeTrials?UiPage::Ghost:UiPage::Course);break;
 default:break;
 }
 return UiAction::None;
}
}
