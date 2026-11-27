// Retail menu audio. Addresses are USA StaticR (docs/AUDIO_SOURCE.md).
#include <mkw/menu_sound.hpp>
#include <mkw/menu_sound_scene.hpp>
#include <mkw/sound_ids.hpp>
#include <mkw/sound_system.hpp>
#include <mkw/rr_settings.hpp>
#include <cstdio>
#include <mkw/rr_skin_voice.hpp>

namespace mkw {
namespace {
using namespace snd;
constexpr std::uint16_t BgmSlots[2] = {1, 2};
constexpr std::uint16_t VoiceSlot = 3;
// Selection sounds whose sequence transposes by local variable 0 (_v transpose).
constexpr std::uint16_t SelectSlot = 4;
// Retail page ids (Section::CreatePageById jump table, 805f24dc).
int retailPage(UiPage page) {
 switch (page) {
 case UiPage::Settings: return 0xc0;
 case UiPage::LicenseSettings: return 0x67;
 case UiPage::Title: return 0x57;
 case UiPage::MainMenu: return 0x5a;
 case UiPage::License: return 0x65;
 case UiPage::Mode: return 0x69;
 case UiPage::EngineClass: return 0x6a;
 case UiPage::Character: return 0x6b;
 case UiPage::Vehicle: return 0x6c;
 case UiPage::DriftHelp: // Modal retains the underlying menu music layer.
 case UiPage::Drift:case UiPage::Transmission: return 0x6d;
 case UiPage::Cup: return 0x6e;
 case UiPage::Course:case UiPage::Variant: return 0x6f;
 case UiPage::RrSettings:case UiPage::RrSettingsPanel:case UiPage::RrItems: return 0x69;
 case UiPage::EngineKeypad: return 0x73;
 case UiPage::Ghost: return 0x71;
 case UiPage::VSMode: return 0x72;
 case UiPage::VSRules: return 0x73;
 case UiPage::BattleRules: return 0x77;
 case UiPage::TeamConfirm: return 0x74;
 case UiPage::BattleMode: return 0x75;
 case UiPage::BattleCup: return 0x78;
 case UiPage::BattleStage: return 0x79;
 default: return -1;
 }
}
// SEQ_O_SELECT stem volumes per layer (StreamsMgr tables 8089c7e8/f8/808).
constexpr float SelectStems[3][4] = {{1.0f, 0, 0, 0}, {0.93f, 1.0f, 0, 1.0f}, {0.93f, 1.0f, 1.0f, 0}};
void post(SoundCommand::Type type, std::uint16_t slot, std::uint32_t id, float value, int frames = 0) {
 SoundCommand c; c.type = type; c.slot = slot; c.id = id; c.value = value; c.frames = frames;
 SoundSystem::instance().post(c);
}
void ui(std::uint32_t id) {
#ifndef MKW_RELEASE
 // DIAG: menu-sound-log.txt on the SD lists every menu UI sound in menu-sounds.log.
 static const bool logSounds=[]{FILE* f=std::fopen("sdmc:/3ds/RetroRewind3D/menu-sound-log.txt","r");if(f)std::fclose(f);return f!=nullptr;}();
 if (logSounds) if (FILE* log = std::fopen("sdmc:/3ds/RetroRewind3D/menu-sounds.log", "a")) { std::fprintf(log, "ui sound 0x%lx\n", (unsigned long)id); std::fclose(log); }
#endif
 // SE_UI_BTN_OK and SE_UI_CTRL_ON transpose by local sequence variable 0.
 // PushButton::HandleClick (805b6748) plays the select sound with the pressing
 // player (8060c318 -> 8070cbf0), which writes that variable; NW4R's default of
 // -1 would play a semitone flat. One local player: 0. The variable is written
 // between Prepare and StartPrepared, so the first tick always reads it.
 if (id == id::SE_UI_BTN_OK || id == id::SE_UI_CTRL_ON) {
  post(SoundCommand::Prepare, SelectSlot, id, 0);
  post(SoundCommand::SeqVariable, SelectSlot, 0, 0.f);
  post(SoundCommand::StartPrepared, SelectSlot, 0, 0);
  return;
 }
 SoundSystem::instance().play(id, 0);
}
// Include BNK_VO_MENU_MII in the same on-demand voice cache as other drivers.
// skin: a Retro Rewind skin's menu voice file, held outside the groups.
void loadSections(std::uint32_t a, std::uint32_t b, int keepMs, const SoundSystem::Scene::Override* skin = nullptr) {
 std::uint32_t groups[3]; int n = 0;
 groups[n++] = id::group::GRP_CMN;
 if (a != 0xFFFFFFFF) groups[n++] = a;
 if (b != 0xFFFFFFFF && b != a) groups[n++] = b;
 auto scene = menuSoundScene(groups,n,keepMs);
 if (skin && skin->data) { scene.overrides = skin; scene.overrideCount = 1; scene.extraFiles = &skin->file; scene.extraCount = 1; }
 SoundSystem::instance().loadScene(scene);
}
std::uint32_t groupOf(MenuSound::Section s) {
 // Section::GetGroupId (80601044): title sections GRP_TITLE, single player GRP_MENU.
 return s == MenuSound::Section::Present ? std::uint32_t(id::group::GRP_PRESENT) : s == MenuSound::Section::Title ? std::uint32_t(id::group::GRP_TITLE) : s == MenuSound::Section::Single ? std::uint32_t(id::group::GRP_MENU) : s == MenuSound::Section::Settings ? std::uint32_t(id::group::GRP_OPTION) : 0xFFFFFFFFu;
}
}

MenuSound::Section MenuSound::sectionOf(UiPage page) {
 switch (page) {
 case UiPage::Unlock:return Section::Present; // retail sections 0x90..0x93
 case UiPage::RecordsGeneral:case UiPage::RecordsFavorites:case UiPage::RecordsOther:
 case UiPage::EraseLicense:case UiPage::LicenseSettings: // retail section 0x47: GRP_OPTION / STRM_O_OPTION
 case UiPage::Settings: return Section::Settings; // retail section 0x8c: GRP_OPTION
 case UiPage::Strap: case UiPage::Intro: return Section::None;
 case UiPage::Title: case UiPage::License: case UiPage::MainMenu: return Section::Title;  // sections 0x3f-0x44
 case UiPage::Race: case UiPage::Pause: case UiPage::QuitConfirm: case UiPage::Results: return Section::Race;
 default: return Section::Single;                                                            // section 0x48
 }
}

int MenuSound::layerOf(UiPage page) {
 // Section_GetAudioStreamIdx (80601300) on the retail page id.
 switch (retailPage(page)) {
 case 0x57: case 0x69: case 0x6a: case 0x72: case 0x73: case 0x75: case 0x77: return 0;
 case 0x6b: case 0x6c: case 0x6d: return 1;
 case 0x6e: case 0x6f: case 0x71: case 0x78: case 0x79: return 2;
 case 0x5a: case 0x65: return 5;
 default: return 6;
 }
}

void MenuSound::input(const MenuState& before, const MenuState& after, const UiInput& key, UiAction action) {
 if (!SoundSystem::instance().available()) return;
 const bool pageChanged = before.page != after.page;
 if(before.page==UiPage::Unlock){if(key.accept&&!key.back)ui(id::SE_UI_BTN_OK);return;}
 if(before.rulePage()&&!pageChanged&&before.selection!=after.selection){
  ui(before.cursor==before.ruleCountRow()?(key.left?id::SE_UI_UD_LEFT:id::SE_UI_UD_RIGHT):id::SE_UI_RADIO_OPT_IN);return;
 }
 if(before.rulePage()&&!pageChanged){
  if(before.cursor!=after.cursor){ui(after.cursor<after.ruleCountRow()?id::SE_UI_RADIO_IN:after.cursor==after.ruleCountRow()?id::SE_UI_UD_IN:id::SE_UI_BTN_IN);return;}
  if(key.accept&&before.cursor<before.ruleOkRow()){ui(before.cursor==before.ruleCountRow()?id::SE_UI_UD_OK:id::SE_UI_RADIO_OK);return;}
 }
 if(pageChanged&&(after.page==UiPage::DriftHelp||before.page==UiPage::DriftHelp)){
  const bool opening=after.page==UiPage::DriftHelp;
  ui(opening?id::SE_UI_CTRL_WIN_POPUP:id::SE_UI_CTRL_WIN_POPDOWN);
  unavailable_=opening;volume_.set(opening?0.55f:1.f,30);return;
 }
 // Directional input inside the message must not dismiss its audio duck.
 if(after.page==UiPage::DriftHelp)return;
 if (after.unavailable && !before.unavailable) {
  // A "Not available" message: MessageBox BeforeEntranceAnimations (SE_UI_CTRL_WIN_POPUP).
  ui(id::SE_UI_CTRL_WIN_POPUP);
  volume_.set(0.55f,30); // MessageBoxTransparent805d8998: duck over30 frames.
  unavailable_ = true;
  return;
 }
 if (unavailable_ && !after.unavailable) {
  ui(id::SE_UI_CTRL_WIN_POPDOWN);unavailable_ = false;
  volume_.set(layerOf(after.page)==5?0.55f:1.f,30);
 } // AfterExitAnimations restores the underlying page volume.
 // Retro Rewind's skin cycle: SOUND_ID_LEFT/RIGHT_ARROW_PRESS (0x14/0x15).
 if(before.page==UiPage::Character&&after.page==before.page&&before.selection.skins!=after.selection.skins){
  ui(key.skin<0?id::SE_UI_SHEET_LEFT:id::SE_UI_SHEET_RIGHT);return;
 }
 if(before.page==UiPage::EngineClass&&after.page==before.page&&
    before.selection.mixedEngineTypes!=after.selection.mixedEngineTypes){
  // GPClassSelect::OnStartPress (USA 80825200-24): toggle +0x6c4,
  // then sound 0x14 + the new boolean (sheet left/right).
  ui(after.selection.mixedEngineTypes?id::SE_UI_SHEET_RIGHT:id::SE_UI_SHEET_LEFT);
  return;
 }
 // Pages::RaceMenu::OnButtonClick (80838664): Continue has no button sound
 // (SE_RC_PAUSE_OFF at accepted input, before scenery restoration); leaving the race (restart,
 // quit, the end-of-race choices) plays SE_RC_PAUSE_EXIT_GAME
 // (PlayEndRaceMenuButtonClickSound, 8070e54c).
 if (before.page == UiPage::Pause || before.page == UiPage::QuitConfirm || before.page == UiPage::Results) {
  if (after.page == UiPage::Race) {
   // Resume feedback belongs to the accepted button, before scenery reload.
   ui(id::SE_RC_PAUSE_OFF);return;
  }
  const bool leaving = action == UiAction::RestartRace || action == UiAction::StartRace ||
                       (before.page==UiPage::Pause&&before.cursor!=0&&key.accept&&!key.back) ||
                       (pageChanged && after.page != UiPage::Pause && after.page != UiPage::QuitConfirm && after.page != UiPage::Results && (key.accept || key.start));
  if (leaving) { ui(id::SE_RC_PAUSE_EXIT_GAME); return; }
 }
 if (pageChanged && key.back) {
  // Page::StartExit (805de224) back: transition sound 0x40, default SE_UI_PAGE_PREV.
  // Page defaults to {forward:0, back:6}. These page overrides explicitly
  // set both to zero (BattleStageSelect 80852580,
  // YesNo 8061ea98, RaceMenu 80837f84, Title 8060999c).
  // Retro Rewind's settings pages are silent too: SettingsPageSelect::OnInit and
  // SettingsPanel::OnInit SetTransitionSound(0, 0) (SettingsPageSelect.cpp:72,
  // SettingsPanel.cpp:162); the panel and CustomItemPage leave with
  // EndStateAnimated(0, ...), the forward direction, whose sound is 0 anyway.
  const bool rrSilent=uiP4Menus&&(before.page==UiPage::RrSettings||before.page==UiPage::RrSettingsPanel||before.page==UiPage::RrItems);
  if (before.page != UiPage::Title && before.page != UiPage::Intro &&
      before.page != UiPage::QuitConfirm && before.page != UiPage::Results && !rrSilent)
   ui(id::SE_UI_PAGE_PREV);
  // BattleStage -> BattleCup also uses this explicit back feedback, as
  // requested; its constructor disables the automatic transition sound.
  // CourseSelect's constructor is silent, but its back callback explicitly
  // plays SE_UI_PAGE_PREV (80826054..b4); preserve that one event here.
  return;
 }
 const bool samePageOk=before.page==UiPage::Confirm&&key.accept&&!key.back&&
                       !after.unavailable&&before.supportsRace();
 if ((pageChanged||samePageOk) && (key.accept || key.start)) {
  // PushButton::HandleClick (805b66b4): the button's selection sound,
  // SE_UI_BTN_OK unless the page set another. MainMenu (80831af8): SE_UI_TITLE_OUT.
  // Title (80609c28) and its press-A pages: SE_UI_BTN_OK.
  if (before.page == UiPage::Strap || before.page == UiPage::Intro) return;
  // RaceConfirm::sound callback 808532e0..310 selects 0xd2 after
  // hasConfirmed, 0xd1 while staying. The retail cue includes the rev.
  if(samePageOk)SoundSystem::instance().play(id::SE_UI_RACE_OK,RaceConfirmSlot);
  else ui(before.page == UiPage::MainMenu ? id::SE_UI_TITLE_OUT : id::SE_UI_BTN_OK);
  raceConfirmCue_=samePageOk;
  auto voice=voice_.input(before,after,key);
  if(voice!=MenuVoice::None&&!skinVoice(after,voice))return;
  if(voice!=MenuVoice::None){
   const bool mii=after.selection.driver>=24,kart=before.page==UiPage::Vehicle;
   if(mii&&!SoundSystem::instance().sceneReady()){pendingMiiVoice_=voice;pendingMiiKart_=kart;}
   else playVoice(voice,mii,kart);
  }
  return;
 }
 // PushButton::HandleSelect (805b6358): SE_UI_BTN_IN on the newly focused button.
 if (!pageChanged && before.cursor != after.cursor && sectionOf(after.page) != Section::None && after.page != UiPage::Title) ui(id::SE_UI_BTN_IN);
}

// PlayCustomMenuVoice (Race/CustomCharacterVoice.cpp): a skin slot with its
// own voice plays one of its source's one-flip trick voices from the skin's
// _PC file (loaded with the scene, then played); a silent slot plays none.
// False: no voice; true with voice None: it waits for its file.
bool MenuSound::skinVoice(const MenuState& after,std::uint32_t& voice){
 const unsigned driver=after.selection.driver;
 if(driver>=24)return true;
 const unsigned character=UiCharacters[driver].retailId,slot=after.shownSkin(driver);
 const auto skin=rrvoice::menuVoice(character,slot);
 if(skin.silent)return false;
 if(!skin.custom)return true;
 skinRandom_^=skinRandom_<<13;skinRandom_^=skinRandom_>>17;skinRandom_^=skinRandom_<<5;
 const std::uint32_t pick=skin.first+(skin.count?skinRandom_%skin.count:0);
 if(skinVoice_.file!=skin.file||skinVoice_.data!=skin.data){
  skinVoice_={skin.file,skin.data};
  loadSections(groupOf(loaded_),0xFFFFFFFF,400,&skinVoice_);
 }
 pendingSkinVoice_=pick;pendingSkinFrames_=120;voice=MenuVoice::None;
 return true;
}

void MenuSound::playVoice(std::uint32_t voice,bool mii,bool kart){
 auto& sound=SoundSystem::instance();sound.stopSlot(VoiceSlot,2);sound.play(voice,VoiceSlot);
#ifndef MKW_RELEASE
 {const auto st=sound.stats();voiceCheck_=90;voiceCheckId_=voice;voiceMissing_=st.missing;voiceFailed_=st.failed;rrvoice::diag("menu voice play id=%lu",(unsigned long)voice);}
#endif
 // USA80864228: Mii volume 0.6; ordinary selection voices 0.85.
 post(SoundCommand::Volume,VoiceSlot,0,mii?.6f:.85f);
 if(kart)post(SoundCommand::SeqVariable,VoiceSlot,12,1.f);
}

void MenuSound::applyLayer(int layer, int frames) {
 // MenuRSARPlayer::OnNewPageLayer (8070c8d0): layers 0-3 restore BGM volume
 // (1.0) and change stems over 30 frames; layer 5 ducks to 0.55.
 if (layer == 6) return;
 volume_.set(layer == 5 || unavailable_ ? 0.55f : 1.0f, frames);
 if (bgm_ == id::SEQ_O_SELECT && layer <= 2) for (int t = 0; t < 4; ++t) stems_[t].set(SelectStems[layer][t], frames);
}

void MenuSound::startBgm(UiPage page) {
 // MenuRSARPlayer::OnLoad (8070e130) -> SinglePlayer::PlayBGSound -> PlaySound(Section::GetSoundId).
 // Retro Rewind: no PlayBGSound while its Music setting is off everywhere (SETTING_MUSIC 1).
 musicHeld_ = rr::settings().get(rr::SETTING_MUSIC) == 1;
#ifndef MKW_RELEASE
 if (FILE* log = std::fopen("sdmc:/3ds/RetroRewind3D/audio-streams.txt", "a")) { std::fprintf(log, "menu bgm section=%d held=%d\n", int(section_), int(musicHeld_)); std::fclose(log); }
#endif
 if (musicHeld_) { bgm_ = 0xFFFFFFFF; return; }
 const std::uint32_t sound = section_ == Section::Present ? std::uint32_t(id::STRM_O_LEVEL_OPEN_FAN) : section_ == Section::Title ? std::uint32_t(id::W_BGM_TITLE) : section_ == Section::Settings ? std::uint32_t(id::STRM_O_OPTION) : std::uint32_t(id::SEQ_O_SELECT);
 slot_ = slot_ == BgmSlots[0] ? BgmSlots[1] : BgmSlots[0];
 bgm_ = sound;
 SoundSystem::instance().finishCarriedMusic(20);
 // Retire every prior instance on the original BGM player and start its
 // replacement in one audio-thread command (not separate Stop/Start posts).
 SoundSystem::instance().playMusic(sound,slot_);
 // SinglePlayer::StartSound (806f4180): PrepareStreams with the current layer's stems.
 const int layer = layerOf(page);
 if (sound == id::SEQ_O_SELECT) {
  const int l = layer == 1 || layer == 2 ? layer : 0;
  for (int t = 0; t < 4; ++t) { stems_[t].value = stems_[t].target = SelectStems[l][t]; stems_[t].frames = 0; post(SoundCommand::TrackVolume, slot_, 1u << t, stems_[t].value); }
 }
 // OnLoad: SinglePlayerValuesMgr::SetVolume(1.0, 3, 10); the page layer then applies.
 volume_.value = 0; volume_.set(1.0f, 10); postedVolume_ = -1;
 layer_ = layer;
 if (layer == 5 || unavailable_) volume_.set(0.55f, 30);
}

void MenuSound::enterSection(Section next, UiPage page) {
 auto& sound = SoundSystem::instance();
 // MenuRSARPlayer::Stop (8070e198): the old BGM fades over 20 frames.
 if (bgm_ != 0xFFFFFFFF) sound.stopSlot(slot_, 20);
 bgm_ = 0xFFFFFFFF;
 section_ = next; musicHeld_ = false;
 // GRP_CMN (UI sounds) stays resident; the old group is released after its
 // BGM's 20-frame fade.
 skinVoice_={0xFFFFFFFFu,nullptr};pendingSkinVoice_=MenuVoice::None;
 loadSections(groupOf(next), 0xFFFFFFFF, 400);
 loaded_ = next;
 pendingStart_ = next == Section::Title || next == Section::Single || next == Section::Settings || next == Section::Present ? 1 : -1;
 (void)page;
}

void MenuSound::frame(const MenuState& visual, bool revealed) {
 auto& sound = SoundSystem::instance();
 if (!sound.available()) return;
 const Section next = sectionOf(visual.page);
 // Each original present section starts its fanfare, including consecutive
 // rewards of the same type. Repeated frames/retries of one reward do not.
 const bool newReward=visual.page==UiPage::Unlock&&
  (unlockCondition_!=visual.unlockCondition||unlockBit_!=visual.unlockBit);
 if (revealed && (next != section_||newReward) && next != Section::Race){
  enterSection(next, visual.page);
  unlockCondition_=visual.page==UiPage::Unlock?visual.unlockCondition:~0u;
  unlockBit_=visual.page==UiPage::Unlock?visual.unlockBit:~0u;
 }
 if(pendingMiiVoice_!=MenuVoice::None&&sound.sceneReady()){playVoice(pendingMiiVoice_,true,pendingMiiKart_);pendingMiiVoice_=MenuVoice::None;}
 #ifndef MKW_RELEASE
 if(voiceCheck_>0&&--voiceCheck_==0){const auto st=sound.stats();
  rrvoice::diag("menu voice check id=%lu missing+%lu failed+%lu last_missing=%lu last_failed=%lu",(unsigned long)voiceCheckId_,(unsigned long)(st.missing-voiceMissing_),
                (unsigned long)(st.failed-voiceFailed_),(unsigned long)st.lastMissingSound,(unsigned long)st.lastFailedSound);}
#endif
 if(pendingSkinVoice_!=MenuVoice::None){
  if(sound.sceneReady()){playVoice(pendingSkinVoice_,false,false);pendingSkinVoice_=MenuVoice::None;}
  else if(--pendingSkinFrames_<=0)pendingSkinVoice_=MenuVoice::None;
 }
 if (pendingStart_ > 0 && sound.sceneReady()) { pendingStart_ = -1; startBgm(visual.page); }
 // ToggleMenuMusic (a Settings::Hook: runs when the settings are saved): StopSound,
 // or PlayBGSound again once the setting allows menu music.
 if (rr::settings().get(rr::SETTING_MUSIC) == 1) { if (bgm_ != 0xFFFFFFFF) { sound.stopSlot(slot_, 0); bgm_ = 0xFFFFFFFF; musicHeld_ = true; } }
 else if (musicHeld_ && sound.sceneReady() && (section_ == Section::Title || section_ == Section::Single || section_ == Section::Settings || section_ == Section::Present)) startBgm(visual.page);
 const int layer = layerOf(visual.page);
 if (bgm_ != 0xFFFFFFFF && layer != layer_) { applyLayer(layer, 30); if (layer != 6) layer_ = layer; }
 // StreamsMgr::Calc / SinglePlayerValuesMgr::Calc (806f54b8 / 806f4d24): per frame.
 if (bgm_ != 0xFFFFFFFF) {
  volume_.calc();
  if (volume_.value != postedVolume_) { post(SoundCommand::Volume, slot_, 0, volume_.value); postedVolume_ = volume_.value; }
  if (bgm_ == id::SEQ_O_SELECT) for (int t = 0; t < 4; ++t) if (stems_[t].calc()) post(SoundCommand::TrackVolume, slot_, 1u << t, stems_[t].value);
 }
 // One game frame for the audio thread's BasicSound updates.
 SoundCommand c; c.type = SoundCommand::Layer; sound.post(c);
}

void MenuSound::leave() {
 auto& sound = SoundSystem::instance();
 if (!sound.available()) return;
 // MenuRSARPlayer::Stop: BGM 20-frame fade; the race RSARPlayer takes over.
 if (bgm_ != 0xFFFFFFFF) sound.stopSlot(slot_, 20);
 bgm_ = 0xFFFFFFFF; section_ = Section::Race; pendingStart_ = -1; musicHeld_ = false;
 // Menu groups go once the fade is over; the race loads its own.
 // SE_UI_RACE_OK uses BNK_MENU_SE wave 1 (131723 samples / 22050 Hz).
 // Its rev tail must survive the menu's 400ms BGM teardown. Only retain
 // this departing scene briefly when that cue was actually confirmed.
 skinVoice_={0xFFFFFFFFu,nullptr};pendingSkinVoice_=MenuVoice::None;
 loadSections(0xFFFFFFFF, 0xFFFFFFFF, raceConfirmCue_?6500:400);
 raceConfirmCue_=false;
 loaded_ = Section::Race;
}
}
