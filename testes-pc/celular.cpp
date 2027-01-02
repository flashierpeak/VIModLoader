// Testa a selecao segurada, o estado da tela e a bolinha, com host/core/phone.cpp de verdade.
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include "../host/core/phone.h"
#include "../host/core/phone_ids.h"
#include "../host/core/spawn.h"
#include "../host/core/watch.h"
#include "../host/core/events.h"
#include "../port/pe/etapa2_phone.h"
#include "../port/pe/etapa2.h"
using namespace vp;
static InnerWatcher g_peek; static std::vector<std::string> emitted; static uint32_t now_ms; static int playing = 1;
static uint64_t id; static std::vector<uint64_t> cells; static uint64_t ret[4]; static std::vector<uint64_t> called;
extern "C" void nativeInit(uint64_t i) { id = i; cells.clear(); }
extern "C" void nativePush64(uint64_t v) { cells.push_back(v); }
extern "C" uint64_t* nativeCall() {
    called.push_back(id); memset(ret, 0, sizeof ret); ret[0] = 3;
    if (id == 0xCC76678D9B79D22Dull) ret[0] = playing;
    if (id == 0x8EC3AB43B3C128B2ull) assert(cells.size() == 2 && (cells[1] + 8) % 16 == 0);
    return ret;
}

extern "C" uint64_t vp_invoke_aligned(uint64_t, void*) { return 0; }
namespace vp {
bool watch_add_inner(uint64_t n, InnerWatcher w) { if (n == kPeekMessage) g_peek = w; return true; }
bool event_emit(const char*, const char* j) { emitted.push_back(j); return true; }
bool script_hold(uint64_t, ScriptHold*) { return false; }
uint64_t script_held(const ScriptHold&) { return 0; }
void script_drop(ScriptHold*) {}
uint32_t host_ms() { return now_ms; }
namespace pe {
bool tick_thread() { return true; }
void logf(const char* f, ...) { va_list v; va_start(v, f); printf("  "); vprintf(f, v); puts(""); va_end(v); }
bool etapa2_on(const char*) { return true; }
static VISE_CALL int ex(uint64_t) { return 1; }
void* vicehook_row(const char* n) { return !strcmp(n, "nativeExists") ? (void*)&ex : nullptr; }
uint32_t vise_app_of_tile(uint32_t t) { return t == 777 ? 1 : 0; }
uint32_t vise_tile_of_app(uint32_t a) { return a == 1 ? 777 : 0; }
}
}
using namespace vp::pe;
struct Ev { uint32_t type, index, param; };
static void peek(Ev* e, bool there = true) {
    uint64_t a[2] = {kCellphone, (uint64_t)e}, r[4] = {there}; NativeCtx c{a, r, 2, 0}; g_peek(&c, 0);
}
int main() {
    static uint8_t mem[64]; PhoneGame g{}; g.young = (uint64_t)mem; phone_install(g, nullptr);
    ViseGameUi t{}; etapa2_phone_fill(&t);
    auto state = (VISE_CALL vise_status_t (*)(void*, uint32_t*))t.screen_state;
    auto overlay = (VISE_CALL vise_status_t (*)(void*, uint32_t, int32_t, const char*))t.overlay_set;
    auto watch = (VISE_CALL vise_status_t (*)(void*, uint32_t, int32_t))t.select_watch;
    auto poll = (VISE_CALL vise_status_t (*)(void*, uint32_t, uint32_t*))t.select_poll;
    auto dot = (VISE_CALL vise_status_t (*)(void*, uint32_t, int32_t))t.app_dot;
    const uint32_t kOpen = 0xE15DE0A1; uint32_t s[32] = {128}, n = 0;
    assert(state(0, s) == VISE_OK && s[1] == 0 && (int32_t)s[7] == -1);
    assert(overlay(0, 1, 1, "x") == VISE_ERR_UNAVAILABLE);
    assert(phone_app_add(777, 1, 2) && dot(0, 1, 1) == VISE_OK && dot(0, 2, 1) == VISE_ERR_NOT_FOUND && dot(0, 1, 5) == VISE_ERR_INVALID_ARG);
    Ev f{kItemFocused, 0, 777}; peek(&f);
    assert(f.type == kItemFocused);
    assert(state(0, s) == VISE_OK && s[1] == 1 && s[3] == 0 && s[4] == 1 && s[5] == 1 && s[6] == 777);
    // sem ninguem segurando: a selecao passa
    Ev e{kItemSelected, 0, kOpen}; peek(&e); phone_frame();
    assert(e.type == kItemSelected && emitted.size() == 1);
    // segurando: o jogo nao ve, o icone nao abre, cada toque conta uma vez
    assert(watch(0, kOpen, 1) == VISE_OK && watch(0, kOpen, 1) == VISE_OK);
    peek(&e); phone_frame(); assert(e.type == 0 && emitted.size() == 1);
    Ev again{kItemSelected, 0, kOpen}; again = {kItemSelected, 0, kOpen}; e = again; peek(&e);
    assert(poll(0, kOpen, &n) == VISE_OK && n == 1);
    peek(&e, false); e = again; peek(&e); assert(poll(0, kOpen, &n) == VISE_OK && n == 1);
    Ev other{kItemSelected, 0, 5}; peek(&other); phone_frame(); assert(other.type == kItemSelected && emitted.size() == 2);
    assert(watch(0, kOpen, 0) == VISE_OK); e = again; peek(&e); assert(e.type == 0);
    assert(watch(0, kOpen, 0) == VISE_OK && watch(0, kOpen, 0) == VISE_ERR_NOT_FOUND); e = again; peek(&e); assert(e.type == kItemSelected);
    // tela por cima
    assert(overlay(0, 1, 1, "Rydeme") == VISE_OK && state(0, s) == VISE_OK && s[3] == 1 && s[5] == 2 && s[14] == 1 && !strcmp((char*)&s[16], "Rydeme"));
    assert(overlay(0, 9, 0, 0) == VISE_ERR_NOT_FOUND && overlay(0, 1, 0, 0) == VISE_OK && overlay(0, 1, 0, 0) == VISE_OK);
    overlay(0, 1, 1, "Rydeme"); for (int i = 0; i < 40; i++) phone_frame();
    assert(state(0, s) == VISE_OK && s[1] == 0 && s[3] == 0);
    // som
    vise_native_ctx_v1 c{}; c.arg_count = 1, c.args[0] = 0x175D347A; assert(etapa2_phone_sound(&c) == VISE_OK && c.returns[0] == 1);
    now_ms = 100; called.clear(); etapa2_phone_frame(); assert(called.empty());
    now_ms = 500; etapa2_phone_frame(); assert(called.size() == 1);
    playing = 0; etapa2_phone_frame(); assert(called.size() == 5); etapa2_phone_frame(); assert(called.size() == 5);
    c.args[0] = 0xE078DA14; assert(etapa2_phone_sound(&c) == VISE_OK && c.returns[0] == 0);
    puts("ok");
}
