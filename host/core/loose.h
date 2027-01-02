#pragma once
#include <stdint.h>

namespace vp {

struct LooseGame {
    uint64_t raw;
    uint64_t get_entry;
    uint64_t modules;
    uint64_t manager;
    uint64_t handles;
    uint64_t resources;
    uint64_t order;
    uint64_t can_drop;
    uint64_t drop;
    uint64_t uses;
    uint64_t store_add;
    uint64_t clip_add;
    uint64_t enlist;
    const uint64_t* more_adds;
    int more_count;
    const uint64_t* wide_adds;
    int wide_count;
};
void loose_install(const LooseGame& game);

enum class Loose {
    Done,
    Busy,
    Off,
    NoFile,
    BadFile,
    BadKind,
    NoSlot,
    Full,
    Graphics,
};
struct LooseFacts { uint32_t handle, index, before, version, wanted; uint64_t pages, size; int32_t uses; bool dropped, added; uint32_t number; };
struct LooseFile { const char* path; uint32_t flags; uint64_t pages, size, time; };
Loose loose_put(const LooseFile& file, LooseFacts* facts, bool may_drop = true);
bool loose_holds(const LooseFacts& facts);
const char* loose_text(Loose r);
bool loose_can_add();  // new 3D parts: only where the add routines of this game version are known

}
