#include "typing.h"

#include <string.h>

#include "pad.h"

namespace vp {
namespace {

constexpr uint32_t kPacket = 0xE7, kCtrl = 0x11, kShift = 0x10;
constexpr uint32_t kChoose = kPadCross | kPadSquare | kPadTriangle;
constexpr int kOpens = 3;
constexpr int kAnswers = 3;
constexpr size_t kChunk = 12;
constexpr int kAskTurns = 30, kFieldTurns = 180;
constexpr uint32_t kBackspace = 0x08, kEnter = 0x0D, kEscape = 0x1B;

enum class Step : uint8_t { Idle, Opening, Asking, Open, Clearing, Sending, Field };
Keyboard g_keyboard;
Step g_step;
int g_wait;
bool g_answered;
bool g_wanted;
bool g_front, g_lately;
bool g_offered;
char g_piece[kChunk + 1];
size_t g_at;
uint32_t g_vk, g_with;
bool g_combo;
int g_ask;
TypeField g_field;
int g_erase;
bool g_done, g_closed;

size_t utf8_of(const uint16_t* text, size_t* at, char* out) {
    uint32_t c = text[*at];
    ++*at;
    if (c >= 0xD800 && c < 0xDC00 && text[*at] >= 0xDC00 && text[*at] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (text[(*at)++] - 0xDC00);
    if (c < 0x80) return out[0] = static_cast<char>(c), 1;
    const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    static constexpr uint8_t kLead[] = {0, 0xC0, 0xE0, 0xF0};
    out[0] = static_cast<char>(kLead[more] | c >> (6 * more));
    for (int i = 1; i <= more; i++) out[i] = static_cast<char>(0x80 | (c >> (6 * (more - i)) & 0x3F));
    return static_cast<size_t>(more) + 1;
}
void next_piece() {
    const uint16_t* const text = g_keyboard.text();
    size_t n = 0;
    while (text[g_at]) {
        char one[4];
        size_t at = g_at;
        const size_t bytes = utf8_of(text, &at, one);
        if (n + bytes > kChunk) break;
        memcpy(g_piece + n, one, bytes);
        n += bytes, g_at = at;
    }
    g_piece[n] = 0;
}
uint32_t key_of(uint16_t c, bool* shift) {
    *shift = c >= 'A' && c <= 'Z';
    if (*shift || (c >= '0' && c <= '9') || c == ' ') return c;
    if (c >= 'a' && c <= 'z') return c - 32u;
    struct Sign { char c; uint8_t vk; bool shift; };
    static constexpr Sign kSigns[] = {{'-', 0xBD, false}, {'_', 0xBD, true}, {'.', 0xBE, false}, {',', 0xBC, false}};
    for (const Sign& s : kSigns)
        if (c == static_cast<uint16_t>(s.c)) return *shift = s.shift, s.vk;
    return 0;
}
void press(TypeKey key, uint32_t vk, uint32_t with) {
    g_vk = vk, g_with = with;
    if (with) key(with, false);
    key(vk, false);
}
void release(TypeKey key) {
    if (g_vk) key(g_vk, true);
    if (g_with) key(g_with, true);
    g_vk = g_with = 0;
}
bool send_next(TypeKey key) {
    if (g_vk) return release(key), true;
    const uint16_t* const text = g_keyboard.text();
    if (g_answered) {
        next_piece();
        if (g_piece[0]) press(key, kPacket, 0);
        return g_piece[0] != 0;
    }
    while (text[g_at]) {
        bool shift;
        const uint32_t vk = key_of(text[g_at++], &shift);
        if (vk) return press(key, vk, shift ? kShift : 0), true;
    }
    return false;
}
bool fill_field() {
    const uint16_t* const text = g_keyboard.text();
    for (;;) {
        const bool erasing = g_done && g_erase > 0, writing = g_done && !erasing && text[g_at];
        if (!erasing && !writing && g_closed) return false;
        const uint32_t code = erasing ? kBackspace : writing ? text[g_at] : g_done ? kEnter : kEscape;
        const int took = g_field(code, !writing);
        if (took == kFieldGone) return false;
        if (took == kFieldBusy) return g_wait-- > 0;
        g_wait = kFieldTurns;
        erasing ? static_cast<void>(g_erase--) : writing ? static_cast<void>(g_at++) : static_cast<void>(g_closed = true);
    }
}
void open_keyboard() {
    g_offered = true;
    const bool open = g_keyboard.open();
    __atomic_store_n(&g_front, open, __ATOMIC_RELEASE);
    if (open) __atomic_store_n(&g_lately, true, __ATOMIC_RELEASE);
    g_step = open ? Step::Open : Step::Idle;
}

}

void typing_combo(uint32_t vk, TypeKey key) {
    if (g_combo) g_combo = false, release(key);
    if (vk && g_step == Step::Idle && !g_vk) g_combo = true, press(key, vk, kCtrl);
}
void typing_set(const Keyboard& keyboard) { g_keyboard = keyboard; }

bool typing_ask(TypeField field, int erase) {
    if (!g_keyboard.open || g_step != Step::Idle || __atomic_load_n(&g_ask, __ATOMIC_ACQUIRE)) return false;
    g_field = field, g_erase = erase;
    __atomic_store_n(&g_ask, kAskTurns, __ATOMIC_RELEASE);
    return true;
}

bool typing_frame(const TypingInput& in, TypeKey key) {
    if (!g_keyboard.open || !key) return false;
    switch (g_step) {
        case Step::Idle:
            if (const int left = __atomic_load_n(&g_ask, __ATOMIC_ACQUIRE)) {
                if (g_field) {
                    open_keyboard(), g_offered = false;
                    __atomic_store_n(&g_ask, 0, __ATOMIC_RELEASE);
                    if (g_step != Step::Open) g_field = nullptr;
                    return g_step == Step::Open;
                }
                __atomic_store_n(&g_ask, in.listens ? 0 : left - 1, __ATOMIC_RELEASE);
                if (in.listens) return g_wanted = true, g_step = Step::Opening, g_wait = 0, false;
            }
            g_wanted = in.held_panel && in.listens;
            if (g_wanted || (in.listens && (in.fresh & kChoose))) g_step = Step::Opening, g_wait = g_wanted ? 0 : kOpens;
            return false;
        case Step::Opening:
            if (g_wait-- > 0) return false;
            g_answered = false, g_piece[0] = 0;
            g_step = Step::Asking, g_wait = kAnswers;
            press(key, kPacket, 0);
            return false;
        case Step::Asking:
            release(key);
            if (!g_answered && g_wait-- > 0) return false;
            g_step = Step::Idle;
            if (!g_answered) g_offered = false;
            if (g_wanted || (g_answered && !g_offered)) open_keyboard();
            return g_step == Step::Open;
        case Step::Open: {
            const Typed now = g_keyboard.poll();
            if (now == Typed::Running) return true;
            __atomic_store_n(&g_front, false, __ATOMIC_RELEASE);
            g_at = 0;
            if (g_field) return g_done = now == Typed::Done, g_closed = false, g_wait = kFieldTurns, g_step = Step::Field, true;
            g_step = now == Typed::Done && g_keyboard.text()[0] ? (g_answered ? Step::Clearing : Step::Sending) : Step::Idle;
            return true;
        }
        case Step::Field:
            if (fill_field()) return true;
            g_field = nullptr, g_step = Step::Idle;
            return false;
        case Step::Clearing:
            if (!g_vk) return press(key, 'A', kCtrl), true;
            release(key);
            g_step = Step::Sending;
            return true;
        case Step::Sending:
            if (send_next(key)) return true;
            g_step = Step::Idle, g_offered = false;
            return false;
    }
    return false;
}

int typing_text(uint32_t vk, char* out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (vk != kPacket) return 0;
    g_answered = true;
    const size_t n = strlen(g_piece);
    if (n >= static_cast<size_t>(cap)) return 0;
    memcpy(out, g_piece, n + 1);
    return static_cast<int>(n);
}

bool typing_lately() {  // open now, or at some moment since the last time this was asked
    return __atomic_exchange_n(&g_lately, typing_open(), __ATOMIC_ACQ_REL) || typing_open();
}
bool typing_open() { return __atomic_load_n(&g_front, __ATOMIC_ACQUIRE); }
bool typing_down(uint32_t vk) { return vk && (vk == g_vk || vk == g_with) && (vk != kPacket || g_piece[0]); }

void typing_reset() {
    g_keyboard = {};
    g_step = Step::Idle;
    __atomic_store_n(&g_front, false, __ATOMIC_RELEASE);
    g_wait = 0, g_at = 0, g_vk = g_with = 0;
    g_answered = g_wanted = g_offered = g_combo = false;
    g_field = nullptr, g_erase = g_ask = 0;
    g_piece[0] = 0;
}

}
