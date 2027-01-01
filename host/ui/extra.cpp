#include "extra.h"

#include <string.h>

#include "outside.h"
#include "watch.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kSize = 0x50, kRectAt = 0xc, kRectSize = 16;
constexpr int kNone = -1;
constexpr uint32_t kGameMost = 400;

struct Sprite { uint8_t b[kSize]; };
struct Block {
    Sprite at[kExtraMax];
    int count;
    int mark;
    bool marked;
};
struct Blocks { Block at[2]; };
Outside<Blocks> g_blocks;
struct Moved { Sprite at[kGameMost]; };
Outside<Moved> g_moved;
struct Listed { uint32_t block, from, to; Sprite first; } g_listed;
ExtraGame g_game;

struct Kept {
    Sprite last[kKeepMost], next[kKeepMost];
    int last_count, next_count;
};
Outside<Kept> g_kept;
uint32_t g_shown, g_shown_in;  // pieces put back in this frame, first in that block

using DrawOne = void (*)(const void* sprite, int32_t target, int32_t order);

uint32_t active() { return __atomic_load_n(reinterpret_cast<const uint32_t*>(g_game.active), __ATOMIC_ACQUIRE) & 1; }
uint8_t* sprite_at(uint32_t block, uint32_t i) {
    return reinterpret_cast<uint8_t*>(g_game.blocks + uint64_t{block} * g_game.stride + uint64_t{i} * kSize);
}
uint32_t* count_of(uint32_t block) {
    return reinterpret_cast<uint32_t*>(g_game.blocks + uint64_t{block} * g_game.stride + g_game.count_off);
}

void on_draw_one(const void* sprite, int32_t target, int32_t order) {
    static DrawOne original;
    if (!original) original = reinterpret_cast<DrawOne>(watch_original(g_game.draw_one));
    original(sprite, target, order);
    const uint64_t at = reinterpret_cast<uint64_t>(sprite) - g_game.blocks;
    if (at >= 2 * uint64_t{g_game.stride}) return;
    const Block& b = g_blocks->at[at / g_game.stride];
    if (b.mark == kNone || at % g_game.stride != static_cast<uint32_t>(b.mark) * kSize) return;
    for (int i = 0; i < b.count; i++) original(&b.at[i], target, order);
}

}

void extra_install(const ExtraGame& game) {
    g_game = game;
    for (Block& b : g_blocks->at) b.count = 0, b.mark = kNone;
}

bool extra_ready() {
    return g_game.draw_one && watch_function(g_game.draw_one, reinterpret_cast<uint64_t>(&on_draw_one)) == kWatchOn;
}

void extra_frame() {
    if (!g_game.draw_one) return;
    const uint32_t which = active();
    if (*count_of(which) != 0) return;
    g_blocks->at[which].count = 0;
    g_blocks->at[which].mark = kNone;
}

void extra_begin() {
    Block& b = g_blocks->at[active()];
    b.count = 0;
    b.marked = false;
}

void extra_take() {
    const uint32_t which = active();
    Block& b = g_blocks->at[which];
    uint32_t* const count = count_of(which);
    if (*count == 0) return;
    const uint32_t last = *count - 1;
    if (!b.marked) {
        b.marked = true;
        if (b.mark == kNone) { b.mark = static_cast<int>(last); return; }
        memcpy(sprite_at(which, static_cast<uint32_t>(b.mark)), sprite_at(which, last), kSize);
    } else {
        if (b.count >= kExtraMax) return;
        memcpy(&b.at[b.count++], sprite_at(which, last), kSize);
    }
    *count = last;
}

void extra_end() {
    const uint32_t which = active();
    const Block& b = g_blocks->at[which];
    if (!b.marked && b.mark != kNone) memset(sprite_at(which, static_cast<uint32_t>(b.mark)) + kRectAt, 0, kRectSize);
}

int extra_count() { return g_game.draw_one ? g_blocks->at[active()].count : 0; }

void extra_listed(bool begin) {
    if (!g_game.draw_one) return;
    Listed& l = g_listed;
    if (begin) l = {active(), *count_of(active()), 0, {}};
    else if (l.block != active() || *count_of(l.block) <= l.from) l = {};
    else l.to = *count_of(l.block), memcpy(&l.first, sprite_at(l.block, l.from), kSize);
}

void extra_on_top() {
    if (!g_game.draw_one) return;
    const uint32_t which = active(), count = *count_of(which);
    Block& b = g_blocks->at[which];
    Listed& l = g_listed;
    const bool kept = b.mark != kNone;
    const uint32_t from = kept ? static_cast<uint32_t>(b.mark) : l.from, to = kept ? from + 1 : l.to;
    if (to <= from || to >= count || count > kGameMost) return;
    if (!kept && (l.block != which || memcmp(&l.first, sprite_at(which, from), kSize))) return;
    Sprite* const mine = g_moved->at;
    const uint32_t n = to - from;
    memcpy(mine, sprite_at(which, from), size_t{n} * kSize);
    memmove(sprite_at(which, from), sprite_at(which, to), size_t{count - to} * kSize);
    memcpy(sprite_at(which, count - n), mine, size_t{n} * kSize);
    if (kept) b.mark = static_cast<int>(count - n);
    else l.from = count - n, l.to = count;
}

uint32_t keep_before() { return g_game.draw_one ? *count_of(active()) : 0; }
void keep_piece(uint32_t before) {
    if (!g_game.draw_one || g_kept->next_count >= kKeepMost) return;
    const uint32_t which = active();
    if (*count_of(which) != before + 1) return;
    memcpy(&g_kept->next[g_kept->next_count++], sprite_at(which, before), kSize);
}
void keep_turn_begins() {
    if (!g_game.draw_one) return;
    g_kept->next_count = 0;
    const uint32_t which = active(), n = g_shown;
    g_shown = 0;
    if (!n || which != g_shown_in) return;
    uint32_t* const count = count_of(which);
    if (*count < n || memcmp(sprite_at(which, 0), &g_kept->last[0], kSize) != 0) return;
    const uint32_t left = *count - n;
    memmove(sprite_at(which, 0), sprite_at(which, n), size_t{left} * kSize);
    *count = left;
    Block& b = g_blocks->at[which];
    if (b.mark != kNone) b.mark = b.mark >= static_cast<int>(n) ? b.mark - static_cast<int>(n) : kNone;
    Listed& l = g_listed;
    if (l.block == which && l.to) l.from >= n ? static_cast<void>(l.from -= n, l.to -= n) : static_cast<void>(l = {});
}
void keep_turn_ends() {
    if (!g_game.draw_one) return;
    memcpy(&g_kept->last[0], &g_kept->next[0], static_cast<size_t>(g_kept->next_count) * kSize);
    g_kept->last_count = g_kept->next_count, g_kept->next_count = 0;
}
void keep_show(uint32_t idle_frames) {
    if (!g_game.draw_one) return;
    const uint32_t which = active();
    uint32_t* const count = count_of(which);
    if (*count != 0) return;
    g_shown = 0;
    if (!g_kept->last_count || idle_frames > kKeepFrames) return;
    memcpy(sprite_at(which, 0), &g_kept->last[0], static_cast<size_t>(g_kept->last_count) * kSize);
    *count = g_shown = static_cast<uint32_t>(g_kept->last_count), g_shown_in = which;
}

void extra_reset() {
    memset(static_cast<void*>(&*g_kept), 0, sizeof *g_kept);
    g_shown = 0;
    g_game = ExtraGame{}, g_listed = {};
    memset(static_cast<void*>(&*g_blocks), 0, sizeof *g_blocks);
}

}
}
