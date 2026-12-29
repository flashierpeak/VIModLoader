#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace pe {

struct ScriptContext { uint64_t table; uint64_t pad[3]; uint64_t root; uint8_t rest[0xD8]; };
static_assert(offsetof(ScriptContext, root) == 0x20 && sizeof(ScriptContext) == 0x100, "contexto");

struct ScriptBlock { uint8_t unknown[0x1470]; uint64_t heap, context; uint8_t rest[0x100]; };
static_assert(offsetof(ScriptBlock, heap) == 0x1470 && offsetof(ScriptBlock, context) == 0x1478, "bloque");

struct VirtualRegion { uint64_t base, alloc_base, size; bool committed; uint32_t prot; };

uint64_t pc_script_wrap_root(uint64_t real_root);
void pc_script_shadow_sync(ScriptContext* main_ctx, uint64_t heap_addr, uint64_t table_addr);
void pc_script_shadow_sweep();
bool pc_script_query(uint64_t at, VirtualRegion* out);
uint64_t pc_script_next_border(uint64_t at);
bool pc_script_protect(uint64_t at, uint64_t n, uint32_t prot, uint32_t* old);

}
}
