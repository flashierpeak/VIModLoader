#include "../../host/ui/second_pad.h"
#include "host_api.h"
#include "mod_input.h"
#include "pad_keep.h"
#include "page_tell.h"
#include "thread.h"
#include "vicehook.h"
#include "win.h"
#include "win_gdi.h"

extern "C" int getPadState(void* out);

namespace vp {
namespace pe {
namespace {

VP_MS int16_t GetAsyncKeyState(int vk) {
    if (vk == 0x10 || vk == 0xA0) return static_cast<int16_t>(window_shift() ? 0x8000 : 0);
    return static_cast<int16_t>(vk == 1 || vk == 2 ? window_mouse_button(vk) : mod_key(__builtin_return_address(0), static_cast<uint32_t>(vk)));
}
void* GetKeyboardLayout(uint32_t) { return reinterpret_cast<void*>(0x04090409ull); }
uint32_t MapVirtualKeyW(uint32_t code, uint32_t how) {
    constexpr uint32_t kToLetter = 2;
    const char c = how == kToLetter ? letter_of(code) : 0;
    return static_cast<uint8_t>(c >= 'a' && c <= 'z' ? c - 32 : c);
}
uint32_t MapVirtualKeyExW(uint32_t code, uint32_t how, void*) { return MapVirtualKeyW(code, how); }
uint32_t SendInput(uint32_t, void*, int) { return set_error(kErrAccess), 0; }

constexpr uint32_t kNotConnected = 1167;
struct Pad { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
struct PadState { uint32_t packet; Pad pad; };
int triggers(const Pad& p) {
    constexpr uint8_t kPressed = 30;
    return (p.lt > kPressed) | (p.rt > kPressed) << 1;
}
uint32_t g_changed_at;
bool g_unanswered;
bool second_there() { return second_pad_state(clock_ms(), nullptr); }
uint32_t second_state(PadState* out) {
    static_assert(sizeof(SecondPad) == sizeof(Pad), "la forma de XInput");
    static PadState last;
    SecondPad now{};
    if (!out || !second_pad_state(clock_ms(), &now)) return kNotConnected;
    if (memcmp(&now, &last.pad, sizeof now)) memcpy(&last.pad, &now, sizeof now), last.packet++;
    *out = last;
    return 0;
}
// Each mod sees its own buttons, so what is kept for its menu and its packet number are its own too.
struct Reader { const void* of; uint32_t used; PadKeep keep; PadState last; };
Reader* reader_of(const void* from) {
    static Reader all[32];
    static uint32_t uses;
    const Module* const m = module_at(from);
    const void* const of = m ? m->base : nullptr;
    Reader* oldest = all;
    for (Reader& r : all) {
        if (r.used && r.of == of) return r.used = ++uses, &r;
        if (r.used < oldest->used) oldest = &r;
    }
    *oldest = {of, ++uses, {}, {}};
    return oldest;
}
VP_MS uint32_t XInputGetState(uint32_t player, PadState* out) {
    static Pad pressed;
    if (player == 1) return second_state(out);
    if (player != 0 || !out) return kNotConnected;
    const void* const from = __builtin_return_address(0);
    Pad now{};
    getPadState(&now);
    if (now.buttons & ~pressed.buttons) input_note();
    else if (triggers(now) & ~triggers(pressed)) page_pressed(window_front());
    pressed = now;
    modkeys::pad_state(mod_asking(from), &now);
    Reader& r = *reader_of(from);
    static bool told;
    int16_t axes[4] = {now.lx, now.ly, now.rx, now.ry};
    r.keep.step(&now.buttons, axes, window_has_focus(), clock_ms());
    now.lx = axes[0], now.ly = axes[1], now.rx = axes[2], now.ry = axes[3];
    if (r.keep.keeping() && !told) told = true, logf("[pe] un menu se ha abierto con L3+R3: sigue abierto al soltarlos, hasta elegir");
    if (memcmp(&now, &r.last.pad, sizeof now)) r.last.pad = now, r.last.packet++;
    *out = r.last;
    if (window_has_focus()) input_hide_from_game();
    return 0;
}
uint32_t XInputSetState(uint32_t player, void*) { return player && !(player == 1 && second_there()) ? kNotConnected : 0; }
uint32_t XInputGetCapabilities(uint32_t player, uint32_t, uint8_t* out) {
    if (player != 0 && !(player == 1 && second_there())) return kNotConnected;
    memset(out, 0, 20);
    out[0] = 1, out[1] = 1;
    return 0;
}

int OpenClipboard(void*) { return answer(false, kErrAccess); }
int CloseClipboard() { return 1; }
int EmptyClipboard() { return 1; }
void* GetClipboardData(uint32_t) { return nullptr; }
void* SetClipboardData(uint32_t, void*) { return nullptr; }
uint32_t DragQueryFileW(void*, uint32_t, wchar_t*, uint32_t) { return 0; }

const Row kRows[] = {
    VP_ROW_MS("GetAsyncKeyState", GetAsyncKeyState), VP_ROW_MS("GetKeyState", GetAsyncKeyState), VP_ROW(SendInput), VP_ROW(GetKeyboardLayout), VP_ROW(MapVirtualKeyW), VP_ROW(MapVirtualKeyExW), VP_ROW_MS("XInputGetState", XInputGetState), VP_ROW(XInputSetState), VP_ROW(XInputGetCapabilities),
    VP_ROW(OpenClipboard), VP_ROW(CloseClipboard), VP_ROW(EmptyClipboard), VP_ROW(GetClipboardData), VP_ROW(SetClipboardData), VP_ROW(DragQueryFileW),
};
const Table kTable = table_of(kRows);

}

const Table* input_table() { return &kTable; }
void input_hide_from_game() { host_hide_pad(~0u); }
void input_note() { g_changed_at = clock_ms(), g_unanswered = true, page_pressed(window_front()); }
bool input_waiting() {
    constexpr uint32_t kMost = 1000;
    return g_unanswered && clock_ms() - g_changed_at < kMost;
}
void input_answered() { g_unanswered = false; }

}
}
