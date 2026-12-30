#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcMakeText = 0x3758AE0;
constexpr uint32_t kPcSetLabel = 0x4511250;
constexpr uint32_t kPcEyeTake = 0x5524FD0, kPcEyeCount = 0xA9D7B60;
constexpr uint32_t kPcUiRegistry = 0x9E249A8;

void pc_ui_bridge_install(uint64_t image);
void pc_ui_bridge_frame();
uint64_t pc_ui_bridge_call(PcCall which);

}
}
