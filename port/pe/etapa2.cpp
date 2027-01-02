// Registro das pecas do fork: nomes, etiquetas, opcoes e as listas de pessoas, veiculos e objetos.
// Nomes e etiquetas de VISE (MIT).
#include "etapa2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../host/core/world_lists.h"
#include "etapa2_outfit.h"
#include "etapa2_phone.h"
#include "vicehook.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint64_t tag(const char (&s)[9]) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | static_cast<uint8_t>(s[i]);
    return v;
}

// 0 pessoas, 1 veiculos, 2 objetos: a mesma ordem do VISE e do carregador.
constexpr int kMostListed = 8192;
struct Snapshot { WorldRef* who; int count; };
Snapshot g_lists[kKinds];
vise_status_t pool_snapshot(vise_native_ctx_v1* c) {
    if (c->arg_count != 1) return VISE_ERR_INVALID_ARG;
    if (!tick_thread()) return VISE_ERR_UNAVAILABLE;
    const uint32_t kind = static_cast<uint32_t>(c->args[0]);
    if (kind >= static_cast<uint32_t>(kKinds)) return VISE_ERR_INVALID_ARG;
    Snapshot& s = g_lists[kind];
    if (!s.who && !(s.who = static_cast<WorldRef*>(malloc(sizeof(WorldRef) * kMostListed)))) return VISE_ERR_OUT_OF_MEMORY;
    static bool said[kKinds];
    if (!said[kind]) logf("[etapa2] listas: lendo a lista %u", kind);
    const int n = list_all(static_cast<vp::Kind>(kind), s.who, kMostListed);
    if (!said[kind]) said[kind] = true, logf("[etapa2] listas: %d na lista %u", n, kind);
    s.count = n < 0 ? 0 : n > kMostListed ? kMostListed : n;
    if (n < 0) return VISE_ERR_UNAVAILABLE;
    return c->returns[0] = static_cast<uint32_t>(s.count), c->return_count = 1, VISE_OK;
}
vise_status_t pool_snapshot_at(vise_native_ctx_v1* c) {
    if (c->arg_count != 2) return VISE_ERR_INVALID_ARG;
    const uint32_t kind = static_cast<uint32_t>(c->args[0]), i = static_cast<uint32_t>(c->args[1]);
    if (kind >= static_cast<uint32_t>(kKinds)) return VISE_ERR_INVALID_ARG;
    const Snapshot& s = g_lists[kind];
    c->returns[0] = c->returns[1] = 0, c->return_count = 2;
    if (s.who && i < static_cast<uint32_t>(s.count)) c->returns[0] = s.who[i].a, c->returns[1] = s.who[i].b;
    return VISE_OK;
}

char g_ini[2048];
bool g_ini_read;
void read_ini() {
    g_ini_read = true;
    FILE* const f = fopen("scripts/etapa2.ini", "rb");
    const size_t n = f ? fread(g_ini, 1, sizeof g_ini - 1, f) : 0;
    if (f) fclose(f);
    g_ini[n] = 0;
    logf("[etapa2] versao 5 (base VIModLoader 0.36), etapa2.ini %s", f ? "lido" : "ausente: tudo ligado");
}

}

// Linhas "nome=0" desligam uma peca. Tudo o que nao estiver escrito fica ligado.
bool etapa2_on(const char* name) {
    if (!g_ini_read) read_ini();
    const size_t n = strlen(name);
    bool on = true;
    for (const char* line = g_ini; *line;) {
        while (*line == ' ' || *line == '\t') line++;
        if (!strncmp(line, name, n)) {
            const char* p = line + n;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '=') {
                do p++; while (*p == ' ' || *p == '\t');
                on = *p != '0';
            }
        }
        while (*line && *line != '\n') line++;
        if (*line) line++;
    }
    if (!on) logf("[etapa2] %s desligada no etapa2.ini", name);
    return on;
}

void etapa2_frame() { etapa2_phone_frame(); }

const Etapa2Own kEtapa2Own[] = {
    {{tag("VISEOCL1"), "_LOAD_OUTFIT_COLLECTION", etapa2_outfit_load}, "roupa_vestir"},
    {{tag("VISEOCI1"), "_GET_OUTFIT_COLLECTION_ITEM", etapa2_outfit_item}, "roupa_ler"},
    {{tag("VISEPLSN"), "_POOL_SNAPSHOT", pool_snapshot}, "listas"},
    {{tag("VISEPLSA"), "_POOL_SNAPSHOT_AT", pool_snapshot_at}, "listas"},
    {{tag("VISEPHS1"), "_PHONE_PLAY_SOUND", etapa2_phone_sound}, "celular_som"},
};
const int kEtapa2OwnCount = sizeof kEtapa2Own / sizeof *kEtapa2Own;

bool etapa2_offered(int i) {
    static uint8_t known[sizeof kEtapa2Own / sizeof *kEtapa2Own];
    if (!known[i]) known[i] = etapa2_on(kEtapa2Own[i].option) ? 1 : 2;
    return known[i] == 1;
}

}
}
