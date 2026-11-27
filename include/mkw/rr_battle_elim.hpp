#pragma once
// Retro Rewind's Elimination battle (Pulsar 5211cdce, Gamemodes/Battle/
// BattleElimination.cpp, Gamemodes/EliminationDisplay.cpp). On with
// SETTING_BATTLEELIMINATION in a free-for-all balloon battle (PulsarSystem.cpp
// UpdateContext: isElimination needs isBalloonBattle, and the bit is cleared
// unless SETTING_BATTLETEAMS is the FFA). The race reads CommonAssets'
// Einigame.kmg (BattleFFA.cpp ApplyFFABattle: minigame name 'E'): no points
// for hits given, -1 for each hit taken. Every racer starts on 3 points
// (SetInitialBattleScores); one at 0 vanishes (SetVanishOnElim); the round
// ends once every local racer or all but one racer is out
// (SetTimerToZeroWhenAllPlayersEliminated, MODE_BATTLE branch).
#include <array>
#include <cstdint>

namespace mkw::rr_elim {

inline constexpr unsigned StartScore = 3;
inline constexpr unsigned MaxPlayers = 12;

// EliminationDisplay: the last four racers out, shown for 180 frames
// (CtrlRaceLapKOElimMessage in the CTInfo panel, alpha = timer / 180).
class Display {
public:
    static constexpr unsigned MaxShown = 4;
    static constexpr unsigned Duration = 180;
    void reset() { resetDisplay(); recorded_.fill(false); }
    // TrackBattleElimination: called each race frame for each racer.
    void track(unsigned racer, bool eliminated) {
        if (racer >= MaxPlayers) return;
        if (!eliminated) { recorded_[racer] = false; return; }
        if (recorded_[racer]) return;
        recorded_[racer] = true;
        record(uint8_t(racer));
    }
    // RecordRoundElimination (Lap KO, Battle Royale): a new round, or none
    // shown, starts a new list; with four shown a fifth only restarts the timer.
    void recordRound(unsigned racer, unsigned round) {
        if (racer >= MaxPlayers) return;
        if (!timer_ || round_ != round) { resetDisplay(); round_ = round; }
        if (count_ >= MaxShown) { timer_ = Duration; return; }
        recent_[count_++] = uint8_t(racer);
        timer_ = Duration;
        ++serial_;
    }
    void tick() { if (!timer_) return; if (--timer_ == 0) resetDisplay(); }
    unsigned timer() const { return timer_; }
    unsigned count() const { return count_; }
    unsigned racer(unsigned i) const { return i < count_ ? recent_[i] : 0xff; }
    // A new set of names (the message is rebuilt and its sound plays).
    unsigned serial() const { return serial_; }
private:
    void resetDisplay() { count_ = 0; timer_ = 0; round_ = 0; recent_.fill(0xff); }
    // Record(playerId, keepNewest = true): the oldest of four drops out.
    void record(uint8_t racer) {
        if (count_ >= MaxShown) {
            for (unsigned i = 1; i < MaxShown; ++i) recent_[i - 1] = recent_[i];
            count_ = MaxShown - 1;
        }
        recent_[count_++] = racer;
        timer_ = Duration;
        ++serial_;
    }
    std::array<uint8_t, MaxShown> recent_{0xff, 0xff, 0xff, 0xff};
    std::array<bool, MaxPlayers> recorded_{};
    unsigned count_ = 0, timer_ = 0, serial_ = 0, round_ = 0;
};

// SetTimerToZeroWhenAllPlayersEliminated (MODE_BATTLE): the local racers all
// at 0, or at least all but one racer at 0.
inline bool roundOver(unsigned eliminated, unsigned racers, bool localsOut) {
    return localsOut || eliminated + 1 >= racers;
}

// SelectRaceFanfare with sBattleFanfareMode 1 (Elimination): the battle goal
// music 0x6b (1st) becomes 0x6f, every other one 0x6d.
inline constexpr unsigned goalMusic(unsigned retail) { return retail == 0x6b ? 0x6f : 0x6d; }

} // namespace mkw::rr_elim
