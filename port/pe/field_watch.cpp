#include "field_watch.h"

#include <string.h>

namespace vp {
namespace pe {
namespace {

constexpr uint16_t kCarets[] = {'|', '_', 0x2502, 0x2503, 0x2588, 0x258C, 0x258D, 0x258E, 0x258F, 0x2758, 0xFF5C};
bool is_caret(uint32_t c) {
    for (const uint16_t k : kCarets)
        if (c == k) return true;
    return false;
}

}

int caret_at_end(const wchar_t* s, int n) {
    if (!s) return -1;
    int len = 0;
    while ((n < 0 || len < n) && s[len]) len++;
    return len && is_caret(static_cast<uint16_t>(s[len - 1])) && (len < 2 || s[len - 2] != s[len - 1]) ? len - 1 : -1;
}
int caret_at_end(const char* s) {  // every frame, game text included: no underscore
    const size_t n = s ? strlen(s) : 0;
    if (!n) return -1;
    size_t at = n - 1;
    while (at && (s[at] & 0xC0) == 0x80) at--;
    const auto byte = [&](size_t i) { return static_cast<uint32_t>(static_cast<uint8_t>(s[i])); };
    const uint32_t c = n - at == 1 ? byte(at) : n - at == 3 ? (byte(at) & 15) << 12 | (byte(at + 1) & 63) << 6 | (byte(at + 2) & 63) : 0;
    if (c == '_' || !is_caret(c) || (at >= n - at && !memcmp(s + at - (n - at), s + at, n - at))) return -1;
    int count = 0;
    for (size_t i = 0; i < at; i++) count += (s[i] & 0xC0) != 0x80;
    return count;
}

bool FieldWatch::answer(FieldPress press) {
    if (!press.id || press.age > kPressMs || answered_ == press.id) return false;
    return answered_ = press.id, true;
}
bool FieldWatch::painted(uint32_t ms, FieldPress press) {
    const bool texts = texts_;
    const int caret = caret_;
    texts_ = false, caret_ = 0;
    if (!texts) return false;
    if (!caret) {
        if (showing_) gone_at_ = ms;
        return showing_ = false;
    }
    const bool fresh = !showing_ && (!seen_ || ms - gone_at_ >= kGoneMs);
    showing_ = seen_ = true, erase_ = caret - 1;
    return fresh && answer(press);
}
bool FieldWatch::live(uint32_t ms, FieldPress press) {
    const bool fresh = !seen_ || ms - seen_at_ >= kGoneMs;
    seen_ = true, seen_at_ = ms;
    return fresh && answer(press);
}

}
}
