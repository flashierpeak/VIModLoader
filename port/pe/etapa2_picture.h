#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

// Imagens grandes de mods (atlas de ate 2048 x 2048) em tamanho real, cada uma em uma textura propria.
// O carregador original encolhe toda imagem para caber em 512 x 256.
struct BigPicture { int place; float u, v; };  // place: 0 = nao tem
void big_picture_make(BigPicture* p, const char* name, const uint8_t* rgba, uint32_t w, uint32_t h);
void big_picture_drop(BigPicture* p);
bool big_picture_draw(const BigPicture& p, const uint64_t* sprite_args);

}
}
