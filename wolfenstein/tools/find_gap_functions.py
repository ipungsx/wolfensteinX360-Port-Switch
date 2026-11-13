#!/usr/bin/env python3
"""Find the functions ReXGlue's analysis left in gaps between functions, and list them for the manifest.

The analysis finds functions from .pdata, calls and branches. Leaf functions with no .pdata entry that are only
reached through a pointer (vtable thunks, id Tech's byte-swap helpers behind BigShort/LittleLong, static initializers)
stay in gaps between detected functions, and the game dies at run time with "Call to invalid or unregistered function
at guest address ...". Wolfenstein died that way at 0x82703B40 (ShortSwap) in the first Linux test run.

    find_gap_functions.py <generated/default> <default.xex> > recomp/wolfenstein_leaf_functions.toml

Run it on the codegen output made WITHOUT the leaf list (an empty recomp/wolfenstein_leaf_functions.toml), so the
gaps are the analysis' own. The code section is read straight from default.xex (make_icon.py's XEX reader).

How a gap becomes functions:
  - A function's extent in the generated code is its last instruction or its last loc_ label, whichever is further
    (counting instruction comments alone undercounts some VMX128 functions and puts their tails in "gaps").
  - Inside a gap, a piece starts at the first non-zero word and ends at a blr, bctr or b once no forward branch
    of the piece reaches further: loops with an inner b stay one function.
  - Dropped: pieces that do not decode as plausible code, pieces holding two or more code addresses (switch and
    scope tables), and pieces that branch into the middle of another function (they are chunks of it, not
    functions; tail calls to a function start are fine).
"""
import glob, os, re, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_icon import xex_image  # noqa: E402

CODE_LO, CODE_HI = 0x82200000, 0x82C72AF8  # .text and BINK: the "Function table ... code=" range in the log


def extents(gen):
    out = []
    for fn in glob.glob(os.path.join(gen, "*_recomp.*.cpp")):
        cur = None
        for line in open(fn, errors="replace"):
            m = re.match(r"DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)", line)
            if m:
                cur, n, last = int(m.group(1), 16), 0, 0
                continue
            if cur is None:
                continue
            if line.startswith("\t// ") and re.match(r"\t// [a-z]", line):
                n += 1
            m = re.match(r"loc_([0-9A-F]{8}):", line.strip())
            if m:
                last = max(last, int(m.group(1), 16) + 4)
            if line.startswith("}"):
                out.append((cur, max(cur + 4 * n, last)))
                cur = None
    return sorted(out)


def main():
    gen, xex = sys.argv[1], sys.argv[2]
    image, load, _ = xex_image(open(xex, "rb").read())
    text = image[CODE_LO - load:CODE_HI - load] + b"\0" * 8
    W = lambda a: struct.unpack_from(">I", text, a - CODE_LO)[0]

    def sext(v, bits):
        return v - (1 << bits) if v & (1 << (bits - 1)) else v

    def target(o, w):  # relative b/bc: (target, links)
        op = w >> 26
        if op == 18 and not (w & 2):
            return o + sext(w & 0x03FFFFFC, 26), bool(w & 1)
        if op == 16 and not (w & 2):
            return o + sext(w & 0xFFFC, 16), bool(w & 1)
        return None, False

    terminal = lambda w: w in (0x4E800020, 0x4E800420) or ((w >> 26) == 18 and not (w & 1))
    plausible = lambda w: w != 0 and (w >> 26) not in (0, 1, 5, 6, 22, 56, 57, 60, 61)

    ext = extents(gen)
    new, skipped = [], {}
    skip = lambda k: skipped.__setitem__(k, skipped.get(k, 0) + 1)
    for i, (_, g0) in enumerate(ext):
        g1 = ext[i + 1][0] if i + 1 < len(ext) else CODE_HI
        o = g0
        while o < g1:
            while o < g1 and W(o) == 0:
                o += 4
            if o >= g1:
                break
            s, reach, ok = o, o, True
            while o < g1:
                w = W(o)
                if not plausible(w):
                    ok = False
                    break
                t, link = target(o, w)
                if t is not None and not link and s <= t < g1:
                    reach = max(reach, t)
                o += 4
                if terminal(w) and o > reach:
                    break
            words = [W(x) for x in range(s, o, 4)]
            if ok and words and terminal(words[-1]) and sum(CODE_LO <= x < CODE_HI for x in words) < 2:
                new.append((s, o - s))
            else:
                skip("not-code")
                while o < g1 and W(o) != 0:
                    o += 4

    starts = {a for a, _ in ext} | {a for a, _ in new}
    kept = []
    for s, size in new:
        into_other = False
        for o in range(s, s + size, 4):
            t, link = target(o, W(o))
            if t is not None and not link and not (s <= t < s + size) and t not in starts:
                into_other = True
                break
        if into_other:
            skip("branches-into-another")
        else:
            kept.append((s, size))

    print("# Leaf functions and thunks with no .pdata entry that the analysis left in gaps between functions (vtable")
    print("# thunks, pointer-only helpers such as id Tech's ShortSwap at 0x82703B40, static initializers). Generated by")
    print("# tools/find_gap_functions.py from a codegen run without this list and default.xex (sha256 100eb52b...).")
    print("[functions]")
    for s, size in kept:
        print(f"0x{s:08X} = {{ size = 0x{size:X} }}")
    print(f"{len(kept)} functions; skipped {skipped}", file=sys.stderr)


if __name__ == "__main__":
    main()
