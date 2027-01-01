#include "win_hook.h"

#include "gone.h"
#include "guard.h"
#include "win.h"

namespace vp {
namespace pe {
namespace {

using HookProc = MsFn<int64_t, int, uint64_t, int64_t>;
using TimerProc = MsFn<void, void*, uint32_t, uint64_t, uint32_t>;
constexpr int kMouseLowLevel = 14, kHooks = 8, kTimers = 32;
constexpr uint32_t kErrBadProc = 1427, kErrGlobalOnly = 1429, kErrBadHook = 1404, kErrNoWindow = 1400;
constexpr uint32_t kShortestTimer = 10, kLongestTimer = 0x7fffffff;
// A hook that lets a movement through is not using the mouse: the touchpad and the
// triggers go back to the game, and the hook is not asked again for this long.
constexpr uint32_t kRestMs = 250;
enum : uint32_t { kMove = 0x200, kLeft = 0x201, kRight = 0x204, kTurn = 0x20A };

struct Hook { uint64_t order; HookProc proc; const Thread* owner; };
Hook g_hooks[kHooks];
uint64_t g_orders, g_telling;

struct MouseEvent { int32_t x, y; uint32_t data, flags, time; uint64_t extra; };
static_assert(sizeof(MouseEvent) == 32, "MSLLHOOKSTRUCT");

Hook* before(uint64_t order) {
    Hook* last = nullptr;
    for (Hook& h : g_hooks)
        if (h.order && h.order < order && (!last || h.order > last->order)) last = &h;
    return last;
}
int64_t call_before(uint64_t order, int code, uint64_t w, int64_t l) {
    const Hook* const h = before(order);
    if (!h) return 0;
    const uint64_t was = g_telling;
    g_telling = h->order;
    const HookProc proc = h->proc;
    const Inside in(guard_at(proc), VP_DOES_HOOK);
    const int64_t result = proc(code, w, l);
    g_telling = was;
    return result;
}
bool hooked() { return before(~0ull) != nullptr; }

void* SetWindowsHookExW(int what, HookProc proc, void*, uint32_t thread) {
    if (what != kMouseLowLevel) return set_error(kErrAccess), nullptr;
    if (!proc) return set_error(kErrBadProc), nullptr;
    if (thread) return set_error(kErrGlobalOnly), nullptr;
    for (Hook& h : g_hooks) {
        if (h.order) continue;
        h = {++g_orders, proc, thread_now()};
        window_listen_mouse();
        static int told;
        if (told < 4) told++, logf("[pe] mouse hook: installed, the touchpad drives it");
        return &h;
    }
    return set_error(kErrNoMemory), nullptr;
}
int UnhookWindowsHookEx(void* handle) {
    for (Hook& h : g_hooks)
        if (&h == handle && h.order) return h = {}, 1;
    return answer(false, kErrBadHook);
}
int64_t CallNextHookEx(void*, int code, uint64_t w, int64_t l) { return g_telling ? call_before(g_telling, code, w, l) : 0; }

float g_part[2];
uint32_t g_held, g_eaten;
bool g_rests;
uint32_t g_rests_from;

bool tell(uint32_t what, int x, int y, int wheel = 0) {
    MouseEvent e = {x, y, static_cast<uint32_t>(wheel) << 16, 0, clock_ms(), 0};
    return thread_enter(thread_game()) && call_before(~0ull, 0, what, reinterpret_cast<int64_t>(&e)) != 0;
}
int whole(float* part, float step) {
    *part += step;
    const int n = static_cast<int>(*part);
    *part -= static_cast<float>(n);
    return n;
}

struct Timer { bool used; const Thread* owner; void* window; uint64_t id; uint32_t every, due; TimerProc proc; };
Timer g_timers[kTimers];
uint64_t g_timer_id = 0x7000;

Timer* timer_of(void* window, uint64_t id) {
    for (Timer& t : g_timers)
        if (t.used && t.window == window && t.id == id && (window || t.owner == thread_now())) return &t;
    return nullptr;
}
bool due(const Timer& t) { return t.used && t.owner == thread_now() && static_cast<int32_t>(clock_ms() - t.due) >= 0; }

uint64_t SetTimer(void* window, uint64_t id, uint32_t ms, TimerProc proc) {
    if (window && !window_exists(window)) return set_error(kErrNoWindow), 0;
    Timer* t = timer_of(window, id);
    for (Timer& free : g_timers)
        if (!t && !free.used) t = &free;
    if (!t) return set_error(kErrNoMemory), 0;
    if (!window && !t->used) id = ++g_timer_id;
    const uint32_t every = ms < kShortestTimer ? kShortestTimer : ms > kLongestTimer ? kLongestTimer : ms;
    *t = {true, thread_now(), window, id, every, clock_ms() + every, proc};
    return id ? id : 1;
}
int KillTimer(void* window, uint64_t id) {
    Timer* const t = timer_of(window, id);
    if (t) *t = {};
    return answer(t != nullptr, kErrBadParameter);
}

const Row kRows[] = {
    VP_ROW(SetWindowsHookExW), VP_ROW_AS("SetWindowsHookExA", SetWindowsHookExW), VP_ROW(UnhookWindowsHookEx), VP_ROW(CallNextHookEx),
    VP_ROW(SetTimer), VP_ROW(KillTimer),
};
const Table kTable = table_of(kRows);

}

bool hook_wants_mouse() { return hooked() && (!g_rests || clock_ms() - g_rests_from >= kRestMs); }

bool hook_takes_mouse(const int32_t* at) { return hooked() && tell(kMove, at[0], at[1]); }

HostMouse hook_mouse(const HostMouse& m, const int32_t* at, float scale, bool alone) {
    const uint32_t held = (m.left ? 1u : 0) | (m.right ? 2u : 0);
    HostMouse left = m;
    if (hooked()) {
        const int dx = whole(&g_part[0], m.dx * scale), dy = whole(&g_part[1], m.dy * scale);
        int x = at[0] + dx, y = at[1] + dy;
        left.dx = static_cast<float>(dx) / scale, left.dy = static_cast<float>(dy) / scale;
        if (dx || dy || (alone && !m.off)) {
            const bool eaten = tell(kMove, x, y);
            if (eaten) x = at[0], y = at[1], left.dx = left.dy = 0;
            if (alone) g_rests = !eaten, g_rests_from = clock_ms();
            static bool told;
            if (eaten && !told) told = true, logf("[pe] mouse hook: a mod is taking the touchpad");
        }
        for (uint32_t i = 0; i < 2; i++) {
            const uint32_t bit = 1u << i, down = i ? kRight : kLeft;
            if (!((held ^ g_held) & bit)) continue;
            const bool eaten = tell(held & bit ? down : down + 1, x, y);
            if (held & bit) g_eaten = eaten ? g_eaten | bit : g_eaten & ~bit;
            static int told;
            if (eaten && held & bit && told < 4) told++, logf("[pe] mouse hook: a mod took a %s click", i ? "right" : "left");
        }
        if (m.wheel && tell(kTurn, x, y, m.wheel)) left.wheel = 0;
    } else {
        g_part[0] = g_part[1] = 0, g_rests = false;
    }
    g_held = held, g_eaten &= held;
    left.left = m.left && !(g_eaten & 1), left.right = m.right && !(g_eaten & 2);
    if (alone) left.touched = false, left.off = true;
    return left;
}

bool timer_waiting() {
    for (const Timer& t : g_timers)
        if (due(t)) return true;
    return false;
}
bool timer_take(void* window, uint32_t least, uint32_t most, bool remove, TimerMessage* out) {
    if ((least || most) && (kTimerMessage < least || kTimerMessage > most)) return false;
    Timer* first = nullptr;
    for (Timer& t : g_timers)
        if (due(t) && (!window || t.window == window) && (!first || static_cast<int32_t>(t.due - first->due) < 0)) first = &t;
    if (!first) return false;
    *out = {first->window, first->id, reinterpret_cast<int64_t>(first->proc)};
    if (remove) first->due = clock_ms() + first->every;
    return true;
}
bool timer_call(void* window, uint64_t id, int64_t proc) {
    const Timer* const t = proc ? timer_of(window, id) : nullptr;
    if (t && reinterpret_cast<int64_t>(t->proc) == proc) {
        const TimerProc call = t->proc;
        const Inside in(guard_at(call), VP_DOES_EVENT);
        call(window, kTimerMessage, id, clock_ms());
    }
    return proc != 0;
}
void timers_lose_window(const void* window) {
    for (Timer& t : g_timers)
        if (t.used && t.window == window) t = {};
}

void mouse_hooks_lost(const Thread* owner) {
    for (Hook& h : g_hooks)
        if (h.order && h.owner == owner) h = {};
    for (Timer& t : g_timers)
        if (t.used && t.owner == owner) t = {};
}
void mouse_hooks_forget(const Gone& g) {
    for (Hook& h : g_hooks)
        if (h.order && g.holds(reinterpret_cast<const void*>(h.proc))) h = {};
    for (Timer& t : g_timers)
        if (t.used && g.holds(reinterpret_cast<const void*>(t.proc))) t = {};
}
const Table* hook_table() { return &kTable; }

}
}
