#pragma once
// The one-player HUD slot gradient (CtrlRaceBase::HudSlotColorEnable, USA
// 0x807e2674, palette 0x8088fd18). Retail: the mean of the slot's two
// colours, (255,255,0) and (210,170,0), on the top corners and +(40,130,40)
// per lower corner, clamped and cumulative. Retro Rewind (UI/UIColor.cpp)
// replaces that function's SetVtxColor (GetHUDRaceColor, PAL 0x807ec1dc =
// USA 0x807e2930) with one local player: its SETTING_HUDCOLOR colour on the
// top corners (indices 0, 1) and that colour less 20 per channel on the
// lower ones. Set for each race by src/main.cpp (every course when the
// build has Retro Rewind's data, as Pulsar's patch has no course check).
#include <cstdint>

namespace mkw {
// The top colour, 0xRRGGBB00, and whether Retro Rewind's rule applies.
inline std::uint32_t hudSlotTop=0xe8d40000u;
inline bool hudSlotRetroRewind=false;
// Lower-corner shade n (0 = top corner); alpha 255.
inline std::uint32_t hudSlotShade(unsigned n){
 auto channel=[&](unsigned shift,unsigned add){
  const unsigned c=(hudSlotTop>>shift)&255u;
  const unsigned v=hudSlotRetroRewind?(n&&c>20u?c-20u:n?0u:c):c+add*n;
  return (v>255u?255u:v)<<shift;
 };
 return channel(24,40)|channel(16,130)|channel(8,40)|0xffu;
}
// The mean of the slot's two colours (ControlManipulator::GetHudSlotIdColor,
// USA 0x805d596c), truncated, alpha 255: the local racer's map searchlight
// (CtrlRace2DMapCharacter init, USA 0x807e1708: the "light" material's C0
// and C1) and own name balloon line (CtrlRaceBalloon, USA 0x807e5d3c).
// Retail: (232,212,0), the top colour above. Retro Rewind's GetHUDSlotColor
// (PAL 0x805f0440) with one local player: the HUD Colour and that colour
// less 50 per channel (GetHUDColor), so White gives (230,230,230).
inline std::uint32_t hudSlotMean(){
 if(!hudSlotRetroRewind)return hudSlotTop|0xffu;
 auto channel=[&](unsigned shift){
  const unsigned c=(hudSlotTop>>shift)&255u;
  return ((c+(c>50u?c-50u:0u))/2u)<<shift;
 };
 return channel(24)|channel(16)|channel(8)|0xffu;
}
inline constexpr std::uint32_t RetailHudSlotTop=0xe8d40000u;
// UIColor.cpp hudColors: White, Black, Red, Orange, Yellow, Green, Blue,
// Purple, Pink, Magenta, Cyan, Teal.
inline std::uint32_t rrHudSlotTop(unsigned setting){
 static constexpr std::uint8_t colors[12][3]={{255,255,255},{60,60,60},{232,46,46},{245,129,47},{243,232,37},{169,255,69},
                                               {64,99,227},{96,38,158},{255,192,203},{255,0,255},{36,224,255},{0,128,128}};
 const auto& c=colors[setting<12?setting:0];
 return std::uint32_t(c[0])<<24|std::uint32_t(c[1])<<16|std::uint32_t(c[2])<<8;
}
}
