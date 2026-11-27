#pragma once
#include <mkw/race_flow_pose.hpp>
#include <array>
#include <cstdint>
#include <memory>

namespace mkw {
class Renderer;
class RaceFlowUi;
class RaceResultsFlow;
// The Time Trial end pages (MODE-4, HUD-1; RaceResultsFlow::timeTrialEnd), drawn over the
// race on the top screen with the cooked retail / Retro Rewind art (tools/cook_race_flow.py
// cook_tt_end, FlowTtTextures):
//  TTSplits (0x2D)      the total (TIME) and each lap's time (Lap 1..9: Retro Rewind's
//                       time_numPUL, LapSpeedModifier.cpp:190), the fastest lap flashing
//                       (game_image_number_best_lap.brlan) and, for a new first place, the
//                       total too, with the NEW RECORD! control (newrecord.brctr);
//  TTLeaderboard (0x2E) Retro Rewind's top ten and fastest lap of the track and TT mode
//                       (PULLeaderboard.cpp:151-204) on the ResultTA rows, each with its
//                       face: the skin's portrait (CustomCharacters.cpp:127-135
//                       FillTTLeaderboardCharacterIcon, SKIN-5), the retail icon, the Mii's;
//  TTEnd (0x21)         Retry, Change Course, Change Character, View Replay, Quit Game.
// Its own textures are loaded one per frame after the finish; the board's row art, the
// result font and the skin portraits are RaceFlowUi's (RaceFlowUi::drawBatch).
struct TtEndRow {
 uint32_t ms=0;               // 0: empty row ("-:--.---")
 uint8_t character=0;         // retail character id (24+: a Mii outfit)
 bool skin=false;             // the result rows' skin portrait slot (RaceFlowUi::setSkinPortraits) holds this row's
 bool fresh=false;            // this run's row: 1P colours and the selected row (CtrlRaceResult selectOn)
 char name[32]{};             // UTF-8 (the Retro Rewind info font), else the character's name
};
struct TtEndData {
 uint32_t totalMs=0;
 std::array<uint32_t,9> lapMs{};unsigned laps=0;
 unsigned bestLap=0;          // 1-based lap that flashes (Retro Rewind: a new fastest lap; retail: the best)
 bool newRecord=false;        // first place: NEW RECORD!, its sound, and the total flashes
 bool board=false;            // the TTLeaderboard page is shown
 std::array<TtEndRow,11> rows{};unsigned rowCount=0; // top ten, then the fastest lap
};
class TtEndUi {
public:
 TtEndUi();~TtEndUi();
 void setData(const TtEndData& data);
 const TtEndData& data()const{return data_;}
 // One texture per call (FlowTtTextures); true once all are resident, false on a failed load.
 bool loadStep();
 bool loaded()const;
 bool failed()const;
 unsigned bytes()const;
 void unload();
 // One 60 Hz tick of the pages' animations (flash, NEW RECORD, rows, buttons).
 void step(const RaceResultsFlow& flow);
 // The frame's TT pages, after RaceFlowUi::drawResults (the HUD layer).
 void draw(Renderer& renderer,RaceFlowUi& flowUi,const RaceResultsFlow& flow);
 // Retro Rewind's BMG 0x2701 "You have earned a <trophy>!" (HUD-7): the info font with the
 // trophy glyph U+F06A of tt_kart_extension_font inline, in the CTInfo box as drawRrMessage
 // puts its first line. False when the glyph is not resident (the caller writes it in words).
 bool drawTrophyMessage(Renderer& renderer,RaceFlowUi& flowUi,float alpha=1.f);
 // Whether the Retro Rewind info font has a glyph for c (license names: '?' otherwise).
 static bool infoGlyph(char16_t c);
 // DIAG counters (runtime.log): quads drawn by page.
 unsigned splitsQuads=0,boardQuads=0,menuQuads=0;
private:
 struct Impl;std::unique_ptr<Impl> impl_;
 TtEndData data_;
};
}
