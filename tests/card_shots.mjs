// SPDX-License-Identifier: GPL-3.0-only
// The screens for the hub's card (tools/gen_card.py), as raw 240 x 240 RGB565:  node tests/card_shots.mjs OUTDIR
// Four instruments on the looper's four tracks, over one, three and four bars; a chord on HOME; the other pages.
import fs from "node:fs";
const out = process.argv[2] ?? "build/card";
fs.mkdirSync(out, { recursive: true });
const wasm = new WebAssembly.Module(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)));
const B = { FX: 0, SEL: 1, ENV: 2, LFO: 3, EDIT: 4, GLO: 5, HOME: 6, SAVE: 7, ARP: 8, SEQ: 9, PLAY: 10, REC: 11 };
let e;
const run = (ms) => { for (let n = ms * 44.1 / 128; n > 0; n--) e.web_render(128); };
const boot = () => { e = new WebAssembly.Instance(wasm, {}).exports; e._initialize?.(); e.web_nor_erase(); e.web_boot(); };
const tap = (b) => { e.web_buttons(1 << B[b]); run(40); e.web_buttons(0); run(40); };
const png = (name) => fs.writeFileSync(`${out}/${name}.raw`, Buffer.from(e.memory.buffer.slice(e.web_screen(), e.web_screen() + 115200)));
const keys = (list) => e.web_keys(list.reduce((m, k) => m | 1 << k, 0));

boot(); run(1890); png("splash");
// [the sound (0..), its notes: beat, keys, how long in beats], a track each
const SONG = [
  [15, [[0, [0, 7, 12], 1.2], [1.5, [4], .3], [2, [7], .4], [3, [12], .5]]],
  [5, [[0, [0], .6], [1, [0], .3], [1.75, [7], .2], [2.5, [5], .6]]],
  [40, [[0, [12, 16], 1.5], [2, [14], 1.5]]],
  [0, [[.5, [19], .3], [1.25, [16], .3], [2.25, [19], .3], [3.25, [21], .4]]],
];
function loop(bars) {
  boot(); run(2700); tap("SEQ");
  e.web_enc(6, bars - 1); run(60);
  const beat = 500;
  SONG.forEach(([sound, notes], t) => {
    if (t) { e.web_enc(0, 1); run(60); }
    e.web_midi(0xC0, sound, 0); run(100);
    tap("REC");
    for (let b = 0, at = 0; b < bars; b++) for (const [when, k, len] of notes) {
      const go = (b * 4 + when) * beat; if (go > at) { run(go - at); at = go; }
      keys(k); run(len * beat); keys([]); at += len * beat;
    }
    run(bars * 4 * beat); tap("REC"); run(100);
  });
  if (!(e.web_test_loop() >> 26 & 1)) tap("PLAY");
}
for (const bars of [1, 3, 4]) { loop(bars); run({ 1: 2050, 3: 2460, 4: 2870 }[bars]); png("seq" + bars); }
boot(); run(2700); e.web_midi(0xC0, 15, 0); run(900); keys([0, 7, 12]); run(330); png("home");
boot(); run(2700); e.web_midi(0xC0, 40, 0); run(300); tap("ARP"); { const held = []; for (const k of [7, 0, 14, 4, 11]) { held.push(k); keys(held); run(60); } } run(940); png("arp");
boot(); run(2700); e.web_midi(0xC0, 15, 0); run(100); tap("ENV"); keys([0]); run(120); png("env"); keys([]);
tap("LFO"); e.web_enc(5, 45); e.web_enc(6, 20); run(2900); png("lfo");
tap("GLO"); e.web_enc(6, 5); run(3100); png("glo");
console.log("card shots:", out);
