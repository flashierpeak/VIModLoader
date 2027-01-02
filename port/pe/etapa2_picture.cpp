#include "etapa2_picture.h"

#include <string.h>

#include "../../host/ui/bc7.h"
#include "../../host/ui/own_tex.h"
#include "../../host/ui/texobj.h"
#include "etapa2.h"
#include "host_api.h"
#include "thread.h"
#include "vicehook.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint32_t kSide = ui::kOwnBigSide, kBlock = 16;
bool g_busy[ui::kOwnBigs];

// Media com peso pela transparencia, para as bordas nao escurecerem.
uint32_t pixel(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t rw, uint32_t rh, uint32_t x, uint32_t y) {
    if (rw == w && rh == h) {
        const uint8_t* const p = rgba + (static_cast<size_t>(y) * w + x) * 4;
        return static_cast<uint32_t>(p[3]) << 24 | static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2];
    }
    const uint32_t x0 = static_cast<uint32_t>(uint64_t{x} * w / rw), y0 = static_cast<uint32_t>(uint64_t{y} * h / rh);
    uint32_t x1 = static_cast<uint32_t>((uint64_t{x} + 1) * w / rw), y1 = static_cast<uint32_t>((uint64_t{y} + 1) * h / rh);
    x1 = x1 > x0 ? x1 : x0 + 1, y1 = y1 > y0 ? y1 : y0 + 1;
    uint64_t sum[4] = {}, n = 0;
    for (uint32_t v = y0; v < y1; v++)
        for (uint32_t u = x0; u < x1; u++, n++) {
            const uint8_t* const p = rgba + (static_cast<size_t>(v) * w + u) * 4;
            for (int c = 0; c < 3; c++) sum[c] += static_cast<uint32_t>(p[c]) * p[3];
            sum[3] += p[3];
        }
    const auto part = [&](int c) { return sum[3] ? static_cast<uint32_t>((sum[c] + sum[3] / 2) / sum[3]) : 0u; };
    return static_cast<uint32_t>((sum[3] + n / 2) / n) << 24 | part(0) << 16 | part(1) << 8 | part(2);
}
float number_in(uint64_t cell) {
    float v;
    return memcpy(&v, &cell, sizeof v), v;
}
float inside(float v) { return v > 0.f ? v < 1.f ? v : 1.f : 0.f; }

}

void big_picture_make(BigPicture* p, const char* name, const uint8_t* rgba, uint32_t w, uint32_t h) {
    static int8_t on;
    if (!on) on = etapa2_on("imagens_grandes") ? 1 : -1;
    if (on < 0 || p->place || !w || !h) return;
    int k = 0;
    while (k < ui::kOwnBigs && g_busy[k]) k++;
    uint8_t* const to = k < ui::kOwnBigs ? ui::own_tex_big(k) : nullptr;
    if (!to) return logf("[etapa2] imagem %s: sem textura grande, vai encolhida", name);
    g_busy[k] = true;
    const uint32_t start = host_ms();
    uint32_t rw = w, rh = h;
    if (rw > kSide) rh = static_cast<uint32_t>(uint64_t{rh} * kSide / rw), rw = kSide;
    if (rh > kSide) rw = static_cast<uint32_t>(uint64_t{rw} * kSide / rh), rh = kSide;
    rw = rw ? rw : 1, rh = rh ? rh : 1;
    uint8_t none[kBlock];
    const uint32_t clear[16] = {};
    ui::bc7_encode(clear, none);
    for (uint32_t by = 0; by < (rh + 3) / 4; by++, thread_breathe())
        for (uint32_t bx = 0; bx < (rw + 3) / 4; bx++) {
            uint32_t px[16], any = 0;
            for (uint32_t i = 0; i < 16; i++) {
                const uint32_t x = bx * 4 + i % 4, y = by * 4 + i / 4;
                px[i] = pixel(rgba, w, h, rw, rh, x < rw ? x : rw - 1, y < rh ? y : rh - 1), any |= px[i] >> 24;
            }
            uint8_t* const at = to + ui::block16_offset(bx, by, kSide);
            if (any) ui::bc7_encode(px, at);
            else memcpy(at, none, kBlock);
        }
    ui::tex_publish(to, size_t{kSide} * kSide);
    *p = {k + 1, static_cast<float>(rw) / kSide, static_cast<float>(rh) / kSide};
    logf("[etapa2] imagem %s: %ux%u inteira na textura grande %d, %u ms", name, rw, rh, k, host_ms() - start);
}
void big_picture_drop(BigPicture* p) {
    if (p->place) g_busy[p->place - 1] = false;
    *p = {};
}
bool big_picture_draw(const BigPicture& p, const uint64_t* args) {
    constexpr uint64_t kSprite = 0x9F47B86CD5A28148ull;
    constexpr uint32_t kCells = 15, kU0 = 11;
    if (!p.place) return false;
    const ui::SpriteTex tex = ui::own_tex(ui::kOwnBig + p.place - 1);
    uint64_t now[kCells];
    memcpy(now, args, sizeof now);
    now[0] = tex.dict, now[1] = tex.tex;
    for (uint32_t i = 0; i < 4; i++) now[kU0 + i] = cell(inside(number_in(args[kU0 + i])) * (i % 2 ? p.v : p.u));
    native_run(kSprite, now, kCells);
    return true;
}

}
}
