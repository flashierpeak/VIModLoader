#include "pc_wardrobe.h"

#include <string.h>

#include "abi.h"
#include "host_api.h"
#include "host_look.h"
#include "host_pc_bridge.h"
#include "pc_script.h"
#include "pc_watch.h"
#include "pc_world.h"
#include "thread.h"

namespace vp {
namespace pe {
namespace {

struct WardrobeAddrs {
    uint64_t kit_has_tag, outfit_of, outfit_catalog, kit_of, kit_catalog;
    uint64_t vest_after_hit, vest_after_look, save_branch;
    uint64_t strip_asked, set_pool, set_map;
    uint64_t unlock_mgr, item_of_id, limit_table, awards_root, inventories, stock, no_item;
};

WardrobeAddrs g_addrs;
uint64_t g_image;
uint16_t g_save_branch_was = 0x840Fu;
uint32_t g_last_glob_ms;
PcWatchBridge g_fill_bridge, g_vest_bridge, g_strip_bridge;

uint8_t kit_has_tag(uint32_t item, uint32_t group, uint32_t tag) {
    return g_addrs.kit_has_tag ? reinterpret_cast<uint8_t (*)(uint32_t, uint32_t, uint32_t)>(g_addrs.kit_has_tag)(item, group, tag) : 0;
}
uint64_t catalog_lookup(uint64_t fn, uint64_t cat_slot, uint32_t item) {
    if (!fn || !user_ptr(cat_slot)) return 0;
    uint64_t cat = 0;
    memcpy(&cat, reinterpret_cast<const void*>(cat_slot), 8);
    return user_ptr(cat) ? reinterpret_cast<uint64_t (*)(uint64_t, uint32_t)>(fn)(cat, item) : 0;
}
uint64_t outfit_of(uint64_t, uint32_t item) { return catalog_lookup(g_addrs.outfit_of, g_addrs.outfit_catalog, item); }
uint64_t kit_of(uint64_t, uint32_t item) { return catalog_lookup(g_addrs.kit_of, g_addrs.kit_catalog, item); }

uint64_t set_list_of(uint32_t set) {
    const uint64_t pool = g_addrs.set_pool;
    if (!user_ptr(pool) || !host_readable(pool + 4, 4)) return 0;
    const uint32_t idx = set & 0xFFFFu, gen = set >> 16;
    uint32_t cap = 0;
    memcpy(&cap, reinterpret_cast<const void*>(pool + 4), 4);
    if (idx >= cap) return 0;
    const uint64_t entry = pool + (uint64_t{idx} << 7);
    if (!host_readable(entry + 0x80, 2)) return 0;
    uint16_t cur_gen = 0;
    memcpy(&cur_gen, reinterpret_cast<const void*>(entry + 0x80), 2);
    return cur_gen == gen ? entry + 0x50 : 0;
}

uint64_t bsearch_u32(uint64_t base, uint16_t count, uint64_t stride, uint32_t target) {
    if (!user_ptr(base) || !count || !stride || !host_readable(base, uint64_t{count} * stride)) return 0;
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        uint32_t key = 0;
        memcpy(&key, reinterpret_cast<const void*>(base + uint64_t{mid} * stride), 4);
        if (key < target) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= count) return 0;
    const uint64_t row = base + uint64_t{lo} * stride;
    uint32_t key = 0;
    memcpy(&key, reinterpret_cast<const void*>(row), 4);
    return key == target ? row : 0;
}

uint32_t* set_of(uint32_t* out, uint32_t ped_hash, uint32_t look_hash) {
    if (!out) return nullptr;
    *out = ~0u;
    const uint64_t map = g_addrs.set_map;
    if (!user_ptr(map) || !host_readable(map, 10)) return out;
    uint64_t base = 0;
    uint16_t count = 0;
    memcpy(&base, reinterpret_cast<const void*>(map), 8);
    memcpy(&count, reinterpret_cast<const void*>(map + 8), 2);
    const uint64_t row = bsearch_u32(base, count, 0x948, ped_hash);
    if (!row || !host_readable(row + 0x10, 10)) return out;
    uint64_t pairs = 0;
    uint16_t pcount = 0;
    memcpy(&pairs, reinterpret_cast<const void*>(row + 0x10), 8);
    memcpy(&pcount, reinterpret_cast<const void*>(row + 0x18), 2);
    const uint64_t hit = bsearch_u32(pairs, pcount, 16, look_hash);
    if (hit) memcpy(out, reinterpret_cast<const void*>(hit + 4), 4);
    return out;
}

uint8_t* unlock_find(uint64_t mgr, uint32_t id) {
    if (!user_ptr(mgr) || !id) return nullptr;
    uint32_t cap = 0, count = 0;
    uint64_t table = 0;
    memcpy(&cap, reinterpret_cast<const void*>(mgr), 4);
    memcpy(&count, reinterpret_cast<const void*>(mgr + 4), 4);
    memcpy(&table, reinterpret_cast<const void*>(mgr + 8), 8);
    if (!cap || cap > 65536u || !count || !user_ptr(table) || (cap & (cap - 1))) return nullptr;
    if (!host_readable(table, uint64_t{cap} * 16)) return nullptr;
    const uint32_t mask = cap - 1;
    uint32_t idx = id & mask;
    for (uint32_t tries = 0; tries < cap; tries++, idx = (idx + 1) & mask) {
        uint32_t k = 0;
        memcpy(&k, reinterpret_cast<const void*>(table + uint64_t{idx} * 16), 4);
        if (!k) return nullptr;
        if (k == id) {
            uint8_t* ptr = nullptr;
            memcpy(&ptr, reinterpret_cast<const void*>(table + uint64_t{idx} * 16 + 8), 8);
            return ptr;
        }
    }
    return nullptr;
}

uint64_t item_of_id(uint64_t list, const uint64_t* guid) {
    return g_addrs.item_of_id && list && guid
               ? reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t)>(g_addrs.item_of_id)(list, guid[0], guid[1])
               : 0;
}

uint64_t find_child(uint64_t children, uint64_t n64, uint32_t item, uint32_t slot) {
    const uint32_t n = static_cast<uint32_t>(n64 & 0xFFFFu);
    if (!user_ptr(children) || !n) return 0;
    uint32_t no_item = 0;
    if (g_image) memcpy(&no_item, reinterpret_cast<const void*>(g_image + kPcNoItem), 4);
    const auto* const list = reinterpret_cast<const uint64_t*>(children);
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t c = list[i];
        if (!user_ptr(c)) continue;
        uint64_t def = 0;
        uint32_t c_slot = 0;
        memcpy(&def, reinterpret_cast<const void*>(c + 0x18), 8);
        memcpy(&c_slot, reinterpret_cast<const void*>(c + 0x50), 4);
        if (c_slot != slot) continue;
        uint32_t c_item = no_item;
        if (user_ptr(def)) memcpy(&c_item, reinterpret_cast<const void*>(def + 0x50), 4);
        if (c_item == item) return c;
    }
    return 0;
}

uint64_t find_item(uint64_t list, uint64_t, uint32_t*, uint32_t item, const uint64_t* parent, uint32_t slot) {
    if (!list || !item || !parent || (!parent[0] && !parent[1])) return 0;
    const uint64_t p = item_of_id(list, parent);
    if (!user_ptr(p)) return 0;
    uint64_t children = 0;
    uint16_t n = 0;
    memcpy(&children, reinterpret_cast<const void*>(p + 8), 8);
    memcpy(&n, reinterpret_cast<const void*>(p + 0x10), 2);
    return find_child(children, n, item, slot);
}
int64_t room_in_slot(const uint64_t*, const uint64_t*, uint64_t, uint8_t* flag) {
    if (flag) *flag = 0;
    return -1;
}
int32_t slot_limit(uint64_t, uint32_t, uint32_t, uint64_t) { return -1; }
uint8_t slot_pending(uint64_t, uint64_t, const uint64_t*) { return 0; }

__attribute__((noinline)) void call_fill_site(uint64_t target, void* frame, uint64_t ped, const void* item) {
    __asm__ volatile(
        "pushq %%rbp\n\t"
        "pushq %%rbx\n\t"
        "pushq %%r12\n\t"
        "pushq %%r13\n\t"
        "pushq %%r14\n\t"
        "pushq %%r15\n\t"
        "movq %%rsp, %%rbx\n\t"
        "andq $-16, %%rsp\n\t"
        "subq $8, %%rsp\n\t"
        "movq %%rsi, %%rbp\n\t"
        "movq %%rdx, %%rsi\n\t"
        "movq %%rcx, %%r8\n\t"
        "callq *%%rdi\n\t"
        "movq %%rbx, %%rsp\n\t"
        "popq %%r15\n\t"
        "popq %%r14\n\t"
        "popq %%r13\n\t"
        "popq %%r12\n\t"
        "popq %%rbx\n\t"
        "popq %%rbp\n\t"
        : "+D"(target), "+S"(frame), "+d"(ped), "+c"(item)
        :
        : "rax", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory", "cc");
}

void outfit_fill_ps5(uint32_t outfit, uint64_t ped, const uint32_t* item, uint64_t a3, uint64_t a4, uint32_t flags) {
    const uint64_t orig = g_fill_bridge.trampoline();
    if (g_image && ped && thread_ensure_gs()) {
        pc_script_sync_live();
        alignas(16) uint8_t frame[0x100] = {};
        const uint64_t caller = g_image + kPcFillSite;
        memcpy(frame + 0x68, &caller, 8);
        memcpy(frame + 0x98, &flags, 4);
        call_fill_site(g_image + kPcFillSite, frame, ped, item);
        uint32_t new_flags = flags, out_shoes = 0;
        memcpy(&new_flags, frame + 0x98, 4);
        memcpy(&out_shoes, frame + 0x18, 4);
        if ((new_flags & 0x80u) && out_shoes == 0x80u) new_flags &= ~0x80u;
        flags = new_flags;
    }
    if (orig) reinterpret_cast<void (*)(uint32_t, uint64_t, const uint32_t*, uint64_t, uint64_t, uint32_t)>(orig)(outfit, ped, item, a3, a4, flags);
}

uint64_t resolve_real_ped(uint64_t ped) {
    if (!ped) return 0;
    if (const uint64_t real = pc_world_real_ped(ped)) return real;
    WorldRef unused{};
    if (pc_world_who(ped, &unused)) return 0;
    return user_ptr(ped) ? ped : 0;
}

void vest_off_pc(uint64_t pc_ped) {
    const uint64_t orig = g_vest_bridge.target();
    uint64_t* const sc = thread_hook_scratch();
    const uint64_t target = (sc && sc[1] && pc_ped == sc[4]) ? sc[1] : resolve_real_ped(pc_ped);
    if (orig && target) reinterpret_cast<void (*)(uint64_t, uint32_t)>(orig)(target, 0xF8BB65BEu);
}

void vest_off_ps5(uint64_t real_ped, uint32_t category) {
    const uint64_t orig = g_vest_bridge.trampoline();
    if (category != 0xF8BB65BEu || !g_image || !user_ptr(real_ped) || !host_readable(real_ped + 0x9C, 4)) {
        if (orig) reinterpret_cast<void (*)(uint64_t, uint32_t)>(orig)(real_ped, category);
        return;
    }
    const uint64_t ret = reinterpret_cast<uint64_t>(__builtin_return_address(0));
    uint32_t entry_rva = kPcVestOff;
    if (ret == g_addrs.vest_after_hit) entry_rva = kPcVestAfterHit - 4;
    else if (ret == g_addrs.vest_after_look) entry_rva = kPcVestAfterLook - 4;
    uint32_t ecs = 0;
    memcpy(&ecs, reinterpret_cast<const void*>(real_ped + 0x9C), 4);
    const uint64_t pc_ped = pc_world_object_by_entity(ecs);
    uint64_t* const sc = thread_hook_scratch();
    if (!sc) {
        if (orig) reinterpret_cast<void (*)(uint64_t, uint32_t)>(orig)(real_ped, category);
        return;
    }
    pc_script_sync_live();
    const uint64_t prev_real = sc[1], prev_pass = sc[4];
    const uint64_t pass = pc_ped ? pc_ped : real_ped;
    sc[1] = real_ped;
    sc[4] = pass;
    reinterpret_cast<MsFn<void, uint64_t>>(g_image + entry_rva)(pass);
    sc[1] = prev_real;
    sc[4] = prev_pass;
}

void strip_pc(uint32_t set, uint8_t own_back, uint64_t ped) {
    const uint64_t orig = g_strip_bridge.target();
    const uint64_t target = ped ? resolve_real_ped(ped) : 0;
    if (!orig || (ped && !target)) return;
    reinterpret_cast<void (*)(uint32_t*, uint8_t, uint64_t)>(orig)(&set, own_back, target);
}

void strip_ps5(uint32_t* set_ptr, uint8_t own_back, uint64_t ped) {
    const uint64_t orig = g_strip_bridge.trampoline();
    if (!g_image || !set_ptr || !thread_ensure_gs()) {
        if (orig) reinterpret_cast<void (*)(uint32_t*, uint8_t, uint64_t)>(orig)(set_ptr, own_back, ped);
        return;
    }
    pc_script_sync_live();
    const uint64_t ret = reinterpret_cast<uint64_t>(__builtin_return_address(0));
    const uint32_t entry_rva = ret == g_addrs.strip_asked ? kPcStripAskedCall - 4 : kPcStrip;
    reinterpret_cast<MsFn<void, uint32_t, uint8_t, uint64_t>>(g_image + entry_rva)(*set_ptr, own_back, ped);
}

void sync_globals(bool live) {
    if (live) {
        const uint32_t now = clock_ms();
        if (now - g_last_glob_ms < 250) return;
        g_last_glob_ms = now;
    }
    const auto sync_ptr = [](uint64_t ps5_addr, uint32_t pc_rva) {
        if (!ps5_addr) return;
        uint64_t v = 0;
        memcpy(&v, reinterpret_cast<const void*>(ps5_addr), 8);
        memcpy(reinterpret_cast<void*>(g_image + pc_rva), &v, 8);
    };
    sync_ptr(g_addrs.inventories, kPcInventories);
    sync_ptr(g_addrs.unlock_mgr, kPcUnlockMgr);
    sync_ptr(g_addrs.limit_table, kPcLimitTable);
    sync_ptr(g_addrs.awards_root, kPcAwardsRoot);
    sync_ptr(g_addrs.stock, kPcStock);
    if (g_addrs.no_item) {
        uint32_t no_item = 0;
        memcpy(&no_item, reinterpret_cast<const void*>(g_addrs.no_item), 4);
        memcpy(reinterpret_cast<void*>(g_image + kPcNoItem), &no_item, 4);
    }
}

}

void pc_wardrobe_install(uint64_t image) {
    g_image = image;
    g_save_branch_was = 0x840Fu;
    g_last_glob_ms = 0;
    g_addrs = {};
    g_addrs.kit_has_tag = VP_PC_KIT_HAS_TAG;
    g_addrs.outfit_of = VP_PC_OUTFIT_OF;
    g_addrs.outfit_catalog = VP_PC_OUTFIT_CATALOG;
    g_addrs.kit_of = VP_PC_KIT_OF;
    g_addrs.kit_catalog = VP_PC_KIT_CATALOG;
    g_addrs.vest_after_hit = VP_PC_VEST_AFTER_HIT;
    g_addrs.vest_after_look = VP_PC_VEST_AFTER_LOOK;
    g_addrs.save_branch = VP_PC_SAVE_BRANCH;
    g_addrs.strip_asked = VP_PC_STRIP_ASKED;
    g_addrs.set_pool = VP_PC_SET_POOL;
    g_addrs.set_map = VP_PC_SET_MAP;
    g_addrs.unlock_mgr = VP_PC_UNLOCK_MGR;
    g_addrs.item_of_id = VP_PC_ITEM_OF_ID;
    g_addrs.limit_table = VP_PC_LIMIT_TABLE;
    g_addrs.awards_root = VP_PC_AWARDS_ROOT;
    g_addrs.inventories = VP_PC_INVENTORIES;
    g_addrs.stock = VP_PC_STOCK;
    g_addrs.no_item = VP_PC_NO_ITEM;
    g_fill_bridge.init_fn(image, kPcFillSite, VP_LOOK_OUTFIT_FILL, reinterpret_cast<uint64_t>(&outfit_fill_ps5), "relleno de ropa enganchado");
    g_vest_bridge.init_fn(image, kPcVestOff, VP_PC_VEST_OFF, reinterpret_cast<uint64_t>(&vest_off_ps5), "quitar chaleco enganchado");
    g_strip_bridge.init_fn(image, kPcStrip, VP_PC_STRIP, reinterpret_cast<uint64_t>(&strip_ps5), "maquillaje de cara enganchado");
    const uint32_t zero = 0;
    memcpy(reinterpret_cast<void*>(image + kPcNoItem), &zero, 4);
    sync_globals(false);
}

void pc_wardrobe_frame() {
    if (!g_image) return;
    sync_globals(true);
    const bool shoes_patched = *reinterpret_cast<const uint8_t*>(g_image + kPcFillShoes + 2) != 0x78;
    g_fill_bridge.poll(g_image, shoes_patched);
    g_vest_bridge.poll(g_image);
    g_strip_bridge.poll(g_image);
    if (g_addrs.save_branch) {
        uint16_t now = 0;
        memcpy(&now, reinterpret_cast<const void*>(g_image + kPcSaveBranch), 2);
        if (now != g_save_branch_was && (now == 0xE990u || now == 0x840Fu)) {
            if (watch_patch(g_addrs.save_branch, now, 2) != kWatchFree) g_save_branch_was = now;
        }
    }
}

uint64_t pc_wardrobe_call(PcCall which) {
    switch (which) {
    case PcCall::KitHasTag: return reinterpret_cast<uint64_t>(&Ms<&kit_has_tag>::call);
    case PcCall::OutfitOf: return reinterpret_cast<uint64_t>(&Ms<&outfit_of>::call);
    case PcCall::KitOf: return reinterpret_cast<uint64_t>(&Ms<&kit_of>::call);
    case PcCall::SetListOf: return reinterpret_cast<uint64_t>(&Ms<&set_list_of>::call);
    case PcCall::SetOf: return reinterpret_cast<uint64_t>(&Ms<&set_of>::call);
    case PcCall::UnlockFind: return reinterpret_cast<uint64_t>(&Ms<&unlock_find>::call);
    case PcCall::ItemOfId: return reinterpret_cast<uint64_t>(&Ms<&item_of_id>::call);
    case PcCall::VestOff: return reinterpret_cast<uint64_t>(&Ms<&vest_off_pc>::call);
    case PcCall::Strip: return reinterpret_cast<uint64_t>(&Ms<&strip_pc>::call);
    case PcCall::FindChild: return reinterpret_cast<uint64_t>(&Ms<&find_child>::call);
    case PcCall::FindItem: return reinterpret_cast<uint64_t>(&Ms<&find_item>::call);
    case PcCall::RoomInSlot: return reinterpret_cast<uint64_t>(&Ms<&room_in_slot>::call);
    case PcCall::SlotLimit: return reinterpret_cast<uint64_t>(&Ms<&slot_limit>::call);
    case PcCall::SlotPending: return reinterpret_cast<uint64_t>(&Ms<&slot_pending>::call);
    default: return 0;
    }
}

}
}
