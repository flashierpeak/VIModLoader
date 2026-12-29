#pragma once

static struct { uint8_t* pack; size_t size; uint64_t dll_room; } g_from_folder;

#ifdef MODS_FOLDER
extern const uint8_t vp_host_begin[], vp_host_end[];
static int g_models_in;
static char g_mod_names[256];

static uint8_t* read_host(size_t* len) {
    *len = (size_t)(vp_host_end - vp_host_begin);
    uint8_t* const p = malloc(*len);
    if (p) memcpy(p, vp_host_begin, *len);
    return p;
}

#define USB_DRIVES 8
#define MOD_ROOTS (USB_DRIVES + 1)

static int mod_roots(const char* out[MOD_ROOTS]) {
    static char usb[USB_DRIVES][64];
    int n = 0;
    out[n++] = MODS_HOME;
    for (int i = 0; i < USB_DRIVES; i++) {
        snprintf(usb[i], sizeof usb[i], "/mnt/usb%d/" MODS_FOLDER, i);
        if (is_folder(usb[i])) out[n++] = usb[i];
    }
    return n;
}

static void prepare_say(const char* text) { printf("%s\n", text); }
static void prepare_notice(const char* text) { notice("VIModLoader: %s", text); }
static int prepare_open(void) { atomic_store(&g_page_busy, kPageModels); return screen_open(); }
static const struct PrepareHooks kPrepareHooks = {prepare_say, prepare_notice, prepare_open, screen_set, screen_close};
static const struct ManageHooks kManageHooks = {prepare_say, prepare_notice, page_busy, 0};

static void prepare_turn(void) {
    const char* roots[MOD_ROOTS];
    if (!manage_pause()) return;
    prepare_idle(roots, mod_roots(roots));
    manage_resume();
    atomic_store(&g_page_busy, 0);
}

static int g_data_shown = 1;
static void show_data(int pid) {
    static const char* const kSaid[] = {"no encuentro su caja", "ya lo ve", "puesto, solo de lectura", "no he podido"};
    const int is = box_give(pid);
    printf("/data para el juego: %s", kSaid[is]);
    if (is == BOX_FAILED) printf(" (errno %d)", errno);
    printf("\n");
    if (is == BOX_GIVEN) g_data_shown = 2;
}
static void hide_data(void) {
    if (!g_data_shown) return;
    const int left = box_take();
    if (g_data_shown == 2) printf("/data del juego: %s\n", left ? "aun en uso, lo quito luego" : "quitado");
    g_data_shown = left != 0;
}

static void warn_models(int pid) {
    if (g_models_in && !box_sees(pid, CONVERTED_HOME))
        notice("VIModLoader: the models will not show up: the game cannot see their files. Check " SAY_PATH);
}

static void tell_needs(const char* const* roots, int count) {
    struct ModSet s = {.quiet = 1};
    struct NeedList list = {0};
    for (int i = 0; i < count; i++) mods_add(&s, roots[i]);
    mods_needs(&s, &list, needs_gather);
    mods_free(&s);
    for (int i = 0; i < list.count; i++) {
        printf("mods: falta %s, que necesita: %s\n", list.line[i].what, list.line[i].users);
        notice("VIModLoader: %s is missing.\nThis will not work without it: %s", list.line[i].what, list.line[i].users);
    }
}

extern const uint8_t vp_tile_begin[], vp_tile_end[];
static void* put_tile(void* unused) {
    static const char* const kSaid[] = {"puesto", "ya estaba", "la otra vez no se acabo de poner: no lo intento mas", "no puedo escribir sus ficheros", "el sistema no lo admite"};
    int code = 0;
    const enum TileIs is = tile_put(SCREEN_PORT, vp_tile_begin, (size_t)(vp_tile_end - vp_tile_begin), tile_register, &code);
    printf("icono del menu: %s", kSaid[is]);
    if (is == TILE_REFUSED) printf(" (%08x)", (unsigned)code);
    if (is == TILE_PUT) printf(", %s", g_tile_calls.install ? "solo el nuestro" : "repasando todas las aplicaciones");
    printf("\n");
    if (is == TILE_PUT) notice("VIModLoader: its icon is now in Media.");
    return unused;
}
static void start_tile(void) {
    pthread_t thread;
    if (screen_port() != SCREEN_PORT) { printf("icono del menu: el puerto %d esta cogido, hoy no abrira la pagina\n", SCREEN_PORT); return; }
    char want[64];
    if (tile_due(want, SCREEN_PORT) == TILE_PUT) tile_calls();
    if (!pthread_create(&thread, 0, put_tile, 0)) pthread_detach(thread);
}

static int read_mods(int pid) {
    struct ModSet s = {0};
    char game[1024];
    const char* roots[MOD_ROOTS];
    const int count = mod_roots(roots), held = page_hold();
    if (prepare_look(roots, count, 0) == PREPARE_MISSING) notice("VIModLoader: there are new models to prepare. Close the game and wait for the notice.");
    if (box_game(pid, game, sizeof game)) game_files(&s, game);
    else printf("del juego: no encuentro su carpeta\n"), box_tell(pid);
    tell_needs(roots, count);
    mods_gather(&s, roots, count);
    const int mods = s.mods, images = mods ? mods_images(&s, ASSETS_PATH) : 0, all = mods + s.loose;
    printf("mods: %d (%s), %d ficheros en memoria (%zu KB) y %d en el disco, %d fuera, %d imagenes, %d modelos, %llu KB de codigo\n", mods, s.names, s.files, s.size >> 10, s.on_disk, s.skipped, images, s.loose, (unsigned long long)(s.dll_room >> 10));
    snprintf(g_mod_names, sizeof g_mod_names, "%s", s.names);
    if (s.loose) snprintf(g_mod_names + strlen(g_mod_names), sizeof g_mod_names - strlen(g_mod_names), "%s%d modelos", mods ? ", " : "", s.loose);
    g_models_in = s.loose;
    if (s.loose) show_data(pid);
    free(g_from_folder.pack);
    g_from_folder.pack = s.pack, g_from_folder.size = s.size, g_from_folder.dll_room = s.dll_room;
    s.pack = 0;
    mods_free(&s);
    if (held) manage_resume();
    return all;
}

static void tell_strange(int pid, int hidden) {
    static const char* const kTitles[] = {"PPSA38500", "PPSA01547"};
    char title[BOX_TITLE + 1];
    for (size_t i = 0; box_title(pid, title) && i < sizeof kTitles / sizeof *kTitles; i++)
        if (!strcmp(title, kTitles[i])) {
            notice(hidden ? "VIModLoader: this console protects the game code. It will open without mods." : "VIModLoader: this version of the game is not supported. It will open without mods.");
            return;
        }
}

static void announce(int st) {
    if (st == INSTALLED) notice("VIModLoader: mods loaded\n%s", g_mod_names);
    else if (g_mod_names[0]) notice("VIModLoader: could not load the mods. Check " SAY_PATH);
}
#else
static uint8_t* read_host(size_t* len) {
    uint8_t* const p = slurp(BLOB_PATH, len);
    if (!p) printf("no puedo leer " BLOB_PATH "\n");
    return p;
}
static inline void warn_models(int pid) { (void)pid; }
static inline void tell_strange(int pid, int hidden) { (void)pid; (void)hidden; }
static inline void announce(int st) { (void)st; }
#endif
