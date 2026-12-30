#pragma once
#include <stdint.h>

#include "pc_money.h"
#include "pc_script_shadow.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcFrameTask = 0x29ED08A;
constexpr uint32_t kPcFrameCall = 0x29ED097;
constexpr uint32_t kPcScriptUpdate = 0x3DEC110;
constexpr uint32_t kPcUpdateEnter = 0x3DEE000, kPcUpdateLeave = 0x3DEE080, kPcUpdateFind = 0x3DEE100;
constexpr uint32_t kPcUpdateData = 0x3DEF000, kPcUpdateDataSize = 0x40;
constexpr uint32_t kPcSpare = 0x0B080000, kPcSpareSize = 0x100000;

void pc_tick_install(uint64_t image);
uint64_t pc_tick_call(PcCall which);
void pc_tick_watch();
void pc_tick_frame();
bool pc_tick_opens(uint64_t at, uint64_t n);
void* pc_spare_take(uint64_t wanted, uint64_t n, uint32_t prot, uint32_t min_reserve_pages = 0);
void* pc_spare_take_at(uint64_t exact, uint64_t n, uint32_t prot);
bool pc_spare_give(const void* at);
bool pc_spare_holds(uint64_t at, uint64_t n);
bool pc_spare_in(uint64_t at);
bool pc_spare_query(uint64_t at, VirtualRegion* out);
bool pc_spare_protect(uint64_t at, uint64_t n, uint32_t prot, uint32_t* old);

}
}
