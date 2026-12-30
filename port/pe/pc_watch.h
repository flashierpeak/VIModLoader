#pragma once
#include <stdint.h>
#include <string.h>

#include "../../host/core/watch.h"

namespace vp {
namespace pe {

void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));

struct PcWatchBridge {
    static constexpr size_t kSnapBytes = 14;
    uint32_t pc_rva;
    uint64_t ps5_addr;
    uint64_t native_id;
    uint64_t bridge_fn;
    const char* label;
    bool watched;
    bool failed;
    bool have_snap;
    uint8_t snap[kSnapBytes];
    uint64_t ps5_fn;
    uint64_t orig;

    void init_common(uint64_t image, uint32_t rva, uint64_t addr, uint64_t id, uint64_t bridge, const char* msg) {
        pc_rva = rva;
        ps5_addr = addr;
        native_id = id;
        bridge_fn = bridge;
        label = msg;
        watched = false;
        failed = false;
        have_snap = false;
        ps5_fn = 0;
        orig = 0;
        if (image && rva) snapshot(image);
    }
    void init_fn(uint64_t image, uint32_t rva, uint64_t addr, uint64_t bridge, const char* msg) {
        init_common(image, rva, addr, 0, bridge, msg);
    }
    void init_native(uint64_t image, uint32_t rva, uint64_t id, uint64_t bridge, const char* msg) {
        init_common(image, rva, 0, id, bridge, msg);
    }

    uint64_t resolve_ps5() const { return native_id ? watch_address_of(native_id) : ps5_addr; }

    void snapshot(uint64_t image) {
        if (!image || !pc_rva) return;
        memcpy(snap, reinterpret_cast<const void*>(image + pc_rva), kSnapBytes);
        have_snap = true;
    }

    bool poll(uint64_t image, bool extra_trigger = false) {
        if (failed || !image || (!ps5_addr && !native_id)) return false;
        uint64_t fn = __atomic_load_n(&ps5_fn, __ATOMIC_ACQUIRE);
        if (!fn) {
            fn = resolve_ps5();
            if (!fn) return false;
            __atomic_store_n(&ps5_fn, fn, __ATOMIC_RELEASE);
        }
        if (!watched) {
            const auto* const site = reinterpret_cast<const uint8_t*>(image + pc_rva);
            const bool changed = !have_snap || memcmp(site, snap, kSnapBytes) != 0;
            const bool jump = site[0] == 0xE9 || site[0] == 0xFF || site[0] == 0xEB || (site[0] == 0x48 && site[1] == 0xB8);
            if (!extra_trigger && !(changed && jump)) return false;
            const WatchState st = native_id ? watch_native(native_id, bridge_fn) : watch_function(ps5_addr, bridge_fn);
            if (st == kWatchFree) return false;
            if (st == kWatchFailed) {
                failed = true;
                logf("[pe] no se pudo enganchar +%#x (%s)", pc_rva, label ? label : "sin nombre");
                return false;
            }
            watched = true;
        }
        if (!__atomic_load_n(&orig, __ATOMIC_ACQUIRE)) {
            if (watch_state(fn) == kWatchFailed) {
                failed = true;
                logf("[pe] fallo el enganche de +%#x (%s)", pc_rva, label ? label : "sin nombre");
                return false;
            }
            if (const uint64_t o = watch_original(fn)) {
                __atomic_store_n(&orig, o, __ATOMIC_RELEASE);
                if (label) logf("[pe] %s", label);
                return true;
            }
        }
        return false;
    }

    uint64_t trampoline() const {
        if (const uint64_t o = __atomic_load_n(&orig, __ATOMIC_ACQUIRE)) return o;
        uint64_t fn = __atomic_load_n(&ps5_fn, __ATOMIC_ACQUIRE);
        if (!fn) fn = resolve_ps5();
        return fn ? watch_original(fn) : 0;
    }

    uint64_t target() const {
        if (const uint64_t o = trampoline()) return o;
        const uint64_t fn = __atomic_load_n(&ps5_fn, __ATOMIC_ACQUIRE);
        return fn ? fn : resolve_ps5();
    }
};

}
}
