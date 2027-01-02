// Testa own_tex.cpp e etapa2_picture.cpp de verdade: monta o dicionario de mentira, codifica um atlas e le de volta.
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <vector>
#include "../host/ui/own_tex.h"
#include "../host/ui/texobj.h"
#include "../host/ui/bc7.h"
#include "../port/pe/etapa2_picture.h"
using namespace vp;
static uint64_t cells[15]; static uint64_t ran;
namespace vp { uint32_t host_ms() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
namespace pe { void thread_breathe() {} bool etapa2_on(const char*) { return true; }
uint64_t* native_run(uint64_t id, const uint64_t* c, int n) { ran = id; assert(n == 15); memcpy(cells, c, sizeof cells); return cells; }
void logf(const char* f, ...) { va_list v; va_start(v, f); printf("  "); vprintf(f, v); puts(""); va_end(v); } } }
template <class T> void put(uint8_t* p, size_t o, T v) { memcpy(p + o, &v, sizeof v); }
static float f(uint64_t c) { float v; memcpy(&v, &c, 4); return v; }
static uint64_t cf(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
int main() {
    // dicionario do jogo, com uma textura BC7 de 512
    alignas(16) static uint32_t card[8] = {}; card[1] = (511u & 3) << 30; card[2] = 511u >> 2 | 511u << 14;
    alignas(16) static uint8_t like[0x100]; static uint8_t pix[512 * 512];
    put(like, 0x18, (uint64_t)pix); put<uint16_t>(like, 0x38, 512); put<uint16_t>(like, 0x3a, 512); like[0x3e] = 1; like[0x3f] = 98; put<uint32_t>(like, 0x54, 512 * 512);
    put(like, 0x28, (uint64_t)like + 0x60); put(like, 0x78, (uint64_t)card);
    static uint8_t box[0x80]; static uint32_t names[1] = {77}; static uint64_t texs[1] = {(uint64_t)like};
    put(box, 0x20, (uint64_t)names); put(box, 0x30, (uint64_t)texs); put<uint16_t>(box, 0x28, 1);
    static uint32_t count = 1, stride = 8, buckets_[1] = {0}; static uint64_t buckets = (uint64_t)buckets_; struct E { uint64_t d; uint32_t p, n; }; static E e[1] = {{555, 0, ~0u}};
    static uint64_t entries = (uint64_t)e, pool_[1] = {(uint64_t)box}, pool = (uint64_t)pool_;
    assert(!ui::own_tex_big(0));
    ui::own_tex_install({{(uint64_t)&count, (uint64_t)&buckets, (uint64_t)&entries, (uint64_t)&stride, (uint64_t)&pool}, {555, 77}, &malloc, [](uint64_t, uint64_t) { return true; }, [](const char* s) { puts(s); }});
    assert(ui::own_tex_ready() && ui::own_tex_ready());
    // as antigas continuam como eram
    for (int n = 0; n < ui::kOwnTextures; n++) {
        const uint64_t o = ui::own_tex_lookup(555, ui::own_tex(n).tex); assert(o);
        const int side = ui::tex_field<uint16_t>(o, 0x38), format = ui::tex_field<uint8_t>(o, 0x3f);
        const uint32_t* c = (const uint32_t*)ui::tex_field<uint64_t>(o, 0x78);
        assert(side == (n < 7 || n == 12 ? 512 : n < 15 ? 1024 : 2048) && format == (n == 12 ? 71 : n == 13 || n == 14 ? 77 : 98));
        assert((int)ui::card_width(c) == side && (int)ui::card_height(c) == side && ui::card_pixels(c) == ui::tex_field<uint64_t>(o, 0x18));
        assert((int)ui::tex_field<uint32_t>(o, 0x54) == side * side / (n == 12 ? 2 : 1));
    }
    std::vector<uint8_t> a(2048 * 2048 * 4); FILE* fi = fopen("/tmp/atlas.rgba", "rb"); assert(fi && fread(a.data(), 1, a.size(), fi) == a.size()); fclose(fi);
    pe::BigPicture p{}; pe::big_picture_make(&p, "atlas", a.data(), 2048, 2048); assert(p.place == 1 && p.u == 1 && p.v == 1);
    const uint8_t* t = ui::own_tex_big(0); double err = 0; uint64_t n = 0; int worst_white = 255;
    for (int by = 0; by < 512; by++) for (int bx = 0; bx < 512; bx++) { uint32_t px[16]; ui::bc7_decode(t + ui::block16_offset(bx, by, 2048), px);
        for (int i = 0; i < 16; i++) { int x = bx * 4 + i % 4, y = by * 4 + i / 4; const uint8_t* q = &a[(y * 2048 + x) * 4]; int d = (int)(px[i] >> 24) - q[3]; err += d * d; n++;
            if (q[3] == 255) { int r = (int)(px[i] >> 16 & 255) - q[0]; err += r * r; } if (x >= 903 && x < 907 && y >= 1265 && y < 1269 && (int)(px[i] >> 24) < worst_white) worst_white = px[i] >> 24; } }
    printf("erro medio %.2f de 255; fundo branco: opacidade minima %d\n", sqrt(err / n), worst_white); assert(sqrt(err / n) < 6 && worst_white >= 253);
    uint64_t args[15] = {9, 9}; args[10] = 200; args[11] = cf(.25f), args[12] = cf(.5f), args[13] = cf(.75f), args[14] = cf(1.f);
    assert(pe::big_picture_draw(p, args) && cells[0] == 555 && cells[1] == ui::own_tex(15).tex && cells[10] == 200 && f(cells[11]) == .25f && f(cells[14]) == 1.f);
    pe::BigPicture q{}; pe::big_picture_make(&q, "metade", a.data(), 1024, 512); assert(q.place == 2 && q.u == .5f && q.v == .25f);
    pe::big_picture_draw(q, args); assert(f(cells[11]) == .125f && f(cells[12]) == .125f && f(cells[14]) == .25f);
    pe::BigPicture m[5] = {}; for (auto& x : m) pe::big_picture_make(&x, "outra", a.data(), 600, 300); assert(m[3].place == 6 && !m[4].place && !pe::big_picture_draw(m[4], args));
    pe::big_picture_drop(&q); assert(!q.place); pe::big_picture_make(&m[4], "de novo", a.data(), 600, 300); assert(m[4].place == 2);
    puts("ok");
}
