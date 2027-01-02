#include "padgate.h"

#include <stddef.h>
#include <string.h>

#include "pad.h"

namespace vp {
namespace {

constexpr size_t kOffTriggerL2 = 8;
constexpr size_t kOffTriggerR2 = 9;
constexpr size_t kOffConnected = 0x4c;
constexpr uint32_t kScePanel = 1u << 20;
constexpr uint32_t kSceShare = 1;

constexpr int kBits = 16;
constexpr uint8_t kReads = 8;
constexpr int kMaxPads = 4;

struct Held {
    int handle;
    uint32_t buttons;
    bool used;
    bool let;
    uint8_t up;
};

PadRead g_real;
uint8_t g_left[kBits];
uint8_t g_push[kBits];
uint8_t g_whole;
Held g_held[kMaxPads];
uint32_t g_hidden;

uint32_t swap_low(uint32_t v) { return (v & 0xff) << 8 | (v >> 8 & 0xff); }
uint32_t game_of(uint32_t sce) { return swap_low(sce & ~kSceShare) | (sce & kScePanel ? kPadPanel : 0); }
uint32_t sce_of(uint32_t game) { return swap_low(game & ~kPadPanel) | (game & kPadPanel ? kScePanel : 0); }

uint32_t take_asked(uint8_t* counts) {
    uint32_t asked = 0;
    for (int i = 0; i < kBits; i++) {
        const uint8_t left = __atomic_load_n(&counts[i], __ATOMIC_RELAXED);
        if (left == 0) continue;
        asked |= 1u << i;
        __atomic_store_n(&counts[i], static_cast<uint8_t>(left - 1), __ATOMIC_RELAXED);
    }
    return asked;
}

Held* held_of(int handle) {
    for (Held& h : g_held)
        if (h.used && h.handle == handle) return &h;
    for (Held& h : g_held) {
        if (h.used) continue;
        h = Held{handle, 0, true, false, 0};
        return &h;
    }
    return nullptr;
}

// L1 + R1 + touchpad opens the menu of MVFG, which reads the controller through us. All three held are no PC key of ours : they go on
// in whatever order they came, until the touchpad is up at two reads in a row. Only what takes the whole pad (typing) keeps them.
bool menu_of_another(Held* h, uint32_t now, bool whole) {
    constexpr uint32_t kThree = kPadPanel | kPadL1 | kPadR1;
    if (whole) return h->let = false;
    if (now & kPadPanel) h->up = 0;
    else if (h->let && ++h->up >= 2) h->let = false;
    if ((now & kThree) == kThree) h->let = true, h->up = 0;
    return h->let;
}

void publish_hidden() {
    uint32_t all = 0;
    for (const Held& h : g_held) all |= h.buttons;
    __atomic_store_n(&g_hidden, all, __ATOMIC_RELEASE);
}

}

void padgate_install(PadRead real) { g_real = real; }

int padgate_read(int handle, void* data) {
    const int rc = g_real(handle, data);
    if (rc != 0 || !data) {
        for (Held& h : g_held)
            if (h.used && h.handle == handle) h.let = false;
        return rc;
    }
    uint8_t* raw = static_cast<uint8_t*>(data);
    Held* held = held_of(handle);
    if (!held) return rc;
    uint32_t hide = take_asked(g_left) | held->buttons;
    uint32_t push = take_asked(g_push);
    const uint8_t whole = __atomic_load_n(&g_whole, __ATOMIC_RELAXED);
    if (whole) __atomic_store_n(&g_whole, static_cast<uint8_t>(whole - 1), __ATOMIC_RELAXED);
    uint32_t sce;
    memcpy(&sce, raw, sizeof sce);
    if (!raw[kOffConnected]) held->let = false;
    else if (menu_of_another(held, game_of(sce), whole != 0)) {
        hide &= ~(kPadPanel | kPadL1 | kPadR1), push &= ~kPadPanel;
        for (int i = 0; i < kBits; i++)
            if (kPadPanel >> i & 1u) __atomic_store_n(&g_push[i], 0, __ATOMIC_RELAXED);
    }
    if (hide == 0 && push == 0 && held->buttons == 0) return rc;
    held->buttons = raw[kOffConnected] ? game_of(sce) & hide : 0;
    publish_hidden();
    sce &= ~sce_of(hide);
    if (raw[kOffConnected]) sce |= sce_of(push);
    memcpy(raw, &sce, sizeof sce);
    if (hide & kPadL2) raw[kOffTriggerL2] = 0;
    if (hide & kPadR2) raw[kOffTriggerR2] = 0;
    return rc;
}

void padgate_hide(uint32_t buttons) {
    if (buttons == ~0u) __atomic_store_n(&g_whole, kReads, __ATOMIC_RELAXED);
    for (int i = 0; i < kBits; i++)
        if (buttons >> i & 1u) __atomic_store_n(&g_left[i], kReads, __ATOMIC_RELAXED);
}

void padgate_press(uint32_t buttons) {
    for (int i = 0; i < kBits; i++)
        if (buttons >> i & 1u) __atomic_store_n(&g_push[i], kReads, __ATOMIC_RELAXED);
}

uint32_t padgate_hidden() { return __atomic_load_n(&g_hidden, __ATOMIC_ACQUIRE); }

void padgate_reset() {
    g_real = nullptr;
    memset(g_left, 0, sizeof g_left);
    memset(g_push, 0, sizeof g_push);
    memset(g_held, 0, sizeof g_held);
    g_whole = 0;
    g_hidden = 0;
}

}
