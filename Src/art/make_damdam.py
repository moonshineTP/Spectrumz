"""Hand-designed pixel art for Dam Dam, written as code so every shape can be explained.

Usage (from the repo root):
    python -I Src/art/make_damdam.py [--preview OUT.png]

The cat lives on a 64 x 72 canvas (zoom 3 gives 192 x 216 on the ILI9341) and is
split into two overlapping layers instead of one image cut at the neck:
  * the head layer (canvas rows 0..HEAD_H-1) ends in a fur ruff below the chin;
  * the body layer (canvas rows BODY_Y..71) is filled up behind the head.
The renderer draws the body, then the head, so the head can move SLACK_X pixels
sideways and SLACK_Y pixels up against the body without a gap at the neck.
A back view (tabby cap and ringed tail seen from behind) keeps both silhouettes, so
either head pairs with either body. Writes Src/art/damdam.h; --preview renders each
pairing at the head's slack offsets to check the neck, --png the TouchGFX images.
"""
import argparse
import pathlib

W, H = 64, 72              # canvas in art pixels
CX = (W - 1) / 2           # 31.5: the cat is mirrored about this column
HEAD_H = 48                # head layer: canvas rows 0..47
BODY_Y, BODY_H = 34, 38    # body layer: canvas rows 34..71
SLACK_X, SLACK_Y = 4, 4    # gap-free head travel against the body, in art pixels
SLACK_DOWN = 2             # small dip allowed: the ruff only covers more chest and paw tops

# Palette in index order (the index is the hex char written to damdam.h).
# The dark outline must stay last: the renderer reads it as ART_COLORS - 1.
PALETTE = [
    ("w", 0xFBF8F1, "white fur"),
    ("c", 0xE6DCCB, "white fur, shade"),
    ("C", 0xC9B9A3, "white fur, deep shade"),
    ("h", 0xB8A795, "tabby, light"),
    ("g", 0x907E6D, "tabby"),
    ("G", 0x6D5D4F, "tabby, shade"),
    ("s", 0x4A3C32, "stripe"),
    ("p", 0xF3A6AE, "pink"),
    ("P", 0xCF7C87, "pink, shade"),
    ("i", 0x56443A, "iris"),
    ("e", 0x140F0C, "pupil"),
    ("L", 0xFFFFFF, "catchlight"),
    ("o", 0x6B5D52, "soft outline around white fur"),
    ("k", 0x241812, "dark outline"),
]
INDEX = {name: i for i, (name, _, _) in enumerate(PALETTE)}
TABBY = set("hgGs")        # regions outlined with the dark outline


# --------------------------------------------------------------------------- shapes
def superellipse(cx, cy, rx, ry, p=2.0):
    """Pixels whose centres satisfy |dx/rx|^p + |dy/ry|^p <= 1.

    Args:
        cx, cy: centre in canvas pixels; cx = 31.5 keeps the shape symmetric.
        rx, ry: half-width and half-height.
        p: 2 is an ellipse; larger values give a squarer, chubbier shape.
    Returns:
        set of (x, y).
    """
    return {(x, y) for y in range(H) for x in range(W)
            if (abs(x - cx) / rx) ** p + (abs(y - cy) / ry) ** p <= 1.0}


def smooth(points):
    """Removes 1-pixel nubs: pixels with at most one 4-neighbour in the region.

    A rasterised ellipse sticks out by a single pixel at its widest row; pixel
    artists file that off so the curve reads as round.

    Args:
        points: set of (x, y).
    Returns:
        the region without nubs.
    """
    pts = set(points)
    while True:
        nubs = {(x, y) for x, y in pts
                if sum((x + dx, y + dy) in pts for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))) <= 1}
        if not nubs:
            return pts
        pts -= nubs


def triangle(a, b, c):
    """Pixels whose centres lie inside triangle abc (edges included).

    Args:
        a, b, c: vertices as (x, y) in canvas pixels.
    Returns:
        set of (x, y).
    """
    def side(p, q, r):
        return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
    out = set()
    for y in range(H):
        for x in range(W):
            d1, d2, d3 = side(a, b, (x, y)), side(b, c, (x, y)), side(c, a, (x, y))
            if not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0)):
                out.add((x, y))
    return out


def mirror(points):
    """Adds the left-right mirror image about the centre column.

    Args:
        points: set of (x, y) drawn on one side.
    Returns:
        the set together with its mirror.
    """
    return points | {(W - 1 - x, y) for x, y in points}


def paint(layer, points, name):
    """Sets every pixel in points to a palette name, overwriting what was there.

    Args:
        layer: dict (x, y) -> palette name.
        points: iterable of (x, y).
        name: palette name.
    """
    for p in points:
        layer[p] = name


def recolor(layer, points, name, only):
    """Repaints only those pixels in points whose current name is in only.

    Args:
        layer: dict (x, y) -> palette name.
        points: candidate pixels.
        name: new palette name.
        only: names allowed to change; used to shade a region without leaking.
    """
    for p in points:
        if p in layer and layer[p] in only:
            layer[p] = name


def stamp(layer, x0, y0, rows):
    """Copies a hand-drawn grid into the layer; '.' leaves a pixel untouched.

    Args:
        layer: dict (x, y) -> palette name.
        x0, y0: canvas position of the grid's top-left pixel.
        rows: list of equal-length strings of palette names.
    """
    for dy, row in enumerate(rows):
        for dx, ch in enumerate(row):
            if ch != ".":
                layer[(x0 + dx, y0 + dy)] = ch


def edge_of(points):
    """Pixels of a region that touch a pixel outside it (4-neighbourhood).

    Args:
        points: set of (x, y).
    Returns:
        the region's border pixels.
    """
    return {(x, y) for x, y in points
            if any((x + dx, y + dy) not in points for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))}


def outline(layer, soft_from=None):
    """Draws a 1-pixel outline just outside the silhouette.

    Each outline pixel takes the dark outline next to tabby fur and the soft one
    next to white fur ("selective outline"), so the white body does not look cut out.

    Args:
        layer: dict (x, y) -> palette name; modified in place.
        soft_from: canvas row from which white fur gets a deep-cream line instead,
            for edges that lie over the white body (the ruff over the chest).
    """
    ring = {}
    for (x, y), name in layer.items():
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            q = (x + dx, y + dy)
            if q not in layer and 0 <= q[0] < W and 0 <= q[1] < H:
                # Dark next to tabby or eyes; a fur-fold shade where white overlaps white
                dark = name in TABBY or name in "kei" or ring.get(q) == "k"
                soft = soft_from is not None and q[1] >= soft_from
                ring[q] = "k" if dark else ("C" if soft and ring.get(q) != "o" else "o")
    layer.update(ring)


# --------------------------------------------------------------------------- the cat
EYE = [  # 10 x 10, catchlights upper-left and lower-right on both eyes
    "..kkkkkk..",
    ".kiiiiiik.",
    "kiieeeeiik",
    "kieLLeeeik",
    "kieLLeeeik",
    "kieeeeeeik",
    "kieeeeeLik",
    "kiieeeeiik",
    ".kiiiiiik.",
    "..kkkkkk..",
]


EYE_PANIC = [  # same 10 x 10 ring as EYE: all white, the pupil shrunk to a dot
    "..kkkkkk..",
    ".kLLLLLLk.",
    "kLLLLLLLLk",
    "kLLLLLLLLk",
    "kLLLeeLLLk",
    "kLLLeeLLLk",
    "kLLLLLLLLk",
    "kLLLLLLLLk",
    ".kLLLLLLk.",
    "..kkkkkk..",
]


EYE_SULK = [  # left eye, 10 x 7: a heavy lid that drops towards the nose, a slit of eye below
    "kk........",
    ".kkkk.....",
    ".kiikkkk..",
    ".kieLiikkk",
    ".kieeeiik.",
    "..kkiiik..",
    "....kkk...",
]


def build_head(face="calm"):
    """Head layer: ears, tabby head, white muzzle, face, and the fur ruff below the chin.

    Args:
        face: "calm"; "panic", startled, for a kit tilted past 20 degrees; or "sulk",
            glaring from under half-closed lids, for a stalled song. The ruff and the head
            below row 24 keep one silhouette in all three, so the neck stays closed.
    Returns:
        dict (x, y) -> palette name on the full canvas.
    """
    head = {}
    sulk = face == "sulk"

    # Ears: tabby triangles with a pink inside, mirrored; a sulking cat folds them out and down
    outer, inner, deep = (((10, 5), (12, 24), (28, 11)), ((12, 8), (14, 20), (24, 12)), ((12, 10), (14, 20), (18, 16))) \
        if sulk else (((13, 1), (10, 19), (27, 11)), ((14, 5), (13, 16), (23, 12)), ((14, 9), (13, 16), (17, 15)))
    paint(head, mirror(triangle(*outer)), "g")
    paint(head, mirror(triangle(*inner)), "p")
    paint(head, mirror(triangle(*deep)), "P")

    # Head: one chubby superellipse, so the silhouette stays clean
    skull = smooth(superellipse(CX, 26, 21.5, 16.5, p=2.4))
    paint(head, skull, "g")

    # Tabby shading: light on the crown, shade low on both sides
    recolor(head, {(x, y) for x, y in skull if y < 15}, "h", "g")
    recolor(head, {(x, y) for x, y in skull if y > 31 and abs(x - CX) > 13}, "G", "g")

    # Stripes, trimmed to the classic forehead M and two short marks per cheek
    paint(head, {(31, y) for y in range(12, 18)} | {(32, y) for y in range(12, 18)}, "s")
    paint(head, mirror({(27, 13), (27, 14), (26, 15), (26, 16), (25, 17)}), "s")
    paint(head, mirror({(11, 27), (12, 27), (13, 27), (12, 30), (13, 30), (14, 30)}), "s")

    # White muzzle: a narrow blaze between the eyes that opens into the chin
    muzzle = superellipse(CX, 35.5, 11.5, 7.5) | {(x, y) for y in range(23, 31) for x in range(30, 34)}
    muzzle |= {(x, y) for y in range(28, 31) for x in range(29, 35)}
    paint(head, muzzle & skull, "w")
    recolor(head, {(x, y) for x, y in muzzle if y >= 40}, "c", "w")

    # Fur ruff under the chin: a hand-set row of V-shaped tufts that overlaps the body
    bottom = dict(zip(range(15, 32), (41, 42, 43, 44, 43, 43, 44, 45, 46, 45, 45, 46, 47, 46, 46, 47, 48)))
    ruff = mirror({(x, y) for x, b in bottom.items() for y in range(36, b + 1)}) - skull
    paint(head, ruff, "w")
    recolor(head, {(x, y) for x, y in ruff if (x, y + 1) not in ruff}, "c", "w")
    recolor(head, {(x, y + 1) for x, y in edge_of(skull) if y >= 38}, "c", "w")

    # Eyes: the same stamp twice, so the light comes from one side; the glare is mirrored
    if sulk:
        stamp(head, 18, 25, EYE_SULK)
        stamp(head, 36, 25, [row[::-1] for row in EYE_SULK])
    else:
        stamp(head, 18, 21, EYE_PANIC if face == "panic" else EYE)
        stamp(head, 36, 21, EYE_PANIC if face == "panic" else EYE)

    # Nose; the bowed face carries it two rows lower
    drop = 2 if sulk else 0
    paint(head, {(31, 31 + drop), (32, 31 + drop)}, "p")
    paint(head, {(30, 31 + drop), (33, 31 + drop), (31, 32 + drop), (32, 32 + drop)}, "P")

    if sulk:
        # Corners of the mouth pulled down
        paint(head, mirror({(31, 36), (30, 36), (29, 37), (28, 38)}), "k")
    elif face == "panic":
        # Mouth open in an "o", brows pushed up in the middle, one drop of sweat
        paint(head, mirror({(31, 34), (30, 35), (30, 36), (30, 37), (31, 38)}), "k")
        paint(head, mirror({(31, 35), (31, 36), (31, 37)}), "P")
        paint(head, mirror({(19, 19), (20, 19), (21, 18), (22, 18), (23, 17), (24, 17)}), "s")
        paint(head, {(50, 19), (50, 20), (49, 21), (50, 21), (51, 21), (49, 22), (50, 22), (51, 22), (50, 23)}, "L")
    else:
        # The usual small smile
        paint(head, mirror({(31, 33), (30, 34), (29, 34), (28, 33)}), "k")

    outline(head, soft_from=40)
    return head


def build_body():
    """Body layer: torso filled up behind the head, raised front paws, and feet.

    Returns:
        dict (x, y) -> palette name on the full canvas.
    """
    body = {}

    # Torso: one pear-shaped superellipse whose narrow top sits behind the head and ruff
    torso = smooth({(x, y) for x, y in superellipse(CX, 53, 18.5, 17, p=2.3) if y >= BODY_Y + 1})
    paint(body, torso, "w")

    # Shade: light from the front, so the flanks and the floor side go cream
    recolor(body, {(x, y) for x, y in torso if abs(x - CX) > 13 and y > 48}, "c", "w")
    recolor(body, {(x, y) for x, y in torso if y > 64}, "c", "w")
    recolor(body, {(x, y) for x, y in torso if y > 66 and abs(x - CX) < 6}, "C", "wc")

    # Feet peeking out under the torso, each with a soft line and two toe marks
    feet = mirror(superellipse(24.5, 67.8, 5.5, 2.6))
    paint(body, feet, "w")
    paint(body, edge_of(feet) & torso, "C")
    paint(body, mirror({(23, 69), (26, 69)}), "C")

    # Raised front paws (the "dam dam" pose): soft-lined mitts with a shadow on the chest
    paws = mirror(superellipse(25.5, 52, 4.2, 3.3))
    shadow = {(x, y + 1) for x, y in paws} - paws
    recolor(body, shadow, "C", "wc")
    paint(body, paws, "w")
    recolor(body, {(x, y) for x, y in paws if y >= 54}, "c", "w")
    paint(body, edge_of(paws), "C")
    paint(body, mirror({(24, 54), (24, 55), (27, 54), (27, 55)}), "C")

    outline(body)
    return body


# --------------------------------------------------------------------------- back view
# Dam Dam is a "van" bicolour: tabby cap and tail, white everywhere else. The back
# view keeps both front silhouettes exactly (same ears, skull, ruff, torso and feet),
# so the back body pairs with the front head too (Ready: a look over the shoulder),
# and the same slack keeps the neck closed in every pairing.
TAIL_PATH = [  # centre line of the tail, base to tip: a "?" curling up the right side
    (32, 62), (35, 62), (38, 61), (41, 60), (44, 59), (47, 58), (50, 56), (52, 54),
    (53, 52), (54, 50), (54, 48), (53, 46), (51, 45), (49, 45), (48, 46), (48, 48),
]


def build_head_back():
    """Back-view head layer: the front head's silhouette, seen from behind.

    Returns:
        dict (x, y) -> palette name on the full canvas.
    """
    head = {}

    # Ears from behind: the same triangles, the back of each ear in tabby shade
    paint(head, mirror(triangle((13, 1), (10, 19), (27, 11))), "g")
    paint(head, mirror(triangle((14, 5), (13, 16), (23, 12))), "G")

    # Skull: the same superellipse and shading as the front
    skull = smooth(superellipse(CX, 26, 21.5, 16.5, p=2.4))
    paint(head, skull, "g")
    recolor(head, {(x, y) for x, y in skull if y < 15}, "h", "g")
    recolor(head, {(x, y) for x, y in skull if y > 31 and abs(x - CX) > 13}, "G", "g")

    # Tabby lines running down the back of the head toward the nape
    paint(head, {(x, y) for x in (31, 32) for y in (*range(11, 18), *range(20, 26), *range(28, 33))}, "s")
    paint(head, mirror({(25, y) for y in range(13, 19)} | {(24, y) for y in range(20, 25)} | {(24, y) for y in range(27, 31)}), "s")
    paint(head, mirror({(14, 22), (15, 22), (16, 22), (13, 27), (14, 27), (15, 27)}), "s")

    # The cap ends at the nape: white fur curves up into the tabby from the neck
    nape = superellipse(CX, 45, 10.5, 7.5) & skull
    paint(head, nape, "w")
    recolor(head, {(x, y - 1) for x, y in edge_of(nape) if (x, y - 1) not in nape}, "G", "g")

    # Ruff from behind: the same V-tufts, white like the body
    bottom = dict(zip(range(15, 32), (41, 42, 43, 44, 43, 43, 44, 45, 46, 45, 45, 46, 47, 46, 46, 47, 48)))
    ruff = mirror({(x, y) for x, b in bottom.items() for y in range(36, b + 1)}) - skull
    paint(head, ruff, "w")
    recolor(head, {(x, y) for x, y in ruff if (x, y + 1) not in ruff}, "c", "w")
    recolor(head, {(x, y + 1) for x, y in edge_of(skull) if y >= 38}, "c", "w")

    outline(head, soft_from=40)
    return head


def build_body_back():
    """Back-view body layer: the front torso and feet seen from behind, plus the tail.

    Returns:
        dict (x, y) -> palette name on the full canvas.
    """
    body = {}

    # Torso and shading exactly as the front, so the silhouette and the slack match
    torso = smooth({(x, y) for x, y in superellipse(CX, 53, 18.5, 17, p=2.3) if y >= BODY_Y + 1})
    paint(body, torso, "w")
    recolor(body, {(x, y) for x, y in torso if abs(x - CX) > 13 and y > 48}, "c", "w")
    recolor(body, {(x, y) for x, y in torso if y > 64}, "c", "w")
    recolor(body, {(x, y) for x, y in torso if y > 66 and abs(x - CX) < 6}, "C", "wc")

    # Back modelling: shoulder blades and a soft spine line
    paint(body, mirror({(24, 46), (25, 45), (26, 45), (27, 46)}), "c")
    paint(body, {(31, y) for y in range(48, 62, 2)} | {(32, y) for y in range(49, 62, 2)}, "c")

    # Heels: the same feet, with a soft line where they meet the torso
    feet = mirror(superellipse(24.5, 67.8, 5.5, 2.6))
    paint(body, feet, "w")
    paint(body, edge_of(feet) & torso, "C")

    # Tail: a 3-pixel tabby stroke along TAIL_PATH, ringed, with a dark tip
    tail = set()
    for cx, cy in TAIL_PATH:
        tail |= {(cx + dx, cy + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if abs(dx) + abs(dy) < 2}
    paint(body, tail, "g")
    for cx, cy in TAIL_PATH[3::4]:
        recolor(body, {(cx + dx, cy + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)}, "s", "g")
    recolor(body, {(x + dx, y + dy) for x, y in TAIL_PATH[-2:] for dx in (-1, 0, 1) for dy in (-1, 0, 1)}, "s", "g")

    # Tabby-shade line where the tail crosses the white back, so it reads in front of the torso
    rim = {(x + dx, y + dy) for x, y in tail for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - tail
    recolor(body, rim, "G", "wcC")

    outline(body)
    return body


# --------------------------------------------------------------------------- output
def rows_of(layer, y0, height):
    """Turns a layer into fixed-width text rows of hex palette indices.

    Args:
        layer: dict (x, y) -> palette name on the canvas.
        y0: first canvas row to emit.
        height: number of rows.
    Returns:
        list of strings, one per row, '.' for transparent.
    """
    hexd = "0123456789abcdef"
    return ["".join(hexd[INDEX[layer[(x, y)]]] if (x, y) in layer else "." for x in range(W))
            for y in range(y0, y0 + height)]


def write_header(path, head, body, head_back, body_back, head_panic, head_sulk):
    """Writes damdam.h: sizes, slack, palette, and the four layers as char grids.

    Args:
        path: output file.
        head, body: front layers from build_head and build_body.
        head_back, body_back: back-view layers; same rows and slack as the front ones.
        head_panic, head_sulk: the front head with the startled and the glaring face.
    """
    pal = ", ".join(f"0x{rgb:06X}" for _, rgb, _ in PALETTE)
    legend = "\n".join(f" *   {i:x} {desc}" for i, (_, _, desc) in enumerate(PALETTE))
    lines = [
        "/* Generated by Src/art/make_damdam.py: hand-designed Dam Dam pixel art. Do not edit by hand.",
        " *",
        " * Two overlapping layers on a 64 x 72 canvas. Draw ART_BODY at canvas row ART_BODY_Y,",
        " * then ART_HEAD at row 0. The head may move ART_SLACK_X pixels sideways and",
        " * ART_SLACK_Y pixels up (or ART_SLACK_DOWN down) against the body without a gap at the neck.",
        " *",
        " * Palette (hex char -> tone):",
        legend,
        " */",
        "#ifndef ART_DAMDAM_H",
        "#define ART_DAMDAM_H",
        "",
        f"#define ART_W {W}",
        f"#define ART_H {H}",
        f"#define ART_HEAD_H {HEAD_H}",
        f"#define ART_BODY_Y {BODY_Y}",
        f"#define ART_BODY_H {BODY_H}",
        f"#define ART_SLACK_X {SLACK_X}",
        f"#define ART_SLACK_Y {SLACK_Y}",
        f"#define ART_SLACK_DOWN {SLACK_DOWN}",
        f"#define ART_COLORS {len(PALETTE)}",
        f"#define ART_OUTLINE {INDEX['k']} /* darkest tone, always last */",
        "",
        "/* RGB888 tones in index order; a list macro so it can extend the Palette initializer. */",
        f"#define ART_PALETTE_LIST {pal}",
        "",
        "/* One char per pixel: hex index into ART_PALETTE_LIST, '.' is transparent. */",
        "static const char ART_HEAD[ART_HEAD_H][ART_W + 1] = {",
        *[f'    "{r}",' for r in rows_of(head, 0, HEAD_H)],
        "};",
        "",
        "static const char ART_BODY[ART_BODY_H][ART_W + 1] = {",
        *[f'    "{r}",' for r in rows_of(body, BODY_Y, BODY_H)],
        "};",
        "",
        "/* Back view: same silhouettes and slack, so any head pairs with any body. */",
        "static const char ART_HEAD_BACK[ART_HEAD_H][ART_W + 1] = {",
        *[f'    "{r}",' for r in rows_of(head_back, 0, HEAD_H)],
        "};",
        "",
        "static const char ART_BODY_BACK[ART_BODY_H][ART_W + 1] = {",
        *[f'    "{r}",' for r in rows_of(body_back, BODY_Y, BODY_H)],
        "};",
        "",
        "/* The front head, startled: drawn when the kit is tilted past 20 degrees (input.h). */",
        "static const char ART_HEAD_PANIC[ART_HEAD_H][ART_W + 1] = {",
        *[f'    "{r}",' for r in rows_of(head_panic, 0, HEAD_H)],
        "};",
        "",
        "/* The front head, glaring with folded ears: drawn while the song is stalled or paused. */",
        "static const char ART_HEAD_SULK[ART_HEAD_H][ART_W + 1] = {",
        *[f'    "{r}",' for r in rows_of(head_sulk, 0, HEAD_H)],
        "};",
        "",
        "#endif",
        "",
    ]
    path.write_text("\n".join(lines), encoding="utf-8")


def write_preview(path, pairs, zoom=5):
    """Renders each head/body pairing at rest and at the head's slack limits, to check the neck.

    Args:
        path: output PNG.
        pairs: list of (head, body) layers, one preview row each.
        zoom: screen pixels per art pixel in the preview.
    """
    from PIL import Image

    rgb = {name: ((v >> 16) & 255, (v >> 8) & 255, v & 255) for name, v, _ in PALETTE}
    offsets = [(0, 0), (-SLACK_X, 0), (SLACK_X, 0), (0, -SLACK_Y), (-SLACK_X, -SLACK_Y), (SLACK_X, -SLACK_Y), (0, SLACK_DOWN)]
    pad = SLACK_X + 2
    cell_w, cell_h = W + 2 * pad, H + SLACK_Y + 4
    img = Image.new("RGB", (cell_w * len(offsets), cell_h * len(pairs)), (0x2A, 0x20, 0x1B))  # Theme Espresso

    # Body first, head on top, for each pairing and head offset
    for row, (head, body) in enumerate(pairs):
        for i, (dx, dy) in enumerate(offsets):
            ox, oy = i * cell_w + pad, row * cell_h + SLACK_Y + 2
            for layer, sx, sy in ((body, 0, 0), (head, dx, dy)):
                for (x, y), name in layer.items():
                    img.putpixel((ox + x + sx, oy + y + sy), rgb[name])
    img.resize((img.width * zoom, img.height * zoom), Image.NEAREST).save(path)


def write_tilt_preview(path, layers, zoom=5):
    """Renders the front cat leaning as the kit tilts, to check neck, screen edge and face.

    The lean is the core's: rows at or above the neck move by it, rows below shear down to
    feet that stay put. Each cell is as wide as the LCD (80 art pixels), so what is cut off
    here is cut off there.

    Args:
        path: output PNG.
        layers: dict with keys head, body, head_panic.
        zoom: screen pixels per art pixel in the preview.
    """
    import math

    from PIL import Image

    rgb = {name: ((v >> 16) & 255, (v >> 8) & 255, v & 255) for name, v, _ in PALETTE}
    screen, angles = 80, (-30, -20, -10, 0, 10, 20, 30)
    neck, feet = HEAD_H - 1, H - 1
    img = Image.new("RGB", ((screen + 2) * len(angles), H + 4), (0x2A, 0x20, 0x1B))  # Theme Espresso

    # Body sheared about the feet, then the head as one block on the neck row
    for i, deg in enumerate(angles):
        lean = (feet - neck) * math.tan(math.radians(deg))
        head = layers["head_panic"] if abs(deg) >= 20 else layers["head"]
        for layer, whole in ((layers["body"], False), (head, True)):
            for (x, y), name in layer.items():
                shift = lean if whole or y <= neck else lean * (feet - y) / (feet - neck)
                sx = x + (screen - W) // 2 + round(shift)
                if 0 <= sx < screen:
                    img.putpixel((i * (screen + 2) + sx, y + 2), rgb[name])
    img.resize((img.width * zoom, img.height * zoom), Image.NEAREST).save(path)


def write_layer_pngs(folder, layers, zooms=(3, 2)):
    """Writes each layer as a transparent PNG at screen size, for TouchGFX Image widgets.

    Head images cover canvas rows 0..HEAD_H-1 and body images rows BODY_Y..H-1,
    all ART_W wide, so their top-left corners line up with the canvas the same
    way the renderer places the layers.

    Args:
        folder: output folder; gets damdam_{head,body}[_back][_x2].png.
        layers: dict of the layers; keys starting with head use the head's rows.
        zooms: screen pixels per art pixel; 3 is the Dance layout (no suffix), 2 the
            Begin/Ready layout (suffix _x2).
    """
    from PIL import Image

    folder.mkdir(parents=True, exist_ok=True)
    rgba = {name: ((v >> 16) & 255, (v >> 8) & 255, v & 255, 255) for name, v, _ in PALETTE}

    # One RGBA image per layer and zoom, transparent where the layer has no pixel
    for key, layer in layers.items():
        y0, height = (0, HEAD_H) if key.startswith("head") else (BODY_Y, BODY_H)
        img = Image.new("RGBA", (W, height), (0, 0, 0, 0))
        for (x, y), tone in layer.items():
            if y0 <= y < y0 + height:
                img.putpixel((x, y - y0), rgba[tone])
        for zoom in zooms:
            name = f"damdam_{key}.png" if zoom == 3 else f"damdam_{key}_x{zoom}.png"
            img.resize((W * zoom, height * zoom), Image.NEAREST).save(folder / name)


def main():
    """Builds both layers, writes damdam.h next to this script, and optionally a preview and PNGs."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--preview", type=pathlib.Path, help="also write a PNG preview here")
    ap.add_argument("--tilt", type=pathlib.Path, help="also write a PNG of the cat leaning from -30 to 30 degrees here")
    ap.add_argument("--png", type=pathlib.Path, help="also write every layer as TouchGFX PNGs (zoom 3 and 2) into this folder")
    args = ap.parse_args()

    layers = {"head": build_head(), "body": build_body(),
              "head_back": build_head_back(), "body_back": build_body_back(),
              "head_panic": build_head("panic"), "head_sulk": build_head("sulk")}
    out = pathlib.Path(__file__).with_name("damdam.h")
    write_header(out, **layers)
    # Preview rows: front, back (Begin), front head on back body (Ready), startled, glaring
    if args.preview:
        write_preview(args.preview, [(layers["head"], layers["body"]),
                                     (layers["head_back"], layers["body_back"]),
                                     (layers["head"], layers["body_back"]),
                                     (layers["head_panic"], layers["body"]),
                                     (layers["head_sulk"], layers["body"])])
    if args.tilt:
        write_tilt_preview(args.tilt, layers)
    if args.png:
        write_layer_pngs(args.png, layers)
    print(f"wrote {out.name} ({len(PALETTE)} tones, {len(layers)} layers)")


if __name__ == "__main__":
    main()
