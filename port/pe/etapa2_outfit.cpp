// Pecas de roupa: _LOAD_OUTFIT_COLLECTION e _GET_OUTFIT_COLLECTION_ITEM.
// Contratos de VISE (MIT), core/include/vise/outfit_collections.hpp e outfit_items.hpp.
//
// A ficha de uma colecao nao tem endereco conhecido no PS5, e o codigo do jogo nao pode ser lido.
// Entao a achamos pelos DADOS: criamos duas colecoes com uma peca conhecida e procuramos, so na parte
// gravavel da imagem do jogo, um par "quantidade 1 + ponteiro para essa peca". Uma terceira colecao, com
// outra peca, confirma a formula antes de ela ser usada. Nada do jogo e escrito a mao.
#include "etapa2_outfit.h"

#include <string.h>

#include "../../host/core/look.h"
#include "host_api.h"
#include "host_slack.h"
#include "pc_call.h"
#include "vicehook.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint64_t kNew = 0xF3C87E2F9F2FF6B1ull, kInsert = 0x702229C7017811F7ull, kFree = 0x8D7FC24751107432ull;
// Os dois capacetes simples que o Scooter Fam usa, no formato <variante><peca>.
constexpr uint64_t kPieceA = 0x44E21C90D18B497Cull, kPieceB = 0x44E21C90E0FB4903ull;
constexpr uint32_t kNoSlot = 0xFFFF, kMostItems = 1024;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool good(uint32_t c) { return c && (c & 0xFFFF) != kNoSlot; }
bool heap(uint64_t p) { return p > 0xFFFFF && !(p & 3) && !(p >> 47); }

enum class Known : uint8_t { No, Yes, Never };
Known g_known;
int g_tries;
OutfitTable g_table;

uint64_t image_from() {
    uint64_t v = VP_HOME;
    asm("" : "+r"(v));
    return v;
}
constexpr uint64_t kImageSize = VP_IMAGE_END - 4194304ull;
// O codigo do jogo termina antes de 0x9400000 nas duas versoes. Comecamos bem depois: so dados.
constexpr uint64_t kDataFrom = 0x9C00000;

uint32_t probe(uint64_t piece) {
    const uint32_t c = static_cast<uint32_t>(pc_call(kNew).a);
    if (!good(c)) return 0;
    if (pc_call(kInsert, c, piece).a & 0xFF) return c;
    pc_call(kFree, c);
    return 0;
}

constexpr int kMostHits = 64;
struct Hits { uint64_t field[kMostHits]; int8_t count_at[kMostHits]; int n; };
void scan(uint64_t from, uint64_t to, uint32_t piece, Hits* hits) {
    from = ((from + 15) & ~15ull) + 16;
    for (uint64_t p = from; p + 16 <= to && hits->n < kMostHits; p += 8) {
        const uint64_t v = at<uint64_t>(p);
        if (!heap(v)) continue;
        const int8_t where = at<uint32_t>(p - 4) == 1 ? -4 : at<uint32_t>(p + 8) == 1 ? 8 : 0;
        if (!where || !host_readable(v, 8) || at<uint32_t>(v) != piece) continue;
        hits->field[hits->n] = p, hits->count_at[hits->n++] = where;
    }
}
bool one_item(const OutfitTable& t, uint32_t c, uint32_t piece) {
    uint64_t item = 0;
    return outfit_read(t, c, 0, &item) == 1 && static_cast<uint32_t>(item) == piece;
}
bool pair_up(const Hits& h, uint32_t a, uint32_t b, uint32_t c, uint32_t piece_c, OutfitTable* out) {
    const int64_t steps = static_cast<int64_t>(b & 0xFFFF) - static_cast<int64_t>(a & 0xFFFF);
    if (!steps) return false;
    // 128 bytes por ficha no PC; primeiro esse tamanho, depois os outros possiveis.
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < h.n; i++)
            for (int k = 0; k < h.n; k++) {
                const int64_t apart = static_cast<int64_t>(h.field[k] - h.field[i]);
                if (i == k || h.count_at[i] != h.count_at[k] || apart % steps) continue;
                const int64_t size = apart / steps;
                if (pass ? size < 0x40 || size > 0x400 || size % 8 || size == 128 : size != 128) continue;
                const OutfitTable t = {h.field[i] - (a & 0xFFFF) * static_cast<uint64_t>(size), static_cast<uint32_t>(size), h.count_at[i]};
                if (one_item(t, a, static_cast<uint32_t>(kPieceA)) && one_item(t, b, static_cast<uint32_t>(kPieceA)) && one_item(t, c, piece_c))
                    return *out = t, true;
            }
    return false;
}
bool find() {
    constexpr int kMostTries = 3;
    if (g_known != Known::No) return g_known == Known::Yes;
    logf("[etapa2] roupa: procurando a ficha das colecoes (tentativa %d)", g_tries + 1);
    const uint32_t start = host_ms();
    const uint32_t a = probe(kPieceA), b = a ? probe(kPieceA) : 0;
    uint64_t last_piece = kPieceB;
    uint32_t c = b ? probe(last_piece) : 0;
    if (b && !c) c = probe(last_piece = kPieceA);  // se o jogo recusar a segunda peca, repete a primeira
    static Hits hits;
    hits.n = 0;
    uint64_t seen = 0;
    if (c) {
        const uint64_t image = image_from(), last = image + kImageSize;
        for (uint64_t p = image + kDataFrom; p < last;) {
            const HostRegion r = host_region_now(p);
            if (!r.exists) { p = (p | 0x3FFF) + 1; continue; }
            const uint64_t end = r.end < last ? r.end : last;
            if (r.readable && r.writable) scan(p, end, static_cast<uint32_t>(kPieceA), &hits), seen += end - p;
            if (end <= p) break;
            p = end;
        }
    }
    const bool ok = c && pair_up(hits, a, b, c, static_cast<uint32_t>(last_piece), &g_table);
    for (const uint32_t made : {c, b, a})
        if (made) pc_call(kFree, made);
    g_known = ok ? Known::Yes : ++g_tries >= kMostTries ? Known::Never : Known::No;
    logf("[etapa2] roupa: colecoes %x %x %x, %llu KB lidos, %d pistas, %u ms", a, b, c, static_cast<unsigned long long>(seen >> 10), hits.n, host_ms() - start);
    if (ok) logf("[etapa2] roupa: ficha achada em 0x%llx, %u bytes cada, quantidade em %d", static_cast<unsigned long long>(g_table.first), g_table.size, g_table.count_at);
    else logf("[etapa2] roupa: ficha nao achada%s", g_known == Known::Never ? "; nao tento mais" : "");
    return ok;
}

}

int outfit_read(const OutfitTable& t, uint32_t collection, uint32_t index, uint64_t* item) {
    const uint64_t field = t.first + (collection & 0xFFFF) * uint64_t{t.size}, count_at = field + static_cast<int64_t>(t.count_at);
    if (!host_readable(field, 8) || !host_readable(count_at, 4)) return -1;
    const uint32_t count = at<uint32_t>(count_at);
    const uint64_t items = at<uint64_t>(field);
    if (count > kMostItems) return -1;
    if (index >= count) return static_cast<int>(count);
    if (!heap(items) || !host_readable(items + index * 8ull, 8)) return -1;
    return *item = at<uint64_t>(items + index * 8ull), static_cast<int>(count);
}

vise_status_t etapa2_outfit_load(vise_native_ctx_v1* c) {
    if (c->arg_count != 1) return VISE_ERR_INVALID_ARG;
    if (!tick_thread()) return VISE_ERR_UNAVAILABLE;
    const uint32_t collection = static_cast<uint32_t>(c->args[0]);
    static bool said;
    if (!said) logf("[etapa2] roupa: pedindo a colecao %x ao jogo", collection);
    const bool ok = good(collection) && look_outfit_load(collection);
    if (!said) said = true, logf("[etapa2] roupa: o jogo %s", ok ? "aceitou" : "recusou");
    c->returns[0] = ok, c->return_count = 1;
    return VISE_OK;
}
vise_status_t etapa2_outfit_item(vise_native_ctx_v1* c) {
    if (c->arg_count != 2) return VISE_ERR_INVALID_ARG;
    if (!tick_thread()) return VISE_ERR_UNAVAILABLE;
    const uint32_t collection = static_cast<uint32_t>(c->args[0]);
    const int32_t index = static_cast<int32_t>(static_cast<uint32_t>(c->args[1]));
    uint64_t item = 0;
    c->returns[0] = 0, c->return_count = 1;
    if (index < 0 || !good(collection)) return VISE_OK;
    if (!find()) return VISE_ERR_NOT_SUPPORTED;
    if (outfit_read(g_table, collection, static_cast<uint32_t>(index), &item) > index && static_cast<uint32_t>(item)) c->returns[0] = item;
    return VISE_OK;
}

}
}
