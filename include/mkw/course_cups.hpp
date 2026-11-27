#pragma once
// Race cups over the course catalog (tools/course_catalog.py): the eight
// retail cups hold catalog indices 0-31, four each; the Battle arenas are
// 32-41; Retro Rewind tracks follow from 42: main tracks four to a cup (the
// last cup may hold fewer), then their variants, which belong to their main
// track's cup and slot; then Retro Rewind's battle arenas (RetroArenaFirst),
// four to a battle cup (cup ids RaceCupCount and up). Kinoko-free, so host
// tools can compile the menus with it.
#include <mkw/retro_rewind_courses.hpp>
namespace mkw {
inline constexpr unsigned RetroFirstCourse=42;
inline constexpr unsigned RetailCupCount=8;
inline constexpr unsigned RaceCupCount=RetailCupCount+unsigned(RetroCupNames.size());
// Retro Rewind's battle cups (BattleExpansion.cpp, CupsConfig btCups) follow its race cups.
inline constexpr unsigned RetroArenaCount=unsigned(RetroArenaNames.size());
inline constexpr unsigned BattleCupCount=(RetroArenaCount+3)/4;
inline constexpr unsigned AllCupCount=RaceCupCount+BattleCupCount;
constexpr bool battleCup(unsigned cup){return cup>=RaceCupCount&&cup<AllCupCount;}
constexpr unsigned cupFirstCourse(unsigned cup){return cup<RetailCupCount?cup*4:cup<RaceCupCount?RetroFirstCourse+(cup-RetailCupCount)*4:RetroArenaFirst+(cup-RaceCupCount)*4;}
constexpr unsigned cupCourseCount(unsigned cup){
 if(cup<RetailCupCount)return 4;
 if(battleCup(cup)){const unsigned left=RetroArenaCount-(cup-RaceCupCount)*4;return left<4?left:4;}
 if(cup>=RaceCupCount)return 0;
 const unsigned left=RetroMainCount-(cup-RetailCupCount)*4;
 return left<4?left:4;
}
constexpr bool retroCourse(unsigned course){return course>=RetroFirstCourse&&course<RetroFirstCourse+RetroCourseNames.size();}
constexpr bool retroArena(unsigned course){return course>=RetroArenaFirst&&course<RetroArenaFirst+RetroArenaCount;}
// Any battle arena: the ten retail ones (catalog 32-41) or Retro Rewind's.
constexpr bool arenaCourse(unsigned course){return (course>=32&&course<42)||retroArena(course);}
constexpr bool raceCourse(unsigned course){return course<32||retroCourse(course);}
// A variant's main track; any other course is its own.
constexpr unsigned mainCourse(unsigned course){return retroCourse(course)?RetroFirstCourse+RetroParent[course-RetroFirstCourse]:course;}
constexpr unsigned courseCup(unsigned course){return course<32?course/4:retroCourse(course)?RetailCupCount+(mainCourse(course)-RetroFirstCourse)/4:retroArena(course)?RaceCupCount+(course-RetroArenaFirst)/4:0u;}
constexpr unsigned courseCupSlot(unsigned course){return course<32?course%4:retroCourse(course)?(mainCourse(course)-RetroFirstCourse)%4:retroArena(course)?(course-RetroArenaFirst)%4:0u;}
// The cup page shows eight cups at a time; its arrows turn the pages.
inline constexpr unsigned CupsPerPage=8;
// Retro Rewind's cup order (CupsConfig, GetNextCupId): one circular list of
// its own cups in order, two to a column, as 6.13.5 shows offline (its cups
// hold its own copies of all 32 retail courses, so the retail cups are not
// listed). Without Retro Rewind tracks the list is the eight retail cups,
// column-major (Mushroom/Shell, Flower/Banana, Star/Leaf, Special/Lightning).
// The eight retail cups in that order (CupsConfig::ConvertCup_IdxToPulsarId 0-7: Mushroom,
// Shell, Flower, Banana, Star, Leaf, Special, Lightning; idToCourseId).
constexpr unsigned retailCupAtPosition(unsigned p){p%=RetailCupCount;return p%2?p/2+4:p/2;}
constexpr unsigned retailCupPosition(unsigned cup){return cup<4?cup*2:(cup-4)*2+1;}
inline constexpr bool RetroCupsOnly=RaceCupCount>RetailCupCount;
inline constexpr unsigned CupListCount=RetroCupsOnly?RaceCupCount-RetailCupCount:RetailCupCount;
constexpr unsigned cupAtPosition(unsigned p){p%=CupListCount;return RetroCupsOnly?RetailCupCount+p:retailCupAtPosition(p);}
constexpr unsigned cupPosition(unsigned cup){return RetroCupsOnly?(cup>=RetailCupCount?cup-RetailCupCount:0):retailCupPosition(cup);}
// Offline battle with Retro Rewind's arenas (CupsConfig::GetNextCupId, isBattle):
// the list is its battle cups alone, in order.
inline constexpr bool RetroBattle=BattleCupCount>0;
constexpr unsigned cupListCount(bool battle){return battle&&RetroBattle?BattleCupCount:CupListCount;}
constexpr unsigned cupAtPosition(unsigned p,bool battle){return battle&&RetroBattle?RaceCupCount+p%BattleCupCount:cupAtPosition(p);}
constexpr unsigned cupPosition(unsigned cup,bool battle){return battle&&RetroBattle?(battleCup(cup)?cup-RaceCupCount:0):cupPosition(cup);}
// A main track's variants (catalog 42 + RetroMainCount and up): how many, and
// the catalog course of the n-th (1-based).
inline unsigned courseVariantCount(unsigned course){
 if(!retroCourse(course)||mainCourse(course)!=course)return 0;
 unsigned n=0;for(unsigned i=RetroMainCount;i<RetroCourseNames.size();++i)n+=RetroFirstCourse+RetroParent[i]==course;
 return n;
}
inline unsigned courseVariant(unsigned course,unsigned n){
 if(!n)return course;
 for(unsigned i=RetroMainCount;i<RetroCourseNames.size();++i)if(RetroFirstCourse+RetroParent[i]==course&&!--n)return RetroFirstCourse+i;
 return course;
}
inline constexpr unsigned CupPageCount=(RaceCupCount+CupsPerPage-1)/CupsPerPage;
}
