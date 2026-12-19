// makes fixtures/bank13-store.bin.gz, for smoke.mjs: a store as version 1.3.0 leaves it. Once, with that version's build:
//   node tests/store13.mjs path/to/1.3.0/orrery.wasm
import fs from "node:fs";
import zlib from "node:zlib";
const e = (await WebAssembly.instantiate(fs.readFileSync(process.argv[2]), {})).instance.exports;
e._initialize?.(); e.web_nor_erase(); e.web_boot(); e.web_test_still(1);
const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
run(900);
const H = [0x7D, 0x6F, 0x72, 0x62], cs = v => (-v.reduce((a, c) => a + c, 0)) & 127;
const sx = m => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(m); e.web_sysex(m.length); run(12); return [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n())]; };
const read = p => { const r = sx([...H, 8, p >> 7, p & 127]); return { voice: r.slice(8, 136), set: r.slice(137, r.length - 1) }; };
// place 1 (E-PIANO) with another TONE; place 129 a sound of one's own, "MINE"
const changed = read(0), mine = read(40);
changed.set[0] += 9;
[..."MINE      "].forEach((c, i) => { mine.voice[118 + i] = c.charCodeAt(0); });
sx([...H, 0]);
[[0, changed], [128, mine]].forEach(([p, s], k) => {
  const r = sx([...H, 7, 0, k, p >> 7, p & 127, ...s.voice, cs(s.voice), ...s.set, cs(s.set)]);
  if (!r[6]) throw new Error("not taken: " + r);
});
sx([...H, 3, 2]); run(900);
// the changed E-PIANO in the hands, kept as it is there
e.web_midi(0xC0, 0, 0); run(60);
run(6000);
const name = i => Array.from({ length: 10 }, (_, k) => String.fromCharCode(e.web_test_name(i, k))).join("").trimEnd();
console.log([0, 1, 10, 100, 128].map(i => `${i + 1} ${name(i)} ${e.web_test_tone(i)}`).join(", "), "| in the hands", (e.web_test_slot() & 255) + 1);
const nor = new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size());
fs.writeFileSync(new URL("fixtures/bank13-store.bin.gz", import.meta.url), zlib.gzipSync(nor, { level: 9 }));
