#pragma once
#include "../dll/mod_keys.h"
#include "host_api.h"
#include "win.h"

namespace vp {
namespace pe {

inline modkeys::Owner* mod_asking(const void* from) {
    const Module* const m = module_at(from);
    return m ? modkeys::of_module(m->name) : nullptr;
}
inline int mod_key(const void* from, uint32_t vk) {
    const int own = modkeys::state(mod_asking(from), vk, true);
    return own >= 0 ? own | host_panel_key(vk, true) : host_key(vk);
}
inline bool mod_key_held(const void* from, uint32_t vk) {
    const int own = modkeys::state(mod_asking(from), vk, false);
    return own >= 0 ? ((own | host_panel_key(vk, false)) & 0x8000) != 0 : host_key_held(vk);
}

}
}
