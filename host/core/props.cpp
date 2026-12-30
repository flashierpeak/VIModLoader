#include "props.h"

#include <string.h>

namespace vp {
namespace {

PropsGame g_game;

struct Cards { uint64_t first; uint64_t gap; uint32_t size, count, used, most, next; };
static_assert(offsetof(Cards, size) == 0x10 && offsetof(Cards, next) == 0x20);
constexpr uint64_t kCardsLock = 0x30;
constexpr uint32_t kCard = 32, kMostCards = 1 << 22, kLeaveFree = 1024;

bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

}

void props_install(const PropsGame& game) { g_game = game; }
const PropsGame& props_game() { return g_game; }
bool props_known() { return g_game.make_buffer && g_game.buffer_class && g_game.set_picture && g_game.cards && g_game.lock_take && g_game.lock_release && g_game.take && g_game.take_constants && g_game.constants; }

uint32_t* props_take_card() {
    if (!props_known()) return nullptr;
    void* const lock = reinterpret_cast<void*>(g_game.cards + kCardsLock);
    Cards* const c = reinterpret_cast<Cards*>(g_game.cards);
    uint32_t* card = nullptr;
    reinterpret_cast<int (*)(void*)>(g_game.lock_take)(lock);
    const uint64_t links = c->first + uint64_t{c->size} * c->count;
    if (pointer(c->first) && c->size == kCard && c->count <= kMostCards && c->used < c->count && c->count - c->used > kLeaveFree && c->next < c->count) {
        card = reinterpret_cast<uint32_t*>(c->first + uint64_t{c->next} * kCard);
        memcpy(&c->next, reinterpret_cast<const void*>(links + uint64_t{c->next} * 4), sizeof c->next);
        if (++c->used > c->most) c->most = c->used;
    }
    reinterpret_cast<int (*)(void*)>(g_game.lock_release)(lock);
    return card;
}

void* props_take_constants(size_t bytes) {
    if (!props_known() || !bytes) return nullptr;
    const uint64_t first = *reinterpret_cast<const uint64_t*>(g_game.constants);
    if (!pointer(first)) return nullptr;
    void* const at = reinterpret_cast<void* (*)(size_t)>(g_game.take_constants)(bytes);
    return reinterpret_cast<uint64_t>(at) >= first && pointer(reinterpret_cast<uint64_t>(at)) ? at : nullptr;   // a full pool answers with the place before its first
}

}
