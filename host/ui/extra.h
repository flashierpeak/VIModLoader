#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

constexpr int kExtraMax = 4500;

struct ExtraGame {
    uint64_t draw_one, blocks, active;
    uint32_t stride, count_off;
};

void extra_install(const ExtraGame& game);
bool extra_ready();

void extra_frame();
void extra_begin();
void extra_take();
void extra_end();
void extra_listed(bool begin);
void extra_on_top();
int extra_count();

// The game draws a sprite for one frame only. On a frame where the game gives the mods
// no turn their pictures would vanish and come back, so the last ones are kept and put
// back at the start of each frame; if the mods do get their turn, they are taken out.
constexpr int kKeepMost = 360;
constexpr uint32_t kKeepFrames = 4;
uint32_t keep_before();          // sprites there are before a mod draws one of its pictures
void keep_piece(uint32_t before);  // the one it drew is a piece to keep
void keep_turn_begins();
void keep_turn_ends();
void keep_show(uint32_t idle_frames);

void extra_reset();

}
}
