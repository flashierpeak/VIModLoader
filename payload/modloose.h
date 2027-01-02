#pragma once
#include "../port/rt/loose_list.h"

#ifndef LOOSE_FILE
#define LOOSE_FILE "/data/viceport/sueltos.txt"
#define LOOSE_EXTRA "/data/viceport/pedir.txt"
#define LOOSE_ROOT "/data/"
#endif

struct LooseHead { uint32_t magic, flags, system, graphics; };

static int loose_head(const char* path, uint64_t size, struct LooseHead* h) {
    const int fd = size > sizeof *h ? open(path, O_RDONLY) : -1;
    const int whole = fd >= 0 && read(fd, h, sizeof *h) == (ssize_t)sizeof *h;
    if (fd >= 0) close(fd);
    return whole && !memcmp(&h->magic, "RSC8", 4) && size == sizeof *h + (uint64_t)(h->system & 0x7ffffff0u) + (h->graphics & ~0xfu);
}
static int loose_ends(const char* path, const char* end) {
    const size_t n = strlen(path), m = strlen(end);
    return n >= m && !strcasecmp(path + n - m, end);
}
/* An archetype says its model's name twice, three words apart. */
static void loose_models(FILE* list, const char* path, uint64_t size) {
    enum { kMost = 1 << 20, kApart = 3 };
    if (!loose_ends(path, ".ztyp") || size > kMost) return;
    uint64_t* const words = malloc((size_t)size);
    const int fd = words ? open(path, O_RDONLY) : -1;
    const int whole = fd >= 0 && read(fd, words, (size_t)size) == (ssize_t)size;
    if (fd >= 0) close(fd);
    for (size_t i = 2; whole && i + kApart < size / 8; i++)
        if (words[i] >> 32 && words[i] >> 48 && words[i] == words[i + kApart] && words[i] != words[i + 1]) fprintf(list, VP_LOOSE_MODEL_LINE "\n", (unsigned long long)words[i], path);
    free(words);
}
static const char* loose_base(const char* path) { const char* const at = strrchr(path, '/'); return at ? at + 1 : path; }
