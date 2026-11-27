#pragma once
#include <algorithm>
#include <cstdint>
namespace mkw {
// Local KartEffect::UpdateStartUpEffects, RMCU 80696f0c. The original
// rear-wheel table [0x1a,0x1d) contains start0, start1 AND start2, not
// mutually exclusive charge tiers. Effect +0x15/16/18 holds a requested
// post-start duration (8069d380); the first request tick leaves handles alone.
class KartStartEffects {
public:
 static constexpr int Hold=-1;
 int step(unsigned raceTimer,bool preview,bool countdown,bool accelerator,
          bool leftGround,bool rightGround,bool bike,uint32_t serial,int duration){
  if(preview)return Hold;
  if(serial!=serial_){serial_=serial;requested_=true;frame_=0;duration_=duration;}
  if(raceTimer>2000)return Hold;
  const bool first=requested_&&frame_==0;
  int wheels=0;
  if(countdown&&accelerator)wheels=(leftGround?1:0)|(!bike&&rightGround?2:0);
  else if(first)wheels=Hold;
  else if(requested_&&frame_<duration_)wheels=(leftGround?1:0)|(!bike&&rightGround?2:0);
  frame_=std::min(frame_+1,1000);
  return wheels;
 }
 // Retro Rewind "Clear Exhaust Pipe Boost Particle After Damage" (Extra.cpp:527-546, kmCall
 // USA 0x80563138 in KartAction::calc, where a finished action ends): Effects::Player +0x18
 // (this duration) = 0, so the post-start table does not come back after a hit. Call once per
 // tick with whether the kart is in an action; under Retro Rewind rules only. DIAG off:
 // no-start-fx-clear.txt (main.cpp).
 static inline bool clearOnActionEnd=true;
 void action(bool inAction){if(clearOnActionEnd&&inAction_&&!inAction)duration_=0;inAction_=inAction;}
private:
 uint32_t serial_=0;int frame_=0,duration_=0;bool requested_=false,inAction_=false;
};
}
