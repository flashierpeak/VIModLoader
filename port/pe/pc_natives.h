#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

struct PcNativeContext { uint64_t *args, *ret; uint32_t argc, room; };
bool pc_native_at(uint32_t rva, uint64_t* id);
uint64_t pc_ps5_game_base();
uint64_t pc_ps5_game_span();
bool pc_native_to_ps5_rva(uint32_t pc_rva, uint32_t* ps5_rva);
bool ps5_rva_to_pc_native(uint32_t ps5_rva, uint32_t* pc_rva);
uint64_t pc_native_gate();
uint64_t pc_native_register(uint32_t pc_rva);
void pc_natives_install(uint64_t image);
void pc_natives_frame();
struct PcNativeStats { uint64_t calls, refused; };
PcNativeStats pc_native_stats();

}
}
