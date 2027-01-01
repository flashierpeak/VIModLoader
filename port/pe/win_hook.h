#pragma once
#include <stdint.h>

#include "host_api.h"

namespace vp {
namespace pe {

struct Thread;
struct Table;
struct Gone;

enum : uint32_t { kTimerMessage = 0x113 };

// Low level mouse hooks (WH_MOUSE_LL), fed by the touchpad.
bool hook_wants_mouse();
// Tells the hooks what the mouse did and returns what they let through. `at` is the
// cursor before the movement. `alone`: no window of a mod is using the mouse.
HostMouse hook_mouse(const HostMouse& m, const int32_t* at, float scale, bool alone);

// Whether a hook would swallow the mouse now, which is how a mod's panel looks from here.
bool hook_takes_mouse(const int32_t* at);

// WM_TIMER for the thread that is running.
struct TimerMessage { void* window; uint64_t id; int64_t proc; };
bool timer_waiting();
bool timer_take(void* window, uint32_t least, uint32_t most, bool remove, TimerMessage* out);
bool timer_call(void* window, uint64_t id, int64_t proc);
void timers_lose_window(const void* window);

void mouse_hooks_lost(const Thread* t);
void mouse_hooks_forget(const Gone& g);
const Table* hook_table();

// In win_window.cpp.
bool window_exists(void* h);
void window_listen_mouse();

}
}
