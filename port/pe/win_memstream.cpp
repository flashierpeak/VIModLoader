#include <stdlib.h>
#include <string.h>

#include "win.h"

namespace vp {
namespace pe {
namespace {

constexpr int32_t kOk = 0, kNotImpl = static_cast<int32_t>(0x80004001u), kNoInterface = static_cast<int32_t>(0x80004002u), kBadPointer = static_cast<int32_t>(0x80004003u),
                  kFull = static_cast<int32_t>(0x80030070u), kBadSeek = static_cast<int32_t>(0x80030001u);
constexpr uint64_t kMost = ~uint32_t{0};

struct Guid { uint32_t a; uint16_t b, c; uint8_t d[8]; };
constexpr uint8_t kCom[8] = {0xC0, 0, 0, 0, 0, 0, 0, 0x46};
constexpr uint32_t kUnknown = 0, kStream = 0x0C, kSequential = 0x0C733A30;
struct Stat { wchar_t* name; uint32_t type; uint64_t size, times[3]; uint32_t mode, locks; Guid id; uint32_t bits, spare; };
static_assert(sizeof(Stat) == 80, "STATSTG");

struct Stream {
    void* const* table;
    uint32_t refs;
    uint8_t* data;
    uint64_t size, room, at;
};

int32_t ask(Stream* s, const Guid* id, void** out) {
    if (!out) return kBadPointer;
    *out = nullptr;
    const bool com = id && !memcmp(id->d, kCom, sizeof kCom) && !id->b && !id->c;
    const bool flow = id && id->a == kSequential;
    if (!flow && (!com || (id->a != kUnknown && id->a != kStream))) return kNoInterface;
    return __atomic_add_fetch(&s->refs, 1, __ATOMIC_RELAXED), *out = s, kOk;
}
uint32_t add(Stream* s) { return __atomic_add_fetch(&s->refs, 1, __ATOMIC_RELAXED); }
uint32_t release(Stream* s) {
    const uint32_t left = __atomic_sub_fetch(&s->refs, 1, __ATOMIC_ACQ_REL);
    if (!left) free(s->data), free(s);
    return left;
}
bool grow(Stream* s, uint64_t n) {
    if (n > kMost) return false;
    if (n > s->room) {
        const uint64_t room = n < 4096 ? 4096 : n + n / 2;
        uint8_t* const data = static_cast<uint8_t*>(malloc(room));
        if (!data) return false;
        if (s->size) memcpy(data, s->data, s->size);
        free(s->data);
        s->data = data, s->room = room;
    }
    if (n > s->size) memset(s->data + s->size, 0, n - s->size);
    return s->size = n, true;
}
int32_t read(Stream* s, void* to, uint32_t n, uint32_t* got) {
    if (!to && n) return kBadPointer;
    const uint64_t left = s->at < s->size ? s->size - s->at : 0;
    const uint32_t some = n < left ? n : static_cast<uint32_t>(left);
    if (some) memcpy(to, s->data + s->at, some);
    s->at += some;
    if (got) *got = some;
    return kOk;
}
int32_t write(Stream* s, const void* from, uint32_t n, uint32_t* put) {
    if (put) *put = 0;
    if (!from && n) return kBadPointer;
    if (s->at + n > s->size && !grow(s, s->at + n)) return kFull;
    if (n) memcpy(s->data + s->at, from, n);
    s->at += n;
    if (put) *put = n;
    return kOk;
}
int32_t seek(Stream* s, int64_t by, uint32_t from, uint64_t* now) {
    const int64_t base = from == 0 ? 0 : from == 1 ? static_cast<int64_t>(s->at) : from == 2 ? static_cast<int64_t>(s->size) : -1;
    int64_t to;
    if (base < 0 || __builtin_add_overflow(base, by, &to) || to < 0 || static_cast<uint64_t>(to) > kMost) return kBadSeek;
    s->at = static_cast<uint64_t>(to);
    if (now) *now = s->at;
    return kOk;
}
int32_t resize(Stream* s, uint64_t n) { return grow(s, n) ? kOk : kFull; }
int32_t copy_to(Stream* s, void* to, uint64_t n, uint64_t* got, uint64_t* put) {
    constexpr int kWrite = 4;
    if (!to) return kBadPointer;
    const uint64_t left = s->at < s->size ? s->size - s->at : 0;
    const uint32_t some = static_cast<uint32_t>(n < left ? n : left);
    uint32_t done = 0;
    const auto theirs = reinterpret_cast<MsFn<int32_t, void*, const void*, uint32_t, uint32_t*>>((*static_cast<void* const* const*>(to))[kWrite]);
    const int32_t status = some ? theirs(to, s->data + s->at, some, &done) : kOk;
    s->at += some;
    if (got) *got = some;
    if (put) *put = done;
    return status;
}
int32_t commit(Stream*, uint32_t) { return kOk; }
int32_t revert(Stream*) { return kOk; }
int32_t lock(Stream*, uint64_t, uint64_t, uint32_t) { return kNotImpl; }
int32_t stat(Stream* s, Stat* out, uint32_t) {
    constexpr uint32_t kIsStream = 2, kReadWrite = 2;
    if (!out) return kBadPointer;
    *out = {};
    return out->type = kIsStream, out->size = s->size, out->mode = kReadWrite, kOk;
}
int32_t clone(Stream*, void** out) { return out ? (*out = nullptr, kNotImpl) : kBadPointer; }

template <auto F> void* entry() { return reinterpret_cast<void*>(&Ms<F>::call); }

void* SHCreateMemStream(const void* from, uint32_t n) {
    static void* const table[] = {entry<&ask>(), entry<&add>(), entry<&release>(), entry<&read>(), entry<&write>(), entry<&seek>(), entry<&resize>(),
                                  entry<&copy_to>(), entry<&commit>(), entry<&revert>(), entry<&lock>(), entry<&lock>(), entry<&stat>(), entry<&clone>()};
    Stream* const s = static_cast<Stream*>(calloc(1, sizeof(Stream)));
    if (!s) return nullptr;
    s->table = table, s->refs = 1;
    if (from && n) {
        if (!grow(s, n)) return free(s), nullptr;
        memcpy(s->data, from, n);
    }
    return s;
}

const Row kRows[] = {VP_ROW(SHCreateMemStream)};
const Table kTable = table_of(kRows);

}

const Table* memstream_table() { return &kTable; }

}
}
