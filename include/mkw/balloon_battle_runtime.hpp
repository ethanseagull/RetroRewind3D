#pragma once
#include <mkw/balloon_presentation.hpp>
#include <memory>
#include <cstdint>
#include <vector>

namespace mkw {
class Renderer;
class RaceEffects;
struct RaceAudioFrame;
// Balloon-only model/state allocation; clear only after the GPU is idle.
class BalloonBattleRuntime {
public:
    BalloonBattleRuntime();
    ~BalloonBattleRuntime();
    // freeForAll: Retro Rewind's FFA battle, whose no-team balloons are its
    // falloon.brres model (BattleFFA.cpp:82,89; tools/cook_battle_balloons.py).
    bool reset(unsigned racers,const std::array<RaceTeam,12>& teams,unsigned initial=3,bool freeForAll=false);
    void clear();
    void step(RaceEffects& effects);
    void fillAudio(RaceAudioFrame& frame);
    void lose(unsigned racer,bool audible=true);
    void steal(unsigned thief,unsigned victim);
    void replenish(unsigned racer);
    // The balloons the presentation holds for the racer (attached or on their way).
    unsigned count(unsigned racer) const;
    // Retro Rewind's CommonAssets kartPartsDispParam/bikePartsDispParam (they
    // win over Race/Common's): balloon anchors for every vehicle (retail gives
    // vehicles 3-17 none). Empty files: Kinoko's retail anchors.
    void setDispParams(const std::vector<std::uint8_t>& kart,const std::vector<std::uint8_t>& bike);
    void draw(Renderer& renderer);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
