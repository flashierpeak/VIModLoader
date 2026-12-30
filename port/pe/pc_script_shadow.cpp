#include "pc_script_shadow.h"

#include <stdlib.h>
#include <string.h>

#include "../../host/core/native_call.h"
#include "../../host/core/spawn.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "host_api.h"
#include "host_script_map.h"
#include "pc_natives.h"
#include "pc_script.h"
#include "pc_tick.h"
#include "thread.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint16_t kOpMul = 0x3315u;
constexpr uint8_t kKeys[16] = {
    0x85, 0x94, 0xA7, 0xB6, 0xC1, 0xD0, 0xE3, 0xF2,
    0x0D, 0x1C, 0x2F, 0x3E, 0x49, 0x58, 0x6B, 0x7A};
constexpr uint8_t kOpLen[530] = {
    2, 3, 2, 2, 2, 2, 2, 4, 4, 3, 4, 3, 3, 2, 2, 2, 2, 2, 2, 2, 4, 4, 3, 3, 2, 2,
    2, 2, 2, 2, 2, 4, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 6, 6, 10, 6, 18, 3,
    6, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4,
    4, 5, 3, 3, 3, 3, 3, 3, 3, 3, 4, 3, 4, 4, 4, 4, 4, 4, 5, 4, 3, 3, 3, 3, 3, 3,
    4, 4, 4, 3, 0, 3, 3, 3, 4, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 5, 7, 7, 2, 3,
    3, 3, 4, 7, 5, 6, 6, 5, 4, 8, 6, 7, 4, 3, 2, 2, 3, 3, 2, 3, 6, 7, 2, 6, 2, 2,
    6, 3, 10, 6, 3, 6, 6, 3, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    4, 10, 18, 2, 2, 2, 2, 2, 2, 4, 2, 2, 2, 2, 2, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3,
    3, 3, 3, 3, 0, 2, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 0, 2, 2, 2, 0, 2, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 4, 4, 4, 3, 6, 2, 4, 7, 6, 3, 4, 4, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 3, 4, 6, 4, 4, 6, 6, 0, 0, 4, 0, 4, 4, 4, 4, 4, 4, 6, 4, 0, 0, 0, 0, 6,
    0, 8, 0, 4, 0, 0, 4, 4, 6, 4, 0, 7, 0, 0, 7, 7, 9, 7, 4, 4, 4, 4, 4, 6, 4, 4,
    4, 4, 4, 6, 7, 7, 7, 7, 9, 0, 7, 7, 0, 7, 7, 9, 7, 9, 2, 6, 6, 6, 6, 0, 0, 2,
    3, 2, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 14, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 7, 7, 4, 7, 0, 2, 7, 0, 8, 8, 4, 4, 0, 0, 2, 6, 0, 7, 7,
    6, 2, 6, 6, 2, 2, 2, 6, 6, 7,
};

enum class Dir { Ps5ToPc, PcToPs5 };

uint16_t dec_op(const uint8_t* p) {
    const uint16_t raw = static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
    return static_cast<uint16_t>(raw * kOpMul);
}
uint8_t dec_op_byte(uint8_t b, int k) { return static_cast<uint8_t>((b ^ kKeys[k]) * 0x6Du); }
static_assert(static_cast<uint8_t>(0x6Du * 0x65u) == 1u, "inverso de 0x6D mod 256");
uint8_t enc_op_byte(uint8_t v, int k) { return static_cast<uint8_t>((v * 0x65u) ^ kKeys[k]); }
uint32_t dec_u32(const uint8_t* p, int k0) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= static_cast<uint32_t>(dec_op_byte(p[i], k0 + i)) << (8 * i);
    return v;
}
void enc_u32(uint8_t* p, int k0, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = enc_op_byte(static_cast<uint8_t>(v >> (8 * i)), k0 + i);
}
constexpr bool is_branch32(uint16_t op) { return op == 156 || op == 159 || op == 161 || op == 162 || (op >= 164 && op <= 196); }
constexpr bool is_token_op(uint16_t op) { return op == 47 || op == 135 || op == 136 || op == 151; }
constexpr bool check_op_lengths() {
    if (kOpLen[139] != 8 || kOpLen[126] != 7 || kOpLen[133] != 7) return false;
    if (kOpLen[47] != 6 || kOpLen[135] != 6 || kOpLen[136] != 6 || kOpLen[151] != 7) return false;
    for (uint16_t op = 0; op < sizeof kOpLen; op++)
        if (is_branch32(op) && kOpLen[op] != 6) return false;
    return true;
}
static_assert(check_op_lengths(), "longitudes de opcodes traducidos");

bool map_token(const ScriptProgramMap& map, uint32_t tok, Dir dir, uint32_t* out) {
    for (uint32_t i = 0; i < map.token_count; i++) {
        const uint32_t src = dir == Dir::Ps5ToPc ? map.tokens[i].ps5_token : map.tokens[i].pc_token;
        if (src == tok) return *out = (dir == Dir::Ps5ToPc ? map.tokens[i].pc_token : map.tokens[i].ps5_token), true;
    }
    return false;
}

bool map_offset(const ScriptProgramMap& map, uint32_t off, Dir dir, uint32_t* out) {
    for (uint32_t i = 0; i < map.call_count; i++) {
        const uint32_t src = dir == Dir::Ps5ToPc ? map.calls[i].ps5_target : map.calls[i].pc_target;
        if (src == off) return *out = (dir == Dir::Ps5ToPc ? map.calls[i].pc_target : map.calls[i].ps5_target), true;
    }
    for (uint32_t i = 0; i < map.span_count; i++) {
        const ScriptSpan& s = map.spans[i];
        const int64_t lo = dir == Dir::Ps5ToPc ? static_cast<int64_t>(s.pc_start) + s.delta : static_cast<int64_t>(s.pc_start);
        const int64_t hi = dir == Dir::Ps5ToPc ? static_cast<int64_t>(s.pc_end) + s.delta : static_cast<int64_t>(s.pc_end);
        if (static_cast<int64_t>(off) >= lo && static_cast<int64_t>(off) < hi) {
            const int64_t r = dir == Dir::Ps5ToPc ? static_cast<int64_t>(off) - s.delta : static_cast<int64_t>(off) + s.delta;
            if (r >= 0) return *out = static_cast<uint32_t>(r), true;
        }
    }
    return false;
}

uint32_t align_ins(const uint8_t* code, uint32_t start, uint32_t end) {
    uint32_t best = start;
    int best_score = -1;
    for (uint32_t k = 0; k < 16 && start + k + 2 <= end; k++) {
        uint32_t pos = start + k;
        int score = 0;
        while (pos + 2 <= end && score < 32) {
            const uint16_t op = dec_op(code + pos);
            if (op >= sizeof kOpLen || kOpLen[op] < 2 || pos + kOpLen[op] > end) break;
            pos += kOpLen[op];
            score++;
        }
        if (score > best_score) {
            best_score = score;
            best = start + k;
            if (pos == end || score >= 24) break;
        }
    }
    return best;
}

constexpr uint32_t kMaxTramps = 64, kTrampStride = 32;
struct NativeTramp { uint32_t pc_rva, ps5_rva; uint64_t target; };
NativeTramp g_tramps[kMaxTramps];
uint32_t g_tramp_count;
uint8_t* g_tramp_page;
uint32_t g_shadow_lock, g_commit_lock, g_tramp_lock;

void script_native_thunk(uint32_t slot, NativeCtx* ctx) {
    if (slot >= __atomic_load_n(&g_tramp_count, __ATOMIC_ACQUIRE)) return;
    const uint64_t target = g_tramps[slot].target;
    if (!target || !thread_ensure_gs()) return;
    pc_script_sync_live();
    reinterpret_cast<MsFn<void, PcNativeContext*>>(target)(reinterpret_cast<PcNativeContext*>(ctx));
}

bool script_native_tramp(uint32_t pc_rva, uint32_t* ps5_rva) {
    const SpinGuard guard(&g_tramp_lock);
    for (uint32_t i = 0; i < g_tramp_count; i++)
        if (g_tramps[i].pc_rva == pc_rva) return *ps5_rva = g_tramps[i].ps5_rva, true;
    if (g_tramp_count >= kMaxTramps || !pc_base()) return false;
    if (!g_tramp_page) {
        g_tramp_page = static_cast<uint8_t*>(pc_spare_take(0, 0x1000, 0x40));
        if (!g_tramp_page) return false;
    }
    const uint32_t slot = g_tramp_count;
    uint8_t* const stub = g_tramp_page + uint64_t{slot} * kTrampStride;
    const uint64_t stub_va = reinterpret_cast<uint64_t>(stub);
    const uint64_t home = pc_ps5_game_base();
    if (stub_va <= home || stub_va - home >= 0x7FFFFFFFull) return false;
    const uint8_t code[14] = {
        0x48, 0x89, 0xFE,
        0xBF, static_cast<uint8_t>(slot), static_cast<uint8_t>(slot >> 8),
        static_cast<uint8_t>(slot >> 16), static_cast<uint8_t>(slot >> 24),
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
    const uint64_t fn = reinterpret_cast<uint64_t>(&script_native_thunk);
    memcpy(stub, code, sizeof code);
    memcpy(stub + sizeof code, &fn, 8);
    const uint32_t rva = static_cast<uint32_t>(stub_va - home);
    g_tramps[slot] = {pc_rva, rva, pc_base() + pc_rva};
    __atomic_store_n(&g_tramp_count, slot + 1, __ATOMIC_RELEASE);
    *ps5_rva = rva;
    return true;
}

bool translate_insn(const ScriptProgramMap& map, const ScriptSpan& s, uint32_t pc_pos, uint8_t* insn, uint8_t ilen, Dir dir) {
    const uint16_t op = dec_op(insn);
    if (op == 139 && ilen == 8) {
        const uint32_t rva = dec_u32(insn + 2, 0);
        uint32_t mapped = 0;
        if (dir == Dir::Ps5ToPc) {
            if (ps5_rva_to_pc_native(rva, &mapped)) enc_u32(insn + 2, 0, mapped);
            return true;
        }
        const uint64_t base = pc_base();
        const bool valid_pc_target = base && ((rva >= kPcSpare && rva < kPcSpare + kPcSpareSize && pc_spare_holds(base + rva, 1)) ||
                                              (rva >= kPcHeaderSize && rva < kPcSpare && pc_page_runs(base + rva)));
        if (pc_native_to_ps5_rva(rva, &mapped) || (valid_pc_target && script_native_tramp(rva, &mapped))) {
            enc_u32(insn + 2, 0, mapped);
            return true;
        }
        static int told;
        if (told < 16) told++, logf("[pe] native de guion sin traducir: +%#x", rva);
        return false;
    } else if ((op == 126 || op == 133) && ilen == 7) {
        if (dec_op_byte(insn[2], 0) == 0) {
            const uint32_t tgt = dec_u32(insn + 3, 1);
            uint32_t mapped = 0;
            if (map_offset(map, tgt, dir, &mapped)) enc_u32(insn + 3, 1, mapped);
        }
    } else if (is_token_op(op) && (ilen == 6 || (op == 151 && ilen == 7))) {
        const uint32_t tok = dec_u32(insn + 2, 0);
        uint32_t mapped = 0;
        if (map_token(map, tok, dir, &mapped)) enc_u32(insn + 2, 0, mapped);
    } else if (is_branch32(op) && ilen == 6) {
        const int32_t rel = static_cast<int32_t>(dec_u32(insn + 2, 0));
        const int64_t ps5_pos = static_cast<int64_t>(pc_pos) + s.delta;
        const int64_t src_base = (dir == Dir::Ps5ToPc ? ps5_pos : static_cast<int64_t>(pc_pos)) + 2;
        const int64_t dst_base = (dir == Dir::Ps5ToPc ? static_cast<int64_t>(pc_pos) : ps5_pos) + 2;
        const int64_t src_tgt = src_base + rel;
        uint32_t dst_tgt = 0;
        if (src_tgt >= 0 && map_offset(map, static_cast<uint32_t>(src_tgt), dir, &dst_tgt)) {
            const int32_t new_rel = static_cast<int32_t>(static_cast<int64_t>(dst_tgt) - dst_base);
            if (new_rel != rel) enc_u32(insn + 2, 0, static_cast<uint32_t>(new_rel));
        }
    }
    return true;
}

constexpr uint32_t kPageReadOnly = 0x02, kPageWritable = 0x04 | 0x08 | 0x40 | 0x80;
constexpr uint32_t kMaxProxies = 16, kMaxSpans = 32, kProgHeader = 0x180;
constexpr uint32_t kMaxFrames = 96, kFrameSize = 0x38;

struct ScriptProxy {
    const ScriptProgramMap* map;
    uint64_t real_prog, real_code;
    uint32_t real_size;
    alignas(16) uint8_t fake_prog[kProgHeader];
    uint8_t* shadow;
    uint32_t shadow_size;
    uint8_t* baseline;
    uint32_t* page_prot;
    uint32_t base_off[kMaxSpans];
    uint32_t span_aligned[kMaxSpans];
};
ScriptProxy g_proxies[kMaxProxies];
uint32_t g_proxy_count;

struct ProxyRoot {
    uint64_t real_root;
    alignas(16) uint8_t fake_root[kProgHeader];
    struct { uint64_t prog; uint32_t name, pad; uint32_t t0, t1; } imports[64];
};
static_assert(sizeof(ProxyRoot::imports[0]) == 24, "entrada de importacion");
ProxyRoot g_proxy_roots[kMaxProxies];
uint32_t g_proxy_root_count;

struct RootCacheEntry { uint32_t seq, gen; uint64_t real, code, wrapped; };
constexpr uint32_t kRootCacheSize = 64;
RootCacheEntry g_root_cache[kRootCacheSize];
uint32_t g_root_cache_n, g_root_cache_next, g_root_cache_gen = 1;

alignas(16) uint8_t g_main_frames[kMaxFrames * kFrameSize];
struct ThreadScriptView {
    ScriptBlock block;
    ScriptContext ctx;
    alignas(16) uint8_t frames[kMaxFrames * kFrameSize];
};

struct AddrCache {
    static constexpr uint32_t kItems = 128;
    uint64_t items[kItems];
    bool has(uint64_t v) const {
        for (uint32_t i = 0; i < kItems; i++) {
            const uint64_t cur = __atomic_load_n(&items[i], __ATOMIC_ACQUIRE);
            if (cur == v) return true;
            if (cur == 0) return false;
        }
        return false;
    }
    void add(uint64_t v) {
        if (!v) return;
        for (uint32_t i = 0; i < kItems; i++) {
            uint64_t cur = __atomic_load_n(&items[i], __ATOMIC_ACQUIRE);
            if (cur == v) return;
            if (cur == 0 && __atomic_compare_exchange_n(&items[i], &cur, v, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
                return;
            if (cur == v) return;
        }
    }
    void clear() {
        for (uint32_t i = 0; i < kItems; i++) __atomic_store_n(&items[i], 0ull, __ATOMIC_RELEASE);
    }
};
AddrCache g_unmapped_prog;
uint32_t g_last_clear_ms, g_last_sweep_ms;

const ScriptProgramMap* find_map(uint32_t name) {
    for (uint32_t i = 0; i < vp_script_map_count; i++)
        if (vp_script_maps[i].name == name) return &vp_script_maps[i];
    return nullptr;
}

bool span_bounds(const ScriptProxy& p, const ScriptSpan& s, int64_t* ps5_s, uint32_t* len) {
    const int64_t lo = static_cast<int64_t>(s.pc_start) + s.delta;
    const int64_t hi = static_cast<int64_t>(s.pc_end) + s.delta;
    if (lo < 0 || hi > static_cast<int64_t>(p.real_size) || s.pc_end > p.shadow_size) return false;
    *ps5_s = lo;
    *len = s.pc_end - s.pc_start;
    return true;
}

void populate_proxy(ScriptProxy& p) {
    const ScriptProgramMap& map = *p.map;
    const auto* const real = reinterpret_cast<const uint8_t*>(p.real_code);
    memset(p.shadow, 0, p.shadow_size);
    for (uint32_t si = 0; si < map.span_count && si < kMaxSpans; si++) {
        const ScriptSpan& s = map.spans[si];
        int64_t ps5_s = 0;
        uint32_t len = 0;
        if (!span_bounds(p, s, &ps5_s, &len)) continue;
        memcpy(p.shadow + s.pc_start, real + ps5_s, len);
        uint32_t pos = align_ins(p.shadow, s.pc_start, s.pc_end);
        p.span_aligned[si] = pos;
        while (pos + 2 <= s.pc_end) {
            const uint16_t op = dec_op(p.shadow + pos);
            const uint8_t ilen = op < sizeof kOpLen ? kOpLen[op] : 0;
            if (ilen < 2 || pos + ilen > s.pc_end) {
                pos = align_ins(p.shadow, pos + 1, s.pc_end);
                if (pos + 2 > s.pc_end) break;
                const uint16_t op2 = dec_op(p.shadow + pos);
                if (op2 >= sizeof kOpLen || kOpLen[op2] < 2 || pos + kOpLen[op2] > s.pc_end) { pos++; continue; }
                continue;
            }
            translate_insn(map, s, pos, p.shadow + pos, ilen, Dir::Ps5ToPc);
            pos += ilen;
        }
        memcpy(p.baseline + p.base_off[si], p.shadow + s.pc_start, len);
    }
}

bool write_real(uint64_t dst, const uint8_t* src, uint32_t n) {
    if (!n || !host_writable(dst, n)) return false;
    memcpy(reinterpret_cast<void*>(dst), src, n);
    return true;
}

void commit_span(ScriptProxy& p, uint32_t si) {
    const ScriptProgramMap& map = *p.map;
    const ScriptSpan& s = map.spans[si];
    int64_t ps5_s = 0;
    uint32_t len = 0;
    if (!span_bounds(p, s, &ps5_s, &len)) return;
    uint8_t* const base = p.baseline + p.base_off[si];
    const uint8_t* const sh = p.shadow + s.pc_start;
    if (memcmp(sh, base, len) == 0) return;

    uint32_t dirty_lo = len, dirty_hi = 0;
    for (uint32_t i = 0; i < len; i++) {
        if (sh[i] != base[i]) {
            if (i < dirty_lo) dirty_lo = i;
            dirty_hi = i + 1;
        }
    }
    dirty_lo += s.pc_start;
    dirty_hi += s.pc_start;

    uint32_t pos = p.span_aligned[si];
    while (pos < dirty_lo && pos + 2 <= s.pc_end) {
        const uint16_t op = dec_op(base + (pos - s.pc_start));
        const uint8_t ilen = op < sizeof kOpLen ? kOpLen[op] : 0;
        if (ilen < 2 || pos + ilen > s.pc_end) {
            pos++;
            continue;
        }
        if (pos + ilen > dirty_lo) break;
        pos += ilen;
    }
    for (uint32_t k = dirty_lo; k < pos; k++) {
        if (p.shadow[k] != base[k - s.pc_start] &&
            write_real(p.real_code + static_cast<uint32_t>(static_cast<int64_t>(k) + s.delta), &p.shadow[k], 1)) {
            base[k - s.pc_start] = p.shadow[k];
        }
    }

    while (pos < dirty_hi && pos + 2 <= s.pc_end) {
        const uint16_t op = dec_op(p.shadow + pos);
        const uint8_t ilen = op < sizeof kOpLen ? kOpLen[op] : 0;
        if (ilen < 2 || pos + ilen > s.pc_end) {
            if (pos >= dirty_lo && p.shadow[pos] != base[pos - s.pc_start] &&
                write_real(p.real_code + static_cast<uint32_t>(static_cast<int64_t>(pos) + s.delta), &p.shadow[pos], 1)) {
                base[pos - s.pc_start] = p.shadow[pos];
            }
            pos++;
            continue;
        }
        if (pos + ilen <= dirty_lo || memcmp(p.shadow + pos, base + (pos - s.pc_start), ilen) == 0) {
            pos += ilen;
            continue;
        }
        uint8_t out[18];
        memcpy(out, p.shadow + pos, ilen);
        if (translate_insn(map, s, pos, out, ilen, Dir::PcToPs5) &&
            write_real(p.real_code + static_cast<uint32_t>(static_cast<int64_t>(pos) + s.delta), out, ilen)) {
            memcpy(base + (pos - s.pc_start), p.shadow + pos, ilen);
        }
        pos += ilen;
    }
    while (pos < dirty_hi && pos < s.pc_end) {
        if (pos >= dirty_lo && p.shadow[pos] != base[pos - s.pc_start] &&
            write_real(p.real_code + static_cast<uint32_t>(static_cast<int64_t>(pos) + s.delta), &p.shadow[pos], 1)) {
            base[pos - s.pc_start] = p.shadow[pos];
        }
        pos++;
    }
}

bool span_writable(const ScriptProxy& p, const ScriptSpan& s) {
    const uint32_t first = s.pc_start >> 12;
    const uint32_t last = (s.pc_end - 1) >> 12;
    const uint32_t pages = p.shadow_size >> 12;
    for (uint32_t pg = first; pg <= last && pg < pages; pg++)
        if (__atomic_load_n(&p.page_prot[pg], __ATOMIC_ACQUIRE) & kPageWritable) return true;
    return false;
}

void commit_proxy_locked(ScriptProxy& p, uint64_t off, uint64_t n, bool skip_writable) {
    const ScriptProgramMap& map = *p.map;
    for (uint32_t si = 0; si < map.span_count && si < kMaxSpans; si++) {
        const ScriptSpan& s = map.spans[si];
        if (n && (off + n <= s.pc_start || off >= s.pc_end)) continue;
        if (skip_writable && span_writable(p, s)) continue;
        commit_span(p, si);
    }
}

void bind_proxy(ScriptProxy& p, uint64_t real_prog, uint64_t real_code, uint32_t real_size) {
    __atomic_store_n(&p.real_prog, 0ull, __ATOMIC_RELEASE);
    __atomic_store_n(&p.real_code, real_code, __ATOMIC_RELEASE);
    __atomic_store_n(&p.real_size, real_size, __ATOMIC_RELEASE);
    alignas(16) uint8_t staged[kProgHeader];
    memcpy(staged, reinterpret_cast<const void*>(real_prog), kProgHeader);
    const uint64_t sh = reinterpret_cast<uint64_t>(p.shadow);
    memcpy(staged + 0xE8, &sh, 8);
    memcpy(staged + 0xF8, &p.map->pc_size, 4);
    memcpy(p.fake_prog, staged, kProgHeader);
    populate_proxy(p);
    __atomic_store_n(&p.real_prog, real_prog, __ATOMIC_RELEASE);
    __atomic_fetch_add(&g_root_cache_gen, 1u, __ATOMIC_RELEASE);
}

ScriptProxy* proxy_for_locked(uint64_t real_prog, uint32_t name) {
    const ScriptProgramMap* const map = find_map(name);
    if (!map || !real_prog || !host_readable(real_prog, kProgHeader)) return nullptr;
    uint64_t real_code = 0;
    uint32_t real_size = 0;
    memcpy(&real_code, reinterpret_cast<const void*>(real_prog + 0xE8), 8);
    memcpy(&real_size, reinterpret_cast<const void*>(real_prog + 0xF8), 4);
    if (!real_code || !real_size || !host_readable(real_code, real_size)) return nullptr;

    const uint32_t cnt = __atomic_load_n(&g_proxy_count, __ATOMIC_RELAXED);
    for (uint32_t i = 0; i < cnt; i++) {
        ScriptProxy& p = g_proxies[i];
        if (p.map->name != name) continue;
        if (p.real_prog == real_prog && p.real_code == real_code && p.real_size == real_size) return &p;
        const SpinGuard commit_guard(&g_commit_lock);
        bind_proxy(p, real_prog, real_code, real_size);
        return &p;
    }
    if (cnt >= kMaxProxies) return nullptr;
    const uint32_t shadow_size = (map->pc_size + 0xFFFu) & ~0xFFFu;
    const uint32_t pages = shadow_size >> 12;
    void* const raw = malloc(shadow_size + 0x1000u);
    if (!raw) return nullptr;
    uint32_t base_total = 0;
    for (uint32_t si = 0; si < map->span_count && si < kMaxSpans; si++)
        base_total += map->spans[si].pc_end - map->spans[si].pc_start;
    uint8_t* const baseline = static_cast<uint8_t*>(malloc(base_total ? base_total : 16));
    uint32_t* const page_prot = static_cast<uint32_t*>(malloc(sizeof(uint32_t) * (pages ? pages : 1)));
    if (!baseline || !page_prot) { free(page_prot); free(baseline); free(raw); return nullptr; }
    for (uint32_t pg = 0; pg < pages; pg++) page_prot[pg] = kPageReadOnly;

    ScriptProxy& p = g_proxies[cnt];
    memset(&p, 0, sizeof p);
    p.map = map;
    p.shadow = reinterpret_cast<uint8_t*>((reinterpret_cast<uint64_t>(raw) + 0xFFFull) & ~0xFFFull);
    p.shadow_size = shadow_size;
    p.baseline = baseline;
    p.page_prot = page_prot;
    uint32_t cur = 0;
    for (uint32_t si = 0; si < map->span_count && si < kMaxSpans; si++) {
        p.base_off[si] = cur;
        cur += map->spans[si].pc_end - map->spans[si].pc_start;
    }
    bind_proxy(p, real_prog, real_code, real_size);
    __atomic_store_n(&g_proxy_count, cnt + 1, __ATOMIC_RELEASE);
    logf("[pe] espejo de guion %08X listo (%u tramos, %u KB)", name, map->span_count, shadow_size >> 10);
    return &p;
}

ScriptProxy* proxy_by_real(uint64_t real_prog) {
    const uint32_t cnt = __atomic_load_n(&g_proxy_count, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < cnt; i++)
        if (__atomic_load_n(&g_proxies[i].real_prog, __ATOMIC_ACQUIRE) == real_prog) return &g_proxies[i];
    return nullptr;
}

void write_root_cache(uint32_t idx, uint32_t gen, uint64_t real_root, uint64_t code, uint64_t wrapped) {
    RootCacheEntry& e = g_root_cache[idx];
    const uint32_t seq = __atomic_load_n(&e.seq, __ATOMIC_RELAXED);
    __atomic_store_n(&e.seq, seq + 1u, __ATOMIC_RELEASE);
    e.gen = gen;
    e.real = real_root;
    e.code = code;
    e.wrapped = wrapped;
    __atomic_store_n(&e.seq, seq + 2u, __ATOMIC_RELEASE);
}

}

uint64_t pc_script_wrap_root(uint64_t real_root) {
    if (!real_root || !vp_script_map_count || !user_ptr(real_root)) return real_root;
    uint64_t cur_code = 0;
    if (host_readable(real_root + 0xE8, 8)) memcpy(&cur_code, reinterpret_cast<const void*>(real_root + 0xE8), 8);
    const uint32_t cur_gen = __atomic_load_n(&g_root_cache_gen, __ATOMIC_ACQUIRE);
    const uint32_t cached = __atomic_load_n(&g_root_cache_n, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < cached; i++) {
        const RootCacheEntry& e = g_root_cache[i];
        const uint32_t s1 = __atomic_load_n(&e.seq, __ATOMIC_ACQUIRE);
        if (s1 & 1u) continue;
        const uint32_t g = e.gen;
        const uint64_t r = e.real, c = e.code, w = e.wrapped;
        const uint32_t s2 = __atomic_load_n(&e.seq, __ATOMIC_ACQUIRE);
        if (s1 == s2 && g == cur_gen && r == real_root && c == cur_code) return w;
    }

    const SpinGuard guard(&g_shadow_lock);
    const uint32_t gen = __atomic_load_n(&g_root_cache_gen, __ATOMIC_RELAXED);
    const uint32_t cached2 = __atomic_load_n(&g_root_cache_n, __ATOMIC_RELAXED);
    for (uint32_t i = 0; i < cached2; i++)
        if (g_root_cache[i].gen == gen && g_root_cache[i].real == real_root && g_root_cache[i].code == cur_code)
            return g_root_cache[i].wrapped;

    auto cache_result = [&](uint64_t wrapped) {
        const uint32_t now_gen = __atomic_load_n(&g_root_cache_gen, __ATOMIC_RELAXED);
        const uint32_t n = __atomic_load_n(&g_root_cache_n, __ATOMIC_RELAXED);
        for (uint32_t i = 0; i < n; i++) {
            if (g_root_cache[i].real == real_root) {
                write_root_cache(i, now_gen, real_root, cur_code, wrapped);
                return wrapped;
            }
        }
        if (n < kRootCacheSize) {
            write_root_cache(n, now_gen, real_root, cur_code, wrapped);
            __atomic_store_n(&g_root_cache_n, n + 1, __ATOMIC_RELEASE);
            return wrapped;
        }
        uint32_t victim = g_root_cache_next++ % kRootCacheSize;
        for (uint32_t i = 0; i < kRootCacheSize; i++) {
            if (g_root_cache[i].gen != now_gen || !host_readable(g_root_cache[i].real, kProgHeader)) {
                victim = i;
                break;
            }
        }
        write_root_cache(victim, now_gen, real_root, cur_code, wrapped);
        return wrapped;
    };
    if (!host_readable(real_root, kProgHeader)) return cache_result(real_root);
    uint32_t count = 0;
    uint64_t ranges = 0;
    memcpy(&count, reinterpret_cast<const void*>(real_root + 0x144), 4);
    memcpy(&ranges, reinterpret_cast<const void*>(real_root + 0x148), 8);
    if (!count || count > 64 || !ranges || !host_readable(ranges, uint64_t{count} * 24)) return cache_result(real_root);

    uint32_t slot = g_proxy_root_count;
    for (uint32_t i = 0; i < g_proxy_root_count; i++)
        if (g_proxy_roots[i].real_root == real_root) { slot = i; break; }
    if (slot >= kMaxProxies) {
        for (uint32_t i = 0; i < kMaxProxies; i++) {
            if (!host_readable(g_proxy_roots[i].real_root, kProgHeader)) {
                slot = i;
                break;
            }
        }
    }
    if (slot >= kMaxProxies) return cache_result(real_root);

    alignas(16) uint8_t staged_root[kProgHeader];
    decltype(ProxyRoot::imports) staged_imports;
    memcpy(staged_root, reinterpret_cast<const void*>(real_root), kProgHeader);
    memcpy(staged_imports, reinterpret_cast<const void*>(ranges), uint64_t{count} * 24);
    bool any = false;
    uint32_t root_name = 0;
    memcpy(&root_name, staged_root + 0x10, 4);
    if (ScriptProxy* const self = proxy_for_locked(real_root, root_name)) {
        const uint64_t sh = reinterpret_cast<uint64_t>(self->shadow);
        memcpy(staged_root + 0xE8, &sh, 8);
        memcpy(staged_root + 0xF8, &self->map->pc_size, 4);
        any = true;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint64_t prog = staged_imports[i].prog;
        if (!user_ptr(prog) || !host_readable(prog + 0x10, 4)) continue;
        uint32_t name = 0;
        memcpy(&name, reinterpret_cast<const void*>(prog + 0x10), 4);
        if (ScriptProxy* const p = proxy_for_locked(prog, name)) {
            staged_imports[i].prog = reinterpret_cast<uint64_t>(p->fake_prog);
            any = true;
        }
    }
    if (!any) return cache_result(real_root);
    ProxyRoot& pr = g_proxy_roots[slot];
    const uint64_t imp_ptr = reinterpret_cast<uint64_t>(pr.imports);
    memcpy(staged_root + 0x148, &imp_ptr, 8);
    memcpy(pr.imports, staged_imports, uint64_t{count} * 24);
    memcpy(pr.fake_root, staged_root, kProgHeader);
    pr.real_root = real_root;
    if (slot == g_proxy_root_count) g_proxy_root_count++;
    return cache_result(reinterpret_cast<uint64_t>(pr.fake_root));
}

void pc_script_shadow_sync(ScriptContext* main_ctx, uint64_t heap_addr, uint64_t table_addr) {
    const uint64_t tb = thread_base();
    if (!user_ptr(tb) || !host_readable(tb - 0x180, 8)) return;
    uint64_t real_ctx = 0;
    memcpy(&real_ctx, reinterpret_cast<const void*>(tb - 0x180), 8);
    if (!user_ptr(real_ctx) || (real_ctx & 7) || !host_readable(real_ctx, sizeof(ScriptContext))) return;

    ScriptContext* ctx = main_ctx;
    uint8_t* frames = g_main_frames;
    void** view_slot = nullptr;
    void** tls_slot = nullptr;
    const HookScriptTls tls_kind = thread_hook_script_tls(&view_slot, &tls_slot);
    if (tls_kind == HookScriptTls::Failed) return;
    if (tls_kind == HookScriptTls::Hook) {
        auto* view = static_cast<ThreadScriptView*>(*view_slot);
        if (!view) {
            view = static_cast<ThreadScriptView*>(malloc(sizeof(ThreadScriptView)));
            if (!view) return;
            memset(view, 0, sizeof *view);
            view->block.heap = heap_addr;
            view->block.context = reinterpret_cast<uint64_t>(&view->ctx);
            view->ctx.table = table_addr;
            *view_slot = view;
            *tls_slot = &view->block;
        }
        ctx = &view->ctx;
        frames = view->frames;
    }

    uint64_t real_root = 0;
    memcpy(&real_root, reinterpret_cast<const void*>(real_ctx + 0x20), 8);
    ctx->root = real_root ? pc_script_wrap_root(real_root) : 0;
    memcpy(ctx->rest, reinterpret_cast<const void*>(real_ctx + 0x28), sizeof ctx->rest);

    if (!vp_script_map_count) return;
    uint64_t low = 0, top = 0;
    memcpy(&low, ctx->rest + 0x10, 8);
    memcpy(&top, ctx->rest + 0x20, 8);
    if (low < 0x10000 || (low & 7) || top < low || (top - low) % kFrameSize) return;
    const uint64_t n = (top - low) / kFrameSize + 1;
    if (n > kMaxFrames || !host_readable(low, n * kFrameSize)) return;
    memcpy(frames, reinterpret_cast<const void*>(low), n * kFrameSize);
    bool any_proxy = false;
    for (uint64_t i = 0; i < n; i++) {
        uint8_t* const f = frames + i * kFrameSize;
        uint64_t ip = 0, prog = 0;
        memcpy(&ip, f, 8);
        memcpy(&prog, f + 8, 8);
        ScriptProxy* p = proxy_by_real(prog);
        if (!p && user_ptr(prog) && !g_unmapped_prog.has(prog)) {
            if (host_readable(prog + 0x10, 4)) {
                uint32_t pname = 0;
                memcpy(&pname, reinterpret_cast<const void*>(prog + 0x10), 4);
                const SpinGuard guard(&g_shadow_lock);
                p = proxy_for_locked(prog, pname);
            }
            if (!p) g_unmapped_prog.add(prog);
        }
        if (p) {
            const uint64_t rc = __atomic_load_n(&p->real_code, __ATOMIC_ACQUIRE);
            const uint32_t rs = __atomic_load_n(&p->real_size, __ATOMIC_ACQUIRE);
            if (__atomic_load_n(&p->real_prog, __ATOMIC_ACQUIRE) != prog) continue;
            any_proxy = true;
            const uint64_t fake_p = reinterpret_cast<uint64_t>(p->fake_prog);
            memcpy(f + 8, &fake_p, 8);
            if (ip >= rc && ip < rc + rs) {
                uint32_t pc_off = 0;
                if (map_offset(*p->map, static_cast<uint32_t>(ip - rc), Dir::Ps5ToPc, &pc_off)) {
                    const uint64_t sh_ip = reinterpret_cast<uint64_t>(p->shadow) + pc_off;
                    memcpy(f, &sh_ip, 8);
                }
            }
        }
    }
    if (!any_proxy && !__atomic_load_n(&g_proxy_count, __ATOMIC_ACQUIRE)) return;
    const uint64_t sh_low = reinterpret_cast<uint64_t>(frames);
    const uint64_t sh_top = sh_low + (n - 1) * kFrameSize;
    memcpy(ctx->rest + 0x10, &sh_low, 8);
    memcpy(ctx->rest + 0x20, &sh_top, 8);
}

void pc_script_shadow_sweep() {
    const uint32_t now = clock_ms();
    if (now - g_last_clear_ms >= 5000) g_last_clear_ms = now, g_unmapped_prog.clear();
    if (now - g_last_sweep_ms < 100) return;
    g_last_sweep_ms = now;
    const uint32_t cnt = __atomic_load_n(&g_proxy_count, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < cnt; i++) {
        const SpinGuard guard(&g_commit_lock);
        commit_proxy_locked(g_proxies[i], 0, 0, true);
    }
}

bool pc_script_query(uint64_t at, VirtualRegion* out) {
    const uint32_t cnt = __atomic_load_n(&g_proxy_count, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < cnt; i++) {
        const ScriptProxy& p = g_proxies[i];
        const uint64_t sh = reinterpret_cast<uint64_t>(p.shadow);
        if (at >= sh && at - sh < p.shadow_size) {
            const uint64_t page = at & ~0xFFFull;
            const uint32_t pg = static_cast<uint32_t>((page - sh) >> 12);
            const uint32_t pages = p.shadow_size >> 12;
            const uint32_t prot = __atomic_load_n(&p.page_prot[pg], __ATOMIC_ACQUIRE);
            uint32_t end_pg = pg + 1;
            while (end_pg < pages && __atomic_load_n(&p.page_prot[end_pg], __ATOMIC_ACQUIRE) == prot) end_pg++;
            *out = {page, sh, uint64_t{end_pg - pg} << 12, true, prot};
            return true;
        }
    }
    return false;
}

uint64_t pc_script_next_border(uint64_t at) {
    uint64_t best = 0;
    auto consider = [&](uint64_t b) {
        if (b > at && (!best || b < best)) best = b;
    };
    const uint32_t cnt = __atomic_load_n(&g_proxy_count, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < cnt; i++) {
        const uint64_t sh = reinterpret_cast<uint64_t>(g_proxies[i].shadow);
        consider(sh);
        consider(sh + g_proxies[i].shadow_size);
    }
    return best;
}

bool pc_script_protect(uint64_t at, uint64_t n, uint32_t prot, uint32_t* old) {
    const uint32_t cnt = __atomic_load_n(&g_proxy_count, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < cnt; i++) {
        ScriptProxy& p = g_proxies[i];
        const uint64_t sh = reinterpret_cast<uint64_t>(p.shadow);
        if (at >= sh && at - sh < p.shadow_size && n <= p.shadow_size - (at - sh)) {
            const SpinGuard guard(&g_commit_lock);
            const uint32_t first = static_cast<uint32_t>((at - sh) >> 12);
            const uint32_t last = n ? static_cast<uint32_t>((at - sh + n - 1) >> 12) : first;
            const uint32_t pages = p.shadow_size >> 12;
            const uint32_t prev = __atomic_load_n(&p.page_prot[first], __ATOMIC_ACQUIRE);
            for (uint32_t pg = first; pg <= last && pg < pages; pg++)
                __atomic_store_n(&p.page_prot[pg], prot, __ATOMIC_RELEASE);
            if (old) *old = prev;
            if (!(prot & kPageWritable)) commit_proxy_locked(p, at - sh, n, false);
            return true;
        }
    }
    return false;
}

}
}
