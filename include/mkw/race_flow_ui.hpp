#pragma once
#include <array>
#include <memory>

namespace mkw {
class Renderer;
class Texture;
class RaceResultsFlow;
struct RaceIntroInfo;
struct RrHudState;
struct FlowBatch;
// Retail race-flow UI drawn over the race: the out-of-bounds wipe
// (game_image/wipe.brlyt), the VS result boards (result/position_12players)
// and the end-of-race buttons (button/common_w004_menu). Textures are cooked
// by tools/cook_race_flow.py; the wipe is resident with the race, the board
// and menu textures only from the player's finish until the race is released.
class RaceFlowUi {
public:
 RaceFlowUi();~RaceFlowUi();
 bool load();
 void unload();
 // Loads one board/menu texture per call (the FINISH animation leaves time
 // before the board); true once all are resident, false on a failed load.
 bool loadResultsStep(bool battle=false);
 void unloadResults();
 bool resultsLoaded()const;
 bool resultsFailed()const;
 unsigned resultsBytes()const;
 // WipeControl::OnUpdate (USA 0x8064E80C): the Normal animation at the
 // wipe's progress (0..1); nothing is drawn below 0.
 void drawWipe(Renderer& renderer,float progress);
 // One 60 Hz tick of the board's loop animations and the buttons'
 // PushButton animation groups.
 void step(const RaceResultsFlow& flow);
 void drawResults(Renderer& renderer,const RaceResultsFlow& flow,const Texture* miiPortrait=nullptr);
 bool loadIntro(const RaceIntroInfo&);
 void unloadIntro(); // caller drains recorded frames/GPU first
 // DIAG: hands the intro textures to Renderer::retire, which frees them once
 // the GPU has finished every frame that may sample them (no drain).
 void retireIntro(Renderer&);
 void drawIntro(Renderer&,const RaceIntroInfo&,unsigned frame);
 // Retro Rewind's speedometer and input viewer: their textures (once, kept
 // across races), then a frame's controls. controls false: only the track
 // info panel's font (RrInfoFont).
 bool loadRrHud(bool controls=true);
 // Retro Rewind skin portraits for the result rows, by racer (race load);
 // loaded with the results (loadResultsStep).
 void setSkinPortraits(const std::array<unsigned char,12>& characters,const std::array<unsigned char,12>& slots);
 // Mii racers' names (UTF-8, "" none) for their result rows, in the skin names' font
 // (CtrlRaceResult FillName: a Mii character's name is its Mii's).
 void setMiiNames(const std::array<std::array<char,32>,12>& names);
 void unloadRrHud();
 void drawRrHud(Renderer&,const RrHudState&);
 // Retro Rewind's track info panel (needs loadRrHud): the course's name and
 // author (music false), or its music credit.
 void drawRrInfo(Renderer&,unsigned course,bool music);
 void drawRrMessage(Renderer&,const char* first,const char* second,float alpha=1.f,bool equal=false);
 // A Mii racer's name balloon text (FlowDrawer::drawNameText).
 void drawNameText(Renderer&,const char* text,float right,float cy,float height,float alpha,uint32_t rgba,uint32_t bottom);
 // slot: MultiGhostDiff's TimeDiffGhost_<slot> (0 the main ghost).
 // toPosition: Online-TT-style VS, slower: the target's place ("To <pos> +time", BMG 0x2854).
 void drawRrGhostDiff(Renderer&,unsigned diffMs,bool faster,float frame,unsigned slot=0,unsigned toPosition=0);
 // The Time Trial end pages (tt_end_ui.cpp): one batch with the result textures (FlowResultTextures
 // indices, FlowSkinPortraitTexture - racer, FlowMiiPortraitTexture, FlowRrInfoFontTexture), after
 // drawResults set the Mii portrait. Whether a racer's skin portrait and the info font are resident.
 void drawBatch(Renderer&,const FlowBatch&);
 bool skinPortraitReady(unsigned racer)const;
 bool infoFontReady()const;
private:
 struct Impl;std::unique_ptr<Impl> impl_;
};
}
