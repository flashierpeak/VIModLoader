#include "thread.h"
#include "vicehook.h"

#include <stdlib.h>
#include <string.h>

#include "../../host/core/game_clock.h"
#include "../../host/core/native_bridge.h"
#include "../../host/core/tick.h"
#include "host_api.h"
#include "../win32/pcimage.h"
#include "pc_menu.h"
#include "pc_natives.h"
#include "pc_places.h"
#include "pc_pose.h"
#include "pc_tuning.h"
#include "pc_ui_bridge.h"
#include "pc_wardrobe.h"
#include "pc_weather.h"
#include "pc_script.h"
#include "pc_tick.h"
#include "pc_world.h"
#include "turn.h"
#include "win.h"
#include "win_gdi.h"

extern "C" int gettimeofday(void* tv, void* zone);

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kDetach = 3, kAttach = 2;

Thread* g_threads[kThreads];
Thread* g_now;
Sysarch g_sysarch;
const Image* g_images[kTlsModules];
int g_image_count;
Thread* g_waiting[kThreads];
int g_first, g_waiting_count;
uint32_t g_skipped;
int g_skips;
constexpr int kSkipsAFrame = 8;

uint64_t g_entered;
Turn g_turn;
FrameShare g_share;
Thread* g_painter;

constexpr int kGetGs = 130, kSetGs = 131;
enum : uint32_t { kSlotEmpty = 0, kSlotInit = 1, kSlotReady = 2, kSlotTombstone = 3 };

struct HookTeb {
    uint64_t fs0;
    uint32_t state;
    uint32_t last_error;
    uint64_t scratch[6];
    void* script_view;
    Teb teb;
    void* tls[kTlsSlots];
    void* fls[kFlsSlots];
};
constexpr int kHookTebs = 128;
HookTeb g_hook_tebs[kHookTebs];
HookTeb g_visit_hook;
HookTeb g_main_hook;
uint32_t g_hook_tls_lock;
bool get_gs(uint64_t* out) { return g_sysarch && g_sysarch(kGetGs, out) == 0; }
HookTeb* hook_teb_from_gs(uint64_t gs) {
    const uint64_t lo = reinterpret_cast<uint64_t>(&g_hook_tebs[0].teb);
    const uint64_t hi = reinterpret_cast<uint64_t>(&g_hook_tebs[kHookTebs]);
    if (gs < lo || gs >= hi) return nullptr;
    const uint64_t off = gs - lo;
    if (off % sizeof(HookTeb) != 0) return nullptr;
    return &g_hook_tebs[off / sizeof(HookTeb)];
}
HookTeb* current_hook_teb() {
    uint64_t cur_gs = 0;
    return get_gs(&cur_gs) ? hook_teb_from_gs(cur_gs) : nullptr;
}
uint64_t read_fs0() {
    uint64_t v = 0;
    __asm__ volatile("movq %%fs:0, %0" : "=r"(v));
    return v;
}
uint32_t hook_slot_hash(uint64_t fs0) {
    return static_cast<uint32_t>((fs0 >> 12) ^ (fs0 >> 24)) & (kHookTebs - 1);
}
}
uint64_t real_us() {
    int64_t tv[2] = {};
    gettimeofday(tv, nullptr);
    return static_cast<uint64_t>(tv[0]) * 1000000 + static_cast<uint32_t>(tv[1]);
}
namespace {

bool set_gs(Teb* teb) {
    uint64_t want = reinterpret_cast<uint64_t>(teb), now = 0;
    return g_sysarch && g_sysarch(kSetGs, &want) == 0 && g_sysarch(kGetGs, &now) == 0 && now == want;
}

void* alloc_tls_block(const Image& m) {
    uint8_t* const block = static_cast<uint8_t*>(malloc(m.tls_size + m.tls_zero + 16));
    if (!block) return nullptr;
    memcpy(block, m.tls_data, m.tls_size);
    memset(block + m.tls_size, 0, m.tls_zero);
    return block;
}

bool give_tls(Thread* t, int module) {
    void* const block = alloc_tls_block(*g_images[module]);
    if (!block) return false;
    t->tls[module] = block;
    return true;
}

}
struct UnicodeText { uint16_t size, room; const wchar_t* text; };
struct ProcessParameters {
    uint32_t room, size, flags, debug;
    uint64_t console[2], streams[3];
    UnicodeText folder;
    uint64_t folder_handle;
    UnicodeText libraries, image, command;
    uint8_t rest[0x440 - 0x80];
};
static_assert(offsetof(ProcessParameters, image) == 0x60 && sizeof(ProcessParameters) == 0x440, "RTL_USER_PROCESS_PARAMETERS");
struct ModuleList { uint32_t size, ready; uint64_t session; void* lists[6]; uint8_t rest[0x18]; };
struct Peb {
    uint8_t flags[8];
    uint64_t mutant;
    const void* image;
    ModuleList* modules;
    ProcessParameters* parameters;
    uint8_t rest[0x118 - 0x28];
    uint32_t major, minor;
    uint16_t build, service;
    uint32_t platform;
    uint8_t end[0x7d0 - 0x128];
};
static_assert(offsetof(Peb, parameters) == 0x20 && offsetof(Peb, major) == 0x118 && sizeof(Peb) == 0x7d0, "PEB");
namespace {

Peb* process_block() {
    static ProcessParameters parameters;
    static ModuleList modules;
    static Peb peb;
    if (peb.parameters) return &peb;
    static const wchar_t kGame[] = L"game.exe";
    const UnicodeText game = {sizeof kGame - sizeof *kGame, sizeof kGame, kGame};
    parameters.room = parameters.size = sizeof parameters, parameters.flags = 1;
    parameters.image = parameters.command = game;
    modules.size = 0x58, modules.ready = 1;
    for (int i = 0; i < 6; i++) modules.lists[i] = &modules.lists[i & ~1];
    peb.image = reinterpret_cast<const void*>(pc_base()), peb.modules = &modules, peb.parameters = &parameters;
    peb.major = 10, peb.build = 19045, peb.platform = 2;
    return &peb;
}

Thread* make_thread() {
    for (int i = 0; i < kThreads; i++) {
        Thread*& t = g_threads[i];
        if (t && t->used) continue;
        if (!t) t = static_cast<Thread*>(malloc(sizeof(Thread)));
        if (!t) return nullptr;
        memset(t, 0, sizeof *t);
        t->used = true;
        t->id = 0x1000 + 4 * static_cast<uint32_t>(i);
        t->teb.self = reinterpret_cast<uint64_t>(&t->teb);
        t->teb.process_id = process_id();
        t->teb.thread_id = t->id;
        t->teb.stack_base = ~0ull;
        t->teb.tls = t->tls;
        t->teb.peb = process_block();
        if (i > 0 && g_threads[0]) t->tls[kTlsGame] = g_threads[0]->tls[kTlsGame];
        for (int m = 0; m < g_image_count; m++)
            if (!give_tls(t, m)) return nullptr;
        return t;
    }
    return nullptr;
}

void tell_images(uint32_t reason) {
    for (int m = 0; m < g_image_count; m++)
        for (void* const* f = g_images[m]->tls_callbacks; f && *f; f++)
            reinterpret_cast<MsFn<void, void*, uint32_t, void*>>(*f)(g_images[m]->base, reason, nullptr);
}

void free_tls(Thread* t) {
    for (int m = 0; m < kTlsModules; m++) free(t->tls[m]), t->tls[m] = nullptr;
}

void finish(Thread* t) {
    tell_images(kDetach);
    free_tls(t);
    t->teb.stack_limit = 0;
    t->teb.stack_base = ~0ull;
    t->done = true;
    if (t->closed) t->used = false;
}

void* g_back[kThreads][5];
int slot_of(const Thread* t) { return static_cast<int>(t->id - 0x1000) / 4; }

void run_thread() {
    if (g_waiting_count == 0) return;
    Thread* const t = g_waiting[g_first];
    g_first = (g_first + 1) % kThreads;
    g_waiting_count--;
    if (!script_stack_bounds(&t->teb.stack_limit, &t->teb.stack_base)) {
        constexpr uint64_t kFiberStack = kScriptStackBig - (16u << 10);
        const uint64_t top = (reinterpret_cast<uint64_t>(&t) + 15u) & ~uint64_t{15};
        t->teb.stack_base = top;
        t->teb.stack_limit = top > kFiberStack ? top - kFiberStack : 0;
    }
    if (!thread_enter(t)) return;
    if (!__builtin_setjmp(g_back[slot_of(t)])) {
        tell_images(kAttach);
        t->exit_code = t->start(t->arg);
    }
    finish(thread_now());
}

bool starting(const Thread* t) {
    return t && t != g_threads[0] && t->used && !t->done && !module_has_script(reinterpret_cast<const void*>(t->start));
}
bool skip_wait(const Thread* me, bool yielded) {
    if (g_skipped >= kSkipMost || g_waiting_count > 0 || !starting(me)) return false;
    const uint32_t now = clock_ms(), mine = me->until - now;
    if (static_cast<int32_t>(mine) <= 0) return false;
    for (const Thread* t : g_threads) {
        if (t == me || !starting(t)) continue;
        if (!yielded || !t->waits || (t->limited && static_cast<int32_t>(t->until - me->until) < 0)) return false;
    }
    if (!yielded && g_skips >= kSkipsAFrame) return false;
    g_skips = yielded ? 1 : g_skips + 1;
    g_skipped += mine;
    return true;
}

Thread* g_visitor;
uint8_t* g_visit_stack;
constexpr size_t kVisitStack = kScriptStackBig;
struct Visit { void (*work)(void*); void* user; bool done; void *back, *stack; } g_visit;
bool visiting() { return g_visitor && g_now == g_visitor; }
[[noreturn]] void visit_ends(bool done) {
    g_visit.done = done;
    vp_fiber_switch(&g_visit.stack, g_visit.back);
    __builtin_trap();
}
[[noreturn]] void visit_body() {
    g_visit.work(g_visit.user);
    visit_ends(true);
}
void visit(void*) {
    if (!g_visitor && (g_visitor = make_thread())) g_visitor->done = true;
    if (!g_visit_stack) g_visit_stack = static_cast<uint8_t*>(malloc(kVisitStack));
    uint64_t before = 0;
    if (!g_visitor || !g_visit_stack || !get_gs(&before)) return;
    g_visitor->teb.stack_limit = reinterpret_cast<uint64_t>(g_visit_stack);
    g_visitor->teb.stack_base = reinterpret_cast<uint64_t>(g_visit_stack) + kVisitStack;
    Thread* const had = g_now;
    const uint64_t entered = g_entered;
    if (thread_enter(g_visitor)) {
        constexpr int kSaved = 6;
        uint64_t* sp = reinterpret_cast<uint64_t*>((reinterpret_cast<uint64_t>(g_visit_stack) + kVisitStack) & ~uint64_t{15});
        *--sp = 0, *--sp = reinterpret_cast<uint64_t>(&visit_body);
        for (int i = 0; i < kSaved; i++) *--sp = 0;
        vp_fiber_switch(&g_visit.back, sp);
        g_sysarch(kSetGs, &before);
    }
    g_now = had, g_entered = entered;
}

uint32_t real_ms() { return static_cast<uint32_t>(real_us() / 1000); }

}

uint32_t clock_ms() { return host_ms() + g_skipped; }
uint32_t clock_skipped_ms() { return g_skipped; }
uint64_t clock_fine_us() {
    static FrameClock clock;
    return clock.now(uint64_t{host_ms()} * 1000, g_entered, real_us()) + uint64_t{g_skipped} * 1000;
}

void threads_install(Sysarch sysarch) { g_sysarch = sysarch; }

Thread* thread_game() {
    if (!g_threads[0]) make_thread();
    return g_threads[0];
}
Thread* thread_now() { return g_now ? g_now : thread_game(); }

bool threads_add_image(const Image* image) {
    if (!image->tls_index) return true;
    const SpinGuard guard(&g_hook_tls_lock);
    if (g_image_count == kTlsModules) return false;
    const int idx = g_image_count;
    *image->tls_index = static_cast<uint32_t>(idx);
    g_images[idx] = image;
    const auto rollback = [&]() {
        for (Thread* t : g_threads)
            if (t && t->tls[idx]) free(t->tls[idx]), t->tls[idx] = nullptr;
        for (HookTeb& h : g_hook_tebs)
            if (h.tls[idx]) free(h.tls[idx]), h.tls[idx] = nullptr;
        g_images[idx] = nullptr;
    };
    for (Thread* t : g_threads)
        if (t && t->used && !give_tls(t, idx)) return rollback(), false;
    for (HookTeb& h : g_hook_tebs) {
        if (__atomic_load_n(&h.state, __ATOMIC_ACQUIRE) != kSlotReady) continue;
        void* const block = alloc_tls_block(*image);
        if (!block) return rollback(), false;
        h.tls[idx] = block;
    }
    g_image_count = idx + 1;
    return true;
}

bool thread_enter(Thread* t) {
    if (!t || !set_gs(&t->teb)) return false;
    g_now = t;
    g_entered = real_us();
    return true;
}

static HookTeb* hook_teb_ensure() {
    uint64_t cur_gs = 0;
    if (!get_gs(&cur_gs)) return nullptr;
    if (HookTeb* const h = hook_teb_from_gs(cur_gs)) {
        if (!h->tls[kTlsGame] && g_threads[0])
            h->tls[kTlsGame] = g_threads[0]->tls[kTlsGame];
        return h;
    }
    if (g_visitor && cur_gs == reinterpret_cast<uint64_t>(&g_visitor->teb)) return &g_visit_hook;
    if (cur_gs != 0) return &g_main_hook;
    const uint64_t fs0 = read_fs0();
    if (!fs0) return nullptr;
    const uint32_t h0 = hook_slot_hash(fs0);
    const auto reuse_slot = [&](HookTeb& h) -> HookTeb* {
        memset(h.scratch, 0, sizeof h.scratch);
        h.last_error = 0;
        memset(h.fls, 0, sizeof h.fls);
        if (!set_gs(&h.teb)) return nullptr;
        if (!h.tls[kTlsGame] && g_threads[0])
            h.tls[kTlsGame] = g_threads[0]->tls[kTlsGame];
        return &h;
    };
    for (int probe = 0; probe < kHookTebs; probe++) {
        HookTeb& h = g_hook_tebs[(h0 + static_cast<uint32_t>(probe)) & (kHookTebs - 1)];
        const uint32_t st = __atomic_load_n(&h.state, __ATOMIC_ACQUIRE);
        if (st == kSlotReady && h.fs0 == fs0) return reuse_slot(h);
        if (st == kSlotEmpty) break;
    }
    for (int probe = 0; probe < kHookTebs; probe++) {
        const uint32_t slot = (h0 + static_cast<uint32_t>(probe)) & (kHookTebs - 1);
        HookTeb& h = g_hook_tebs[slot];
        uint32_t expected = kSlotEmpty;
        if (!__atomic_compare_exchange_n(&h.state, &expected, kSlotInit, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            if (expected == kSlotReady && h.fs0 == fs0) return reuse_slot(h);
            continue;
        }
        h.last_error = 0;
        memset(h.scratch, 0, sizeof h.scratch);
        memset(h.fls, 0, sizeof h.fls);
        h.teb.self = reinterpret_cast<uint64_t>(&h.teb);
        h.teb.process_id = process_id();
        h.teb.thread_id = 0x2000u + 4u * slot;
        h.teb.stack_base = ~0ull;
        h.teb.tls = h.tls;
        h.teb.peb = process_block();
        if (g_threads[0]) h.tls[kTlsGame] = g_threads[0]->tls[kTlsGame];
        {
            const SpinGuard guard(&g_hook_tls_lock);
            int built = 0;
            for (; built < g_image_count; built++) {
                h.tls[built] = alloc_tls_block(*g_images[built]);
                if (!h.tls[built]) break;
            }
            h.fs0 = fs0;
            if (built < g_image_count || !set_gs(&h.teb)) {
                for (int m = 0; m < built; m++) free(h.tls[m]), h.tls[m] = nullptr;
                h.fs0 = 0;
                __atomic_store_n(&h.state, kSlotTombstone, __ATOMIC_RELEASE);
                return nullptr;
            }
            __atomic_store_n(&h.state, kSlotReady, __ATOMIC_RELEASE);
        }
        return &h;
    }
    return nullptr;
}

bool thread_ensure_gs() { return hook_teb_ensure() != nullptr; }
bool thread_is_hook() { return current_hook_teb() != nullptr; }
uint32_t thread_current_id() {
    if (const HookTeb* const h = current_hook_teb())
        return static_cast<uint32_t>(h->teb.thread_id);
    return thread_now()->id;
}
uint32_t thread_last_error() {
    if (const HookTeb* const h = current_hook_teb()) return h->last_error;
    return thread_now()->last_error;
}
void thread_set_last_error(uint32_t e) {
    if (HookTeb* const h = current_hook_teb()) {
        h->last_error = e;
        return;
    }
    thread_now()->last_error = e;
}
void** thread_fls_slots() {
    if (HookTeb* const h = current_hook_teb()) return h->fls;
    return thread_now()->fls;
}
uint64_t* thread_hook_scratch() {
    HookTeb* const h = hook_teb_ensure();
    return h ? h->scratch : nullptr;
}
HookScriptTls thread_hook_script_tls(void*** out_view, void*** out_tls_slot) {
    HookTeb* const h = hook_teb_ensure();
    if (!h) return HookScriptTls::Failed;
    if (h == &g_visit_hook || h == &g_main_hook) return HookScriptTls::Main;
    *out_view = &h->script_view;
    *out_tls_slot = &h->tls[kTlsGame];
    return HookScriptTls::Hook;
}

Thread* thread_create(MsFn<uint32_t, void*> start, void* arg) {
    if (g_waiting_count == kThreads) return nullptr;
    thread_game();
    Thread* const t = make_thread();
    if (!t) return nullptr;
    t->start = start;
    t->arg = arg;
    g_waiting[(g_first + g_waiting_count++) % kThreads] = t;
    if (host_start_script(&run_thread, true)) return t;
    g_waiting_count--;
    free_tls(t);
    t->used = false;
    return nullptr;
}

void thread_stack_limits(uint64_t* low, uint64_t* high) {
    const uint64_t sp = reinterpret_cast<uint64_t>(&low);
    const auto valid = [&](uint64_t lo, uint64_t hi) { return lo && hi && hi != ~0ull && lo < hi && sp >= lo && sp < hi; };
    const HookTeb* const h = current_hook_teb();
    const Teb* const teb = h ? &h->teb : &thread_now()->teb;
    uint64_t lo = teb->stack_limit, hi = teb->stack_base;
    if (!valid(lo, hi)) {
        if (!h && !visiting()) script_stack_bounds(&lo, &hi);
        if (!valid(lo, hi)) {
            const HostRegion stack = host_region(sp);
            if (stack.exists && stack.readable && stack.writable && valid(stack.begin, stack.end)) {
                lo = stack.begin, hi = stack.end;
            } else {
                const uint64_t page = sp & ~uint64_t{0xfff};
                lo = page > (128u << 10) ? page - (128u << 10) : 0x10000;
                hi = page + (32u << 10);
            }
        }
    }
    if (low) *low = lo;
    if (high) *high = hi;
}

void thread_exit(uint32_t code) {
    Thread* const me = thread_now();
    if (me == thread_game())
        for (;;) thread_yield(0);
    me->exit_code = code;
    __builtin_longjmp(g_back[slot_of(me)], 1);
}

uint32_t thread_turn_us() {
    const bool in_charge = window_in_charge();
    const uint32_t turn = g_turn.us(in_charge, input_waiting());
    if (!in_charge || !g_painter) return turn;
    g_share.frame(host_ms(), real_us());
    return g_share.us(turn, thread_now() == g_painter);
}
void thread_paints() { g_painter = thread_now(); }
void thread_breathe() {
    if (thread_is_hook() || visiting() || thread_now() == thread_game() || real_us() - g_entered <= thread_turn_us()) return;
    const uint64_t from = g_entered;
    const bool in_charge = window_in_charge();
    if (thread_yield(0) && !in_charge) g_turn.frame(g_entered - from);
}

static bool back_from(Thread* me, bool waited) {
    sync_frame();
    pc_script_frame();
    pc_natives_frame();
    pc_world_frame();
    pc_wardrobe_frame();
    pc_ui_bridge_frame();
    pc_places_frame();
    pc_tuning_frame();
    pc_weather_frame();
    pc_menu_frame();
    pc_pose_frame();
    pc_tick_frame();
    vicehook_frame();
    return thread_enter(me) && waited;
}
static void tell_share(const BridgeTurn& t, uint64_t us) {
    constexpr uint64_t kWindow = 10000000;
    constexpr int kMost = 12, kPart = 4;
    static uint64_t since, mine, natives, calls, slowest, slowest_id;
    static int told;
    const uint64_t now = real_us();
    const auto part = [&](uint64_t ticks) { return t.since ? static_cast<uint64_t>(static_cast<double>(us) * static_cast<double>(ticks) / static_cast<double>(t.since)) : 0; };
    mine += us, natives += part(t.ticks), calls += t.calls;
    if (part(t.slow_ticks) > slowest) slowest = part(t.slow_ticks), slowest_id = t.slow_id;
    if (since && now - since < kWindow) return;
    if (since && told < kMost && mine * kPart > now - since)
        told++, logf("[pe] los mods ocupan el %u %% del tiempo: suyo %u ms por segundo, natives %u ms (%u por segundo); el mas caro de una vez, %016llx, %u us", static_cast<uint32_t>(mine * 100 / (now - since)),
                     static_cast<uint32_t>((mine > natives ? mine - natives : 0) * 1000 / (now - since)), static_cast<uint32_t>(natives * 1000 / (now - since)),
                     static_cast<uint32_t>(calls * 1000000 / (now - since)), static_cast<unsigned long long>(slowest_id), static_cast<uint32_t>(slowest));
    since = now, mine = natives = calls = slowest = slowest_id = 0;
}
static void tell_turns() {
    constexpr uint32_t kEach = 600;
    constexpr int kMost = 6;
    static ClockStats was;
    static int told;
    const ClockStats now = clock_stats();
    if (told == kMost || now.turns - was.turns < kEach) return;
    told++, logf("[pe] turnos de los mods: %u fotogramas; en %u faltaba su guion y lo ha suplido otro, y %u se han perdido", now.turns - was.turns + now.missed - was.missed, now.stood - was.stood, now.missed - was.missed);
    was = now;
}
static void tell_long_turn() {
    constexpr uint64_t kLong = 500000;
    static int told;
    const BridgeTurn t = bridge_turn();
    const uint64_t us = real_us() - g_entered;
    tell_share(t, us);
    tell_turns();
    if (us < kLong || !t.since || told == 20) return;
    told++;
    const auto ms = [&](uint64_t ticks) { return static_cast<uint32_t>(static_cast<double>(us) * static_cast<double>(ticks) / static_cast<double>(t.since) / 1000); };
    logf("[pe] el mod ha parado el juego %u ms: %u natives, %u ms; el que mas, %016llx, %u veces, %u ms", static_cast<uint32_t>(us / 1000), t.calls, ms(t.ticks),
         static_cast<unsigned long long>(t.slow_id), t.slow_calls, ms(t.slow_ticks));
    logf("[pe] fuera de los natives: textos %u ms (%u veces), preguntas de memoria %u ms (%u), fallos atendidos %u ms (%u); lo mas sin un native, %u ms, entre %016llx y %016llx",
         ms(t.cost[kCostText].ticks), t.cost[kCostText].calls, ms(t.cost[kCostQuery].ticks), t.cost[kCostQuery].calls, ms(t.cost[kCostFault].ticks), t.cost[kCostFault].calls,
         ms(t.gap_ticks), static_cast<unsigned long long>(t.gap_from), static_cast<unsigned long long>(t.gap_to));
}
bool thread_yield(uint32_t ms) {
    if (thread_is_hook()) return false;
    if (visiting()) visit_ends(false);
    Thread* const me = thread_now();
    tell_long_turn();
    if (me != g_painter && me != thread_game()) g_share.frame(host_ms(), real_us()), g_share.worked(real_us() - g_entered);
    return back_from(me, host_wait(ms));
}

bool thread_visit(uint32_t wait_ms, void (*work)(void*), void* user) {
    struct Ask { void (*work)(void*); void* user; bool done; } ask = {work, user, false};
    const auto go = [](void* p) {
        Ask& a = *static_cast<Ask*>(p);
        g_visit = {a.work, a.user, false, nullptr, nullptr};
        visit(nullptr);
        a.done = g_visit.done;
    };
    return host_borrow_turn(&real_ms, wait_ms, go, &ask) && ask.done;
}

bool thread_wait(bool (*ready)(void*), void* user, uint32_t ms) {
    if (thread_is_hook()) return ready(user);
    Thread* const me = thread_now();
    const uint32_t from = clock_ms();
    bool yielded = false;
    for (;;) {
        if (ready(user)) return true;
        if (ms != kForever && clock_ms() - from >= ms) return false;
        me->waits = true, me->limited = ms != kForever, me->until = from + ms;
        const bool skipped = me->limited && skip_wait(me, yielded);
        const bool waited = skipped || thread_yield(0);
        me->waits = false;
        if (!waited) return false;
        yielded = !skipped;
    }
}

bool thread_pause(bool (*ready)(void*), void* user, uint32_t ms) {
    if (thread_is_hook()) return ready(user);
    Thread* const me = thread_now();
    if (ready(user)) return true;
    if (visiting()) visit_ends(false);
    const uint64_t used = real_us() - g_entered;
    if (me != thread_game() && used < thread_turn_us() / 2 && me->nap.paid(ms)) {
        back_from(me, host_wait_turn());
        g_entered -= used;
        return ready(user);
    }
    const uint32_t from = clock_ms();
    const bool came = thread_wait(ready, user, ms);
    me->nap.slept(ms, clock_ms() - from);
    return came;
}

}
}
