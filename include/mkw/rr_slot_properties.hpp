#pragma once
// Retro Rewind SlotProperties.cpp:9-17 PreventRSLCrash: the N64 Sherbet Land slot's frozen
// rescue (Effects::Player isSL: the frozen driver, the wait pose that stops) only when the
// course archive has ice.brres (390 Wii U Sherbet Land has none). Set at each race load
// (main.cpp); retail N64 Sherbet Land has the file.
namespace mkw {
inline bool sherbetIceRescue=true;
}
