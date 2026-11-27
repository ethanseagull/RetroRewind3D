#pragma once
// Retail race audio driven from the main loop (docs/AUDIO_SOURCE.md "Race"):
// Audio::RaceRSARPlayer (scene groups, pause, stop), RaceMgr (race states:
// course preview, start fanfare, course music, final lap, goal music),
// SinglePlayer (two BGM handles with prepare and delayed start),
// PlayersVolumeMgr, ItemAlterationMgr (Star and Mega themes, the shrunk
// pitch wobble), KartActor::UpdateLapSounds and the RaceHUD countdown.
// Runs at the 60 Hz simulation rate on the main thread and only posts
// SoundSystem commands. Addresses are USA StaticR.
#include <mkw/race_ambience.hpp>
#include <mkw/race_audio.hpp>
#include <mkw/sound_system.hpp>
#include <array>
#include <vector>
#include <cstdint>
#include <vector>

namespace mkw {
class RaceSound {
public:
 bool prepareScene();
 bool resourcesReady() const;
 // slot: the racer's Retro Rewind skin slot (racerSkinSlot; 0 retail), for its voice (src/rr_skin_voice.cpp).
 struct Racer { std::uint8_t character = 0, vehicle = 0; bool local = false; std::uint8_t miiVoice = 0, slot = 0; };
 struct Setup {
  unsigned course = 0;        // retail course id (Kinoko::Course); a Retro Rewind track's stock slot
  // The slot whose course stream plays (CupsConfig::GetCorrectMusicSlot: a
  // Retro Rewind track's music slot), ~0u for course. musicNormal/musicFinal:
  // the track's own BRSTMs, which replace that stream and its final-lap one
  // (BRSTMExpansion.cpp MusicSlotsExpand); with only musicNormal, the final
  // lap plays it at pitch 1.06.
  unsigned music = ~0u;
  const char* musicNormal = nullptr;
  const char* musicFinal = nullptr;
  unsigned mode = 1;          // RaceConfig game mode: 0 GP, 1 VS, 2 TT, 3 battle
  unsigned lapCount = 3;
  unsigned engineClass = 2;   // 0 50cc, 1 100cc, 2 150cc
  bool mirror = false;
  bool coinBattle = false;
  // Retro Rewind Elimination battle (BattleElimination.cpp SelectRaceFanfare).
  bool battleElimination = false;
  // Retro Rewind Lap KO (sBattleFanfareMode 2, BattleElimination.cpp:149-183): goal 0x68 -> 0x6f.
  bool lapKo = false;
  // Retro Rewind Online-TT-style VS (OnlineTT.cpp MuteKartSounds/MuteCharSounds, with
  // SETTING_OTTMUTEPTANDPLAYERS 0): the other racers' karts and voices are ghosts'.
  bool muteOthers = false;
  bool preview = false;       // the course preview plays first (retail intro section)
  unsigned racers = 0;
  std::uint32_t graphicsReserve = 2048u * 1024;
  // A Retro Rewind track's cannon and its objects' sounds whose banks its slot's
  // group lacks (rr_track_sounds.hpp); cannon also loads the cannon voices.
  bool cannon = false;
  std::vector<std::uint32_t> extraSounds;
  // Banks of the track's objects the Wii loads whatever the slot (rr_track_sounds.hpp objectBanks).
  std::vector<std::uint32_t> extraBanks;
  std::array<Racer, 12> racer{};
  // Retro Rewind (5211cdce) in its races (rr_kart_rules.hpp retroRewindRace: its tracks
  // and, D1, the retail courses its menus reach). rrTrack: MiscSound.cpp's Toad's
  // Factory patches apply (no start offset, no extra copy, no zone-5 restart).
  // musicSetting: SETTING_MUSIC (0 on, 1 off everywhere, 2 off in races:
  // MiscSound.cpp DisableRaceMusic / PreventPrepareRaceMusic). musicSpeedUp:
  // SETTING_MUSICSPEEDUP (BRSTMSpeedUp.cpp). The paths below are null with the
  // custom music setting off: musicStage[i] is the track's checkpoint music
  // stage i + 2 (MusicProgression.cpp, "_N2".."_N9"), fanfareGp1 its 1st place
  // fanfare (BRSTMExpansion.cpp "_o_FanfareGP1_32"), finalLapJingle the RWSD +
  // RWAR that replaces W_BGM_FINALLAP_FAN's file (BRSARPatches.cpp "_GRP_RACE.brwsd").
  bool rrTrack = false;
  unsigned musicSetting = 0;
  bool musicSpeedUp = false;
  std::array<const char*, 8> musicStage{};
  const char* fanfareGp1 = nullptr;
  const char* finalLapJingle = nullptr;
 };
 struct Frame {
  unsigned stage = 0;         // Kinoko RaceManager stage (0 intro .. 4 all finished)
  unsigned timer = 0;         // RaceManager timer: countdown frames, then race frames
  int currentLap = 0;         // local player's RaceManager currentLap
  uint8_t battleResultKind=3; //0 MVP,1 winning teammate,2 loss,3 draw.
  uint8_t battlePointCues=0; // TotalPoint red/blue up/down bits, original231..234.
  bool resultPointsChanged = false; // CtrlRaceResult / Team displayed integer changed
  int resultSlideSound = -1; // original result control entry/exit cue
  bool finished = false;      // local player finished the race
  unsigned rank = 1;          // local player's finishing position once finished
  bool star = false, mega = false, shocked = false;   // local kart status bits 63, 79, 71
  int introShot = -1;         // the course preview's shot, -1 outside it
  unsigned hudRank = 0;       // the race HUD's position (raceGrid rank), 0 while no HUD shows
  // Retro Rewind CKPT trailer byte the local racer entered this tick (Kinoko
  // RaceManager::Player::rrCheckpointAction): bit 0 next music stage, bit 1
  // final lap, bit 2 lap jingle (MusicProgression.cpp UpdateCheckpointMusic).
  std::uint8_t checkpointAction = 0;
 };
 // The race's graphics are resident: enter the first race state. The sound
 // groups are planned once LINEAR settles (course objects make their skin
 // copies over the first frames), then loaded during the course preview.
 void begin(const Setup& setup);
 // Every simulation tick, after the race step (RaceRSARPlayer::Calc order);
 // `actors` (karts, camera) goes to the audio thread's RaceAudioLayer; its
 // sound cues are cleared once the audio thread has the frame.
 void step(const Frame& frame, RaceAudioFrame* actors = nullptr);
 // The race's first frame is on screen: the first state's music starts
 // (its stream was prepared under the loading screen).
 void sceneShown();
 void previewLeave();          // the preview's fade-out starts (RaceRSARPlayer::Stop)
 void previewEnded();          // the course preview finished or was skipped
 void pause(bool paused);      // RaceRSARPlayer::Pause / Resume
 void fadeResultMusic(int frames); // The results music fades with the picture.
 void leaveResults(bool carryMusic); // Retire the racing actors; the ceremony keeps the stream.
 void quit();                  // RaceRSARPlayer::Stop: the race is left
 bool active() const { return active_; }
 // A racer's Mii voice (Setup::Racer::miiVoice): the groups planScene loaded for it.
 std::uint8_t miiVoice(unsigned racer) const { return racer < setup_.racers && racer < setup_.racer.size() ? setup_.racer[racer].miiVoice : 0; }
 // Retro Rewind checkpoint lap sign for Lakitu, taken once (MusicProgression.cpp
 // pendingCheckpointLapSigns): 0 none, 0xffff the final lap board, N the lap N board.
 unsigned takeLapSign() { const unsigned s = lapSign_; lapSign_ = 0; return s; }
 // QA: called with a line on every race state change and countdown/lap sound.
 void setTrace(void (*trace)(const char* line, void* context), void* context) { trace_ = trace; traceContext_ = context; }

 // Residency chosen at begin() (runtime.log / QA).
 // lean: LINEAR was short after the race's graphics, so the other racers' engines
 // and horns load on demand (1) and the wave cache may be below CacheMin (2).
 struct Budget { std::uint32_t linearFree = 0, budget = 0, resident = 0, cache = 0; unsigned demoted = 0, lean = 0; };
 const Budget& budget() const { return budget_; }
 RaceAudioLayer& layer() { return layer_; }
 const RaceAudioLayer& layer() const { return layer_; }
 // SoundTriggerMgr's zone for the local racer (-1 none): course camera flashes (env_effects.hpp).
 int soundZone() const { return triggers_.zone(); }

 // EGG::AudioTrack: moves linearly to a target over frames.
 struct Track {
  float value = 1, target = 1, step = 0; int frames = 0;
  void set(float to, int over) { target = to; frames = over; if (over <= 0) { value = to; frames = 0; } else step = (to - value) / float(over); }
  bool moving() const { return frames > 0; }
  void calc() { if (!frames) return; if (--frames == 0) value = target; else value += step; }
 };
 // Audio::SinglePlayer: two BGM handles, one active and one prepared.
 struct Bgm {
  std::uint16_t slot[2]{3, 4};
  std::uint32_t sound[2]{0xFFFFFFFFu, 0xFFFFFFFFu};
  int active = -1, prepared = -1, delay = -1;
  bool attached(int i) const;
  std::uint32_t activeSound() const { return active >= 0 && attached(active) ? sound[active] : 0xFFFFFFFFu; }
  void play(std::uint32_t id, int frames);
  void prepare(std::uint32_t id, std::uint32_t startSample = 0);
  void playPrepared(int frames);
  void stop(int frames);
  void calc();
  void setupActive();          // SetupActiveHandle: course stream track volumes
 };
private:
 void setRaceState(int state);
 void startStateMusic(int state);
 std::uint32_t courseStream() const;
 void applyMusic(const MusicOp& op);
 void calcStems();
 void rankHud(unsigned rank);
 void checkRaceState(const Frame& f);
 void updateAlteration(const Frame& f);
 void postVolumes(bool force);
 void planScene();
 std::vector<SoundSystem::Scene::Override> overrides_;   // Retro Rewind skin voice files (planScene)
 bool planPending_ = false; std::uint32_t lastFree_ = 0; unsigned stableTicks_ = 0, waitTicks_ = 0;
 Setup setup_{};
 Budget budget_{};
 Bgm bgm_;
 bool active_ = false, paused_ = false;
 bool musicHeld_ = false;     // begin() .. sceneShown(): the first state's music waits
 int state_ = 0;               // RaceMgr+0x40
 int countdown_ = 0;           // RaceHUD countdown index (0..4)
 int maxLap_ = 1;              // Raceinfo maxLap of the local player
 bool finished_ = false;       // latched until begin(): post-finish audio is music only
 unsigned rank_ = 1,battleResult_=3;
 int alteration_ = 3;          // ItemAlterationMgr state: 0 Mega, 1 Star, 2 shrunk, 3 none
 bool wasMega_ = false, wasStar_ = false;
 float wobble_ = 0;
 float bgmVolume_ = 1, bgmPitch_ = 1, alterVolume_ = 1, fanfareVolume_ = 1;
 float postedBgmVolume_ = -1, postedBgmPitch_ = -1; int postedSlot_ = -1;
 void trace(const char* what, unsigned value);
 void (*trace_)(const char*, void*) = nullptr; void* traceContext_ = nullptr;
 unsigned tick_ = 0, finishTick_ = 0;
 std::uint16_t goalVoice_[3]{};   // the local racer's result voices (planScene)
 RaceAudioLayer layer_;        // KartActor & co. on the audio thread
 Track players_[11];           // PlayersVolumeMgr
 Track race_;                  // RaceMgr+0x54 (players 2-6 at the race start)
 float postedPlayer_[11]{};
 SoundTriggers triggers_;      // SoundTriggerMgr and the intro ambience
 bool introLoaded_ = false; int introShot_ = -1;
 // StreamsMgr (806f52f0 PrepareStreams, 806f5bc4 ChangeStream, 806f54b8 Calc):
 // the active course stream's stem volumes.
 AudioTrack stems_[4]; int stemCount_ = 0; std::uint32_t stemSound_ = 0xFFFFFFFFu; float postedStem_[4]{};
 AudioTrack bgmValue_;         // SinglePlayerValuesMgr value 0 (zone volume)
 // CtrlRaceRankNum (807ea3e0): the shown position and its close/open animation.
 unsigned rankShown_ = 0; int rankAnim_ = 2, rankFrame_ = 0;
 // Retro Rewind: checkpoint music stage (1 = musicNormal), the final lap reached by
 // a checkpoint, the pending lap sign, the music speed-up (pitch +0.0002 a tick for
 // 300 ticks from the final lap), the channel count of each music file (0: retail).
 bool raceMusic() const { return setup_.musicSetting == 0; }
 void prepareMusic(std::uint32_t id, std::uint32_t startSample = 0);
 int activeMusicChannels() const;
 void checkpointMusic(std::uint8_t action);
 unsigned stage_ = 1; bool checkpointFinal_ = false; unsigned lapSign_ = 0;
 bool speedUp_ = false; unsigned speedTicks_ = 0; float speedPitch_ = 1;
 int normalChannels_[9]{}; int finalChannels_ = 0;
};
}
