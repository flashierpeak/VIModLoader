#include "pc_ui_bridge.h"

#include <stddef.h>
#include <string.h>

#include "abi.h"
#include "host_api.h"
#include "host_pc_bridge.h"
#include "pc_natives.h"
#include "pc_script.h"
#include "pc_watch.h"
#include "thread.h"

namespace vp {
namespace pe {
namespace {

uint64_t g_image, g_eye_count, g_ui_registry;
PcWatchBridge g_text_bridge, g_eye_bridge, g_label_bridges[2];

struct UiSwissBucket { uint8_t ctrl[16]; struct { uint32_t hash, a, b; } slots[16]; };
static_assert(sizeof(UiSwissBucket) == 0xD0, "cubo swiss de UI");
struct UiSwissHeader { uint8_t pad[0x38]; uint32_t count, pad2; uint64_t buckets; };
static_assert(offsetof(UiSwissHeader, count) == 0x38 && offsetof(UiSwissHeader, buckets) == 0x40, "cabecera swiss de UI");
constexpr uint32_t kUiBuckets = 64;
UiSwissBucket g_ui_buckets[2][kUiBuckets];
UiSwissHeader g_ui_header;
int g_ui_buf;
uint32_t g_last_ui_ms, g_last_eye_ms;
uint64_t g_checked_ui_arr;
uint16_t g_checked_ui_cnt;

void sync_eye_count() {
    if (!g_image || !g_eye_count) return;
    uint16_t count = 0;
    memcpy(&count, reinterpret_cast<const void*>(g_eye_count), 2);
    memcpy(reinterpret_cast<void*>(g_image + kPcEyeCount), &count, 2);
}

void eye_take_pc(void* table) {
    if (const uint64_t orig = g_eye_bridge.target(); orig && table)
        reinterpret_cast<void (*)(void*)>(orig)(table);
    sync_eye_count();
}

void eye_take_ps5(void* table) {
    if (g_image && table && thread_ensure_gs()) {
        pc_script_sync_live();
        reinterpret_cast<MsFn<void, void*>>(g_image + kPcEyeTake)(table);
        sync_eye_count();
        return;
    }
    if (const uint64_t orig = g_eye_bridge.trampoline(); orig && table)
        reinterpret_cast<void (*)(void*)>(orig)(table);
    sync_eye_count();
}

void* make_text_pc(void* out, uint32_t table, uint32_t label, void* values) {
    const uint64_t orig = g_text_bridge.target();
    uint64_t* const sc = thread_hook_scratch();
    const uint64_t extra = sc ? sc[0] : 0;
    return orig ? reinterpret_cast<void* (*)(void*, uint32_t, uint32_t, uint64_t, void*)>(orig)(out, table, label, extra, values) : out;
}

void* make_text_ps5(void* out, uint32_t table, uint32_t label, uint64_t extra, void* values) {
    const uint64_t orig = g_text_bridge.trampoline();
    if (uint64_t* const sc = g_image ? thread_hook_scratch() : nullptr) {
        pc_script_sync_live();
        const uint64_t prev = sc[0];
        sc[0] = extra;
        void* const r = reinterpret_cast<MsFn<void*, void*, uint32_t, uint32_t, void*>>(g_image + kPcMakeText)(out, table, label, values);
        sc[0] = prev;
        return r;
    }
    return orig ? reinterpret_cast<void* (*)(void*, uint32_t, uint32_t, uint64_t, void*)>(orig)(out, table, label, extra, values) : out;
}

void set_label_pc(uint32_t option, uint32_t label) {
    uint64_t* const sc = thread_hook_scratch();
    auto* const ctx = sc ? reinterpret_cast<NativeCtx*>(sc[2]) : nullptr;
    const uint64_t fn = sc ? sc[3] : 0;
    if (!ctx || !fn || !ctx->args || ctx->argc < 2) return;
    ctx->args[0] = (ctx->args[0] & ~0xFFFFFFFFull) | option;
    ctx->args[1] = (ctx->args[1] & ~0xFFFFFFFFull) | label;
    reinterpret_cast<void (*)(NativeCtx*)>(fn)(ctx);
}

template <int I>
void set_label_nat_ps5(NativeCtx* ctx) {
    const uint64_t orig = g_label_bridges[I].trampoline();
    if (uint64_t* const sc = (!is_own_ctx(ctx) && g_image && orig && ctx && ctx->args && ctx->argc >= 2) ? thread_hook_scratch() : nullptr) {
        pc_script_sync_live();
        const uint64_t prev_ctx = sc[2], prev_fn = sc[3];
        sc[2] = reinterpret_cast<uint64_t>(ctx);
        sc[3] = orig;
        reinterpret_cast<MsFn<void, uint32_t, uint32_t>>(g_image + kPcSetLabel)(
            static_cast<uint32_t>(ctx->args[0]), static_cast<uint32_t>(ctx->args[1]));
        sc[2] = prev_ctx, sc[3] = prev_fn;
        return;
    }
    if (orig) reinterpret_cast<void (*)(NativeCtx*)>(orig)(ctx);
}

void insert_ui_hash(UiSwissBucket* buckets, uint32_t hash) {
    for (uint32_t b = hash >> 7, tries = 0; tries < kUiBuckets; b++, tries++) {
        UiSwissBucket& dst = buckets[b & (kUiBuckets - 1)];
        for (uint32_t k = 0; k < 16; k++) {
            if (dst.ctrl[k] == 0x80) {
                dst.ctrl[k] = static_cast<uint8_t>(hash & 0x7Fu);
                dst.slots[k].hash = hash;
                return;
            }
        }
    }
}

void sync_ui_registry(bool live) {
    if (live) {
        const uint32_t now = clock_ms();
        if (now - g_last_ui_ms < 100) return;
        g_last_ui_ms = now;
    }
    const int next = g_ui_buf ^ 1;
    UiSwissBucket* const buckets = g_ui_buckets[next];
    for (uint32_t i = 0; i < kUiBuckets; i++) {
        memset(buckets[i].ctrl, 0x80, sizeof buckets[i].ctrl);
        memset(buckets[i].slots, 0, sizeof buckets[i].slots);
    }
    const uint64_t reg = live ? g_ui_registry : 0;
    if (reg) {
        const uint64_t home = pc_ps5_game_base(), span = pc_ps5_game_span();
        uint64_t ui = 0;
        memcpy(&ui, reinterpret_cast<const void*>(reg), 8);
        if (user_ptr(ui) && host_readable(ui + 0x20, 10)) {
            uint64_t arr = 0;
            uint16_t cnt = 0;
            memcpy(&arr, reinterpret_cast<const void*>(ui + 0x20), 8);
            memcpy(&cnt, reinterpret_cast<const void*>(ui + 0x28), 2);
            if (cnt > 256) cnt = 256;
            if (user_ptr(arr) && cnt) {
                if (arr != g_checked_ui_arr || cnt > g_checked_ui_cnt) {
                    if (!host_readable(arr, uint64_t{cnt} * 16)) arr = 0;
                    else g_checked_ui_arr = arr, g_checked_ui_cnt = cnt;
                }
            } else arr = 0;
            for (uint32_t i = 0; arr && i < cnt; i++) {
                uint32_t hash = 0;
                uint64_t menu = 0;
                memcpy(&hash, reinterpret_cast<const void*>(arr + uint64_t{i} * 16), 4);
                memcpy(&menu, reinterpret_cast<const void*>(arr + uint64_t{i} * 16 + 8), 8);
                if (!hash || !user_ptr(menu) || !host_readable(menu, 8)) continue;
                uint64_t vt = 0, getter = 0;
                memcpy(&vt, reinterpret_cast<const void*>(menu), 8);
                if ((vt & 7) || vt < home || vt - home + 0x40 > span) continue;
                memcpy(&getter, reinterpret_cast<const void*>(vt + 0x38), 8);
                if (getter < home || getter - home >= span) continue;
                const uint64_t state = reinterpret_cast<uint64_t (*)(uint64_t)>(getter)(menu);
                if (!user_ptr(state) || !host_readable(state + 0x1C, 8)) continue;
                uint8_t s22 = 0;
                uint16_t s20 = 0;
                uint32_t s1c = 0;
                memcpy(&s22, reinterpret_cast<const void*>(state + 0x22), 1);
                memcpy(&s20, reinterpret_cast<const void*>(state + 0x20), 2);
                memcpy(&s1c, reinterpret_cast<const void*>(state + 0x1C), 4);
                if (s22 == 2 && s20 == 0 && (s1c & 3u) != 1u) insert_ui_hash(buckets, hash);
            }
        }
    }
    g_ui_header.count = kUiBuckets;
    __atomic_store_n(&g_ui_header.buckets, reinterpret_cast<uint64_t>(buckets), __ATOMIC_RELEASE);
    g_ui_buf = next;
    const uint64_t hdr = reinterpret_cast<uint64_t>(&g_ui_header);
    memcpy(reinterpret_cast<void*>(g_image + kPcUiRegistry), &hdr, 8);
}

}

void pc_ui_bridge_install(uint64_t image) {
    g_image = image;
    g_last_ui_ms = g_last_eye_ms = 0;
    g_checked_ui_arr = 0;
    g_checked_ui_cnt = 0;
    g_eye_count = VP_PC_EYE_COUNT;
    g_ui_registry = VP_PC_UI_REGISTRY;
    g_text_bridge.init_fn(image, kPcMakeText, VP_PC_MAKE_TEXT, reinterpret_cast<uint64_t>(&make_text_ps5), "textos de salon enganchados");
    g_eye_bridge.init_fn(image, kPcEyeTake, VP_PC_EYE_TAKE, reinterpret_cast<uint64_t>(&eye_take_ps5), "tabla de ojos enganchada");
    g_label_bridges[0].init_native(image, kPcSetLabel, VP_PC_SET_LABEL_NAT1, reinterpret_cast<uint64_t>(&set_label_nat_ps5<0>), "etiqueta de salon 0 enganchada");
    g_label_bridges[1].init_native(image, kPcSetLabel, VP_PC_SET_LABEL_NAT2, reinterpret_cast<uint64_t>(&set_label_nat_ps5<1>), "etiqueta de salon 1 enganchada");
    sync_eye_count();
    sync_ui_registry(false);
}

void pc_ui_bridge_frame() {
    if (!g_image) return;
    sync_ui_registry(true);
    const uint32_t now = clock_ms();
    if (now - g_last_eye_ms >= 250) g_last_eye_ms = now, sync_eye_count();
    g_text_bridge.poll(g_image);
    g_eye_bridge.poll(g_image);
    g_label_bridges[0].poll(g_image);
    g_label_bridges[1].poll(g_image);
}

uint64_t pc_ui_bridge_call(PcCall which) {
    switch (which) {
    case PcCall::MakeText: return reinterpret_cast<uint64_t>(&Ms<&make_text_pc>::call);
    case PcCall::EyeTake: return reinterpret_cast<uint64_t>(&Ms<&eye_take_pc>::call);
    case PcCall::SetLabel: return reinterpret_cast<uint64_t>(&Ms<&set_label_pc>::call);
    default: return 0;
    }
}

}
}
