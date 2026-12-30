#include "pc_props.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "../../host/core/props.h"
#include "../../host/core/world.h"
#include "../../host/ui/bc7.h"
#include "../../host/ui/own_tex.h"
#include "../../host/ui/texobj.h"
#include "../../payload/convert/convert.h"
#include "../rt/host_api.h"
#include "../rt/vfs.h"
#include "../web/picture.h"
#include "../win32/pcimage.h"
#include "abi.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class T> void put(uint64_t p, const T& v) { memcpy(reinterpret_cast<void*>(p), &v, sizeof v); }
uint64_t address(const void* p) { return reinterpret_cast<uint64_t>(p); }

uint64_t g_image;
PropsStats g_stats;

// ---- Buffers

constexpr int kBuffers = 512;
constexpr uint32_t kHasList = 1u << 31, kMostVertices = 1 << 16, kShown = 8, kPcRaw = 0x80, kNoteRest = 0x800000FFu;

struct alignas(16) Buffer {
    uint64_t type;
    uint32_t count;
    uint16_t stride, flags, kind, tracked;
    uint32_t spare;
    uint64_t data, more, view, gap, raw;
};
static_assert(sizeof(Buffer) == 0x40 && offsetof(Buffer, data) == 0x18 && offsetof(Buffer, view) == 0x28 && offsetof(Buffer, raw) == 0x38);
struct Source { const void* from; uint64_t bytes, given; };
struct Counts { uint32_t pieces, triangles, points; };
struct Mended { bool changed; Counts was, now; };

Buffer g_buffers[kBuffers];
Mended g_mended[kBuffers];
int g_used;
alignas(16) uint8_t g_no_raw[64];

using Make = bool(Buffer*, uint32_t count, uint32_t stride, uint32_t use, const Source*, uint32_t flags, uint32_t access);

Counts counts_of(const uint32_t* list) { return {list[0] & 0xFFFF, list[1] & 0xFFFF, list[2]}; }

// ---- Mesh notes and constants: seen to just before the mod shows its model

constexpr uint64_t kGroupAt = 0x1E40, kModelSize = 0x2150, kShaderAt = 0x1E80, kShaderHead = 0x38;
constexpr int kFresh = 8;
constexpr uint32_t kLooks = 256;
struct Fresh { uint64_t block; uint32_t looks; };
Fresh g_fresh[kFresh];
int g_next_fresh;
bool g_any_fresh;

constexpr uint64_t kArena = 64 << 10, kMostConstants = 4096, kConstantAlign = 256;
uint8_t *g_arena, *g_arena_end, *g_unsent;

void send_constants() {
    if (g_unsent && g_unsent < g_arena) ui::tex_publish(g_unsent, static_cast<size_t>(g_arena - g_unsent));
    g_unsent = g_arena;
}
void remember(uint64_t block) {
    for (Fresh& f : g_fresh)
        if (f.block == block) return void(f.looks = kLooks);
    g_fresh[g_next_fresh] = {block, kLooks}, g_next_fresh = (g_next_fresh + 1) % kFresh;
    g_any_fresh = true;
}

uint64_t* memory(uint64_t* out, uint64_t bytes) {
    out[0] = out[1] = 0;
    if (!bytes || bytes > kMostConstants) return out;
    const uint64_t room = (bytes + kConstantAlign - 1) & ~(kConstantAlign - 1);
    if (!g_arena || static_cast<uint64_t>(g_arena_end - g_arena) < room) {
        send_constants();
        uint8_t* const fresh = static_cast<uint8_t*>(props_game().take(kArena + kConstantAlign));
        if (!fresh) return out;
        g_arena = reinterpret_cast<uint8_t*>((address(fresh) + kConstantAlign - 1) & ~(kConstantAlign - 1));
        g_arena_end = g_arena + kArena, g_unsent = g_arena;
    }
    memset(g_arena, 0, room);
    out[0] = address(g_arena), g_arena += room;
    return out;
}

// ---- For finding out why a mod turns down a model of the console game: once per model, what it holds and what the mod
// reads of it go to logs/model-N.bin, to look at on a PC. Files in logs/ are not read back.

constexpr int kModelNotes = 12;
constexpr uint32_t kNoteRoom = 3 << 20, kNoteReads = 160, kNoteParts = 600, kNoteMagic = 0x444F4D56;
constexpr uint64_t kLowest = 0x10000, kHighest = 1ull << 47;
struct Part { uint64_t from; uint32_t size, what; };
enum : uint32_t { kHeld = 1, kRead = 2, kRefused = 3, kRoot = 4 };
uint8_t* g_note;
uint32_t g_note_used, g_note_reads;
int g_notes;
uint64_t g_noted_models[kModelNotes];

uint32_t held_of(uint64_t p, uint32_t most) {
    if (p < kLowest || p >= kHighest || !host_readable(p, 8)) return 0;
    while (!host_readable(p, most)) most /= 2;
    return most;
}
bool keep_part(uint64_t from, uint32_t size, uint32_t what, const void* data) {
    const uint32_t bytes = data ? (size + 7) & ~7u : 0;
    if (kNoteRoom - g_note_used < sizeof(Part) + bytes) return false;
    const Part part = {from, size, what};
    memcpy(g_note + g_note_used, &part, sizeof part), g_note_used += sizeof part;
    if (data) memset(g_note + g_note_used, 0, bytes), memcpy(g_note + g_note_used, data, size), g_note_used += bytes;
    return true;
}
uint64_t next_of(uint64_t p, uint64_t offset) { return p >= kLowest && p < kHighest && host_readable(p + offset, 8) ? at<uint64_t>(p + offset) : 0; }

}
void pc_props_look(uint64_t object) {
    constexpr uint32_t kBig = 0x1000, kSmall = 0x200, kEnough = 0x80, kDeepest = 3;
    constexpr int kShaders = 8;
    const uint64_t display = next_of(object, 0x28), model = next_of(display, 8), group = next_of(model, 0x10), list = next_of(group, 0x10);
    if (g_notes == kModelNotes || g_note_reads || !next_of(list, 0)) return;
    for (int i = 0; i < g_notes; i++)
        if (g_noted_models[i] == model) return;
    if (!g_note && !(g_note = static_cast<uint8_t*>(malloc(kNoteRoom)))) return void(g_notes = kModelNotes);
    struct Place { uint64_t from; uint32_t size, depth; };
    static Place places[kNoteParts];
    uint32_t count = 0;
    const auto add = [&](uint64_t p, uint32_t most, uint32_t depth) {
        if (p % 8 || count == kNoteParts) return;
        for (uint32_t i = 0; i < count; i++)
            if (p == places[i].from || (p > places[i].from && p + kEnough <= places[i].from + places[i].size)) return;
        const uint32_t size = held_of(p, most);
        if (size) places[count++] = {p, size, depth};
    };
    add(object, kSmall, kDeepest), add(display, kSmall, 0), add(model, kSmall, 0), add(group, kSmall, 0), add(list, kSmall, 0);
    for (int i = 0; i < kShaders; i++) {
        const uint64_t shader = next_of(list, i * 8);
        add(shader, kSmall, 0), add(next_of(shader, 0), kBig, 0), add(next_of(shader, 0x10), kSmall, 0);
    }
    for (uint64_t at_offset = 0x18; at_offset < 0x80; at_offset += 8) add(next_of(model, at_offset), kBig, 0);
    g_note_used = 0;
    const uint64_t head[4] = {kNoteMagic, object, display, model};
    keep_part(0, sizeof head, kRoot, head);
    for (uint32_t i = 0; i < count; i++) {
        const Place here = places[i];
        if (!host_readable(here.from, here.size) || !keep_part(here.from, here.size, kHeld, reinterpret_cast<const void*>(here.from))) continue;
        for (uint32_t o = 0; here.depth < kDeepest && o + 8 <= here.size; o += 8) add(at<uint64_t>(here.from + o), kSmall, here.depth + 1);
    }
    g_noted_models[g_notes++] = model, g_note_reads = 1;
}
namespace {
void save_note() {
    if (!g_note_reads) return;
    char name[32];
    snprintf(name, sizeof name, "logs/model-%02d.bin", g_notes - 1);
    const bool ok = vfs_write(name, g_note, g_note_used);
    logf("[pe] modelos propios: %s: modelo %#llx, %u bytes, %u lecturas%s", name, static_cast<unsigned long long>(g_noted_models[g_notes - 1]), g_note_used, g_note_reads - 1, ok ? "" : ", no se pudo guardar");
    g_note_reads = 0;
}

// ---- Objects

constexpr uint32_t kObjectReturns = kPcPropObject + 10;
constexpr uint64_t kObjectDisplay = 0x28, kDisplayModel = 8;
uint64_t g_usual_ped, g_last_object;

VP_MS uint64_t ped_or_object(const uint64_t* who) {
    if (!g_image || address(__builtin_return_address(0)) != g_image + kObjectReturns) return reinterpret_cast<MsFn<uint64_t, const uint64_t*>>(g_usual_ped)(who);
    const uint64_t object = who ? world_real_object({who[0], who[1]}) : 0;
    if (object) g_last_object = object, pc_props_look(object);
    return object;
}

// ---- Pictures

constexpr int kPictures = 128;
constexpr uint32_t kWaiting = 1, kFailed = 6, kReady = 9, kLeastSide = 64, kMostSide = 2048, kStarted = 4, kPage = 4096;
constexpr uint64_t kRow = 0x108, kRowState = 0, kRowNumber = 0x90, kRowCount = 0x3B9C, kRowsAt = 0x3BA0;
constexpr uint64_t kStoreClock = 8, kStoreItems = 0x38, kStoreStride = 0x40, kStoreCount = 0x44;
constexpr size_t kView = 0x28, kViewAt = 0x60, kViewTexture = kViewAt + 8, kStreamed = 0x44;
constexpr uint8_t kStreamedBit = 0x40;
constexpr uint64_t kMostFile = 32 << 20;
constexpr uint32_t kColour = 0xC8E8C282;
constexpr uint32_t kCardFormat = 0x1FF;

struct Request { uint64_t name, text[2], bytes, length, one, rest[2]; };
static_assert(offsetof(Request, bytes) == 0x18 && offsetof(Request, length) == 0x20);
struct Picture {
    alignas(16) uint8_t object[ui::kOwnObject];
    uint64_t holder[7], texture;
    uint32_t* card;
    std::string* file;
    uint64_t name, mark;
    uint32_t length;
    bool colour, coloured;
};
Picture g_pictures[kPictures];
uint64_t g_items[kPictures];
alignas(16) uint8_t g_rows[kPictures][kRow], g_manager[kRowsAt + 8];
int g_picture_count;
bool g_worker;

uint64_t mark_of(const void* from, uint64_t n) {
    uint64_t h = 0xCBF29CE484222325ull;
    const uint8_t* const p = static_cast<const uint8_t*>(from);
    for (uint64_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}
uint64_t picture_hash(uint64_t, const char* name) { return name ? mark_of(name, strlen(name)) : 0; }
uint64_t* picture_name(uint64_t* out, const char*, uint64_t) { return out; }

void state(int n, uint32_t s) { __atomic_store_n(reinterpret_cast<uint32_t*>(g_rows[n] + kRowState), s, __ATOMIC_RELEASE); }

uint32_t g_turn;
void rest() {
    constexpr uint32_t kTurn = 2;
    if (host_ms() - g_turn < kTurn) return;
    host_wait(0);
    g_turn = host_ms();
}

const char* finish(Picture& p) {
    int w = 0, h = 0;
    uint32_t* const px = web::picture_decode(*p.file, &w, &h, &rest);
    if (!px) return "no se entiende la imagen";
    const uint32_t side = static_cast<uint32_t>(w);
    uint32_t card[ui::kCardWords];
    uint8_t* pixels = nullptr;
    const char* why = w != h || side < kLeastSide || side > kMostSide || side & (side - 1) ? "la imagen no es cuadrada o tiene un lado raro" :
                      !ui::own_tex_blank(p.object, card) ? "no hay textura que copiar" :
                      !(p.card = props_take_card()) ? "no quedan fichas del juego" :
                      !(pixels = static_cast<uint8_t*>(props_game().take(side * side + kPage))) ? "sin memoria" : nullptr;
    if (!why) {
        pixels = reinterpret_cast<uint8_t*>((address(pixels) + kPage - 1) & ~uint64_t{kPage - 1});
        for (uint32_t by = 0; by < side / 4; by++)
            for (uint32_t bx = 0; bx < side / 4; bx++) {
                uint32_t block[16];
                for (uint32_t i = 0; i < 16; i++) block[i] = px[(by * 4 + i / 4) * side + bx * 4 + i % 4];
                ui::bc7_encode(block, pixels + ui::block16_offset(bx, by, side));
                if (bx % 32 == 31) rest();
            }
        for (uint32_t done = 0; done < side * side; done += kPage) ui::tex_publish(pixels + done, kPage), rest();
        ui::card_blocks(card, address(pixels), side, ui::kCardBc7);
        memcpy(p.card, card, sizeof card), ui::tex_publish(p.card, sizeof card);
        const uint64_t o = address(p.object);
        put(o + kView, o + kViewAt), put(o + kViewTexture, o), put(o + ui::kTexCard, address(p.card));
        put(o + ui::kTexWidth, static_cast<uint16_t>(side)), put(o + ui::kTexHeight, static_cast<uint16_t>(side)), put(o + ui::kTexBytes, side * side);
        put(o + ui::kTexPixels, address(pixels));
        p.object[kStreamed] &= static_cast<uint8_t>(~kStreamedBit);
    }
    free(px);
    return why;
}

void work() {
    constexpr uint32_t kRest = 30;
    for (;;) {
        for (int n = 0; n < __atomic_load_n(&g_picture_count, __ATOMIC_ACQUIRE); n++) {
            Picture& p = g_pictures[n];
            uint8_t object[ui::kOwnObject];
            uint32_t card[ui::kCardWords];
            if (!p.file || !ui::own_tex_blank(object, card)) continue;
            g_turn = host_ms();
            const char* const why = finish(p);
            delete p.file, p.file = nullptr;
            if (why) g_stats.failed++, logf("[pe] modelos propios: imagen %d: %s", n, why);
            else g_stats.pictures++;
            state(n, why ? kFailed : kReady);
        }
        host_wait(kRest);
    }
}

uint32_t start_picture(uint64_t manager, int32_t* index, const Request* r) {
    *index = -1;
    const uint32_t length = r ? static_cast<uint32_t>(r->length) : 0;
    if (manager != address(g_manager) || !length || length > kMostFile || !r->bytes || !host_readable(r->bytes, length)) return 0;
    const uint64_t mark = mark_of(reinterpret_cast<const void*>(r->bytes), length);
    for (int n = 0; n < g_picture_count; n++)
        if (g_pictures[n].name == r->name && g_pictures[n].length == length && g_pictures[n].mark == mark) return *index = n, kStarted;
    if (g_picture_count == kPictures || (!g_worker && !(g_worker = host_start_script(&work, true)))) return 0;
    const int n = g_picture_count;
    Picture& p = g_pictures[n];
    p.name = r->name, p.mark = mark, p.length = length;
    p.file = new std::string(reinterpret_cast<const char*>(r->bytes), length);
    p.texture = address(p.object), p.holder[6] = address(&p.texture);
    g_items[n] = address(p.holder);
    put(address(g_rows[n]) + kRowNumber, static_cast<uint32_t>(n)), state(n, kWaiting);
    __atomic_store_n(&g_picture_count, n + 1, __ATOMIC_RELEASE);
    put(address(g_manager) + kRowCount, static_cast<uint32_t>(n + 1));
    put(g_image + kPcPictureStore + kStoreCount, static_cast<uint32_t>(n + 1));
    return *index = n, kStarted;
}

uint8_t find_slot(const uint8_t* desc, uint32_t name, uint8_t kind) {
    // Every slot has two names. The game looks through all the first ones, then through all the second ones.
    constexpr uint64_t kSlots = 0x50, kCount = 4, kSlot = 16, kNames[] = {0, 4}, kKind = 12;
    const uint64_t slots = desc ? at<uint64_t>(address(desc) + kSlots) : 0;
    if (slots && g_note_reads && host_readable(slots, desc[kCount] * kSlot)) keep_part(slots, desc[kCount] * kSlot, kHeld, reinterpret_cast<const void*>(slots));
    for (const uint64_t which : kNames)
        for (uint32_t i = 0; slots && i < desc[kCount]; i++)
            if (at<uint32_t>(slots + i * kSlot + which) == name && at<uint8_t>(slots + i * kSlot + kKind) == kind) return static_cast<uint8_t>(i + 1);
    return 0;
}

bool follow(uint64_t* p, uint64_t offset) { return host_readable(*p + offset, 8) && (*p = at<uint64_t>(*p + offset)) >= 0x10000; }
// Whether the model being replaced keeps this kind of picture as plain numbers: pictures of colours are normally kept as seen.
bool stock_is_plain(uint32_t name) {
    uint64_t shader = g_last_object;
    if (!shader || !follow(&shader, kObjectDisplay) || !follow(&shader, kDisplayModel) || !follow(&shader, 0x10) || !follow(&shader, 0x10) || !follow(&shader, 0)) return false;
    uint64_t desc = shader, picture = shader;
    if (!follow(&desc, 0) || !follow(&desc, 0) || !host_readable(desc, 0x58)) return false;
    const uint8_t slot = find_slot(reinterpret_cast<const uint8_t*>(desc), name, 0);
    if (!slot || !follow(&picture, 0x10) || !follow(&picture, at<uint16_t>(at<uint64_t>(desc + 0x50) + (slot - 1) * 16 + 8) * 8ull)) return false;
    if (picture >> 63 || !follow(&picture, 0x18) || !host_readable(picture, 32)) return false;
    const uint32_t format = at<uint32_t>(picture + 4) >> ui::kFormatAt & kCardFormat;
    return format == 169 || format == 171 || format == 173 || format == ui::kCardBc7;
}

void set_picture(uint64_t group, uint32_t name, uint64_t texture) {
    if (!group || !texture) return;
    for (int n = 0; n < g_picture_count; n++) {
        Picture& p = g_pictures[n];
        if (address(p.object) != texture || p.coloured) continue;
        p.coloured = true, p.colour = name == kColour && !stock_is_plain(name);
        if (!p.colour) continue;
        p.card[1] = (p.card[1] & ~(kCardFormat << ui::kFormatAt)) | (ui::kCardBc7 + 1) << ui::kFormatAt;
        ui::tex_publish(p.card, sizeof(uint32_t) * ui::kCardWords);
    }
    reinterpret_cast<void (*)(uint64_t, uint32_t, uint64_t)>(props_game().set_picture)(group, name, texture);
    const uint64_t block = group - kGroupAt;
    // A mod may also try a picture on a passing copy of a material: only a whole new model holds its shader here.
    if (host_readable(block, kModelSize) && at<uint64_t>(block + kShaderAt) == block + kShaderAt + kShaderHead) remember(block);
}

}

bool pc_props_on() { return props_known(); }
PropsStats pc_props_stats() { return g_stats; }

uint64_t pc_props_buffer(uint32_t count, uint32_t stride, uint32_t use, const uint64_t* data, uint32_t flags, uint8_t access) {
    if (!props_game().make_buffer || !data || !data[0] || stride != 4 || !count || data[1] != uint64_t{count} * stride || g_used == kBuffers) return g_stats.refused++, 0;
    const uint32_t* const words = reinterpret_cast<const uint32_t*>(data[0]);
    std::vector<uint32_t> list;
    const bool pieces = words[0] & kHasList;
    if (pieces && (count < 3 || convert::pieces(words, count, kMostVertices, &list))) return g_stats.refused++, 0;
    const Source source = {pieces ? list.data() : words, pieces ? list.size() * 4 : data[1], 0};
    Buffer& b = g_buffers[g_used];
    memset(&b, 0, sizeof b);
    b.type = props_game().buffer_class;
    const uint32_t made = static_cast<uint32_t>(source.bytes / 4);
    if (!reinterpret_cast<Make*>(props_game().make_buffer)(&b, made, stride, use & 3, &source, (flags & ~kPcRaw) | kShown, access & 3) || !b.data || !b.view) return g_stats.refused++, 0;
    if (!b.raw) b.raw = address(g_no_raw);
    g_mended[g_used] = {};
    if (pieces) {
        const Counts was = counts_of(words), now = counts_of(list.data());
        g_mended[g_used] = {memcmp(&was, &now, sizeof was) != 0, was, now};
        g_stats.mended += made != count || memcmp(list.data(), words, source.bytes) != 0;
    }
    return g_used++, g_stats.made++, address(&b);
}

void pc_props_seen(uint64_t from, uint64_t n, const void* got) {
    if (!g_note_reads || g_note_reads > kNoteReads || n > 0x1000) return;
    if (keep_part(from, static_cast<uint32_t>(n), got ? kRead : kRefused, got)) g_note_reads++;
    // A model is read this much at a time, and the rest of it lies right behind.
    constexpr uint64_t kModelRead = 0x100, kStep = 0x1000, kRest = 0x4000;
    for (uint64_t o = 0; got && n == kModelRead && o < kRest && host_readable(from + o, kStep); o += kStep) keep_part(from + o, kStep, kHeld, reinterpret_cast<const void*>(from + o));
}

bool pc_props_note(uint8_t* note) {
    struct Note { uint64_t buffer; uint16_t pieces, triangles; uint32_t points; } n;
    static_assert(sizeof n == 16);
    memcpy(&n, note, sizeof n);
    const uint64_t place = n.buffer - address(g_buffers), i = place / sizeof(Buffer);
    if (n.buffer < address(g_buffers) || i >= static_cast<uint64_t>(g_used) || place % sizeof(Buffer) || !g_mended[i].changed) return false;
    const Mended& m = g_mended[i];
    if (n.pieces != m.was.pieces || n.triangles != m.was.triangles || (n.points >> 8 & 0x7FFFFF) != m.was.points) return false;
    n.pieces = static_cast<uint16_t>(m.now.pieces), n.triangles = static_cast<uint16_t>(m.now.triangles);
    n.points = (n.points & kNoteRest) | m.now.points << 8;
    memcpy(note, &n, sizeof n);
    return g_stats.noted++, true;
}

void pc_props_read() {
    if (g_unsent != g_arena) send_constants();
    if (!g_any_fresh) return;
    g_any_fresh = false;
    for (Fresh& f : g_fresh) {
        if (!f.looks) continue;
        f.looks--, g_any_fresh = true;
        for (uint64_t p = f.block; p + 16 <= f.block + kGroupAt; p += 8)
            if (at<uint64_t>(p) - address(g_buffers) < sizeof g_buffers) pc_props_note(reinterpret_cast<uint8_t*>(p));
    }
}
void pc_props_frame() {
    if (!g_image) return;
    save_note();
    put(g_image + kPcPictureStore + kStoreClock, at<uint32_t>(g_image + kPcPictureStore + kStoreClock) + 1);
    if (g_unsent != g_arena) send_constants();
    static PropsStats told;
    if (!memcmp(&told, &g_stats, sizeof told)) return;
    static uint32_t since;
    constexpr uint32_t kQuiet = 5000;
    if (host_ms() - since < kQuiet) return;
    since = host_ms(), told = g_stats;
    logf("[pe] modelos propios: %u buferes (%u arreglados, %u notas corregidas, %u rechazados), %u imagenes (%u malas)", told.made, told.mended, told.noted, told.refused, told.pictures, told.failed);
}

uint64_t pc_props_ped(uint64_t usual) { return g_usual_ped = usual, reinterpret_cast<uint64_t>(&ped_or_object); }

uint64_t pc_props_call(PcCall which) {
    switch (which) {
    case PcCall::PropBuffer: return reinterpret_cast<uint64_t>(&Ms<&pc_props_buffer>::call);
    case PcCall::PropMemory: return reinterpret_cast<uint64_t>(&Ms<&memory>::call);
    case PcCall::PictureHash: return reinterpret_cast<uint64_t>(&Ms<&picture_hash>::call);
    case PcCall::PictureName: return reinterpret_cast<uint64_t>(&Ms<&picture_name>::call);
    case PcCall::PictureStart: return reinterpret_cast<uint64_t>(&Ms<&start_picture>::call);
    case PcCall::PictureSlot: return reinterpret_cast<uint64_t>(&Ms<&find_slot>::call);
    case PcCall::PictureSet: return reinterpret_cast<uint64_t>(&Ms<&set_picture>::call);
    default: return 0;
    }
}

void pc_props_install(uint64_t base) {
    if (!pc_props_on()) return;
    g_image = base;
    put(address(g_manager) + kRowCount, uint32_t{0}), put(address(g_manager) + kRowsAt, address(g_rows));
    put(base + kPcPictureManagerAt, address(g_manager));
    memset(reinterpret_cast<void*>(base + kPcPictureStore), 0, kPcPictureStoreSize);
    put(base + kPcPictureStore + kStoreItems, address(g_items));
    put(base + kPcPictureStore + kStoreStride, static_cast<uint32_t>(sizeof g_items[0]));
    put(base + kPcPictureHashSeed, uint64_t{0}), put(base + kPcPropMemoryFlag, uint32_t{0});
    pc_known(kPcPictureManagerAt, 8), pc_known(kPcPictureStore, kPcPictureStoreSize), pc_known(kPcPictureHashSeed, 8), pc_known(kPcPropMemoryFlag, 4);
}

}
}
