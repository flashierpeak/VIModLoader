#include "heaps.h"

#include <string.h>

namespace vp {
namespace {

constexpr uint64_t kReach = 512ull << 20;
constexpr uint64_t kLeast = 16ull << 20, kMost = 8ull << 30;
constexpr size_t kAlign = 32;
constexpr int kAllocate = 0, kFree = 2;

struct Heap {
    const uint64_t* table;
    uint8_t unknown[0x18];
    uint64_t begin;
    uint8_t lists[0x1208];
    uint64_t size, used, free, least;
};
static_assert(offsetof(Heap, begin) == 0x20 && offsetof(Heap, size) == 0x1230 && offsetof(Heap, least) == 0x1248, "monton");

const Heap* g_heaps[kHeaps];
HeapPace g_pace;
bool g_trying;
constexpr int kRoomy = kHeaps - 1;
constexpr size_t kTrial = 64 << 10;

bool near(uint64_t a, uint64_t b) { return a - b + kReach < 2 * kReach; }

const Heap* known(int which) {
    const Heap* const h = g_heaps[which];
    if (!h) return nullptr;
    const uint64_t at = reinterpret_cast<uint64_t>(h), table = reinterpret_cast<uint64_t>(h->table);
    if (!table || table & 7 || !near(table, at) || !h->begin) return nullptr;
    if (h->size < kLeast || h->size > kMost || h->free > h->size || h->used > h->size) return nullptr;
    return near(h->table[kAllocate], at) && near(h->table[kFree], at) ? h : nullptr;
}

uint64_t to_spare(int which, const Heap* h) {
    const uint64_t spare = which ? kHeapSpare : 0;
    return h->free > spare ? h->free - spare : 0;
}

// The best of several readings, so that an interruption does not count. The first one brings it into the cache.
uint32_t pace_of(const Heap* h) {
    void* const p = reinterpret_cast<void* (*)(const Heap*, size_t, size_t)>(h->table[kAllocate])(h, kTrial, kAlign);
    if (!p) return 0;
    volatile uint64_t* const at = static_cast<volatile uint64_t*>(p);
    for (size_t i = 0; i < kTrial / 8; i++) at[i] = i;
    uint64_t best = ~0ull;
    for (int turn = 0; turn < 6; turn++) {
        const uint64_t from = __builtin_ia32_rdtsc();
        for (size_t i = 0; i < kTrial / 8; i++) static_cast<void>(at[i]);
        const uint64_t took = __builtin_ia32_rdtsc() - from;
        if (turn && took < best) best = took;
    }
    reinterpret_cast<void (*)(const Heap*, void*)>(h->table[kFree])(h, p);
    return best < ~0u ? static_cast<uint32_t>(best) : ~0u;
}

}

void heaps_use(const uint64_t (&at)[kHeaps]) {
    for (int i = 0; i < kHeaps; i++) g_heaps[i] = reinterpret_cast<const Heap*>(at[i]);
}

bool heap_room(int which, HeapRoom* out) {
    const Heap* const h = known(which);
    if (h) *out = {h->size, h->free, h->least};
    return h != nullptr;
}

bool heap_elsewhere(size_t n) {
    if (n >= kBigBlock) return true;
    if (__atomic_load_n(&g_pace.good, __ATOMIC_ACQUIRE)) return true;
    const Heap* const h = known(0);
    return h && h->free < (n >= kMiddleBlock ? kHeapLow : kHeapVeryLow);
}

HeapPace heap_pace() { return g_pace; }
void heap_try_pace() {
    if (g_pace.known) return;
    const Heap* const first = known(0);
    const Heap* const roomy = known(kRoomy);
    if (!first || !roomy || to_spare(kRoomy, roomy) < kHeapLow || __atomic_exchange_n(&g_trying, true, __ATOMIC_ACQ_REL)) return;
    g_pace.first = pace_of(first), g_pace.roomy = pace_of(roomy);
    __atomic_store_n(&g_pace.good, g_pace.first && g_pace.roomy && g_pace.roomy / 2 <= g_pace.first, __ATOMIC_RELEASE);
    __atomic_store_n(&g_pace.known, true, __ATOMIC_RELEASE);
}

void* heap_take(size_t n) {
    bool tried[kHeaps] = {};
    for (int turn = 0; turn < kHeaps; turn++) {
        int best = -1;
        uint64_t most = 0;
        for (int i = 0; i < kHeaps; i++) {
            const Heap* const h = tried[i] ? nullptr : known(i);
            const uint64_t room = h ? to_spare(i, h) : 0;
            if (room >= n && room > most) best = i, most = room;
        }
        if (best < 0) return nullptr;
        tried[best] = true;
        const Heap* const h = g_heaps[best];
        if (void* const p = reinterpret_cast<void* (*)(const Heap*, size_t, size_t)>(h->table[kAllocate])(h, n, kAlign)) return p;
    }
    return nullptr;
}

bool heap_fits(uint64_t n, uint64_t first, uint64_t spare) {
    const Heap* const h = known(0);
    if (!h || h->free < first + spare) return false;
    for (int i = 1; i < kHeaps; i++) {
        const Heap* const other = known(i);
        const uint64_t room = other ? to_spare(i, other) : 0;
        if (room >= n && room - n >= h->free) return true;
    }
    return h->free - first - spare >= n;
}

bool heap_give(void* p) {
    const uint64_t at = reinterpret_cast<uint64_t>(p);
    for (int i = 1; i < kHeaps; i++) {
        const Heap* const h = known(i);
        if (!h || at < h->begin || at - h->begin >= h->size) continue;
        reinterpret_cast<void (*)(const Heap*, void*)>(h->table[kFree])(h, p);
        return true;
    }
    return false;
}

}
