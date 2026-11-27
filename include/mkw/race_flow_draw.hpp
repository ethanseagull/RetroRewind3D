#pragma once
#include <mkw/race_flow_pose.hpp>
#include <array>
#include <cstdint>

namespace mkw {
// Characters of the Retro Rewind info font that fit one line of the top screen (~6.3 px each).
inline constexpr unsigned RrMessageLineChars=58;
class RaceResultsFlow;
// Screen-space quad of one NW4R material: corners TL, TR, BL, BR in top-screen
// pixels, texcoords with v=0 the top image row, rgba vertex colours with the
// pane alpha applied (the layout of Renderer::MaterialQuad).
struct FlowQuad {float x[4],y[4],u[4],v[4];uint32_t color[4];};
// One draw: lerp(color0, color1, texture) x vertex colour for `count` quads.
// texture indexes FlowResultTextures (-1: none); wrap modes are GX (0 clamp,
// 1 repeat, 2 mirror).
inline constexpr int FlowMiiPortraitTexture=-2; // borrowed native portrait, full UVs
// -16 - racer: that racer's Retro Rewind skin portrait (full UVs).
inline constexpr int FlowSkinPortraitTexture=-16;
// The Retro Rewind info font (RrHudTextures[RrInfoFont.texture]): skin names in result rows.
inline constexpr int FlowRrInfoFontTexture=-3;
struct FlowBatch {int texture;uint8_t wrapS,wrapT;uint32_t color0,color1;const FlowQuad* quads;unsigned count;};
using FlowSink=void(*)(const FlowBatch&,void* context);
// texture: -2 the layout's own, FlowHiddenPane hides the pane (Retro Rewind clears its visible flag).
inline constexpr int FlowHiddenPane=-3;
struct FlowAwardBinding {const char* pane;const char* text=nullptr;int texture=-2;const FlowFont* font=nullptr;bool nativeColor=false;};
// Source Race.bmg arguments for the opening-pan controls. mode: GP, VS,
// Time Trials, Balloon Battle, Coin Runners; engine 3 is Mirror.
// author: Retro Rewind's author line under a custom track's name (the
// info font, texture 2, is resident).
// customClass: Retro Rewind's offline VS custom engine class (100-9999, 0 none), shown as "%ucc"
// in the VS intro (MiscUI.cpp FixStartMessage).
// courseName: the top screen's course name (and RR author) control; off while the bottom screen's
// course info box shows them (user, Nov 26).
struct RaceIntroInfo {unsigned course=0,engine=2,cup=0,race=0,total=4,mode=1;bool teams=false,author=false;unsigned customClass=0;bool courseName=true;};
unsigned introIcon(const RaceIntroInfo&);
// Retro Rewind's speedometer and input viewer (Pulsar UI/CtrlRaceBase,
// tools/cook_rr_hud.py), one local player. speedoDigits: SETTING_SPEEDOMETER
// (1-3: 0, 1 or 2 decimals). dpad: the trick input (0 none, 1 up, 2 down,
// 3 left, 4 right) as RrInputViewer::update shows it.
struct RrHudState {
 bool speedo=false,input=false;unsigned speedoDigits=1,inputMode=1;float speed=0; // inputMode: SETTING_INPUTDISPLAY (2 Nunchuk)
 bool accel=false,item=false,drift=false,brakeDrift=false,brakeDriftShown=false;
 float stickX=0,stickY=0;unsigned dpad=0;
};
// The input viewer's d-pad: a tap stays lit for ten frames (DPAD_HOLD_FOR_N_FRAMES).
struct RrInputViewer {
 unsigned shown=0;int timer=0;
 void reset(){shown=0;timer=0;}
 // One race frame's trick input.
 void update(unsigned dpad){
  if(dpad==shown)return;
  if(dpad==0&&timer!=0&&--timer)return;
  shown=dpad;timer=10;
 }
};
// A drawn pane's screen rectangle and depth (Section::Draw LEQUAL depth).
struct FlowOccluder {float x0,y0,x1,y1,z;};

// The result boards and end-of-race buttons as material batches, independent
// of the 3DS renderer (src/race_flow_ui.cpp submits them; host tools can
// rasterize them for review). Rows draw pane by pane across all rows so each
// pane state costs one batch.
class FlowDrawer {
public:
 void reset();
 void setMiiPortrait(bool available){miiPortrait=available;}
 // Racers whose Retro Rewind skin portrait replaces their row's icon (UI/CustomCharacters.cpp
 // SetRaceResultCharacterIcon / SetTeamResultCharacterIcon): texture FlowSkinPortraitTexture - racer.
 void setSkinPortraits(unsigned mask){skinPortraits=mask;}
 unsigned skinPortraitMask()const{return skinPortraits;}
 // Racers whose Retro Rewind skin name replaces the character name in their row
 // (UI/CustomCharacters.cpp GetRaceResultCharacterNameBMGId, GetTeamResultCharacterNameBMGId):
 // drawn with RrInfoFont, whose atlas holds every skin name's glyphs; null keeps the retail name.
 void setSkinNames(const std::array<const char*,12>& names){skinNames=names;}
 void step(const RaceResultsFlow& flow); // one 60 Hz tick
 void draw(const RaceResultsFlow& flow,FlowSink sink,void* context);
 void drawIntro(const RaceIntroInfo&,unsigned frame,FlowSink sink,void* context);
 // Texture indexes RrHudTextures.
 void drawRrHud(const RrHudState&,FlowSink sink,void* context);
 // Retro Rewind's track info panel (CTInfo): the course's name and author,
 // or its music credit; the RrHudTextures font.
 void drawRrInfo(unsigned course,bool music,FlowSink sink,void* context);
 // The same panel with two lines of other text (the Time Trials "Ghost saved"
 // and "Trophy earned" messages of Retro Rewind's TTSplits page).
 // alpha fades the whole panel; equal draws both lines at full size (Retro
 // Rewind's elimination message: one text box with a leading newline), each
 // narrowed to fit when longer than RrMessageLineChars.
 void drawRrMessage(const char* first,const char* second,FlowSink sink,void* context,float alpha=1.f,bool equal=false);
 // A name balloon's text for a Mii racer (RaceHud::setMiiNames): UTF-8 in the Retro Rewind
 // info font (as the result rows' skin names), right-aligned at `right`, centred on cy,
 // `height` top-screen pixels tall, in rgba at the glyphs' top and `bottom` at their foot.
 void drawNameText(const char* text,float right,float cy,float height,float alpha,uint32_t rgba,uint32_t bottom,FlowSink sink,void* context);
 // The result board's finish times (Retro Rewind's names/times toggle), drawn
 // after draw() in the Retro Rewind HUD's font.
 void drawBoardTimes(const RaceResultsFlow& flow,FlowSink sink,void* context);
 // The Time Trial ghost difference (CtrlRaceGhostDiffTime via Retro Rewind's
 // PULtTime): diffMs after a lap, faster or not, frames since that lap.
 // slot 1-2 (multi-ghost Time Trials) need the cooked TimeDiffGhost_1/2 places
 // (cook_rr_hud.py RrDiffPlaces, MKW_RR_DIFF_PLACES); without them only slot 0 draws.
 void drawRrGhostDiff(unsigned diffMs,bool faster,float frame,FlowSink sink,void* context,unsigned slot=0,unsigned toPosition=0);
 void drawAward(const FlowLayoutDef&,const FlowControl&,const FlowPlay*,unsigned,
                const FlowAwardBinding*,unsigned,FlowSink,void*);
 static constexpr unsigned MaxQuads=192; // one pane across all rows (names: ~11 glyphs x 12)
private:
 struct Batch {std::array<FlowQuad,MaxQuads> quads;unsigned count=0;FlowQuad* add(){return count<MaxQuads?&quads[count++]:nullptr;}};
 struct Button {std::array<FlowPlay,4> plays;}; // Loop, Select, SelectIn, OK
 void drawTeamTotals(const RaceResultsFlow&,FlowSink,void*);
 void drawExtendedTeams(const RaceResultsFlow&,FlowSink,void*);
 void flush(FlowSink sink,void* context,int texture,uint8_t wrapS,uint8_t wrapT,uint32_t c0,uint32_t c1);
 unsigned boardFrame=0;
 bool battleTotalPage=false;
 bool miiPortrait=false;unsigned skinPortraits=0;std::array<const char*,12> skinNames{};
 std::array<Button,2> buttons{};bool menuStarted=false;unsigned lastCursor=0;int chosen=-1;
 Batch batch;
 // Working state kept off the stack: the race loop runs on the main thread,
 // whose frame (main) already uses most of its 32 KB.
 std::array<FlowPose,3> poses{};FlowPose buttonPose{};
 std::array<FlowOccluder,FlowPose::MaxPanes> occluders{};
};
}
