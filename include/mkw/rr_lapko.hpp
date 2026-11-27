#pragma once
// Retro Rewind's lap-based Knockout (Lap KO) and the elimination bookkeeping
// Battle Royale shares with it (Pulsar 5211cdce, Gamemodes/LapKO/LapKOMgr.cpp,
// LapKOMisc.cpp, Gamemodes/PositionCounter.cpp, Race/LapSpeedModifier.cpp,
// Gamemodes/BattleRoyale/BattleRoyale.cpp), offline paths only.
//
// Lap KO is on with SETTING_KOENABLED 2 (KOSETTING_LAPBASED) in offline VS
// without teams and in offline Grand Prix (PulsarSystem.cpp UpdateContext:
// isLapBasedKO needs isNotPublic, no battle, no Time Trial, and not offline
// Team VS). The race runs one lap per elimination round (BuildPlan); each
// time enough racers have completed the round's lap, the last ones still on
// it are out: they get the finish time 99:99.9xx (xx the place they take),
// vanish, and their place is fixed. The last lap has no knockouts. The local
// racer out ends the race at the standings (FinishOfflineAtCurrentStandings).
// Racer indices are the race's (index 0 the local racer).
#include <algorithm>
#include <array>
#include <cstdint>

namespace mkw::rr_lapko {

inline constexpr unsigned MaxRounds = 12;
inline constexpr unsigned MaxPlayers = 12;
inline constexpr unsigned MaxLaps = 12; // "Increase Lap Limit": the lap compares become 12

// Mgr::BuildPlan: knockouts per round until one racer is left. One-lap
// courses: a single round, everybody but one (that round is the last lap, so
// nobody is knocked out). Two-lap courses with three or more racers double
// the knockouts per round.
inline unsigned buildPlan(unsigned players, unsigned koPerRace, unsigned usualLaps, std::array<uint8_t, MaxRounds>* plan = nullptr) {
    if (plan) plan->fill(0);
    if (players < 2) return 0;
    if (usualLaps <= 1) {
        if (plan) (*plan)[0] = uint8_t(players - 1);
        return 1;
    }
    if (usualLaps == 2 && players >= 3) koPerRace = uint8_t(koPerRace * 2);
    unsigned remaining = players, round = 0;
    while (remaining > 1 && round < MaxRounds) {
        unsigned planned = koPerRace & 0xff;
        if (planned >= remaining) planned = remaining - 1;
        if (plan) (*plan)[round] = uint8_t(planned);
        remaining -= planned;
        ++round;
    }
    return round;
}

// LoadCustomLapCount (its behaviour; the hook is credited to MrBean and was
// not copied): Lap KO races the plan's rounds (players clamped to 2..12),
// Battle Royale the course's laps times 1.5 ((n*3+1)/2) or 2 when the course
// has more than one; at most 12 laps.
inline unsigned lapKoLaps(unsigned players, unsigned koPerRace, unsigned stgiLaps) {
    players = std::clamp(players, 2u, 12u);
    const unsigned rounds = buildPlan(players, koPerRace, stgiLaps);
    return std::min(rounds ? rounds : 1u, MaxLaps);
}
// multiplier: SETTING_KOROYALELAPMULTIPLIER (0 default, 1 1.5x, 2 2.0x).
inline unsigned royaleLaps(unsigned stgiLaps, unsigned multiplier) {
    unsigned laps = stgiLaps;
    if (laps > 1) {
        if (multiplier == 1) laps = (laps * 3 + 1) / 2;
        else if (multiplier == 2) laps = laps * 2;
    }
    return std::min(laps, MaxLaps);
}

// What the race must do for an elimination, in RR's order: the finish time
// (EndRaceWithEliminationFinishTime: only when the racer is not finished and
// the place is 2..12), the elimination message (RecordRoundElimination),
// the vanish (RaceinfoPlayer::Vanish).
struct Event {
    uint8_t racer = 0xff, placement = 0, round = 0;
};

class Mgr {
public:
    // Mgr::InitForRace (offline): every racer in, round 1, the plan for this
    // course; usualLaps = the STGI lap count (GetUsualTrackLapCount: 0 -> 3).
    void start(unsigned players, unsigned koPerRace, unsigned usualLaps, uint16_t localMask = 1) {
        *this = Mgr{};
        on_ = true;
        players_ = std::min(players, MaxPlayers);
        koPerRace_ = koPerRace;
        usualLaps_ = usualLaps ? usualLaps : 3;
        localMask_ = localMask;
        for (unsigned i = 0; i < MaxPlayers; ++i) active_[i] = i < players_;
        activeCount_ = players_;
        reweightFrames_ = std::max(reweightFrames_, 120u); // UpdateActivePlayerCounts
        totalRounds_ = buildPlan(players_, koPerRace_, usualLaps_, &plan_);
    }
    void stop() { on_ = false; }
    bool on() const { return on_; }

    bool active(unsigned i) const { return i < MaxPlayers && active_[i]; }
    unsigned activeCount() const { return activeCount_; }
    unsigned roundIndex() const { return roundIndex_; }
    unsigned totalRounds() const { return totalRounds_; }
    unsigned plan(unsigned round) const { return round < MaxRounds ? plan_[round] : 0; }
    bool raceFinished() const { return raceFinished_; }
    unsigned koPerRace() const { return koPerRace_; }

    // GetCurrentRoundEliminationCount.
    unsigned roundEliminations() const { return remainingForRound(); }

    // Lap KO's UpdateFrame (offline, after the race's positions are updated):
    // lap[i] the racer's current lap as RaceinfoPlayer::currentLap (a u16),
    // finished bit i: the racer has its finish time, byPosition[p] the racer
    // in place p + 1. Elimination events come out through events().
    void frame(const uint16_t* lap, uint16_t finished, const uint8_t* byPosition, unsigned raceFrames) {
        events_ = {}; eventCount_ = 0;
        finished_ = finished; byPosition_ = byPosition;
        if (!on_) return;
        if (finishWhenLocalsResolved()) return;
        if (raceFinished_ && !pendingEvent_) return;
        for (unsigned p = 0; p < players_; ++p) {
            if (lap[p] == lastLap_[p]) continue;
            if (lap[p] > lastLap_[p]) lapComplete(p, lap[p]);
            lastLap_[p] = lap[p];
        }
        pendingReweight(raceFrames);
        // HostDistributeEvents offline: only the pending event's 120-frame timer.
        if (pendingTimer_ > 0 && --pendingTimer_ == 0) pendingEvent_ = false;
    }

    // Battle Royale's frame (its FrameUpdate offline): no lap rounds, only the
    // item reweight timer; eliminations come from eliminate().
    void royaleFrame(uint16_t finished, const uint8_t* byPosition, unsigned raceFrames) {
        events_ = {}; eventCount_ = 0;
        finished_ = finished; byPosition_ = byPosition;
        if (!on_) return;
        pendingReweight(raceFrames);
    }

    // Mgr::ProcessElimination (cause ROUND, not from the network). Battle
    // Royale calls it with suppressRoundAdvance for a racer out of balloons.
    void eliminate(unsigned racer, bool suppressRoundAdvance) {
        if (racer >= MaxPlayers) return;
        const unsigned concluded = roundIndex_;
        push({uint8_t(racer), uint8_t(activeCount_), uint8_t(concluded)});
        active_[racer] = false;
        if (activeCount_ > 0) --activeCount_;
        reweightFrames_ = std::max(reweightFrames_, 120u);
        // BroadcastEvent: offline only its pending timer.
        pendingEvent_ = true; pendingTimer_ = 120;
        if (enterSpectateIfLocal(racer)) return;
        if (!suppressRoundAdvance) resetRound();
        if (activeCount_ <= 1) {
            // ConcludeRace offline: FinishOfflineAtCurrentStandings.
            raceFinished_ = true; finishNow_ = true;
            return;
        }
        if (!suppressRoundAdvance) ++roundIndex_;
    }
    // Battle Royale's own finish time first (placement = racers - out so far + 1).
    void pushFinish(unsigned racer, unsigned placement) { push({uint8_t(racer), uint8_t(placement), 0xff}); }

    unsigned eventCount() const { return eventCount_; }
    const Event& event(unsigned i) const { return events_[std::min(i, MaxPlayers * 2 - 1)]; }
    // FinishOfflineAtCurrentStandings was reached this frame: the race ends now.
    bool takeFinishNow() { const bool f = finishNow_; finishNow_ = false; return f; }
    // ProcessPendingItemReweight -> ReweightItemProbabilitiesNow: the item
    // tables for this many racers (SetupVSProbabilities); 0 = none this frame.
    unsigned takeReweight() { const unsigned n = reweightTo_; reweightTo_ = 0; return n; }
    void setItemRacers(unsigned n) { itemRacers_ = n; }
    // Royale (FinishSoleActiveUnfinishedPlayer) sets it after ending the last racer's race.
    void setRaceFinished() { raceFinished_ = true; }

    // PositionCounter::UpdatePositionDisplay (Lap KO): the racer at `position`
    // is in danger while it is among the last roundEliminations() active racers.
    bool danger(unsigned racer, unsigned position, unsigned raceFrames) const {
        if (!on_ || raceFrames == 0 || !active(racer) || activeCount_ <= 1) return false;
        const unsigned elim = roundEliminations();
        if (!elim) return false;
        return position >= activeCount_ - elim + 1;
    }

    // DecideItemHook (Lap KO only): a Blue Shell drawn on the last lap round is
    // a Mega Mushroom. (With fewer than six racers a close lead also turns it
    // into a Mega; offline races always have twelve.)
    bool blueToMega() const { return on_ && roundIndex_ >= totalRounds_; }

private:
    void push(const Event& e) { if (eventCount_ < events_.size()) events_[eventCount_++] = e; }
    bool local(unsigned i) const { return i < 16 && (localMask_ >> i & 1); }
    bool finishedRacer(unsigned i) const { return i < 16 && (finished_ >> i & 1); }

    // AreAllOfflineLocalPlayersResolved + FinishOfflineWhenLocalPlayersResolved.
    bool finishWhenLocalsResolved() {
        if (raceFinished_) return false;
        bool any = false;
        for (unsigned i = 0; i < players_; ++i) {
            if (!local(i)) continue;
            any = true;
            if (active(i) && !finishedRacer(i)) return false;
        }
        if (!any) return false;
        raceFinished_ = true; finishNow_ = true;
        return true;
    }
    bool enterSpectateIfLocal(unsigned racer) {
        if (raceFinished_) return true;
        if (racer < players_ && local(racer)) return finishWhenLocalsResolved();
        return false;
    }
    void resetRound() {
        orderCursor_ = 0;
        crossed_.fill(false);
        crossOrder_.fill(0xff);
    }
    void lapComplete(unsigned racer, unsigned currentLap) {
        if (!active_[racer] || crossed_[racer]) return;
        if (currentLap <= roundIndex_) return;
        crossed_[racer] = true;
        if (orderCursor_ < MaxPlayers) crossOrder_[orderCursor_++] = uint8_t(racer);
        tryResolveRound();
    }
    unsigned baseForRound() const {
        if (activeCount_ <= 1) return 0;
        if (usualLaps_ <= 1) return activeCount_ - 1;
        const unsigned idx = roundIndex_ == 0 ? 0 : roundIndex_ - 1;
        if (idx >= totalRounds_) return 0;
        unsigned planned = idx < MaxRounds ? plan_[idx] : 0;
        if (!planned) return 0;
        if (planned >= activeCount_) planned = activeCount_ - 1;
        return planned;
    }
    unsigned remainingForRound() const {
        const unsigned base = baseForRound();
        if (!base) return 0;
        if (usualLaps_ <= 1) return base;
        unsigned remaining = base; // no disconnect debits offline
        if (remaining >= activeCount_) remaining = activeCount_ ? activeCount_ - 1 : 0;
        return remaining;
    }
    void tryResolveRound() {
        if (roundIndex_ >= totalRounds_) return; // no knockouts on the last lap
        unsigned toEliminate = remainingForRound();
        if (!toEliminate) return;
        unsigned required;
        if (usualLaps_ <= 1) {
            required = 1;
            if (toEliminate >= activeCount_) toEliminate = activeCount_ - 1;
        } else required = activeCount_ - toEliminate;
        if (orderCursor_ < required) return;
        std::array<uint8_t, MaxPlayers> list{};
        const unsigned n = select(toEliminate, list);
        for (unsigned i = 0; i < n; ++i) eliminate(list[i], i != n - 1);
    }
    // SelectEliminationCandidates: from last place up, active racers that
    // have not completed the round's lap; then the latest to complete it.
    unsigned select(unsigned toEliminate, std::array<uint8_t, MaxPlayers>& list) const {
        unsigned n = 0;
        auto has = [&](unsigned id) { for (unsigned k = 0; k < n; ++k) if (list[k] == id) return true; return false; };
        for (int pos = int(players_) - 1; pos >= 0 && n < toEliminate; --pos) {
            const unsigned id = byPosition_ ? byPosition_[pos] : 0xff;
            if (id >= MaxPlayers || !active_[id] || crossed_[id] || has(id)) continue;
            list[n++] = uint8_t(id);
        }
        for (int k = int(orderCursor_) - 1; n < toEliminate && k >= 0; --k) {
            const unsigned id = crossOrder_[k];
            if (id >= MaxPlayers || !active_[id] || has(id)) continue;
            list[n++] = uint8_t(id);
        }
        return n;
    }
    void pendingReweight(unsigned raceFrames) {
        if (!reweightFrames_) return;
        if (--reweightFrames_ == 0) {
            // ReweightItemProbabilitiesNow.
            if (raceFinished_ || raceFrames < 90) return;
            const unsigned n = activeCount_ ? activeCount_ : 1;
            if (itemRacers_ == n) return;
            itemRacers_ = n; reweightTo_ = n;
        }
    }

    std::array<uint8_t, MaxRounds> plan_{};
    std::array<bool, MaxPlayers> active_{}, crossed_{};
    std::array<uint8_t, MaxPlayers> crossOrder_{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    std::array<uint16_t, MaxPlayers> lastLap_{};
    std::array<Event, MaxPlayers * 2> events_{};
    const uint8_t* byPosition_ = nullptr;
    unsigned players_ = 0, koPerRace_ = 1, usualLaps_ = 3, totalRounds_ = 0, activeCount_ = 0, roundIndex_ = 1;
    unsigned orderCursor_ = 0, eventCount_ = 0, reweightFrames_ = 0, reweightTo_ = 0, pendingTimer_ = 0, itemRacers_ = 12;
    uint16_t localMask_ = 1, finished_ = 0;
    bool on_ = false, raceFinished_ = false, finishNow_ = false, pendingEvent_ = false;
};

} // namespace mkw::rr_lapko
