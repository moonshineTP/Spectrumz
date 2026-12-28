"""Convert a raw LTDC framebuffer dump (ARGB8888, little-endian) into a PNG.

Usage: python -I fb_to_png.py <fb.bin> <out.png> [width=240] [height=320]
The dump comes from Renode, e.g. SystemBus.ReadBytes(0xD0000000, w*h*4).
"""
import struct
import sys
import zlib


def chunk(tag: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def main() -> None:
    src, dst = sys.argv[1], sys.argv[2]
    w = int(sys.argv[3]) if len(sys.argv) > 3 else 240
    h = int(sys.argv[4]) if len(sys.argv) > 4 else 320
    raw = open(src, "rb").read()
    assert len(raw) >= w * h * 4, f"dump has {len(raw)} B, need {w * h * 4}"
    rows = bytearray()
    for y in range(h):
        rows.append(0)  # PNG filter type: none
        line = raw[y * w * 4:(y + 1) * w * 4]
        for x in range(0, len(line), 4):
            b, g, r, _a = line[x:x + 4]  # memory order of ARGB8888 is B, G, R, A
            rows += bytes((r, g, b))
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(bytes(rows), 9))
           + chunk(b"IEND", b""))
    open(dst, "wb").write(png)
    print(f"{w}x{h} -> {dst}")


if __name__ == "__main__":
    main()
