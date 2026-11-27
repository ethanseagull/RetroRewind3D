#pragma once
// Retro Rewind's Extended Teams in offline Team VS (UI/ExtendedTeamSelect,
// Pulsar 5211cdce): VS with teams is always Extended Teams offline
// (ExtendedTeamManager::IsActivated); Racedata_InitRace configures the teams
// (ConfigureOfflineTeams) and clears the team flag, so the race itself is a
// normal VS race. Player i is in team i / N (N = SETTING_EXTENDEDTEAMSPLAYERS:
// 2, 3, 4 or 6; the shuffle there only orders Mii indexes), up to six teams
// with colours (red, orange, yellow, green, blue, purple) shuffled at a set's
// first race (RandomizeTeamColors). The colours mark the name balloons, the
// result rows and the map icons of the player's teammates.
#include <array>
#include <cstdint>
namespace rr {
struct ExtendedTeams {
 bool active=false;
 std::array<std::uint8_t,12> team{};
 std::array<std::uint8_t,6> colour{{0,1,2,3,4,5}}; // teamColors[team]
 // ExtendedTeamSelect.cpp TEAM_COLORS[].color.
 static constexpr std::uint8_t Colours[6][3]={{255,0,0},{255,165,0},{255,255,0},{0,255,0},{0,64,255},{128,0,128}};
 static unsigned perTeam(unsigned setting){return setting==1?3u:setting==2?4u:setting==3?6u:2u;}
 void configure(unsigned players,unsigned setting){
  const unsigned n=perTeam(setting);
  for(unsigned i=0;i<team.size();++i)team[i]=std::uint8_t(i<players?i/n:5);
 }
 // RandomizeTeamColors: a Fisher-Yates shuffle of the six colours.
 template<class Next> void shuffleColours(Next&& nextLimited){
  for(unsigned i=0;i<6;++i)colour[i]=std::uint8_t(i);
  for(unsigned i=6;i>1;--i){const unsigned other=nextLimited(i);const auto c=colour[i-1];colour[i-1]=colour[other];colour[other]=c;}
 }
 // RGBA of a racer's team colour (opaque).
 std::uint32_t rgba(unsigned racer)const{
  const auto* c=Colours[colour[team[racer<12?racer:0]%6]%6];
  return std::uint32_t(c[0])<<24|std::uint32_t(c[1])<<16|std::uint32_t(c[2])<<8|0xffu;
 }
 bool sameTeam(unsigned a,unsigned b)const{return a<12&&b<12&&team[a]==team[b];}
};
inline ExtendedTeams& extendedTeams(){static ExtendedTeams t;return t;}
}
