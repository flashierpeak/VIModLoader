#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcFillSite = 0x27727B0, kPcFillShoes = 0x27727B9;
constexpr uint32_t kPcVestOff = 0x2B84920, kPcVestOffTarget = 0x2F7BDC0;
constexpr uint32_t kPcSaveBranch = 0x28841E5;
constexpr uint32_t kPcVestAfterHit = 0x4BBD510, kPcVestAfterLook = 0x0FE0860;
constexpr uint32_t kPcStrip = 0x5B76850, kPcStripAskedCall = 0x3E8F25A, kPcStripThunk = 0x3E99E10;
constexpr uint32_t kPcInStock = 0x3E9B220, kPcStock = 0xABB8E50;
constexpr uint32_t kPcRoom = 0x08F7C00, kPcSlotLimit = 0x08F7EC0, kPcFindItem = 0x0C16380, kPcSlotPending = 0x1FE50C0;
constexpr uint32_t kPcNoItem = 0x671A1D0, kPcInventories = 0xA922BD8, kPcUnlockMgr = 0xA922F90;
constexpr uint32_t kPcLimitTable = 0xABB6920, kPcAwardsRoot = 0xABB81F8;

void pc_wardrobe_install(uint64_t image);
void pc_wardrobe_frame();
uint64_t pc_wardrobe_call(PcCall which);

}
}
