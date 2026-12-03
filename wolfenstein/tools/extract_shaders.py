#!/usr/bin/env python3
"""Extract all Xbox 360 Xenos shader containers from Wolfenstein's base360/shaders.pk4.

    python3 wolfenstein/tools/extract_shaders.py game/base360/shaders.pk4 -o shaders_all [--merge shaders_dump]

Wolfenstein's base360/shaders.pk4 is a ZIP stream (without a standard trailing EOCD) containing
all .vso/.pso shader containers for every level in the game. Merging an optional shaders_dump/
folder adds the ~29 embedded Scaleform/Bink/UI shaders created from default.xex at runtime.
The output folder can be passed directly to shaders/build_library.sh.
"""
import argparse
import glob
import hashlib
import os
import struct
import sys
import zlib


def is_xenos_container(data: bytes) -> bool:
    if len(data) < 36:
        return False
    magic = struct.unpack_from(">I", data, 0)[0]
    return (magic & 0xFFFF0000) == 0x102A0000


def extract_pk4(pk4_path: str):
    data = open(pk4_path, "rb").read()
    pos = 0
    while True:
        idx = data.find(b"PK\x03\x04", pos)
        if idx < 0 or idx + 30 > len(data):
            break
        _, _, comp, _, _, _, csize, _, nlen, elen = struct.unpack_from("<HHHHHIIIHH", data, idx + 4)
        name = data[idx + 30:idx + 30 + nlen].decode("latin-1", errors="replace")
        body = idx + 30 + nlen + elen
        raw = data[body:body + csize]
        pos = body + max(csize, 1)
        if not (name.endswith(".vso") or name.endswith(".pso")):
            continue
        if comp == 8:
            try:
                dec = zlib.decompress(raw, -15)
            except zlib.error:
                continue
        elif comp == 0:
            dec = raw
        else:
            continue
        yield ("ps" if name.endswith(".pso") else "vs"), dec


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pk4", help="path to base360/shaders.pk4")
    ap.add_argument("-o", "--out", required=True, help="output directory for vs_*.bin / ps_*.bin")
    ap.add_argument("--merge", action="append", default=[], help="optional shaders_dump/ folder(s) to merge")
    args = ap.parse_args()

    if not os.path.isfile(args.pk4):
        sys.exit(f"{args.pk4}: not found")
    os.makedirs(args.out, exist_ok=True)

    seen = set()
    counts = {"vs": 0, "ps": 0}

    def save(stage: str, dec: bytes):
        if not is_xenos_container(dec):
            return
        h = hashlib.sha256(dec).hexdigest()[:16]
        if h in seen:
            return
        seen.add(h)
        with open(os.path.join(args.out, f"{stage}_{h}.bin"), "wb") as f:
            f.write(dec)
        counts[stage] += 1

    for stage, dec in extract_pk4(args.pk4):
        save(stage, dec)

    for folder in args.merge:
        for fn in sorted(glob.glob(os.path.join(folder, "*.bin"))):
            base = os.path.basename(fn)
            stage = "ps" if base.startswith("ps_") else "vs"
            save(stage, open(fn, "rb").read())

    print(f"Wrote {counts['vs'] + counts['ps']} unique shader containers "
          f"({counts['vs']} VS, {counts['ps']} PS) to {args.out}")


if __name__ == "__main__":
    main()
