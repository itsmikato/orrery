// SPDX-License-Identifier: GPL-3.0-only
// Raw frames of the browser build, one after another, for tests/lcd.c:  node tests/frames.mjs OUT.raw
// (every page; sounds at rest, played, with ALGORITHM and TONE turned)
import fs from "node:fs";
const ex = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
ex._initialize?.(); ex.web_nor_erase(); ex.web_boot();
const out = fs.openSync(process.argv[2], "w");
const frames = n => {
  for (; n; n--) {
    for (let k = 0; k < 11; k++) ex.web_render(128);
    fs.writeSync(out, Buffer.from(ex.memory.buffer, ex.web_screen(), 240 * 240 * 2));
  }
};
const chord = on => [36, 48, 60, 67].forEach(n => ex.web_midi(on ? 0x90 : 0x80, n, on ? 90 : 0));
frames(70);
for (const id of [0, 44, 59, 98, 99, 100, 102, 104]) {
  ex.web_midi(0xC0, id, 0); frames(20);
  chord(1); frames(20);
  ex.web_enc(1, 3); frames(20);
  ex.web_enc(3, 9); frames(15);
  chord(0); frames(10);
}
for (let b = 0; b < 12; b++) {            // (every button: the pages, and what else they show)
  ex.web_buttons(1 << b); frames(3);
  ex.web_buttons(0); chord(1); frames(6); chord(0); frames(3);
}
