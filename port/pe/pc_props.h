#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

// Models of a mod's own: the PC functions a mod calls to make their buffers, pictures and constants, answered with the console game's.
constexpr uint32_t kPcPropObject = 0x0350170;
constexpr uint32_t kPcPictureHash = 0x4F66800, kPcPictureHashSeed = 0x99FED30;
constexpr uint32_t kPcPropMemory = 0x00F9F00, kPcPropMemoryFlag = 0x760E17C;
constexpr uint32_t kPcPictureManagerAt = 0x78D5450, kPcPictureStore = 0xAB42E88, kPcPictureStoreSize = 0x88;

struct PropsStats { uint32_t made, mended, refused, noted, pictures, failed; };

bool pc_props_on();
void pc_props_install(uint64_t base);
uint64_t pc_props_call(PcCall which);
// The PC reads an object through its "who is this" function: at that one place it wants the real object.
uint64_t pc_props_ped(uint64_t usual);
void pc_props_read();
// The mod is about to use this object of the game.
void pc_props_look(uint64_t object);
// The mod read this much game memory, or was refused it (got = null).
void pc_props_seen(uint64_t from, uint64_t n, const void* got);
void pc_props_frame();

uint64_t pc_props_buffer(uint32_t count, uint32_t stride, uint32_t use, const uint64_t* data, uint32_t flags, uint8_t access);
// Corrects a geometry's {buffer, pieces, triangles, points} note when mending its list changed the counts.
bool pc_props_note(uint8_t* note);
PropsStats pc_props_stats();

}
}
