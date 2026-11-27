#pragma once

#include <cmath>
#include <cstdint>

namespace Kinoko::System {

/// @brief LapSpeedModifier.cpp:123-127 (ApplyStatChanges), the offline custom engine class
/// (100-9999) speed factor, as Retro Rewind 6.13.5's Code.pul computes it (its first, PAL,
/// binary, code offset 0x377f4-0x37924; tools/tests/rr_engine_class.cpp checks every class bit for bit).
/// The compiler fused `0.002f*x + 0.7f` into one fmadds (one single rounding; product and sum
/// are exact in double, so double maths then one float rounding is the same): plain C float
/// maths of the source line gave a 1-ulp different factor for 614 of the 9900 classes. The
/// double `fmadd (1.5f/0.98f)*(pow-1.0)+head` is not reproduced fused: every class's result
/// sits over 12000 pow-ulps from a float rounding boundary (the test), so neither that
/// rounding nor the 3DS's pow against MSL's can change a factor.
[[nodiscard]] inline float RetroRewindCustomClassFactor(std::uint16_t custom) {
    const float x = static_cast<float>(custom);
    const float t = x > 500.0f ? x - 500.0f : 0.0f;
    volatile float lead = static_cast<float>(
            static_cast<double>(0.002f) * static_cast<double>(x) + static_cast<double>(0.7f));
    // Separate fmuls / fadds / fsubs in the binary: volatile keeps a compiler with FMA
    // (a PC build) from fusing them.
    volatile float a150 = x > 150.0f ? 0.008f * (x - 150.0f) : 0.0f;
    volatile float a200 = x > 200.0f ? 0.005f * (x - 200.0f) : 0.0f;
    volatile float a300 = x > 300.0f ? 0.0025f * (x - 300.0f) : 0.0f;
    volatile float a400 = x > 400.0f ? 0.001f * (x - 400.0f) : 0.0f;
    const float head = lead + a150 - a200 - a300 - a400;
    // MSL pow (PAL 0x8001bbf0) of the float base and (double)0.98f.
    const double q = std::pow(static_cast<double>(1.0f + t / 500.0f), static_cast<double>(0.98f)) - 1.0;
    const double v = static_cast<double>(head) + static_cast<double>(1.5f / 0.98f) * q;
    // fsub, frsp.
    return static_cast<float>(v - static_cast<double>(0.0015f * t));
}

} // namespace Kinoko::System
