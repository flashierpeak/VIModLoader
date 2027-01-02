#pragma once
#include <stdint.h>

#include "vise_core.h"

namespace vp {
namespace pe {

struct OutfitTable { uint64_t first; uint32_t size; int8_t count_at; };  // first: o campo "itens" da ficha 0
int outfit_read(const OutfitTable& t, uint32_t collection, uint32_t index, uint64_t* item);  // quantidade, ou -1

vise_status_t etapa2_outfit_load(vise_native_ctx_v1* c);
vise_status_t etapa2_outfit_item(vise_native_ctx_v1* c);

}
}
