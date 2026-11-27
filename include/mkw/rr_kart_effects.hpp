#pragma once
// Retro Rewind's kart effects, in its races (the race-effects bank of an RR
// course, and with D1 of a retail race course, holds Effect/Pulsar.breff's roots:
// tools/cook_race_effects.py).
//
// UltraMiniTurbos.cpp (Retro Rewind's own code; USA = PAL - 0x4488 here):
// - a charged UMT (smtCharge >= 550, Kinoko drift state 4) creates
//   rk_driftSpark3L/R_Spark00/01 at the rear wheels in KartEffect's ChargedSmt
//   block (80694394) and fades the orange rk_driftSpark2* roots
//   (LoadLeft/RightPurpleSparkEffects 8069460c/80694668). The local racer's are
//   DriftEffects records 7-9 (as its orange are records 3-5); other racers get
//   these roots in place of their reduced S roots.
// - the exhaust flame a boost starts (8069f880, rk_miniTurbo) is
//   rk_purpleTurbo while the racer's UMT boost lasts (umtState): karts only,
//   since only a kart's purple flame is moved (PatchBoostMatrix).
// - an outside-drift bike's SMT (mtCharge >= 570, drift state 3; KartEffect
//   +13 = 0) creates rk_driftSpark2L_Spark00/01 (RR.breff = RKRace's) at the
//   chassis on a left or right lean (8069ead8 / 8069eb7c) and fades the blue
//   LB/RB roots; a centred bike keeps its blue CB sparks.
// Brake drifting's smoke is reimplemented from what the game does (200cc.cpp is
// a port of Stebler's / CTGP's code, not Retro Rewind's own): while brake
// drifting, KartEffect's rk_brakeSmk pair (kart table 34-35; a bike's 25)
// goes through CreateAndUpdateEffectsByIdxVelocity(.., 1) (8069d550): both at
// rear wheel 1 with its motion, FollowFade once that wheel has been off the
// floor ten ticks or the brake drift ends.
#include <mkw/race_effects.hpp>
#include <algorithm>
#include <array>
namespace mkw {
class RrKartEffects {
public:
 static constexpr unsigned FirstSlot=2075,Pipes=4,MaxRacers=12,BrakeSlots=2,SparksPerRacer=4;
 static constexpr unsigned BrakeFirstSlot=FirstSlot+Pipes;
 static constexpr unsigned SparkFirstSlot=BrakeFirstSlot+MaxRacers*BrakeSlots;
 static constexpr unsigned EndSlot=SparkFirstSlot+MaxRacers*SparksPerRacer;
 static_assert(EndSlot<=RaceEffects::SlotCount,"Retro Rewind kart effect slots");
 void bind(RaceEffects& e){
  turbo_=e.find("rk_purpleTurbo");brake_=e.find("rk_brakeSmk");
  constexpr const char* purple[]={"rk_driftSpark3L_Spark00","rk_driftSpark3L_Spark01","rk_driftSpark3R_Spark00","rk_driftSpark3R_Spark01"};
  for(unsigned i=0;i<4;++i)purple_[i]=e.find(purple[i]);
  orange_[0]=e.find("rk_driftSpark2L_Spark00");orange_[1]=e.find("rk_driftSpark2L_Spark01");
  reset();
 }
 // The bank has Pulsar's purple roots (an RR course) / the bike SMT roots.
 bool purple() const {return turbo_>=0&&std::all_of(purple_.begin(),purple_.end(),[](int s){return s>=0;});}
 bool bikeOrange() const {return orange_[0]>=0&&orange_[1]>=0;}
 void reset(){brakes_={};spark_={};flameUmt_=flameNormal_=false;brakeFrames=umtTurboFrames=opponentUmtFrames=opponentBikeSmtFrames=0;umtChargedSteps=umtBoostSteps=0;}
 // The local racer's exhaust (main.cpp's pipe loop): which flame each started
 // boost shows. A boost that starts with the UMT boost on is purple only; one
 // already burning keeps its flame and gains the purple one when a UMT joins.
 void stepFlames(bool boosting,bool wasBoosting,bool umt){
  if(!boosting){flameUmt_=flameNormal_=false;return;}
  umt=umt&&purple();
  if(umt)flameUmt_=true;else if(!wasBoosting)flameNormal_=true;
  if(flameUmt_)++umtTurboFrames;
 }
 bool normalFlame() const {return flameNormal_||!flameUmt_;}
 void attachTurbo(RaceEffects& e,unsigned pipe,const EffectFrame& frame,bool active){
  if(pipe>=Pipes||turbo_<0)return;
  e.attach(FirstSlot+pipe,turbo_,frame,active&&flameUmt_);
 }
 void stepBrake(RaceEffects& e,unsigned racer,const EffectFrame& pose,Vec3 wheel,bool bike,bool local,
                bool brakeDrifting,bool floor,bool off){
  if(racer>=MaxRacers||brake_<0)return;
  auto& s=brakes_[racer];
  const Vec3 previous=s.ready?s.wheel:wheel;const Vec3 velocity=wheel-previous;s.wheel=wheel;s.ready=true;
  if(floor)s.airborne=0;else if(s.airborne<10)++s.airborne;
  const bool active=brakeDrifting&&!off&&s.airborne<10;
  if(active)++brakeFrames;
  for(unsigned j=0;j<BrakeSlots;++j){
   const unsigned slot=BrakeFirstSlot+racer*BrakeSlots+j;
   if(off||(bike&&j)){e.kill(slot);s.active[j]=false;continue;}
   // KartBrakeEffects' reading of the same helper: the wheel's previous
   // position, its motion, the local / CPU emission ratio and life.
   auto frame=pose;frame.origin=previous;
   if(active&&!s.active[j])e.kill(slot);
   if(active)e.create(slot,brake_,frame,uint8_t(2+racer));
   else if(s.active[j])e.followFade(slot);
   e.move(slot,frame);e.setVelocity(slot,velocity*(local?1.25f:1.1f));
   if(active){e.setEmissionRatio(slot,local?.5f:.1f);e.setParticleLife(slot,local?15:10);}
   s.active[j]=active;
  }
 }
 // Any racer's RaceEffects roots: purple UMT roots at its rear wheels (a kart
 // other than the local one, whose are DriftEffects'), orange SMT roots at the
 // chassis (an outside-drift bike leaning left or right; the local bike passes
 // its chassis frame and point).
 void stepOpponent(RaceEffects& e,unsigned racer,const EffectFrame& pose,Vec3 rearLeft,Vec3 rearRight,bool bike,
                   bool umt,bool bikeSmt,bool leftFloor,bool rightFloor,bool off){
  if(racer>=MaxRacers)return;
  auto& s=spark_[racer];
  for(unsigned w=0;w<2;++w){auto& t=s.airborne[w];if(w?rightFloor:leftFloor)t=0;else if(t<10)++t;}
  const unsigned base=SparkFirstSlot+racer*SparksPerRacer;
  if(off){for(unsigned j=0;j<SparksPerRacer;++j)e.kill(base+j);s.active={};return;}
  umt=umt&&!bike&&purple();bikeSmt=bikeSmt&&bike&&bikeOrange();
  if(umt)++opponentUmtFrames;
  if(bikeSmt)++opponentBikeSmtFrames;
  const uint8_t group=uint8_t(2+racer);
  for(unsigned j=0;j<SparksPerRacer;++j){
   const unsigned slot=base+j;
   auto frame=pose;int spec=-1;bool active=false;
   if(bike){
    if(j<2){spec=orange_[j];frame.origin=rearRight;active=bikeSmt&&s.airborne[1]<10;}
   }else{
    const unsigned wheel=j/2;spec=purple_[j];frame.origin=wheel?rearRight:rearLeft;active=umt&&s.airborne[wheel]<10;
   }
   if(spec<0){if(s.active[j])e.kill(slot);s.active[j]=false;continue;}
   if(active&&!s.active[j])e.kill(slot);
   if(active)e.create(slot,spec,frame,group);
   else if(s.active[j])e.followFade(slot);
   e.move(slot,frame);s.active[j]=active;
  }
 }
 // QA counts per race (runtime.log "rr kart effects").
 unsigned brakeFrames=0,umtTurboFrames=0,opponentUmtFrames=0,opponentBikeSmtFrames=0;
 // DIAG (D1 check): physics steps x racers with a charged UMT (drift state 4) / a UMT boost, every racer.
 unsigned umtChargedSteps=0,umtBoostSteps=0;
private:
 struct Brake {Vec3 wheel{};unsigned airborne=0;bool ready=false;std::array<bool,BrakeSlots> active{};};
 struct Spark {std::array<unsigned,2> airborne{};std::array<bool,SparksPerRacer> active{};};
 std::array<Brake,MaxRacers> brakes_{};
 std::array<Spark,MaxRacers> spark_{};
 std::array<int,4> purple_{-1,-1,-1,-1};
 std::array<int,2> orange_{-1,-1};
 int turbo_=-1,brake_=-1;
 bool flameUmt_=false,flameNormal_=false;
};
}
