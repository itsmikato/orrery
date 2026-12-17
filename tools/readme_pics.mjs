// SPDX-License-Identifier: GPL-3.0-only
// The README's pictures (docs/img), the firmware's own screens:  
//   ./build_web.sh && node tests/shot.mjs build/shots && node tools/readme_pics.mjs
import fs from "node:fs";
import zlib from "node:zlib";
const out = new URL("../docs/img/", import.meta.url);
fs.mkdirSync(out, { recursive: true });
const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
const crc = (b) => { let r = ~0; for (const x of b) { r ^= x; for (let k = 0; k < 8; k++) r = r & 1 ? (r >>> 1) ^ 0xEDB88320 : r >>> 1; } return ~r >>> 0; };
const chunk = (t, d) => { const b = Buffer.alloc(12 + d.length); b.writeUInt32BE(d.length, 0); b.write(t, 4); d.copy(b, 8); b.writeUInt32BE(crc(b.subarray(4, 8 + d.length)), 8 + d.length); return b; };
const start = async () => {
  const ex = (await WebAssembly.instantiate(wasm, {})).instance.exports;
  ex._initialize?.(); ex.web_nor_erase(); ex.web_boot();
  const run = (ms) => { for (let k = 0; k < ms * 44.1 / 128; k++) ex.web_render(128); };
  run(3000);
  return { ex, run, tap: (b) => { ex.web_buttons(1 << b); run(60); ex.web_buttons(0); run(60); } };
};
const png = (ex, name) => {
  const fb = new Uint16Array(ex.memory.buffer, ex.web_screen(), 240 * 240), W = 480, raw = Buffer.alloc((W * 3 + 1) * W);
  for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) {
    const v = fb[(y >> 1) * 240 + (x >> 1)], p = ((v & 255) << 8) | (v >> 8), o = y * (W * 3 + 1) + 1 + x * 3;
    raw[o] = (p >> 11) * 255 / 31; raw[o + 1] = ((p >> 5) & 63) * 255 / 63; raw[o + 2] = (p & 31) * 255 / 31;
  }
  const ih = Buffer.alloc(13); ih.writeUInt32BE(W, 0); ih.writeUInt32BE(W, 4); ih[8] = 8; ih[9] = 2;
  fs.writeFileSync(new URL(name + ".png", out), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ih), chunk("IDAT", zlib.deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]));
};
for (const n of [1, 45, 51, 100]) {          // sounds, a chord held
  const { ex, run } = await start();
  ex.web_midi(0xC0, n - 1, 0); run(1500); ex.web_keys(0b10010001); run(250); png(ex, "sound-" + n);
}
for (const [shot, page] of [["env", "env"], ["lfo", "lfo"], ["fx_filter", "fx"], ["seq_tracks", "seq"]])   // pages, as tests/shot.mjs drew them
  fs.copyFileSync(new URL(`../build/shots/${shot}.png`, import.meta.url), new URL(`page-${page}.png`, out));
