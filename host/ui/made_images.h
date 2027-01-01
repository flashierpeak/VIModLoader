#pragma once
#include <stddef.h>
#include <stdint.h>

#include "../core/assets.h"

namespace vp {
namespace ui {

constexpr int kMadeFirst = 1 << 20;
constexpr int kMadeMost = 192;
constexpr int kMadeWide = 768, kMadeHigh = 768, kMadeLargest = 8192;

void made_memory(void* (*take)(size_t), bool (*spare)(size_t) = nullptr);  // spare: may a large copy take this much
int made_put(int id, const uint32_t* px, int w, int h);
struct Made { AssetEntry entry; uint16_t w, h; const uint8_t* body; uint32_t version; AssetEntry fallback_entry; const uint8_t* fallback_body; };
bool made_find(int id, Made* out);
void made_reset();

}
}
