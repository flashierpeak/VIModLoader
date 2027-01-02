// Testa etapa2_outfit.cpp no computador, com um jogo de mentira na mesma faixa de enderecos.
#include <sys/mman.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <vector>
#include "../port/pe/etapa2_outfit.h"
#include "../port/rt/host_api.h"
#include "host_slack.h"
using namespace vp;
static const uint64_t kBase = 4194304ull + 0xA000000; static const size_t kSize = 40u << 20;
static uint64_t kTable; static int kStride, kCount; static bool g_none;
struct Slot { bool used; std::vector<uint64_t>* items; };
static Slot slots[512]; static std::map<uint64_t,uint64_t> maps;
static uint64_t id; static std::vector<uint64_t> cells; static uint64_t ret[4];
static uint32_t live;
static void sync(int i) {
    if (g_none) return;
    uint64_t f = kTable + (uint64_t)i * kStride; uint64_t p = slots[i].items && !slots[i].items->empty() ? (uint64_t)slots[i].items->data() : 0; uint32_t n = p ? slots[i].items->size() : 0;
    memcpy((void*)f, &p, 8); memcpy((void*)(f + kCount), &n, 4);
}
extern "C" void nativeInit(uint64_t i) { id = i; cells.clear(); }
extern "C" void nativePush64(uint64_t v) { cells.push_back(v); }
extern "C" uint64_t* nativeCall() {
    memset(ret, 0, sizeof ret);
    if (id == 0xF3C87E2F9F2FF6B1ull) { int i = 5; while (slots[i].used) i += 3; slots[i] = {true, new std::vector<uint64_t>}; slots[i].items->reserve(200); sync(i); live++; ret[0] = 0x70000u | i; }
    else if (id == 0x702229C7017811F7ull) { int i = cells[0] & 0xffff; slots[i].items->push_back(cells[1]); sync(i); ret[0] = 1; }
    else if (id == 0x8D7FC24751107432ull) { int i = cells[0] & 0xffff; delete slots[i].items; slots[i] = {}; sync(i); live--; }
    else abort();
    return ret;
}
struct Area { uint64_t a, b; bool w; };
static std::vector<Area> areas;
namespace vp {
uint32_t host_ms() { return 0; }
HostRegion host_region_now(uint64_t p) { for (auto& r : areas) if (p >= r.a && p < r.b) return {r.a, r.b, true, true, r.w}; return {}; }
bool host_readable(uint64_t p, uint64_t n) { if (p > 1ull << 40) return true; for (auto& r : areas) if (p >= r.a && p + n <= r.b) return true; return false; }
bool look_outfit_load(uint32_t c) { return slots[c & 0xffff].used; }
namespace pe { bool tick_thread() { return true; } void logf(const char* f, ...) { va_list v; va_start(v, f); printf("  "); vprintf(f, v); puts(""); va_end(v); } }
}
using namespace vp::pe;
static vise_native_ctx_v1 call(vise_status_t (*f)(vise_native_ctx_v1*), std::vector<uint64_t> a, vise_status_t want = VISE_OK) {
    vise_native_ctx_v1 c{}; c.size = sizeof c; c.arg_count = a.size(); for (size_t i = 0; i < a.size(); i++) c.args[i] = a[i];
    vise_status_t s = f(&c); assert(s == want); return c;
}
int main(int n, char** v) {
    kStride = atoi(v[1]), kCount = atoi(v[2]), g_none = n > 3;
    assert(mmap((void*)kBase, kSize, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == (void*)kBase);
    areas = {{kBase, kBase + (8u << 20), false}, {kBase + (12u << 20), kBase + (13u << 20), true}, {kBase + (20u << 20), kBase + kSize, true}};  // com buracos
    kTable = kBase + (25u << 20) + 0x50;
    srand(1); // lixo: numeros e ponteiros que parecem fichas
    static uint64_t decoy[4] = {0x44E21C90D18B497Cull, 7, 7, 7};
    for (uint64_t p = kBase + (20u << 20); p < kBase + kSize; p += 8) if (rand() % 3 == 0 && !(p + 16 > kTable && p < kTable + 512 * 1024)) *(uint64_t*)p = rand() % 50 ? (uint64_t)rand() : 1ull << 32;
    for (int i = 0; i < 6; i++) { uint64_t p = kBase + (22u << 20) + i * 5000 / 8 * 8; *(uint64_t*)p = (uint64_t)decoy; *(uint32_t*)(p - 4) = 1; }
    uint32_t c;
    nativeInit(0xF3C87E2F9F2FF6B1ull); c = nativeCall()[0];
    for (uint64_t i = 1; i <= 20; i++) { nativeInit(0x702229C7017811F7ull); nativePush64(c); nativePush64(i << 32 | (0xA0000000 + i)); nativeCall(); }
    if (g_none) { for (int i = 0; i < 5; i++) call(etapa2_outfit_item, {c, 0}, VISE_ERR_NOT_SUPPORTED); assert(live == 1); puts("ok: sem ficha, recusa"); return 0; }
    for (uint64_t i = 0; i < 25; i++) { auto r = call(etapa2_outfit_item, {c, i}); assert(r.return_count == 1 && r.returns[0] == (i < 20 ? (i + 1) << 32 | (0xA0000001 + i) : 0)); }
    assert(call(etapa2_outfit_item, {c, 0xFFFFFFFFull}).returns[0] == 0);
    assert(call(etapa2_outfit_item, {0xFFFF, 0}).returns[0] == 0);
    assert(call(etapa2_outfit_load, {c}).returns[0] == 1 && call(etapa2_outfit_load, {0xFFFF}).returns[0] == 0);
    call(etapa2_outfit_load, {}, VISE_ERR_INVALID_ARG);
    assert(live == 1); puts("ok");
}
