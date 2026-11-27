#include "MapdataGeoObj.hh"

#include "game/system/RaceConfig.hh"
#include "game/system/ResourceManager.hh"
#include "game/system/RetroRewind.hh"

namespace Kinoko::System {

MapdataGeoObj::MapdataGeoObj(const SData *data) : m_rawData(data) {
    EGG::RamStream stream = EGG::RamStream(data, sizeof(SData));
    read(stream);
}

void MapdataGeoObj::read(EGG::Stream &stream) {
    m_id = stream.read_u16();
    m_padding = stream.read_u16();
    m_pos.read(stream);
    m_rot.read(stream);
    m_scale.read(stream);
    m_pathId = stream.read_s16();

    for (auto &setting : m_settings) {
        setting = stream.read_u16();
    }

    m_presenceFlag = stream.read_u16();
}

MapdataGeoObjAccessor::MapdataGeoObjAccessor(const MapSectionHeader *header)
    : MapdataAccessorBase<MapdataGeoObj, MapdataGeoObj::SData>(header) {
    init(reinterpret_cast<const MapdataGeoObj::SData *>(m_sectionHeader + 1),
            parse<u16>(m_sectionHeader->count));
    if (ResourceManager::customCourse()) {
        applyExtendedPresenceFlags();
    }
}

namespace {

/// The race as Wiimm's extended presence flags see it (offline only: the port has no
/// online play).
struct XpfRace {
    u8 localPlayers = 1;
    bool timeTrial = false, battle = false, balloon = false, coin = false, versus = false;
    u8 engineBit = 3;
    u8 scenario = 1; ///< Random scenario 1-8 (Time Trial: always 1).
};

XpfRace CurrentXpfRace() {
    XpfRace race;
    const auto &s = RaceConfig::Instance()->raceScenario();
    using Mode = RaceConfig::Scenario::GameMode;
    u8 local = 0;
    for (size_t i = 0; i < s.playerCount && i < s.players.size(); ++i) {
        if (s.players[i].type == RaceConfig::Player::Type::Local) {
            ++local;
        }
    }
    race.localPlayers = local ? local : 1;
    race.timeTrial = s.gameMode == Mode::Time_Trial || s.gameMode == Mode::Ghost_Race;
    race.battle = s.gameMode == Mode::Battle;
    race.balloon = race.battle && s.battleType == 0;
    race.coin = race.battle && s.battleType == 1;
    race.versus = s.gameMode == Mode::Versus || s.gameMode == Mode::Grand_Prix;
    // Engine bits: 0 Battle, 1 50cc, 2 100cc, 3 150cc and Time Trial, 4 200cc,
    // 5 150cc mirror, 6 200cc mirror. Retro Rewind's 200cc is the 100cc slot.
    if (race.battle) {
        race.engineBit = 0;
    } else if (race.timeTrial) {
        race.engineBit = 3;
    } else if (s.mirror) {
        race.engineBit = 5;
    } else if (s.engineClass == 1 && RetroRewindRules::Get().is200cc()) {
        race.engineBit = 4;
    } else {
        race.engineBit = s.engineClass == 0 ? 1 : s.engineClass == 1 ? 2 : 3;
    }
    // Port: the random scenario is 1 outside Time Trial too (no Retro Rewind track uses
    // the random conditions 0x1f00-0x1fff).
    race.scenario = 1;
    return race;
}

/// A predefined condition (reference 0x1000-0x1fff). Undefined values are false.
bool XpfPredefined(u16 ref, const XpfRace &r) {
    if (ref >= 0x1e00 && ref <= 0x1e7f) {
        return (ref >> r.engineBit) & 1;
    }
    if (ref >= 0x1f00 && ref <= 0x1fff) {
        return (ref >> (r.scenario - 1)) & 1;
    }
    const u8 p = r.localPlayers;
    const u8 total = p; // Offline: every human player is at this Wii.
    switch (ref) {
    case 0x1000: return false;                 // never
    case 0x1001: return true;                  // lecode
    case 0x1002: return p == 1;                // p1
    case 0x1003: return p >= 2;                // p234
    case 0x102e: return p == 2;
    case 0x102f: return p != 2;
    case 0x1030: return p == 3;
    case 0x1031: return p != 3;
    case 0x1032: return p == 4;
    case 0x1033: return p <= 3;
    case 0x1034: return p <= 2;
    case 0x1035: return p >= 3;
    case 0x1036: return p == 1 || p == 3;
    case 0x1037: return p == 2 || p == 4;
    case 0x1038: return p == 1 || p == 4;
    case 0x1039: return p == 2 || p == 3;
    case 0x1004: return true;                  // offline
    case 0x1005: return false;                 // online
    case 0x1006: return total <= 6;
    case 0x1007: return total >= 7;
    case 0x1008: return total <= 9;
    case 0x1009: return total >= 10;
    case 0x100a: return total <= 12;
    case 0x100b: return total >= 13;
    case 0x100c: return total <= 18;
    case 0x100d: return total >= 19;
    case 0x100e: return total >= 7 && total <= 9;
    case 0x100f: return total < 7 || total > 9;
    case 0x1010: return total >= 7 && total <= 12;
    case 0x1011: return total < 7 || total > 12;
    case 0x1012: return total >= 7 && total <= 18;
    case 0x1013: return total < 7 || total > 18;
    case 0x1014: return total >= 10 && total <= 12;
    case 0x1015: return total < 10 || total > 12;
    case 0x1016: return total >= 10 && total <= 18;
    case 0x1017: return total < 10 || total > 18;
    case 0x1018: return total >= 13 && total <= 18;
    case 0x1019: return total < 13 || total > 18;
    case 0x101a: return r.timeTrial;
    case 0x101b: return !r.timeTrial;
    case 0x101c: return r.battle;
    case 0x101d: return !r.battle;             // race: versus or item rain (or TT)
    case 0x101e: return r.balloon;
    case 0x101f: return !r.balloon;
    case 0x1020: return r.coin;
    case 0x1021: return !r.coin;
    case 0x1022: return r.versus;
    case 0x1023: return !r.versus;
    case 0x1024: return false;                 // itemrain
    case 0x1025: return true;                  // not_itemrain
    default: return false;
    }
}

} // namespace

/// Wiimm's extended presence flags (LE-CODE XPF), from the public LE-CODE documentation
/// (mkwiiki "Extended presence flags/Technical Description"): an object whose presence
/// flags have MODE (bits 12-15) 1 is enabled when its reference (+0x02) holds: a predefined
/// condition (0x1000-0x1fff) or a definition object (>= 0x2000; bit 12 negates). Enabled:
/// object id bit 12 cleared, presence flags 0x3f, reference 0. Disabled: id 0. Then every
/// invalid object (id 0) and definition object (id >= 0x2000) leaves the list, as LE-CODE
/// removes them before the game sees GOBJ. Custom tracks only (retail never sets MODE).
void MapdataGeoObjAccessor::applyExtendedPresenceFlags() {
    const XpfRace race = CurrentXpfRace();
    auto definition = [&](u16 id) -> const MapdataGeoObj * {
        for (u16 i = 0; i < m_entryCount; ++i) {
            if (m_entries[i]->m_id == id) {
                return m_entries[i];
            }
        }
        return nullptr;
    };
    auto evaluateDefinition = [&](const MapdataGeoObj &def) -> bool {
        // Entry condition: the definition's own reference, a predefined condition.
        if (def.m_padding != 0 && !XpfPredefined(def.m_padding, race)) {
            return false;
        }
        const u16 type = def.m_id & 0xe000;
        if (type == 0x2000) {
            // BIT: setting 1 balloon, 2 coin, 3 versus/GP/TT, 4 item rain; offline bit n-1,
            // Time Trial bit 14 of setting 3.
            const u16 setting = race.balloon ? def.m_settings[0] :
                    race.coin                ? def.m_settings[1] :
                                               def.m_settings[2];
            const u8 bit = race.timeTrial ? 14 : static_cast<u8>(race.localPlayers - 1);
            return (setting >> bit) & 1;
        }
        if (type == 0x4000) {
            for (u16 s : def.m_settings) {
                if (s != 0 && XpfPredefined(s, race)) {
                    return true;
                }
            }
            return false;
        }
        if (type == 0x6000) {
            for (u16 s : def.m_settings) {
                if (s != 0 && !XpfPredefined(s, race)) {
                    return false;
                }
            }
            return true;
        }
        return false;
    };

    for (u16 i = 0; i < m_entryCount; ++i) {
        MapdataGeoObj &obj = *m_entries[i];
        if ((obj.m_presenceFlag >> 12) != 1 || obj.m_id >= 0x2000) {
            continue;
        }
        const u16 ref = obj.m_padding;
        bool enabled = false;
        if (ref >= 0x1000 && ref < 0x2000) {
            enabled = XpfPredefined(ref, race);
        } else if (ref >= 0x2000) {
            const MapdataGeoObj *def = definition(ref & ~0x1000);
            enabled = def && evaluateDefinition(*def);
            if (ref & 0x1000) {
                enabled = !enabled;
            }
        }
        if (enabled) {
            obj.m_id &= ~0x1000;
            obj.m_presenceFlag = 0x3f;
            obj.m_padding = 0;
        } else {
            obj.m_id = 0;
        }
    }

    u16 kept = 0;
    for (u16 i = 0; i < m_entryCount; ++i) {
        MapdataGeoObj *obj = m_entries[i];
        if (obj->m_id == 0 || obj->m_id >= 0x2000) {
            EGG::egg_delete(obj);
            continue;
        }
        m_entries[kept++] = obj;
    }
    m_entryCount = kept;
}

MapdataGeoObjAccessor::~MapdataGeoObjAccessor() = default;

} // namespace Kinoko::System
