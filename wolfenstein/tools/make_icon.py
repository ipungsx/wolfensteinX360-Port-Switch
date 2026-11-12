#!/usr/bin/env python3
"""Homebrew Menu icon from YOUR disc: the title image of default.xex (XDBF image 0x8000, 64x64), enlarged to 256x256
with the game's name under it. Written to wolfenstein/assets/icon.jpg, which is never committed (.gitignore); the
build uses it when it exists (WOLF_ICON_DEL_DISCO, on by default). CI runs this right after fetching default.xex.

    make_icon.py <default.xex> [out.jpg]

Reads the XEX itself: retail encryption (AES-128) with basic compression, which is how Wolfenstein's default.xex is
stored. Needs Pillow and cryptography.
"""
import os, struct, sys
from io import BytesIO

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from PIL import Image, ImageDraw, ImageFilter, ImageFont

RETAIL_KEY = bytes.fromhex("20B185A59D28FDC340583FBB0896BF91")


def aes(key, data, mode):
    return Cipher(algorithms.AES(key), mode).decryptor().update(data)


def xex_image(x):
    """The loaded PE image of an XEX2 (retail key, basic compression) and its load address."""
    magic, _, pe_off, _, sec_off, count = struct.unpack_from(">4sIIIII", x, 0)
    if magic != b"XEX2":
        sys.exit("not an XEX2 file")
    hdr = dict(struct.unpack_from(">II", x, 24 + i * 8) for i in range(count))
    ff = hdr[0x3FF]
    ff_size, enc, comp = struct.unpack_from(">IHH", x, ff)
    if comp != 1:
        sys.exit(f"compression {comp} is not supported (only basic, 1)")
    load = struct.unpack_from(">I", x, sec_off + 0x110)[0]
    data = x[pe_off:pe_off + (len(x) - pe_off) // 16 * 16]
    if enc == 1:
        session = aes(RETAIL_KEY, x[sec_off + 0x150:sec_off + 0x160], modes.ECB())
        data = aes(session, data, modes.CBC(b"\0" * 16))
    image, p = bytearray(), 0
    for j in range((ff_size - 8) // 8):
        size, zeros = struct.unpack_from(">II", x, ff + 8 + j * 8)
        image += data[p:p + size] + b"\0" * zeros
        p += size
    return bytes(image), load, hdr


def title_png(x):
    image, load, hdr = xex_image(x)
    res = hdr.get(0x2FF)
    if res is None:
        sys.exit("default.xex has no resources")
    count = (struct.unpack_from(">I", x, res)[0] - 4) // 16
    for i in range(count):
        _, address, size = struct.unpack_from(">8sII", x, res + 4 + i * 16)
        d = image[address - load:address - load + size]
        if d[:4] != b"XDBF":
            continue
        _, _, tbl_len, tbl_num, free_len, _ = struct.unpack_from(">4sIIIII", d, 0)
        base = 24 + tbl_len * 18 + free_len * 8
        for k in range(tbl_num):
            ns, eid, off, ln = struct.unpack_from(">HQII", d, 24 + k * 18)
            if ns == 2 and eid == 0x8000:
                return d[base + off:base + off + ln]
    sys.exit("no title image (XDBF image 0x8000) in default.xex")


def font(size):
    for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/Library/Fonts/Arial Bold.ttf",
              "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "..", "assets", "icon.jpg")
    face = Image.open(BytesIO(title_png(open(src, "rb").read()))).convert("RGB")

    S = 256
    canvas = face.resize((S, S), Image.LANCZOS).filter(ImageFilter.UnsharpMask(radius=2, percent=60, threshold=2))
    # Dark band with the name at the bottom, and a thin red rule above it.
    band = Image.new("L", (S, S), 0)
    ImageDraw.Draw(band).rectangle([0, 200, S, S], fill=210)
    canvas.paste(Image.new("RGB", (S, S), (8, 8, 8)), (0, 0), band)
    draw = ImageDraw.Draw(canvas)
    draw.rectangle([0, 198, S, 200], fill=(150, 20, 20))
    draw.text((S // 2, 228), "WOLFENSTEIN", font=font(30), fill=(225, 225, 225), anchor="mm")

    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    canvas.save(out, quality=92)
    print("wrote", out)


if __name__ == "__main__":
    main()
