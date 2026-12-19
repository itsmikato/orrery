#!/usr/bin/env python3
"""Record how the FM-1's keys read while somebody plays them, for tuning src/touch.c.

    touch_log.py SECONDS OUT.json [PORT]

Asks orrery for its last presses (SysEx 09 70: per press the key, the strength it got, the driven readings it took,
the lowest of them or a top key's rise, the wait) a few times a second and keeps each press once; and keeps, per note,
the strongest aftertouch that came out. Reads only: nothing on the instrument changes."""
import json
import sys
import time

import mido

secs, out_path = float(sys.argv[1]), sys.argv[2]
port = sys.argv[3] if len(sys.argv) > 3 else next(n for n in mido.get_output_names() if "Felucca" in n or "FM-1" in n or "orrery" in n.lower())
out, inp = mido.open_output(port), mido.open_input(port)
LOG, WRAP = 30, 120
presses, lean, seen = [], {}, None
t0 = last = time.time()
while time.time() - t0 < secs:
    if time.time() - last >= 0.25:
        last = time.time()
        out.send(mido.Message("sysex", data=[0x7D, ord("o"), ord("r"), ord("b"), 9, 0x70]))
    for m in inp.iter_pending():
        if m.type == "polytouch":
            lean[m.note] = max(lean.get(m.note, 0), m.value)
        if m.type != "sysex" or len(m.data) < 7 + LOG * 6 or list(m.data[:6]) != [0x7D, ord("o"), ord("r"), ord("b"), 0x7D, 0x70]:
            continue
        n, d = m.data[6], m.data[7:]
        new = LOG if seen is None else (n - seen) % WRAP
        if seen is None:
            new = 0                        # what was played before the recording is not part of it
        seen = n
        for back in range(min(new, LOG), 0, -1):
            e = d[((n - back) % LOG) * 6:][:6]
            presses.append({"key": e[0], "strength": e[1], "readings": e[2] & 63, "settled": bool(e[2] & 64),
                            "lowest": e[3] << 7 | e[4], "wait_ms": e[5], "t": round(time.time() - t0, 2)})
            print(presses[-1], flush=True)
    time.sleep(0.01)
json.dump({"presses": presses, "aftertouch_max": lean}, open(out_path, "w"), indent=1)
print(len(presses), "presses,", len(lean), "notes with aftertouch ->", out_path)
