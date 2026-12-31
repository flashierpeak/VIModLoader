// Host test of the language pack lookup: g++ -std=c++17 -DVP_LANGPACK_TEST -pthread test_langpack.cpp ../port/pe/langpack.cpp
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <thread>
#include <vector>
#include "../port/pe/langpack.h"

namespace vp { namespace pe { void langpack_test_memory(const char* data, uint64_t size); } }
using namespace vp::pe;
struct Item { const uint64_t* methods; const char* text; };

int main(int argc, char** argv) {
    assert(argc == 2);
    FILE* f = fopen(argv[1], "rb");
    assert(f);
    std::vector<char> data;
    char part[1 << 16];
    for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) data.insert(data.end(), part, part + n);
    fclose(f);
    const uint32_t hashes[] = {1, 5, 9};
    assert(langpack_index(hashes, 3, 5) == 1 && langpack_index(hashes, 3, 9) == 2 && langpack_index(hashes, 3, 4) == -1 && langpack_index(hashes, 3, 10) == -1);
    PackHead h{kPackMagic, kPackVersion, 2, 10};
    assert(langpack_head_good(h, 16 + 16 + 10) && !langpack_head_good(h, 16 + 16 + 9));
    h.version = 2;
    assert(!langpack_head_good(h, 16 + 16 + 10));

    static const uint64_t methods[16] = {};
    assert(!langpack_on() && !langpack_entry(0x1F786862));
    langpack_test_memory(data.data(), data.size());
    assert(langpack_install(methods, [](const char* line) { printf("log: %s\n", line); }));
    assert(strstr(langpack_status(), "579458 texts"));
    langpack_not_found();  // must not override a pack that loaded
    assert(langpack_on() && strstr(langpack_status(), "texts"));
    const Item* a = static_cast<const Item*>(langpack_entry(0x1F786862));
    assert(a && a->methods == methods && !strcmp(a->text, "Navštiv nový dům Andy"));
    assert(langpack_entry(0x1F786862) == a);
    assert(!langpack_entry(0x12345678) && !langpack_entry(0));
    // Many threads asking at once while the table grows: every label gets one entry and its own text.
    std::vector<uint32_t> all;
    const uint32_t count = *reinterpret_cast<const uint32_t*>(data.data() + 8);
    const uint32_t* first = reinterpret_cast<const uint32_t*>(data.data() + 16);
    for (uint32_t i = 0; i < count; i += 7) all.push_back(first[i]);
    std::vector<std::thread> threads;
    std::vector<std::vector<const void*>> got(8, std::vector<const void*>(all.size()));
    for (int t = 0; t < 8; t++)
        threads.emplace_back([&, t] { for (size_t i = 0; i < all.size(); i++) got[t][i] = langpack_entry(all[(i + t * 997) % all.size()]); });
    for (auto& t : threads) t.join();
    for (int t = 0; t < 8; t++)
        for (size_t i = 0; i < all.size(); i++) assert(got[t][i] && got[t][i] == langpack_entry(all[(i + t * 997) % all.size()]));
    printf("ok: %zu labels from %u, 8 threads\n", all.size(), count);
    return 0;
}
