#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

// What a mod needs from the console game to put models of its own on screen. All zero where the addresses are not known.
struct PropsGame {
    uint64_t make_buffer, buffer_class;
    uint64_t set_picture;
    uint64_t cards, lock_take, lock_release;
    void* (*take)(size_t);
};
void props_install(const PropsGame& game);
const PropsGame& props_game();
bool props_known();
// One of the game's own picture cards: shaders reach a picture by its place in that pool, so a card anywhere else may be out of reach.
uint32_t* props_take_card();

}
