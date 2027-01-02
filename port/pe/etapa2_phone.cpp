// Pecas do celular: screen_state, overlay_set, select_watch, select_poll, app_dot e o som.
// Contratos e valores de VISE 1.2.2 (MIT): core/include/vise/game_ui.hpp e core/src/game_ui.cpp.
#include <string.h>

#include "../../host/core/phone.h"
#include "etapa2.h"
#include "etapa2_phone.h"
#include "host_api.h"
#include "pc_call.h"
#include "vicehook.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

enum Focus : uint32_t { kNone, kViseApp, kOverlay, kStockApp };
struct ScreenState {
    uint32_t size, home_active, home_fill_active, overlay_busy, app, app_kind, tile;
    int32_t slot;
    uint64_t fills, clears, changes;
    uint32_t token, reserved;
    char label[64];
};
static_assert(sizeof(ScreenState) == 128 && offsetof(ScreenState, fills) == 32 && offsetof(ScreenState, token) == 56, "vise_gameui_phone_state_v1");

uint32_t g_token;
char g_label[64];
uint64_t g_fills, g_clears, g_changes;
bool g_open, g_used;  // g_used: algum mod ja perguntou pela tela
uint32_t g_tile;

int g_noted;
constexpr int kMostNoted = 120;
void screen_note(const char* what) {
    if (g_noted < kMostNoted) g_noted++, logf("[etapa2] tela de mod %s (%s), aos %u ms", what, g_label, host_ms());
}
void clear_overlay() { g_token = 0, memset(g_label, 0, sizeof g_label); }
void follow() {
    const bool open = phone_open();
    const uint32_t tile = open ? phone_focused() : 0;
    if (open != g_open && g_token) screen_note("largada: o celular fechou");
    if (open != g_open) (open ? g_fills : g_clears)++, g_changes++, clear_overlay();
    else if (tile != g_tile) g_changes++;
    g_open = open, g_tile = tile;
}

VISE_CALL vise_status_t screen_state(void*, ScreenState* out) {
    if (!out || out->size < sizeof *out) return VISE_ERR_INVALID_ARG;
    g_used = true, follow();
    ScreenState s = {};
    s.size = sizeof s, s.slot = -1, s.home_active = g_open, s.fills = g_fills, s.clears = g_clears, s.changes = g_changes;
    if (g_open) {
        const uint32_t ours = vise_app_of_tile(g_tile);
        s.tile = g_tile;
        if (g_token) s.overlay_busy = 1, s.app_kind = kOverlay, s.app = s.token = g_token, memcpy(s.label, g_label, sizeof s.label);
        else if (g_tile) s.app_kind = ours ? kViseApp : kStockApp, s.app = ours ? ours : g_tile;
    }
    return *out = s, VISE_OK;
}
VISE_CALL vise_status_t overlay_set(void*, uint32_t token, int32_t on, const char* label) {
    g_used = true, follow();
    if (on) {
        size_t n = 0;
        while (label && n < sizeof g_label && label[n]) n++;
        if (!token || n >= sizeof g_label) return VISE_ERR_INVALID_ARG;
        for (size_t i = 0; i < n; i++)
            if (static_cast<uint8_t>(label[i]) < 0x20 || label[i] == 0x7F) return VISE_ERR_INVALID_ARG;
        if (!g_open) return VISE_ERR_UNAVAILABLE;
        char next[sizeof g_label] = {};
        if (n) memcpy(next, label, n);
        if (g_token == token && !memcmp(next, g_label, sizeof next)) return VISE_OK;
        g_token = token, memcpy(g_label, next, sizeof next), g_changes++;
        screen_note("aberta");
        return VISE_OK;
    }
    if (!g_token) return VISE_OK;
    if (token && token != g_token) return VISE_ERR_NOT_FOUND;
    screen_note("fechada pelo mod");
    return clear_overlay(), g_changes++, VISE_OK;
}

VISE_CALL vise_status_t select_watch(void*, uint32_t param, int32_t on) {
    if (!param) return VISE_ERR_INVALID_ARG;
    static bool said;
    if (!said) said = true, logf("[etapa2] celular: um mod pediu para segurar a selecao %08x", param);
    if (on) return phone_select_hold(param) ? VISE_OK : VISE_ERR_OUT_OF_MEMORY;
    return phone_select_let_go(param) ? VISE_OK : VISE_ERR_NOT_FOUND;
}
VISE_CALL vise_status_t select_poll(void*, uint32_t param, uint32_t* out) {
    if (out) *out = 0;
    if (!param || !out) return VISE_ERR_INVALID_ARG;
    return phone_select_count(param, out) ? VISE_OK : VISE_ERR_NOT_FOUND;
}
VISE_CALL vise_status_t app_dot(void*, uint32_t app, int32_t on) {
    if (!app || (on != 0 && on != 1)) return VISE_ERR_INVALID_ARG;
    return phone_app_badge(vise_tile_of_app(app), on != 0) ? VISE_OK : VISE_ERR_NOT_FOUND;
}

constexpr uint64_t kBankCreate = 0x75974C32670BA685ull, kBankExists = 0xD98399CEB2DD4D4Bull, kBankCleanup = 0x8CEF1452C8BFAFA2ull, kSoundCreate = 0xEA8BDD2E7DA931BAull,
                   kSoundPrepare = 0x7D02B81E75B54F63ull, kSoundPlay = 0x8EC3AB43B3C128B2ull, kSoundPlaying = 0xCC76678D9B79D22Dull, kSoundStop = 0x39C7B1995522E6E6ull,
                   kSoundCleanup = 0x06400395719392FDull;
constexpr uint32_t kPhoneBank = 0x028C8633, kNotice = 0x175D347A, kHangUp = 0xC45824E7;
int32_t g_bank = -1, g_sound = -1;
uint32_t g_started;

int32_t number_of(PcAnswer a) { return static_cast<int32_t>(static_cast<uint32_t>(a.a)); }
void sound_end() {
    if (g_sound >= 0) pc_call(kSoundStop, static_cast<uint32_t>(g_sound), 0), pc_call(kSoundCleanup, static_cast<uint32_t>(g_sound));
    if (g_bank >= 0) pc_call(kBankCleanup, static_cast<uint32_t>(g_bank));
    g_bank = g_sound = -1;
}
bool sound_start(uint32_t cue) {
    static const auto exists = vicehook_fn<int, uint64_t>("nativeExists");
    for (const uint64_t id : {kBankCreate, kBankExists, kBankCleanup, kSoundCreate, kSoundPrepare, kSoundPlay, kSoundPlaying, kSoundStop, kSoundCleanup})
        if (!exists || !exists(id)) return false;
    sound_end();
    g_bank = number_of(pc_call(kBankCreate, kPhoneBank, 0));
    if (g_bank < 0) return false;
    if (!(pc_call(kBankExists, static_cast<uint32_t>(g_bank), cue).a & 0xFF)) return false;
    // O jogo le esta estrutura a partir do segundo valor, alinhada (como no VISE).
    alignas(16) uint64_t options[12] = {};
    const uint64_t about = reinterpret_cast<uint64_t>(options + 1);
    g_sound = number_of(pc_call(kSoundCreate, static_cast<uint32_t>(g_bank), cue, about));
    if (g_sound < 0) return false;
    pc_call(kSoundPrepare, static_cast<uint32_t>(g_sound));
    pc_call(kSoundPlay, static_cast<uint32_t>(g_sound), about);
    g_started = host_ms();
    return true;
}

}

void etapa2_note_buttons(uint32_t pressed) {
    static const struct { uint32_t bit; const char* name; } kNames[] = {{1, "cima"}, {2, "baixo"}, {4, "esquerda"}, {8, "direita"}, {0x1000, "X"}, {0x2000, "circulo"}, {0x4000, "quadrado"}, {0x8000, "triangulo"}};
    if (!g_token || g_noted >= kMostNoted) return;
    for (const auto& b : kNames)
        if (pressed & b.bit) g_noted++, logf("[etapa2] toque: %s, aos %u ms", b.name, host_ms());
}

vise_status_t etapa2_phone_sound(vise_native_ctx_v1* c) {
    if (c->arg_count != 1) return VISE_ERR_INVALID_ARG;
    if (!tick_thread()) return VISE_ERR_UNAVAILABLE;
    const uint32_t cue = static_cast<uint32_t>(c->args[0]);
    static bool said;
    if (!said) logf("[etapa2] celular: tocando o som %08x", cue);
    const bool ok = (cue == kNotice || cue == kHangUp) && sound_start(cue);
    if (!ok) sound_end();
    if (!said) said = true, logf("[etapa2] celular: som %s", ok ? "pedido ao jogo" : "nao disponivel");
    return c->returns[0] = ok, c->return_count = 1, VISE_OK;
}

void etapa2_phone_frame() {
    constexpr uint32_t kLeast = 250, kMost = 10000;
    if (g_used) follow();
    static uint32_t told;
    if (const uint32_t held = phone_select_taken(); held != told) {
        told = held;
        if (g_noted < kMostNoted) g_noted++, logf("[etapa2] celular: selecao do jogo segurada (%u ate agora)", held);
    }
    if (g_sound < 0) return;
    const uint32_t age = host_ms() - g_started;
    if (age > kMost || (age > kLeast && !(pc_call(kSoundPlaying, static_cast<uint32_t>(g_sound)).a & 0xFF))) sound_end();
}

void etapa2_phone_fill(ViseGameUi* t) {
    if (etapa2_on("celular_tela"))
        t->screen_state = reinterpret_cast<void*>(&screen_state), t->overlay_set = reinterpret_cast<void*>(&overlay_set);
    if (etapa2_on("celular_selecao"))
        t->select_watch = reinterpret_cast<void*>(&select_watch), t->select_poll = reinterpret_cast<void*>(&select_poll);
    if (etapa2_on("celular_bolinha")) t->app_dot = reinterpret_cast<void*>(&app_dot);
}

}
}
