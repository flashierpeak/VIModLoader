#pragma once
#include <stddef.h>
#include <string.h>

namespace vp {
namespace pe {

// The loader has no screen capture (GetDC and BitBlt). HustleCity photographs its
// contacts with it when Your Files opens: it moves the camera to each one, six failed
// tries a man, again in every game. It only starts once its plugin has told it which
// photos it has, so with none there that message is held back. With photos copied in
// by hand it goes through as ever.
inline bool photo_list_is_empty(const char* name, size_t name_size, const char* text, size_t size) {
    static constexpr char kName[] = "hc_shot_done", kList[] = "list";
    if (name_size != sizeof kName - 1 || memcmp(name, kName, name_size)) return false;
    const auto blank = [](char c) { return c == '"' || c == ' '; };
    while (size && blank(*text)) text++, size--;
    while (size && blank(text[size - 1])) size--;
    return size == sizeof kList - 1 && !memcmp(text, kList, size);
}

}
}
