#include "damage.h"

#include <string.h>

#include "world_lists.h"

namespace vp {
namespace {

DamageGame g_game;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class F> F* fn(uint64_t p) { return reinterpret_cast<F*>(p); }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

constexpr uint64_t kTypeAt = 0x30;
constexpr uint8_t kVehicleType = 2, kPedType = 3, kObjectType = 4;
bool dynamic_entity(uint64_t object) {
    if (!pointer(object)) return false;
    const uint8_t type = at<uint8_t>(object + kTypeAt);
    return type == kVehicleType || type == kPedType || type == kObjectType;
}

}

void damage_install(const DamageGame& game) { g_game = game; }

bool damage_bullets(BulletList out[2]) {
    out[0].count = out[1].count = 0;
    if (!g_game.bullets) return false;
    for (int k = 0; k < 2; k++) {
        const BulletLayout& l = kBulletLayout[k];
        const int32_t raw = at<int32_t>(g_game.bullets + l.count);
        if (raw <= 0) continue;
        const int n = raw < kDamageBulletMax ? raw : kDamageBulletMax;
        for (int i = 0; i < n; i++) {
            const uint64_t hit_obj = at<uint64_t>(g_game.bullets + l.hit + static_cast<uint64_t>(i) * 8);
            const uint64_t shooter_obj = at<uint64_t>(g_game.bullets + l.shooter + static_cast<uint64_t>(i) * 8);
            WorldRef hit_ref = {}, shooter_ref = {};
            if (dynamic_entity(hit_obj)) list_name_of(hit_obj, &hit_ref);
            if (dynamic_entity(shooter_obj)) list_name_of(shooter_obj, &shooter_ref);
            BulletHit& dst = out[k].items[i];
            memcpy(dst.at, reinterpret_cast<const void*>(g_game.bullets + l.at + static_cast<uint64_t>(i) * 16), 16);
            dst.shooter = shooter_ref;
            dst.hit = hit_ref;
        }
        out[k].count = n;
    }
    return true;
}

int damage_limbs(LimbEntry* out, int room) {
    if (!g_game.limbs || !out || room <= 0) return 0;
    const uint64_t mgr = at<uint64_t>(g_game.limbs);
    if (!pointer(mgr)) return 0;
    const uint64_t table = at<uint64_t>(mgr + 0x10);
    const uint16_t count = at<uint16_t>(mgr + 0x18);
    if (!pointer(table) || !count || count > 1024) return 0;
    int n = 0;
    for (int i = 0; i < count && n < room; i++) {
        const uint64_t entry = table + static_cast<uint64_t>(i) * 0x38;
        const uint64_t ped_obj = at<uint64_t>(entry);
        if (!pointer(ped_obj) || at<uint8_t>(ped_obj + kTypeAt) != kPedType) continue;
        WorldRef ref = {};
        if (!list_name_of(ped_obj, &ref)) continue;
        out[n++] = {ref, at<uint64_t>(entry + 0x28)};
    }
    return n;
}

bool damage_may(const WorldRef& ped) {
    if (!g_game.may) return false;
    const uint64_t obj = world_object(ped, g_game.ped_class);
    return obj && fn<bool(uint64_t)>(g_game.may)(obj);
}

int damage_take(const WorldRef& ped, const WorldRef others[3], const DamageRequest& req) {
    if (!g_game.take || !g_game.limbs) return 0;
    uint64_t bits = 0;
    memcpy(&bits, req.bytes + 0x60, sizeof bits);
    if (!bits) return 0;
    const uint64_t mgr = at<uint64_t>(g_game.limbs);
    const uint64_t obj = world_object(ped, g_game.ped_class);
    if (!pointer(mgr) || !obj) return 0;
    const uint32_t who = list_pool_number(Kind::Ped, obj);
    if ((who & kNoPoolNumber) == kNoPoolNumber) return 0;
    DamageRequest copy = req;
    memcpy(copy.bytes, &who, sizeof who);
    for (int k = 0; k < 3; k++) {
        uint32_t slot = kNoPoolNumber;
        if (others && others[k].a) {
            const uint64_t other = world_object(others[k], g_game.ped_class);
            if (other) slot = list_pool_number(Kind::Ped, other);
        }
        memcpy(copy.bytes + static_cast<size_t>(k + 1) * 4, &slot, sizeof slot);
    }
    return fn<int(uint64_t, void*)>(g_game.take)(mgr, copy.bytes) & 0xFF;
}

uint64_t damage_death(uint32_t ecs) {
    if (!g_game.death || !ecs) return 0;
    const uint64_t comp = fn<uint64_t(uint32_t)>(g_game.death)(ecs);
    return pointer(comp) && pointer(at<uint64_t>(comp + 0x20)) ? comp : 0;
}

int32_t damage_clock() { return g_game.clock ? at<int32_t>(g_game.clock) : 0; }

}
