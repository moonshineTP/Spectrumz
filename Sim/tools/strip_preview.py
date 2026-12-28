"""Turn a strip of ARGB8888 frames into a contact sheet and an animated GIF.

Usage:
    python -I strip_preview.py <strip.bin> <out stem> [--per-row N] [--ms 167] [--scale 0.5]

The strip is frames of 240 x 320 little-endian ARGB8888 back to back, as written by
Src/tests/test_core.c (dump mode) or read from SDRAM in Renode. The sheet puts N frames
per row (one bar of Flips reads well); the GIF plays one frame per Flip at --ms.
"""
import argparse
import sys
from pathlib import Path

from PIL import Image

W, H = 240, 320


def frames(path: Path) -> list[Image.Image]:
    """Splits the strip into RGB frames; bytes per pixel are B, G, R, A."""
    raw = path.read_bytes()
    size = W * H * 4
    return [Image.frombuffer("RGBA", (W, H), raw[i:i + size], "raw", "BGRA", 0, 1).convert("RGB")
            for i in range(0, len(raw) - size + 1, size)]


def main() -> None:
    """Parses arguments and writes <stem>.png (sheet) and <stem>.gif (animation)."""
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")  # paths may hold "kỳ"
    ap = argparse.ArgumentParser()
    ap.add_argument("strip", type=Path)
    ap.add_argument("stem", type=Path)
    ap.add_argument("--per-row", type=int, default=12)
    ap.add_argument("--ms", type=int, default=167)  # one Flip at 120 BPM with k = 3
    ap.add_argument("--scale", type=float, default=0.5)
    a = ap.parse_args()

    fs = frames(a.strip)
    # Sheet: frames scaled down, a 4 px gap between cells.
    w, h = int(W * a.scale), int(H * a.scale)
    cols = min(a.per_row, len(fs))
    rows = (len(fs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + 4) - 4, rows * (h + 4) - 4), (12, 14, 28))
    for i, f in enumerate(fs):
        sheet.paste(f.resize((w, h), Image.NEAREST), ((i % cols) * (w + 4), (i // cols) * (h + 4)))
    sheet.save(a.stem.with_suffix(".png"))
    # GIF at full size, looping forever.
    fs[0].save(a.stem.with_suffix(".gif"), save_all=True, append_images=fs[1:], duration=a.ms, loop=0)
    print(f"{len(fs)} frames -> {a.stem.with_suffix('.png')} and .gif")


if __name__ == "__main__":
    main()
