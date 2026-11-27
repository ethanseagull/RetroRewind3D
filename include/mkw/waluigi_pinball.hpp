#pragma once
// DS Waluigi Pinball (Retro Rewind track 78: catalog course 120 and its mirror)
// sounds the way Mario Kart 7 plays them on its remake of the course, with MK7's
// own sound data (the user's dump; repo exception of Nov 21: assets/waluigi_pinball,
// appended to the sound archive by tools/cook_audio.py). Every other course is
// untouched. MK7 addresses are its code.bin load addresses (0x100000 base).
//
// - Course sound gates (kart collision 0x2d6968): a kart whose KCL contact has
//   type 0x1B calls 0x3ce44c(its kart sound, variant): variant 0 plays
//   SE_CRD_WP_PINBALL_START_ROAD (the launch arpeggio), 1 SE_CRD_WP_PINBALL_LOST
//   (ball lost), on the kart's 3D sound actor (0x3cfb48: one of its four
//   handles; the sounds' 3D flags are 0xf), only for the player's kart (+0x1f0,
//   the flag that also picks SE_KT_GLIDER_OPEN_PL over _EN at 0x3ce398), and only
//   when the variant differs from the last one this kart triggered (+0x183), so
//   the gates alternate: once per lap each, the first launch included.
//   Retro Rewind's track has no such triangles; the two gates below are MK7's
//   course.kcl gates moved into its coordinates.
// - Lap and position sounds (race sound events 0x3c8ed8, course 0x17): the lap
//   event plays SE_CRD_WP_PINBALL_LAP instead of SE_RC_LAP, a better position
//   SE_CRD_WP_PINBALL_RANKUP, or _RANKTOP when the new place is 1st, instead of
//   SE_RC_RANK_UP(_TOP). The final-lap fanfare and the music are not changed.
#include <mkw/asset_pack.hpp>
#include <mkw/snd_3d.hpp>
#include <mkw/snd_engine.hpp>
#include <mkw/sound_ids.hpp>
#include <mkw/sound_system.hpp>
#include <game/system/ResourceManager.hh>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mkw::wpinball {
inline constexpr std::uint32_t StartRoad = snd::id::SE_CRD_WP_PINBALL_START_ROAD, Lost = snd::id::SE_CRD_WP_PINBALL_LOST,
 Lap = snd::id::SE_CRD_WP_PINBALL_LAP, RankUp = snd::id::SE_CRD_WP_PINBALL_RANKUP, RankTop = snd::id::SE_CRD_WP_PINBALL_RANKTOP;

// The race runs DS Waluigi Pinball's own archive (Race/Course/rr/78.szs), mirror included.
inline bool active() {
 const char* archive = Kinoko::System::ResourceManager::courseArchive();
 return archive && !std::strcmp(archive, "rr/78");
}

// MK7's two type 0x1B gates in Retro Rewind's coordinates (mirror races keep the
// course's own coordinates). A plane across the way at `z`, between x0..x1 and y0..y1.
// - Variant 0, START_ROAD: MK7's gate spans z 2906..2989 of its plunger lane,
//   between its launch trigger (type 0x1C, z 3090) and the flight; its lap line
//   is at z 4005. Mapped by those two (Retro Rewind: lap line CKPT 0 at z 49737,
//   cannon KCL type 0x11 at z 38445, 12.34 units per MK7 unit), its middle lands
//   at z 36687, x 17350 +- 1592 (MK7 x 1257..1515 around its lane's 1386), a
//   few frames into the cannon flight. Height: the flight's, generously.
// - Variant 1, LOST: MK7's gate lies across the gap between the flippers
//   (x -173..173, z 4061..4125, just past the lap line's z on the other side of
//   the table); Retro Rewind's flipper walls narrow to the drain at z 50906,
//   x +-1968 (KCL walls 0x4c), where the drop starts.
struct Gate { float z, x0, x1, y0, y1; };
inline constexpr Gate Gates[2] = {{36687.0f, 15758.0f, 18942.0f, 11000.0f, 20000.0f},
                                  {50906.0f, -2100.0f, 2100.0f, 11000.0f, 15000.0f}};
// The gate a kart's move from `a` to `b` crosses (either way): its variant, or -1.
// A jump longer than any drive (a respawn) crosses nothing.
inline int crossed(const snd::Vec3f& a, const snd::Vec3f& b) {
 const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
 if (dx * dx + dy * dy + dz * dz > 4000.0f * 4000.0f) return -1;
 for (int v = 0; v < 2; ++v) {
  const Gate& g = Gates[v];
  if ((a.z - g.z) * (b.z - g.z) > 0.0f || a.z == b.z) continue;
  const float t = (g.z - a.z) / dz, x = a.x + dx * t, y = a.y + dy * t;
  if (x >= g.x0 && x <= g.x1 && y >= g.y0 && y <= g.y1) return v;
 }
 return -1;
}
inline std::uint32_t gateSound(int variant) { return variant == 0 ? StartRoad : variant == 1 ? Lost : 0; }

// The sounds' sequence and bank (tools/cook_audio.py appends them to the
// archive without BRSAR data), read from stream.pak for the race scene; every
// wave resident (225 KB).
inline constexpr const char* SeqPath = "audio/rr/strm/ds_waluigi_pinball_se.brseq";
inline constexpr const char* BankPath = "audio/rr/strm/ds_waluigi_pinball_se.brbnk";
inline const std::uint32_t* sceneFiles() {
 static const std::uint32_t files[2] = {snd::id::WaluigiPinballSeqFile, snd::id::WaluigiPinballBankFile};
 return files;
}
inline std::uint32_t readBe32(const char* path, std::size_t at) {
 std::uint8_t b[4] = {};
 return pack::readRange(path, at, b, 4) ? std::uint32_t(b[0]) << 24 | std::uint32_t(b[1]) << 16 | std::uint32_t(b[2]) << 8 | b[3] : 0u;
}
// Both files' ForeignFiles (read once; they live for the session), appended to a
// scene's overrides; false when the pack lacks them.
inline bool appendOverrides(std::vector<SoundSystem::Scene::Override>& out) {
 static snd::ForeignFile seq, bank;
 static int ready = -1;
 if (ready < 0) {
  ready = 0;
  const snd::Archive* archive = SoundSystem::instance().archive();
  const std::uint32_t seqSize = readBe32(SeqPath, 8), bankSize = readBe32(BankPath, 8);
  const std::uint32_t rwar = (bankSize + 31) & ~31u, rwarSize = bankSize ? readBe32(BankPath, rwar + 8) : 0;
  const snd::FileEntry* file = archive ? archive->file(snd::id::WaluigiPinballBankFile) : nullptr;
  if (seqSize && bankSize && rwarSize && file && readBe32(BankPath, rwar) == 0x52574152u) {   // "RWAR"
   seq.key = "wp:mk7-seq"; seq.mainPath = SeqPath; seq.mainSize = seqSize; seq.residentAll = true;
   bank.key = "wp:mk7-bank"; bank.mainPath = BankPath; bank.mainSize = bankSize;
   bank.wavePath = BankPath; bank.waveOffset = rwar; bank.waveSize = rwarSize; bank.residentAll = true;
   for (std::uint32_t i = 0; i < file->waveCount; ++i)
    if (const snd::WaveEntry* e = archive->wave(snd::id::WaluigiPinballBankFile, i)) bank.waves.push_back(*e);
   ready = bank.waves.size() == file->waveCount ? 1 : 0;
  }
 }
 if (ready != 1) return false;
 out.push_back({snd::id::WaluigiPinballSeqFile, &seq});
 out.push_back({snd::id::WaluigiPinballBankFile, &bank});
 return true;
}
}
