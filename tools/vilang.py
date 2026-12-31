#!/usr/bin/env python3
"""Build a VIModLoader language pack: vilang.py <folder with *.json tables> <out.vilang>

Each table is {"label name or 0xHASH": "text"}; the first table that has a label wins.
File: "VILP", version 1, count N, text bytes T (u32 little endian), N sorted label hashes,
N offsets into the texts, then the texts in UTF-8, each ending in 0 (port/pe/langpack.h)."""
import bisect, glob, json, os, struct, sys


def joaat(text):
    h = 0
    for c in text.lower().encode('utf-8'):
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def label(key):
    if len(key) == 10 and key.startswith('0x'):
        try:
            return int(key, 16)
        except ValueError:
            pass
    return joaat(key)


def load(folder):
    texts = {}
    for path in sorted(glob.glob(os.path.join(folder, '**', '*.json'), recursive=True)):
        for key, text in json.load(open(path, encoding='utf-8')).items():
            texts.setdefault(label(key), text)
    return texts


def write(texts, out):
    hashes = sorted(texts)
    offsets, blob = [], bytearray()
    for h in hashes:
        offsets.append(len(blob))
        blob += texts[h].encode('utf-8') + b'\0'
    with open(out, 'wb') as f:
        f.write(struct.pack('<4I', 0x504C4956, 1, len(hashes), len(blob)))
        f.write(struct.pack(f'<{len(hashes)}I', *hashes))
        f.write(struct.pack(f'<{len(hashes)}I', *offsets))
        f.write(blob)


def read(path, h):
    b = open(path, 'rb').read()
    magic, version, n, size = struct.unpack_from('<4I', b)
    assert (magic, version) == (0x504C4956, 1) and len(b) == 16 + 8 * n + size
    hashes = struct.unpack_from(f'<{n}I', b, 16)
    offsets = struct.unpack_from(f'<{n}I', b, 16 + 4 * n)
    i = bisect.bisect_left(hashes, h)
    if i == n or hashes[i] != h:
        return None
    at = 16 + 8 * n + offsets[i]
    return b[at:b.index(b'\0', at)].decode('utf-8')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    texts = load(sys.argv[1])
    if not texts:
        sys.exit('no texts found')
    write(texts, sys.argv[2])
    some = next(iter(texts))
    assert read(sys.argv[2], some) == texts[some]
    print(f'{len(texts)} texts, {os.path.getsize(sys.argv[2])} bytes')
