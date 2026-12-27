#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The hub's card (docs/card.png): nine of orrery's pictures side by side, the words taken out.

    ./build_web.sh && node tests/card_shots.mjs build/card && python3 tools/gen_card.py [OUT.png]

The pictures are the firmware's own screens (240 x 240, drawn by tests/card_shots.mjs), cut to the picture between
the four values at the top and the line at the bottom."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SHOTS = ROOT / "build/card"
SIZE, GAP = 1024, 16                   # 3 x 320 + 4 x 16
CELL = (SIZE - 4 * GAP) // 3
PLAYED, NUMBERS = 26, 58               # the values above the picture: a thin strip, or large numbers
FOOT = 219
TRACK = [(0, 0, 58, 46)]               # "track 4"
MODE = [(0, 0, 90, 46)]                # "order 1/16"
OP = [(0, 0, 62, 76), (192, 0, 240, 76)]   # "op 1", "x1"
CARD = [                               # screen, its values' height, boxes to clear, the square cut out: centre x, centre y, side
    ("home", PLAYED, [], 120, 121, 212), ("seq3", PLAYED, TRACK, 120, 118, 200), ("lfo", NUMBERS, [], 120, 132, 222),
    ("arp", PLAYED, MODE, 120, 121, 216), ("splash", 0, [(0, 197, 240, 240)], 120, 113, 184), ("env", NUMBERS, OP, 119, 140, 222),
    ("seq4", PLAYED, TRACK, 120, 121, 200), ("glo", NUMBERS, [], 120, 141, 160), ("seq1", PLAYED, TRACK, 120, 121, 200),
]


def cell(name, top, clear, cx, cy, side):
    raw = (SHOTS / f"{name}.raw").read_bytes()
    im = Image.new("RGB", (240, 240))
    im.putdata([((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)
                for v in (raw[k] << 8 | raw[k + 1] for k in range(0, len(raw), 2))])
    d = ImageDraw.Draw(im)
    for box in clear + ([(0, 0, 240, top), (0, FOOT, 240, 240)] if top else []):
        d.rectangle(box, fill=0)
    big = im.resize((240 * 8, 240 * 8), Image.NEAREST)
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
card.save(out, optimize=True)
print(f"gen_card: {out} ({out.stat().st_size // 1024} KB)")
