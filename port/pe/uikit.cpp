#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../host/ui/decor.h"
#include "../../host/ui/images.h"
#include "../../host/ui/mask.h"
#include "../../host/ui/screen.h"
#include "vfs.h"
#include "vicehook.h"

extern "C" {
void drawRect(float x, float y, float w, float h, uint32_t rgba);
void drawText(const char* s, float x, float y, float size, uint32_t rgba, int align);
void drawPoly(const float* xy, int n, uint32_t rgba);
void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba);
int createTexture(const char* path);
void drawImage(int id, float x, float y, float w, float h, float opacity);
void blockGameInput(uint32_t what);
int getPadState(void* out);
}

namespace vp {
namespace pe {
namespace {

uint32_t uiVersion() { return 0x010104u; }
const char* uiVersionString() { return "1.1.4"; }
void noop() {}
void noop_int(int) {}

void uiDrawRect(float x, float y, float w, float h, uint32_t rgba) {
    if (sane_coords(x, y, w, h) && w > 0.f && h > 0.f) ::drawRect(x, y, w, h, rgba);
}
void uiDrawText(const char* utf8, float x, float y, float size, uint32_t rgba, int align) {
    if (utf8 && *utf8 && sane_coords(x, y, size) && size > 0.f) ::drawText(utf8, x, y, size, rgba, align);
}
void uiDrawRoundRect(float x, float y, float w, float h, float radius, uint32_t rgba) {
    if (sane_coords(x, y, w, h, radius) && w > 0.f && h > 0.f)
        ui::decor_gradient(x, y, w, h, rgba, rgba, false, radius, 0.f);
}
void uiDrawRoundRectOutline(float x, float y, float w, float h, float radius, float thickness, uint32_t rgba) {
    if (sane_coords(x, y, w, h, radius, thickness) && w > 0.f && h > 0.f)
        ui::decor_gradient(x, y, w, h, rgba, rgba, false, radius, thickness > 0.f ? thickness : 0.001f);
}
void uiDrawGradient(float x, float y, float w, float h, float radius, uint32_t from, uint32_t to, float angle_deg) {
    if (!sane_coords(x, y, w, h, radius, angle_deg) || w <= 0.f || h <= 0.f) return;
    float a = fmodf(angle_deg, 360.f);
    if (a < 0.f) a += 360.f;
    const bool across = (a < 45.f || a >= 315.f || (a >= 135.f && a < 225.f));
    if (a >= 135.f && a < 315.f) {
        const uint32_t tmp = from;
        from = to, to = tmp;
    }
    ui::decor_gradient(x, y, w, h, from, to, across, radius, 0.f);
}
void uiDrawCircle(float cx, float cy, float radius, float thickness, uint32_t rgba) {
    if (!sane_coords(cx, cy, radius, thickness) || radius <= 0.f) return;
    const ui::ScreenSize s = ui::screen_size();
    const float aspect = s.w && s.h ? static_cast<float>(s.h) / static_cast<float>(s.w) : 9.f / 16.f;
    const float rx = radius * aspect;
    ui::decor_gradient(cx - rx, cy - radius, rx * 2.f, radius * 2.f, rgba, rgba, false, radius, thickness < 0.f ? 0.f : thickness);
}
void uiDrawLine(float x1, float y1, float x2, float y2, float thickness, uint32_t rgba) {
    if (sane_coords(x1, y1, x2, y2, thickness)) ::drawLine(x1, y1, x2, y2, thickness, rgba);
}
void uiDrawPolygon(const float* xy, int points, uint32_t rgba) {
    if (!xy || points < 3 || points > 4096) return;
    for (int i = 0; i < points; i++)
        if (!sane_coords(xy[i * 2], xy[i * 2 + 1])) return;
    ::drawPoly(xy, points, rgba);
}
void uiDrawShadow(float x, float y, float w, float h, float radius, float blur, uint32_t rgba) {
    if (!sane_coords(x, y, w, h, radius, blur) || w <= 0.f || h <= 0.f || !(rgba & 0xffu)) return;
    const float b = blur > 0.f ? blur : 0.f, r = radius > 0.f ? radius : 0.f;
    if (b == 0.f) return ui::decor_gradient(x, y, w, h, rgba, rgba, false, r, 0.f);
    static constexpr float kSpread[3] = {0.45f, 0.25f, 0.10f};
    static constexpr uint32_t kDiv[3] = {6, 4, 3};
    for (int i = 0; i < 3; i++) {
        const float p = b * kSpread[i];
        const uint32_t c = (rgba & ~0xffu) | ((rgba & 0xffu) / kDiv[i]);
        if (c & 0xffu) ui::decor_gradient(x - p, y - p, w + p * 2.f, h + p * 2.f, c, c, false, r + p, 0.f);
    }
}
void draw_styled_text(const char* utf8, float x, float y, float size, uint32_t fill, int align, float tracking, float outline, uint32_t outline_rgba) {
    ui::TextStyle s = {};
    s.size = sizeof s;
    s.text_size = size;
    s.rgba = fill;
    s.tracking = tracking;
    s.outline = outline;
    s.outline_rgba = outline_rgba;
    s.align = align;
    s.fit = ui::kFitLine;
    ui::text_drawn(utf8, x, y, 0.f, 0.f, s);
}
void uiDrawTextEx(const char* utf8, float x, float y, float size, uint32_t rgba, int align, const char*, int, int, float tracking) {
    if (!utf8 || !*utf8 || !sane_coords(x, y, size, tracking) || size <= 0.f) return;
    if (tracking == 0.f) return ::drawText(utf8, x, y, size, rgba, align);
    draw_styled_text(utf8, x, y, size, rgba, align, tracking, 0.f, 0);
}
void uiDrawTextOutline(const char* utf8, float x, float y, float size, float outline, uint32_t outline_rgba, uint32_t fill, int align, const char*, int, int, int) {
    if (!utf8 || !*utf8 || !sane_coords(x, y, size, outline) || size <= 0.f) return;
    draw_styled_text(utf8, x, y, size, fill, align, 0.f, outline > 0.f ? outline : 0.f, outline_rgba);
}
void uiPushTransform(float, float, float, float) {}
void uiPushClip(float x, float y, float w, float h, float) { ui::clip_begin(x, y, w, h); }

int uiCreateTexture(const char* utf8_path) {
    if (!utf8_path || !*utf8_path) return -1;
    while (utf8_path[0] == '.' && (utf8_path[1] == '/' || utf8_path[1] == '\\')) utf8_path += 2;
    if (!*utf8_path) return -1;
    wchar_t wide[kPathMax];
    char local[kPathMax];
    const auto to_local = [&](const char* src) {
        const int wlen = MultiByteToWideChar(CP_UTF8, 0, src, -1, wide, static_cast<int>(kPathMax));
        return wlen > 0 && local_path(wide, local, sizeof local);
    };
    const bool absolute = utf8_path[0] == '/' || utf8_path[0] == '\\' || (utf8_path[0] && utf8_path[1] == ':');
    const bool has_mods = !strncasecmp(utf8_path, "mods/", 5) || !strncasecmp(utf8_path, "mods\\", 5);
    if (!absolute && !has_mods) {
        VfsStat st;
        if (to_local(utf8_path) && vfs_stat(local, &st)) return ::createTexture(local);
        char prefixed[kPathMax];
        const int n = snprintf(prefixed, sizeof prefixed, "mods\\%s", utf8_path);
        if (n <= 0 || static_cast<size_t>(n) >= sizeof prefixed || !to_local(prefixed)) return -1;
        return ::createTexture(local);
    }
    return to_local(utf8_path) ? ::createTexture(local) : -1;
}
void uiDrawImage(int texture, float x, float y, float w, float h, float opacity) {
    if (texture < 0 || !sane_coords(x, y, w, h, opacity) || w <= 0.f) return;
    if (h <= 0.f) {
        uint16_t iw = 0, ih = 0;
        const ui::ScreenSize s = ui::screen_size();
        const float aspect = s.w && s.h ? static_cast<float>(s.w) / static_cast<float>(s.h) : 16.f / 9.f;
        h = ui::image_size(texture, &iw, &ih) && iw > 0 && ih > 0 ? w * aspect * (static_cast<float>(ih) / static_cast<float>(iw)) : w * aspect;
    }
    ::drawImage(texture, x, y, w, h, opacity);
}
void uiDrawImageEx(int texture, float x, float y, float w, float h, float opacity, float) {
    uiDrawImage(texture, x, y, w, h, opacity);
}

float uiMeasureText(const char* utf8, float size, const char*, int, int) {
    return utf8 && *utf8 && sane_coords(size) && size > 0.f ? host_text_width(utf8, size) : 0.f;
}
int uiLoadFont(const char*) { return 1; }

void uiGetOverlaySize(int* width, int* height) {
    const ui::ScreenSize s = ui::screen_size();
    if (width) *width = static_cast<int>(s.w ? s.w : 1920);
    if (height) *height = static_cast<int>(s.h ? s.h : 1080);
}

int uiKeyDown(int vk) { return vk > 0 && vk < 256 && (host_key(static_cast<uint32_t>(vk)) & 0x8000) ? 1 : 0; }
void uiBlockGamePad(uint32_t buttons) { if (buttons) ::blockGameInput(2); }
VP_MS int uiGetPadState(void* out) {
    constexpr size_t kPadBytes = 12;
    if (!out) return 0;
    if (tick_thread() && input_withheld(__builtin_return_address(0))) return memset(out, 0, kPadBytes), 1;
    return ::getPadState(out);
}
int uiGetPadKind() { return 2; }

constexpr int kMenus = 16;
enum : uint32_t { kMenuExclusive = 1u, kMenuMutex = 2u };
struct Menu {
    int id;
    uint32_t flags;
    bool open;
    char name[64];
    char notice[128];
};
Menu g_menus[kMenus];
int g_stack[kMenus];
int g_menu_count, g_stack_count;

Menu* menu_by_id(int id) { return id > 0 && id <= g_menu_count ? &g_menus[id - 1] : nullptr; }
void stack_remove(int id) {
    for (int i = 0; i < g_stack_count; i++) {
        if (g_stack[i] != id) continue;
        const int tail = --g_stack_count - i;
        if (tail > 0) memmove(&g_stack[i], &g_stack[i + 1], static_cast<size_t>(tail) * sizeof g_stack[0]);
        return;
    }
}
int uiMenuRegister(const char* name, uint32_t flags) {
    if (!name || !*name) return 0;
    char key[sizeof g_menus[0].name];
    snprintf(key, sizeof key, "%s", name);
    for (int i = 0; i < g_menu_count; i++)
        if (!strcmp(g_menus[i].name, key)) return g_menus[i].flags = flags, g_menus[i].id;
    if (g_menu_count == kMenus) return 0;
    Menu& m = g_menus[g_menu_count++];
    memset(&m, 0, sizeof m);
    m.id = g_menu_count, m.flags = flags;
    strcpy(m.name, key);
    return m.id;
}
int uiMenuOpen(int id) {
    Menu* const m = menu_by_id(id);
    if (!m) return 0;
    for (int i = g_stack_count - 1; i >= 0; i--) {
        if (g_stack[i] == id) continue;
        Menu* const other = menu_by_id(g_stack[i]);
        if (other && ((other->flags & kMenuExclusive) || ((other->flags & kMenuMutex) && (m->flags & kMenuMutex)))) {
            snprintf(other->notice, sizeof other->notice, "Close %s first to open %s", other->name, m->name);
            return 0;
        }
    }
    stack_remove(id);
    m->open = true;
    g_stack[g_stack_count++] = id;
    return 1;
}
void uiMenuClose(int id) {
    Menu* const m = menu_by_id(id);
    if (!m) return;
    m->open = false, m->notice[0] = 0;
    stack_remove(id);
}
int uiMenuState(int id) {
    const Menu* const m = menu_by_id(id);
    if (!m || !m->open) return 0;
    return g_stack_count > 0 && g_stack[g_stack_count - 1] == id ? 1 : 2;
}
int uiScreenOwner(char* name, int size) {
    const Menu* const top = g_stack_count ? menu_by_id(g_stack[g_stack_count - 1]) : nullptr;
    if (name && size > 0) snprintf(name, static_cast<size_t>(size), "%s", top ? top->name : "");
    return top ? top->id : 0;
}
int uiMenuNotice(int id, char* buf, int size) {
    Menu* const m = menu_by_id(id);
    if (!m || !m->notice[0]) {
        if (buf && size > 0) buf[0] = 0;
        return 0;
    }
    if (buf && size > 0) snprintf(buf, static_cast<size_t>(size), "%s", m->notice);
    m->notice[0] = 0;
    return 1;
}

int uiLayer() { return 0; }
const char* uiLayerName() { return "VIModLoader"; }
constexpr int kVkF6 = 0x75, kVkF7 = 0x76, kVkF8 = 0x77, kVkF9 = 0x78;
constexpr int kDefaultKeys[] = {kVkF6, kVkF7, 0, 0, 0, 0, 0, kVkF8, kVkF9};
constexpr int kDefaultKeyCount = sizeof kDefaultKeys / sizeof kDefaultKeys[0];
int uiDefaultKeyOn(int, int which) { return which >= 0 && which < kDefaultKeyCount ? kDefaultKeys[which] : 0; }
int uiDefaultKey(int which) { return uiDefaultKeyOn(0, which); }
int uiLayerUsesKeyOn(int, int, char* who, int size) {
    if (who && size > 0) who[0] = 0;
    return 0;
}
int uiLayerUsesKey(int vk, char* who, int size) { return uiLayerUsesKeyOn(0, vk, who, size); }
int uiDefaultKeyOwner(int vk) {
    if (!vk) return -1;
    for (int i = 0; i < kDefaultKeyCount; i++)
        if (kDefaultKeys[i] == vk) return i;
    return -1;
}

const Row kRows[] = {
    VP_ROW(uiVersion), VP_ROW(uiVersionString), VP_ROW_AS("uiFrame", noop),
    VP_ROW(uiDrawRect), VP_ROW(uiDrawText), VP_ROW(uiDrawRoundRect), VP_ROW(uiDrawRoundRectOutline),
    VP_ROW(uiDrawGradient), VP_ROW(uiDrawCircle), VP_ROW(uiDrawLine), VP_ROW(uiDrawPolygon),
    VP_ROW(uiDrawShadow), VP_ROW(uiDrawTextEx), VP_ROW(uiDrawTextOutline),
    VP_ROW(uiPushTransform), VP_ROW_AS("uiPopTransform", noop), VP_ROW(uiPushClip), VP_ROW_AS("uiPopClip", ui::clip_end),
    VP_ROW(uiCreateTexture), VP_ROW_AS("uiFreeTexture", noop_int), VP_ROW(uiDrawImage), VP_ROW(uiDrawImageEx),
    VP_ROW(uiMeasureText), VP_ROW(uiLoadFont), VP_ROW(uiGetOverlaySize), VP_ROW_AS("uiOverlayWindow", window_foreground),
    VP_ROW_AS("uiBlockGameInput", ::blockGameInput), VP_ROW_AS("uiBlockGameKey", noop_int), VP_ROW(uiKeyDown), VP_ROW(uiBlockGamePad),
    VP_ROW_MS("uiGetPadState", uiGetPadState), VP_ROW(uiGetPadKind),
    VP_ROW(uiMenuRegister), VP_ROW(uiMenuOpen), VP_ROW(uiMenuClose), VP_ROW(uiMenuState),
    VP_ROW(uiScreenOwner), VP_ROW(uiMenuNotice),
    VP_ROW(uiLayer), VP_ROW(uiLayerName), VP_ROW(uiDefaultKey), VP_ROW(uiDefaultKeyOn),
    VP_ROW(uiLayerUsesKey), VP_ROW(uiLayerUsesKeyOn), VP_ROW(uiDefaultKeyOwner),
};
const Table kTable = table_of(kRows);

}

const Table* uikit_table() { return &kTable; }

}
}
