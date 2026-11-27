#pragma once

#include "game/system/CourseMap.hh"
#include "game/system/RaceConfig.hh"
#include "game/system/RetroRewindClass.hh"
#include "game/system/map/MapdataStageInfo.hh"

#include <array>
#include <cmath>

namespace Kinoko::System {

/// @brief Retro Rewind's kart rules (Pulsar 5211cdce, pack 6.13.5), offline.
/// @details The frontend (or the PC replay host) fills this before the race is
/// built; `enabled` is false for retail tracks, which keeps every retail path
/// exactly as before (all scaled constants then equal retail's). Ported from
/// Race/200cc.cpp, Race/LapSpeedModifier.cpp, Race/Transmission.cpp,
/// Race/UltraMiniTurbos.cpp, Extra/HybridDrift.cpp, Race/Feather.cpp and the
/// kart entries of Extra/Extra.cpp and Race/MiscRace.cpp.
struct RetroRewindRules {
    /// Pulsar's Transmission (Settings/SettingsParam.hpp).
    enum Transmission : u8 { Default = 0, Inside = 1, InsideBike = 2, Outside = 3 };
    /// Host-forced transmission (FORCETRANSMISSION, froom/regional only in
    /// Pulsar; offline races never set it).
    enum Force : u8 { ForceNone = 0, ForceInside = 1, ForceOutside = 2, ForceVanilla = 3 };

    bool enabled = false;
    bool umts = true;            ///< Pack INFO hasUMTs -> PULSAR_UMTS.
    bool feather = false;        ///< PULSAR_FEATHER (pack INFO hasFeather is off).
    bool brakeDriftSetting = false; ///< SETTING_BRAKEDRIFT == enabled.
    bool hybridDrift = true;     ///< Offline: always (online vanilla rooms turn it off).
    u16 customEngineClass = 0;   ///< Offline VS custom class (100-9999), 0 when not chosen.
    bool menuMirror = false;     ///< Offline: the menu chose the Mirror slot (raced as 100cc, not 200cc).
    Force forceTransmission = ForceNone;
    std::array<u8, 12> transmission{}; ///< Per player: local choice or the ghost's RKG.
    u8 testOff = 0; ///< PC replay checks: rules left out (1 brake drift, 2 fast fall, 4 UMT, 8 hybrid).
    /// Offline Online-TT-style VS (OnlineTT.cpp, PULSAR_MODE_OTT; SETTING_OTTOFFLINE in
    /// offline VS or GP), set by the frontend for any track: no kart-to-kart collision
    /// (CondCollisions), no slipstream (CondSlipstream), every racer from the TT start
    /// point (CondStartPos), the objects of time trials (CondTTObjects), no brake drift
    /// from the setting (200cc.cpp IsBrakeDriftingEnabled). False: unchanged.
    bool ott = false;
    /// Race/LoadCustomAnimations.cpp HideShockSpin (kmCall 0x8056835c): per player bit, the
    /// racer's race archive has a shockHit clip (a Retro Rewind skin: kk-4, fk-6 in 6.13.5).
    /// Every racer of a one-screen race qualifies by its skin (DriverController isCpu is 0
    /// there), CPUs and ghosts included. Not tied to `enabled`: skins show on every track.
    /// The frontend sets it once per race (hideShockSpinKnown), the PC replay from the RKG.
    u16 hideShockSpin = 0;
    bool hideShockSpinKnown = false;

    [[nodiscard]] bool hidesShockSpin(size_t player) const {
        return player < 16 && ((hideShockSpin >> player) & 1) != 0;
    }

    // Per race (initRace).
    f32 factor = 1.0f;           ///< Engine factor x the course's STGI speed factor.

    [[nodiscard]] static RetroRewindRules &Get();

    [[nodiscard]] static const RaceConfig::Scenario &scenario() {
        return RaceConfig::Instance()->raceScenario();
    }

    [[nodiscard]] bool battle() const {
        return enabled && scenario().gameMode == RaceConfig::Scenario::GameMode::Battle;
    }

    [[nodiscard]] bool timeTrial() const {
        return scenario().gameMode == RaceConfig::Scenario::GameMode::Time_Trial;
    }

    [[nodiscard]] bool offlineVS() const {
        return scenario().gameMode == RaceConfig::Scenario::GameMode::Versus;
    }

    /// 200ccParams.hpp Is200cc (offline): the 50cc slot is "500cc", the 100cc
    /// slot 200cc (not mirror); never in battle.
    [[nodiscard]] bool is200cc() const {
        if (!enabled || battle()) {
            return false;
        }
        const auto &s = scenario();
        return s.engineClass == 0 || (s.engineClass == 1 && !s.mirror && !menuMirror);
    }

    /// 200cc.cpp Has200ccPhysics (offline).
    [[nodiscard]] bool has200ccPhysics() const {
        if (!enabled) {
            return false;
        }
        if (is200cc()) {
            return true;
        }
        return offlineVS() && customEngineClass >= 175;
    }

    /// 200cc.cpp IsBrakeDriftingEnabled (offline).
    [[nodiscard]] bool brakeDrift() const {
        if (!enabled) {
            return false;
        }
        if (has200ccPhysics()) {
            return true;
        }
        return brakeDriftSetting && !timeTrial() && !ott;
    }

    /// UltraMiniTurbos.cpp IsUMTEnabled (offline).
    [[nodiscard]] bool umtEnabled() const {
        return enabled && umts;
    }

    /// LapSpeedModifier.cpp ApplyStatChanges: the engine factor, before the
    /// course's speed factor.
    [[nodiscard]] f32 engineFactor() const {
        if (!enabled) {
            return 1.0f;
        }
        const u16 custom = offlineVS() ? customEngineClass : 0;
        if (custom >= 100) {
            return RetroRewindCustomClassFactor(custom);
        }
        if (is200cc() && scenario().engineClass == 0) {
            return 3.0f;
        }
        if (is200cc()) {
            return 5.0f / 3.0f;
        }
        return 1.0f;
    }

    /// Called once per race before the karts are built.
    void initRace() {
        factor = 1.0f;
        if (!enabled) {
            return;
        }
        f32 speedMod = 1.0f;
        if (const auto *stage = CourseMap::Instance()->getStageInfo()) {
            speedMod = stage->speedFactor();
        }
        factor = engineFactor() * speedMod;
    }

    // LapSpeedModifier.cpp: the globals ApplyStatChanges scales (retail values
    // when factor is 1, which is exact in float).
    [[nodiscard]] f32 hardSpeedCap() const {
        return 120.0f * factor;
    }
    [[nodiscard]] f32 bulletSpeed() const {
        return 145.0f * factor;
    }
    [[nodiscard]] f32 starSpeed() const {
        return 105.0f * factor;
    }
    /// Boost table limit 2 (mushroom / boost panel), also the slipstream floor.
    [[nodiscard]] f32 slipstreamSpeed() const {
        return (enabled && !timeTrial() && factor > 1.0f) ? 115.0f * factor : 115.0f;
    }
    [[nodiscard]] f32 megaTCSpeed() const {
        return 95.0f * factor;
    }
    [[nodiscard]] f32 minDriftSpeedRatio() const {
        return 0.55f * (factor > 1.0f ? (1.0f / factor) : 1.0f);
    }
    /// Boost table acceleration 0 (mini-turbos).
    [[nodiscard]] f32 regularBoostAccel() const {
        return 3.0f * factor;
    }
    [[nodiscard]] f32 slipstreamAccel() const {
        return (enabled && !timeTrial() && factor > 1.0f) ? 0.7f * factor : 0.7f;
    }
    [[nodiscard]] f32 unknown70() const {
        return 70.0f * factor;
    }
};

inline RetroRewindRules g_retroRewindRules; // a plain global: no guard on per-frame reads

inline RetroRewindRules &RetroRewindRules::Get() {
    return g_retroRewindRules;
}

/// ObjectsMgr +0x55 (USA ctor 0x808169c4): Time Trial (2) or Ghost Race (5), and Retro
/// Rewind's Online-TT-style VS (OnlineTT.cpp CondTTObjects sets it). Only objects whose
/// retail code reads +0x55 use this; those reading Racedata's mode keep the mode.
[[nodiscard]] inline bool ObjectsTimeTrial(unsigned mode) {
    return mode == 2 || mode == 5 || RetroRewindRules::Get().ott;
}

} // namespace Kinoko::System
