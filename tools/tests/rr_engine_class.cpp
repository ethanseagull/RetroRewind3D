// Host check of Retro Rewind's offline custom engine class factor (LapSpeedModifier.cpp:123-127)
// in Kinoko (game/system/RetroRewindClass.hh) against the code of RR 6.13.5's Code.pul, for
// every class the custom class page allows (100-9999, CustomEngineClassPage.cpp:117-122).
// Code.pul (first, PAL, binary; code offset 0x377f4): fmadds f2=0.002f*x+0.7f; fadds/fsubs the four float
// terms; fdivs/fadds the pow base; bl pow (PAL 0x8001bbf0) with (double)0.98f; fsub pw-1.0;
// fmadd (double)(1.5f/0.98f)*q+head; fmuls 0.0015f*t; fsub; frsp.
// Build (needs an x86 CPU with FMA for the reference):
//   g++ -std=c++20 -O2 -mfma -ffp-contract=off -Ivendor/kinoko/source tools/tests/rr_engine_class.cpp
// Also built with -ffp-contract=fast: the Kinoko function must not depend on the flag.
#include "game/system/RetroRewindClass.hh"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

static std::uint32_t bitsF(float f) { std::uint32_t u; std::memcpy(&u, &f, 4); return u; }
static std::uint64_t bitsD(double d) { std::uint64_t u; std::memcpy(&u, &d, 8); return u; }

// The binary, operation by operation (hardware fma: one rounding).
static double rrBinaryDouble(std::uint16_t c) {
    const float x = float(c);
    const float t = x > 500.0f ? x - 500.0f : 0.0f;
    float f2 = float(__builtin_fmaf(0.002f, x, 0.7f));
    volatile float a150 = x > 150.0f ? 0.008f * (x - 150.0f) : 0.0f;
    volatile float a200 = x > 200.0f ? 0.005f * (x - 200.0f) : 0.0f;
    volatile float a300 = x > 300.0f ? 0.0025f * (x - 300.0f) : 0.0f;
    volatile float a400 = x > 400.0f ? 0.001f * (x - 400.0f) : 0.0f;
    volatile float head = f2 + a150;
    head = head - a200; head = head - a300; head = head - a400;
    volatile float base = 1.0f + t / 500.0f;
    const double q = std::pow(double(base), double(0.98f)) - 1.0;
    const double f1 = __builtin_fma(double(1.5f / 0.98f), q, double(head));
    volatile float m = 0.0015f * t;
    return f1 - double(m);
}
static float rrBinary(std::uint16_t c) { return float(rrBinaryDouble(c)); }

// The source line as plain C (what a compiler without fused multiply-add makes of it).
static float rrSource(std::uint16_t c) {
    const float x = static_cast<float>(c);
    const float t = x > 500.0f ? x - 500.0f : 0.0f;
    float factor = 0.7f + 0.002f * x + (x > 150.0f ? 0.008f * (x - 150.0f) : 0.0f) - (x > 200.0f ? 0.005f * (x - 200.0f) : 0.0f) - (x > 300.0f ? 0.0025f * (x - 300.0f) : 0.0f)
      - (x > 400.0f ? 0.001f * (x - 400.0f) : 0.0f) + (1.5f / 0.98f) * (pow(1.0f + t / 500.0f, 0.98f) - 1.0f) - 0.0015f * t;
    return factor;
}

int main() {
    // The reference needs a fused fma: (1+2^-30)^2 - (1+2^-29) = 2^-60 only when fused.
    volatile double a = 1.0 + std::ldexp(1.0, -30), b = -(1.0 + std::ldexp(1.0, -29));
    if (__builtin_fma(a, a, b) != std::ldexp(1.0, -60)) {
        std::printf("FAIL: fma is not fused on this host (build with -mfma on an FMA CPU)\n");
        return 2;
    }
    // Pool constants of the other branches (Code.pul 0x6d648 / 0x6d698 / 0x6d694).
    assert(bitsF(5.0f / 3.0f) == 0x3fd55555u && bitsF(3.0f) == 0x40400000u && bitsF(2.66f) == 0x402a3d71u);
    unsigned bad = 0, srcDiff = 0;
    double minMargin = 1e300; unsigned minAt = 0;
    for (unsigned c = 100; c <= 9999; ++c) {
        const float ref = rrBinary(std::uint16_t(c));
        const float ours = Kinoko::System::RetroRewindCustomClassFactor(std::uint16_t(c));
        if (bitsF(ours) != bitsF(ref)) {
            if (++bad <= 10) std::printf("MISMATCH class %u: ours %.9g (%08x) RR %.9g (%08x)\n", c, ours, bitsF(ours), ref, bitsF(ref));
        }
        if (bitsF(rrSource(std::uint16_t(c))) != bitsF(ref)) ++srcDiff;
        // How far pow may be off (in its own ulps) before the float factor changes: the distance
        // from the pre-frsp double to the nearest float rounding boundary over k*ulp(pow).
        const double d = rrBinaryDouble(std::uint16_t(c));
        const float f = float(d);
        const float nb = double(f) <= d ? std::nextafter(f, INFINITY) : std::nextafter(f, -INFINITY);
        const double boundary = (double(f) + double(nb)) / 2.0;
        const float x = float(c), t = x > 500.0f ? x - 500.0f : 0.0f;
        const double pw = std::pow(double(1.0f + t / 500.0f), double(0.98f));
        if (t > 0.0f) {
            const double ulpPow = std::nextafter(pw, INFINITY) - pw;
            const double margin = std::fabs(d - boundary) / (double(1.5f / 0.98f) * ulpPow);
            if (margin < minMargin) { minMargin = margin; minAt = c; }
        }
    }
    std::printf("classes 100-9999: %u differ from Code.pul (must be 0)\n", bad);
    std::printf("plain-C source line differs from Code.pul in %u classes (the fused terms)\n", srcDiff);
    std::printf("pow may be off by %.0f ulp (closest: class %u) before any factor changes\n", minMargin, minAt);
    const unsigned samples[] = {100, 150, 175, 200, 250, 300, 400, 500, 501, 1000, 2000, 5000, 9999};
    for (unsigned c : samples) {
        const float f = Kinoko::System::RetroRewindCustomClassFactor(std::uint16_t(c));
        std::printf("  %4ucc factor %.9g (%08x)\n", c, f, bitsF(f));
    }
    if (bad) { std::printf("FAIL\n"); return 1; }
    std::printf("PASS\n");
    return 0;
}
