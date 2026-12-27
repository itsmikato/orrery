#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""orrery's own instruments -> a C header:  tools/instruments.py build/gen/instruments.h

Twenty-one instruments (PRESETS) with five versions each (ALGORITHM), every one written here by hand: six operators, what
plays along with them (vibrato, effects), how it is tuned.
An operator: ratio, level, four rates, four levels, and where needed
  det  detune -7..7      vel  how much the strike matters 0..7    rs  higher notes shorter 0..7
  hi   level lost above the break point (middle C)    lo  the same below it    am  how far the LFO moves its level
Ratio 0.5, 1, 1.41, 3, 14 ...: a whole number with up to 99 hundredths."""
import sys


def op(ratio, level, rates, levels, det=0, vel=0, rs=0, hi=0, lo=0, am=0):
    coarse = 0 if ratio < 1 else int(ratio + 1e-6)
    fine = round((ratio / (coarse or 0.5) - 1) * 100)
    assert 0 <= fine <= 99 and coarse < 32
    return [*rates, *levels, 39, lo, hi, 0 | 0 << 2, rs | (det + 7) << 3, am | vel << 2, level, coarse << 1, fine]


def pluck(d1, d2, mid, off=52, hit=99):
    """rates and levels of something struck: to `mid` at rate d1, then fading at d2"""
    return (hit, d1, d2, off), (99, mid, 0, 0)


def hold(rise, level=95, off=64):
    """... of something blown or bowed"""
    return (rise, 44, 36, off), (99, level, level, 0)


HEARD = {1: (1, 3), 2: (1, 3), 5: (1, 3, 5), 16: (1,), 18: (1,), 19: (1, 4, 5), 22: (1, 3, 4, 5), 32: (1, 2, 3, 4, 5, 6)}


def voice(name, alg, fb, ops, lfo=(35, 0, 0, 0, 4, 0), octave=0, sync=1, gain=0, bend=((99, 99, 99, 99), (50, 50, 50, 50))):
    """ops: OP 1 first. lfo: speed, delay, pitch depth, level depth, wave (4: sine), pitch sensitivity. gain: the
    heard operators so many steps (0.75 dB) louder. bend: the pitch's own envelope, rates and levels (50: the note)"""
    assert len(name) <= 10
    for i in HEARD[alg]:
        if ops[i - 1][14]:
            ops[i - 1][14] = max(0, min(99, ops[i - 1][14] + gain))
    b = [x for o in reversed(ops) for x in o]
    b += [*bend[0], *bend[1], alg - 1, fb | sync << 3, *lfo[:4], lfo[4] << 1 | lfo[5] << 4, 24 + 12 * octave]
    b += name.ljust(10).encode()
    assert len(b) == 128 and all(0 <= x < 128 for x in b), (name, len(b))
    return b


OFF = op(1, 0, (99, 99, 99, 99), (0, 0, 0, 0))
DIST, FILTER, PHASER, CHORUS, DELAY, REVERB = range(6)
USUAL = [(40, 60, 70), (0, 70, 20), (30, 60, 50), (30, 50, 50), (40, 40, 35), (1, 50, 30)]
ROOM, HALL, PLATE = range(3)

INSTRUMENTS = [
    ("E-PIANO", [
        # a tine (14 times the note, gone at once) over a warm, slowly fading body; struck hard it barks
        (voice("E-PIANO", 5, 4, [
            op(1, 93, (96, 26, 13, 52), (99, 88, 0, 0), vel=2, rs=2),
            op(1, 73, (97, 36, 16, 50), (99, 80, 0, 0), vel=6, rs=2, hi=18),
            op(1, 89, (96, 24, 12, 52), (99, 86, 0, 0), det=3, vel=2, rs=2),
            op(14, 64, (99, 62, 40, 60), (99, 50, 0, 0), vel=6, rs=3, hi=25),
            op(1, 85, (96, 25, 12, 52), (99, 86, 0, 0), det=-3, vel=2, rs=2),
            op(1, 64, (97, 34, 16, 50), (99, 82, 0, 0), vel=5, rs=2, hi=20),
        ]), {CHORUS: (12, 34, 34), REVERB: (ROOM, 35, 12)}),
        # a reed: hollow (every other overtone), barking, with a slow tremolo
        (voice("REED PIANO", 5, 5, [
            op(1, 94, *pluck(30, 18, 86, 56), vel=2, rs=2, am=2), op(2, 72, *pluck(38, 20, 82), vel=6, rs=2, hi=16),
            op(1, 88, *pluck(28, 17, 85, 56), det=2, vel=2, rs=2, am=2), op(1, 74, *pluck(40, 22, 78), vel=6, rs=2, hi=18),
            op(2, 68, *pluck(44, 26, 74, 56), vel=4, rs=2), op(3, 62, *pluck(56, 34, 60), vel=6, rs=3, hi=24),
        ], lfo=(46, 0, 0, 30, 4, 0), sync=0), {DIST: (8, 62, 32), REVERB: (ROOM, 36, 10)}),
        # the eighties: glassy tines, two of them, wide
        (voice("GLASS KEYS", 5, 5, [
            op(1, 92, *pluck(25, 12, 88, 48), det=-2, vel=2, rs=2), op(14, 70, *pluck(50, 30, 66, 50), vel=5, rs=3, hi=24),
            op(1, 90, *pluck(24, 12, 87, 48), det=2, vel=2, rs=2), op(1, 70, *pluck(36, 18, 80), vel=5, rs=2, hi=18),
            op(2, 74, *pluck(30, 16, 80, 48), det=3, vel=3, rs=2), op(7, 60, *pluck(48, 28, 62), vel=6, rs=3, hi=26),
        ]), {CHORUS: (14, 50, 48), REVERB: (HALL, 46, 20)}),
        # a string hit by a tangent: thin, dry, gone when let go
        (voice("CLAVINET", 5, 6, [
            op(1, 93, *pluck(36, 24, 84, 72), vel=2, rs=3), op(3, 82, *pluck(40, 26, 84, 66), vel=4, rs=2, hi=22),
            op(1, 88, *pluck(38, 26, 82, 72), det=1, vel=2, rs=3), op(5, 74, *pluck(46, 28, 78, 66), vel=5, rs=2, hi=28),
            op(2, 78, *pluck(42, 30, 78, 72), vel=3, rs=3), op(1, 80, *pluck(50, 32, 74, 66), vel=5, rs=2, hi=20),
        ], gain=6), {PHASER: (14, 46, 34), REVERB: (ROOM, 28, 8)}),
        # only the warm part, a little late
        (voice("SOFT KEYS", 5, 2, [
            op(1, 95, *pluck(24, 13, 90, 44, 84), det=-2, vel=2, rs=1), op(1, 58, *pluck(34, 16, 82), vel=4, hi=18),
            op(1, 93, *pluck(23, 12, 89, 44, 82), det=3, vel=2, rs=1), op(2, 48, *pluck(36, 18, 78), vel=4, hi=18),
            op(0.5, 74, *pluck(26, 14, 86, 44, 84), vel=1), OFF,
        ]), {CHORUS: (10, 44, 46), REVERB: (HALL, 60, 28)}),
    ]),
    ("PIANO", [
        # three strings a little apart, the hammer's knock at the front, the octave fading first
        (voice("PIANO", 5, 5, [
            op(1, 97, (97, 36, 14, 50), (99, 84, 0, 0), vel=2, rs=3),
            op(1, 78, (98, 40, 16, 48), (99, 82, 0, 0), vel=4, rs=3, hi=28),
            op(1, 93, (97, 34, 12, 50), (99, 82, 0, 0), det=2, vel=2, rs=3),
            op(3, 70, (98, 44, 18, 48), (99, 78, 0, 0), vel=5, rs=3, hi=34),
            op(2, 82, (97, 42, 20, 50), (99, 76, 0, 0), det=-1, vel=3, rs=3),
            op(5, 68, (99, 54, 28, 55), (99, 60, 0, 0), vel=6, rs=3, hi=36),
        ]), {REVERB: (HALL, 34, 14)}),
        # felt between hammer and string: the knock louder than the brightness
        (voice("FELT PIANO", 5, 6, [
            op(1, 98, *pluck(36, 15, 83, 46, 88), vel=3, rs=3), op(1, 66, *pluck(46, 20, 76), vel=5, rs=3, hi=26),
            op(1, 93, *pluck(34, 13, 81, 46, 88), det=1, vel=3, rs=3), op(2, 54, *pluck(50, 24, 70), vel=5, rs=3, hi=28),
            op(0.5, 72, *pluck(64, 60, 30, 60), vel=3), op(3.7, 78, *pluck(74, 60, 20), vel=3),
        ]), {REVERB: (HALL, 52, 24)}),
        # a concert grand with the lid open
        (voice("BRIGHT PNO", 5, 5, [
            op(1, 96, *pluck(36, 14, 84, 50), vel=2, rs=3), op(1, 84, *pluck(40, 16, 84, 48), vel=4, rs=3, hi=28),
            op(1, 93, *pluck(34, 12, 82, 50), det=2, vel=2, rs=3), op(3, 78, *pluck(44, 20, 80, 48), vel=5, rs=3, hi=34),
            op(2, 84, *pluck(42, 20, 76, 50), det=-1, vel=3, rs=3), op(6, 74, *pluck(52, 28, 68, 55), vel=6, rs=3, hi=36),
        ]), {REVERB: (HALL, 40, 16)}),
        # three strings a note, tuned long ago
        (voice("HONKY TONK", 5, 5, [
            op(1, 94, *pluck(38, 18, 82, 54), det=-7, vel=2, rs=3), op(2, 74, *pluck(44, 22, 78), vel=4, rs=3, hi=30),
            op(1, 94, *pluck(37, 18, 82, 54), det=7, vel=2, rs=3), op(1, 80, *pluck(42, 20, 80), vel=4, rs=3, hi=28),
            op(2, 84, *pluck(44, 24, 76, 54), det=5, vel=3, rs=3), op(3, 68, *pluck(52, 28, 68), vel=5, rs=3, hi=32),
        ]), {REVERB: (ROOM, 40, 14)}),
        # plucked by a quill: always as loud, rich to the top
        (voice("HARPSICHRD", 5, 4, [
            op(1, 88, *pluck(34, 20, 84, 62), rs=3), op(4, 82, *pluck(36, 20, 84, 60), rs=3, hi=26),
            op(2, 88, *pluck(36, 22, 82, 62), det=1, rs=3), op(3, 80, *pluck(38, 22, 82, 60), rs=3, hi=28),
            op(1, 84, *pluck(34, 20, 84, 62), det=-2, rs=3), op(7, 74, *pluck(44, 24, 76, 60), rs=3, hi=30),
        ], gain=4), {REVERB: (ROOM, 54, 16)}),
    ]),
    ("ORGAN", [
        # drawbars 16' 8' 5 1/3' 4' and a percussion on the twelfth; turning slowly
        (voice("ORGAN", 32, 2, [
            op(0.5, 88, (94, 99, 99, 78), (99, 99, 99, 0)),
            op(1, 92, (94, 99, 99, 78), (99, 99, 99, 0), am=1),
            op(1.5, 82, (94, 99, 99, 78), (99, 99, 99, 0)),
            op(2, 80, (94, 99, 99, 78), (99, 99, 99, 0), am=1),
            op(3, 88, (99, 62, 99, 78), (99, 0, 0, 0)),
            op(4, 66, (94, 99, 99, 78), (99, 99, 99, 0), det=1),
        ], lfo=(44, 0, 5, 14, 4, 2), sync=0), {CHORUS: (66, 26, 46), REVERB: (ROOM, 40, 12)}),
        # pipes in stone: principals up to the mixture, speaking slowly
        (voice("CHURCH", 32, 2, [
            op(0.5, 86, *hold(68, 99, 58)), op(1, 90, *hold(72, 99, 58), det=1), op(2, 86, *hold(74, 99, 58), det=-1),
            op(3, 76, *hold(76, 99, 58)), op(4, 78, *hold(78, 99, 58), det=2), op(6, 68, *hold(80, 99, 58), det=-2),
        ]), {REVERB: (HALL, 82, 40)}),
        # two stopped flutes, the tremulant on
        (voice("SOFT ORGAN", 32, 0, [
            op(0.5, 88, *hold(76, 99, 66), am=1), op(1, 92, *hold(78, 99, 66), am=1), op(1, 84, *hold(78, 99, 66), det=3, am=1),
            op(3, 62, *hold(80, 99, 66)), OFF, OFF,
        ], lfo=(42, 10, 4, 18, 4, 2), sync=0), {CHORUS: (40, 30, 40), REVERB: (HALL, 48, 22)}),
        # reeds and a bellows
        (voice("HARMONIUM", 5, 6, [
            op(1, 92, *hold(64, 97, 66), det=-3), op(1, 82, *hold(66, 97, 66), hi=20),
            op(1, 90, *hold(62, 97, 66), det=4), op(2, 80, *hold(66, 97, 66), hi=24),
            op(2, 82, *hold(64, 97, 66), det=-2), op(1, 82, *hold(66, 97, 66), hi=26),
        ], lfo=(28, 20, 4, 8, 4, 2), sync=0, gain=4), {REVERB: (ROOM, 50, 16)}),
        # every drawbar out, the amplifier hot
        (voice("ROCK ORGAN", 32, 3, [
            op(0.5, 88, *hold(96, 99, 80)), op(1, 90, *hold(96, 99, 80), am=1), op(1.5, 86, *hold(96, 99, 80)),
            op(2, 84, *hold(96, 99, 80), am=1), op(3, 82, *hold(96, 99, 80)), op(4, 78, *hold(96, 99, 80), det=1),
        ], lfo=(58, 0, 7, 16, 4, 2), sync=0), {DIST: (30, 58, 26), CHORUS: (80, 24, 44), REVERB: (ROOM, 44, 14)}),
    ]),
    ("GUITAR", [
        # nylon: the finger's noise, a bright start that rounds off at once, a body an octave up
        (voice("GUITAR", 5, 6, [
            op(1, 99, (99, 36, 18, 58), (99, 82, 0, 0), vel=2, rs=3),
            op(3, 73, (99, 52, 24, 55), (99, 72, 0, 0), vel=5, rs=3, hi=22),
            op(1, 92, (99, 38, 19, 58), (99, 80, 0, 0), det=1, vel=2, rs=3),
            op(1, 78, (99, 46, 22, 55), (99, 72, 0, 0), vel=4, rs=3, hi=18),
            op(2, 83, (99, 50, 28, 60), (99, 70, 0, 0), vel=3, rs=3),
            op(7, 72, (99, 76, 60, 60), (99, 30, 0, 0), vel=6, rs=2, hi=20),
        ]), {REVERB: (ROOM, 52, 18)}),
        # steel strings, a pick
        (voice("STEEL GTR", 5, 6, [
            op(1, 97, *pluck(36, 16, 84, 60), vel=2, rs=3), op(3, 82, *pluck(46, 20, 82, 55), vel=4, rs=3, hi=24),
            op(1, 92, *pluck(36, 17, 82, 60), det=2, vel=2, rs=3), op(1, 82, *pluck(42, 20, 80, 55), vel=4, rs=3, hi=20),
            op(2, 86, *pluck(44, 24, 76, 60), det=-1, vel=3, rs=3), op(6, 78, *pluck(62, 34, 58, 60), vel=6, rs=2, hi=24),
        ]), {REVERB: (ROOM, 54, 18)}),
        # a pickup near the neck, a clean amplifier with its chorus
        (voice("ELEC GTR", 5, 5, [
            op(1, 98, *pluck(30, 15, 87, 62), vel=2, rs=2), op(1, 78, *pluck(40, 18, 82, 58), vel=5, rs=2, hi=18),
            op(1, 90, *pluck(30, 16, 86, 62), det=-1, vel=2, rs=2), op(2, 74, *pluck(44, 22, 78, 58), vel=5, rs=2, hi=22),
            op(3, 70, *pluck(46, 26, 72, 62), vel=4, rs=3), op(1, 70, *pluck(66, 40, 50, 60), vel=6),
        ]), {CHORUS: (16, 40, 44), DELAY: (46, 26, 12), REVERB: (ROOM, 48, 16)}),
        # long strings in a wooden frame
        (voice("HARP", 5, 2, [
            op(1, 99, *pluck(30, 16, 86, 34), vel=2, rs=3), op(2, 64, *pluck(50, 26, 70), vel=5, rs=3, hi=22),
            op(1, 90, *pluck(30, 16, 85, 34), det=1, vel=2, rs=3), op(1, 60, *pluck(46, 24, 74), vel=4, rs=3, hi=18),
            op(3, 68, *pluck(48, 32, 66, 40), vel=4, rs=3), op(1, 56, *pluck(60, 40, 50), vel=5),
        ], gain=-2), {REVERB: (HALL, 62, 30)}),
        # silk strings over a hollow board; the note bends into its place
        (voice("KOTO", 5, 5, [
            op(1, 97, *pluck(38, 20, 80, 54), vel=2, rs=3), op(4, 78, *pluck(50, 24, 74, 55), vel=5, rs=3, hi=24),
            op(1, 90, *pluck(40, 22, 78, 54), det=3, vel=2, rs=3), op(3, 76, *pluck(48, 24, 76, 55), vel=4, rs=3, hi=24),
            op(2, 82, *pluck(50, 30, 70, 54), vel=4, rs=3), op(5, 78, *pluck(68, 44, 40, 60), vel=6, rs=2, hi=20),
        ]), {REVERB: (HALL, 50, 20)}),
    ]),
    ("BASS", [
        # an octave down; a round body, the finger heard at the front, a growl when struck hard
        (voice("BASS", 16, 5, [
            op(1, 99, (98, 38, 24, 62), (99, 90, 0, 0), vel=2, rs=2),
            op(1, 79, (99, 44, 22, 60), (99, 80, 0, 0), vel=5, rs=2, hi=14),
            op(0.5, 50, (99, 40, 26, 60), (99, 82, 0, 0), vel=2),
            op(3, 52, (99, 55, 30, 60), (99, 60, 0, 0), vel=4),
            op(2, 63, (99, 62, 36, 60), (99, 50, 0, 0), vel=5, rs=2),
            op(9, 60, (99, 74, 50, 60), (99, 20, 0, 0), vel=5),
        ], octave=-1), {}),
        # a saw that closes as the note goes on
        (voice("SYNTH BASS", 16, 7, [
            op(1, 99, (99, 36, 30, 66), (99, 92, 88, 0), vel=1), op(1, 86, (99, 42, 30, 60), (99, 76, 66, 0), vel=4, hi=10),
            op(0.5, 62, (99, 40, 30, 60), (99, 90, 86, 0)), op(1, 60, (99, 50, 30, 60), (99, 60, 40, 0), vel=3),
            op(2, 72, (99, 48, 30, 60), (99, 64, 46, 0), vel=5, hi=12), op(1, 70, (99, 50, 30, 60), (99, 60, 40, 0), vel=3),
        ], octave=-1), {}),
        # felt more than heard
        (voice("SUB BASS", 16, 0, [
            op(1, 99, (97, 34, 30, 64), (99, 96, 94, 0), vel=1), op(1, 56, (99, 46, 30, 60), (99, 78, 70, 0), vel=3, hi=10),
            op(2, 40, (99, 60, 40, 60), (99, 50, 0, 0), vel=3), OFF, OFF, OFF,
        ], octave=-1), {}),
        # the thumb: metal at the front, then a bright string
        (voice("SLAP BASS", 16, 6, [
            op(1, 99, *pluck(38, 22, 88, 66), vel=2, rs=2), op(1, 82, *pluck(50, 24, 78, 60), vel=5, rs=2, hi=12),
            op(3, 74, *pluck(54, 28, 68, 60), vel=5, rs=2), op(5, 66, *pluck(60, 36, 50, 60), vel=5),
            op(7, 70, *pluck(66, 44, 30, 60), vel=6, rs=2), op(9, 72, *pluck(76, 50, 20, 60), vel=6),
        ], octave=-1), {}),
        # feedback through a low-pass that sings
        (voice("ACID BASS", 16, 7, [
            op(1, 99, (99, 34, 30, 70), (99, 94, 90, 0), vel=1), op(1, 90, (99, 46, 32, 66), (99, 80, 72, 0), vel=4, hi=8),
            op(2, 70, (99, 52, 34, 66), (99, 62, 50, 0), vel=5), OFF,
            op(1, 80, (99, 50, 32, 66), (99, 74, 64, 0), vel=4), op(1, 76, (99, 99, 99, 66), (99, 99, 99, 0)),
        ], octave=-1), {FILTER: (0, 52, 72), DIST: (18, 70, 22)}),
    ]),
    ("STRINGS", [
        # a section: three desks that are never quite together, bows that take a moment
        (voice("STRINGS", 5, 6, [
            op(1, 92, (54, 40, 30, 46), (99, 96, 94, 0), det=-4, vel=1),
            op(1, 80, (58, 42, 30, 44), (92, 96, 94, 0), vel=2, hi=24),
            op(1, 92, (50, 40, 30, 44), (99, 96, 94, 0), det=4, vel=1),
            op(2, 75, (56, 42, 30, 44), (90, 96, 94, 0), det=2, vel=2, hi=26),
            op(2, 73, (48, 40, 30, 46), (99, 96, 92, 0), det=-2, vel=1),
            op(2, 70, (54, 42, 30, 44), (90, 96, 94, 0), det=-3, vel=2, hi=30),
        ], lfo=(34, 38, 8, 0, 4, 2), sync=0), {CHORUS: (18, 46, 48), REVERB: (HALL, 60, 30)}),
        # slow, wide and soft
        (voice("WARM PAD", 5, 5, [
            op(1, 92, (45, 36, 30, 34), (99, 97, 95, 0), det=-5), op(1, 72, (34, 34, 28, 34), (94, 97, 92, 0), hi=20),
            op(1, 92, (43, 36, 30, 34), (99, 97, 95, 0), det=5), op(1, 70, (30, 34, 28, 34), (90, 97, 90, 0), det=2, hi=20),
            op(0.5, 68, (42, 36, 30, 36), (99, 97, 95, 0), det=1), op(2, 58, (28, 34, 28, 34), (88, 97, 88, 0), hi=24),
        ], lfo=(22, 30, 5, 0, 4, 1), sync=0), {CHORUS: (10, 60, 56), REVERB: (HALL, 72, 36)}),
        # one player, close: the bow's bite, then the vibrato
        (voice("CELLO", 5, 6, [
            op(1, 97, *hold(58, 95, 58), vel=2), op(1, 82, *hold(62, 95, 56), vel=3, hi=24),
            op(2, 82, *hold(58, 93, 58), vel=2), op(1, 78, *hold(62, 94, 56), vel=3, hi=26),
            op(3, 72, *hold(60, 92, 58), vel=3), op(2, 74, *hold(70, 92, 56), vel=3, hi=28),
        ], lfo=(38, 42, 10, 5, 4, 2)), {REVERB: (HALL, 46, 20)}),
        # fingers instead of bows
        (voice("PIZZICATO", 5, 5, [
            op(1, 99, *pluck(50, 34, 72, 46), vel=2, rs=3), op(1, 74, *pluck(58, 40, 60), vel=5, rs=3, hi=20),
            op(1, 94, *pluck(49, 34, 72, 46), det=3, vel=2, rs=3), op(2, 72, *pluck(60, 40, 56), vel=5, rs=3, hi=22),
            op(2, 84, *pluck(56, 42, 60, 48), det=-3, vel=3, rs=3), op(3, 76, *pluck(70, 50, 30), vel=6, rs=2, hi=20),
        ]), {CHORUS: (14, 30, 30), REVERB: (HALL, 56, 28)}),
        # voices on an open vowel
        (voice("CHOIR", 5, 3, [
            op(1, 94, *hold(51, 97, 44), det=-4), op(1, 64, *hold(44, 96, 44), hi=16),
            op(1, 92, *hold(49, 97, 44), det=4), op(2, 58, *hold(42, 96, 44), hi=20),
            op(3, 74, *hold(42, 95, 46), det=-2, hi=20), op(1, 62, *hold(42, 95, 44), hi=22),
        ], lfo=(33, 34, 9, 5, 4, 2), sync=0), {CHORUS: (20, 50, 50), REVERB: (HALL, 70, 36)}),
    ]),
    ("BRASS", [
        # the brightness comes a moment after the note and grows with the breath
        (voice("TRUMPET", 18, 5, [
            op(1, 99, (66, 50, 40, 68), (99, 94, 92, 0), vel=2),
            op(1, 81, (54, 46, 36, 64), (99, 95, 94, 0), vel=4, hi=20),
            op(1, 73, (58, 44, 36, 64), (99, 95, 93, 0), det=1, vel=4, hi=24),
            op(3, 56, (72, 60, 36, 64), (99, 86, 82, 0), vel=4, hi=20),
            op(1, 60, (66, 46, 36, 64), (99, 84, 82, 0), vel=3),
            op(1, 52, (70, 46, 36, 64), (99, 84, 80, 0), vel=3),
        ], lfo=(37, 45, 7, 0, 4, 2)), {REVERB: (HALL, 44, 18)}),
        # a section: three that are not quite together
        (voice("BRASS", 5, 6, [
            op(1, 93, *hold(64, 95, 62), det=-3, vel=2), op(1, 84, *hold(52, 93, 60), vel=4, hi=22),
            op(1, 93, *hold(61, 95, 62), det=3, vel=2), op(1, 83, *hold(50, 93, 60), det=1, vel=4, hi=22),
            op(0.5, 84, *hold(62, 94, 62), vel=2), op(1, 82, *hold(52, 92, 60), vel=4, hi=22),
        ], lfo=(34, 50, 4, 0, 4, 2)), {CHORUS: (12, 30, 28), REVERB: (HALL, 50, 20)}),
        # two saws and a filter that opens
        (voice("SYN BRASS", 5, 7, [
            op(1, 93, (78, 40, 34, 52), (99, 94, 90, 0), det=-5, vel=1), op(1, 88, (60, 40, 32, 50), (99, 88, 82, 0), vel=3, hi=18),
            op(1, 93, (76, 40, 34, 52), (99, 94, 90, 0), det=5, vel=1), op(1, 87, (58, 40, 32, 50), (99, 88, 82, 0), vel=3, hi=18),
            op(2, 80, (76, 40, 34, 52), (99, 92, 88, 0), det=2, vel=1), op(1, 86, (60, 40, 32, 50), (99, 86, 80, 0), vel=3, hi=20),
        ]), {CHORUS: (16, 50, 46), REVERB: (HALL, 48, 18)}),
        # round, from the far end of the hall
        (voice("HORN", 18, 3, [
            op(1, 99, *hold(56, 96, 56), vel=2), op(1, 74, *hold(46, 94, 54), vel=4, hi=20),
            op(1, 62, *hold(48, 93, 54), vel=4, hi=20), op(2, 44, *hold(56, 88, 54), vel=4), OFF, OFF,
        ], lfo=(32, 50, 4, 0, 4, 2)), {REVERB: (HALL, 64, 32)}),
        # a cup over the bell: thin and near
        (voice("MUTED TPT", 5, 6, [
            op(1, 84, *hold(72, 94, 68), vel=2), op(1, 80, *hold(66, 94, 64), vel=4, hi=20),
            op(4, 86, *hold(70, 92, 68), vel=3, hi=16), op(1, 78, *hold(64, 94, 64), vel=4, hi=22),
            op(6, 78, *hold(72, 90, 68), vel=4, hi=20), op(1, 76, *hold(66, 92, 64), vel=4, hi=24),
        ], lfo=(39, 40, 9, 0, 4, 2), gain=9), {REVERB: (ROOM, 50, 16)}),
    ]),
    ("WIND", [
        # nearly a plain tone; the air is a noise that is loudest as it starts
        (voice("FLUTE", 5, 7, [
            op(1, 97, (62, 44, 36, 64), (99, 95, 94, 0), vel=2, am=1),
            op(1, 58, (58, 44, 36, 60), (99, 90, 88, 0), vel=4, hi=10),
            op(2, 76, (60, 44, 36, 64), (99, 93, 91, 0), vel=3, am=1),
            op(1, 52, (60, 44, 36, 60), (99, 88, 86, 0), vel=3),
            op(2.41, 60, (76, 48, 36, 70), (99, 74, 70, 0), vel=2),
            op(7.3, 92, (99, 60, 36, 60), (99, 92, 90, 0)),
        ], lfo=(36, 42, 6, 10, 4, 2)), {REVERB: (HALL, 50, 24)}),
        # more air than tone at the front
        (voice("PAN FLUTE", 5, 7, [
            op(1, 98, *hold(66, 93, 58), vel=2), op(2, 54, *hold(60, 86, 58), vel=3, hi=10),
            op(3, 68, *hold(64, 88, 60), vel=3), op(1, 48, *hold(60, 86, 58)),
            op(1.93, 74, (90, 58, 38, 66), (99, 72, 62, 0), vel=3), op(6.7, 94, (99, 60, 36, 60), (99, 94, 90, 0)),
        ], lfo=(34, 46, 7, 6, 4, 2)), {REVERB: (HALL, 62, 32)}),
        # a closed tube: every other overtone
        (voice("CLARINET", 5, 2, [
            op(1, 98, *hold(64, 96, 66), vel=2), op(2, 74, *hold(58, 95, 64), vel=4, hi=20),
            op(3, 78, *hold(62, 94, 66), vel=3), op(2, 64, *hold(58, 94, 64), vel=4, hi=22),
            op(5, 60, *hold(62, 92, 66), vel=4, hi=14), OFF,
        ], lfo=(33, 52, 4, 0, 4, 2), gain=-3), {REVERB: (HALL, 44, 20)}),
        # two thin reeds: the middle overtones louder than the note
        (voice("OBOE", 5, 4, [
            op(1, 88, *hold(66, 96, 68), vel=2), op(1, 76, *hold(64, 95, 66), vel=3, hi=18),
            op(3, 88, *hold(66, 95, 68), vel=2, hi=12), op(1, 70, *hold(64, 94, 66), vel=3, hi=20),
            op(5, 76, *hold(68, 93, 68), vel=3, hi=18), op(1, 66, *hold(64, 92, 66), vel=3, hi=22),
        ], lfo=(37, 42, 8, 5, 4, 2), gain=5), {REVERB: (HALL, 44, 18)}),
        # a plain tone that sings: the lead
        (voice("WHISTLE", 5, 5, [
            op(1, 99, *hold(70, 98, 62), vel=1), op(1, 50, *hold(60, 92, 60), vel=4), op(2, 62, *hold(66, 95, 62), vel=2), OFF,
            op(3.1, 54, (84, 56, 36, 66), (99, 70, 60, 0), vel=2), op(5.3, 84, *hold(99, 94, 60)),
        ], lfo=(39, 36, 12, 0, 4, 2), gain=-3), {DELAY: (50, 34, 18), REVERB: (HALL, 56, 26)}),
    ]),
    ("MALLETS", [
        # wood: the bar's note, its overtone two octaves up, the mallet
        (voice("MARIMBA", 5, 3, [
            op(1, 99, (99, 42, 36, 46), (99, 72, 0, 0), vel=2, rs=4),
            op(1, 48, (99, 60, 50, 50), (99, 40, 0, 0), vel=5, rs=2),
            op(3.93, 84, (99, 62, 58, 56), (99, 46, 0, 0), vel=4, rs=4, hi=12),
            op(1, 40, (99, 60, 50, 50), (99, 40, 0, 0), vel=4),
            op(9.2, 74, (99, 76, 70, 70), (99, 20, 0, 0), vel=6, rs=3, hi=24),
            op(3.5, 68, (99, 80, 70, 70), (99, 0, 0, 0), vel=5),
        ], gain=3), {REVERB: (ROOM, 48, 16)}),
        # metal bars, the motor turning
        (voice("VIBES", 5, 2, [
            op(1, 98, *pluck(26, 18, 88, 44), vel=2, rs=2, am=2), op(4, 46, *pluck(50, 30, 66), vel=5, rs=2, hi=16),
            op(4, 78, *pluck(40, 26, 76, 46), vel=4, rs=3, hi=10, am=1), op(1, 40, *pluck(50, 30, 60), vel=4),
            op(10, 66, *pluck(66, 50, 30, 60), vel=6, rs=3, hi=20), OFF,
        ], lfo=(40, 0, 0, 34, 4, 0), sync=0), {REVERB: (HALL, 54, 24)}),
        # a tongue of steel on a box, under the thumb
        (voice("KALIMBA", 5, 4, [
            op(1, 99, *pluck(38, 26, 80, 44), vel=2, rs=3), op(1, 50, *pluck(56, 36, 60), vel=4, rs=2),
            op(5.4, 76, *pluck(58, 44, 50, 50), vel=5, rs=3, hi=16), op(1, 46, *pluck(60, 40, 50), vel=4),
            op(2.5, 70, *pluck(74, 60, 20, 60), vel=5), op(3.7, 78, *pluck(80, 70, 0), vel=4),
        ]), {REVERB: (ROOM, 56, 20)}),
        # hard wood, hard sticks: the overtone a twelfth up
        (voice("XYLOPHONE", 5, 3, [
            op(1, 98, *pluck(46, 40, 66, 50), vel=2, rs=3), op(3, 62, *pluck(66, 50, 40), vel=5, rs=3, hi=14),
            op(3, 90, *pluck(52, 44, 58, 52), vel=3, rs=3, hi=10), op(1, 48, *pluck(60, 50, 40), vel=4),
            op(6.1, 84, *pluck(70, 60, 30, 62), vel=5, rs=3, hi=18), op(2.7, 72, *pluck(78, 70, 0), vel=5),
        ], octave=1, gain=2), {REVERB: (ROOM, 44, 14)}),
        # a dented oil drum: the note wobbles in after the stroke
        (voice("STEEL DRUM", 5, 5, [
            op(1, 97, *pluck(36, 28, 82, 48), vel=2, rs=3), op(2, 72, (80, 48, 30, 50), (99, 74, 0, 0), vel=5, rs=2, hi=18),
            op(2, 88, *pluck(38, 30, 80, 48), det=4, vel=3, rs=3), op(1, 68, (74, 48, 30, 50), (99, 72, 0, 0), vel=4, rs=2, hi=18),
            op(3, 78, *pluck(46, 36, 70, 50), det=-4, vel=4, rs=3), op(1.41, 70, *pluck(62, 44, 50), vel=5, rs=2, hi=20),
        ]), {CHORUS: (22, 24, 24), REVERB: (ROOM, 56, 20)}),
    ]),
    ("BELLS", [
        # cast metal: overtones that do not line up, the high ones gone first, the hum staying
        (voice("BELLS", 5, 1, [
            op(1, 92, (96, 30, 20, 30), (99, 84, 0, 0), vel=2, rs=2),
            op(3.5, 72, (98, 32, 22, 32), (99, 74, 0, 0), vel=4, rs=2, hi=20),
            op(2, 84, (98, 36, 24, 32), (99, 78, 0, 0), det=2, vel=3, rs=2),
            op(2.82, 66, (98, 40, 26, 34), (99, 66, 0, 0), vel=4, rs=2, hi=20),
            op(0.5, 82, (90, 26, 16, 30), (99, 88, 0, 0), vel=1, rs=1),
            op(5.4, 50, (99, 50, 30, 40), (99, 50, 0, 0), vel=5, rs=2),
        ]), {CHORUS: (6, 24, 24), REVERB: (HALL, 72, 34)}),
        # a comb of steel teeth, high up
        (voice("MUSIC BOX", 5, 2, [
            op(1, 97, *pluck(34, 22, 82, 34), vel=2, rs=2), op(4, 52, *pluck(52, 32, 62), vel=4, rs=2, hi=16),
            op(4, 82, *pluck(42, 28, 74, 36), det=2, vel=3, rs=3, hi=10), OFF,
            op(9.3, 74, *pluck(60, 44, 46, 44), vel=5, rs=3, hi=18), op(3, 60, *pluck(74, 60, 20), vel=5),
        ], octave=1), {REVERB: (HALL, 50, 22)}),
        # glasses bowed at the rim
        (voice("GLASS", 5, 2, [
            op(1, 95, (50, 30, 24, 32), (99, 94, 88, 0), det=-2), op(2.5, 56, (44, 32, 24, 32), (96, 88, 78, 0), hi=18),
            op(2, 84, (46, 30, 24, 32), (99, 92, 84, 0), det=3), op(3.5, 54, (42, 32, 24, 32), (94, 86, 74, 0), hi=20),
            op(4, 72, (42, 30, 24, 34), (99, 90, 78, 0), det=-3, hi=10), OFF,
        ], lfo=(30, 24, 5, 12, 4, 1), sync=0), {CHORUS: (8, 44, 44), REVERB: (HALL, 78, 42)}),
        # hit in the middle: the roar comes after the stroke
        (voice("GONG", 5, 6, [
            op(0.5, 94, (92, 24, 14, 26), (99, 90, 0, 0), vel=2), op(1.41, 82, (58, 28, 16, 26), (99, 82, 0, 0), vel=4, hi=14),
            op(0.5, 90, (80, 24, 14, 26), (99, 90, 0, 0), det=5, vel=2), op(2.73, 78, (50, 28, 16, 26), (99, 80, 0, 0), vel=5, hi=16),
            op(1.18, 84, (70, 28, 16, 26), (99, 86, 0, 0), det=-4, vel=3), op(3.37, 74, (54, 32, 18, 28), (99, 74, 0, 0), vel=5, hi=18),
        ], octave=-1, gain=-2), {REVERB: (HALL, 80, 36)}),
        # small steel plates over wooden boxes, struck by felt
        (voice("CELESTA", 5, 1, [
            op(1, 98, *pluck(36, 24, 82, 40), vel=2, rs=2), op(3, 50, *pluck(56, 34, 56), vel=4, rs=2, hi=14),
            op(4, 80, *pluck(46, 32, 70, 42), vel=3, rs=3, hi=10), op(1, 44, *pluck(56, 36, 56), vel=4),
            op(2, 70, *pluck(44, 30, 72, 42), det=2, vel=3, rs=2), OFF,
        ], octave=1), {REVERB: (HALL, 54, 24)}),
    ]),
    ("LEAD", [
        # two saws against each other
        (voice("SAW LEAD", 5, 7, [
            op(1, 92, *hold(90, 95, 66), det=-4, vel=1), op(1, 86, *hold(88, 92, 66), vel=3, hi=18),
            op(1, 92, *hold(90, 95, 66), det=4, vel=1), op(1, 85, *hold(86, 92, 66), vel=3, hi=18),
            op(0.5, 82, *hold(90, 94, 66), vel=1), op(0.5, 86, *hold(88, 92, 66), vel=2, hi=20),
        ], lfo=(38, 40, 7, 0, 4, 2)), {DELAY: (46, 30, 20), REVERB: (HALL, 44, 14)}),
        # hollow: every other overtone
        (voice("SQUARE", 5, 2, [
            op(1, 93, *hold(94, 96, 68), vel=1), op(2, 82, *hold(92, 95, 68), vel=3, hi=16),
            op(1, 86, *hold(94, 96, 68), det=3, vel=1), op(2, 78, *hold(90, 94, 68), vel=3, hi=16),
            op(3, 66, *hold(94, 94, 68), vel=2, hi=10), OFF,
        ], lfo=(38, 44, 8, 0, 4, 2)), {DELAY: (42, 28, 18), REVERB: (ROOM, 44, 12)}),
        # nearly a sine, it slides and sings
        (voice("SOFT LEAD", 5, 1, [
            op(1, 99, *hold(76, 97, 58), vel=1), op(1, 64, *hold(66, 94, 58), vel=4, hi=12),
            op(2, 70, *hold(72, 94, 58), vel=2), op(1, 46, *hold(66, 92, 58), vel=3),
            op(0.5, 66, *hold(76, 95, 58)), OFF,
        ], lfo=(36, 34, 12, 0, 4, 2)), {CHORUS: (12, 30, 28), DELAY: (50, 36, 22), REVERB: (HALL, 54, 20)}),
        # one wave torn by another that falls through it
        (voice("SYNC LEAD", 5, 5, [
            op(1, 94, *hold(92, 95, 68), vel=1), op(3.5, 88, (94, 34, 26, 66), (99, 84, 70, 0), vel=3, hi=24),
            op(1, 88, *hold(92, 95, 68), det=4, vel=1), op(2.5, 84, (94, 30, 24, 66), (99, 82, 68, 0), vel=3, hi=24),
            op(0.5, 78, *hold(92, 94, 68)), op(1, 76, *hold(92, 90, 68), vel=2, hi=18),
        ], lfo=(40, 40, 8, 0, 4, 2), gain=0), {DIST: (14, 66, 34), DELAY: (44, 28, 18), REVERB: (ROOM, 40, 12)}),
        # a fifth above goes along
        (voice("FIFTH LEAD", 5, 6, [
            op(1, 93, *hold(90, 95, 66), vel=1), op(1, 82, *hold(88, 92, 66), vel=3, hi=18),
            op(1.5, 84, *hold(88, 95, 66), det=2, vel=1), op(1.5, 78, *hold(86, 92, 66), vel=3, hi=20),
            op(0.5, 82, *hold(90, 94, 66)), op(0.5, 80, *hold(88, 92, 66), vel=2, hi=20),
        ], lfo=(38, 44, 6, 0, 4, 2)), {CHORUS: (14, 36, 34), DELAY: (46, 28, 18), REVERB: (HALL, 44, 14)}),
    ]),
    ("PAD", [
        # bells far inside a soft chord
        (voice("GLASS PAD", 5, 2, [
            op(1, 90, (44, 30, 26, 32), (99, 97, 94, 0), det=-5), op(1, 60, (36, 30, 26, 32), (92, 96, 90, 0), hi=18),
            op(1, 90, (42, 30, 26, 32), (99, 97, 94, 0), det=5), op(7, 56, (50, 28, 24, 32), (99, 80, 66, 0), vel=3, hi=24),
            op(4, 70, (46, 28, 24, 32), (99, 90, 82, 0), det=3, hi=14), op(3, 50, (40, 28, 24, 32), (96, 84, 70, 0), hi=22),
        ], lfo=(24, 30, 5, 0, 4, 1), sync=0), {CHORUS: (10, 56, 54), REVERB: (HALL, 78, 38)}),
        # it opens slowly, and closes again
        (voice("SWEEP PAD", 5, 7, [
            op(1, 90, (46, 36, 30, 34), (99, 97, 95, 0), det=-6), op(1, 86, (24, 18, 18, 34), (99, 70, 60, 0), hi=20),
            op(1, 90, (44, 36, 30, 34), (99, 97, 95, 0), det=6), op(1, 85, (22, 18, 18, 34), (99, 72, 60, 0), det=2, hi=20),
            op(0.5, 82, (46, 36, 30, 34), (99, 97, 95, 0)), op(1, 84, (20, 18, 18, 34), (99, 70, 58, 0), hi=20),
        ], lfo=(18, 20, 4, 0, 4, 1), sync=0, gain=4), {PHASER: (8, 56, 40), REVERB: (HALL, 72, 32)}),
        # low and round, little light
        (voice("DARK PAD", 5, 3, [
            op(0.5, 92, (44, 36, 30, 32), (99, 97, 95, 0), det=-4), op(0.5, 74, (30, 30, 26, 32), (96, 92, 88, 0), hi=22),
            op(1, 90, (42, 36, 30, 32), (99, 97, 95, 0), det=4), op(0.5, 70, (28, 30, 26, 32), (94, 92, 86, 0), hi=22),
            op(1.5, 74, (36, 34, 28, 32), (96, 95, 92, 0), det=-2), OFF,
        ], lfo=(16, 20, 5, 6, 4, 1), sync=0), {CHORUS: (8, 60, 50), REVERB: (HALL, 80, 40)}),
        # breath with a chord in it
        (voice("AIR PAD", 5, 7, [
            op(1, 91, (44, 36, 30, 34), (99, 96, 94, 0), det=-3), op(1, 52, (36, 34, 28, 34), (92, 96, 90, 0)),
            op(2, 82, (40, 36, 30, 34), (99, 96, 93, 0), det=3), op(1, 46, (36, 34, 28, 34), (92, 96, 90, 0)),
            op(2.02, 76, (38, 34, 28, 34), (99, 94, 90, 0)), op(7.1, 90, (60, 40, 36, 40), (99, 96, 94, 0)),
        ], lfo=(26, 30, 6, 8, 4, 1), sync=0), {CHORUS: (12, 46, 44), REVERB: (HALL, 80, 40)}),
        # octaves upwards, trembling
        (voice("SHIMMER", 32, 0, [
            op(1, 88, (44, 34, 28, 30), (99, 96, 94, 0), det=-4), op(1, 86, (42, 34, 28, 30), (99, 96, 94, 0), det=4),
            op(2, 82, (36, 34, 28, 30), (99, 96, 92, 0), det=-3, am=1), op(4, 76, (30, 32, 26, 30), (99, 94, 90, 0), det=3, am=2),
            op(6, 66, (28, 32, 26, 30), (99, 92, 86, 0), am=2, hi=10), op(8, 62, (26, 32, 26, 30), (99, 92, 84, 0), det=2, am=2, hi=14),
        ], lfo=(44, 20, 5, 30, 4, 1), sync=0), {CHORUS: (14, 50, 46), REVERB: (HALL, 84, 46)}),
    ]),
    ("PLUCK", [
        # a filter that snaps shut
        (voice("SYN PLUCK", 5, 6, [
            op(1, 95, *pluck(38, 28, 78, 52), det=-3, vel=2, rs=2), op(1, 84, *pluck(48, 34, 66, 52), vel=4, rs=2, hi=18),
            op(1, 94, *pluck(37, 28, 78, 52), det=4, vel=2, rs=2), op(2, 80, *pluck(50, 34, 62, 52), vel=4, rs=2, hi=20),
            op(0.5, 80, *pluck(38, 28, 76, 52), vel=2, rs=2), op(1, 78, *pluck(52, 36, 56, 52), vel=4, rs=2, hi=18),
        ]), {CHORUS: (14, 36, 34), DELAY: (46, 34, 24), REVERB: (HALL, 44, 16)}),
        # a drop of it, round
        (voice("SOFT PLUCK", 5, 1, [
            op(1, 99, *pluck(40, 28, 76, 46), vel=2, rs=2), op(1, 62, *pluck(54, 36, 56), vel=5, rs=2, hi=14),
            op(2, 78, *pluck(46, 32, 66, 46), det=2, vel=3, rs=2), op(1, 48, *pluck(56, 36, 50), vel=4),
            op(3, 60, *pluck(56, 40, 46, 48), vel=4, rs=2), OFF,
        ]), {DELAY: (50, 38, 28), REVERB: (HALL, 56, 24)}),
        # glass and wire
        (voice("BRIGHT PLK", 5, 5, [
            op(1, 94, *pluck(38, 24, 78, 48), vel=2, rs=2), op(5, 76, *pluck(48, 28, 70), vel=5, rs=3, hi=26),
            op(2, 90, *pluck(42, 28, 74, 48), det=3, vel=2, rs=2), op(3, 76, *pluck(50, 30, 68), vel=5, rs=3, hi=26),
            op(4, 78, *pluck(48, 34, 64, 48), det=-2, vel=3, rs=3), op(1, 74, *pluck(56, 36, 56), vel=5, rs=2, hi=18),
        ]), {DELAY: (44, 34, 22), REVERB: (HALL, 52, 20)}),
        # each note turns up as it goes
        (voice("BUBBLE", 5, 2, [
            op(1, 99, *pluck(44, 34, 70, 50), vel=2, rs=2), op(1, 66, *pluck(60, 44, 40), vel=4, hi=12),
            op(2, 72, *pluck(54, 40, 56, 50), vel=3, rs=2), OFF, OFF, OFF,
        ], bend=((90, 70, 60, 99), (34, 54, 50, 50)), gain=0), {DELAY: (40, 36, 26), REVERB: (ROOM, 56, 22)}),
        # gated: full, then nothing
        (voice("TRANCE", 5, 7, [
            op(1, 92, (99, 60, 44, 66), (99, 94, 0, 0), det=-6, vel=1), op(1, 87, (99, 50, 40, 60), (99, 84, 40, 0), vel=3, hi=18),
            op(1, 92, (99, 60, 44, 66), (99, 94, 0, 0), det=6, vel=1), op(1, 86, (99, 50, 40, 60), (99, 84, 40, 0), vel=3, hi=18),
            op(2, 82, (99, 60, 46, 66), (99, 92, 0, 0), det=3, vel=1), op(1, 84, (99, 50, 40, 60), (99, 82, 40, 0), vel=3, hi=20),
        ], gain=5), {CHORUS: (16, 46, 42), DELAY: (46, 36, 24), REVERB: (HALL, 50, 18)}),
    ]),
    ("DRUMS", [
        # a falling sine with a click on it
        (voice("KICK", 5, 4, [
            op(0.5, 99, *pluck(48, 42, 70, 50), vel=2), op(0.5, 70, *pluck(70, 60, 20), vel=4),
            op(1, 78, *pluck(62, 50, 40, 60), vel=3), op(1, 70, *pluck(74, 60, 0), vel=4),
            op(3, 80, *pluck(82, 70, 0, 80), vel=4), op(5.3, 86, *pluck(84, 70, 0), vel=4),
        ], octave=-1, gain=3, bend=((99, 70, 60, 0), (60, 50, 50, 89))), {}),
        # a skin and its wires
        (voice("SNARE", 5, 7, [
            op(1, 93, *pluck(58, 50, 50, 56), vel=2), op(1.6, 76, *pluck(64, 54, 40), vel=4),
            op(1.5, 84, *pluck(62, 52, 46, 56), vel=2), op(2.3, 80, *pluck(64, 54, 40), vel=4),
            op(3.7, 95, *pluck(52, 46, 62, 54), vel=3), op(7.9, 99, *pluck(40, 36, 92, 50), vel=1),
        ], bend=((99, 80, 70, 0), (54, 50, 50, 72)), gain=6), {REVERB: (ROOM, 34, 12)}),
        # tuned, tumbling down
        (voice("TOM", 5, 5, [
            op(0.5, 99, *pluck(42, 36, 76, 46), vel=2), op(0.8, 72, *pluck(60, 46, 46), vel=5),
            op(0.75, 84, *pluck(50, 42, 60, 48), vel=3), op(1, 62, *pluck(60, 46, 40), vel=4),
            op(2.3, 78, *pluck(72, 60, 0, 60), vel=4), op(3.1, 88, *pluck(70, 60, 0), vel=4),
        ], gain=2, bend=((80, 60, 50, 0), (55, 50, 50, 74))), {REVERB: (ROOM, 48, 18)}),
        # thin metal, shut at once
        (voice("HI-HAT", 5, 7, [
            op(5.9, 88, *pluck(62, 56, 44, 62), vel=3), op(8.3, 92, *pluck(56, 50, 70), vel=3),
            op(8.7, 86, *pluck(64, 58, 40, 62), vel=3), op(11.2, 92, *pluck(56, 50, 70), vel=3),
            op(7.3, 88, *pluck(60, 56, 46, 62), vel=3), op(13.9, 99, *pluck(50, 46, 84), vel=1),
        ], gain=11), {}),
        # two plates of one bell
        (voice("COWBELL", 5, 4, [
            op(1, 92, *pluck(54, 40, 62, 56), vel=2), op(2, 74, *pluck(60, 44, 56), vel=4, hi=14),
            op(1.48, 92, *pluck(52, 40, 62, 56), vel=2), op(1.48, 78, *pluck(60, 44, 56), vel=4, hi=14),
            op(3.4, 78, *pluck(66, 52, 30, 60), vel=4), op(2, 70, *pluck(66, 50, 30), vel=4),
        ], octave=1, gain=6), {REVERB: (ROOM, 30, 10)}),
    ]),
    ("STABS", [
        # the organ of every house record: the click, the octave and the fifth
        (voice("HOUSE ORG", 5, 2, [
            op(1, 95, (99, 46, 34, 68), (99, 92, 84, 0), vel=1), op(1, 70, (99, 56, 40, 66), (99, 76, 60, 0), vel=4, hi=14),
            op(2, 86, (99, 50, 36, 68), (99, 88, 76, 0), vel=1), op(2, 66, (99, 60, 40, 66), (99, 70, 50, 0), vel=4, hi=16),
            op(3, 80, (99, 54, 38, 68), (99, 84, 66, 0), vel=2), op(1, 62, (99, 70, 40, 66), (99, 50, 0, 0), vel=5),
        ], gain=2), {REVERB: (ROOM, 40, 14)}),
        # a minor chord under one finger
        (voice("MINOR STAB", 32, 4, [
            op(1, 88, *pluck(40, 32, 80, 58), vel=2), op(1.2, 85, *pluck(40, 32, 79, 58), vel=2), op(1.5, 86, *pluck(40, 32, 79, 58), vel=2),
            op(2, 80, *pluck(44, 36, 74, 58), det=3, vel=3), op(2.4, 74, *pluck(46, 36, 72, 58), vel=3), op(3, 78, *pluck(46, 38, 72, 58), vel=3),
        ]), {CHORUS: (16, 40, 36), DELAY: (46, 40, 28), REVERB: (HALL, 50, 18)}),
        # the same in major
        (voice("MAJOR STAB", 32, 4, [
            op(1, 88, *pluck(40, 32, 80, 58), vel=2), op(1.26, 85, *pluck(40, 32, 79, 58), vel=2), op(1.5, 86, *pluck(40, 32, 79, 58), vel=2),
            op(2, 80, *pluck(44, 36, 74, 58), det=3, vel=3), op(2.52, 74, *pluck(46, 36, 72, 58), vel=3), op(3, 78, *pluck(46, 38, 72, 58), vel=3),
        ]), {CHORUS: (16, 40, 36), DELAY: (46, 40, 28), REVERB: (HALL, 50, 18)}),
        # the warehouse: a whole orchestra hit at once, rough
        (voice("RAVE", 5, 7, [
            op(1, 92, (99, 48, 38, 62), (99, 93, 86, 0), det=-7, vel=1), op(1, 88, (99, 44, 36, 60), (99, 86, 76, 0), vel=3, hi=18),
            op(1.5, 89, (99, 48, 38, 62), (99, 92, 84, 0), det=7, vel=1), op(1.5, 86, (99, 44, 36, 60), (99, 86, 74, 0), vel=3, hi=20),
            op(2, 86, (99, 50, 38, 62), (99, 90, 82, 0), vel=1), op(2, 84, (99, 46, 36, 60), (99, 84, 74, 0), vel=3, hi=22),
        ]), {DIST: (12, 70, 32), REVERB: (HALL, 46, 18)}),
        # wood, hollow, dry: the bass of a garage record, up here
        (voice("ORGAN BASS", 5, 3, [
            op(0.5, 97, (99, 42, 32, 68), (99, 92, 86, 0), vel=1), op(1, 72, (99, 56, 40, 66), (99, 72, 50, 0), vel=4, hi=12),
            op(1, 86, (99, 48, 34, 68), (99, 88, 76, 0), vel=2), op(2, 64, (99, 60, 40, 66), (99, 64, 40, 0), vel=4, hi=14),
            op(1.5, 72, (99, 60, 44, 68), (99, 76, 40, 0), vel=3), OFF,
        ], octave=-1, gain=2), {}),
    ]),
    ("WORLD", [
        # the string buzzes on its bridge, others hum along
        (voice("SITAR", 5, 7, [
            op(1, 94, *pluck(30, 20, 84, 46), vel=2, rs=3), op(5, 72, *pluck(28, 20, 84, 48), vel=4, rs=3, hi=26),
            op(1, 90, *pluck(28, 18, 84, 44), det=5, vel=2, rs=3), op(7, 72, *pluck(34, 22, 78, 48), vel=4, rs=3, hi=28),
            op(3, 76, *pluck(36, 24, 76, 44), det=-4, vel=3, rs=3), op(1, 82, *pluck(40, 26, 72, 48), vel=4, rs=2, hi=20),
        ], bend=((72, 50, 50, 99), (53, 50, 50, 50))), {REVERB: (HALL, 54, 22)}),
        # a skin for a belly: loud and short
        (voice("BANJO", 5, 6, [
            op(1, 95, *pluck(46, 32, 72, 56), vel=2, rs=3), op(3, 82, *pluck(48, 32, 72), vel=4, rs=3, hi=24),
            op(2, 88, *pluck(48, 34, 70, 56), det=2, vel=2, rs=3), op(5, 76, *pluck(52, 34, 66), vel=5, rs=3, hi=28),
            op(1, 84, *pluck(46, 34, 68, 56), det=-2, vel=3, rs=3), op(4, 78, *pluck(60, 40, 50), vel=5, rs=2, hi=24),
        ]), {REVERB: (ROOM, 40, 12)}),
        # three strings, struck with a wide plectrum: the skin sounds too
        (voice("SHAMISEN", 5, 6, [
            op(1, 97, *pluck(48, 34, 66, 54), vel=2, rs=3), op(2, 82, *pluck(50, 34, 70), vel=5, rs=3, hi=22),
            op(1, 88, *pluck(46, 32, 68, 54), det=2, vel=2, rs=3), op(6, 74, *pluck(56, 38, 58), vel=5, rs=3, hi=28),
            op(0.7, 82, *pluck(72, 58, 10, 60), vel=4), op(3.3, 86, *pluck(76, 60, 0), vel=5),
        ]), {REVERB: (HALL, 42, 16)}),
        # a hundred strings under two light hammers
        (voice("SANTUR", 5, 4, [
            op(1, 93, *pluck(34, 22, 80, 36), det=-5, vel=2, rs=3), op(4, 70, *pluck(46, 26, 72), vel=5, rs=3, hi=22),
            op(1, 93, *pluck(33, 22, 80, 36), det=5, vel=2, rs=3), op(6, 66, *pluck(48, 28, 68), vel=5, rs=3, hi=24),
            op(2, 86, *pluck(38, 26, 76, 38), det=3, vel=3, rs=3), op(5, 74, *pluck(60, 40, 50), vel=5, rs=2, hi=22),
        ]), {REVERB: (HALL, 64, 28)}),
        # a short neck, gut strings, a quill
        (voice("OUD", 5, 4, [
            op(1, 99, *pluck(40, 26, 78, 50), vel=2, rs=3), op(2, 74, *pluck(48, 28, 72), vel=5, rs=3, hi=20),
            op(1, 92, *pluck(40, 26, 77, 50), det=-3, vel=2, rs=3), op(3, 70, *pluck(50, 30, 68), vel=5, rs=3, hi=22),
            op(0.5, 72, *pluck(54, 40, 50, 54), vel=3, rs=2), op(3, 80, *pluck(72, 56, 10), vel=5),
        ], octave=-1), {REVERB: (ROOM, 56, 20)}),
    ]),
    ("REEDS", [
        # rough at the front, warm behind it
        (voice("SAX", 5, 6, [
            op(1, 94, *hold(68, 95, 64), vel=2), op(1, 82, *hold(62, 94, 62), vel=4, hi=20),
            op(2, 84, *hold(66, 93, 64), vel=3), op(1, 80, *hold(60, 93, 62), vel=4, hi=22),
            op(4, 72, *hold(68, 90, 64), vel=4, hi=14), op(1, 82, *hold(64, 92, 62), vel=4, hi=24),
        ], lfo=(36, 44, 9, 6, 4, 2), bend=((76, 60, 50, 99), (47, 50, 50, 50))), {REVERB: (HALL, 44, 18)}),
        # late at night, close to the microphone
        (voice("SOFT SAX", 5, 7, [
            op(1, 97, *hold(60, 95, 58), vel=2), op(1, 74, *hold(54, 94, 56), vel=5, hi=20),
            op(2, 76, *hold(58, 92, 58), vel=3), op(1, 72, *hold(52, 92, 56), vel=5, hi=22),
            op(3, 62, *hold(60, 88, 58), vel=3), op(6.3, 82, *hold(84, 90, 60), vel=1),
        ], lfo=(34, 40, 10, 8, 4, 2)), {CHORUS: (10, 24, 20), REVERB: (HALL, 58, 26)}),
        # two reeds a note, a little apart
        (voice("ACCORDION", 5, 5, [
            op(1, 91, *hold(70, 97, 68), det=-6, vel=1), op(2, 78, *hold(70, 96, 68), vel=2, hi=20),
            op(1, 91, *hold(68, 97, 68), det=6, vel=1), op(1, 80, *hold(70, 96, 68), vel=2, hi=20),
            op(2, 82, *hold(68, 97, 68), det=2, vel=1), op(2, 78, *hold(70, 96, 68), vel=2, hi=24),
        ], lfo=(30, 20, 3, 6, 4, 1), sync=0), {REVERB: (ROOM, 50, 14)}),
        # drawn and blown in two hands
        (voice("HARMONICA", 5, 5, [
            op(1, 90, *hold(66, 96, 66), vel=2), op(3, 74, *hold(64, 95, 66), vel=3, hi=24),
            op(2, 88, *hold(66, 96, 66), det=2, vel=2), op(1, 76, *hold(64, 94, 66), vel=3, hi=20),
            op(4, 76, *hold(68, 94, 66), vel=3, hi=16), op(2, 72, *hold(66, 92, 66), vel=3, hi=24),
        ], lfo=(42, 24, 6, 22, 4, 2), sync=0, gain=3, bend=((70, 60, 50, 99), (48, 50, 50, 50))), {REVERB: (ROOM, 54, 18)}),
        # low wood, a double reed
        (voice("BASSOON", 5, 4, [
            op(1, 92, *hold(68, 95, 66), vel=2), op(1, 78, *hold(64, 94, 64), vel=4, hi=20),
            op(3, 84, *hold(66, 93, 66), vel=3, hi=12), op(1, 68, *hold(64, 92, 64), vel=4, hi=22),
            op(2, 80, *hold(66, 94, 66), vel=3), op(2, 64, *hold(64, 92, 64), vel=4, hi=24),
        ], octave=-1, lfo=(34, 48, 5, 0, 4, 2), gain=2), {REVERB: (HALL, 44, 18)}),
    ]),
    ("VOICE", [
        # an open mouth: the overtones near 800 Hz stand out
        (voice("AAH", 5, 3, [
            op(1, 92, *hold(58, 96, 52), det=-2), op(1, 70, *hold(54, 95, 52), hi=18),
            op(3, 82, *hold(56, 95, 52), det=2, hi=24), op(1, 58, *hold(54, 94, 52), hi=20),
            op(4, 74, *hold(56, 94, 52), det=-2, hi=28), op(1, 56, *hold(54, 94, 52), hi=22),
        ], lfo=(35, 34, 11, 5, 4, 2), gain=3), {CHORUS: (16, 40, 40), REVERB: (HALL, 64, 30)}),
        # rounded lips
        (voice("OOH", 5, 1, [
            op(1, 98, *hold(54, 97, 50), det=-2), op(1, 54, *hold(50, 95, 50), hi=14),
            op(2, 74, *hold(52, 95, 50), det=2, hi=18), op(1, 42, *hold(50, 94, 50), hi=16),
            op(1, 80, *hold(50, 96, 50), det=5), OFF,
        ], lfo=(34, 34, 12, 5, 4, 2)), {CHORUS: (16, 36, 36), REVERB: (HALL, 68, 32)}),
        # the mouth opens with every note
        (voice("WOW", 5, 5, [
            op(1, 93, *hold(76, 95, 58), vel=1), op(1, 86, (46, 34, 30, 56), (99, 74, 66, 0), vel=3, hi=18),
            op(2, 86, *hold(72, 94, 58), vel=1), op(1, 82, (42, 32, 30, 56), (99, 70, 62, 0), vel=3, hi=20),
            op(4, 76, (48, 34, 30, 56), (99, 80, 70, 0), hi=16), op(1, 70, (44, 34, 30, 56), (99, 70, 60, 0), hi=20),
        ], lfo=(36, 44, 7, 0, 4, 2)), {REVERB: (HALL, 46, 18)}),
        # a machine that has learned to
        (voice("ROBOT", 5, 7, [
            op(1, 91, *hold(92, 96, 68), vel=1), op(0.5, 86, *hold(92, 95, 68), vel=3, hi=18),
            op(3, 86, *hold(90, 95, 68), vel=1, hi=14), op(0.5, 78, *hold(90, 95, 68), vel=3, hi=20),
            op(5, 78, *hold(90, 94, 68), vel=1, hi=20), op(0.5, 80, *hold(90, 94, 68), vel=2, hi=22),
        ], lfo=(60, 0, 0, 0, 4, 0), gain=6), {PHASER: (34, 60, 50), REVERB: (ROOM, 40, 12)}),
        # nearly only breath
        (voice("WHISPER", 5, 7, [
            op(1, 92, *hold(54, 95, 50)), op(1, 52, *hold(50, 94, 50), hi=14),
            op(3, 74, *hold(52, 94, 50), hi=18), op(1, 44, *hold(50, 94, 50), hi=14),
            op(3.1, 82, *hold(56, 94, 52), hi=14), op(8.9, 93, *hold(84, 96, 56)),
        ], lfo=(32, 34, 8, 8, 4, 2), gain=2), {CHORUS: (14, 40, 38), REVERB: (HALL, 74, 38)}),
    ]),
    ("LO-FI", [
        # an old tape of a piano: it wavers
        (voice("TAPE KEYS", 5, 3, [
            op(1, 97, *pluck(32, 18, 84, 48), vel=2, rs=2), op(1, 66, *pluck(42, 22, 76), vel=4, rs=2, hi=20),
            op(1, 92, *pluck(31, 17, 84, 48), det=6, vel=2, rs=2), op(2, 56, *pluck(44, 24, 72), vel=4, rs=2, hi=22),
            op(0.5, 70, *pluck(44, 30, 66, 50), vel=2), op(3, 60, *pluck(64, 50, 20), vel=4),
        ], lfo=(26, 0, 22, 6, 4, 2), sync=0), {FILTER: (0, 66, 12), CHORUS: (22, 50, 44), REVERB: (ROOM, 48, 16)}),
        # little rods, a little wrong
        (voice("TOY PIANO", 5, 3, [
            op(1, 93, *pluck(40, 30, 72, 44), vel=2, rs=3), op(3, 62, *pluck(54, 36, 56), vel=4, rs=2, hi=18),
            op(2.8, 86, *pluck(46, 34, 64, 46), vel=3, rs=3, hi=10), op(1, 56, *pluck(56, 38, 50), vel=4),
            op(5.4, 78, *pluck(56, 44, 40, 50), vel=4, rs=3, hi=16), op(3.7, 70, *pluck(74, 60, 0), vel=5),
        ], octave=1, gain=6), {REVERB: (ROOM, 40, 14)}),
        # a square, and nothing else
        (voice("8-BIT", 5, 0, [
            op(1, 93, *hold(99, 96, 84)), op(2, 74, *hold(99, 99, 84), hi=12), op(1, 86, *hold(99, 96, 84)), op(4, 64, *hold(99, 99, 84), hi=16), OFF, OFF,
        ], lfo=(40, 46, 8, 0, 4, 2)), {}),
        # a coin, a heart, a level more: it jumps up as it starts
        (voice("GAME", 5, 0, [
            op(1, 94, (99, 48, 40, 70), (99, 94, 0, 0)), op(2, 84, (99, 50, 40, 70), (99, 90, 60, 0), hi=12), op(2, 82, (99, 50, 42, 70), (99, 92, 0, 0)),
            op(2, 72, (99, 50, 40, 70), (99, 88, 60, 0), hi=14), OFF, OFF,
        ], bend=((99, 16, 99, 99), (37, 38, 50, 50)), gain=5), {DELAY: (30, 30, 20)}),
        # through a small loudspeaker
        (voice("RADIO", 5, 5, [
            op(2, 90, *pluck(34, 20, 84, 54), vel=2, rs=2), op(1, 78, *pluck(40, 22, 80), vel=4, rs=2, hi=18),
            op(3, 84, *pluck(36, 22, 80, 54), det=3, vel=2, rs=2, hi=10), op(1, 74, *pluck(42, 24, 78), vel=4, rs=2, hi=20),
            op(1, 80, *pluck(34, 20, 82, 54), vel=2, rs=2), op(3, 70, *pluck(46, 26, 72), vel=4, rs=2, hi=24),
        ], lfo=(34, 0, 8, 10, 4, 2), sync=0, gain=6), {DIST: (16, 44, 34), REVERB: (ROOM, 30, 10)}),
    ]),
    ("SPACE", [
        # it rises for as long as the key is down
        (voice("RISER", 5, 7, [
            op(1, 90, *hold(50, 97, 52), det=-6), op(1, 86, (18, 30, 30, 50), (99, 96, 94, 0), hi=18),
            op(1, 90, *hold(50, 97, 52), det=6), op(2, 82, (16, 30, 30, 50), (99, 96, 94, 0), hi=20),
            op(2, 84, *hold(40, 96, 52)), op(1, 84, (16, 30, 30, 50), (99, 96, 94, 0), hi=20),
        ], bend=((99, 14, 14, 40), (20, 74, 80, 50)), gain=5), {PHASER: (20, 70, 50), REVERB: (HALL, 72, 32)}),
        # and it falls
        (voice("LASER", 5, 5, [
            op(1, 96, *pluck(36, 32, 76, 50), vel=2), op(1, 80, *pluck(42, 34, 66), vel=3, hi=14),
            op(2, 84, *pluck(38, 34, 70, 50), vel=2), op(1, 70, *pluck(44, 36, 60), vel=3, hi=16),
            op(1, 80, *pluck(36, 32, 72, 50), det=5), OFF,
        ], bend=((92, 70, 50, 0), (40, 20, 14, 95))), {DELAY: (38, 46, 34), REVERB: (HALL, 60, 26)}),
        # somebody is calling from far away
        (voice("SIGNAL", 5, 1, [
            op(4, 88, *pluck(44, 34, 70, 44), vel=2), op(1.41, 64, *pluck(46, 34, 66), vel=3),
            op(6, 82, *pluck(48, 36, 64, 44), det=4, vel=2, hi=10), op(2.1, 60, *pluck(50, 36, 60), vel=3),
            op(1, 78, *pluck(40, 30, 72, 44), vel=2), OFF,
        ], octave=0, gain=8), {DELAY: (62, 62, 48), REVERB: (HALL, 80, 40)}),
        # weather
        (voice("WIND", 5, 7, [
            op(1, 80, (34, 34, 30, 36), (99, 97, 95, 0), am=1), op(5.3, 88, (34, 30, 28, 36), (96, 95, 94, 0)),
            op(1.5, 78, (30, 34, 30, 36), (99, 97, 95, 0), am=2), op(7.7, 88, (34, 30, 28, 36), (96, 95, 94, 0)),
            op(2.1, 90, (32, 34, 30, 36), (99, 97, 95, 0), am=2), op(11.3, 99, (60, 40, 36, 40), (99, 99, 99, 0)),
        ], lfo=(10, 0, 10, 40, 4, 2), sync=0, gain=14), {FILTER: (0, 60, 40), REVERB: (HALL, 82, 44)}),
        # the engines, idling
        (voice("DRONE", 5, 6, [
            op(0.5, 92, (46, 34, 30, 36), (99, 97, 95, 0), det=-7), op(0.5, 82, (26, 30, 26, 36), (94, 97, 92, 0), hi=20, am=1),
            op(0.5, 92, (44, 34, 30, 36), (99, 97, 95, 0), det=7), op(1, 76, (24, 30, 26, 36), (92, 97, 90, 0), hi=20, am=2),
            op(0.75, 84, (40, 34, 30, 36), (99, 97, 94, 0), det=2), op(0.5, 78, (22, 30, 26, 36), (92, 97, 90, 0), hi=20, am=2),
        ], lfo=(12, 0, 5, 40, 4, 1), sync=0, octave=-1), {PHASER: (6, 70, 44), REVERB: (HALL, 80, 36)}),
    ]),
]
VERSIONS = 5

# The kits up to 1.5.1 (KITS): every version rewires all seven voices. The first is the standalone FM KIT.
# Name, algorithm, pitch offset, decay/release rate offset, carrier gain, modulator gain.
import os
SONGBOOK = os.environ.get('SONGBOOK') != '0'   # the bank since 1.4: by what a sound does in a song (SONGBOOK=0: the 1.3 bank)
voices = {bytes(v[118:]).decode().strip(): (v, fx) for _, vs in INSTRUMENTS for v, fx in vs}
RELEASED_ROWS = [(list(v), dict(fx)) for _, vs in INSTRUMENTS for v, fx in vs]
RELEASED = set(voices)

# ---- the bank since 1.4: by what a sound does in a song
FXN = ["dist", "filter", "phaser", "chorus", "delay", "reverb"]
def p(r,l,d,m,off=56,v=2,det=0):
    return op(r,l,*pluck(d,max(12,d-17),m,off),vel=v,det=det,hi=9 if r>=3 else 0)
def h(r,l,rise=68,end=89,off=49,v=2,det=0):
    return op(r,l,*hold(rise,end,off),det=det,vel=v,hi=10 if r>=3 else 0)


def add(name,fb,ops,fx,**kw):
    voices[name]=(voice(name,5,fb,ops,**kw),{FXN.index(k):tuple(t) for k,t in fx.items()})

# Three operator pairs per patch. Keep the low anchor independent of the bright attack.
add("DUSK WURL",4,[p(1,96,31,89,55),p(1,76,45,77,57,6),
    p(1,88,34,86,52,2,-3),p(2,67,46,74,56,5),p(3,76,52,57,62,5),p(5,68,64,28,66,6)],
    {"phaser": [9,44,22], "reverb": [0,32,14]},lfo=(24,18,3,0,4,1))
add("PALM MUTE",3,[p(1,97,48,76,72),p(1,78,59,48,76,5),
    p(2,86,53,60,74,3,2),p(3,70,62,36,72,5),p(4.02,80,74,26,82,5),p(7.31,80,76,23,84,5)],
    {"reverb": [0,19,10]},gain=5)
add("PICK BASS",3,[p(1,99,31,93,69,1),p(1,65,41,81,69,4),
    p(2,87,41,83,71),p(1,74,57,56,72,5),p(4,79,63,38,77,4),p(5.1,78,71,38,78,6)],
    {},octave=-1)
add("SLOW FILM",4,[h(1,91,41,94,37,2,-4),h(1,65,31,75,38,4),
    h(1,88,35,93,39,2,4),h(2,66,30,82,38,4),h(2,77,32,86,35,3,1),h(3,60,39,75,35,5)],
    {"chorus": [12,61,39], "reverb": [1,52,23]},sync=0,lfo=(10,0,8,0,4,1),gain=3)
add("JANGLE",4,[p(1,95,34,89,50),p(2,73,48,68,53,5),
    p(1,87,35,86,52,2,4),p(3,69,40,69,53,5),p(2,83,42,73,52,3,-4),p(5.02,71,59,40,61,5)],
    {"chorus": [19,53,32], "reverb": [2,40,19]},gain=-4)
add("RUBBER",6,[h(1,98,96,94,70,1),p(1,81,51,74,71,4),
    h(2,86,91,83,72),p(2,81,54,71,70,5),p(3,77,55,49,71,3),p(1,71,65,49,75,5)],
    {},octave=-1,bend=((97,68,48,70),(55,50,50,50)))
add("DUB KEYS",5,[p(1,93,48,79,61),p(1,74,56,58,65,5),
    p(2,83,43,76,59,2,2),p(2,67,51,65,65,4),p(3,77,54,64,66),p(5,65,63,53,65,5)],
    {"delay": [37,41,26], "reverb": [0,33,12]},gain=6)
add("NEON REED",5,[h(1,92,76,92,58),h(2,74,82,85,58,4),
    h(1,87,65,90,54,2,-3),h(1,71,84,82,54,4),p(3,74,45,68,57,4),p(2,76,51,53,61,5)],
    {"delay": [30,26,14], "reverb": [2,36,14]},lfo=(35,39,15,0,4,2))
add("NIGHT BUS",5,[h(1,92,65,91,46,2,-5),h(1,68,74,84,50,4),
    h(1,89,68,88,48,2,5),h(2,70,67,83,48,4),h(2,77,43,86,45,2,-2),h(1,67,61,79,46,4)],
    {"chorus": [22,53,36], "reverb": [1,40,15]},sync=0)
add("FUZZ HOOK",6,[h(1,93,85,93,62),h(1,79,91,87,62,3),
    h(1,86,79,92,59,2,3),h(2,73,85,85,59,4),h(2,75,80,85,55,3,-2),h(1,69,72,84,58,4)],
    {"dist": [19,43,33], "phaser": [11,54,27], "reverb": [0,26,11]},gain=-5,lfo=(32,26,11,0,4,2))

# a sixties combo organ: thin and reedy, every note the same from start to end, a quick vibrato
add("COMBO ORG",5,[h(1,92,96,97,78,0),h(1,72,96,97,78,0),
    h(2,86,96,97,78,0,1),h(2,70,96,97,78,0),h(4,76,96,97,78,0,-1),h(1,62,96,97,78,0)],
    {"chorus": [30,30,22], "reverb": [0,30,12]},lfo=(62,20,7,0,4,2))
# a warm pad as an old polysynth makes it: two voices a little apart, a third an octave down, slow in, slow out
add("VELVET",5,[h(1,92,38,95,38,1,-5),h(1,78,34,86,40,2),
    h(1,90,36,95,38,1,5),h(2,74,32,84,40,2,2),h(0.5,84,34,93,36,1),h(1,68,30,80,38,2)],
    {"chorus": [16,58,40], "reverb": [1,50,24]},sync=0,lfo=(14,0,5,0,4,1),gain=5)

# Revoice a familiar patch. Gain on output operators, drive on modulators.
def patch(name,base,level=0,drive=0,spread=0,rise=0,decay=0,release=0,lfo=None,**fx):
    v=voices[base][0].copy()
    out=HEARD[v[110]+1]
    for i in range(6):
        j=17*i
        carrier=6-i in out
        if not v[j+14]:continue
        v[j+14]=min(99,max(1,v[j+14]+(level if carrier else drive)))
        if carrier and spread:v[j+12]=(v[j+12]&7)+8*(7+spread*([-1,1,1,-1,1,-1][i]))
        for k,d in enumerate([-rise,decay,decay,-release]):
            v[j+k]=min(99,max(1,v[j+k]+d))
    if lfo:v[112:117]=lfo
    v[118:]=name.ljust(10).encode()
    assert len(v)==128 and name not in voices
    voices[name]=(v,{FXN.index(k):t for k,t in fx.items()})

patch('PHASE EP','E-PIANO',1,4,phaser=[18,76,51],reverb=[0,25,11])
patch('UPRIGHT','PIANO',-1,-3,2,decay=4,reverb=[0,29,14])
patch('OLD ROOM','PIANO',-2,-7,4,decay=6,lfo=[12,0,9,0,8+16],filter=[0,76,12],reverb=[0,41,20])
patch('CLOUD PNO','FELT PIANO',-5,-4,3,7,-4,9,chorus=[14,44,28],reverb=[1,62,31])
patch('ROTARY','ORGAN',1,2,2,lfo=[40,8,7,0,24],phaser=[42,70,42],chorus=[34,42,19])
patch('SUN ORGAN','SOFT ORGAN',-3,6,3,phaser=[12,78,40],dist=[13,52,44],reverb=[2,48,14])
patch('CHORUS GTR','ELEC GTR',-5,-4,2,chorus=[20,63,38],reverb=[0,41,18])
patch('FUZZ GTR','ELEC GTR',-5,4,decay=-5,dist=[30,38,39],reverb=[0,24,12])
patch('MUTE BASS','PICK BASS',0,-3,decay=16,release=-8)
patch('OLD BASS','BASS',0,-5,decay=-6,filter=[0,68,12])
patch('DIRT BASS','PICK BASS',-4,5,dist=[29,41,38])
patch('DISCO BASS','SYNTH BASS',0,4,decay=9,release=-5,filter=[0,77,22])
patch('POLY SAW','SAW LEAD',-6,-6,3,rise=6,chorus=[22,47,26])
patch('PULSE','SQUARE',-5,-2,2,chorus=[11,66,34])
patch('WIDE POLY','NIGHT BUS',-1,5,6,chorus=[21,52,32],reverb=[0,38,14])
patch('SOFT POLY','NIGHT BUS',0,-7,2,8,0,4,filter=[0,72,8],chorus=[15,62,29])
patch('HAZE','AIR PAD',3,-2,3,phaser=[8,61,41],reverb=[1,56,28])
patch('SUNSET','SLOW FILM',0,4,2,-12,1,2,phaser=[18,45,21],chorus=[21,53,24])
patch('VHS','NIGHT BUS',-1,-3,3,5,0,5,lfo=[16,0,14,0,24],filter=[0,66,11],chorus=[13,69,32])
patch('BLOOM','SWEEP PAD',-1,4,2,6,-5,7,reverb=[1,70,27],delay=[46,24,14])
patch('TAPE STR','STRINGS',0,-4,4,lfo=[11,0,8,0,24],filter=[0,78,9],phaser=[9,44,33])
patch('ENSEMBLE','STRINGS',-1,2,5,chorus=[24,66,51],reverb=[1,34,17])
patch('WOOD PLK','MARIMBA',4,0,decay=4,reverb=[0,29,12])
patch('DISCO KEY','CLAVINET',0,3,decay=3,phaser=[29,67,33])
patch('TAPE VOX','AAH',-1,-3,4,lfo=[14,0,10,0,24],chorus=[11,42,41],filter=[0,69,17])
patch('GHOST','OOH',-2,-6,5,9,0,9,delay=[43,30,23],reverb=[1,72,31])
patch('CASSETTE','DUSK WURL',-2,-6,4,lfo=[16,0,11,0,24],filter=[0,70,10],chorus=[10,58,27])
patch('WOBBLE','SOFT KEYS',-1,2,3,lfo=[26,0,22,0,24],phaser=[20,52,37])
patch('DUST','FELT PIANO',-2,-1,4,decay=9,dist=[17,36,39],filter=[0,62,15])
patch('BROKEN','TOY PIANO',2,1,6,lfo=[22,0,19,0,24],delay=[29,33,24])
patch('SWELL','JANGLE',0,-3,3,48,-10,8,reverb=[1,57,38])
# the tape row: sounds as a tape keyboard plays them back, unsteady and a little dull
patch('TAPE FLUTE','FLUTE',0,-3,2,lfo=[12,0,9,0,24],filter=[0,74,10],reverb=[0,34,16])
patch('TAPE BRASS','SYN BRASS',-2,-5,3,4,lfo=[10,0,8,0,24],filter=[0,68,10],chorus=[10,40,24])
patch('TAPE ORGAN','SOFT ORGAN',0,-2,3,lfo=[13,0,10,0,24],filter=[0,72,8],phaser=[7,50,30],reverb=[0,36,14])
patch('SLOW STR','STRINGS',0,-3,3,14,0,8,chorus=[14,50,36],reverb=[1,58,26])
patch('SOFT CHOIR','CHOIR',-1,-5,3,10,0,8,chorus=[10,44,30],reverb=[1,64,28])

# TAPE KEYS was 5 dB over the others (RELEASED_ROWS, the 1.3 bank, keeps it as it was)
voices['TAPE KEYS'][0][:] = [x - 5 if j < 102 and j % 17 == 14 and 6 - j // 17 in HEARD[voices['TAPE KEYS'][0][110] + 1] else x
                             for j, x in enumerate(voices['TAPE KEYS'][0])]

# What Currents, The Slow Rush and Deadbeat are made of and the bank had not: an octave lead, string stabs, a gated voice,
# a house piano and a rave chord (the chord is in the operators), a mono synth's bass, a club's
def hit(d1, d2, mid=0, off=None, a=99):
    return (a, d1, d2, d2 if off is None else off), (99, mid, 0, 0)
def saw(r, l, m, det, env, menv): return op(r, l, *env, det=det, vel=1), op(r, m, *menv, vel=2, hi=18)
_s, _sm = ((92, 40, 34, 56), (99, 97, 95, 0)), ((90, 38, 32, 54), (99, 92, 86, 0))
_b, _bm = ((97, 44, 30, 66), (99, 90, 80, 0)), ((98, 52, 40, 66), (99, 72, 50, 0))
_r, _rm = ((99, 48, 40, 58), (99, 76, 0, 0)), ((99, 54, 44, 58), (99, 66, 0, 0))
CLUB = [
    (voice("OCTA LEAD", 5, 6, [*saw(1, 99, 82, -4, _s, _sm), *saw(2, 92, 76, 3, _s, _sm), *saw(1, 94, 84, 5, _s, _sm)], lfo=(36, 12, 14, 0, 4, 2)),
     {PHASER: (10, 46, 26), CHORUS: (20, 58, 46), DELAY: (46, 34, 18), REVERB: (HALL, 58, 24)}),
    (voice("STAB STR", 5, 6, [op(1, 94, (80, 46, 36, 62), (99, 92, 80, 0), det=-4, vel=2), op(1, 82, (82, 46, 36, 60), (99, 88, 74, 0), vel=3, hi=22),
                              op(1, 94, (78, 46, 36, 62), (99, 92, 80, 0), det=5, vel=2), op(2, 78, (82, 48, 36, 60), (99, 86, 72, 0), vel=3, hi=24),
                              op(2, 80, (78, 46, 36, 62), (99, 90, 78, 0), det=-2, vel=2), op(2, 74, (82, 48, 36, 60), (99, 86, 72, 0), vel=3, hi=28)], lfo=(34, 20, 5, 0, 4, 2)),
     {FILTER: (0, 86, 8), CHORUS: (18, 50, 46), REVERB: (HALL, 46, 20)}),
    (voice("GATE VOX", 5, 3, [op(1, 95, *hold(72, 97, 58), det=-4, am=3), op(1, 66, *hold(66, 96, 58), hi=16), op(1, 93, *hold(72, 97, 58), det=4, am=3),
                              op(2, 62, *hold(66, 96, 58), hi=20), op(3, 76, *hold(70, 95, 58), det=-2, hi=20, am=3), op(1, 64, *hold(66, 95, 58), hi=22)], lfo=(26, 0, 3, 99, 3, 1)),
     {CHORUS: (18, 52, 44), DELAY: (38, 30, 16), REVERB: (HALL, 60, 24)}),
    (voice("HOUSE PNO", 5, 5, [op(1, 86, *hit(34, 26, 84, 60), vel=2), op(1, 78, *hit(44, 30, 74, 60), vel=5, hi=16), op(2, 77, *hit(38, 28, 78, 60), det=2, vel=3),
                               op(3, 74, *hit(50, 34, 62, 60), vel=5, hi=22), op(1, 81, *hit(36, 26, 82, 60), det=-3, vel=2), op(7, 62, *hit(62, 46, 40, 60), vel=5, hi=28)]),
     {DIST: (16, 84, 52), PHASER: (12, 40, 22), CHORUS: (14, 36, 26), REVERB: (ROOM, 44, 16)}),
    (voice("RAVE STAB", 5, 6, [op(1, 91, *_r, vel=2), op(1, 82, *_rm, vel=4, hi=12), op(1.19, 89, *_r, det=2, vel=2), op(1.19, 80, *_rm, vel=4, hi=14),
                               op(1.5, 88, *_r, det=-2, vel=2), op(1.5, 80, *_rm, vel=4, hi=14)]),
     {DIST: (22, 74, 46), FILTER: (0, 78, 24), DELAY: (44, 40, 26), REVERB: (HALL, 58, 22)}),
    (voice("MONO BASS", 5, 6, [*saw(1, 95, 84, 0, _b, _bm), *saw(1, 84, 80, 3, _b, _bm), op(0.5, 84, (97, 40, 30, 66), (99, 94, 88, 0)), OFF], octave=-1),
     {DIST: (24, 62, 34), FILTER: (0, 66, 34)}),
    (voice("CLUB BASS", 5, 3, [op(1, 95, *hit(42, 34, 80, 68), vel=2), op(1, 62, *hit(56, 44, 40, 68), vel=4), op(2, 84, *hit(48, 40, 62, 68), vel=2),
                               op(2, 58, *hit(60, 48, 30, 68), vel=4), op(3, 70, *hit(60, 50, 30, 68), vel=3), OFF], octave=-1),
     {DIST: (28, 60, 42), FILTER: (0, 74, 12)}),
]
for v, fx in CLUB:
    voices[bytes(v[118:]).decode().strip()] = (v, fx)

# Role chooses which part of the arrangement to replace.
rows=[
('Electric piano','chords','DUSK WURL|REED PIANO|E-PIANO|TAPE KEYS|PHASE EP'),
('Piano','chords','FELT PIANO|UPRIGHT|OLD ROOM|CLOUD PNO|HOUSE PNO'),
('Organ','chords','SOFT ORGAN|ROTARY|SUN ORGAN|COMBO ORG|ROCK ORGAN'),
('Guitar','hook','ELEC GTR|JANGLE|PALM MUTE|CHORUS GTR|FUZZ GTR'),
('Electric bass','bass','PICK BASS|BASS|MUTE BASS|OLD BASS|DIRT BASS'),
('Synth bass','bass','RUBBER|SYNTH BASS|SUB BASS|ACID BASS|DISCO BASS'),
('Analog synth','chords','NIGHT BUS|POLY SAW|PULSE|WIDE POLY|SOFT POLY'),
('Dream synth','chords','SLOW FILM|HAZE|SUNSET|VHS|BLOOM'),
('Strings','chords','STRINGS|SLOW STR|ENSEMBLE|CELLO|STAB STR'),
('Pad','chords','WARM PAD|VELVET|AIR PAD|DARK PAD|SHIMMER'),
('Lead','hook','NEON REED|SQUARE|SOFT LEAD|FUZZ HOOK|FIFTH LEAD'),
('Pluck','hook','SOFT PLUCK|WOOD PLK|SYN PLUCK|GLASS|BUBBLE'),
('Keys','chords','CLAVINET|SOFT KEYS|GLASS KEYS|DUB KEYS|DISCO KEY'),
('Choir','chords','CHOIR|AAH|OOH|SOFT CHOIR|GHOST'),
('Club','hook','OCTA LEAD|GATE VOX|RAVE STAB|MONO BASS|CLUB BASS'),
('Horns','hook','SYN BRASS|BRASS|MUTED TPT|FLUTE|SOFT SAX'),
('Tape','chords','TAPE STR|TAPE VOX|TAPE FLUTE|TAPE BRASS|TAPE ORGAN'),
('Lo-fi','chords','CASSETTE|RADIO|WOBBLE|DUST|VIBES'),
('Texture','texture','SWELL|DRONE|WIND|SIGNAL|RISER'),
('Percussion','perc','KICK|SNARE|TOM|HI-HAT|COWBELL'),
('Drum kit','beat','TAPE KIT|BOX KIT|DUST KIT|FELT KIT|AMP KIT')]
# (1.4 to 1.5.1 had these there)
WERE = {'HOUSE PNO': 'HONKY TONK', 'STAB STR': 'PIZZICATO', 'OCTA LEAD': 'VIBES', 'GATE VOX': 'MARIMBA', 'RAVE STAB': 'KALIMBA',
        'MONO BASS': 'MUSIC BOX', 'CLUB BASS': 'BELLS', 'VIBES': 'BROKEN'}

if SONGBOOK:
    if os.environ.get('SONGBOOK_ROWS'):
        import json
        json.dump([[n, r, [[v, int(v not in RELEASED)] for v in vs.split('|')]] for n, r, vs in rows], open(os.environ['SONGBOOK_ROWS'], 'w'))
    INSTRUMENTS = [(n.upper(), [(voices[v][0], {k: tuple(t) for k, t in voices[v][1].items()}) for v in vs.split('|')]) for n, _, vs in rows if n != 'Drum kit']
    INSTRUMENTS = [("DRUMS", x) if n == "PERCUSSION" else (n, x) for n, x in INSTRUMENTS]


KITS = [
    ("FM KIT",    5,  0,   0,  0,  0),
    ("TIGHT KIT", 1,  2,  12,  2, -4),
    ("DEEP KIT", 19, -5,  -6, -1, -8),
    ("METAL KIT",22,  3,  -3, -3,  2),
    ("GLASS KIT",32,  7, -10, -5,  0),
]
DRUM_FIRST = [name for name, _ in INSTRUMENTS].index("DRUMS") * VERSIONS
KIT_FIRST = len(INSTRUMENTS) * VERSIONS


def kit_voices(spec):
    name, alg, pitch, rate, gain, drive = spec
    voices = [v.copy() for v, _ in INSTRUMENTS[DRUM_FIRST // VERSIONS][1]]
    assert [bytes(v[118:]).strip() for v in voices] == [b"KICK", b"SNARE", b"TOM", b"HI-HAT", b"COWBELL"]
    voices[0][118:] = name.ljust(10).encode()
    opened, rim = voices[3].copy(), voices[1].copy()
    for i in range(6):
        j = i * 17
        if i % 2:
            opened[j + 14] -= 8
        opened[j + 1:j + 4] = [38, 35, 38]
        rim[j + 1:j + 3] = [78, 70]
        if i < 2:
            rim[j + 14] = 0
    voices.extend([opened, rim])
    for v in voices:
        v[110] = alg - 1
        v[117] += pitch
        for i in range(6):
            j = i * 17
            for k in (1, 2, 3):
                v[j + k] = max(0, min(99, v[j + k] + rate))
            if v[j + 14]:
                offset = gain if 6 - i in HEARD[alg] else drive
                v[j + 14] = min(99, v[j + 14] + offset)
    return voices


# The kits since: dry and small, played onto a tape. A snare's wires and the hats are noise (OP 6 feeds back on itself until
# no tone is left in it and shakes the operators you hear, ALGORITHM 22): a few tones over one another are a small bell
def kit_of(name, **v):
    order = ("kick", "snare", "tom", "hat", "bell", "open", "rim"); r = []
    for k in order:
        x = list(v[k]); x[118:] = (name if k == "kick" else k.upper()).ljust(10).encode(); r.append(x)
    return r
NZ = lambda ratio, level=99: op(ratio, level, (99, 60, 60, 25), (99, 99, 99, 0))
def drop(rate, top, r2=60):            # the pitch falls from `top` (50: the note) at a rate
    return ((99, rate, r2, 0), (top, 50, 50, 50))
def tune(v, semis): v = list(v); v[117] += semis; return v
# body: OP 1 (and its OP 2); noise: OP 3-5 shaken by OP 6
def body_noise(body, over, bands, noise, bend=((99,) * 4, (50,) * 4), octave=0):
    b = [op(r, l, *hit(*e), vel=3) for r, l, e in bands] + [OFF] * (3 - len(bands))
    return voice("X", 22, 7, [body, over, *b, noise], bend=bend, octave=octave)
def mute_kick(low, knock, clk, dec, transp, bend):   # knock: the wood above the low note, what a small speaker plays
    v = body_noise(op(0.5, low, *hit(dec, dec - 4, 60), vel=2), op(0.5, knock, *hit(dec + 8, dec + 2, 40), vel=3),
                   [(1.5, clk, (72, 68)), (4, clk - 4, (78, 74))], NZ(0.7, 84), bend, octave=-1)
    return tune(v, transp)
def drum(low, over, dec, bend, skin=70):
    return body_noise(op(0.5, low, *hit(dec, dec - 6, 70), vel=2), op(0.79, over, *hit(60, 50), vel=4), [(1.6, skin, (66, 60))], NZ(1.1, 84), bend)
def shake(bands, level, rate, off, noise, attack=99):
    return voice("X", 22, 7, [OFF, OFF, *[op(r, level, *hit(rate, rate - 6, 50, off, attack), vel=3) for r in bands], noise])
def click(r, level, rate, over, bands=(), oct=0, noise=88):
    return body_noise(op(r, level, *hit(rate, rate - 4, 40), vel=2), op(r * 1.5, over, *hit(rate + 6, rate), vel=4), list(bands), NZ(1.41, noise), octave=oct)
NEW_KITS = [
    # a dead 70s studio drum: a towel on the snare, a pillow in the kick, played onto a tape
    (kit_of("TAPE KIT", kick=mute_kick(95, 78, 80, 58, 0, drop(80, 60)),
       snare=body_noise(op(1, 82, *hit(60, 56, 40), vel=2), op(1.6, 62, *hit(66, 60), vel=4), [(5, 85, (56, 52, 40)), (9, 85, (57, 53, 40)), (14, 84, (59, 55, 30))], NZ(1.41), drop(82, 53)),
       tom=drum(88, 70, 54, drop(70, 54)), hat=shake((13, 17, 22), 90, 66, 64, NZ(2.6)), bell=click(3, 86, 64, 60),
       open=shake((13, 17, 22), 86, 48, 48, NZ(1.4)), rim=click(4, 90, 72, 70, [(9, 80, (76, 70))])),
     {DIST: (22, 86, 66), FILTER: (0, 88, 6), REVERB: (ROOM, 22, 10)}),
    # a small rhythm box of the 70s: round kick, thin snare, ticks, a clave
    (kit_of("BOX KIT", kick=tune(body_noise(op(0.5, 95, *hit(56, 54, 70), vel=2), op(1, 66, *hit(60, 56, 50), vel=2), [], NZ(1, 0), drop(88, 56), octave=-1), 2),
       snare=body_noise(op(1.5, 78, *hit(64, 60, 40), vel=2), OFF, [(9, 85, (59, 55, 40)), (14, 86, (59, 55, 40)), (20, 86, (59, 55, 40))], NZ(2.6)),
       tom=body_noise(op(1, 89, *hit(54, 50, 70), vel=2), OFF, [], NZ(1, 0), drop(84, 52)),
       hat=shake((17, 23, 29), 91, 72, 70, NZ(2.6)), bell=click(8, 88, 66, 0), open=shake((17, 23, 29), 87, 54, 54, NZ(2.0)), rim=click(9, 92, 74, 0)),
     {DIST: (10, 100, 72), REVERB: (ROOM, 30, 12)}),
    # a worn sample: heavy, dull, crackling, with the room in it
    (kit_of("DUST KIT", kick=mute_kick(93, 80, 84, 55, -1, drop(74, 64)),
       snare=body_noise(op(0.84, 85, *hit(56, 52, 50), vel=2), op(1.3, 70, *hit(60, 54), vel=4), [(4, 87, (54, 50, 50)), (6.5, 87, (54, 50, 50)), (10, 87, (55, 51, 50))], NZ(1.41), drop(76, 54)),
       tom=drum(87, 72, 50, drop(64, 56), 78), hat=shake((11, 14, 19), 87, 62, 60, NZ(2.6)), bell=click(2.4, 85, 60, 66),
       open=shake((11, 14, 19), 82, 46, 46, NZ(1.1)), rim=click(3, 88, 68, 74, [(7, 84, (72, 66))])),
     {DIST: (44, 66, 58), FILTER: (0, 80, 14), REVERB: (ROOM, 40, 16)}),
    # hands and brushes: a felt thump, a stick on the rim for a snare, a shaker
    (kit_of("FELT KIT", kick=mute_kick(96, 77, 70, 56, -2, drop(72, 57)),
       snare=click(2.5, 82, 66, 66, [(6, 86, (62, 56, 30)), (11, 87, (60, 54, 30))], noise=99),
       tom=drum(88, 64, 50, drop(66, 53), 60), hat=shake((15, 20, 26), 91, 64, 62, NZ(3.7), 78), bell=click(5, 86, 62, 50),
       open=shake((15, 20, 26), 88, 50, 50, NZ(1.6), 66), rim=click(3.2, 90, 70, 70)),
     {DIST: (12, 88, 70), FILTER: (0, 92, 4), REVERB: (ROOM, 46, 20)}),
    # an 808 sent through a guitar amp, with a small analog drum box beside it
    (kit_of("AMP KIT", kick=mute_kick(97, 82, 78, 46, 1, drop(74, 62)),
       snare=body_noise(op(1, 80, *hit(58, 54, 40), vel=2), op(1.9, 58, *hit(62, 56), vel=4), [(6, 84, (55, 51, 40)), (10, 85, (55, 51, 40)), (15, 84, (56, 52, 40))], NZ(3.7), drop(84, 53)),
       tom=drum(90, 74, 50, drop(70, 56), 70), hat=shake((14, 19, 25), 88, 68, 66, NZ(3.7)), bell=click(2.7, 86, 60, 76),
       open=shake((14, 19, 25), 85, 47, 47, NZ(3.7)), rim=click(5, 88, 70, 76)),
     {DIST: (52, 74, 56), FILTER: (0, 90, 10), REVERB: (ROOM, 20, 8)}),
]

old_kits = [kit_voices(spec) for spec in KITS]
kits = [kit for kit, _ in NEW_KITS] if SONGBOOK else old_kits
assert len({kit[0][117] for kit in kits}) == VERSIONS, "kit_drum needs distinct kick transposes"
INSTRUMENTS.append(("FM KIT", [(kit[0], NEW_KITS[i][1] if SONGBOOK else {}) for i, kit in enumerate(kits)]))

if __name__ == "__main__":
    assert all(len(v) == VERSIONS for _, v in INSTRUMENTS)
    every = [x for _, versions in INSTRUMENTS for x in versions]
    assert len({bytes(v[118:]) for v, _ in every}) == len(every), "two sounds of one name"
    out = ["/* made by tools/instruments.py */", *(["#define BANK_SONGBOOK 1"] if SONGBOOK else []), f"#define KIT_FIRST {KIT_FIRST}u", f"#define INSTR_N {len(every)}u   /* sounds */",
           f"#define INSTR_VER {VERSIONS}u   /* ... so many of each instrument */", "static const uint8_t INSTR_VMEM[INSTR_N][128] = {"]
    out += ["    {" + ",".join(map(str, v)) + "}," for v, _ in every]
    out += ["};", "static const struct { uint8_t on, p[6][3]; } INSTR_FX[INSTR_N] = {"]
    for _, fx in every:
        p = [fx.get(i, USUAL[i]) for i in range(6)]
        out.append("    {%d, {%s}}," % (sum(1 << i for i in fx), ", ".join("{%d, %d, %d}" % tuple(x) for x in p)))
    out += ["};", "static const uint8_t KIT_VMEM[INSTR_VER][6][128] = {"]
    if SONGBOOK:                          # the bank before (1.3), for a store that still holds it (store_rebank)
        out[1:1] = [f"#define PREV_N {len(RELEASED_ROWS)}u   /* the bank before: its sounds (without the kits) */"]
        tail = ["static const uint8_t PREV_VMEM[PREV_N][128] = {"] + ["    {" + ",".join(map(str, v)) + "}," for v, _ in RELEASED_ROWS]
        tail += ["};", "static const struct { uint8_t on, p[6][3]; } PREV_FX[PREV_N] = {"]
        for _, fx in RELEASED_ROWS:
            q = [fx.get(i, USUAL[i]) for i in range(6)]
            tail.append("    {%d, {%s}}," % (sum(1 << i for i in fx), ", ".join("{%d, %d, %d}" % tuple(x) for x in q)))
        tail += ["};"]
        was = [(KIT_FIRST + i, kit[0], {}) for i, kit in enumerate(old_kits)]
        was += [(i, *voices[WERE[name]]) for i, name in enumerate(bytes(v[118:]).decode().strip() for v, _ in every) if name in WERE]
        # ... and the places 1.4 to 1.5.1 had something else in, as that came (store_retire)
        out[1:1] = [f"#define WAS_N {len(was)}u"]
        tail += ["static const struct { uint8_t at, on, p[6][3], vmem[128]; } WAS[WAS_N] = {"]
        for at, v, fx in was:
            q = [fx.get(i, USUAL[i]) for i in range(6)]
            tail.append("    {%d, %d, {%s}, {%s}}," % (at, sum(1 << i for i in fx), ", ".join("{%d, %d, %d}" % tuple(x) for x in q), ",".join(map(str, v))))
        tail += ["};"]
    else:
        tail = []
    for kit in kits:
        out.append("    {")
        out += ["        {" + ",".join(map(str, v)) + "}," for v in kit[1:]]
        out.append("    },")
    out += ["};"] + tail
    open(sys.argv[1], "w").write("\n".join(out) + "\n")
