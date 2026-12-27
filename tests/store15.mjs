// makes fixtures/bank15-store.bin.gz, for smoke.mjs: a store as version 1.5.1 leaves it. Once, with that version's build:
//   node tests/store15.mjs path/to/1.5.1/orrery.wasm
import fs from "node:fs";
import zlib from "node:zlib";
const e = (await WebAssembly.instantiate(fs.readFileSync(process.argv[2]), {})).instance.exports;
e._initialize?.(); e.web_nor_erase(); e.web_boot(); e.web_test_still(1);
const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
run(900);
const H = [0x7D, 0x6F, 0x72, 0x62], cs = v => (-v.reduce((a, c) => a + c, 0)) & 127;
const sx = m => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(m); e.web_sysex(m.length); run(12); return [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n())]; };
const read = p => { const r = sx([...H, 8, p >> 7, p & 127]); return { voice: r.slice(8, 136), set: r.slice(137, r.length - 1) }; };
// place 71 (VIBES) with another TONE where it is; 129 a sound of one's own, "MINE"; 130 the TIGHT KIT, copied and changed
const changed = read(70), mine = read(40), kit = read(101);
changed.set[0] += 9; kit.set[0] += 5;
[..."MINE      "].forEach((c, i) => { mine.voice[118 + i] = c.charCodeAt(0); });
[..."MY KIT    "].forEach((c, i) => { kit.voice[118 + i] = c.charCodeAt(0); });
sx([...H, 0]);
[[70, changed], [128, mine], [129, kit]].forEach(([p, s], k) => {
  const r = sx([...H, 7, 0, k, p >> 7, p & 127, ...s.voice, cs(s.voice), ...s.set, cs(s.set)]);
  if (!r[6]) throw new Error("not taken: " + r);
});
sx([...H, 3, 3]); run(900);
// the looper: track 1 BELLS, 2 the TIGHT KIT, 3 one's own; the kit's track in the hands
const tap = b => { e.web_buttons(1 << b); run(12); e.web_buttons(0); run(12); };
tap(9);
[74, 101, 128].forEach((place, t) => {
  if (t) { e.web_enc(0, 1); run(60); }
  e.web_midi(176, 0, place >> 7); e.web_midi(0xC0, place & 127, 0); e.web_midi(176, 0, 0); run(60);
  tap(11); if (e.web_test_rec() !== 1) tap(11);
  for (let i = 0; i < 3; i++) { e.web_keys(1 << (3 + 4 * t + i)); run(60); e.web_keys(0); run(60); }
  while (e.web_test_rec()) tap(11);
  if (e.web_test_play() >> 2 & 1) tap(10);
});
e.web_enc(0, -1); run(60);
run(12000);
const name = i => Array.from({ length: 10 }, (_, k) => String.fromCharCode(e.web_test_name(i, k))).join("").trimEnd();
console.log([70, 74, 101, 128, 129].map(i => `${i + 1} ${name(i)} ${e.web_test_tone(i)}`).join(", "), "| in the hands", (e.web_test_slot() & 255) + 1);
const nor = new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size());
fs.writeFileSync(new URL("fixtures/bank15-store.bin.gz", import.meta.url), zlib.gzipSync(nor, { level: 9 }));
