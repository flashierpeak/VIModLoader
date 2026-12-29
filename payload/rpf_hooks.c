#include <stddef.h>
#include <stdint.h>
#include "host_rpf.h"
#include "rpf_shared.h"

#define RPF_HASH_TRIGGER_PACK    0x5B5EEFFEu
#define RPF_HASH_GROUP_DEFAULT   0x22AD50C6u
#define RPF_HASH_GROUP_STARTUP   0x5BF6578Fu

#define RPF_PMGR_COUNT_OFF       0x0Cull
#define RPF_PMGR_ARRAY_OFF       0x10ull
#define RPF_PACK_ENTRY_STRIDE    0x200ull
#define RPF_PACK_ENTRY_HASH_OFF  0x140u
#define RPF_PMGR_MAX_ENTRIES     128u

#define RPF_SLOT_ACTIVE_NAME_OFF 0x42u
#define RPF_SLOT_ACTIVE_FILE_OFF 0xC50u
#define RPF_LOAD_NEXT_NAME_OFF   0x22u
#define RPF_LOAD_TAKEAWAY0_OFF   0xC24u
#define RPF_LOAD_TAKEAWAY1_OFF   0xC25u

#define RPF_BATCH_STATUS_OFF     0x18u
#define RPF_BATCH_DONE           2ull
#define RPF_AMM_VA_MIN           0x0000040000000000ull
#define RPF_MIN_FD               3ull
#define RPF_MAX_FD               0x100000ull
#define RPF_USER_VA_MIN          0x10000ull
#define RPF_SUBMIT_CHUNK         16u
#define RPF_SUBMIT_SPIN_MAX      100000000u

#define RPF_STR1(...) #__VA_ARGS__
#define RPF_STR(...)  RPF_STR1(__VA_ARGS__)
#define RPF_TAG(a, b, c, d) \
    ((uint32_t)(uint8_t)(a) | ((uint32_t)(uint8_t)(b) << 8) | ((uint32_t)(uint8_t)(c) << 16) | ((uint32_t)(uint8_t)(d) << 24))

extern struct RpfState g_rpf_state __attribute__((visibility("hidden")));
extern uint64_t g_pack_mgr_ptr __attribute__((visibility("hidden")));
extern uint8_t g_fiDeviceLocal[] __attribute__((visibility("hidden")));
extern int plt_sceKernelStat(const char* path, void* st) __attribute__((visibility("hidden")));
extern int64_t plt_sceKernelPread(int fd, void* buf, size_t nbytes, int64_t offset) __attribute__((visibility("hidden")));

extern char* tramp_fixpath(char* out, const char* in) __attribute__((visibility("hidden")));
extern void* tramp_getdevice(const char* path, int readOnly) __attribute__((visibility("hidden")));
extern uint8_t tramp_batchread(void* dev, void* batch, uint64_t handle, uint64_t file_off, uint8_t* dst, uint64_t dst_off, uint64_t size) __attribute__((visibility("hidden")));
extern uint8_t tramp_submit(void* dev, void* batch) __attribute__((visibility("hidden")));
extern uint8_t tramp_rungroup(uint64_t mgr, uint8_t* entry, uint32_t* group) __attribute__((visibility("hidden")));
extern uint8_t tramp_setcat0(uint8_t* slot, uint8_t* load) __attribute__((visibility("hidden")));
extern uint8_t tramp_setcat1(uint8_t* slot, uint8_t* load) __attribute__((visibility("hidden")));
extern uint8_t tramp_setcat2(uint8_t* slot, uint8_t* load) __attribute__((visibility("hidden")));
extern uint8_t tramp_setcat3(uint8_t* slot, uint8_t* load) __attribute__((visibility("hidden")));

__asm__(
    ".section .text.head,\"ax\",@progbits\n"
    ".globl rpf_head\n.hidden rpf_head\n"
    "rpf_head:\n"
    "  jmp hkFixPath\n       .balign 8, 0x90\n"
    "  jmp hkRunGroup\n      .balign 8, 0x90\n"
    "  jmp hkSetCat0\n       .balign 8, 0x90\n"
    "  jmp hkSetCat1\n       .balign 8, 0x90\n"
    "  jmp hkSetCat2\n       .balign 8, 0x90\n"
    "  jmp hkSetCat3\n       .balign 8, 0x90\n"
    "  jmp hkGetDevice\n     .balign 8, 0x90\n"
    "  jmp hkAprBatchRead\n  .balign 8, 0x90\n"
    "  jmp hkIsComplete\n    .balign 8, 0x90\n"
    "  jmp hkSubmitBatch\n   .balign 16, 0x90\n"
    ".globl tramp_fixpath\n.hidden tramp_fixpath\ntramp_fixpath:\n"
    "  .byte " RPF_STR(RPF_PRO_FIXPATH) "\n  jmp fn_fixpath_cont\n  .balign 16, 0x90\n"
    ".globl tramp_rungroup\n.hidden tramp_rungroup\ntramp_rungroup:\n"
    "  .byte " RPF_STR(RPF_PRO_RUNGROUP) "\n  jmp fn_rungroup_cont\n  .balign 16, 0x90\n"
    ".globl tramp_setcat0\n.hidden tramp_setcat0\ntramp_setcat0:\n"
    "  .byte " RPF_STR(RPF_PRO_SETCAT) "\n  jmp fn_setcat0_cont\n  .balign 16, 0x90\n"
    ".globl tramp_setcat1\n.hidden tramp_setcat1\ntramp_setcat1:\n"
    "  .byte " RPF_STR(RPF_PRO_SETCAT) "\n  jmp fn_setcat1_cont\n  .balign 16, 0x90\n"
    ".globl tramp_setcat2\n.hidden tramp_setcat2\ntramp_setcat2:\n"
    "  .byte " RPF_STR(RPF_PRO_SETCAT) "\n  jmp fn_setcat2_cont\n  .balign 16, 0x90\n"
    ".globl tramp_setcat3\n.hidden tramp_setcat3\ntramp_setcat3:\n"
    "  .byte " RPF_STR(RPF_PRO_SETCAT) "\n  jmp fn_setcat3_cont\n  .balign 16, 0x90\n"
    ".globl tramp_getdevice\n.hidden tramp_getdevice\ntramp_getdevice:\n"
    "  .byte " RPF_STR(RPF_PRO_GETDEVICE) "\n  jmp fn_getdevice_cont\n  .balign 16, 0x90\n"
    ".globl tramp_batchread\n.hidden tramp_batchread\ntramp_batchread:\n"
    "  .byte " RPF_STR(RPF_PRO_BATCHREAD) "\n  jmp fn_batchread_cont\n  .balign 16, 0x90\n"
    ".globl tramp_submit\n.hidden tramp_submit\ntramp_submit:\n"
    "  .byte " RPF_STR(RPF_PRO_SUBMIT) "\n  jmp fn_submit_cont\n  .balign 16, 0x90\n"
    ".previous\n"
);

typedef uint8_t (*SetCatFn)(uint8_t* slot, uint8_t* load);

static inline int is_user_ptr(uint64_t p) { return p >= RPF_USER_VA_MIN && !(p >> 47); }
static inline char to_low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static inline void spin_acquire(uint32_t* lock) {
    while (__atomic_exchange_n(lock, 1u, __ATOMIC_ACQUIRE) != 0u) __asm__ volatile("pause" ::: "memory");
}
static inline void spin_release(uint32_t* lock) { __atomic_store_n(lock, 0u, __ATOMIC_RELEASE); }

static size_t my_strnlen(const char* s, size_t maxn) {
    size_t n = 0;
    while (n < maxn && s[n]) n++;
    return n;
}
static int my_strieq(const char* a, const char* b) {
    while (*a && to_low(*a) == to_low(*b)) a++, b++;
    return to_low(*a) == to_low(*b);
}
static int starts_with(const char* s, const char* pfx, int ci) {
    if (!s || !pfx || !*pfx) return 0;
    for (; *pfx; s++, pfx++)
        if (ci ? to_low(*s) != to_low(*pfx) : *s != *pfx) return 0;
    return 1;
}
static int has_rpf_ext(const char* s, size_t len) {
    return len >= 4 && s[len - 4] == '.' &&
           to_low(s[len - 3]) == 'r' && to_low(s[len - 2]) == 'p' && to_low(s[len - 1]) == 'f';
}
static int has_substr4(const char* s, uint32_t tag) {
    const char c0 = (char)(tag & 0xffu), c1 = (char)((tag >> 8) & 0xffu);
    const char c2 = (char)((tag >> 16) & 0xffu), c3 = (char)((tag >> 24) & 0xffu);
    for (size_t i = 0; s[i] && s[i + 1] && s[i + 2] && s[i + 3]; i++)
        if (to_low(s[i]) == c0 && to_low(s[i + 1]) == c1 && to_low(s[i + 2]) == c2 && to_low(s[i + 3]) == c3) return 1;
    return 0;
}

struct LogBuf {
    char buf[256];
    char *p, *end;
};
static void log_ch(struct LogBuf* lb, char c) { if (lb->p < lb->end) *lb->p++ = c; }
static void log_str(struct LogBuf* lb, const char* s) { while (lb->p < lb->end && *s) *lb->p++ = *s++; }
static void log_hex32(struct LogBuf* lb, uint32_t v) {
    for (int shift = 28; shift >= 0 && lb->p < lb->end; shift -= 4) {
        uint32_t d = (v >> shift) & 0xFu;
        *lb->p++ = (char)(d < 10 ? ('0' + d) : ('A' + d - 10));
    }
}
static void log_tag(struct LogBuf* lb, uint32_t tag) {
    for (int i = 0; i < 4; i++) {
        char c = (char)((tag >> (i * 8)) & 0xffu);
        if (c) log_ch(lb, c);
    }
}
static void log_begin(struct LogBuf* lb, struct RpfState* st, uint32_t tag) {
    lb->p = lb->buf;
    lb->end = lb->buf + sizeof(lb->buf) - 1;
    log_str(lb, st->str.log_pfx);
    log_tag(lb, tag);
    log_ch(lb, ' ');
}
static void log_flush(struct LogBuf* lb, struct RpfState* st) {
    *lb->p++ = '\n';
    size_t len = (size_t)(lb->p - lb->buf);
    spin_acquire(&st->log_lock);
    uint32_t head = st->log_head;
    for (size_t i = 0; i < len; i++) st->log_buf[head++ % RPF_LOG_SIZE] = lb->buf[i];
    __atomic_store_n(&st->log_head, head, __ATOMIC_RELEASE);
    spin_release(&st->log_lock);
}
static void log_tag_str(struct RpfState* st, uint32_t tag, const char* s) {
    struct LogBuf lb;
    log_begin(&lb, st, tag);
    log_str(&lb, s);
    log_flush(&lb, st);
}
static void log_tag_hex2(struct RpfState* st, uint32_t tag, uint32_t v1, uint32_t v2) {
    struct LogBuf lb;
    log_begin(&lb, st, tag);
    log_hex32(&lb, v1);
    log_ch(&lb, ' ');
    log_hex32(&lb, v2);
    log_flush(&lb, st);
}

static const char* idb_leaf(const struct RpfState* st, const char* s) {
    if (!s) return NULL;
    size_t n = 0;
    while (n < RPF_PATH_MAX && s[n] && s[n] != ':') n++;
    if (n >= RPF_PATH_MAX || s[n] != ':') return NULL;
    s += n + 1;
    if (!starts_with(s, st->str.idb_dir, 1)) return NULL;
    const char* leaf = s + my_strnlen(st->str.idb_dir, sizeof(st->str.idb_dir));
    return *leaf ? leaf : NULL;
}
static int is_addon_pack_dir(const struct RpfState* st, const char* rel, size_t rlen) {
    return rlen > 5 && starts_with(rel, st->str.pack_pfx, 1) && (rel[4] == '/' || rel[4] == '\\');
}
static int is_addon_hash(const struct RpfState* st, uint32_t h) {
    uint32_t n = st->addon_count > RPF_MAX_ADDONS ? RPF_MAX_ADDONS : st->addon_count;
    for (uint32_t i = 0; i < n; i++)
        if (st->addon_hashes[i] == h) return 1;
    return 0;
}

static const char* strip_app0_rel(const struct RpfState* st, const char* path, size_t* out_len) {
    if (!starts_with(path, st->str.app0_prefix, 0)) return NULL;
    const char* rel = path + RPF_APP0_PFX_LEN;
    while (*rel == '/' || *rel == '\\') rel++;
    size_t rlen = my_strnlen(rel, RPF_PATH_MAX);
    if (!rlen || rlen >= RPF_PATH_MAX) return NULL;
    *out_len = rlen;
    return rel;
}

static size_t resolve_mod_path(const struct RpfState* st, const char* rel, size_t rlen, char out_cand[RPF_PATH_MAX]) {
    if ((rel[rlen - 1] == '/' || rel[rlen - 1] == '\\') && !is_addon_pack_dir(st, rel, rlen)) return 0;
    size_t pfx_len = st->mod_prefix_len;
    if (!pfx_len || pfx_len >= RPF_MOD_PFX_MAX) return 0;
    if (rlen >= RPF_PATH_MAX || pfx_len >= RPF_PATH_MAX - rlen) return 0;
    size_t total = pfx_len + rlen;
    for (size_t i = 0; i < pfx_len; i++) out_cand[i] = st->str.mod_prefix[i];
    int has_upper = 0;
    for (size_t i = 0; i < rlen; i++) {
        char c = rel[i] == '\\' ? '/' : rel[i];
        if (c >= 'A' && c <= 'Z') has_upper = 1;
        out_cand[pfx_len + i] = c;
    }
    out_cand[total] = '\0';

    uint8_t stat_buf[256];
    if (plt_sceKernelStat(out_cand, stat_buf) == 0) return total;
    if (has_upper) {
        for (size_t i = 0; i < rlen; i++) out_cand[pfx_len + i] = to_low(out_cand[pfx_len + i]);
        if (plt_sceKernelStat(out_cand, stat_buf) == 0) return total;
    }
    return 0;
}

static void maybe_log_app0(struct RpfState* st, const char* rel, size_t rlen, int match_dlcl, uint32_t cap) {
    if (__atomic_load_n(&st->log_seen, __ATOMIC_RELAXED) >= cap) return;
    if (!has_rpf_ext(rel, rlen) && !is_addon_pack_dir(st, rel, rlen) &&
        !has_substr4(rel, RPF_TAG('s', 'e', 't', 'u')) &&
        !(match_dlcl && has_substr4(rel, RPF_TAG('d', 'l', 'c', 'l')))) return;
    if (__atomic_fetch_add(&st->log_seen, 1u, __ATOMIC_RELAXED) < cap)
        log_tag_str(st, RPF_TAG('A', 'P', 'P', '0'), rel);
}

char* hkFixPath(char* out, const char* in) {
    if (!is_user_ptr((uintptr_t)out)) return out;
    if (!is_user_ptr((uintptr_t)in)) { out[0] = '\0'; return out; }
    char* ret = tramp_fixpath(out, in);
    struct RpfState* st = &g_rpf_state;
    if (ret != out || !out[0]) return ret;

    if (__atomic_fetch_add(&st->fix_calls, 1u, __ATOMIC_RELAXED) < 30u)
        log_tag_str(st, RPF_TAG('F', 'I', 'X', 'P'), out);

    size_t rlen = 0;
    const char* rel = strip_app0_rel(st, out, &rlen);
    if (rel) {
        char cand[RPF_PATH_MAX];
        size_t total = resolve_mod_path(st, rel, rlen, cand);
        if (total > 0) {
            for (size_t i = 0; i <= total; i++) out[i] = cand[i];
            if (__atomic_fetch_add(&st->fix_redir, 1u, __ATOMIC_RELAXED) < 120u)
                log_tag_str(st, RPF_TAG('R', 'E', 'D', 'R'), cand + st->mod_prefix_len);
            return ret;
        }
        maybe_log_app0(st, rel, rlen, 1, 60u);
    }
    return ret;
}

static uint8_t* find_pack_entry(uint64_t list_ptr, uint32_t want_hash) {
    if (!is_user_ptr(list_ptr)) return NULL;
    uint32_t cnt = *(const uint32_t*)(uintptr_t)(list_ptr + RPF_PMGR_COUNT_OFF);
    uint64_t arr = *(const uint64_t*)(uintptr_t)(list_ptr + RPF_PMGR_ARRAY_OFF);
    if (!cnt || cnt > RPF_PMGR_MAX_ENTRIES || !is_user_ptr(arr)) return NULL;
    for (uint32_t i = 0; i < cnt; i++) {
        uint8_t* e = (uint8_t*)(uintptr_t)(arr + (uint64_t)i * RPF_PACK_ENTRY_STRIDE);
        if (*(const uint32_t*)(e + RPF_PACK_ENTRY_HASH_OFF) == want_hash) return e;
    }
    return NULL;
}

uint8_t hkRunGroup(uint64_t mgr, uint8_t* entry, uint32_t* group) {
    struct RpfState* st = &g_rpf_state;
    __atomic_fetch_add(&st->rg_calls, 1u, __ATOMIC_RELAXED);

    uint32_t pack = entry ? *(const uint32_t*)(entry + RPF_PACK_ENTRY_HASH_OFF) : 0u;
    uint32_t g = group ? *group : 0u;

    if (pack == RPF_HASH_TRIGGER_PACK && g == RPF_HASH_GROUP_DEFAULT) {
        uint32_t expected = 0u;
        if (__atomic_compare_exchange_n(&st->addon_ran, &expected, 1u, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
            uint32_t cnt = st->addon_count > RPF_MAX_ADDONS ? RPF_MAX_ADDONS : st->addon_count;
            for (uint32_t i = 0; i < cnt; i++) {
                uint32_t ah = st->addon_hashes[i];
                if (!ah) continue;
                uint8_t* w = find_pack_entry(mgr, ah);
                if (!w) w = find_pack_entry(g_pack_mgr_ptr, ah);
                struct LogBuf lb;
                log_begin(&lb, st, RPF_TAG('A', 'D', 'D', 'N'));
                log_hex32(&lb, ah);
                log_ch(&lb, ' ');
                if (w) {
                    uint32_t g_start = RPF_HASH_GROUP_STARTUP, g_def = RPF_HASH_GROUP_DEFAULT;
                    uint8_t r1 = tramp_rungroup(mgr, w, &g_start);
                    uint8_t r2 = tramp_rungroup(mgr, w, &g_def);
                    log_tag(&lb, RPF_TAG('S', '=', r1 ? '1' : '0', ' '));
                    log_tag(&lb, RPF_TAG('D', '=', r2 ? '1' : '0', 0));
                } else {
                    log_tag(&lb, RPF_TAG('N', 'O', 'N', 'E'));
                }
                log_flush(&lb, st);
            }
        }
    }

    uint8_t res = tramp_rungroup(mgr, entry, group);
    if (__atomic_load_n(&st->rg_logs, __ATOMIC_RELAXED) < 40u || pack == RPF_HASH_TRIGGER_PACK || is_addon_hash(st, pack)) {
        if (__atomic_fetch_add(&st->rg_logs, 1u, __ATOMIC_RELAXED) < 120u) {
            struct LogBuf lb;
            log_begin(&lb, st, RPF_TAG('R', 'G', 0, 0));
            log_hex32(&lb, pack);
            log_ch(&lb, ' ');
            log_hex32(&lb, g);
            log_ch(&lb, '=');
            log_ch(&lb, res ? '1' : '0');
            log_flush(&lb, st);
        }
    }
    return res;
}

static uint8_t hkSetCatCommon(SetCatFn orig, uint8_t* slot, uint8_t* load) {
    struct RpfState* st = &g_rpf_state;
    if (slot && load) {
        uint8_t takeAway = (uint8_t)((load[RPF_LOAD_TAKEAWAY0_OFF] & 1u) | load[RPF_LOAD_TAKEAWAY1_OFF]);
        uint64_t activeFile = *(const uint64_t*)(slot + RPF_SLOT_ACTIVE_FILE_OFF);
        uint64_t loadFile = *(const uint64_t*)load;
        const char* active = (const char*)(slot + RPF_SLOT_ACTIVE_NAME_OFF);
        const char* next = (const char*)(load + RPF_LOAD_NEXT_NAME_OFF);
        if (!takeAway && activeFile && loadFile) {
            const char* act_leaf = idb_leaf(st, active);
            const char* nxt_leaf = idb_leaf(st, next);
            if (act_leaf && nxt_leaf &&
                !starts_with(active, st->str.story_pfx, 1) && starts_with(next, st->str.story_pfx, 1) &&
                my_strieq(act_leaf, nxt_leaf)) {
                __atomic_fetch_add(&st->cat_blocks, 1u, __ATOMIC_RELAXED);
                log_tag_str(st, RPF_TAG('K', 'E', 'E', 'P'), active);
                return 1u;
            }
        }
        if (loadFile && __atomic_load_n(&st->cat_logs, __ATOMIC_RELAXED) < 30u && has_substr4(next, RPF_TAG('i', 't', 'e', 'm'))) {
            if (__atomic_fetch_add(&st->cat_logs, 1u, __ATOMIC_RELAXED) < 30u)
                log_tag_str(st, RPF_TAG('C', 'A', 'T', 'L'), next);
        }
    }
    return orig(slot, load);
}

uint8_t hkSetCat0(uint8_t* s, uint8_t* l) { return hkSetCatCommon(tramp_setcat0, s, l); }
uint8_t hkSetCat1(uint8_t* s, uint8_t* l) { return hkSetCatCommon(tramp_setcat1, s, l); }
uint8_t hkSetCat2(uint8_t* s, uint8_t* l) { return hkSetCatCommon(tramp_setcat2, s, l); }
uint8_t hkSetCat3(uint8_t* s, uint8_t* l) { return hkSetCatCommon(tramp_setcat3, s, l); }

void* hkGetDevice(const char* path, int readOnly) {
    struct RpfState* st = &g_rpf_state;
    if (path && path[0]) {
        size_t rlen = 0;
        const char* rel = strip_app0_rel(st, path, &rlen);
        if (rel) {
            char cand[RPF_PATH_MAX];
            if (resolve_mod_path(st, rel, rlen, cand) > 0) {
                if (__atomic_fetch_add(&st->gdev_logs, 1u, __ATOMIC_RELAXED) < 120u)
                    log_tag_str(st, RPF_TAG('G', 'D', 'E', 'V'), rel);
                return (void*)g_fiDeviceLocal;
            }
            maybe_log_app0(st, rel, rlen, 0, 45u);
        } else if (__atomic_load_n(&st->grpf_logs, __ATOMIC_RELAXED) < 20u && has_rpf_ext(path, my_strnlen(path, RPF_PATH_MAX))) {
            if (__atomic_fetch_add(&st->grpf_logs, 1u, __ATOMIC_RELAXED) < 20u)
                log_tag_str(st, RPF_TAG('G', 'R', 'P', 'F'), path);
        }
    }
    return tramp_getdevice(path, readOnly);
}

static inline uint64_t load_le64(const uint8_t* p) {
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
           ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) | ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

static void copy_to_gpu_wc(uint8_t* dst, const uint8_t* src, size_t n) {
    size_t pos = 0;
    while (pos < n && (((uintptr_t)(dst + pos)) & 7u) != 0u) *(volatile uint8_t*)(dst + pos) = src[pos], pos++;
    volatile uint64_t* d64 = (volatile uint64_t*)(dst + pos);
    for (size_t w = 0, words = (n - pos) >> 3; w < words; w++, pos += 8u) d64[w] = load_le64(src + pos);
    while (pos < n) *(volatile uint8_t*)(dst + pos) = src[pos], pos++;
}

static int pread_all(int fd, uint64_t off, uint64_t rem, uint8_t* dst, uint8_t* bounce, size_t bounce_cap, uint32_t* out_total) {
    uint32_t total = 0;
    while (rem > 0) {
        size_t chunk = bounce && rem > bounce_cap ? bounce_cap : (size_t)rem;
        int64_t got = plt_sceKernelPread(fd, bounce ? bounce : dst, chunk, (int64_t)off);
        if (got == (int64_t)(int32_t)0x80020004 || got == -4) continue;
        if (got <= 0) {
            if (out_total) *out_total = total;
            return 0;
        }
        size_t g = (size_t)got > chunk ? chunk : (size_t)got;
        if (bounce) copy_to_gpu_wc(dst, bounce, g);
        dst += g, off += g, rem -= g, total += (uint32_t)g;
    }
    if (out_total) *out_total = total;
    return 1;
}

static uint32_t take_batch_reads(struct RpfState* st, uint64_t b, struct RpfPendRead* out, uint32_t cap) {
    uint32_t n = 0;
    spin_acquire(&st->pend_lock);
    for (uint32_t i = 0; i < RPF_MAX_PEND && n < cap; i++) {
        if (!st->pend[i].used || st->pend[i].batch != b) continue;
        if (out) out[n] = st->pend[i];
        st->pend[i].used = 0u;
        n++;
    }
    if (n > 0u) {
        uint32_t rem = st->pend_cnt > n ? st->pend_cnt - n : 0u;
        __atomic_store_n(&st->pend_cnt, rem, __ATOMIC_RELEASE);
    }
    spin_release(&st->pend_lock);
    return n;
}

static int acquire_busy_slot(struct RpfState* st, uint64_t b) {
    for (uint32_t spin = 0; spin < RPF_SUBMIT_SPIN_MAX; spin++) {
        for (uint32_t s = 0; s < RPF_MAX_BUSY; s++) {
            uint64_t expected = 0ull;
            if (__atomic_compare_exchange_n(&st->busy[s], &expected, b, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
                return (int)s;
        }
        __asm__ volatile("pause" ::: "memory");
    }
    return -1;
}

uint8_t hkAprBatchRead(void* dev, void* batch, uint64_t handle, uint64_t file_off, uint8_t* dst, uint64_t dst_off, uint64_t size) {
    struct RpfState* st = &g_rpf_state;
    if (handle >= RPF_MIN_FD && handle < RPF_MAX_FD) {
        if (!size) return 1u;
        uint8_t* ptr = dst + dst_off;
        if ((uint64_t)ptr >= RPF_AMM_VA_MIN) {
            if (!batch) return 0u;
            /* AMM virtual memory (CPU_WRITE|GPU_RW): defer until SubmitBatch completes AMM map */
            spin_acquire(&st->pend_lock);
            int queued = 0;
            for (uint32_t i = 0; i < RPF_MAX_PEND; i++) {
                if (st->pend[i].used) continue;
                st->pend[i] = (struct RpfPendRead){(uint64_t)batch, (uint64_t)ptr, file_off, size, (uint32_t)handle, 1u};
                __atomic_store_n(&st->pend_cnt, st->pend_cnt + 1u, __ATOMIC_RELEASE);
                queued = 1;
                break;
            }
            spin_release(&st->pend_lock);
            if (!queued) {
                log_tag_hex2(st, RPF_TAG('P', 'F', 'U', 'L'), (uint32_t)handle, (uint32_t)size);
                take_batch_reads(st, (uint64_t)batch, NULL, RPF_MAX_PEND);
                return 0u;
            }
            return 1u;
        }
        if (__atomic_fetch_add(&st->pred_logs, 1u, __ATOMIC_RELAXED) < 8u)
            log_tag_hex2(st, RPF_TAG('P', 'R', 'E', 'D'), (uint32_t)handle, (uint32_t)size);
        return pread_all((int)handle, file_off, size, ptr, NULL, 0, NULL) ? 1u : 0u;
    }
    uint8_t ret = tramp_batchread(dev, batch, handle, file_off, dst, dst_off, size);
    if (!ret && batch && __atomic_load_n(&st->pend_cnt, __ATOMIC_ACQUIRE) > 0u)
        take_batch_reads(st, (uint64_t)batch, NULL, RPF_MAX_PEND);
    return ret;
}

uint8_t hkIsComplete(void* dev, void* batch) {
    (void)dev;
    if (!batch) return 0u;
    struct RpfState* st = &g_rpf_state;
    uint64_t b = (uint64_t)batch;
    for (uint32_t s = 0; s < RPF_MAX_BUSY; s++)
        if (__atomic_load_n(&st->busy[s], __ATOMIC_ACQUIRE) == b) return 0u;
    volatile uint64_t* status = (volatile uint64_t*)((uint8_t*)batch + RPF_BATCH_STATUS_OFF);
    return (*status == RPF_BATCH_DONE) ? 1u : 0u;
}

uint8_t hkSubmitBatch(void* dev, void* batch) {
    struct RpfState* st = &g_rpf_state;
    if (!batch || __atomic_load_n(&st->pend_cnt, __ATOMIC_ACQUIRE) == 0u) return tramp_submit(dev, batch);
    uint64_t b = (uint64_t)batch;
    struct RpfPendRead local[RPF_SUBMIT_CHUNK];
    uint32_t nlocal = take_batch_reads(st, b, local, RPF_SUBMIT_CHUNK);
    if (nlocal == 0u) return tramp_submit(dev, batch);

    int bslot = acquire_busy_slot(st, b);
    if (bslot < 0) {
        log_tag_hex2(st, RPF_TAG('B', 'F', 'U', 'L'), (uint32_t)b, nlocal);
        take_batch_reads(st, b, NULL, RPF_MAX_PEND);
        return 0u;
    }
    uint8_t ret = tramp_submit(dev, batch);
    if (!ret) {
        log_tag_hex2(st, RPF_TAG('S', 'E', 'R', 'R'), (uint32_t)b, nlocal);
        take_batch_reads(st, b, NULL, RPF_MAX_PEND);
        __atomic_store_n(&st->busy[bslot], 0ull, __ATOMIC_RELEASE);
        return 0u;
    }

    volatile uint64_t* status = (volatile uint64_t*)((uint8_t*)batch + RPF_BATCH_STATUS_OFF);
    for (uint32_t spin = 0; spin < RPF_SUBMIT_SPIN_MAX && *status != RPF_BATCH_DONE; spin++)
        __asm__ volatile("pause" ::: "memory");

    if (*status != RPF_BATCH_DONE) {
        log_tag_hex2(st, RPF_TAG('T', 'O', 'U', 'T'), (uint32_t)b, (uint32_t)*status);
        take_batch_reads(st, b, NULL, RPF_MAX_PEND);
        __atomic_store_n(&st->busy[bslot], 0ull, __ATOMIC_RELEASE);
        return 0u;
    }

    uint8_t bounce[4096];
    int io_ok = 1;
    do {
        for (uint32_t i = 0; i < nlocal; i++) {
            uint32_t total = 0;
            if (!pread_all((int)local[i].fd, local[i].file_off, local[i].size,
                           (uint8_t*)(uintptr_t)local[i].ptr, bounce, sizeof(bounce), &total)) {
                log_tag_hex2(st, RPF_TAG('P', 'E', 'R', 'R'), local[i].fd, total);
                io_ok = 0;
            } else if (__atomic_fetch_add(&st->tile_logs, 1u, __ATOMIC_RELAXED) < 10u) {
                log_tag_hex2(st, RPF_TAG('T', 'I', 'L', 'E'), local[i].fd, total);
            }
        }
        nlocal = take_batch_reads(st, b, local, RPF_SUBMIT_CHUNK);
    } while (nlocal > 0u);

    __asm__ volatile("sfence" ::: "memory");
    __atomic_store_n(&st->busy[bslot], 0ull, __ATOMIC_RELEASE);
    return io_ok ? ret : 0u;
}
