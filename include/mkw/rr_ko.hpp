#pragma once
// Retro Rewind's Knockout (KO) mode in offline VS (Pulsar 5211cdce,
// Gamemodes/KO/KOMgr.cpp, PositionCounter.cpp, UI/Leaderboard/
// LeaderboardDisplay.cpp). On when SETTING_KOENABLED is 1 (KOSETTING_ENABLED)
// in offline VS without teams (PulsarSystem.cpp UpdateContext: isKO needs
// isOfflineVS and not offline Team VS). The set has 255 races
// (ForceOfflineVSRaceCount); after a KO race the last racers are knocked out
// (rows read "Knocked Out!") and leave the following races
// (PrepareOfflineVSNextRace); the set ends with one racer left or the local
// racer out (FinishOfflineVSIfAllLocalPlayersAreOut). During a race the
// local position number pulses red while it would be knocked out
// (CalcWouldBeKnockedOut, PositionCounter::UpdatePositionDisplay).
// Racer indices are the current race's (index 0 the local racer).
#include <algorithm>
#include <array>
#include <cstdint>

namespace mkw::rr_ko {

inline constexpr unsigned SetRaces = 255;
enum Status : uint8_t { Normal, Tie, Out };

struct Settings {
    unsigned koPerRace = 1, racesPerKo = 1, elimThreshold = 0, elimChange = 1;
    bool alwaysFinal = false, single1v1 = true;
};

class Mgr {
public:
    // KO::Mgr ctor (offline VS): SETTING_KOPERRACE+1, RACESPERKO+1, KOFINAL==1,
    // KO1V1FINALE==0 (single), ELIMTHRESHOLD (0 off, else +2 players), ELIMCHANGE+1.
    void start(unsigned koPerRaceSetting, unsigned racesPerKoSetting, unsigned koFinal, unsigned final1v1,
               unsigned elimThresholdSetting, unsigned elimChangeSetting) {
        *this = Mgr{};
        active_ = true;
        s_.koPerRace = koPerRaceSetting + 1; s_.racesPerKo = racesPerKoSetting + 1;
        s_.alwaysFinal = koFinal == 1; s_.single1v1 = final1v1 == 0;
        s_.elimThreshold = elimThresholdSetting == 0 ? 0 : elimThresholdSetting + 2;
        s_.elimChange = elimChangeSetting + 1;
    }
    void stop() { active_ = false; }
    bool active() const { return active_; }
    const Settings& settings() const { return s_; }
    unsigned raceNumber() const { return raceNumber_ + 1; } // GetCurrentRaceNumber
    Status status(unsigned i) const { return i < 12 ? status_[i] : Normal; }
    bool out(unsigned i) const { return status(i) == Out; }
    bool setOver() const { return setOver_; }
    unsigned winner() const { return winner_; }

    bool is1v1KoRace(unsigned race) const { return s_.single1v1 || race % s_.racesPerKo == 0; }
    unsigned roundKoCount(unsigned players) const {
        unsigned ko = s_.koPerRace;
        if (s_.elimThreshold && players <= s_.elimThreshold) ko = s_.elimChange;
        if (int(players) - int(ko) < 2 && s_.alwaysFinal) ko = players >= 2 ? players - 2 : 0;
        if (ko >= players) ko = players ? players - 1 : 0;
        return ko;
    }

    // CalcWouldBeKnockedOut: position[i] 1..n this frame, score[i] the total
    // before this race, points(n,pos) the VS points table. Bit i: racer i in danger.
    template <class Points>
    uint16_t wouldBeOut(unsigned n, const uint8_t* position, const uint16_t* score, Points points) const {
        n = std::min(n, 12u);
        struct P { unsigned key; uint8_t id; };
        std::array<P, 12> p{};
        for (unsigned i = 0; i < n; ++i)
            p[i] = {s_.racesPerKo > 1 ? unsigned(score[i]) + points(n, position[i]) : unsigned(position[i]), uint8_t(i)};
        uint16_t mask = 0;
        const unsigned race = raceNumber();
        if (n == 2) {
            if (!is1v1KoRace(race)) return 0;
            if (s_.racesPerKo > 1) {
                if (p[0].key < p[1].key) mask |= 1u << p[0].id;
                if (p[1].key < p[0].key) mask |= 1u << p[1].id;
            } else for (unsigned i = 0; i < n; ++i) if (position[i] != 1) mask |= 1u << i;
            return mask;
        }
        if (race % s_.racesPerKo != 0) return 0;
        const unsigned kos = roundKoCount(n);
        // qsort by position (ascending); equal keys keep no defined order in
        // qsort, a stable sort by racer index here.
        std::stable_sort(p.begin(), p.begin() + n, [](const P& a, const P& b) { return a.key < b.key; });
        unsigned given = 0;
        if (s_.racesPerKo > 1) {
            for (unsigned k = 0; k < n && given < kos; ++k) { if (k == n - 1) continue; mask |= 1u << p[k].id; ++given; }
        } else {
            for (int k = int(n) - 1; k >= 0 && given < kos; --k) { if (position[p[k].id] == 1) continue; mask |= 1u << p[k].id; ++given; }
        }
        return mask;
    }

    // ProcessKOs after a race. byTotal: racer indices sorted as the results
    // board (total points, best first) with their totals; byPosition: racer
    // index in each finishing position. Returns true when the race counts
    // (false: a tie, the race number stays for a re-race).
    // resetScores: every total goes back to 0 (a KO race with races per KO > 1).
    bool process(unsigned n, const uint8_t* byTotal, const uint16_t* totalOf, const uint8_t* byPosition, bool& resetScores) {
        resetScores = false;
        n = std::min(n, 12u);
        const unsigned race = raceNumber();
        unsigned ko = roundKoCount(n);
        const bool koRace = race % s_.racesPerKo == 0;
        const bool oneOnOne = n == 2 && is1v1KoRace(race);
        unsigned activeCount = 0, last = 0xff;
        for (unsigned i = 0; i < n; ++i) if (status_[i] != Out) { ++activeCount; last = i; }
        if (activeCount <= 1) { if (activeCount == 1) winner_ = last; finish(n); ++raceNumber_; return true; }
        if (oneOnOne) {
            if (s_.racesPerKo > 1) {
                if (totalOf[byTotal[0]] == totalOf[byTotal[1]]) { status_[byTotal[0]] = status_[byTotal[1]] = Tie; return false; }
                winner_ = byTotal[0]; status_[byTotal[1]] = Out;
            } else { winner_ = byPosition[0]; status_[byPosition[1]] = Out; }
            finish(n); ++raceNumber_; return true;
        }
        if (!koRace) { ++raceNumber_; return true; }
        bool ties = false;
        if (s_.racesPerKo > 1) {
            if (ko > 0) {
                const unsigned threshold = activeCount - ko;
                unsigned at = 0, thresholdId = 0xff; unsigned tieScore = 0;
                for (unsigned k = 0; k < n; ++k) {
                    const unsigned id = byTotal[k]; if (status_[id] == Out) continue;
                    if (at == threshold) { thresholdId = id; tieScore = totalOf[id]; break; }
                    ++at;
                }
                unsigned tied = 0, inKo = 0, notInKo = 0; at = 0;
                for (unsigned k = 0; k < n; ++k) {
                    const unsigned id = byTotal[k]; if (status_[id] == Out) continue;
                    if (totalOf[id] == tieScore) { ++tied; if (at >= threshold) ++inKo; else ++notInKo; }
                    ++at;
                }
                if (inKo > 0 && notInKo > 0) {
                    for (unsigned k = 0; k < n; ++k) { const unsigned id = byTotal[k]; if (status_[id] == Out) continue; if (totalOf[id] == tieScore) status_[id] = Tie; }
                    (void)thresholdId; ties = true; ko = 0;
                } else if (tied == ko) {
                    for (unsigned k = 0; k < n; ++k) { const unsigned id = byTotal[k]; if (status_[id] == Out) continue; if (totalOf[id] == tieScore) status_[id] = Out; }
                    ko = 0;
                }
            }
            if (!ties) resetScores = true;
        }
        if (ko > 0) {
            unsigned given = 0;
            for (int k = int(n) - 1; k >= 0 && given < ko; --k) {
                unsigned id;
                if (s_.racesPerKo == 1) id = byPosition[k];
                else { id = byTotal[k]; if (n > 2 && id == winner_) continue; }
                if (status_[id] == Out) continue;
                status_[id] = Out; ++given;
            }
        }
        unsigned left = 0, maybe = 0xff;
        for (unsigned i = 0; i < n; ++i) if (status_[i] != Out) { ++left; maybe = i; }
        if (left == 1) winner_ = maybe;
        finish(n);
        if (!ties) ++raceNumber_;
        return !ties;
    }

    // PrepareOfflineVSNextRace: the racers left, in index order (map[k] = the
    // old index of new racer k); statuses back to normal. False (and nothing
    // changes) when nobody left the race or the set is over.
    bool compact(unsigned n, std::array<uint8_t, 12>& map, unsigned& count) {
        if (winner_ != 0xff) return false;
        count = 0;
        for (unsigned i = 0; i < std::min(n, 12u); ++i) if (status_[i] != Out) map[count++] = uint8_t(i);
        if (count == n) return false;
        status_.fill(Normal);
        return true;
    }

private:
    void finish(unsigned n) {
        // FinishOfflineVSIfAllLocalPlayersAreOut (the local racer is index 0);
        // a winner ends the set too.
        (void)n;
        if (status_[0] == Out || winner_ != 0xff) setOver_ = true;
    }
    Settings s_{};
    std::array<Status, 12> status_{};
    unsigned raceNumber_ = 0, winner_ = 0xff;
    bool active_ = false, setOver_ = false;
};

// PositionCounter::UpdatePositionDisplay: the position number's green and blue
// channels fall 8 a frame for 31 frames and rise again (62-frame cycle).
struct DangerPulse {
    uint8_t g = 255, frames = 0;
    uint8_t step(bool danger) {
        if (!danger) { frames = 0; g = 255; return g; }
        g = uint8_t(g + (frames >= 31 ? 8 : -8));
        if (++frames == 62) frames = 0;
        return g;
    }
};

} // namespace mkw::rr_ko
