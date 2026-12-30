#include "pc_home.h"

#include <stddef.h>
#include <string.h>

#include "../../host/core/native_call.h"
#include "../../host/core/watch.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "host_api.h"
#include "host_doors.h"
#include "pc_natives.h"
#include "thread.h"

namespace vp {
bool is_own_ctx(const void* ctx);
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

uint64_t g_image;

template <class T> bool peek(uint64_t from, T* out) {
    if (!host_readable(from, sizeof(T))) return false;
    memcpy(out, reinterpret_cast<const void*>(from), sizeof(T));
    return true;
}

// ---- Lamps

uint64_t lamp_of(uint32_t id) { return VP_LAMP_OF ? reinterpret_cast<uint64_t (*)(uint32_t)>(VP_LAMP_OF)(id) : 0; }
uint64_t light_of(uint64_t object, uint64_t light, uint8_t make) {
    constexpr uint64_t kDesign = 0xE0, kNumber = 0xA0;
    uint64_t design;
    uint32_t number;
    if (!VP_LIGHT_OF || !object || !light || !peek(light + kDesign, &design) || !peek(design + kNumber, &number)) return 0;
    return reinterpret_cast<uint64_t (*)(uint64_t, uint32_t, uint8_t, uint64_t, uint64_t)>(VP_LIGHT_OF)(object, number, make, light, 0);
}

// ---- The hub that hands the game's screen messages to whoever waits for them: two tables, 8 bytes later on the console

constexpr uint64_t kHubTables = 0x30, kPcHubTables = 0x28, kHubTablesSize = 0x20;
struct Hub { uint8_t bytes[0x80]; } g_hub;
const Hub* g_hub_at;

// ---- Natives a mod puts itself in front of. On a PC it writes a jump over the start of the native. Here that start is a copy:
// when the jump appears, the console game's own native is taken over, and each call goes through the mod's jump first.

constexpr int kHooks = 6;
constexpr uint8_t kJump = 0xE9;
constexpr uint32_t kWaitMs = 100;
struct Hook { uint32_t rva; uint64_t id, native; bool told; uint32_t missed; };
Hook g_hooks[kHooks] = {{0x3C0C030}, {0x3C0ED20}, {0x3C0FA70}, {0x3C17B00}, {0x3E82F40}, {0x3E8A3F0}};
struct Ask { int hook; NativeCtx* ctx; bool ran; };
Ask* g_ask;
static_assert(sizeof(NativeCtx) == sizeof(PcNativeContext) && offsetof(NativeCtx, argc) == offsetof(PcNativeContext, argc), "contexto");

bool jumped(const Hook& h) { return g_image && *reinterpret_cast<const volatile uint8_t*>(g_image + h.rva) == kJump; }
void really(const Hook& h, NativeCtx* ctx) {
    if (const uint64_t original = watch_original(h.native)) reinterpret_cast<void (*)(NativeCtx*)>(original)(ctx);
}
void mod_native(void* p) {
    Ask& a = *static_cast<Ask*>(p);
    g_ask = &a;
    reinterpret_cast<MsFn<void, NativeCtx*>>(g_image + g_hooks[a.hook].rva)(a.ctx);
    g_ask = nullptr;
}
template <int I> void on_native(NativeCtx* ctx) {
    Hook& h = g_hooks[I];
    if (is_own_ctx(ctx) || !jumped(h)) return really(h, ctx);
    Ask a = {I, ctx, false};
    if (thread_visit(kWaitMs, &mod_native, &a)) return;
    if (g_ask == &a) g_ask = nullptr;
    if (h.missed++ == 0) logf("[pe] +%#x: el mod no ha podido atender un native", h.rva);
    if (!a.ran) really(h, ctx);
}
template <int I> void real_native(PcNativeContext* c) {
    if (g_ask && g_ask->hook == I && reinterpret_cast<PcNativeContext*>(g_ask->ctx) == c) return g_ask->ran = true, really(g_hooks[I], g_ask->ctx);
    if (g_ask && g_ask->hook == I) g_ask->ran = true;
    reinterpret_cast<MsFn<void, PcNativeContext*, uint64_t>>(pc_native_gate())(c, g_hooks[I].id);
}
template <int I> uint64_t gate() { return reinterpret_cast<uint64_t>(&Ms<&real_native<I>>::call); }
constexpr void (*kOn[kHooks])(NativeCtx*) = {&on_native<0>, &on_native<1>, &on_native<2>, &on_native<3>, &on_native<4>, &on_native<5>};

void take_over(int i) {
    Hook& h = g_hooks[i];
    if (h.told || !jumped(h)) return;
    if (!h.native) h.native = watch_address_of(h.id);
    const WatchState s = watch_native(h.id, reinterpret_cast<uint64_t>(kOn[i]));
    if (s == kWatchWanted) return;
    h.told = true;
    logf("[pe] un mod se pone delante del native %016llx (+%#x): %s", static_cast<unsigned long long>(h.id), h.rva, s == kWatchOn ? "hecho" : "no se puede");
}

}

bool pc_home_knows(uint32_t rva) {
    switch (rva) {
    case kPcDoorPoolCode: return VP_DOOR_POOL != 0;
    case kPcHubCode: return VP_UI_HUB != 0;
    case kPcScreenListCode: return VP_SCREEN_LIST != 0;
    case kPcLampOf: return VP_LAMP_OF && VP_LAMP_TABLE;
    case kPcLightOf: return VP_LIGHT_OF != 0;
    default: return true;
    }
}
void pc_home_install(uint64_t image) {
    g_image = image, g_ask = nullptr;
    for (Hook& h : g_hooks) {
        h.native = h.id = 0, h.told = false, h.missed = 0;
        pc_native_at(h.rva, &h.id);
    }
}
uint64_t pc_home_call(PcCall which) {
    switch (which) {
    case PcCall::LampOf: return reinterpret_cast<uint64_t>(&Ms<&lamp_of>::call);
    case PcCall::LightOf: return reinterpret_cast<uint64_t>(&Ms<&light_of>::call);
    case PcCall::Native0: return gate<0>();
    case PcCall::Native1: return gate<1>();
    case PcCall::Native2: return gate<2>();
    case PcCall::Native3: return gate<3>();
    case PcCall::Native4: return gate<4>();
    case PcCall::Native5: return gate<5>();
    default: return 0;
    }
}
uint64_t pc_home_hub() {
    uint64_t hub;
    if (!VP_UI_HUB || !peek(VP_UI_HUB, &hub) || !host_readable(hub + kHubTables, kHubTablesSize)) return 0;
    memcpy(g_hub.bytes + kPcHubTables, reinterpret_cast<const void*>(hub + kHubTables), kHubTablesSize);
    g_hub_at = &g_hub;
    return reinterpret_cast<uint64_t>(&g_hub_at);
}
bool pc_home_opens(uint64_t at, uint64_t n) {
    for (const Hook& h : g_hooks)
        if (g_image && at == g_image + h.rva && n <= 8) return true;
    return false;
}
void pc_home_frame() {
    if (!g_image) return;
    for (int i = 0; i < kHooks; i++) take_over(i);
}

}
}
