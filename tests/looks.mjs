// SPDX-License-Identifier: GPL-3.0-only
// Every instrument in its five versions, a chord just struck:  node tests/looks.mjs OUT.png [ms after the chord]
import fs from "node:fs";
import zlib from "node:zlib";
const { instance } = await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {});
const ex = instance.exports; ex._initialize?.(); ex.web_boot();
const run = (ms) => { for (let k = 0; k < ms * 44.1 / 128; k++) ex.web_render(128); };
const N = 100, VER = 5, at = +(process.argv[3] ?? 200), W = 240 * VER, H = 240 * N / VER, raw = Buffer.alloc((W * 3 + 1) * H);
run(2600); ex.web_buttons(1 << 6); run(60); ex.web_buttons(0); run(60);
for (let v = 0; v < N; v++) {
  if (v) { if (v % VER === 0) { ex.web_enc(1, 1); run(60); ex.web_enc(2, 1); } else ex.web_enc(1, 1); }   // ALGORITHM: the next version; PRESETS: the next instrument
  run(1500);
  ex.web_keys(0b10010001); run(at);
  const fb = new Uint16Array(ex.memory.buffer, ex.web_screen(), 57600), ox = v % VER * 240, oy = (v / VER | 0) * 240;
  for (let y = 0; y < 240; y++) for (let x = 0; x < 240; x++) { const q = fb[y * 240 + x], p = ((q & 255) << 8) | (q >> 8), o = (oy + y) * (W * 3 + 1) + 1 + (ox + x) * 3; raw[o] = (p >> 11) * 255 / 31; raw[o + 1] = ((p >> 5) & 63) * 255 / 63; raw[o + 2] = (p & 31) * 255 / 31; }
  ex.web_keys(0); run(3500);
}
const crc = (b) => { let c, r = ~0; for (const x of b) { c = (r ^ x) & 255; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xEDB88320 : c >>> 1; r = (r >>> 8) ^ c; } return ~r >>> 0; };
const chunk = (t, d) => { const b = Buffer.alloc(12 + d.length); b.writeUInt32BE(d.length, 0); b.write(t, 4); d.copy(b, 8); b.writeUInt32BE(crc(b.subarray(4, 8 + d.length)), 8 + d.length); return b; };
const ih = Buffer.alloc(13); ih.writeUInt32BE(W, 0); ih.writeUInt32BE(H, 4); ih[8] = 8; ih[9] = 2;
fs.writeFileSync(process.argv[2], Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ih), chunk("IDAT", zlib.deflateSync(raw)), chunk("IEND", Buffer.alloc(0))]));
