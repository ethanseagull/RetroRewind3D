#pragma once
// DIAG LINEAR loan (Old 3DS memory measurement, Nov 23). A CXI packaged with
// SystemMode 96MB, run in Old 3DS mode, gets the 80 MB mode's heap and 16 MiB
// more LINEAR (main.cpp __system_allocateHeaps), which a ballast block holds
// from the start of main: every check and allocation sees the 80 MB mode's
// 32 MiB. Where a race load would fail for LINEAR (an allocation that returns
// null, the race sound budget, the pause preload's floor), the ballast shrinks
// by what is missing and the load goes on. lent(): LINEAR the race needed
// beyond 32 MiB. Release builds and every other launch: inactive.
#include <cstddef>
namespace mkw::linearLoan {
#ifndef MKW_RELEASE
extern std::size_t pending;          // set before main: the ballast to take
void start();                        // takes the ballast (start of main)
std::size_t ballast();               // ballast left (0: inactive)
std::size_t lent();                  // lent so far
// Lends at least `bytes` (rounded up to 64 KiB) from the ballast; false when inactive.
bool lend(std::size_t bytes,const char* why);
// Loans not yet reported (why, bytes); returns the count, at most `max`.
unsigned takeEvents(const char** why,std::size_t* bytes,unsigned max);
#else
inline std::size_t ballast(){return 0;}
inline std::size_t lent(){return 0;}
inline bool lend(std::size_t,const char*){return false;}
#endif
}
