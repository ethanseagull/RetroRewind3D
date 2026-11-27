#pragma once
// Retro Rewind's skin voices and sound effects (Race/CustomCharacterVoice.cpp,
// Sound/CustomCharacterSoundEffects.cpp at 5211cdce). A skin slot speaks with
// its own voice when /sound holds GRP_VO_<CODE>-<slot><type>.<brwsd|brbnk>
// files, authored for another character's voice layout when they carry a
// .<source> suffix; a <c>-<slot>.silent slot has no voice; a local skinned
// racer's <fileId>.<c>-<slot>.<ext> replaces that BRSAR file (688: the race UI
// bank). In a race each racer with a skin voice takes an alias, a character
// not in the race whose voice tables match the source's; its voice groups
// load in place of the racer's own, patched with the skin's files (or the
// source's group items where the skin has none), and its pickers play them.
// The data: stream.pak audio/rr-voice/ (tools/cook_rr_voices.py); without it
// everything stays retail.
#include <mkw/sound_system.hpp>
#include <cstdint>
#include <vector>

namespace mkw::rrvoice {
// The skin sound index was found (audio/rr-voice/index.bin).
bool available();
// One race player's voice (LoadCharacterVoices): alias (-1: none), source
// (the character whose layout the skin's files follow), custom (the slot has
// voice files: the source's action table, no Luma), silent (a .silent slot).
struct Racer { std::int8_t alias = -1, source = -1; bool custom = false, silent = false; std::uint8_t slot = 0; };
// At race load: every player's character (Mii ids 24 and up have none) and
// skin slot (Race/CustomCharacters.cpp GetPlayerCustomCharacterSlot).
void assign(const std::uint8_t* characters, const std::uint8_t* slots, const bool* local, unsigned count);
void clear();
const Racer& racer(unsigned player);
// The voice character of a player: its alias, or its own character.
unsigned voiceCharacter(unsigned player, unsigned character);
// CreateTicoModelForCustomVoice: a Rosalina skin with its own voice or a
// silent one races without Luma (and HoldRosalinaLumaSound mutes 0xf68/0xf69).
bool ownVoice(unsigned character, unsigned slot);
// GetAliasedVoiceGroupId: a voice group of the player's character as its
// alias's group of the same type (the group itself without an alias).
std::uint32_t aliasGroup(unsigned player, std::uint32_t group);
// The race scene's foreign files: each alias voice group's items
// (PatchLoadedCustomVoiceGroup) and the local skinned racers' loose sound
// effect files (PatchLoadedGroupItemWithCustomSoundEffect), for `groups`.
// Files of `residentGroups` keep every wave resident.
void raceOverrides(const std::vector<std::uint32_t>& groups, const std::vector<std::uint32_t>& residentGroups,
                   std::vector<SoundSystem::Scene::Override>& out);
// PlayCustomMenuVoice: the character page's voice for a skin. custom: play
// one of [first, first + count) once `file` holds `data` (the scene's extra
// file); silent: no voice; neither: the retail voice.
struct MenuVoice { bool custom = false, silent = false; std::uint32_t file = 0xFFFFFFFFu, first = 0, count = 0; const snd::ForeignFile* data = nullptr; };
MenuVoice menuVoice(unsigned character, unsigned slot);
// DIAG: a line appended to sdmc:/3ds/RetroRewind3D/skin-voice.txt (nothing in release builds).
void diag(const char* format, ...);
}
