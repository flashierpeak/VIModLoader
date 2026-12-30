#pragma once
#include <stdint.h>

namespace vp {

struct ScriptSpan {
    uint32_t pc_start, pc_end;
    int32_t delta;
};

struct ScriptCallMap {
    uint32_t pc_target, ps5_target;
};

struct ScriptTokenMap {
    uint32_t pc_token, ps5_token;
};

struct ScriptProgramMap {
    uint32_t name;
    uint32_t pc_size;
    const ScriptSpan* spans;
    uint32_t span_count;
    const ScriptCallMap* calls;
    uint32_t call_count;
    const ScriptTokenMap* tokens;
    uint32_t token_count;
};

}
