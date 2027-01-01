// Entering a script and running one of its methods: after base/core/src/script_object.cpp of OpenLeonidaMenu (MIT, see THIRD-PARTY.md).
#include "pc_invoke.h"

#include <stddef.h>
#include <string.h>

#include "../../host/core/game_clock.h"
#include "../../host/core/native_call.h"
#include "../../host/core/spawn.h"
#include "abi.h"
#include "host_api.h"
#include "host_invoke.h"
#include "host_phone.h"
#include "host_script_places.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint32_t kMainScript = 0x5B5EEFFE, kShared = 0x08D17348, kStory = 0x17CA1D94;
constexpr uint32_t kPcTick = 0x7D7866, kPcRootOf = 0x1D0B, kPcPage = 0xAC0648;
constexpr uint32_t kPcTickType = 0xD19340, kPcMenusType = 0xBA3D58, kPcStoryType = 0x3B77D8, kPcStoryStep = 0x19DB49;

struct Pair { uint32_t pc, here; };
constexpr Pair kCode[] = VP_SHARED_CODE;
constexpr Pair kTypes[] = VP_SHARED_TYPES;
constexpr Pair kStoryCode[] = VP_STORY_CODE;
constexpr Pair kStoryTypes[] = VP_STORY_TYPES;
constexpr uint32_t kPattern = 32, kTypeBytes = 0x88;
// The story's function for rest calls a type by its number in that program. It is one less here, and the mod compares the PC's.
constexpr uint64_t kRestBytes = 24, kRestType = 17;
constexpr uint8_t kRestHere = 0x78, kRestPc = 0xC5;
constexpr uint8_t kPcRootCode[] = {0x37, 0xAB, 0xD5, 0xB3, 0xA2, 0x85, 0x9C, 0xCF, 0xB6, 0xC1, 0x8D, 0xE6};
constexpr bool rising() {
    for (size_t i = 1; i < sizeof kCode / sizeof kCode[0]; i++)
        if (kCode[i].pc <= kCode[i - 1].pc) return false;
    return true;
}
static_assert(rising(), "el ultimo que empieza antes es el que se lee");

constexpr uint64_t kTlsContext = static_cast<uint64_t>(-0x180);
constexpr uint64_t kThreadProgram = 0x270, kThreadState = 0x34C;
constexpr uint8_t kAlive = 2;
constexpr int kMostThreads = 16;
constexpr uint64_t kProgramHash = 0x10, kProgramCode = 0xE8, kCodeAt = 0x180;
constexpr uint64_t kTypeMethods = 0x58, kTypeMethodCount = 0x7E;
constexpr uint64_t kPointer = 0xFFFFFFFFFFFFFFull;
constexpr uint64_t kRootMenus = 0x10, kRootPage = 0x88, kPageMenus = 0xA0, kPageStory = 0xB0, kMenusSteps = 0x80;
constexpr uint64_t kStepAt = 0x18, kStepProgram = 0x20, kStepOwner = 0x28;
constexpr uint64_t kOwnerMenus = 0x18, kOwnerPage = 0x28, kOwnerStory = 0x30;

constexpr uint64_t kContextState = 0x10, kContextUses = 0x11, kContextNumber = 0x14, kEndUse = 0xA0, kGoOn = 0xB8;
constexpr uint8_t kRunning = 1, kOver = 2;
struct Visit {
    uint64_t script_before, script, context_before, context;
    uint8_t state_before, unknown[0x3F];
    bool on;
};
static_assert(offsetof(Visit, state_before) == 0x20 && offsetof(Visit, on) == 0x60, "la visita, como la del juego");
struct Method { uint32_t at, flags; uint64_t program; };
struct Ref { uint64_t at, program; };

uint64_t g_image;
enum class Turn : uint8_t { Off, Asking, On };
Turn g_turn;
bool g_asked, g_broken, g_inside;
Visit g_visit;
uint64_t g_script, g_shared, g_menus_type, g_story, g_story_type, g_step, g_step_at;
uint64_t g_self[8];

template <class T> T at(uint64_t p) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(p), sizeof v);
    return v;
}
template <class T> void put(uint64_t p, T v) { memcpy(reinterpret_cast<void*>(p), &v, sizeof v); }
template <class T> bool peek(uint64_t p, T* out) {
    if (p < 0x10000 || p >= 1ull << 47 || !host_readable(p, sizeof *out)) return false;
    return *out = at<T>(p), true;
}
uint64_t ref(uint64_t p) {
    uint64_t v;
    return peek(p, &v) ? v & kPointer : 0;
}
uint32_t hash_of(uint64_t program) {
    uint32_t v;
    return peek(program + kProgramHash, &v) ? v : 0;
}
bool once(bool* told) { return *told ? false : (*told = true); }

uint64_t& running() { return *reinterpret_cast<uint64_t*>(thread_base() + kTlsContext); }
bool pooled(uint64_t context) { return context && at<uint64_t>(context) == VP_SCRIPT_CONTEXT_TABLE; }
template <class... A> void method(uint64_t object, uint64_t which, A... a) {
    reinterpret_cast<void (*)(uint64_t, A...)>(at<uint64_t>(at<uint64_t>(object) + which))(object, a...);
}

uint64_t find_script() {
    const uint64_t list = ref(VP_SCRIPT_THREADS);
    for (int i = 0; list && i < kMostThreads; i++) {
        const uint64_t thread = ref(list + 8 * static_cast<uint64_t>(i));
        uint8_t state;
        if (!thread || ref(thread) != VP_SCRIPT_THREAD_TABLE || hash_of(ref(thread + kThreadProgram)) != kMainScript) continue;
        return peek(thread + kThreadState, &state) && state == kAlive ? thread : 0;
    }
    return 0;
}
uint64_t find_shared(uint64_t script) {
    const TypeRange* all;
    const uint64_t program = ref(script + kThreadProgram);
    const uint32_t count = program ? script_ranges(program, &all) : 0;
    for (uint32_t i = 0; i < count; i++)
        if (hash_of(all[i].module) == kShared) return all[i].module;
    return 0;
}

bool enter() {
    g_visit = {};
    g_visit.on = true;
    reinterpret_cast<void (*)(uint64_t, uint64_t, Visit*, uint32_t, uint32_t)>(VP_SCRIPT_ENTER)(g_script, 0, &g_visit, 1, 0);
    g_inside = g_visit.context || g_visit.context_before;
    return g_visit.context && running() == g_visit.context && pooled(g_visit.context);
}
void leave() {
    if (!g_inside) return;
    g_inside = false;
    const uint64_t context = g_visit.context, before = g_visit.context_before;
    if (context && at<uint8_t>(running() + kContextUses) != 0) {
        const auto uses = static_cast<uint8_t>(at<uint8_t>(context + kContextUses) - 1);
        put(context + kContextUses, uses);
        method(context, kEndUse, static_cast<uint32_t>(uses == 0));
        put(context + kContextState, uint8_t{0});
        if (uses == 0) put(context + kContextNumber, uint32_t{0});
    }
    if (before) {
        put(before + kContextState, g_visit.state_before);
        method(before, kGoOn, &g_visit);
    }
    const uint64_t last = running();
    if (last != before && pooled(last)) reinterpret_cast<void (*)(uint64_t)>(VP_SCRIPT_CONTEXT_BACK)(last);
    running() = before;
}
bool run(uint32_t where, uint64_t program, uint32_t argc, const uint64_t* args, uint64_t* ret, uint32_t returns) {
    const Method m = {where, 0, program};
    const uint64_t state = g_visit.context + kContextState;
    const auto before = at<uint8_t>(state);
    put(state, kRunning);
    reinterpret_cast<void (*)(uint64_t, const Method*, uint32_t, const uint64_t*, uint64_t*, uint32_t)>(VP_SCRIPT_INVOKE)(g_visit.context, &m, argc, args, ret, returns);
    const bool done = __atomic_load_n(reinterpret_cast<const uint8_t*>(state), __ATOMIC_RELAXED) == kOver;
    put(state, before);
    if (!done) g_broken = true, logf("[pe] guion del juego: +%#x no ha llegado al final", where);
    return done;
}

template <size_t N> uint32_t here(const Pair (&all)[N], uint64_t pc) {
    for (const Pair& p : all)
        if (p.pc == pc) return p.here;
    return 0;
}
uint32_t code_here(uint64_t pc) { return here(kCode, pc); }
bool story_known() { return g_step_at && g_story; }
void invoke(uint64_t, const Ref* what, uint32_t argc, const uint64_t* args, uint64_t* ret, uint32_t returns) {
    if (g_turn != Turn::On || !what || what->at == kPcTick || g_broken) return;
    const uint32_t where = what->program == g_shared ? code_here(what->at) : story_known() && what->program == g_story ? here(kStoryCode, what->at) : 0;
    if (where) return static_cast<void>(run(where, what->program, argc, args, ret, returns));
    static int told;
    if (told++ < 8) logf("[pe] guion del juego: no se donde esta +%#llx", static_cast<unsigned long long>(what->at));
}

// A new object of one of the types above. The mod only makes one between entering the script and calling it.
uint64_t new_object(uint64_t type, uint32_t) {
    if (g_turn != Turn::On || g_broken) return 0;
    for (const Pair& p : kTypes)
        if (type == g_shared + p.pc) return reinterpret_cast<uint64_t (*)(uint64_t, uint64_t)>(VP_VM_NEW_OBJECT)(g_shared + p.here, 0);
    return 0;
}

void find_step(uint64_t menus, uint64_t page, uint64_t story) {
    constexpr uint32_t kMostSteps = 64;
    constexpr uint64_t kCount = 8, kFirst = 0x28;
    static bool told;
    const uint64_t list = ref(ref(menus + kMenusSteps) + 0x10);
    uint32_t count = 0;
    if (!list || !peek(list + kCount, &count) || count > kMostSteps) count = 0;
    const bool tell = once(&told);
    if (tell) logf("[pe] menus de la historia: lista %#llx, %u pasos", static_cast<unsigned long long>(list), count);
    g_step_at = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint64_t step = ref(list + kFirst + 8 * uint64_t{i}), program = ref(step + kStepProgram), owner = ref(step + kStepOwner);
        uint64_t where = 0;
        peek(step + kStepAt, &where);
        if (tell) logf("[pe]   paso %u: guion %#x +%#llx, de la clase +%#llx", i, hash_of(program), static_cast<unsigned long long>(where), static_cast<unsigned long long>(ref(owner) - program));
        if (hash_of(program) != kStory || !owner || ref(owner + kOwnerMenus) != menus || ref(owner + kOwnerPage) != page || ref(owner + kOwnerStory) != story) continue;
        g_story = program, g_story_type = ref(owner), g_step = where, g_step_at = step + kStepAt;
    }
    if (tell) logf("[pe] menus de la historia: %s", g_step_at ? "encontrado quien los lleva" : "no encuentro quien los lleva");
}
bool get_ready() {
    static bool told;
    const uint64_t none = 0;
    uint64_t root = 0;
    if (!run(code_here(kPcRootOf), g_shared, 1, &none, &root, 1)) return false;
    root &= kPointer;
    const uint64_t menus = ref(root + kRootMenus), page = ref(root + kRootPage), story = ref(page + kPageStory);
    uint32_t page_type = 0;
    for (const Pair& p : kTypes)
        if (p.pc == kPcPage) page_type = p.here;
    const bool good = root && menus && story && ref(page) == g_shared + page_type && ref(page + kPageMenus) == menus;
    if (once(&told))
        logf("[pe] menus de la historia: raiz %#llx, menus %#llx, pagina %#llx (clase +%#llx), historia %#llx: %s", static_cast<unsigned long long>(root), static_cast<unsigned long long>(menus),
             static_cast<unsigned long long>(page), static_cast<unsigned long long>(ref(page) - g_shared), static_cast<unsigned long long>(story), good ? "bien" : "no cuadra");
    g_menus_type = good ? ref(menus) : 0, g_step_at = 0;
    memset(g_self, 0, sizeof g_self);
    if (!good) return true;
    g_self[0] = g_shared + kPcTickType, g_self[1] = story, g_self[2] = menus;
    return find_step(menus, page, story), true;
}

uint64_t place_here(uint64_t from, uint64_t n) {
    const uint64_t code = g_shared + kCodeAt;
    const Pair* last = nullptr;
    for (const Pair& p : kCode)
        if (from - (code + p.pc) < kPattern) last = &p;
    if (last && n <= kPattern) return code + last->here + (from - (code + last->pc));
    for (const Pair& p : kTypes)
        if (from - (g_shared + p.pc) < kTypeBytes) return from - p.pc + p.here;
    for (const Pair& p : kStoryCode)
        if (story_known() && from - (g_story + kCodeAt + p.pc) < kRestBytes) return from - p.pc + p.here;
    if (g_menus_type && from - (g_shared + kPcMenusType) < kTypeBytes) return from - (g_shared + kPcMenusType) + g_menus_type;
    return from;
}
bool in_methods(uint64_t from) {
    for (const Pair& p : kTypes) {
        const uint64_t type = g_shared + p.here;
        if (from - at<uint64_t>(type + kTypeMethods) < 8ull * at<uint16_t>(type + kTypeMethodCount)) return true;
    }
    return false;
}
uint64_t value_there(uint64_t from, uint64_t v) {
    if (from == g_step_at) return v == g_step ? kPcStoryStep : v;
    const uint64_t p = v & kPointer;
    for (const Pair& t : kTypes)
        if (p == g_shared + t.here) return g_shared + t.pc;
    if (g_menus_type && p == g_menus_type) return g_shared + kPcMenusType;
    if (g_step_at && p == g_story_type) return g_story + kPcStoryType;
    for (const Pair& t : kStoryTypes)
        if (story_known() && p == g_story + t.here) return g_story + t.pc;
    if (v < kCode[sizeof kCode / sizeof kCode[0] - 1].here + 1ull && in_methods(from))
        for (const Pair& c : kCode)
            if (v == c.here) return c.pc;
    return v;
}

void to_mod() {
    Ref what = {kPcTick, g_shared};
    const uint64_t args[1] = {reinterpret_cast<uint64_t>(g_self)};
    uint64_t ret[2] = {};
    reinterpret_cast<MsFn<void, uint64_t, Ref*, uint32_t, const uint64_t*, uint64_t*, uint32_t>>(g_image + kPcInvoke)(g_visit.context, &what, 1, args, ret, 1);
}
bool asks() {
    g_asked = false, g_turn = Turn::Asking;
    to_mod();
    g_turn = Turn::Off;
    return g_asked;
}

}

void pc_invoke_install(uint64_t image) { g_image = image; }
uint64_t pc_invoke_call(PcCall which) {
    return which == PcCall::Invoke ? reinterpret_cast<uint64_t>(&Ms<&invoke>::call) : which == PcCall::NewObject ? reinterpret_cast<uint64_t>(&Ms<&new_object>::call) : 0;
}
bool pc_invoke_changed() { return VP_SCRIPT_INVOKE && g_image && *reinterpret_cast<const volatile uint8_t*>(g_image + kPcInvoke) != 0x56; }
bool pc_invoke_opens(uint64_t at, uint64_t n) { return VP_SCRIPT_INVOKE && g_image && at == g_image + kPcInvoke && n <= 16; }

void pc_invoke_turn() {
    static bool told, told_late;
    if (g_broken || g_turn != Turn::Off || in_call() || !pooled(running()) || !asks()) return;
    if (clock_needs_own()) return;
    g_script = find_script(), g_shared = g_script ? find_shared(g_script) : 0;
    uint64_t code = 0;
    if (!g_shared || !peek(g_shared + kProgramCode, &code) || code != g_shared + kCodeAt) {
        if (once(&told_late)) logf("[pe] un mod pide algo al guion del juego, y aun no esta: %#llx, %#llx", static_cast<unsigned long long>(g_script), static_cast<unsigned long long>(g_shared));
        return;
    }
    if (once(&told)) logf("[pe] un mod pide algo al guion %#x; entro en el, %#llx", kMainScript, static_cast<unsigned long long>(g_script));
    if (!enter()) g_broken = true, logf("[pe] guion del juego: no deja entrar");
    else if (get_ready()) {
        g_turn = Turn::On;
        to_mod();
        g_turn = Turn::Off;
    }
    leave();
}

bool pc_invoke_reading() { return g_turn != Turn::Off; }
bool pc_invoke_read(uint64_t from, void* to, uint64_t n) {
    if (g_turn == Turn::Asking) return g_asked = true, false;
    const uint64_t root = from - (g_shared + kCodeAt + kPcRootOf);
    if (root < sizeof kPcRootCode && n <= sizeof kPcRootCode - root) return memcpy(to, kPcRootCode + root, n), true;
    const uint64_t here = place_here(from, n);
    if (!host_readable(here, n)) return false;
    memcpy(to, reinterpret_cast<const void*>(here), n);
    for (const Pair& p : kStoryCode) {
        const uint64_t type = g_story + kCodeAt + p.pc + kRestType;
        uint8_t* const shown = static_cast<uint8_t*>(to) + (type - from);
        if (story_known() && type - from < n && *shown == kRestHere) *shown = kRestPc;
    }
    if (n == sizeof(uint64_t)) put(reinterpret_cast<uint64_t>(to), value_there(here, at<uint64_t>(here)));
    return true;
}

bool pc_invoke_aside() {
    if (g_turn != Turn::On) return false;
    leave(), g_turn = Turn::Off;
    return true;
}
void pc_invoke_again() {
    if (find_script() == g_script && enter()) g_turn = Turn::On;
    else g_broken = true, logf("[pe] guion del juego: se ha ido mientras el mod esperaba");
}

}
}
