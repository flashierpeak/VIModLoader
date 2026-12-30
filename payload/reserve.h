#pragma once
#include "borrow.h"
#include "dataentry.h"
#include "../port/pe/pc_request.h"

#define BEHIND_GAP (2ull << 20)
#define NEW_MEMORY 0x5012u
#define LARGE_REGION (16ull << 20)

struct Memory { uint64_t code, near_page, pc, dlls; };

static uint64_t kernel_function(int pid, const char* name) {
    static const char* const kLibraries[] = {"libkernel.sprx", "libkernel.prx", "libkernel_web.sprx", "libkernel_sys.sprx"};
    for (size_t i = 0; i < sizeof kLibraries / sizeof kLibraries[0]; i++) {
        uint32_t handle = 0;
        if (kernel_dynlib_handle(pid, kLibraries[i], &handle)) continue;
        const uint64_t at = (uint64_t)kernel_dynlib_dlsym(pid, handle, name);
        if (at < NEAR_GAME || at >> 47) continue;
        printf("%s: 0x%llx (%s)\n", name, (unsigned long long)at, kLibraries[i]);
        return at;
    }
    printf("%s: no la encuentro\n", name);
    return 0;
}

static uint64_t find_room(int pid, uint64_t size) {
    size_t n = 0;
    struct Region* const m = mem_map(pid, &n);
    if (!m) return 0;
    const uint64_t limit = g_only_data ? GAME_HOME + g_shift + 0x7fffffffu - NEAR_SIZE : NEAR_GAME;
    uint64_t at = map_hole(m, n, g_game->image_end + BEHIND_GAP, limit, size);
    if (!at && g_only_data)
        at = map_hole(m, n, g_game->image_end + BEHIND_GAP, GAME_HOME + g_shift + GATE_REACH - NEAR_SIZE, size);
    free(m);
    return at;
}

static int clear_new(const struct Borrow* b, uint64_t clear, uint64_t at, uint64_t size) {
    const uint64_t args[6] = {at, 0, size};
    uint64_t got = 0;
    return borrow_call(b, clear, args, &got) || got != at ? -1 : 0;
}

static int map_new(const struct Borrow* b, uint64_t map, uint64_t last_error, uint64_t clear, uint64_t at, uint64_t size) {
    const uint64_t args[6] = {at, size, PROT_RW, NEW_MEMORY, ~0ull, 0}, none[6] = {0};
    uint64_t got = 0, where = 0;
    uint32_t error = 0;
    if (!at || borrow_call(b, map, args, &got)) return -1;
    if (got == at) return clear_new(b, clear, at, size);
    if (!borrow_call(b, last_error, none, &where)) mem_read(b->pid, where, &error, sizeof error);
    printf("reserva: pedi 0x%llx y dio 0x%llx, error %u\n", (unsigned long long)at, (unsigned long long)got, error);
    return -1;
}

static struct VpPcRequest* pc_wanted(uint8_t* blob, size_t len) {
    for (size_t at = 0; at + sizeof(struct VpPcRequest) <= len; at += 8) {
        struct VpPcRequest* const r = (struct VpPcRequest*)(blob + at);
        if (r->magic == VP_PC_MAGIC && !r->base && r->count && r->count <= VP_PC_PIECES) return r;
    }
    return 0;
}
static int pc_sane(const struct VpPcRequest* r) {
    for (uint32_t i = 0; i < r->count; i++)
        if (r->pieces[i].rva % VP_PC_PAGE || r->pieces[i].size % VP_PC_PAGE || !r->pieces[i].size || (uint64_t)r->pieces[i].rva + r->pieces[i].size > r->span) return 0;
    return 1;
}

static uint64_t import_at(int pid, uint64_t slot) {
    uint64_t fn = 0;
    return mem_read(pid, slot, &fn, sizeof fn) || fn < NEAR_GAME || fn >> 47 ? 0 : fn;
}

static uint64_t ask_block(const struct Borrow* b, uint64_t get, uint64_t clear, uint64_t size, uint64_t* raw, const char* what) {
    const uint64_t ask[6] = {size + GAME_PAGE};
    uint64_t got = 0;
    *raw = 0;
    if (borrow_call(b, get, ask, &got)) return 0;
    if (!got || got >> 47) { printf("reserva: el juego no da %llu KB para %s\n", (unsigned long long)(size >> 10), what); return 0; }
    *raw = got;
    got = (got + GAME_PAGE - 1) & ~(GAME_PAGE - 1);
    return clear_new(b, clear, got, size) ? 0 : got;
}

static void give_back(const struct Borrow* b, uint64_t raw) {
    const uint64_t args[6] = {raw}, drop = raw ? import_at(b->pid, g_game->slot_free) : 0;
    uint64_t none = 0;
    if (drop) borrow_call(b, drop, args, &none);
}

enum { ASK_DONE, ASK_FAILED, ASK_LATER };
static int ask_memory(const struct Borrow* b, uint64_t size, const struct VpPcRequest* pc, uint64_t dlls, struct Memory* out) {
    const int pid = b->pid;
    const uint64_t map = kernel_function(pid, "mmap"), last_error = kernel_function(pid, "__error");
    const uint64_t left = kernel_function(pid, "sceKernelAvailableFlexibleMemorySize");
    const uint64_t ask_left[6] = {b->errand + offsetof(struct Errand, out)};
    const uint64_t get = import_at(pid, g_game->slot_malloc), clear = import_at(pid, g_game->slot_memset);
    uint64_t got = 0, raw = 0, raw_dlls = 0;
    struct Errand e;
    if (!map || !last_error || !get || !clear) { printf("reserva: falta una funcion del sistema\n"); return ASK_FAILED; }
    if (left && !borrow_call(b, left, ask_left, &got) && !got && !mem_read(pid, b->errand, &e, sizeof e))
        printf("reserva: al juego le quedan %llu KB de memoria flexible\n", (unsigned long long)(e.out[0] >> 10));

    out->code = ask_block(b, get, clear, size, &raw, "la capa y los mods");
    if (out->code && dlls) out->dlls = ask_block(b, get, clear, dlls, &raw_dlls, "las DLL grandes");
    if (!out->code || (dlls && !out->dlls && b->by == BORROW_SLEEP)) {
        give_back(b, raw), give_back(b, raw_dlls);
        return b->by == BORROW_SLEEP ? ASK_LATER : ASK_FAILED;
    }
    out->near_page = find_room(pid, NEAR_SIZE);
    int bad = map_new(b, map, last_error, clear, out->near_page, NEAR_SIZE);
    out->pc = pc && !bad ? find_room(pid, pc->span) : 0;
    for (uint32_t i = 0; pc && !bad && i < pc->count; i++)
        if ((bad = !out->pc || map_new(b, map, last_error, clear, out->pc + pc->pieces[i].rva, pc->pieces[i].size))) printf("reserva: sin sitio para la imagen de PC\n");
    if (bad) give_back(b, raw), give_back(b, raw_dlls);
    return bad ? ASK_FAILED : ASK_DONE;
}

static int allow_code(int pid, uint64_t at, uint64_t size) {
    size = (size + GAME_PAGE - 1) & ~(GAME_PAGE - 1);
    return !physical_page(pid, at) || mem_make_executable(pid, at, size) || page_set_execute(pid, at, size, 1) ? -1 : 0;
}

static int reserve(int pid, uint64_t size, const struct VpPcRequest* pc, uint64_t dlls, struct Memory* out) {
    struct Borrow b;
    *out = (struct Memory){0};
    if (pc && !pc_sane(pc)) { printf("reserva: la lista de trozos de PC no es valida\n"); return -1; }
    int asked = ASK_LATER;
    for (enum BorrowBy by = BORROW_SLEEP; by <= BORROW_DRAW && asked == ASK_LATER; by++) {
        *out = (struct Memory){0};
        printf("paso: escribo en el relleno del juego y le pido la memoria (%d)\n", by);
        if (borrow_begin(pid, by, &b)) continue;
        asked = ask_memory(&b, size, pc, dlls, out);
        borrow_end(&b);
        if (asked == ASK_DONE) printf("reserva: pedida %s\n", by == BORROW_SLEEP ? "mientras el juego carga" : "en el primer dibujo del juego");
    }
    if (asked != ASK_DONE) return -1;
    printf("paso: hago ejecutable lo reservado\n");
    int ok = !allow_code(pid, out->near_page, NEAR_SIZE) && !allow_code(pid, out->code, size);
    for (uint32_t i = 0; ok && pc && i < pc->count; i++) ok = !allow_code(pid, out->pc + pc->pieces[i].rva, pc->pieces[i].size);
    if (!ok) { printf("reserva: un trozo no quedo ejecutable\n"); return -1; }
    printf("reserva: codigo %llu KB en 0x%llx, enganches en 0x%llx, imagen de PC en 0x%llx\n", (unsigned long long)(size >> 10),
           (unsigned long long)out->code, (unsigned long long)out->near_page, (unsigned long long)out->pc);
    if (out->dlls) printf("reserva: DLL grandes %llu KB en 0x%llx\n", (unsigned long long)(dlls >> 10), (unsigned long long)out->dlls);
    return 0;
}

static void look(int pid) {
    struct Borrow b;
    size_t n = 0;
    struct Region* const m = mem_map(pid, &n);
    printf("mapa: %zu trozos\n", n);
    for (size_t i = 0; m && i < n; i++)
        if (m[i].begin < NEAR_GAME)
            printf("  0x%09llx-0x%09llx %d\n", (unsigned long long)m[i].begin, (unsigned long long)m[i].end, m[i].protection);
    int level = 0;
    intptr_t where = 0;
    for (size_t i = 0; m && i < n; i++) {
        if (m[i].begin < NEAR_GAME || m[i].end - m[i].begin < LARGE_REGION) continue;
        const uint64_t e = page_entry(pid, m[i].begin, &level, &where);
        printf("  0x%llx %llu KB permisos %d pagina 0x%016llx nivel %d\n", (unsigned long long)m[i].begin,
               (unsigned long long)((m[i].end - m[i].begin) >> 10), m[i].protection, (unsigned long long)e, level);
    }
    const uint64_t code = page_entry(pid, g_game->ped, &level, &where);
    printf("pagina del codigo del juego: 0x%016llx nivel %d\n", (unsigned long long)code, level);
    free(m);
    const int found = !borrow_find(pid, &b);
    if (g_only_data) printf("por datos: el juego empieza en 0x%llx; casillas de los guiones: %s\n", (unsigned long long)(GAME_HOME + g_shift), data_ready(pid) ? "como se esperan" : "distintas");
    printf("relleno: codigo 0x%llx datos 0x%llx\n", (unsigned long long)b.code, (unsigned long long)b.errand);
    const int known = kernel_function(pid, "mmap") && kernel_function(pid, "__error");
    const uint64_t room = find_room(pid, NEAR_SIZE);
    printf("hueco cerca: 0x%llx\n", (unsigned long long)room);
    printf("mira: %s\n", found && known && room ? "todo listo para reservar" : "falta algo");
}
