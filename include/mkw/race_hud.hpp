#pragma once
#include <algorithm>
#include <array>
#include <memory>
#include <mkw/math.hpp>
#include <mkw/race_hud_layout.hpp>
namespace mkw {
class Renderer;
class RaceItems;
struct CountdownCue {int digit=0;bool go=false;float scale=1,alpha=1;unsigned frame=0;};
// ffa: Retro Rewind's free-for-all (BattleFFA.cpp): its rrsition.brctr shows the
// position and rrttle_total_point.brctr (scale 0) hides the team score.
struct BattleHudView {bool enabled=false;unsigned team=0,points=0,red=0,blue=0;bool ffa=false;};
// The original 240-tick countdown. RacePage_afterCalc (USA 0x80835A28) sets
// count n's message (3, 2, 1, GO) and starts its animation at timer
// n*60 + 51, so the zoom-in lands on frame 9 with the beep and lamp at
// (n+1)*60; GO lands as physics unlocks at 240.
inline constexpr unsigned CountdownCueStart=51;
inline CountdownCue countdownCue(unsigned stage,unsigned timer){
    CountdownCue cue;
    constexpr unsigned GoStart=CountdownCueStart+3*60;
    if(stage==1&&timer>=CountdownCueStart&&timer<GoStart){
        cue.digit=3-int((timer-CountdownCueStart)/60);
        cue.frame=(timer-CountdownCueStart)%60;
    }else if((stage==1||stage==2)&&timer>=GoStart&&timer<GoStart+HudCountFrames.size()){
        cue.go=true;cue.frame=timer-GoStart;
    }
    if(cue.digit||cue.go){cue.scale=HudCountFrames[cue.frame][0].scale;cue.alpha=HudCountFrames[cue.frame][0].alpha;}
    return cue;
}
class RaceHud {
public:
    RaceHud();~RaceHud();
    bool load();void reset();
    // Set reuse (New 3DS; main.cpp no-set-reuse.txt): park() keeps the item
    // models, their banks and the HUD textures for the next race of the set
    // instead of releasing them. The next load() takes them when the mode and
    // settings match (battle and its type, texture quality), bakes the item
    // models' colours for the new course and starts every HUD state afresh;
    // otherwise it releases them and loads as before. reset() releases them too.
    // Parked textures stay where they were (LINEAR).
    void park();
    static inline bool setReuse=false;
    // DIAG (main.cpp names-early.txt): opponents' name balloons from the countdown on, in
    // Time Trials too (a ghost's; retail shows none there): checks a Mii ghost's name.
    static inline bool qaNamesEarly=false;
    bool reused()const{return reused_;}
    // Racers' Retro Rewind skin names in their name balloons (retail character id, slot).
    void setSkinNames(const std::array<uint8_t,12>& characters,const std::array<uint8_t,12>& slots);
    // Racers' Mii favourite colours (0-11, RFL order), for Retro Rewind's
    // Region Line Colour "Mii" (SETTING_NAMETAG 1). A racer without a loaded
    // Mii (every CPU) keeps 0: Mii::Init's red.
    void setMiiFavoriteColors(const std::array<uint8_t,12>& colors);
    // Mii racers' names (UTF-8, "" none: a Retro Rewind Mii ghost's Mii name, as
    // CtrlRaceNameBalloon shows a Mii racer's): its balloon's text is drawn by
    // `text` (right edge and centre y in top-screen pixels, the retail name height; rgba at the
    // glyphs' top, bottom at their foot: Extended Teams' gradient).
    using NameText=void(*)(void* context,const char* text,float right,float cy,float height,float alpha,uint32_t rgba,uint32_t bottom);
    void setMiiNames(const std::array<std::array<char,32>,12>& names,NameText text,void* context);
    void resetBattleView();
    void setBattleView(BattleHudView view,unsigned tick);
    uint8_t takeBattleCues();
    // Source presentation recurrences advance at 60 Hz, independent of rendering.
    // started: the race frame counter runs (countdown onward); HUD counters slide in.
    void stepWorld(const RaceItems&,Vec3 cameraBackward,bool started=true);
    void drawWorld(Renderer&,const RaceItems&,Vec3 viewer,unsigned tick);
    // Battle Royale: the item bubbles over the local team's released shells and bananas (drawWorld calls it).
    void drawItemBubbles(Renderer&,const RaceItems&,Vec3 viewer,unsigned tick);
    // finishFrame: frames since the player finished (FINISH animation), or -1.
    // exitSlide: the race-end CtrlRaceBase hide slide 0..1, or -1.
    void drawOverlay(Renderer&,const RaceItems&,unsigned stage,unsigned timer,unsigned rank,unsigned lap,bool finished,unsigned tick,int finishFrame=-1,float exitSlide=-1.f,bool lookBack=false);
    bool chaseWarningAudio(float& pan,float& rate)const;
    bool notificationWarning(bool& lit)const;
    bool notificationCloudLit()const;
    // QA: released Lightning / Golden / Mega drawn with their own model (WORLD 8, 10, 11)
    // and with a stand-in, in draw calls since the last race start.
    std::array<unsigned,3> landedOwnDraws{},landedStandInDraws{};
    unsigned itemBubbleDraws=0; // DIAG: Battle Royale item bubbles drawn this race
    // DIAG royale-bubbles-all.txt: every racer's items count as the local team's (bubbles and
    // the Fake Item Box's frame-1 look on CPU items too) and every released item kind gets a
    // bubble (the ejected Golden Mushrooms and Stars lie in view), for frame checks.
    static inline bool diagAllTeams=false;
    // The Bullet model's animated "body" joint in world space (origin and axes), at
    // the pose drawWorld(tick) draws; false without the model or its animation.
    bool bulletBody(unsigned racer,unsigned tick,Vec3& origin,Vec3& x,Vec3& y,Vec3& z);
    bool speedometer=false; // SELECT toggles it during a race
    // Retro Rewind OTT (MiscRace.cpp BattleGlitchEnable): ottHideNames, name distance 0.
    bool hideNames=false;
    // Retro Rewind Lap KO / Battle Royale (LapKOMisc.cpp LapCounterColorFix): the >9-lap counter's
    // lap_lefft / lap_riighter take the HUD slot colour too (else their plain texture).
    bool lapKoColours=false;
    // DIAG Phase 4 A/B (main.cpp): no-p4-hud.txt, no-team-halos.txt.
    static inline bool p4Hud=true,teamHalos=true;
    // Retro Rewind KO: the position number's vertex colour (RGBA), red pulse in danger.
    uint32_t rankTint=0xffffffffu;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    std::unique_ptr<Impl> parked_;unsigned parkedKey_=0;bool reused_=false;
    bool takeParked(unsigned key);
};
}
