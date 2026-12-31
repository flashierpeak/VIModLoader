#include "langpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef VP_LANGPACK_TEST
#include "vfs.h"
#include "vfs_disk.h"
#endif

namespace vp {
namespace pe {

bool langpack_head_good(const PackHead& h, uint64_t file_size) {
    if (h.magic != kPackMagic || h.version != kPackVersion || !h.count || h.count > kPackMost) return false;
    return file_size == sizeof(PackHead) + uint64_t{h.count} * 8 + h.text_size;
}

int64_t langpack_index(const uint32_t* hashes, uint32_t count, uint32_t hash) {
    uint32_t low = 0, high = count;
    while (low < high) {
        const uint32_t mid = low + (high - low) / 2;
        if (hashes[mid] < hash) low = mid + 1;
        else high = mid;
    }
    return low < count && hashes[low] == hash ? int64_t{low} : int64_t{-1};  // not plain -1: with an unsigned low it becomes 0xFFFFFFFF
}

namespace {

// Same layout as the entries in labels.cpp: the game calls methods[2] to get the text.
struct Item { const uint64_t* methods; const char* text; };
struct Slot { uint32_t hash; Item* item; };

struct Pack {
    int disk = -1;               // file in the disk index, or -1 when it is in memory
    const char* memory = nullptr;
    uint32_t count = 0, text_size = 0;
    uint32_t* hashes = nullptr;
    uint32_t* offsets = nullptr;
    uint64_t texts_at = 0;
};

Pack g_pack;
const uint64_t* g_methods;
void (*g_log)(const char*);
bool g_on, g_gave_up;
Slot* g_slots;
uint32_t g_slot_count, g_used;
int g_lock;
#ifdef VP_LANGPACK_TEST
const char* g_test_memory;
uint64_t g_test_size;
#endif

struct Hold {
    Hold() { while (__atomic_exchange_n(&g_lock, 1, __ATOMIC_ACQUIRE)) {} }
    ~Hold() { __atomic_store_n(&g_lock, 0, __ATOMIC_RELEASE); }
};

char g_status[160];

void say(const char* line) {
    snprintf(g_status, sizeof g_status, "%s", line);
    if (g_log) g_log(line);
}

bool read(uint64_t at, void* out, size_t n) {
    if (g_pack.memory) return memcpy(out, g_pack.memory + at, n), true;
#ifdef VP_LANGPACK_TEST
    return false;
#else
    for (size_t done = 0; done < n;) {
        const int64_t got = disk_read(g_pack.disk, at + done, static_cast<char*>(out) + done, n - done);
        if (got <= 0) return false;
        done += static_cast<size_t>(got);
    }
    return true;
#endif
}

[[maybe_unused]] bool ends(const char* s, const char* end) {
    const size_t n = strlen(s), m = strlen(end);
    return n >= m && !strcmp(s + n - m, end);
}

// The first *.vilang the loader brought from the mods folder (on its disk, or small enough to be in memory).
bool find_file(uint64_t* size) {
#ifndef VP_LANGPACK_TEST
    for (int i = 0; i < disk_count(); i++)
        if (ends(disk_name(i), ".vilang")) return g_pack.disk = i, *size = disk_at(i)->size, true;
    for (int i = 0; i < kVfsFiles; i++) {
        const VfsFile& f = vfs_table()[i];
        if (!f.removed && f.data && ends(f.name, ".vilang")) return g_pack.memory = f.data, *size = f.size, true;
    }
#else
    if (g_test_memory) return g_pack.memory = g_test_memory, *size = g_test_size, true;
#endif
    return false;
}

bool grow() {
    const uint32_t count = g_slot_count ? g_slot_count * 2 : 4096;
    Slot* const slots = static_cast<Slot*>(calloc(count, sizeof(Slot)));
    if (!slots) return false;
    for (uint32_t i = 0; i < g_slot_count; i++) {
        if (!g_slots[i].item) continue;
        uint32_t k = g_slots[i].hash & (count - 1);
        while (slots[k].item) k = (k + 1) & (count - 1);
        slots[k] = g_slots[i];
    }
    // The old table stays: another thread may be reading an item it found there, and items are never freed.
    g_slots = slots, g_slot_count = count;
    return true;
}

Item* make(uint32_t index) {
    const uint32_t from = g_pack.offsets[index], to = index + 1 < g_pack.count ? g_pack.offsets[index + 1] : g_pack.text_size;
    if (from >= to || to > g_pack.text_size) return nullptr;
    const uint32_t n = to - from;
    char* const text = static_cast<char*>(malloc(n + 1));
    Item* const item = static_cast<Item*>(malloc(sizeof(Item)));
    if (!text || !item || !read(g_pack.texts_at + from, text, n)) return free(text), free(item), nullptr;
    text[n] = 0;
    item->methods = g_methods, item->text = text;
    return item;
}

}

bool langpack_install(const uint64_t* methods, void (*log)(const char*)) {
    if (g_on || g_gave_up) return g_on;
    g_methods = methods, g_log = log;
    uint64_t size = 0;
    if (!find_file(&size)) return false;
    PackHead h{};
    char line[160];
    if (size < sizeof h || !read(0, &h, sizeof h) || !langpack_head_good(h, size)) {
        say("language pack: the .vilang file is not a pack of this version, the game keeps its own texts");
        return g_gave_up = true, false;
    }
    g_pack.count = h.count, g_pack.text_size = h.text_size, g_pack.texts_at = sizeof h + uint64_t{h.count} * 8;
    g_pack.hashes = static_cast<uint32_t*>(malloc(size_t{h.count} * 4));
    g_pack.offsets = static_cast<uint32_t*>(malloc(size_t{h.count} * 4));
    bool good = g_pack.hashes && g_pack.offsets && read(sizeof h, g_pack.hashes, size_t{h.count} * 4) && read(sizeof h + uint64_t{h.count} * 4, g_pack.offsets, size_t{h.count} * 4);
    for (uint32_t i = 1; good && i < h.count; i++) good = g_pack.hashes[i - 1] < g_pack.hashes[i] && g_pack.offsets[i - 1] <= g_pack.offsets[i];
    if (!good) {
        free(g_pack.hashes), free(g_pack.offsets), g_pack = Pack{};
        say("language pack: could not read it whole, or its labels are not in order; the game keeps its own texts");
        return g_gave_up = true, false;
    }
    snprintf(line, sizeof line, "language pack: %u texts (%u KB)", h.count, h.text_size >> 10);
    say(line);
    return g_on = true;
}

#ifdef VP_LANGPACK_TEST
void langpack_test_memory(const char* data, uint64_t size) { g_test_memory = data, g_test_size = size; }
#endif

const char* langpack_status() { return g_status; }

void langpack_not_found() {
    if (g_on || g_gave_up) return;
    int files = 0;
#ifndef VP_LANGPACK_TEST
    files = disk_count();
    for (int i = 0; i < kVfsFiles; i++) files += vfs_table()[i].data && !vfs_table()[i].removed;
#endif
    char line[160];
    snprintf(line, sizeof line, "language pack: no .vilang file reached the game (%d mod files did)", files);
    say(line);
    g_gave_up = true;
}

bool langpack_on() { return __atomic_load_n(&g_on, __ATOMIC_ACQUIRE); }

const void* langpack_entry(uint32_t hash) {
    if (!hash || !langpack_on()) return nullptr;
    const int64_t index = langpack_index(g_pack.hashes, g_pack.count, hash);
    if (index < 0) return nullptr;
    const auto look = [hash]() -> Slot* {
        if ((g_used + 1) * 2 > g_slot_count && !grow()) return nullptr;
        uint32_t k = hash & (g_slot_count - 1);
        while (g_slots[k].item && g_slots[k].hash != hash) k = (k + 1) & (g_slot_count - 1);
        return &g_slots[k];
    };
    {
        const Hold hold;
        const Slot* const s = look();
        if (!s) return nullptr;
        if (s->item) return s->item;
    }
    // The text is read without the lock: reading the disk can hand the thread over to the loader for a moment.
    Item* const item = make(static_cast<uint32_t>(index));
    if (!item) return nullptr;
    const Hold hold;
    Slot* const s = look();
    if (!s) return nullptr;
    if (s->item) {  // another thread was quicker: nobody has seen ours yet
        free(const_cast<char*>(item->text)), free(item);
        return s->item;
    }
    *s = {hash, item}, g_used++;
    return item;
}

}
}
