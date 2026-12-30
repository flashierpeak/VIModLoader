#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

// The PC game's "make a buffer" for mods that build models of their own, answered with the console game's own function.
struct PropsGame {
    uint64_t make_buffer;   // 01.002.001: 0x301F370
    uint64_t buffer_class;  // 01.002.001: 0xA7DB1F0
};
struct PropsStats { uint32_t made, mended, refused; };

void pc_props_install(const PropsGame& game);
uint64_t pc_props_buffer(uint32_t count, uint32_t stride, uint32_t use, const uint64_t* data, uint32_t flags, uint8_t access);
// Corrects a geometry's {list, pieces, triangles, points} note when mending its list changed the counts.
bool pc_props_note(uint8_t* note);
PropsStats pc_props_stats();

}
}
