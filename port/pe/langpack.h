#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

// Language pack: a *.vilang file in the mods folder that translates the game's text by label hash.
// File: "VILP", version 1, count N, text bytes T (all u32, little endian), then N sorted label hashes,
// N offsets into the texts, then the texts (UTF-8, each ending in 0).
constexpr uint32_t kPackMagic = 0x504C4956u, kPackVersion = 1, kPackMost = 4u << 20;

// methods: the text entry vtable the game calls (slot 2 gives the text). Returns false when there is no pack.
bool langpack_install(const uint64_t* methods, void (*log)(const char*));
bool langpack_on();
// The last thing the pack said ("" before it looked), for showing on screen when there is no log.
const char* langpack_status();
// Called once the loader stops looking: notes that no pack was found and how many mod files the game layer saw.
void langpack_not_found();
// An entry for this label, made the first time it is asked for and kept; nullptr when the pack does not have it.
const void* langpack_entry(uint32_t hash);

// For tests: the parts that do not touch the console.
struct PackHead { uint32_t magic, version, count, text_size; };
bool langpack_head_good(const PackHead& h, uint64_t file_size);
int64_t langpack_index(const uint32_t* hashes, uint32_t count, uint32_t hash);

}
}
