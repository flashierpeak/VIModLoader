#include "../../payload/head.h"
#include "../../payload/blob/keys.h"
#include "mod_keys.h"
#include "../pe/signals.h"
#include "../pe/loader.h"
#include "../pe/pc_absent.h"
#include "../pe/thread.h"
#include "port_mount.h"
#include "host_loose.h"
#include "diskread.h"
#include "loose.h"
#include "original.h"
#include "sheets.h"

extern "C" __attribute__((visibility("hidden"))) VpHead g_head;
namespace vp { void dll_pages(); void loose_files(); void loose_early(); void loose_watch(); void loose_asked(); void sheet_search(); void mod_page(); uint32_t loose_before(uint32_t); }

#define VP_PORT_EARLY start_loose
#ifndef VP_LOOSE_MORE_ADDS
#define VP_LOOSE_MORE_ADDS 0
#endif
#ifndef VP_LOOSE_WIDE_ADDS
#define VP_LOOSE_WIDE_ADDS 0
#endif
static void start_loose() {
    static const uint64_t kMoreAdds[] = {VP_LOOSE_MORE_ADDS}, kWideAdds[] = {VP_LOOSE_WIDE_ADDS};
    vp::loose_install({VP_LOOSE_RAW, VP_LOOSE_GET_ENTRY, VP_LOOSE_MODULES, VP_LOOSE_MANAGER, VP_LOOSE_HANDLES, VP_LOOSE_RESOURCES, VP_LOOSE_ORDER,
                       VP_LOOSE_CAN_DROP, VP_LOOSE_DROP, VP_LOOSE_USES, VP_LOOSE_STORE_ADD, VP_LOOSE_CLIP_ADD, VP_LOOSE_ENLIST, kMoreAdds, static_cast<int>(sizeof kMoreAdds / sizeof *kMoreAdds), kWideAdds,
                       static_cast<int>(sizeof kWideAdds / sizeof *kWideAdds)});
    vp::disk_install({VP_LOOSE_GET_DEVICE, VP_LOOSE_DISK_READ, VP_LOOSE_BATCH_BEGUN, VP_LOOSE_BATCH_DONE});
    vp::loose_early();
    vp::host_set_early(&vp::loose_early);
}

static int DllMain(void*, unsigned int, void*) {
    vp::pe::threads_install(reinterpret_cast<vp::pe::Sysarch>(g_head.sysarch));
    vp::pe::signals_install(reinterpret_cast<vp::pe::SigActionFn>(g_head.sigaction), VP_LOOSE_GET_DEVICE, reinterpret_cast<uint64_t>(&g_head));
    vp::pe::pc_absent_install(reinterpret_cast<vp::pe::MapFn>(g_head.map));
    vp::modkeys::start();
    vp::keys_set_routes(vp::modkeys::routes());
    return vp::pe::load_mods(g_head.dll_room ? reinterpret_cast<uint8_t*>(&g_head) + g_head.dll_room : nullptr, g_head.dll_room_size);
}
static void vp_port_scripts() {
    vp::original_install({VP_LOOSE_PACKS, VP_LOOSE_MODULES, VP_LOOSE_HANDLES, &vp::loose_before});
    vp::sheets_install(VP_LOOSE_SHEETS);
    vp::script_start(&vp::loose_files);
    vp::script_start(&vp::loose_watch);
    vp::script_start(&vp::loose_asked);
    vp::script_start(&vp::sheet_search);
    vp::script_start(&vp::dll_pages);
    vp::script_start(&vp::mod_page, true);
}
