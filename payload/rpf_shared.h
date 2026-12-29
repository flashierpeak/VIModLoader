#pragma once
#include <stdint.h>

#define RPF_MAGIC        0x52504639u
#define RPF_MAX_PEND     64u
#define RPF_MAX_BUSY     8u
#define RPF_MAX_ADDONS   16u
#define RPF_PATH_MAX     256u
#define RPF_MOD_PFX_MAX  32u
#define RPF_DATA_SIZE    0x1c00u
#define RPF_LOG_SIZE     4304u

#define RPF_DIR          "/data/GTAVI-MODS/rpf"
#define RPF_MOD_PREFIX   RPF_DIR "/"
#define RPF_MOD_PFX_LEN  (sizeof(RPF_MOD_PREFIX) - 1u)
#define RPF_APP0_PREFIX  "/app0/"
#define RPF_APP0_PFX_LEN (sizeof(RPF_APP0_PREFIX) - 1u)

struct RpfPendRead {
    uint64_t batch, ptr, file_off, size;
    uint32_t fd, used;
};
_Static_assert(sizeof(struct RpfPendRead) == 40, "RpfPendRead");

struct RpfStrings {
    char mod_prefix[RPF_MOD_PFX_MAX];
    char app0_prefix[8];
    char idb_dir[24];
    char story_pfx[12];
    char pack_pfx[8];
    char log_pfx[8];
    char pad[4];
};
_Static_assert(sizeof(struct RpfStrings) == 96, "RpfStrings");

struct RpfState {
    uint32_t magic, addon_ran, fix_calls, fix_redir, rg_calls, cat_blocks;
    uint32_t log_head, log_lock, log_seen, rg_logs, cat_logs, addon_count;
    uint32_t addon_hashes[RPF_MAX_ADDONS];
    uint32_t gdev_logs, grpf_logs, pred_logs, reserved0;
    uint64_t busy[RPF_MAX_BUSY];
    uint32_t pend_lock, pend_cnt, tile_logs, mod_prefix_len;
    struct RpfStrings str;
    struct RpfPendRead pend[RPF_MAX_PEND];
    char log_buf[RPF_LOG_SIZE];
};
_Static_assert(sizeof(struct RpfState) == RPF_DATA_SIZE, "RpfState");
