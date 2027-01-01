#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcInvoke = 0x51860, kPcInvokeKnown = 32, kPcNewObject = 0x12D1D40, kPcNewObjectKnown = 31;

void pc_invoke_install(uint64_t image);
uint64_t pc_invoke_call(PcCall which);
bool pc_invoke_changed();
bool pc_invoke_opens(uint64_t at, uint64_t n);
void pc_invoke_turn();
bool pc_invoke_reading();
bool pc_invoke_read(uint64_t from, void* to, uint64_t n);
bool pc_invoke_aside();
void pc_invoke_again();

}
}
