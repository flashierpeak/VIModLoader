#include "pc_natives.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../win32/pcimage.h"
#include "abi.h"
#include "host_pc_natives.h"
#include "host_slack.h"
#include "pc_script.h"
#include "pc_text.h"
#include "pc_watch.h"
#include "thread.h"

namespace vp { uint64_t any_native_va(uint64_t id); }

extern "C" {
void nativeInit(uint64_t id);
}

namespace vp {
namespace pe {
namespace {

static_assert(offsetof(PcNativeContext, argc) == 0x10 && offsetof(PcNativeContext, room) == 0x14, "contexto de PC");
constexpr uint32_t kMostArgs = 16, kMostResults = 16, kResults = 2;
PcNativeStats g_stats;
volatile uint64_t g_game_home = VP_HOME;

struct RevNative { uint32_t ps5, pc; };
RevNative* g_rev_natives;
int g_rev_count;
uint32_t g_rev_built;
uint32_t g_rev_lock;

void rev_sift(RevNative* a, int root, int n) {
    while (true) {
        int big = root;
        const int l = root * 2 + 1, r = l + 1;
        if (l < n && a[l].ps5 > a[big].ps5) big = l;
        if (r < n && a[r].ps5 > a[big].ps5) big = r;
        if (big == root) break;
        const RevNative tmp = a[root];
        a[root] = a[big], a[big] = tmp;
        root = big;
    }
}
void build_rev_natives() {
    if (__atomic_load_n(&g_rev_built, __ATOMIC_ACQUIRE)) return;
    const SpinGuard guard(&g_rev_lock);
    if (!__atomic_load_n(&g_rev_built, __ATOMIC_RELAXED)) {
        bool ok = true;
        if (vp_pc_native_count > 0) {
            auto* const buf = static_cast<RevNative*>(malloc(sizeof(RevNative) * static_cast<size_t>(vp_pc_native_count)));
            if (buf) {
                const uint64_t home = g_game_home;
                int n = 0;
                for (int i = 0; i < vp_pc_native_count; i++) {
                    const uint64_t va = any_native_va(vp_pc_native_id[i]);
                    if (va > home && va - home < 0x100000000ull)
                        buf[n++] = {static_cast<uint32_t>(va - home), vp_pc_native_rva[i]};
                }
                for (int i = n / 2 - 1; i >= 0; i--) rev_sift(buf, i, n);
                for (int i = n - 1; i > 0; i--) {
                    const RevNative tmp = buf[0];
                    buf[0] = buf[i], buf[i] = tmp;
                    rev_sift(buf, 0, i);
                }
                g_rev_natives = buf;
                g_rev_count = n;
            } else {
                ok = false;
            }
        }
        if (ok) __atomic_store_n(&g_rev_built, 1u, __ATOMIC_RELEASE);
    }
}

void run(const PcNativeContext* c, uint64_t id) {
    if (!c || !c->ret || (c->argc && !c->args)) return;
    if (c->argc > kMostArgs) {
        if (g_stats.refused++ == 0) logf("[pe] un native con %u argumentos: no caben", c->argc);
        return;
    }
    g_stats.calls++;
    nativeInit(id);
    for (uint32_t i = 0; i < c->argc; i++) text_push(c->args[i]);
    const uint64_t* const r = text_call();
    const uint32_t room = c->room ? c->room : kResults;
    if (r) memcpy(c->ret, r, (room < kMostResults ? room : kMostResults) * sizeof *r);
}

constexpr int kHookSlots = 24;
PcWatchBridge g_slots[kHookSlots];
int g_slot_count;

template <int I>
void call_orig(PcNativeContext* ctx) {
    if (const uint64_t fn = g_slots[I].target())
        reinterpret_cast<void (*)(NativeCtx*)>(fn)(reinterpret_cast<NativeCtx*>(ctx));
}

template <int I>
void bridge_ps5(NativeCtx* ctx) {
    const PcWatchBridge& s = g_slots[I];
    if (const uint64_t base = pc_base(); !is_own_ctx(ctx) && s.pc_rva && base && thread_ensure_gs()) {
        pc_script_sync_live();
        reinterpret_cast<MsFn<void, PcNativeContext*>>(base + s.pc_rva)(reinterpret_cast<PcNativeContext*>(ctx));
        return;
    }
    if (const uint64_t fn = s.trampoline())
        reinterpret_cast<void (*)(NativeCtx*)>(fn)(ctx);
}

#define SLOT_ORIG(i) reinterpret_cast<uint64_t>(&Ms<&call_orig<i>>::call)
#define SLOT_BRIDGE(i) reinterpret_cast<uint64_t>(&bridge_ps5<i>)
const uint64_t kOrigFns[kHookSlots] = {
    SLOT_ORIG(0),  SLOT_ORIG(1),  SLOT_ORIG(2),  SLOT_ORIG(3),  SLOT_ORIG(4),  SLOT_ORIG(5),
    SLOT_ORIG(6),  SLOT_ORIG(7),  SLOT_ORIG(8),  SLOT_ORIG(9),  SLOT_ORIG(10), SLOT_ORIG(11),
    SLOT_ORIG(12), SLOT_ORIG(13), SLOT_ORIG(14), SLOT_ORIG(15), SLOT_ORIG(16), SLOT_ORIG(17),
    SLOT_ORIG(18), SLOT_ORIG(19), SLOT_ORIG(20), SLOT_ORIG(21), SLOT_ORIG(22), SLOT_ORIG(23),
};
const uint64_t kBridgeFns[kHookSlots] = {
    SLOT_BRIDGE(0),  SLOT_BRIDGE(1),  SLOT_BRIDGE(2),  SLOT_BRIDGE(3),  SLOT_BRIDGE(4),  SLOT_BRIDGE(5),
    SLOT_BRIDGE(6),  SLOT_BRIDGE(7),  SLOT_BRIDGE(8),  SLOT_BRIDGE(9),  SLOT_BRIDGE(10), SLOT_BRIDGE(11),
    SLOT_BRIDGE(12), SLOT_BRIDGE(13), SLOT_BRIDGE(14), SLOT_BRIDGE(15), SLOT_BRIDGE(16), SLOT_BRIDGE(17),
    SLOT_BRIDGE(18), SLOT_BRIDGE(19), SLOT_BRIDGE(20), SLOT_BRIDGE(21), SLOT_BRIDGE(22), SLOT_BRIDGE(23),
};
#undef SLOT_ORIG
#undef SLOT_BRIDGE

}

bool pc_native_at(uint32_t rva, uint64_t* id) {
    int lo = 0, hi = vp_pc_native_count;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (vp_pc_native_rva[mid] < rva) lo = mid + 1;
        else hi = mid;
    }
    if (lo == vp_pc_native_count || vp_pc_native_rva[lo] != rva) return false;
    *id = vp_pc_native_id[lo];
    return true;
}
uint64_t pc_ps5_game_base() { return g_game_home; }
uint64_t pc_ps5_game_span() { return VP_IMAGE_END - 0x400000ull; }
bool pc_native_to_ps5_rva(uint32_t pc_rva, uint32_t* ps5_rva) {
    uint64_t id = 0;
    if (!pc_native_at(pc_rva, &id)) return false;
    const uint64_t va = any_native_va(id);
    if (va <= g_game_home || va - g_game_home >= 0x100000000ull) return false;
    *ps5_rva = static_cast<uint32_t>(va - g_game_home);
    return true;
}
bool ps5_rva_to_pc_native(uint32_t ps5_rva, uint32_t* pc_rva) {
    build_rev_natives();
    if (!g_rev_natives || !g_rev_count) return false;
    int lo = 0, hi = g_rev_count;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (g_rev_natives[mid].ps5 < ps5_rva) lo = mid + 1;
        else hi = mid;
    }
    if (lo == g_rev_count || g_rev_natives[lo].ps5 != ps5_rva) return false;
    *pc_rva = g_rev_natives[lo].pc;
    return true;
}
uint64_t pc_native_gate() { return reinterpret_cast<uint64_t>(&Ms<&run>::call); }
uint64_t pc_native_register(uint32_t pc_rva) {
    uint64_t id = 0;
    if (!pc_native_at(pc_rva, &id)) return 0;
    for (int i = 0; i < g_slot_count; i++)
        if (g_slots[i].pc_rva == pc_rva) return kOrigFns[i];
    if (g_slot_count >= kHookSlots) return 0;
    const int i = g_slot_count++;
    g_slots[i].init_native(0, pc_rva, id, kBridgeFns[i], nullptr);
    return kOrigFns[i];
}
void pc_natives_install(uint64_t image) {
    for (int i = 0; i < g_slot_count; i++) g_slots[i].snapshot(image);
}
void pc_natives_frame() {
    const uint64_t base = pc_base();
    if (!base) return;
    for (int i = 0; i < g_slot_count; i++) {
        if (g_slots[i].poll(base))
            logf("[pe] native de PC +%#x enganchado (id %016llx)", g_slots[i].pc_rva, static_cast<unsigned long long>(g_slots[i].native_id));
    }
}
PcNativeStats pc_native_stats() { return g_stats; }

}
}
