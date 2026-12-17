#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The hub's card (docs/card.png): nine of orrery's pictures side by side, the words taken out.

    ./build_web.sh && node tests/shot.mjs build/shots && python3 tools/gen_card.py [OUT.png]

The pictures are the firmware's own screens (240 x 240, drawn by tests/shot.mjs), cut to the picture between the
four values at the top and the line at the bottom."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SHOTS = ROOT / "build/shots"
SIZE, GAP = 1024, 16                   # 3 x 320 + 4 x 16
CELL = (SIZE - 4 * GAP) // 3
TOP, BOTTOM = 58, 214                  # the picture's rows (HOME's starts higher, under its thin strip)
LABEL = [(0, 0, 62, 76)]               # "op 3", "track 2"
TAG = [(192, 0, 240, 76)]              # "x1", "hold"
LINE = [(0, 0, 240, 73)]               # GLO's load
CARD = [                               # shot, boxes to clear, the square cut out: centre x, centre y, side
    ("home", [], 121, 121, 212), ("seq_bars3", LABEL, 120, 136, 168), ("lfo", [], 122, 132, 216),
    ("arp_hold", TAG, 120, 132, 206), ("splash_name", [(0, 197, 240, 240)], 120, 122, 168), ("env", LABEL + TAG, 119, 136, 216),
    ("seq_bars4", LABEL, 120, 132, 160), ("glo", LINE, 120, 141, 160), ("seq_tracks", LABEL, 120, 132, 160),
]


def cell(name, clear, cx, cy, side):
    im = Image.open(SHOTS / f"{name}.png").convert("RGB").resize((240, 240), Image.NEAREST)
    d = ImageDraw.Draw(im)
    for box in clear + ([] if name == "splash_name" else [(0, 0, 240, 24 if name == "home" else TOP), (0, BOTTOM, 240, 240)]):
        d.rectangle(box, fill=0)
    big = Image.new("RGB", (240 * 8, 240 * 8))
    big.paste(im.resize(big.size, Image.NEAREST))
    x, y, s = (cx - side / 2) * 8, (cy - side / 2) * 8, side * 8
    return big.crop((int(x), int(y), int(x + s), int(y + s))).resize((CELL, CELL), Image.LANCZOS)


card = Image.new("RGB", (SIZE, SIZE))
for i, c in enumerate(CARD):
    card.paste(cell(*c), (GAP + i % 3 * (CELL + GAP), GAP + i // 3 * (CELL + GAP)))
out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "docs/card.png"
px = card.load()                       # the dim greys up, the colours as they are: the hub shows it small
for y in range(SIZE):
    for x in range(SIZE):
        m = max(px[x, y])
        if m:
            px[x, y] = tuple(round(v * (255 / m) ** 0.35) for v in px[x, y])
card.quantize(128, dither=Image.Dither.NONE).save(out, optimize=True)
print(f"gen_card: {out} ({out.stat().st_size // 1024} KB)")
