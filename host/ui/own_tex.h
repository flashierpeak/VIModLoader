#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ui_natives.h"

namespace vp {
namespace ui {

struct TexDicts { uint64_t count, buckets, entries, stride, pool; };
uint64_t texdict_find(const TexDicts& game, uint64_t dict, uint32_t* place);

constexpr int kOwnSmall = 7, kOwnLarge = 5, kOwnPlain = kOwnSmall + kOwnLarge, kOwnLetters = kOwnPlain + 1, kOwnSharp = kOwnLetters + 1, kOwnBig = kOwnSharp + 1, kOwnBigs = 6, kOwnTextures = kOwnBig + kOwnBigs;
constexpr uint32_t kOwnBigSide = 2048;
struct OwnGame {
    TexDicts dicts;
    SpriteTex like;
    void* (*take)(size_t);
    bool (*writable)(uint64_t at, uint64_t size);
    void (*say)(const char*);
};
void own_tex_install(const OwnGame& game);
bool own_tex_ready();
SpriteTex own_tex(int n);
uint8_t* own_tex_big(int k);  // los bloques BC7 de una textura grande, o nada si no se puede
constexpr size_t kOwnObject = 0x100;
bool own_tex_blank(uint8_t object[kOwnObject], uint32_t card[8]);
uint64_t own_tex_lookup(uint64_t dict, uint32_t name);

}
}
