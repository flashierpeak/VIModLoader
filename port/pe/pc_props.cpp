#include "pc_props.h"

#include <stddef.h>
#include <string.h>

#include "../../payload/convert/convert.h"

namespace vp {
namespace pe {
namespace {

constexpr int kBuffers = 512;
constexpr uint32_t kHasList = 1u << 31, kMostVertices = 1 << 16, kShown = 8, kPcRaw = 0x80, kNoteLow = 0xFF;
constexpr uint64_t kNoteHigh = uint64_t{1} << 31;

struct alignas(16) Buffer {
    uint64_t type;
    uint32_t count;
    uint16_t stride, flags, kind, tracked;
    uint32_t spare;
    uint64_t data, more, view, gap, raw;
};
static_assert(sizeof(Buffer) == 0x40 && offsetof(Buffer, data) == 0x18 && offsetof(Buffer, view) == 0x28 && offsetof(Buffer, raw) == 0x38);
struct Source { const void* from; uint64_t bytes, given; };
struct Counts { uint64_t data; uint32_t pieces, triangles, points; };

PropsGame g_game;
PropsStats g_stats;
Buffer g_buffers[kBuffers];
Counts g_counts[kBuffers];
int g_used;
alignas(16) uint8_t g_no_raw[64];

using Make = bool(Buffer*, uint32_t count, uint32_t stride, uint32_t use, const Source*, uint32_t flags, uint32_t access);

}

void pc_props_install(const PropsGame& game) { g_game = game; }
PropsStats pc_props_stats() { return g_stats; }

uint64_t pc_props_buffer(uint32_t count, uint32_t stride, uint32_t use, const uint64_t* data, uint32_t flags, uint8_t access) {
    if (!g_game.make_buffer || !data || !data[0] || stride != 4 || !count || data[1] != uint64_t{count} * stride || g_used == kBuffers) return g_stats.refused++, 0;
    const uint32_t* const words = reinterpret_cast<const uint32_t*>(data[0]);
    std::vector<uint32_t> list;
    const bool pieces = words[0] & kHasList;
    if (pieces && convert::pieces(words, count, kMostVertices, &list)) return g_stats.refused++, 0;
    const Source source = {pieces ? list.data() : words, pieces ? list.size() * 4 : data[1], 0};
    Buffer& b = g_buffers[g_used];
    memset(&b, 0, sizeof b);
    b.type = g_game.buffer_class;
    const uint32_t made = static_cast<uint32_t>(source.bytes / 4);
    if (!reinterpret_cast<Make*>(g_game.make_buffer)(&b, made, stride, use & 3, &source, (flags & ~kPcRaw) | kShown, access & 3) || !b.data || !b.view) return g_stats.refused++, 0;
    if (!b.raw) b.raw = reinterpret_cast<uint64_t>(g_no_raw);
    if (pieces) g_counts[g_used] = {b.data, list[0] & 0xFFFF, list[1], list[2]}, g_stats.mended += made != count || memcmp(list.data(), words, source.bytes) != 0;
    return g_used++, g_stats.made++, reinterpret_cast<uint64_t>(&b);
}

bool pc_props_note(uint8_t* note) {
    uint64_t data;
    memcpy(&data, note, sizeof data);
    for (int i = 0; data && i < g_used; i++) {
        const Counts& c = g_counts[i];
        if (c.data != data) continue;
        const uint16_t two[2] = {static_cast<uint16_t>(c.pieces), static_cast<uint16_t>(c.triangles)};
        uint32_t points;
        memcpy(&points, note + 12, sizeof points);
        points = (points & (static_cast<uint32_t>(kNoteHigh) | kNoteLow)) | c.points << 8;
        memcpy(note + 8, two, sizeof two), memcpy(note + 12, &points, sizeof points);
        return true;
    }
    return false;
}

}
}
