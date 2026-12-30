#pragma once
#ifdef MODS_FOLDER
#include <dirent.h>
#include <ps5/kernel.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "rpf_shared.h"
#include "rpf_hooks_bin.h"
#include "../game/01.003.001/host_rpf.h"

_Static_assert(GAME_01003001_CODE_SLACK_END - GAME_01003001_CODE_SLACK_BEGIN >= 0x1000ull, "code_slack");
_Static_assert(GAME_01003001_CODE_SLACK_END <= GAME_HOME + RPF_RVA_CODE_BASE, "code_slack overlap");
_Static_assert(GAME_01003001_DATA_SLACK_END - GAME_01003001_DATA_SLACK_BEGIN >= 0x400ull, "data_slack");
_Static_assert(GAME_01003001_DATA_SLACK_END <= GAME_HOME + RPF_RVA_DATA_BASE, "data_slack overlap");
_Static_assert(RPF_RVA_DATA_BASE + RPF_DATA_ROOM <= RPF_RVA_DATA_END, "data_slack end");
_Static_assert(sizeof(struct RpfState) == RPF_DATA_ROOM, "RpfState size");
_Static_assert(sizeof(kRpfHooksBin) <= RPF_CODE_ROOM, "kRpfHooksBin room");

enum {
    RPF_ENT_FIXPATH = 0x00, RPF_ENT_RUNGROUP = 0x08, RPF_ENT_SETCAT0 = 0x10,
    RPF_ENT_SETCAT1 = 0x18, RPF_ENT_SETCAT2 = 0x20, RPF_ENT_SETCAT3 = 0x28,
    RPF_ENT_GETDEVICE = 0x30, RPF_ENT_BATCHREAD = 0x38, RPF_ENT_ISCOMPLETE = 0x40,
    RPF_ENT_SUBMIT = 0x48,
};
#define RPF_WAIT_MS 15000u

static int g_rpf_pid = -1, g_rpf_done;
static uint64_t g_rpf_base, g_rpf_log_seen;
static uint32_t g_rpf_last_fc = 0xffffffffu, g_rpf_last_rd = 0xffffffffu;

static int rpfmod_active(int pid) { return g_rpf_pid == pid && g_rpf_done == 1; }
static int rpfmod_has_dir(void) { return is_folder(RPF_DIR); }

static void rpfmod_reset(void) {
    g_rpf_pid = -1, g_rpf_done = 0, g_rpf_base = 0, g_rpf_log_seen = 0;
    g_rpf_last_fc = g_rpf_last_rd = 0xffffffffu;
}

struct RpfStateHead {
    uint32_t magic, addon_ran, fix_calls, fix_redir, rg_calls, cat_blocks;
    uint32_t log_head, log_lock, log_seen, rg_logs, cat_logs, addon_count;
};
_Static_assert(sizeof(struct RpfStateHead) == offsetof(struct RpfState, addon_hashes), "RpfStateHead");

static void rpfmod_drain_log(int pid) {
    if (!rpfmod_active(pid)) return;
    const uint64_t st_va = g_rpf_base + RPF_RVA_DATA_BASE;
    struct RpfStateHead st;
    if (mem_read(pid, st_va, &st, sizeof st) || st.magic != RPF_MAGIC) return;
    if (st.fix_calls != g_rpf_last_fc || st.fix_redir != g_rpf_last_rd) {
        g_rpf_last_fc = st.fix_calls, g_rpf_last_rd = st.fix_redir;
        printf("[rpfmod] stats: fix_calls=%u fix_redir=%u rg_calls=%u cat_blocks=%u log_head=%u\n",
               st.fix_calls, st.fix_redir, st.rg_calls, st.cat_blocks, st.log_head);
    }
    if ((uint64_t)st.log_head <= g_rpf_log_seen) return;
    mem_drain_ring(pid, st_va + offsetof(struct RpfState, log_buf), RPF_LOG_SIZE, st.log_head, &g_rpf_log_seen, say_raw);
    say_keep();
}

static uint32_t rpf_joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) {
        uint8_t c = (uint8_t)*s;
        if (c >= 'A' && c <= 'Z') c = (uint8_t)(c + 32);
        h += c, h += h << 10, h ^= h >> 6;
    }
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}

static void rpf_scan_addons(struct RpfState* st) {
    st->addon_count = 0;
    char pdir[256];
    snprintf(pdir, sizeof pdir, "%s/pack", RPF_DIR);
    DIR* const d = opendir(pdir);
    if (!d) return;
    for (struct dirent* e; (e = readdir(d)) && st->addon_count < RPF_MAX_ADDONS;) {
        if (e->d_name[0] == '.') continue;
        char s2[512];
        struct stat sb;
        snprintf(s2, sizeof s2, "%s/%s/setup2.xml", pdir, e->d_name);
        if (stat(s2, &sb) == 0 && S_ISREG(sb.st_mode)) {
            const uint32_t h = rpf_joaat(e->d_name);
            st->addon_hashes[st->addon_count++] = h;
            printf("[rpfmod] pack detectado: %s (0x%08x)\n", e->d_name, h);
        }
    }
    closedir(d);
}

static void rpf_init_state(struct RpfState* st) {
    memset(st, 0, sizeof *st);
    st->magic = RPF_MAGIC;
    st->mod_prefix_len = (uint32_t)RPF_MOD_PFX_LEN;
    snprintf(st->str.mod_prefix, sizeof st->str.mod_prefix, "%s", RPF_MOD_PREFIX);
    snprintf(st->str.app0_prefix, sizeof st->str.app0_prefix, "%s", RPF_APP0_PREFIX);
    snprintf(st->str.idb_dir, sizeof st->str.idb_dir, "%s", "/data/itemdatabase/");
    snprintf(st->str.story_pfx, sizeof st->str.story_pfx, "%s", "story000:");
    snprintf(st->str.pack_pfx, sizeof st->str.pack_pfx, "%s", "pack");
    snprintf(st->str.log_pfx, sizeof st->str.log_pfx, "%s", "[rpf] ");
    rpf_scan_addons(st);
}

static int rpf_wait_or_stop(uint64_t born_ms, uint64_t cur_ms, const char* why, uint64_t base) {
    if (cur_ms - born_ms > RPF_WAIT_MS) {
        g_rpf_done = -1;
        printf("[rpfmod] %s (base=0x%llx)\n", why, (unsigned long long)base);
    }
    return 0;
}

struct RpfDetour { uint64_t rva; uint32_t ent; size_t len; const uint8_t* orig; uint8_t patch[12]; };

static int rpf_prologues_match(int pid, uint64_t base, const struct RpfDetour* detours, int count) {
    for (int i = 0; i < count; i++) {
        uint8_t cur[12];
        if (mem_read(pid, base + detours[i].rva, cur, detours[i].len) || memcmp(cur, detours[i].orig, detours[i].len))
            return 0;
    }
    return 1;
}

static int rpfmod_try_patch(int pid, uint64_t born_ms, uint64_t cur_ms) {
    if (pid != g_rpf_pid) rpfmod_reset(), g_rpf_pid = pid;
    if (g_rpf_done != 0) return g_rpf_done;
    if (g_game && g_game->number != 1003001) return g_rpf_done = -1;
    if (!rpfmod_has_dir()) return printf("[rpfmod] sin carpeta " RPF_DIR ", inactivo\n"), g_rpf_done = -1;

    const uint64_t base = (uint64_t)kernel_dynlib_mapbase_addr(pid, 0);
    if (base < GAME_HOME || base >= GAME_LIMIT || (base & (GAME_PAGE - 1)))
        return rpf_wait_or_stop(born_ms, cur_ms, "sin base valida tras 15s", base);

    static const uint8_t kSigOrig[3] = {0x41, 0x89, 0xf6};
    static const uint8_t kSigOff[3]  = {0x45, 0x31, 0xf6};

    uint8_t sig[3] = {0};
    if (mem_read(pid, base + RPF_RVA_SIG_PATCH, sig, sizeof sig))
        return rpf_wait_or_stop(born_ms, cur_ms, "mem_read fallo en .text", base);
    if (all_zero(sig, sizeof sig))
        return rpf_wait_or_stop(born_ms, cur_ms, ".text oculto (ceros)", base);
    if (memcmp(sig, kSigOff, sizeof sig) == 0) {
        uint32_t magic = 0;
        if (mem_read(pid, base + RPF_RVA_DATA_BASE, &magic, sizeof magic) == 0 && magic == RPF_MAGIC)
            return g_rpf_base = base, printf("[rpfmod] ya estaba parcheado en base=0x%llx\n", (unsigned long long)base), g_rpf_done = 1;
        return printf("[rpfmod] sig ya en 0 pero sin RPF_MAGIC (0x%08x)\n", magic), g_rpf_done = -1;
    }
    if (memcmp(sig, kSigOrig, sizeof sig) != 0)
        return printf("[rpfmod] bytes inesperados en sig: %02x %02x %02x\n", sig[0], sig[1], sig[2]), g_rpf_done = -1;
    if (!physical_page_mode(pid, (base + RPF_RVA_SIG_PATCH) & ~(GAME_PAGE - 1), MEM_XO_CODE))
        return printf("[rpfmod] physical_page fallo en .text (base=0x%llx)\n", (unsigned long long)base), g_rpf_done = -1;

    static const uint8_t kFixOrig[] = {RPF_PRO_FIXPATH}, kRgOrig[] = {RPF_PRO_RUNGROUP}, kCatOrig[] = {RPF_PRO_SETCAT};
    static const uint8_t kGdOrig[] = {RPF_PRO_GETDEVICE}, kBrOrig[] = {RPF_PRO_BATCHREAD}, kIcOrig[] = {RPF_PRO_ISCOMPLETE}, kSubOrig[] = {RPF_PRO_SUBMIT};

    struct RpfDetour detours[] = {
        {RPF_RVA_FIXPATH,    RPF_ENT_FIXPATH,    sizeof kFixOrig, kFixOrig, {0}},
        {RPF_RVA_RUNGROUP,   RPF_ENT_RUNGROUP,   sizeof kRgOrig,  kRgOrig,  {0}},
        {RPF_RVA_SETCAT0,    RPF_ENT_SETCAT0,    sizeof kCatOrig, kCatOrig, {0}},
        {RPF_RVA_SETCAT1,    RPF_ENT_SETCAT1,    sizeof kCatOrig, kCatOrig, {0}},
        {RPF_RVA_SETCAT2,    RPF_ENT_SETCAT2,    sizeof kCatOrig, kCatOrig, {0}},
        {RPF_RVA_SETCAT3,    RPF_ENT_SETCAT3,    sizeof kCatOrig, kCatOrig, {0}},
        {RPF_RVA_GETDEVICE,  RPF_ENT_GETDEVICE,  sizeof kGdOrig,  kGdOrig,  {0}},
        {RPF_RVA_BATCHREAD,  RPF_ENT_BATCHREAD,  sizeof kBrOrig,  kBrOrig,  {0}},
        {RPF_RVA_ISCOMPLETE, RPF_ENT_ISCOMPLETE, sizeof kIcOrig,  kIcOrig,  {0}},
        {RPF_RVA_SUBMIT,     RPF_ENT_SUBMIT,     sizeof kSubOrig, kSubOrig, {0}},
    };
    const int ndetours = (int)(sizeof detours / sizeof detours[0]);

    const uint64_t code_va = base + RPF_RVA_CODE_BASE;
    for (int i = 0; i < ndetours; i++) {
        memset(detours[i].patch, 0x90, sizeof detours[i].patch);
        if (make_jmp(detours[i].patch, base + detours[i].rva, code_va + detours[i].ent))
            return printf("[rpfmod] salto fuera de alcance en detour %d\n", i), g_rpf_done = -1;
    }

    static struct RpfState init_st;
    rpf_init_state(&init_st);

    if (!rpf_prologues_match(pid, base, detours, ndetours))
        return printf("[rpfmod] prologos no coinciden con 01.003.001\n"), g_rpf_done = -1;

    if (kill(pid, SIGSTOP) != 0)
        return printf("[rpfmod] no pude parar el proceso para parchear\n"), g_rpf_done = -1;
    usleep(5000);

    if (mem_read(pid, base + RPF_RVA_SIG_PATCH, sig, sizeof sig) || memcmp(sig, kSigOrig, sizeof sig) ||
        !rpf_prologues_match(pid, base, detours, ndetours)) {
        kill(pid, SIGCONT);
        return printf("[rpfmod] prologos cambiaron antes de parchear\n"), g_rpf_done = -1;
    }

    int step = 1, sig_attempted = 0, detours_attempted = 0;
    int err = mem_write_verify(pid, base + RPF_RVA_DATA_BASE, &init_st, sizeof init_st, MEM_SAFE);
    if (!err) step = 2, err = mem_write_verify(pid, code_va, kRpfHooksBin, sizeof kRpfHooksBin, MEM_XO_CODE);
    if (!err) step = 3, sig_attempted = 1, err = mem_write_verify(pid, base + RPF_RVA_SIG_PATCH, kSigOff, sizeof kSigOff, MEM_XO_CODE);
    for (int i = 0; i < ndetours && !err; i++) {
        step = 10 + i, detours_attempted = i + 1;
        err = mem_write_verify(pid, base + detours[i].rva, detours[i].patch, detours[i].len, MEM_XO_CODE);
    }

    if (err) {
        int rb_err = 0;
        for (int i = detours_attempted - 1; i >= 0; i--)
            rb_err += mem_write_verify(pid, base + detours[i].rva, detours[i].orig, detours[i].len, MEM_XO_CODE) != 0;
        if (sig_attempted)
            rb_err += mem_write_verify(pid, base + RPF_RVA_SIG_PATCH, kSigOrig, sizeof kSigOrig, MEM_XO_CODE) != 0;
        const uint32_t zero_magic = 0;
        rb_err += mem_write_verify(pid, base + RPF_RVA_DATA_BASE, &zero_magic, sizeof zero_magic, MEM_SAFE) != 0;
        kill(pid, SIGCONT);
        printf("[rpfmod] FALLO en paso %d (err=%d, rollback_errs=%d, base=0x%llx)\n", step, err, rb_err, (unsigned long long)base);
        return g_rpf_done = -1;
    }

    kill(pid, SIGCONT);
    g_rpf_base = base, g_rpf_done = 1;
    printf("[rpfmod] OK 01.003.001 parcheado en t=%llu ms (base=0x%llx, blob=%zu B)\n",
           (unsigned long long)(cur_ms - born_ms), (unsigned long long)base, sizeof kRpfHooksBin);
    return 1;
}
#else
static inline int rpfmod_active(int pid) { (void)pid; return 0; }
static inline int rpfmod_has_dir(void) { return 0; }
static inline int rpfmod_try_patch(int pid, uint64_t b, uint64_t c) { (void)pid; (void)b; (void)c; return -1; }
static inline void rpfmod_drain_log(int pid) { (void)pid; }
static inline void rpfmod_reset(void) {}
#endif
