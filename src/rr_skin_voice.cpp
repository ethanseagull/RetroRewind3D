// Retro Rewind's skin voices and sound effects: a port of
// Race/CustomCharacterVoice.cpp (LoadCharacterVoices, FindCustomVoiceSource,
// PatchLoadedCustomVoiceGroup, PlayCustomMenuVoice) and
// Sound/CustomCharacterSoundEffects.cpp (FindLooseSoundEffectPath) at 5211cdce,
// onto this engine's per-file data (snd::ForeignFile). Addresses are PAL as in
// that source. The Wii looks files up case-insensitively (DVD FST); the index
// (tools/cook_rr_voices.py) holds lower-case names.
#include <mkw/rr_skin_voice.hpp>
#include <mkw/asset_pack.hpp>
#include <mkw/race_voice_tables.hpp>
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>

namespace mkw::rrvoice {
namespace {
using snd::u8; using snd::u16; using snd::u32; using snd::InvalidId;
constexpr unsigned CharacterCount = 24;   // Driver::CHARACTER_COUNT
// CharacterActor::charactersGroupIds (808afb58; USA 808ab4a0, race_sound.cpp VoiceGroup).
constexpr u16 CharacterGroup[CharacterCount] = {
 0x46, 0xe0, 0x12f, 0x143, 0xed, 0x119, 0xbc, 0x56, 0x109, 0x150, 0x6a, 0x11b,
 0xce, 0xfa, 0x11a, 0x86, 0x77, 0x93, 0xaf, 0x15d, 0xa0, 0x16b, 0x15e, 0x178};
// ArchiveMgr::GetKartArchivePostfix (805419c8), by character id.
constexpr const char* Postfix[CharacterCount] = {"mr", "bpc", "wl", "kp", "bds", "ka", "bmr", "lg", "ko", "dk", "ys", "wr",
                                                 "blg", "kk", "nk", "ds", "pc", "ca", "dd", "kt", "jr", "bk", "fk", "rs"};
// sVoiceSourceNames.
constexpr const char* SourceName[CharacterCount] = {
 "mario", "baby_peach", "waluigi", "bowser", "baby_daisy", "drybones", "baby_mario", "luigi", "toad", "donkey_kong", "yoshi", "wario",
 "baby_luigi", "toadette", "koopa_troopa", "daisy", "peach", "birdo", "diddy_kong", "king_boo", "bowser_jr", "dry_bowser", "funky_kong", "rosalina"};
constexpr unsigned SourceBoost = 6, SourceStunt1Flip = 0xB;   // Audio::CHARACTER_SOURCE_*
constexpr u8 KindRwsd = 1, KindRbnk = 2, KindRseq = 3, KindRstm = 4;
constexpr const char* Folder = "audio/rr-voice/";

struct Entry { std::string name; u32 mainSize = 0, rwarOffset = 0, rwarSize = 0; std::vector<snd::WaveEntry> waves; };
struct Group { u32 id; std::string label, code, type; };   // GRP_VO_<code><type>
struct Index {
 bool tried = false, loaded = false;
 std::vector<Group> groups;
 std::unordered_map<std::string, u32> byLabel;
 std::unordered_map<u32, unsigned> byId;
 std::vector<u8> kinds;
 std::vector<Entry> entries;   // sorted by name
 std::string codes[CharacterCount];
 std::deque<snd::ForeignFile> pool; std::deque<std::string> strings;
 std::unordered_map<std::string, const snd::ForeignFile*> byKey;
};
Index& index() { static Index i; return i; }

u32 le32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }
std::string lower(std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
bool equalCode(const std::string& a, const std::string& b) { return lower(a) == lower(b); }   // EqualCharacterCode

// GetVoiceGroupParts: GRP_VO_<code>_<rest>; type is "_<rest>".
bool groupParts(const std::string& label, std::string& code, std::string& type) {
 if (label.compare(0, 7, "GRP_VO_")) return false;
 const size_t sep = label.find('_', 7);
 if (sep == std::string::npos || sep == 7 || sep - 7 >= 0x20) return false;
 code = label.substr(7, sep - 7); type = label.substr(sep);
 return true;
}

bool load() {
 Index& x = index();
 if (x.tried) return x.loaded;
 x.tried = true;
 std::vector<u8> d;
 if (!pack::read("audio/rr-voice/index.bin", d) || d.size() < 12 || std::memcmp(d.data(), "RRVI", 4) || le32(d.data() + 4) != 1) return false;
 size_t at = 8;
 auto need = [&](size_t n) { return at + n <= d.size(); };
 if (!need(4)) return false;
 const u32 groups = le32(d.data() + at); at += 4;
 for (u32 i = 0; i < groups; ++i) {
  if (!need(3)) return false;
  Group g; g.id = u32(d[at]) | u32(d[at + 1]) << 8; const u8 n = d[at + 2]; at += 3;
  if (!need(n)) return false;
  g.label.assign(reinterpret_cast<const char*>(d.data() + at), n); at += n;
  if (!groupParts(g.label, g.code, g.type)) continue;
  x.byLabel[g.label] = g.id; x.byId[g.id] = unsigned(x.groups.size()); x.groups.push_back(std::move(g));
 }
 if (!need(4)) return false;
 const u32 files = le32(d.data() + at); at += 4;
 if (!need(files)) return false;
 x.kinds.assign(d.begin() + long(at), d.begin() + long(at + files)); at += files;
 if (!need(4)) return false;
 const u32 entries = le32(d.data() + at); at += 4;
 x.entries.reserve(entries);
 for (u32 i = 0; i < entries; ++i) {
  if (!need(1)) return false;
  const u8 n = d[at++];
  if (!need(n + 16u)) return false;
  Entry e; e.name.assign(reinterpret_cast<const char*>(d.data() + at), n); at += n;
  e.mainSize = le32(d.data() + at); e.rwarOffset = le32(d.data() + at + 4); e.rwarSize = le32(d.data() + at + 8);
  const u32 waves = le32(d.data() + at + 12); at += 16;
  if (waves > 4096 || !need(waves * 8u)) return false;
  for (u32 w = 0; w < waves; ++w) e.waves.push_back({le32(d.data() + at + w * 8), le32(d.data() + at + w * 8 + 4)});
  at += waves * 8u;
  x.entries.push_back(std::move(e));
 }
 std::sort(x.entries.begin(), x.entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
 for (unsigned c = 0; c < CharacterCount; ++c)
  if (auto it = x.byId.find(CharacterGroup[c]); it != x.byId.end()) x.codes[c] = x.groups[it->second].code;
 x.loaded = true;
 return true;
}

const Entry* entry(const std::string& name) {
 const auto& v = index().entries;
 const std::string key = lower(name);
 auto it = std::lower_bound(v.begin(), v.end(), key, [](const Entry& e, const std::string& k) { return e.name < k; });
 return it != v.end() && it->name == key ? &*it : nullptr;
}
// IOOverrides::ConvertPathToEntryNumWithLooseOverride: the file is there (usable or not).
bool exists(const std::string& name) { return entry(name) != nullptr; }
// A file Retro Rewind can patch with: ReadVoiceFileLayout succeeded.
const Entry* usable(const std::string& name) { const Entry* e = entry(name); return e && e->mainSize ? e : nullptr; }

const std::string& code(unsigned character) { static const std::string none; return character < CharacterCount ? index().codes[character] : none; }   // GetCharacterVoiceCode

std::string voiceName(const std::string& c, unsigned slot, const std::string& type, const char* ext, const std::string& suffix) {
 char slotText[8]; std::snprintf(slotText, sizeof slotText, "%u", slot);
 std::string n = "GRP_VO_" + c + "-" + slotText + type + "." + ext;
 if (!suffix.empty()) n += "." + suffix;
 return n;
}
bool voiceFileExists(const std::string& c, unsigned slot, const std::string& type, const char* ext, const std::string& suffix) { return exists(voiceName(c, slot, type, ext, suffix)); }
// HasSuffixedVoiceFiles / HasUnsuffixedVoiceFiles (suffix empty).
bool hasVoiceFiles(const std::string& c, unsigned slot, const std::string& suffix, const char* type) {
 if (type) return voiceFileExists(c, slot, type, "brwsd", suffix);
 for (const auto& g : index().groups) {
  if (!equalCode(g.code, c)) continue;
  if (voiceFileExists(c, slot, g.type, "brbnk", suffix) || voiceFileExists(c, slot, g.type, "brwsd", suffix)) return true;
 }
 return false;
}
bool findSource(unsigned character, unsigned slot, std::int8_t& source, std::string& suffix, const char* type = nullptr) {
 const std::string& c = code(character);
 if (c.empty()) return false;
 for (unsigned s = 0; s < CharacterCount; ++s) {
  if (hasVoiceFiles(c, slot, SourceName[s], type)) { source = std::int8_t(s); suffix = SourceName[s]; return true; }
  if (hasVoiceFiles(c, slot, Postfix[s], type)) { source = std::int8_t(s); suffix = Postfix[s]; return true; }
  const std::string sc = lower(code(s));
  if (!sc.empty() && sc != Postfix[s] && hasVoiceFiles(c, slot, sc, type)) { source = std::int8_t(s); suffix = sc; return true; }
 }
 if (!hasVoiceFiles(c, slot, std::string(), type)) return false;
 source = std::int8_t(character); suffix.clear();
 return true;
}
bool silentSlot(unsigned character, unsigned slot) {
 if (character >= CharacterCount) return false;
 char name[32]; std::snprintf(name, sizeof name, "%s-%u.silent", Postfix[character], slot);
 return exists(name);
}

struct Assignment { Racer racer; std::string suffix; };
std::array<Assignment, 12> players;
std::array<std::int8_t, CharacterCount> aliasPlayer;
unsigned playerCount = 0;
std::array<bool, 12> localPlayer{};
std::array<std::uint8_t, 12> baseCharacter{};

u32 groupId(const std::string& label) { auto it = index().byLabel.find(label); return it == index().byLabel.end() ? InvalidId : it->second; }
const Group* group(u32 id) { auto it = index().byId.find(id); return it == index().byId.end() ? nullptr : &index().groups[it->second]; }

// The voice ranges of a character as CharacterActor::voiceRanges[locality][c]: 0x1c types, first and last.
const u16* ranges(unsigned locality, unsigned c) { return &voice::Range[c][locality][0][0]; }
bool sameActions(unsigned a, unsigned b) {   // voiceActionTables[a] == voiceActionTables[b]: the same remap function
 return !std::memcmp(voice::Remap[a], voice::Remap[b], sizeof voice::Remap[a]);
}

const snd::ForeignFile* foreign(snd::ForeignFile f, const std::string& key) {
 Index& x = index();
 if (auto it = x.byKey.find(key); it != x.byKey.end()) return it->second;
 x.strings.push_back(key); f.key = x.strings.back().c_str();
 x.pool.push_back(std::move(f));
 return x.byKey[key] = &x.pool.back();
}
const char* packPath(const std::string& name) {
 static std::unordered_map<std::string, const char*> paths;
 const std::string path = Folder + lower(name);
 if (auto it = paths.find(path); it != paths.end()) return it->second;
 Index& x = index();
 x.strings.push_back(path);
 return paths[path] = x.strings.back().c_str();
}
}

bool available() { return load(); }

void diag(const char* format, ...) {
#ifndef MKW_RELEASE
 if (FILE* f = std::fopen("sdmc:/3ds/RetroRewind3D/skin-voice.txt", "a")) {
  va_list args; va_start(args, format); std::vfprintf(f, format, args); va_end(args);
  std::fputc('\n', f); std::fclose(f);
 }
#else
 (void)format;
#endif
}

void clear() {
 for (auto& p : players) p = Assignment{};
 aliasPlayer.fill(-1); playerCount = 0; localPlayer.fill(false);
}

// LoadCharacterVoices.
void assign(const std::uint8_t* characters, const std::uint8_t* slots, const bool* local, unsigned count) {
 clear();
 if (!load()) return;
 playerCount = std::min(count, 12u);
 bool used[CharacterCount] = {};
 for (unsigned p = 0; p < playerCount; ++p) { baseCharacter[p] = characters[p]; localPlayer[p] = local[p]; if (characters[p] < CharacterCount) used[characters[p]] = true; }
 for (unsigned p = 0; p < playerCount; ++p) {
  const unsigned character = characters[p];
  if (character >= CharacterCount) continue;
  Assignment& a = players[p];
  a.racer.slot = slots[p];
  if (!a.racer.slot || !findSource(character, a.racer.slot, a.racer.source, a.suffix)) {
   a.racer.silent = a.racer.slot != 0 && silentSlot(character, a.racer.slot);
   a.racer.source = -1;
   continue;
  }
  a.racer.custom = true;
  const std::string& target = code(character);
  const unsigned source = unsigned(a.racer.source);
  int best = -1; unsigned bestMatched = 0; bool bestMatches = false;
  for (unsigned alias = 0; alias < CharacterCount; ++alias) {
   if (used[alias]) continue;
   bool matches = sameActions(alias, source);
   for (unsigned locality = 0; locality < 2 && matches; ++locality) {
    const u16* s = ranges(locality, source); const u16* r = ranges(locality, alias);
    // Cannon voices use a separate file, so compare the regular voice layout only.
    for (unsigned i = 0; i < 0x1c * 2; ++i)
     if (s[i] != r[i] && int(s[i]) - s[SourceBoost * 2] != int(r[i]) - r[SourceBoost * 2]) { matches = false; break; }
   }
   const std::string& aliasCode = code(alias);
   unsigned groups = 0, matched = 0;
   for (const auto& g : index().groups) {
    if (!equalCode(g.code, target)) continue;
    ++groups;
    if (groupId("GRP_VO_" + aliasCode + g.type) != InvalidId) ++matched;
   }
   if (best < 0 || (matches && !bestMatches) || (matches == bestMatches && matched > bestMatched)) { best = int(alias); bestMatched = matched; bestMatches = matches; }
   if (matches && matched == groups) break;
  }
  a.racer.alias = std::int8_t(best);
  if (best >= 0) { used[best] = true; aliasPlayer[unsigned(best)] = std::int8_t(p); }
 }
 for (unsigned p = 0; p < playerCount; ++p)
  if (players[p].racer.slot)
   diag("race voice player=%u character=%u slot=%u local=%d custom=%d silent=%d source=%d suffix=%s alias=%d", p, unsigned(characters[p]),
        unsigned(players[p].racer.slot), int(localPlayer[p]), int(players[p].racer.custom), int(players[p].racer.silent), int(players[p].racer.source),
        players[p].suffix.empty() ? "-" : players[p].suffix.c_str(), int(players[p].racer.alias));
}

const Racer& racer(unsigned player) { static const Racer none; return player < playerCount ? players[player].racer : none; }

unsigned voiceCharacter(unsigned player, unsigned character) {
 const Racer& r = racer(player);
 return r.alias >= 0 ? unsigned(r.alias) : character;
}

bool ownVoice(unsigned character, unsigned slot) {
 if (character >= CharacterCount || !slot || !load()) return false;
 std::int8_t source; std::string suffix;
 return findSource(character, slot, source, suffix) || silentSlot(character, slot);
}

// GetAliasedVoiceGroupId.
u32 aliasGroup(unsigned player, u32 g) {
 const Racer& r = racer(player);
 if (r.alias < 0 || !load()) return g;
 const Group* from = group(g);
 if (!from) return g;
 const std::string& aliasCode = code(unsigned(r.alias));
 if (aliasCode.empty()) return g;
 const u32 id = groupId("GRP_VO_" + aliasCode + from->type);
 return id != InvalidId ? id : g;
}

void raceOverrides(const std::vector<u32>& groups, const std::vector<u32>& residentGroups, std::vector<SoundSystem::Scene::Override>& out) {
 out.clear();
 if (!load()) return;
 const snd::Archive* archive = SoundSystem::instance().archive();
 if (!archive) return;
 const auto& kinds = index().kinds;
 auto kind = [&](u32 file) { return file < kinds.size() ? kinds[file] : u8(0); };
 auto add = [&](u32 file, snd::ForeignFile f, const std::string& key) {
  for (const auto& o : out) if (o.file == file) return;   // the first patch of a file stands
  out.push_back({file, foreign(std::move(f), key)});
  diag("race override file=%lu key=%s", (unsigned long)file, key.c_str());
 };
 std::vector<u32> items;
 for (u32 g : groups) {
  const bool resident = std::find(residentGroups.begin(), residentGroups.end(), g) != residentGroups.end();
  archive->groupFiles(g, items);
  // PatchLoadedCustomVoiceGroup: an alias's voice group takes its player's skin files.
  const Group* label = group(g);
  int aliasCharacter = -1;
  if (label) for (unsigned c = 0; c < CharacterCount; ++c) if (!code(c).empty() && equalCode(code(c), label->code)) { aliasCharacter = int(c); break; }
  const int player = aliasCharacter >= 0 ? aliasPlayer[unsigned(aliasCharacter)] : -1;
  if (player >= 0 && players[unsigned(player)].racer.custom) {
   const Assignment& a = players[unsigned(player)];
   const unsigned base = baseCharacter[unsigned(player)];
   const std::string& target = code(base);
   for (size_t index = 0; index < items.size(); ++index) {
    const u32 file = items[index];
    const u8 k = kind(file);
    const char* ext = k == KindRbnk ? "brbnk" : k == KindRwsd ? "brwsd" : nullptr;
    if (!ext) continue;
    std::string type = label->type;
    const Entry* skin = nullptr; std::string skinName;
    for (;;) {
     if (!a.suffix.empty()) { skinName = voiceName(target, a.racer.slot, type, ext, a.suffix); skin = usable(skinName); }
     if (!skin) { skinName = voiceName(target, a.racer.slot, type, ext, std::string()); skin = usable(skinName); }
     if (skin || type.compare(0, 8, "_GOL_TA_")) break;
     type.erase(4, 3);   // _GOL_TA_x -> _GOL_x
    }
    const bool filePatched = skin != nullptr, wavePatched = skin && skin->rwarSize > 0;
    // CopyVoiceGroupItem: the source character's group item where the skin has none.
    unsigned sourceCharacter = a.racer.source < 0 ? base : unsigned(a.racer.source);
    if (sourceCharacter >= CharacterCount || code(sourceCharacter).empty()) sourceCharacter = base;
    u32 sourceGroup = groupId("GRP_VO_" + code(sourceCharacter) + label->type);
    if (sourceGroup == InvalidId && sourceCharacter != base) sourceGroup = groupId("GRP_VO_" + code(base) + label->type);
    u32 copyMain = InvalidId, copyWaves = InvalidId;
    if (sourceGroup != InvalidId) {
     std::vector<u32> sourceItems; archive->groupFiles(sourceGroup, sourceItems);
     if (index < sourceItems.size() && sourceItems[index] != file) {
      const u32 from = sourceItems[index];
      const snd::FileEntry* fe = archive->file(from);
      if (fe && !filePatched && fe->mainSize && kind(from) == k) copyMain = from;
      if (fe && !wavePatched && fe->waveSize) copyWaves = from;
     }
    }
    if (!filePatched && copyMain == InvalidId && !wavePatched && copyWaves == InvalidId) continue;
    snd::ForeignFile f;
    std::string key;
    if (filePatched) { f.mainPath = packPath(skinName); f.mainSize = skin->mainSize; key += "m:" + lower(skinName); }
    else { f.mainFrom = copyMain; key += "m#" + std::to_string(copyMain); }
    if (wavePatched) { f.wavePath = packPath(skinName); f.waveOffset = skin->rwarOffset; f.waveSize = skin->rwarSize; f.waves = skin->waves; key += "|w:" + lower(skinName); }
    else { f.wavesFrom = copyWaves; key += "|w#" + std::to_string(copyWaves); }
    // A bank's sequences reach no per-sound waves here: all of them stay; so
    // do a local racer's result voices (race_sound.cpp keeps their waves).
    f.residentAll = resident || k == KindRbnk || (localPlayer[unsigned(player)] && !label->type.compare(0, 5, "_GOL_"));
    key += f.residentAll ? "|r" : "|c";
    add(file, std::move(f), key);
   }
  }
  // FindLooseSoundEffectPath: /sound/<fileId>.<c>-<slot>.<ext> for a local skinned racer.
  for (u32 file : items) {
   const u8 k = kind(file);
   const char* ext = k == KindRstm ? "brstm" : k == KindRwsd ? "brwsd" : k == KindRbnk ? "brbnk" : k == KindRseq ? "brseq" : nullptr;
   if (!ext) continue;
   for (unsigned p = 0; p < playerCount; ++p) {
    if (!localPlayer[p] || baseCharacter[p] >= CharacterCount || !players[p].racer.slot) continue;
    char name[48]; std::snprintf(name, sizeof name, "%lu.%s-%u.%s", (unsigned long)file, Postfix[baseCharacter[p]], unsigned(players[p].racer.slot), ext);
    const Entry* e = usable(name);
    if (!e) continue;
    snd::ForeignFile f;
    f.mainPath = packPath(name); f.mainSize = e->mainSize;
    std::string key = std::string("m:") + name;
    if (e->rwarSize) { f.wavePath = f.mainPath; f.waveOffset = e->rwarOffset; f.waveSize = e->rwarSize; f.waves = e->waves; key += "|w"; }
    f.residentAll = true;
    add(file, std::move(f), key + "|r");
    break;
   }
  }
 }
}

// PlayCustomMenuVoice (the 256 KB per-HUD buffer limits included: a skin over
// them plays the retail voice, as there).
MenuVoice menuVoice(unsigned character, unsigned slot) {
 MenuVoice v;
 if (character >= CharacterCount || !slot || !load()) return v;
 std::int8_t source; std::string suffix;
 if (!findSource(character, slot, source, suffix, "_PC")) { v.silent = silentSlot(character, slot); diag("menu voice character=%u slot=%u %s", character, slot, v.silent ? "silent" : "retail"); return v; }
 const snd::Archive* archive = SoundSystem::instance().archive();
 if (!archive) return v;
 const u16* r = ranges(0, unsigned(source));
 v.first = r[SourceStunt1Flip * 2]; v.count = u32(r[SourceStunt1Flip * 2 + 1]) - v.first + 1;
 const snd::SoundEntry* first = archive->sound(v.first);
 if (!first || first->type != snd::TypeWave) return MenuVoice{};
 v.file = first->fileId;
 const std::string name = voiceName(code(character), slot, "_PC", "brwsd", suffix);
 const Entry* e = usable(name);
 if (!e || !e->rwarSize || ((e->mainSize + 0x1f) & ~0x1fu) > 0x40000) return MenuVoice{};
 // The waves the sounds' notes play, at most 8, read in 32-byte windows.
 std::vector<u8> main(e->mainSize);
 const char* path = packPath(name);
 u8 header[0x20];
 if (!pack::readRange(path, 0, main.data(), main.size()) || !pack::readRange(path, e->rwarOffset, header, sizeof header)) return MenuVoice{};
 std::vector<u32> firstWave; std::vector<u16> pool;
 if (!snd::rwsdReach(main, firstWave, pool)) return MenuVoice{};
 std::vector<u32> subs; unsigned notes = 0;
 for (u32 id = v.first; id < v.first + v.count; ++id) {
  const snd::SoundEntry* s = archive->sound(id);
  if (!s || s->type != snd::TypeWave || s->data + 1 >= firstWave.size()) return MenuVoice{};
  subs.push_back(s->data);
  notes += firstWave[s->data + 1] - firstWave[s->data];
 }
 if (notes > 8) return MenuVoice{};
 const u32 tableBytes = (((u32(header[0x14]) << 24 | u32(header[0x15]) << 16 | u32(header[0x16]) << 8 | header[0x17]) + 0x1f) & ~0x1fu);
 u32 size = 0x20 + tableBytes + 0x20;
 for (u32 sub : subs)
  for (u32 k = firstWave[sub]; k < firstWave[sub + 1]; ++k) {
   if (pool[k] >= e->waves.size()) return MenuVoice{};
   const u32 start = e->rwarOffset + e->waves[pool[k]].offset;
   size += ((start + e->waves[pool[k]].size + 0x1f) & ~0x1fu) - (start & ~0x1fu);
  }
 if (tableBytes > 0x640 || size > 0x40000 - ((e->mainSize + 0x1f) & ~0x1fu)) return MenuVoice{};
 snd::ForeignFile f;
 f.mainPath = path; f.mainSize = e->mainSize;
 f.wavePath = path; f.waveOffset = e->rwarOffset; f.waveSize = e->rwarSize; f.waves = e->waves;
 f.residentSubs = subs;
 v.data = foreign(std::move(f), "menu:" + lower(name));
 v.custom = true;
 diag("menu voice character=%u slot=%u source=%d file=%lu first=%lu count=%lu key=%s", character, slot, int(source), (unsigned long)v.file,
      (unsigned long)v.first, (unsigned long)v.count, v.data->key);
 return v;
}
}
