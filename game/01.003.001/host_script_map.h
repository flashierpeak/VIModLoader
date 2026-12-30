#pragma once
#include "script_map_types.h"

namespace vp {

static const ScriptSpan vp_script_spans_shared[] = {
    {0x056800, 0x05B800, +365},
    {0x1E1600, 0x1E2000, +1873},
    {0x2DE600, 0x2DF000, +3091},
    {0x5E3400, 0x5E8000, +5857},
    {0x605800, 0x60F000, +5809},
    {0x62BC00, 0x62C200, +5809},
    {0x75E400, 0x75F400, +8186},
    {0x75F600, 0x76C000, +8249},
    {0x76DC00, 0x76E400, +8317},
    {0x777000, 0x777800, +8359},
    {0x77B400, 0x77BC00, +8359},
    {0x792000, 0x792800, +8325},
    {0x822400, 0x822C00, +10591},
    {0x84B400, 0x84BC00, +8954},
    {0x865000, 0x866400, +8954},
    {0x90EE00, 0x911800, +10638},
    {0x9BB000, 0x9BB800, +14671},
};

static const ScriptCallMap vp_script_calls_shared[] = {
    {0x0A1068, 0x0A1123},
    {0x0A106D, 0x0A1128},
    {0x3B06B6, 0x3B0FF9},
    {0x504319, 0x50572F},
    {0x5E6FE0, 0x5E86C1},
    {0x5E79AD, 0x5E908E},
    {0x605BD2, 0x607283},
};

static const ScriptTokenMap vp_script_tokens_shared[] = {
    {0x00001A7Fu, 0x00001A84u},
    {0x000021D2u, 0x000021DBu},
    {0x00002E59u, 0x00002E62u},
    {0x00003FE2u, 0x00003FE8u},
    {0x0000751Du, 0x00007520u},
    {0x000079E8u, 0x000079EBu},
    {0x00343402u, 0x00343E02u},
    {0x00390101u, 0x00390C01u},
    {0x14211A01u, 0x14212101u},
};

static const ScriptSpan vp_script_spans_gamemodes[] = {
    {0x2A0C00, 0x2A1400, +4171},
    {0x2D0A00, 0x2D1C00, +880},
};

static const ScriptCallMap vp_script_calls_gamemodes[] = {
    {0x10D7F3, 0x10D67D},
};

static const ScriptProgramMap vp_script_maps[] = {
    {0x08D17348u, 0x9D5000u, vp_script_spans_shared,
     static_cast<uint32_t>(sizeof vp_script_spans_shared / sizeof vp_script_spans_shared[0]),
     vp_script_calls_shared,
     static_cast<uint32_t>(sizeof vp_script_calls_shared / sizeof vp_script_calls_shared[0]),
     vp_script_tokens_shared,
     static_cast<uint32_t>(sizeof vp_script_tokens_shared / sizeof vp_script_tokens_shared[0])},
    {0x17CA1D94u, 0x2F0000u, vp_script_spans_gamemodes,
     static_cast<uint32_t>(sizeof vp_script_spans_gamemodes / sizeof vp_script_spans_gamemodes[0]),
     vp_script_calls_gamemodes,
     static_cast<uint32_t>(sizeof vp_script_calls_gamemodes / sizeof vp_script_calls_gamemodes[0]),
     nullptr, 0},
};

static constexpr uint32_t vp_script_map_count =
    static_cast<uint32_t>(sizeof vp_script_maps / sizeof vp_script_maps[0]);

}
