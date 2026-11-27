#pragma once
// Retro Rewind catalog entries whose track is a retail course's, file for file (every file in the
// archive has the same contents; only Yaz0 recompression differs): the "Wii" tracks RR left as they
// are, the retail retro tracks and arenas. They draw as that retail course (models, sky, lighting,
// bloom, effects, objects and every retail-only path: Coconut Mall's escalators, palms, glass floor
// and car drivers, Bowser's Castle regions, ...), as the base game draws them. Rules, music, records,
// ghosts, names and the lower screen keep the Retro Rewind entry. Indexes are Courses[] positions
// (cup order for the retail courses, not their course numbers). Pairs from Retro Rewind 6.13.5:
//   48 -> 18  SNES Ghost Valley 2 = SNES Ghost Valley 2  (Race/Course/rr/6.szs = Race/Course/old_obake_sfc.szs)
//   51 -> 28  SNES Mario Circuit 3 = SNES Mario Circuit 3  (Race/Course/rr/9.szs = Race/Course/old_mario_sfc.szs)
//   69 -> 19  N64 Mario Raceway = N64 Mario Raceway  (Race/Course/rr/27.szs = Race/Course/old_mario_64.szs)
//   71 -> 20  N64 Sherbet Land = N64 Sherbet Land  (Race/Course/rr/29.szs = Race/Course/old_sherbet_64.szs)
//   73 -> 31  N64 Bowser's Castle = N64 Bowser's Castle  (Race/Course/rr/31.szs = Race/Course/old_koopa_64.szs)
//   74 -> 26  N64 DK's Jungle Parkway = N64 DK's Jungle Parkway  (Race/Course/rr/32.szs = Race/Course/old_donkey_64.szs)
//   79 -> 21  GBA Shy Guy Beach = GBA Shy Guy Beach  (Race/Course/rr/37.szs = Race/Course/old_heyho_gba.szs)
//   93 -> 25  GBA Bowser Castle 3 = GBA Bowser Castle 3  (Race/Course/rr/51.szs = Race/Course/old_koopa_gba.szs)
//   99 -> 16  GCN Peach Beach = GCN Peach Beach  (Race/Course/rr/57.szs = Race/Course/old_peach_gc.szs)
//   103 -> 27  GCN Mario Circuit = GCN Mario Circuit  (Race/Course/rr/61.szs = Race/Course/old_mario_gc.szs)
//   109 -> 30  GCN DK Mountain = GCN DK Mountain  (Race/Course/rr/67.szs = Race/Course/old_donkey_gc.szs)
//   115 -> 17  DS Yoshi Falls = DS Yoshi Falls  (Race/Course/rr/73.szs = Race/Course/old_falls_ds.szs)
//   118 -> 24  DS Desert Hills = DS Desert Hills  (Race/Course/rr/76.szs = Race/Course/old_desert_ds.szs)
//   119 -> 22  DS Delfino Square = DS Delfino Square  (Race/Course/rr/77.szs = Race/Course/old_town_ds.szs)
//   127 -> 29  DS Peach Gardens = DS Peach Gardens  (Race/Course/rr/85.szs = Race/Course/old_garden_ds.szs)
//   130 -> 0  Wii Luigi Circuit = Luigi Circuit  (Race/Course/rr/88.szs = Race/Course/beginner_course.szs)
//   131 -> 1  Wii Moo Moo Meadows = Moo Moo Meadows  (Race/Course/rr/89.szs = Race/Course/farm_course.szs)
//   133 -> 3  Wii Toad's Factory = Toad's Factory  (Race/Course/rr/91.szs = Race/Course/factory_course.szs)
//   134 -> 4  Wii Mario Circuit = Mario Circuit  (Race/Course/rr/92.szs = Race/Course/castle_course.szs)
//   135 -> 5  Wii Coconut Mall = Coconut Mall  (Race/Course/rr/93.szs = Race/Course/shopping_course.szs)
//   136 -> 6  Wii DK Summit = DK Summit  (Race/Course/rr/94.szs = Race/Course/boardcross_course.szs)
//   138 -> 8  Wii Daisy Circuit = Daisy Circuit  (Race/Course/rr/96.szs = Race/Course/senior_course.szs)
//   139 -> 9  Wii Koopa Cape = Koopa Cape  (Race/Course/rr/97.szs = Race/Course/water_course.szs)
//   140 -> 10  Wii Maple Treeway = Maple Treeway  (Race/Course/rr/98.szs = Race/Course/treehouse_course.szs)
//   141 -> 11  Wii Grumble Volcano = Grumble Volcano  (Race/Course/rr/99.szs = Race/Course/volcano_course.szs)
//   142 -> 12  Wii Dry Dry Ruins = Dry Dry Ruins  (Race/Course/rr/100.szs = Race/Course/desert_course.szs)
//   143 -> 13  Wii Moonview Highway = Moonview Highway  (Race/Course/rr/101.szs = Race/Course/ridgehighway_course.szs)
//   144 -> 14  Wii Bowser's Castle = Bowser's Castle  (Race/Course/rr/102.szs = Race/Course/koopa_course.szs)
//   145 -> 15  Wii Rainbow Road = Rainbow Road  (Race/Course/rr/103.szs = Race/Course/rainbow_course.szs)
//   404 -> 37  SNES Battle Course 4 = SNES Battle Course 4  (Race/Course/rr/old_battle4_sfc.szs = Race/Course/old_battle4_sfc.szs)
//   410 -> 39  N64 Skyscraper = N64 Skyscraper  (Race/Course/rr/old_matenro_64.szs = Race/Course/old_matenro_64.szs)
//   414 -> 38  GBA Battle Course 3 = GBA Battle Course 3  (Race/Course/rr/old_battle3_gba.szs = Race/Course/old_battle3_gba.szs)
//   416 -> 40  GCN Cookie Land = GCN Cookie Land  (Race/Course/rr/old_cookieland_gc.szs = Race/Course/old_CookieLand_gc.szs)
//   423 -> 41  DS Twilight House = DS Twilight House  (Race/Course/rr/old_house_ds.szs = Race/Course/old_House_ds.szs)
//   429 -> 32  Wii Block Plaza = Block Plaza  (Race/Course/rr/block_battle.szs = Race/Course/block_battle.szs)
//   430 -> 33  Wii Delfino Pier = Delfino Pier  (Race/Course/rr/venice_battle.szs = Race/Course/venice_battle.szs)
//   433 -> 36  Wii Thwomp Desert = Thwomp Desert  (Race/Course/rr/sand_battle.szs = Race/Course/sand_battle.szs)
#include <cstddef>

namespace mkw {
inline constexpr unsigned short RetailTwins[][2]={{48,18}, {51,28}, {69,19}, {71,20}, {73,31}, {74,26}, {79,21}, {93,25}, {99,16}, {103,27}, {109,30}, {115,17}, {118,24}, {119,22}, {127,29}, {130,0}, {131,1}, {133,3}, {134,4}, {135,5}, {136,6}, {138,8}, {139,9}, {140,10}, {141,11}, {142,12}, {143,13}, {144,14}, {145,15}, {404,37}, {410,39}, {414,38}, {416,40}, {423,41}, {429,32}, {430,33}, {433,36}};
// The Courses[] index a catalog entry draws as (itself when it has no retail twin).
constexpr unsigned retailTwin(unsigned course){
 for(const auto& p:RetailTwins)if(p[0]==course)return p[1];
 return course;
}
}
