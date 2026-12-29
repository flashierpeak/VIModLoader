#!/bin/sh
set -eu
cd "$(dirname "$0")"

if [ -n "${LLVM:-}" ]; then
    LLVM_BIN="$LLVM"
elif [ -n "${LLVM_CONFIG:-}" ] && [ -x "$(dirname "$LLVM_CONFIG")/clang" ]; then
    LLVM_BIN="$(dirname "$LLVM_CONFIG")"
elif [ -x /usr/lib/llvm-18/bin/clang ]; then
    LLVM_BIN=/usr/lib/llvm-18/bin
elif [ -x /usr/lib/llvm-20/bin/clang ]; then
    LLVM_BIN=/usr/lib/llvm-20/bin
elif command -v clang >/dev/null 2>&1; then
    LLVM_BIN="$(dirname "$(command -v clang)")"
else
    echo "ERROR: clang not found (set LLVM=/path/to/llvm/bin)" >&2
    exit 1
fi

HOST_RPF="../game/01.003.001/host_rpf.h"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

"$LLVM_BIN/clang" -E -P -x c -I../game/01.003.001 rpf_hooks.ld -o "$TMP/rpf_hooks.ld"

"$LLVM_BIN/clang" -target x86_64-unknown-freebsd -Oz -fPIC -fvisibility=hidden \
    -fno-plt -fno-stack-protector -fno-builtin -mno-red-zone -mno-sse -ffreestanding -nostdlib \
    -I../game/01.003.001 -Wall -Wextra -Werror -c rpf_hooks.c -o "$TMP/rpf_hooks.o"

"$LLVM_BIN/ld.lld" -T "$TMP/rpf_hooks.ld" --nostdlib --gc-sections --orphan-handling=error -e rpf_head \
    "$TMP/rpf_hooks.o" -o "$TMP/rpf_hooks.elf"

"$LLVM_BIN/llvm-objcopy" -O binary --only-section=.text "$TMP/rpf_hooks.elf" "$TMP/rpf_hooks.bin"

python3 - "$LLVM_BIN/llvm-objdump" "$TMP/rpf_hooks.elf" "$TMP/rpf_hooks.bin" "$HOST_RPF" <<'PY'
import os, pathlib, re, subprocess, sys
objdump, elf, binpath, hdr_path = sys.argv[1:5]
hdr = pathlib.Path(hdr_path).read_text()
def macro(name):
    m = re.search(rf'#define\s+{name}\s+(0x[0-9a-fA-F]+|\d+)', hdr)
    if not m:
        sys.exit(f"missing {name} in {hdr_path}")
    return int(m.group(1), 0)
code_base = macro("RPF_RVA_CODE_BASE")
room = macro("RPF_CODE_ROOM")
code_end = code_base + room
dis = subprocess.check_output([objdump, "-d", elf], text=True)
bad = []
for line in dis.splitlines():
    code = line.split("#", 1)[0]
    if "%rip" in code and not re.search(r"\blea[bwlq]?\b", code, re.IGNORECASE):
        m = re.search(r"#\s*(?:0x)?([0-9a-fA-F]+)", line)
        if not m or int(m.group(1), 16) < code_end:
            bad.append(line)
if bad:
    print("FATAL: XO violation (data read from .text):", file=sys.stderr)
    for l in bad:
        print(" ", l, file=sys.stderr)
    sys.exit(1)
b = pathlib.Path(binpath).read_bytes()
if len(b) > room:
    sys.exit(f"FATAL: rpf_hooks.bin ({len(b)} B) exceeds RPF_CODE_ROOM ({room})")
lines = ["#pragma once", "#include <stdint.h>", f"static const uint8_t kRpfHooksBin[{len(b)}] = {{"]
for i in range(0, len(b), 16):
    chunk = ", ".join(f"0x{x:02x}" for x in b[i:i+16])
    lines.append(f"    {chunk},")
lines.append("};")
tmp_out = pathlib.Path("rpf_hooks_bin.h.tmp")
tmp_out.write_text("\n".join(lines) + "\n")
os.replace(tmp_out, "rpf_hooks_bin.h")
print(f"rpf_hooks_bin.h: {len(b)} / {room} B (XO ok)")
PY
