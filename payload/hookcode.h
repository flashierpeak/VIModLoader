#pragma once
#include <stdint.h>
#include <string.h>

#define PROLOGUE_LEN 6
#define PROLOGUE_MAX 11
#define JMP_LEN 5
#define TRAMP_LEN (PROLOGUE_LEN + JMP_LEN)
#define PAGE 0x1000ull

static const uint8_t kPrologue[PROLOGUE_LEN] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57};
static const uint8_t kEntries[3][PROLOGUE_LEN] = {{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57},
                                                  {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56},
                                                  {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50}};
static inline int known_entry(const uint8_t* code) {
    for (int i = 0; i < 3; i++)
        if (memcmp(code, kEntries[i], PROLOGUE_LEN) == 0) return 1;
    return 0;
}

static inline int x64_reloc_modrm_len(const uint8_t* p, int allow_reg) {
    int n = 1;
    const uint8_t m = p[0], mod = m >> 6, rm = m & 7;
    if (mod == 3) return allow_reg ? n : 0;
    const int is_rip_relative = (mod == 0 && rm == 5);
    if (is_rip_relative) return 0;
    if (rm == 4) {
        const uint8_t sib = p[n++];
        if (mod == 0 && (sib & 7) == 5) return n + 4;
    }
    if (mod == 1) return n + 1;
    if (mod == 2) return n + 4;
    return n;
}

static inline int x64_prologue_insn(const uint8_t* p) {
    int n = 0;
    uint8_t rex = 0;
    if ((p[0] & 0xf0) == 0x40) rex = p[n++];
    const uint8_t op = p[n++];
    if (op >= 0x50 && op <= 0x57) return n;
    if (op == 0x89 || op == 0x8b || op == 0x85 || op == 0x31 || op == 0x39 || op == 0x29 || op == 0x01 || op == 0x63) {
        const int m = x64_reloc_modrm_len(p + n, 1);
        return m ? n + m : 0;
    }
    if (op == 0x83 || op == 0x81 || op == 0x80) {
        const int m = x64_reloc_modrm_len(p + n, 1);
        return m ? n + m + (op == 0x81 ? 4 : 1) : 0;
    }
    if (op == 0x8d && rex) {
        const int m = x64_reloc_modrm_len(p + n, 0);
        return m ? n + m : 0;
    }
    if (op == 0x66 && !rex && p[n] == 0x85 && (p[n + 1] & 0xc0) == 0xc0) return n + 2;
    if (op >= 0xb8 && op <= 0xbf) return n + ((rex & 8) ? 8 : 4);
    return 0;
}

static inline int prologue_len(const uint8_t* code) {
    if (known_entry(code)) return PROLOGUE_LEN;
    int total = 0;
    while (total < JMP_LEN) {
        const int step = x64_prologue_insn(code + total);
        if (step <= 0 || total + step > PROLOGUE_MAX) return 0;
        total += step;
    }
    return total;
}

#define HOOK_PED 0
#define HOOK_DRAW 1
#define HOOK_WATCH 2
#define HOOK_LOGO (HOOK_WATCH + 48)
#define HOOKS (HOOK_LOGO + 2)
#define HOOK_STEP 32
#define HOOK_JUMP 16
#define NEAR_SIZE 0x4000u
static inline uint64_t tramp_va(uint64_t near_page, int n) { return near_page + (uint64_t)n * HOOK_STEP; }
static inline uint64_t jump_va(uint64_t near_page, int n) { return tramp_va(near_page, n) + HOOK_JUMP; }

static inline uint64_t alloc_size(uint64_t mem_size) { return (mem_size + PAGE - 1) & ~(PAGE - 1); }

static inline int make_jmp(uint8_t out[JMP_LEN], uint64_t at, uint64_t to) {
    const int64_t d = (int64_t)(to - (at + JMP_LEN));
    if (d != (int32_t)d) return -1;
    const int32_t rel = (int32_t)d;
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
    return 0;
}

static inline void make_jump_slot(uint8_t out[HOOK_STEP], uint64_t dest) {
    static const uint8_t jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    memset(out, 0xcc, HOOK_STEP);
    memcpy(out + HOOK_JUMP, jump, sizeof jump);
    memcpy(out + HOOK_JUMP + sizeof jump, &dest, 8);
}

static inline int make_tramp_len(uint8_t* out, uint64_t tramp, uint64_t fn, const uint8_t* prologue, int plen) {
    if (plen < JMP_LEN || plen > PROLOGUE_MAX) return -1;
    memcpy(out, prologue, (size_t)plen);
    return make_jmp(out + plen, tramp + (uint64_t)plen, fn + (uint64_t)plen);
}

static inline int make_tramp(uint8_t out[TRAMP_LEN], uint64_t tramp, uint64_t fn, const uint8_t prologue[PROLOGUE_LEN]) {
    return make_tramp_len(out, tramp, fn, prologue, PROLOGUE_LEN);
}

static inline int make_hook_len(uint8_t out[HOOK_STEP], uint64_t near_page, int n, uint64_t fn, const uint8_t* prologue, int plen, uint64_t dest) {
    uint8_t probe[JMP_LEN];
    make_jump_slot(out, dest);
    return make_tramp_len(out, tramp_va(near_page, n), fn, prologue, plen) || make_jmp(probe, fn, jump_va(near_page, n)) ? -1 : 0;
}

static inline int make_hook(uint8_t out[HOOK_STEP], uint64_t near_page, int n, uint64_t fn, const uint8_t prologue[PROLOGUE_LEN], uint64_t dest) {
    return make_hook_len(out, near_page, n, fn, prologue, PROLOGUE_LEN, dest);
}

static inline int make_long_jump(uint8_t out[HOOK_STEP], uint64_t near_page, int n, uint64_t from, uint64_t dest) {
    static const uint8_t none[PROLOGUE_LEN] = {0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc};
    const int far = make_hook(out, near_page, n, from, none, dest);
    memset(out, 0xcc, HOOK_JUMP);
    return far;
}

#define GATE_CODE 0x1000u
#define GATE_INDEX 0x1400u
#define GATE_PAIRS 0x1500u
#define GATE_LEN 64
#define GATE_MAX 64
struct GatePair { uint32_t from, to; };
static inline void make_gate(uint8_t out[GATE_LEN], uint64_t original) {
    static const uint8_t code[] = {0x89, 0xd0,
                                   0xc1, 0xe8, 4,
                                   0x0f, 0xb6, 0xc0,
                                   0x48, 0x8d, 0x0d, 0, 0, 0, 0,
                                   0x0f, 0xb6, 0x34, 0x01,
                                   0x85, 0xf6,
                                   0x74, 20,
                                   0x48, 0x8d, 0x0d, 0, 0, 0, 0,
                                   0x39, 0x14, 0xf1,
                                   0x74, 4,
                                   0xff, 0xc0,
                                   0xeb, 0xde,
                                   0x8b, 0x54, 0xf1, 4,
                                   0xff, 0x25, 0, 0, 0, 0};
    const int32_t index = (int32_t)GATE_INDEX - (int32_t)(GATE_CODE + 15), pairs = (int32_t)GATE_PAIRS - 8 - (int32_t)(GATE_CODE + 30);
    memset(out, 0xcc, GATE_LEN);
    memcpy(out, code, sizeof code);
    memcpy(out + 11, &index, 4), memcpy(out + 26, &pairs, 4), memcpy(out + sizeof code, &original, 8);
}
static inline int gate_place(const uint8_t index[256], uint32_t from) {
    int at = from >> 4 & 255;
    while (index[at]) at = (at + 1) & 255;
    return at;
}

static inline int pad_next_ok(uint64_t v, uint64_t near_limit, uint64_t code, uint64_t slot) {
    if (v >> 47) return 0;
    return v >= near_limit || (v > code && v < slot);
}
