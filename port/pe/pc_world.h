#pragma once
#include <stdint.h>

#include "../../host/core/world.h"
#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcLowPage = 0x0B070000, kPcLowSize = 0x4000;

constexpr uint32_t kPcItemCatalog = 0xAB83EB8;
constexpr uint32_t kPcScriptHeap = 0xABCE178, kPcScriptHeapSize = 0xABCE1B0;
constexpr uint32_t kPcScriptListType = 0xABC4750;
constexpr uint32_t kPcWeather = 0xAB46140;
constexpr uint32_t kPcPersonNode = 0x7F0;
constexpr uint32_t kPcOutfitBuilt = 0x384FD20;
constexpr uint32_t kPcEntityFromId = 0x04D9FA40;
constexpr uint32_t kPcPedVtable = 0x0AF00000, kPcPedVtableSize = 0x100;

void pc_world_install(uint64_t image);
uint64_t pc_world_ped(const uint64_t* who);
uint64_t pc_world_entity(const WorldRef& who);
bool pc_world_who(uint64_t object, WorldRef* who);
bool pc_world_index(uint32_t index, WorldRef* who);
uint64_t pc_world_keep(const WorldRef& who);
uint64_t pc_world_player(uint32_t* number);
uint64_t pc_world_ped_pool();
uint64_t pc_world_call(PcCall which);
void pc_world_look(uint64_t from, uint64_t end);
void pc_world_read(uint64_t from, void* to, uint64_t n);
void pc_world_frame();
void pc_world_leave();

}
}
