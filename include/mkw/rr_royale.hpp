#pragma once
// Retro Rewind's Battle Royale in an offline VS race or Grand Prix (Pulsar
// 5211cdce, Gamemodes/BattleRoyale/BattleRoyale.cpp, ItemEject.cpp,
// Race/ItemBehaviour.cpp), the balloon rules. On with SETTING_KOROYALEENABLED
// in offline VS (Team VS too) or a Grand Prix, not with offline Online-TT-style
// VS (PulsarSystem.cpp UpdateContext). Each racer starts with 1-4 balloons
// (SETTING_KOROYALEBALLOONS + 1, at most 5 held); an item that hits a racer
// takes one (OnRemoveHit), so does a Star, Bullet or Mega contact
// (FinishPoweredHitAction, once a frame), and a Mushroom bump moves one to the
// bumper (OnMoveHit). A racer without balloons is out: it takes the next
// place from the bottom (99:99.9xx), vanishes (LapKO::Mgr::ProcessElimination,
// shared with Lap KO in rr_lapko.hpp). The last racer still racing finishes
// on the spot (FinishSoleActiveUnfinishedPlayer). The race runs the course's
// laps, or 1.5x / 2x (SETTING_KOROYALELAPMULTIPLIER, rr_lapko::royaleLaps).
#include <array>
#include <cstdint>

namespace mkw::rr_royale {

inline constexpr unsigned MaxPlayers = 12;
inline constexpr unsigned MaxBalloons = 5;
inline constexpr unsigned StealLockFrames = 120; // mushroomStealLockFrames
// StartBalloonLossBlink: battle damage protection with its blink timer x1.5
// (KartMove 8057b144 sets 150, RR scales it).
inline constexpr unsigned LossBlinkTicks = 150 * 3 / 2;

// ItemBehaviour.cpp with ShouldApplyBattleRoyale, offline: object limits
// Blue 12, Bullet 16, Bob-omb 16, Blooper / POW / Thunder Cloud 16 (types 5,
// 13, 9, 10, 11, 14).
template <class Limits> inline void objectLimits(Limits& l) {
    l[5] = 12; l[13] = 16; l[9] = 16; l[10] = l[11] = l[14] = 16;
}

// ItemEject.cpp EjectItemsFromItemDamage (with SETTING_ALLITEMSCANLAND): a
// damaged racer throws out 1-3 items around it, at most once a frame. random(n)
// draws [0, n). Each item: its angle (256ths of a turn), and the kind by a roll
// over 4000: <100 Lightning, <1300 Golden Mushroom, <2500 Mega Mushroom, <2700
// POW, <3900 Star, else Bullet Bill (ItemKind ids 8, 10, 11, 13, 9, 15).
struct Ejected { float sin = 0, cos = 0; unsigned kind = 0; };
inline constexpr float EjectRadius = 120.f, EjectSpeed = 55.f, EjectUp = 18.f, EjectLift = 40.f;
template <class Random, class SinCos>
inline unsigned eject(std::array<Ejected, 3>& out, Random random, SinCos sinCos) {
    const unsigned count = random(3) + 1;
    for (unsigned i = 0; i < count; ++i) {
        const float base = float(random(256));
        const float angle = base + 256.f / float(count) * float(i);
        sinCos(angle, out[i].sin, out[i].cos);
        const unsigned roll = random(4000);
        out[i].kind = roll < 100 ? 8 : roll < 1300 ? 10 : roll < 2500 ? 11 : roll < 2700 ? 13 : roll < 3900 ? 9 : 15;
    }
    return count;
}

class Balloons {
public:
    // GetStartingBalloonCountSetting: SETTING_KOROYALEBALLOONS 0..3 -> 1..4.
    void start(unsigned racers, unsigned balloonSetting) {
        *this = Balloons{};
        racers_ = racers < MaxPlayers ? racers : MaxPlayers;
        start_ = balloonSetting + 1;
        for (unsigned i = 0; i < racers_; ++i) count_[i] = uint8_t(start_), previous_[i] = uint8_t(start_);
    }
    unsigned racers() const { return racers_; }
    unsigned startCount() const { return start_; }
    unsigned count(unsigned i) const { return i < MaxPlayers ? count_[i] : 0; }

    // OnRemoveHit: an item thrown by `hitter` (12 = nobody) struck `victim`.
    // blueLast: a Blue Shell does not take the last balloon. Returns true when
    // a balloon is lost (the caller blinks the racer and pops one).
    bool itemHit(unsigned hitter, unsigned victim, bool sameTeam, bool victimFinished, bool blueShell, unsigned frame) {
        if (victim >= racers_ || hitter == victim || sameTeam) return false;
        if (poweredFrame_[victim] == frame) return false;
        if (victimFinished) return false;
        if (blueShell && count_[victim] == 1) return false;
        return remove(victim);
    }
    // FinishPoweredHitAction -> RemovePoweredHitBalloon: a Star / Bullet /
    // Mega contact from `source`, at most one balloon a frame.
    bool poweredHit(unsigned source, unsigned victim, bool sameTeam, unsigned frame) {
        if (source >= MaxPlayers || victim >= racers_ || sameTeam) return false;
        if (poweredFrame_[victim] == frame) return false;
        if (!remove(victim)) return false;
        poweredFrame_[victim] = frame;
        return true;
    }
    // OnMoveHit: `gainer` bumped `loser` with a Mushroom (the contact rules
    // are the kart collision's). Returns true when a balloon moved (the
    // gainer's active Golden Mushroom ends).
    bool steal(unsigned loser, unsigned gainer, bool sameTeam, bool loserFinished, bool loserProtected, unsigned frame) {
        if (loser >= racers_ || gainer >= racers_ || loser == gainer) return false;
        if (poweredFrame_[loser] == frame) return false;
        if (sameTeam) return false;
        if (stealMask_[gainer] >> loser & 1) return false;
        if (count_[loser] <= 1 || loserFinished || loserProtected) return false;
        // RaceBalloonManager::Move: the loser's balloon goes to the gainer
        // (with five held the gainer just keeps five).
        --count_[loser];
        if (count_[gainer] < MaxBalloons) ++count_[gainer];
        stealMask_[gainer] |= uint16_t(1u << loser);
        stealTimer_[gainer][loser] = StealLockFrames;
        return true;
    }
    // UpdateMushroomStealVictimMasks, once a race frame.
    void tick() {
        for (unsigned g = 0; g < MaxPlayers; ++g) for (unsigned l = 0; l < MaxPlayers; ++l) {
            auto& t = stealTimer_[g][l];
            if (!t) continue;
            if (--t == 0) stealMask_[g] &= uint16_t(~(1u << l));
        }
    }
    // ProcessBalloonEliminations: racers still in that went from some balloons
    // to none since the last frame, in index order, with their places
    // (total - eliminations so far + 1).
    template <class Active, class Out> void eliminations(Active active, Out out) {
        for (unsigned i = 0; i < racers_; ++i) {
            const unsigned now = count_[i];
            if (active(i) && previous_[i] != 0 && now == 0) {
                if (eliminated_ < MaxPlayers) { ++eliminated_; out(i, racers_ - eliminated_ + 1); }
                else out(i, 0u);
            }
            previous_[i] = uint8_t(now);
        }
    }

private:
    bool remove(unsigned victim) {
        if (!count_[victim]) return false;
        --count_[victim];
        return true;
    }
    std::array<uint8_t, MaxPlayers> count_{}, previous_{};
    std::array<unsigned, MaxPlayers> poweredFrame_{0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu,
                                                   0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu};
    std::array<uint16_t, MaxPlayers> stealMask_{};
    std::array<std::array<uint8_t, MaxPlayers>, MaxPlayers> stealTimer_{};
    unsigned racers_ = 0, start_ = 1, eliminated_ = 0;
};

} // namespace mkw::rr_royale
