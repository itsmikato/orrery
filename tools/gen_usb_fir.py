#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The interpolation table of fm1/usb_rate.h:  tools/gen_usb_fir.py build/gen/usb_fir.h

A windowed sinc (Kaiser), TAPS points at PHASES + 1 places between two samples; 2^22 is 1, and each
row sums to it."""
import math
import sys

TAPS, PHASES, BETA = 32, 128, 8.0
ONE = 1 << 22


def i0(x):
    s = t = 1.0
    for k in range(1, 40):
        t *= (x / 2 / k) ** 2
        s += t
    return s


rows = []
for p in range(PHASES + 1):
    row = []
    for j in range(TAPS):
        t = j - (TAPS // 2 - 1) - p / PHASES       # from the place looked for to this sample
        u = t / (TAPS / 2)
        w = i0(BETA * math.sqrt(1 - u * u)) / i0(BETA) if abs(u) < 1 else 0.0
        row.append((1.0 if t == 0 else math.sin(math.pi * t) / (math.pi * t)) * w)
    s = sum(row)
    row = [round(c / s * ONE) for c in row]
    row[TAPS // 2 - 1 + (p > PHASES // 2)] += ONE - sum(row)
    rows.append(row)
# usb_rate.h sums (c >> 8) * x for 16-bit x in 32 bits, and takes (next row - row) * 14 bits
assert TAPS % 4 == 0
assert max(sum(abs(c >> 8) + 1 for c in r) for r in rows) * 32768 < 2 ** 31
assert max(abs(b - a) for r, q in zip(rows, rows[1:]) for a, b in zip(r, q)) < 2 ** 17
with open(sys.argv[1], "w") as f:
    f.write("/* made by tools/gen_usb_fir.py */\n")
    f.write(f"#define UF_TAPS {TAPS}u\n#define UF_PHASES {PHASES}u\n#define UF_BITS {PHASES.bit_length() - 1}u\n")
    f.write("static const int32_t USB_FIR[UF_PHASES + 1u][UF_TAPS] = {\n")
    for r in rows:
        f.write("    {" + ", ".join(str(c) for c in r) + "},\n")
    f.write("};\n")
