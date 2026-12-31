#include "pc_damage.h"

#include <stddef.h>
#include <string.h>

#include "../../host/core/damage.h"
#include "../../host/core/world_lists.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "pc_world.h"

namespace vp {
namespace pe {
namespace {

struct LimbsEntry {
    uint64_t ped;
    uint8_t gap[0x20];
    uint64_t bits;
    uint8_t tail[0x08];
};
static_assert(offsetof(LimbsEntry, ped) == 0 && offsetof(LimbsEntry, bits) == 0x28 && sizeof(LimbsEntry) == 0x38, "entrada de extremidades");

struct LimbsManager {
    uint8_t head[0x10];
    uint64_t entries;
    uint16_t count;
    uint8_t pad[6];
};
static_assert(offsetof(LimbsManager, entries) == 0x10 && offsetof(LimbsManager, count) == 0x18, "gestor de extremidades");

uint64_t g_image;
LimbsEntry g_limbs_entries[kDamageLimbMax];
LimbsManager g_limbs_mgr;

constexpr int kComponents = 64;
constexpr uint32_t kClassMask = 0x003E0000u, kPedClass = 0x00060000u;
constexpr float kDefaultScale = 1.6f;
struct PedComponent {
    uint8_t head[0x194];
    float value;
    uint8_t tail[0x68];
};
static_assert(offsetof(PedComponent, value) == 0x194 && sizeof(PedComponent) == 0x200, "componente de personaje");
uint32_t g_comp_ecs[kComponents];
PedComponent g_comps[kComponents];
int g_next_comp;

uint64_t ped_component(uint32_t ecs) {
    if ((ecs & kClassMask) != kPedClass) return 0;
    for (int i = 0; i < kComponents; i++)
        if (g_comp_ecs[i] == ecs) return reinterpret_cast<uint64_t>(&g_comps[i]);
    const int i = g_next_comp++ % kComponents;
    g_comp_ecs[i] = ecs;
    g_comps[i] = {};
    g_comps[i].value = kDefaultScale;
    return reinterpret_cast<uint64_t>(&g_comps[i]);
}

void sync_limbs() {
    static LimbEntry raw[kDamageLimbMax];
    const int n = damage_limbs(raw, kDamageLimbMax);
    uint16_t kept = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t obj = pc_world_entity(raw[i].ped);
        if (!obj) continue;
        g_limbs_entries[kept].ped = obj;
        g_limbs_entries[kept].bits = raw[i].bits;
        kept++;
    }
    g_limbs_mgr.count = kept;
}

void sync_bullets() {
    static BulletList lists[2];
    if (!damage_bullets(lists)) return;
    uint8_t* const base = reinterpret_cast<uint8_t*>(g_image + kPcBullets);
    for (int k = 0; k < 2; k++) {
        const BulletLayout& l = kBulletLayout[k];
        const int32_t n = lists[k].count;
        for (int i = 0; i < n; i++) {
            const uint64_t hit_pc = pc_world_entity(lists[k].items[i].hit);
            const uint64_t shooter_pc = pc_world_entity(lists[k].items[i].shooter);
            memcpy(base + l.at + static_cast<size_t>(i) * 16, lists[k].items[i].at, 16);
            memcpy(base + l.shooter + static_cast<size_t>(i) * 8, &shooter_pc, 8);
            memcpy(base + l.hit + static_cast<size_t>(i) * 8, &hit_pc, 8);
        }
        memcpy(base + l.count, &n, 4);
    }
}

void* request_init(void* req) {
    if (!req) return nullptr;
    uint8_t* const r = static_cast<uint8_t*>(req);
    memset(r, 0, kDamageRequestSize);
    for (int k = 0; k < 4; k++) memcpy(r + static_cast<size_t>(k) * 4, &kNoPoolNumber, sizeof kNoPoolNumber);
    const uint32_t tag = 0xE4DF46D5u;
    memcpy(r + 0x68, &tag, sizeof tag);
    return req;
}

int take_damage(uint64_t, void* req) {
    if (!req) return 0;
    DamageRequest copy;
    memcpy(copy.bytes, req, sizeof copy.bytes);
    uint32_t handles[4] = {};
    memcpy(handles, copy.bytes, sizeof handles);
    WorldRef target = {};
    if (!pc_world_index(handles[0] & kNoPoolNumber, &target)) return 0;
    WorldRef others[3] = {};
    for (int k = 0; k < 3; k++) {
        const uint32_t idx = handles[k + 1] & kNoPoolNumber;
        if (idx != kNoPoolNumber) pc_world_index(idx, &others[k]);
    }
    const int ok = damage_take(target, others, copy);
    if (ok) sync_limbs();
    return ok;
}

uint8_t may_damage(uint64_t obj) {
    WorldRef ref = {};
    return pc_world_who(obj, &ref) && damage_may(ref) ? 1 : 0;
}

}

void pc_damage_install(uint64_t image) {
    g_image = image;
    memset(reinterpret_cast<void*>(image + kPcBullets), 0, kPcBulletsSize);
    pc_known(kPcBullets, kPcBulletsSize);

    memset(&g_limbs_mgr, 0, sizeof g_limbs_mgr);
    memset(g_limbs_entries, 0, sizeof g_limbs_entries);
    memset(g_comp_ecs, 0, sizeof g_comp_ecs);
    memset(g_comps, 0, sizeof g_comps);
    g_next_comp = 0;
    g_limbs_mgr.entries = reinterpret_cast<uint64_t>(g_limbs_entries);
    const uint64_t mgr_ptr = reinterpret_cast<uint64_t>(&g_limbs_mgr);
    memcpy(reinterpret_cast<void*>(image + kPcLimbs), &mgr_ptr, sizeof mgr_ptr);
    pc_known(kPcLimbs, sizeof mgr_ptr);
}

void pc_damage_frame() {
    if (!g_image) return;
    sync_bullets();
    sync_limbs();
}

uint64_t pc_damage_call(PcCall which) {
    switch (which) {
    case PcCall::DeathComp: return reinterpret_cast<uint64_t>(&Ms<&damage_death>::call);
    case PcCall::GameClock: return reinterpret_cast<uint64_t>(&Ms<&damage_clock>::call);
    case PcCall::DamageRequest: return reinterpret_cast<uint64_t>(&Ms<&request_init>::call);
    case PcCall::DamageTake: return reinterpret_cast<uint64_t>(&Ms<&take_damage>::call);
    case PcCall::DamageMay: return reinterpret_cast<uint64_t>(&Ms<&may_damage>::call);
    case PcCall::PedComponent: return reinterpret_cast<uint64_t>(&Ms<&ped_component>::call);
    default: return 0;
    }
}

}
}
