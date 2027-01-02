#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr int kHeaps = 3;
constexpr size_t kBigBlock = 1 << 20;
constexpr size_t kMiddleBlock = 4096;
constexpr uint64_t kHeapLow = 128ull << 20, kHeapVeryLow = 48ull << 20;
constexpr uint64_t kHeapSpare = 64ull << 20;

struct HeapRoom { uint64_t size, free, least; };

void heaps_use(const uint64_t (&at)[kHeaps]);
bool heap_room(int which, HeapRoom* out);
bool heap_elsewhere(size_t n);
// Is the memory of the roomy heap as quick to read as that of the first one? Ticks for the same reading in both.
// Once that is known to be so, everything the mods and the loader ask for goes to the roomy one.
struct HeapPace { uint32_t first, roomy; bool known, good; };
HeapPace heap_pace();
void heap_try_pace();
void* heap_take(size_t n);
bool heap_fits(uint64_t n, uint64_t first, uint64_t spare);
bool heap_give(void* p);

}
