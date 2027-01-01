#pragma once
#include <stdint.h>

namespace vp {
struct HostMouse;
struct KeyMap;
using KeyHandler = void (*)(uint32_t key, uint16_t repeats, uint8_t scan, int extended, int alt, int was_down, int is_up);
void keys_set_handler(KeyHandler h);
void keys_set_muted(bool (*muted)());
void keys_frame();
void keys_note_blocked();
void keys_claim(uint32_t vk);
bool keys_held(uint32_t vk);
int keys_state(uint32_t vk);
int keys_panel_state(uint32_t vk, bool spend);  // the D-pad as arrow keys alone, for a mod with keys of its own
void keys_set_mouse(bool (*wanted)(), void (*moved)(const HostMouse&));
void keys_set_panel(bool (*open)());
void keys_set_touch(const volatile uint8_t* touch);
void keys_note_keyboard();
bool keys_mod_has_keyboard();
bool keys_mod_has_input();
bool keys_mod_has_pad();
struct KeyRoutes {
    void (*held)(uint32_t pad, KeyHandler tell);
    void (*buttons)(uint16_t up, uint16_t down, const KeyMap& map, KeyHandler tell);
    void (*lost)(const KeyMap& map, KeyHandler tell);
    void (*frame)(uint32_t ms);
};
void keys_set_routes(const KeyRoutes* routes);
int keys_telling();
void keys_polled();
}
