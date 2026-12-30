#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

// What mods that furnish homes look for: the open-door records, the screen lists (fridge), the lamps, and the natives of
// attached objects and of loading a car, which they put themselves in front of.
constexpr uint32_t kPcDoorPoolCode = 0x135EF45, kPcDoorPoolAt = 0x7C22890;
constexpr uint32_t kPcHubCode = 0x131C0E4, kPcHubAt = 0x7C228A0;
constexpr uint32_t kPcScreenListCode = 0x4C2BA0, kPcScreenListAt = 0x74F8AE8;
constexpr uint32_t kPcLampOf = 0x5162130, kPcLightOf = 0x7C11B0, kPcLampTable = 0xABBF3B0, kLampTableSize = 32 * 0x238;

bool pc_home_knows(uint32_t rva);
void pc_home_install(uint64_t image);
uint64_t pc_home_call(PcCall which);
bool pc_home_opens(uint64_t at, uint64_t n);
void pc_home_frame();
uint64_t pc_home_hub();

}
}
