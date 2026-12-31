#pragma once
#include <stdint.h>

#include "world.h"

namespace vp {

struct DamageGame {
    uint64_t bullets;
    uint64_t limbs;
    uint64_t take;
    uint64_t may;
    uint64_t death;
    uint64_t clock;
    uint32_t ped_class;
};

constexpr int kDamageBulletMax = 256;
struct BulletLayout {
    uint32_t at, count, shooter, hit;
};
constexpr BulletLayout kBulletLayout[2] = {
    {0x0000, 0x1000, 0x2020, 0x3030},
    {0x1010, 0x2010, 0x2828, 0x3838},
};
struct BulletHit {
    float at[4];
    WorldRef shooter;
    WorldRef hit;
};
struct BulletList {
    int count;
    BulletHit items[kDamageBulletMax];
};

constexpr int kDamageLimbMax = 128;
struct LimbEntry {
    WorldRef ped;
    uint64_t bits;
};

constexpr uint32_t kDamageRequestSize = 0x100;
struct alignas(32) DamageRequest {
    uint8_t bytes[kDamageRequestSize];
};

void damage_install(const DamageGame& game);

bool damage_bullets(BulletList out[2]);
int damage_limbs(LimbEntry* out, int room);
bool damage_may(const WorldRef& ped);
int damage_take(const WorldRef& ped, const WorldRef others[3], const DamageRequest& req);
uint64_t damage_death(uint32_t ecs);
int32_t damage_clock();

}
