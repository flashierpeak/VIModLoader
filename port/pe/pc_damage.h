#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcDeadFor = 0x004CB5D0;
constexpr uint32_t kPcDeathComp = 0x004CB600;
constexpr uint32_t kPcGameClock = 0x004CB620;
constexpr uint32_t kPcDamageRequest = 0x01BFC6F0;
constexpr uint32_t kPcBulletsInArea = 0x0253D090;
constexpr uint32_t kPcBulletsCount = 0x0253D4C0;
constexpr uint32_t kPcDamageTake = 0x033A8E00;
constexpr uint32_t kPcDamageMay = 0x033A9680;
constexpr uint32_t kPcPedComponent = 0x04E726B0;

constexpr uint32_t kPcBullets = 0x07641430;
constexpr uint32_t kPcBulletsSize = 0x4038;
constexpr uint32_t kPcLimbs = 0x0AB56D88;

void pc_damage_install(uint64_t image);
void pc_damage_frame();
uint64_t pc_damage_call(PcCall which);

}
}
