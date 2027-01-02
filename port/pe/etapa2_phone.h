#pragma once
#include <stdint.h>

#include "vise_core.h"

namespace vp {
namespace pe {

vise_status_t etapa2_phone_sound(vise_native_ctx_v1* c);
void etapa2_phone_frame();
void etapa2_note_buttons(uint32_t pressed);  // anota no log os botoes ouvidos com a tela de um mod aberta

// Em vise_gameui.cpp: o numero que o VISE da a um app e o icone dele no celular.
uint32_t vise_app_of_tile(uint32_t tile);
uint32_t vise_tile_of_app(uint32_t app);

}
}
