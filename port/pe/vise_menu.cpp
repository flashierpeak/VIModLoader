#include "vise_menu.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "abi.h"
#include "gone.h"
#include "vise_abi.h"
#include "win.h"

namespace vp {
namespace pe {
namespace {

using Handle = uint64_t;
using ActionFn = VISE_CALL void (*)(void*);
using IntFn = VISE_CALL void (*)(void*, int32_t);
using FloatFn = VISE_CALL void (*)(void*, float);

MenuPage* g_pages[kMenuPages];
MenuRow* g_rows[kMenuRows];
int g_page_count, g_row_count;
Handle g_last;
uint32_t g_version;
bool g_open;

bool plain(unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-' || c == '.'; }
bool clean_id(const char* from, char (&out)[kMenuId]) {
    size_t n = 0;
    for (; *from && n < kMenuId - 1; from++)
        if (plain(static_cast<unsigned char>(*from))) out[n++] = *from;
    return out[n] = '\0', n > 0;
}
bool clean(const char* from, char* out, size_t room) {
    size_t n = 0;
    for (; *from && n < room - 1; from++) {
        const unsigned char c = static_cast<unsigned char>(*from);
        if (c >= 0x20 && c != 0x7F && (n || c != ' ')) out[n++] = *from;
    }
    if (*from) while (n && (static_cast<unsigned char>(*from) & 0xC0) == 0x80) from--, n--;
    while (n && out[n - 1] == ' ') n--;
    return out[n] = '\0', n > 0;
}
double within(const MenuRow& r, double v) { return v < r.least ? r.least : v > r.most ? r.most : v; }

MenuPage** page_named(const char* id) {
    for (int i = 0; i < g_page_count; i++)
        if (!strcmp(g_pages[i]->id, id)) return &g_pages[i];
    return nullptr;
}
MenuRow* row_of(Handle h) {
    for (int i = 0; i < g_row_count; i++)
        if (g_rows[i]->handle == h) return g_rows[i];
    return nullptr;
}
template <class F> void drop_rows(const F& goes) {
    int kept = 0;
    for (int i = 0; i < g_row_count; i++) {
        if (goes(*g_rows[i])) free(g_rows[i]->options), free(g_rows[i]);
        else g_rows[kept++] = g_rows[i];
    }
    if (kept != g_row_count) g_version++;
    g_row_count = kept;
}
void drop_page(int at) {
    drop_rows([&](const MenuRow& r) { return !strcmp(r.page, g_pages[at]->id); });
    free(g_pages[at]);
    memmove(g_pages + at, g_pages + at + 1, static_cast<size_t>(--g_page_count - at) * sizeof g_pages[0]);
    g_version++;
}

VISE_CALL vise_status_t register_submenu(const char* id, const char* title, const char* about, Handle* out) {
    MenuPage made = {};
    if (out) *out = 0;
    if (!id || !title || !out || !clean_id(id, made.id) || !clean(title, made.title, sizeof made.title)) return VISE_ERR_INVALID_ARG;
    clean(about ? about : "", made.about, sizeof made.about);
    const Module* const m = module_at(__builtin_return_address(0));
    made.owner = m ? m->base : nullptr;
    MenuPage** at = page_named(made.id);
    if (at) drop_rows([&](const MenuRow& r) { return !strcmp(r.page, made.id); });
    else if (g_page_count < kMenuPages && (g_pages[g_page_count] = static_cast<MenuPage*>(malloc(sizeof made)))) at = &g_pages[g_page_count++];
    if (!at) return VISE_ERR_OUT_OF_MEMORY;
    *out = made.handle = ++g_last;
    **at = made;
    logf("[vise] %s: pagina %s en el menu", m ? m->name : "?", made.title);
    return g_version++, VISE_OK;
}
VISE_CALL vise_status_t unregister_submenu(Handle h) {
    if (!h) return VISE_ERR_INVALID_ARG;
    for (int i = 0; i < g_page_count; i++)
        if (g_pages[i]->handle == h) return drop_page(i), VISE_OK;
    return VISE_ERR_NOT_FOUND;
}

vise_status_t add(MenuRow& r, const char* page, const char* label, const char* about, const void* caller, Handle* out) {
    if (!out || !label || (page && *page && !clean_id(page, r.page)) || !clean(label, r.label, sizeof r.label)) return VISE_ERR_INVALID_ARG;
    if (r.page[0] && !page_named(r.page)) return VISE_ERR_NOT_FOUND;
    MenuRow* const made = g_row_count < kMenuRows ? static_cast<MenuRow*>(malloc(sizeof r)) : nullptr;
    if (!made) return VISE_ERR_OUT_OF_MEMORY;
    clean(about ? about : "", r.about, sizeof r.about);
    const Module* const m = module_at(caller);
    r.owner = m ? m->base : nullptr;
    *out = r.handle = ++g_last;
    *(g_rows[g_row_count++] = made) = r;
    return g_version++, VISE_OK;
}
vise_status_t add_value(MenuRow r, const char* page, const char* label, const char* about, const void* caller, Handle* out) {
    if (out) *out = 0;
    if (!r.fn || !isfinite(r.value) || !isfinite(r.least) || !isfinite(r.most) || !isfinite(r.step) || r.least > r.most || r.step <= 0) return VISE_ERR_INVALID_ARG;
    r.value = within(r, r.value);
    return add(r, page, label, about, caller, out);
}
template <class F> MenuRow row(MenuKind kind, F fn, void* user, double value = 0, double least = 0, double most = 1, double step = 1) {
    MenuRow r = {};
    r.kind = kind, r.fn = reinterpret_cast<void*>(fn), r.user = user, r.value = value, r.least = least, r.most = most, r.step = step;
    return r;
}
#define CALLER __builtin_return_address(0)

VISE_CALL vise_status_t register_action(const char* page, const char* label, const char* about, ActionFn fn, void* user, Handle* out) {
    return add_value(row(MenuKind::Action, fn, user), page, label, about, CALLER, out);
}
VISE_CALL vise_status_t register_toggle(const char* page, const char* label, const char* about, int32_t on, IntFn fn, void* user, Handle* out) {
    return add_value(row(MenuKind::Toggle, fn, user, on != 0), page, label, about, CALLER, out);
}
VISE_CALL vise_status_t register_int(const char* page, const char* label, const char* about, int32_t value, int32_t least, int32_t most, int32_t step, IntFn fn,
                                     void* user, Handle* out) {
    return add_value(row(MenuKind::Int, fn, user, value, least, most, step), page, label, about, CALLER, out);
}
VISE_CALL vise_status_t register_float(const char* page, const char* label, const char* about, float value, float least, float most, float step, FloatFn fn,
                                       void* user, Handle* out) {
    return add_value(row(MenuKind::Float, fn, user, value, least, most, step), page, label, about, CALLER, out);
}
VISE_CALL vise_status_t register_list(const char* page, const char* label, const char* about, const char* const* options, uint32_t count, int32_t chosen, IntFn fn,
                                      void* user, Handle* out) {
    if (out) *out = 0;
    if (!options || !count || count > kMenuOptions) return VISE_ERR_INVALID_ARG;
    char* const texts = static_cast<char*>(calloc(count, kMenuLabel));
    if (!texts) return VISE_ERR_OUT_OF_MEMORY;
    bool good = true;
    for (uint32_t i = 0; i < count; i++) good = good && options[i] && clean(options[i], texts + i * kMenuLabel, kMenuLabel);
    MenuRow r = row(MenuKind::List, fn, user, chosen, 0, count - 1);
    r.options = texts;
    const vise_status_t s = good ? add_value(r, page, label, about, CALLER, out) : VISE_ERR_INVALID_ARG;
    if (s != VISE_OK) free(texts);
    return s;
}
VISE_CALL vise_status_t register_header(const char* page, const char* label, Handle* out) {
    if (out) *out = 0;
    MenuRow r = row(MenuKind::Header, ActionFn{}, nullptr);
    return add(r, page, label, nullptr, CALLER, out);
}
VISE_CALL vise_status_t register_info(const char* page, const char* label, const char* text, Handle* out) {
    if (out) *out = 0;
    MenuRow r = row(MenuKind::Info, ActionFn{}, nullptr);
    return add(r, page, label, text, CALLER, out);
}
#undef CALLER

VISE_CALL vise_status_t unregister_item(Handle h) {
    if (!h) return VISE_ERR_INVALID_ARG;
    if (!row_of(h)) return VISE_ERR_NOT_FOUND;
    return drop_rows([&](const MenuRow& r) { return r.handle == h; }), VISE_OK;
}

vise_status_t set(Handle h, MenuKind kind, double value) {
    MenuRow* const r = row_of(h);
    if (!h || !isfinite(value)) return VISE_ERR_INVALID_ARG;
    if (!r || r->kind != kind) return VISE_ERR_NOT_FOUND;
    value = within(*r, value);
    if (!r->due && r->value != value) r->value = value, g_version++;
    return VISE_OK;
}
VISE_CALL vise_status_t set_toggle_state(Handle h, int32_t on) { return set(h, MenuKind::Toggle, on != 0); }
VISE_CALL vise_status_t set_int(Handle h, int32_t v) { return set(h, MenuKind::Int, v); }
VISE_CALL vise_status_t set_float(Handle h, float v) { return set(h, MenuKind::Float, v); }
VISE_CALL vise_status_t set_list_index(Handle h, int32_t v) { return set(h, MenuKind::List, v); }

vise_status_t set_text(MenuRow* r, char* text, size_t room, const char* to, bool may_be_empty) {
    char now[kMenuAbout];
    if (!r) return VISE_ERR_NOT_FOUND;
    if (!clean(to, now, room) && !may_be_empty) return VISE_ERR_INVALID_ARG;
    if (strcmp(text, now)) strcpy(text, now), g_version++;
    return VISE_OK;
}
VISE_CALL vise_status_t set_info_text(Handle h, const char* text) {
    MenuRow* const r = row_of(h);
    if (!h || !text) return VISE_ERR_INVALID_ARG;
    return r && r->kind == MenuKind::Info ? set_text(r, r->about, sizeof r->about, text, true) : VISE_ERR_NOT_FOUND;
}
VISE_CALL vise_status_t set_label(Handle h, const char* text) {
    MenuRow* const r = row_of(h);
    return h && text ? set_text(r, r ? r->label : nullptr, sizeof r->label, text, false) : VISE_ERR_INVALID_ARG;
}
VISE_CALL vise_status_t set_description(Handle h, const char* text) {
    MenuRow* const r = row_of(h);
    return h ? set_text(r, r ? r->about : nullptr, sizeof r->about, text ? text : "", true) : VISE_ERR_INVALID_ARG;
}
VISE_CALL vise_status_t set_visible(Handle h, int32_t visible) {
    MenuRow* const r = row_of(h);
    if (!h || !r) return h ? VISE_ERR_NOT_FOUND : VISE_ERR_INVALID_ARG;
    if (r->hidden != !visible) r->hidden = !visible, g_version++;
    return VISE_OK;
}

VISE_CALL int32_t is_menu_open() { return g_open; }
VISE_CALL vise_status_t run_row(const char* id) { return id && *id ? VISE_ERR_UNAVAILABLE : VISE_ERR_INVALID_ARG; }
VISE_CALL vise_status_t get_row_toggle_state(const char* id, int32_t*) { return id && *id ? VISE_ERR_UNAVAILABLE : VISE_ERR_INVALID_ARG; }

struct MenuExt {
    uint32_t size;
    uint16_t major, minor;
    decltype(&register_submenu) add_page;
    decltype(&unregister_submenu) drop_page;
    decltype(&register_action) add_action;
    decltype(&register_toggle) add_toggle;
    decltype(&unregister_item) drop_row;
    decltype(&set_toggle_state) put_toggle;
    decltype(&is_menu_open) open;
    decltype(&register_int) add_int;
    decltype(&register_float) add_float;
    decltype(&register_list) add_list;
    decltype(&register_header) add_header;
    decltype(&set_int) put_int;
    decltype(&set_float) put_float;
    decltype(&set_list_index) put_list;
    decltype(&register_info) add_info;
    decltype(&set_info_text) put_info;
    decltype(&set_label) put_label;
    decltype(&set_description) put_about;
    decltype(&set_visible) show;
    decltype(&run_row) run;
    decltype(&get_row_toggle_state) state;
};
static_assert(sizeof(MenuExt) == 8 + 21 * 8 && offsetof(MenuExt, open) == 0x38 && offsetof(MenuExt, add_info) == 0x78, "como en VISE, 1.3");
constexpr MenuExt kExt = {sizeof(MenuExt), 1, 3, &register_submenu, &unregister_submenu, &register_action, &register_toggle, &unregister_item, &set_toggle_state,
                          &is_menu_open, &register_int, &register_float, &register_list, &register_header, &set_int, &set_float, &set_list_index, &register_info,
                          &set_info_text, &set_label, &set_description, &set_visible, &run_row, &get_row_toggle_state};
VISE_CALL const MenuExt* get_ext() { return &kExt; }

#define ROW_MS(name, f) {name, reinterpret_cast<void*>(&f)}
const Row kTableRows[] = {
    ROW_MS("vise_menu_get_ext_v1", get_ext), ROW_MS("vise_menu_register_submenu", register_submenu), ROW_MS("vise_menu_unregister_submenu", unregister_submenu),
    ROW_MS("vise_menu_register_action", register_action), ROW_MS("vise_menu_register_toggle", register_toggle), ROW_MS("vise_menu_unregister_item", unregister_item),
    ROW_MS("vise_menu_set_toggle_state", set_toggle_state),
};
const Table kTable = table_of(kTableRows);

void tell(const MenuRow& r) {
    if (r.kind == MenuKind::Action) reinterpret_cast<ActionFn>(r.fn)(r.user);
    else if (r.kind == MenuKind::Float) reinterpret_cast<FloatFn>(r.fn)(r.user, static_cast<float>(r.value));
    else reinterpret_cast<IntFn>(r.fn)(r.user, static_cast<int32_t>(r.value));
}
MenuRow* next_due() {
    for (int i = 0; i < g_row_count; i++)
        if (g_rows[i]->due) return g_rows[i];
    return nullptr;
}

}

uint32_t menu_version() { return g_version; }
int menu_page_count() { return g_page_count; }
const MenuPage& menu_page(int i) { return *g_pages[i]; }
int menu_row_count() { return g_row_count; }
const MenuRow& menu_row(int i) { return *g_rows[i]; }
const char* menu_option(const MenuRow& r, int i) { return r.options && i >= 0 && i <= r.most ? r.options + static_cast<size_t>(i) * kMenuLabel : ""; }
int menu_decimals(const MenuRow& r) {
    constexpr int kMost = 6;
    int n = 0;
    for (double step = r.step; r.kind == MenuKind::Float && n < kMost; step *= 10, n++) {
        const double whole = round(step);
        if (whole >= 1 && fabs(step - whole) <= 0.001 * whole) break;
    }
    return n;
}
const char* menu_module(const void* owner) {
    const Module* const m = owner ? module_at(owner) : nullptr;
    return m ? m->name : "";
}

bool menu_put(Handle h, double value) {
    MenuRow* const r = row_of(h);
    if (!r || !r->fn || !isfinite(value)) return false;
    if (r->kind == MenuKind::Action) return r->due++, true;
    r->value = within(*r, r->kind == MenuKind::Float ? value : round(value));
    return r->due = 1, g_version++, true;
}
void menu_shown(bool open) { g_open = open; }

const Table* vise_menu_table() { return &kTable; }
void vise_menu_frame() {
    while (MenuRow* const r = next_due()) {
        r->due--;
        const MenuRow now = *r;
        tell(now);
    }
}
void vise_menu_forget(const Gone& g) {
    drop_rows([&](const MenuRow& r) { return g.holds(r.fn) || g.holds(r.owner); });
    for (int i = g_page_count; i-- > 0;)
        if (g.holds(g_pages[i]->owner)) drop_page(i);
}

}
}
