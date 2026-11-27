#pragma once
// Retro Rewind tracks borrow a stock slot: the race loads that slot's sound group
// only (RaceRSARPlayer::Prepare), as on the Wii. A track's cannon or its objects from
// other courses then start sounds whose banks are in other courses' groups, and
// those stay silent (DS Waluigi Pinball, GCN Waluigi Stadium slot: the cannon
// tunnel's SE_CC_OBJ_CANNON_MV, the pinballs' SE_CR_GCD_ROCK_*, the tunnel floor's
// SE_CN_VLC_MOVE_FLOOR, the cannon voices). The port loads those files with the
// race scene on Retro Rewind tracks (RaceSound::Setup::extraSounds; DIAG off-file
// no-rr-track-sounds.txt). Sound ids only.
#include <cstdint>

namespace mkw::rrTrackSounds {
// The sounds each course object can start: Kinoko's cueSound calls by object class
// (vendor/kinoko/source/game/field/obj/*.cc) through ObjectDirector's factory, plus
// RMRing (0x211), starGate (0x210) and Karehayama (0x176), which it builds by name.
struct Object { std::uint16_t id; std::uint16_t sounds[6]; };
inline constexpr Object objects[] = {
    {0x70,{0x1e0,0x1e1}},
    {0xcb,{0x36c}},
    {0xcc,{0x2ab,0x2ac,0x2ad,0x2b0,0x2b1}},
    {0xcd,{0x23b,0x23e,0x23f}},
    {0xcf,{0x2ec,0x2ee}},
    {0xd0,{0x1fc,0x206,0x20e,0x210,0x211}},
    {0xd1,{0x1fc,0x206,0x20e,0x210,0x211}},
    {0xd8,{0x348,0x34a}},
    {0xde,{0x1fc,0x206,0x20e,0x210,0x211}},
    {0xe2,{0x26c,0x26e,0x26f}},
    {0xe7,{0x2ab,0x2ac,0x2ad,0x2b0,0x2b1}},
    {0xe8,{0x2ab,0x2ac,0x2ad,0x2b0,0x2b1}},
    {0xea,{0x333}},
    {0xf3,{0x1fc,0x206,0x20e,0x210,0x211}},
    {0x12e,{0x1d7,0x278}},
    {0x144,{0x1f9,0x1fa,0x1fb}},
    {0x176,{0x2e7}},
    {0x18b,{0x35d}},
    {0x191,{0x22a,0x22b}},
    {0x192,{0x264,0x265,0x268,0x269}},
    {0x195,{0x1f0}},
    {0x196,{0x22c,0x22f,0x230,0x231,0x234}},
    {0x197,{0x25f,0x262}},
    {0x198,{0x372,0x373,0x374,0x375,0x376}},
    {0x199,{0x247,0x249,0x24a}},
    {0x19a,{0x264,0x265,0x268,0x269}},
    {0x19b,{0x2bc,0x2bd,0x2be}},
    {0x19c,{0x2b5,0x2b8}},
    {0x19d,{0x29b}},
    {0x1a1,{0x1ef}},
    {0x1a4,{0x256,0x257}},
    {0x1a5,{0x1f0}},
    {0x1a6,{0x2c6}},
    {0x1f7,{0x2d4}},
    {0x1f8,{0x2a2}},
    {0x1f9,{0x2a2}},
    {0x1fb,{0x2a0,0x2a1}},
    {0x1fc,{0x2d3}},
    {0x1fd,{0x1da,0x1db}},
    {0x1ff,{0x384,0x385}},
    {0x200,{0x355,0x356}},
    {0x208,{0x2ca,0x2cb}},
    {0x210,{0x31a,0x31b}},
    {0x211,{0x315,0x316,0x317,0x318}},
    {0x212,{0x1db}},
    {0x216,{0x1db}},
    {0x25c,{0x29d,0x29e,0x29f}},
    {0x25e,{0x2a9,0x2aa}},
};
// Placed sound objects (sound_river, sound_sea, sound_sand_fall...): race_audio_frame.cpp placedSound.
inline constexpr std::uint16_t placed[][2] = {{0x5, 0x21d}, {0x6, 0x21f}, {0x8, 0x221}, {0x9, 0x220},
    {0xa, 0x222}, {0xb, 0x223}, {0xc, 0x226}, {0xd, 0x224}, {0xe, 0x21e}, {0xf, 0x2cd}, {0x10, 0x2b4},
    {0x15, 0x225}};
// A cannon (KMP CNPT): SE_CC_OBJ_CANNON, SE_CC_OBJ_CANNON_MV (KartActor).
inline constexpr std::uint16_t cannon[] = {0x1d0, 0x1d1};

template <class F> void forObject(unsigned id, F&& add) {
    for (const auto& o : objects) if (o.id == id) for (auto s : o.sounds) if (s) add(s);
    for (const auto& p : placed) if (p[0] == id) add(p[1]);
}
// The Wii's own object banks: GroupBankRequester::RequestLoad (USA 80715b98, table
// 8089d6f4: object id, BRSAR bank id) loads an object's bank when the object is built,
// on every course, so these objects keep their sounds on any slot. Objects whose sounds
// sit in a course bank (crab, penguins, cow, Rainbow Road's rings) are not listed: on
// the Wii they stay silent outside their own course's slot.
struct ObjectBank { std::uint16_t id, bank; };
inline constexpr ObjectBank objectBanks[] = {
    {0x66,64},{0x70,68},{0xcd,50},{0xd0,73},{0xd1,72},{0xd3,68},{0xdb,58},{0xdd,67},
    {0xde,74},{0xe2,59},{0xe3,51},{0xe9,48},{0xeb,49},{0xf0,59},{0xf3,74},{0x12e,64},
    {0x13f,64},{0x144,71},{0x15d,78},{0x162,58},{0x165,41},{0x185,41},{0x18c,56},{0x191,47},
    {0x192,57},{0x194,60},{0x195,70},{0x196,48},{0x197,55},{0x199,52},{0x19a,57},{0x1a1,69},
    {0x1a2,64},{0x1a3,61},{0x1a4,54},{0x1a5,70},{0x1a8,54},{0x1a9,76},{0x1aa,60},{0x1ab,53},
    {0x1f5,77},{0x1f6,77},{0x1fd,66},{0x202,66},{0x210,75},{0x212,66},{0x216,66},{0x2bd,45},
    {0x2be,45},{0x2bf,65},{0x2c3,45},{0x2c6,45},{0x2c8,45},{0x2ca,45},{0x2dc,43},{0x2dd,43},
    {0x2eb,44},{0x2ec,44},
};
template <class F> void forObjectBank(unsigned id, F&& add) {
    for (const auto& o : objectBanks) if (o.id == id) add(o.bank);
}
// Course banks the port adds for those objects on Retro Rewind tracks (beyond the Wii,
// like `objects` above; DIAG no-rr-track-sounds.txt leaves them out).
inline constexpr ObjectBank courseBanks[] = {
    {0xe5,82},   // crab: BNK_CR_GBH
    {0x16e,82},   // r_parasol: BNK_CR_GBH
    {0xd7,86},   // penguin_s: BNK_CR_64S
    {0xd8,86},   // penguin_m: BNK_CR_64S
    {0xd9,86},   // penguin_l: BNK_CR_64S
    {0x193,11},   // cow: BNK_CN_MMC
    {0x17a,25},   // StarRing: BNK_CN_RBW
    {0x204,25},   // aurora: BNK_CN_RBW
    {0x183,13},   // Steam: BNK_CN_FCT
    {0x260,15},   // escalator_group: BNK_CN_SHP
    {0x171,24},   // koopaFigure: BNK_CN_KPC
    {0x20c,29},   // quicksand: BNK_CB_RYS
    {0x20c,58},   // quicksand's Thwomp (ObjectQuicksandThwomp, a dossun): BNK_O_DOSSUN
    {0x175,23},   // leaf_effect: BNK_CN_TRE
    {0x164,22},   // Ksticketc: BNK_CN_TGE
};
// Two more (parity Phase 5: the misses left on Retro Rewind tracks; DIAG off-file
// no-rr-more-banks.txt, main.cpp, leaves them out).
inline bool moreCourseBanks = true;
inline constexpr ObjectBank moreBanks[] = {
    {0xd6,21},   // VolcanoBall (SE_CN_VLC_FBALL_FLY/GND/FIRE): BNK_CN_VLC
    {0x12,62},   // entry: a Rainbow fall's SE_CN_RBW_FALL (race_audio.cpp rbwTimer): BNK_O_FALL_ATOMOS
};
template <class F> void forCourseBank(unsigned id, F&& add) {
    for (const auto& o : courseBanks) if (o.id == id) add(o.bank);
    if (moreCourseBanks) for (const auto& o : moreBanks) if (o.id == id) add(o.bank);
}
} // namespace mkw::rrTrackSounds
