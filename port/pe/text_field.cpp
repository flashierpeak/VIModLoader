#include "text_field.h"

#include "field_watch.h"
#include "host_api.h"
#include "thread.h"
#include "win.h"
#include "win_gdi.h"

namespace vp {
namespace pe {
namespace {

struct Watched { const void* of; uint32_t used; FieldWatch watch; };
Watched g_threads[8], g_windows[32];
FieldWatch g_live;
void* g_window;

template <size_t N>
FieldWatch* watch_of(Watched (&all)[N], const void* of) {
    static uint32_t uses;
    Watched* oldest = all;
    for (Watched& w : all) {
        if (w.of == of) return w.used = ++uses, &w.watch;
        if (w.used < oldest->used) oldest = &w;
    }
    *oldest = {of, ++uses, {}};
    return &oldest->watch;
}
int send(uint32_t code, bool key) { return window_type(g_window, code, key); }
void ask(void* window, int erase, const char* how) {
    constexpr int kMostErased = 64;
    if (!host_ask_text(window ? &send : nullptr, erase < kMostErased ? erase : kMostErased)) return;
    g_window = window;
    static int told;
    if (told < 6) told++, logf("[pe] un mod espera texto (%s): se abre el teclado de la consola", how);
}

}

void field_text(const wchar_t* s, int n) {
    if (window_has_focus()) watch_of(g_threads, thread_now())->drew(caret_at_end(s, n));
}
void field_live_text(const char* s) {
    if (window_has_focus() || caret_at_end(s) < 0) return;
    const HostPress p = host_last_press();
    if (g_live.live(clock_ms(), {p.id, p.age})) ask(nullptr, 0, "un cursor en su texto");
}
void field_painted(void* painted, void* keys) {  // the window with the text is often not the one that takes the keys
    FieldWatch* const w = watch_of(g_windows, painted);
    w->take(watch_of(g_threads, thread_now()));
    if (!keys) return;
    const bool before = w->showing();
    const FieldPress press = input_last_press();
    const bool fresh = w->painted(clock_ms(), press);
    static int told;
    if (w->showing() && !before && told < 12) told++, logf("[pe] cursor en el texto de un mod, %u ms tras pulsar%s", press.age, fresh ? "" : ": no abre el teclado");
    if (fresh) ask(keys, w->erase(), "un cursor en su texto");
}
void field_gone(void* window) {
    for (Watched& w : g_windows)
        if (w.of == window) w = {};
}
void field_caret(void* window) {
    if (window_has_focus()) ask(window, 0, "un cursor de Windows");
}

}
}
