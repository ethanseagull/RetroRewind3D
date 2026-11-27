#pragma once
// BMG text colour escapes (1A 08 00 00 01 00 XX): retail GlyphDrawer::
// SetupGXColors (USA 0x805c2cc4, jump table 0x808b3888) replaces the text's
// upper colour (TEV register 3) with XX's colour; 0 keeps the text box's own.
// Retro Rewind colours its console prefixes with them (SNES 0x30, N64 0x31...).
#include <cstdint>

namespace mkw {
// 0xRRGGBB00, or 0 for XX = 0 (the text box's own colours).
constexpr std::uint32_t bmgTextColour(unsigned index){
 switch(index){
 case 0x00:return 0;
 case 0x01:case 0x17:case 0x32:return 0xff000000u;
 case 0x10:case 0x30:return 0xffff0000u;
 case 0x11:return 0xffda0000u;
 case 0x12:return 0xffb60000u;
 case 0x13:return 0xff910000u;
 case 0x14:return 0xff6d0000u;
 case 0x15:return 0xff490000u;
 case 0x16:return 0xff240000u;
 case 0x20:return 0xff464600u;
 case 0x21:return 0x64b4ff00u;
 case 0x31:return 0x006fff00u;
 case 0x33:return 0x00ba0000u;
 case 0x40:return 0xea757d00u;
 default:return 0xffffff00u; // every other index, and above 64: white
 }
}
}
