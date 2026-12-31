#pragma once
#include <stdint.h>

#include "world.h"

namespace vp {

enum class Kind { Ped, Car, Object };
constexpr int kKinds = 3;
struct ListGame {
    uint64_t pools[kKinds];
    uint64_t name_of;
    uint64_t air_names;
    uint64_t air;
    uint64_t air_push;
    uint64_t label_text;
};
void lists_install(const ListGame& game);

constexpr uint32_t kNoPoolNumber = 0x1FFFFu;

bool list_size(Kind kind, int* used, int* room);
int list_all(Kind kind, WorldRef* out, int room);
bool list_name_of(uint64_t object, WorldRef* out);
uint32_t list_pool_number(Kind kind, uint64_t object);

const char* game_label(uint32_t label);

constexpr int kAirMost = 256;
bool air_known(uint32_t name);
bool air_get(uint32_t name, float* value);
bool air_set(uint32_t name, float value);
void air_clear(uint32_t name);
void air_frame();

}
