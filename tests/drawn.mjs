// SPDX-License-Identifier: GPL-3.0-only
// What a frame of each sound's picture costs the FM-1's screen, two chords played:  node tests/drawn.mjs [places]
// KB a frame that change (tile size from fm1/lcd_send.h), boxes, and the ms they take at 12 MHz
// Stream all frames to the simulated panel: node tests/drawn.mjs --raw | ./build/lcd /dev/fd/0
import fs from "node:fs";
const ex = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
ex._initialize?.(); ex.web_nor_erase(); ex.web_boot();
const run = (n) => { for (; n; n--) ex.web_render(128); };
run(1000);
const driver = fs.readFileSync(new URL("../fm1/lcd_send.h", import.meta.url), "utf8");
const width = Number(driver.match(/#define TILE_W (\d+)u/)[1]);
const height = Number(driver.match(/#define TILE_H (\d+)u/)[1]);
const gap = Number(driver.match(/#define LCD_GAP (\d+)u/)[1]);
const raw = process.argv[2] === "--raw";
let was = null;
const frame = () => {
  const f = new Uint32Array(ex.memory.buffer, ex.web_screen(), 28800).slice();
  if (raw) {
    const data = Buffer.from(f.buffer);
    for (let offset = 0; offset < data.length;)
      offset += fs.writeSync(1, data, offset, data.length - offset);
    return [0, 0];
  }
  let bytes = 0, boxes = 0;
  for (let y = 0; was && y < 240; y += height) {
    let from = -1, end = 0;                    // as lcd_frame: a box runs on over up to LCD_GAP - 1 tiles that stayed
    for (let t = 0; t <= 240 / width; t++) {
      let changed = false;
      for (let j = 0; t < 240 / width && j < height && !changed; j++) {
        const start = (y + j) * 120 + t * width / 2;
        for (let i = start; i < start + width / 2; i++) {
          if (f[i] !== was[i]) { changed = true; break; }
        }
      }
      if (changed) { if (from < 0) from = t; end = t + 1; }
      if (from >= 0 && (t === 240 / width || t + 1 - end >= gap)) { bytes += (end - from) * width * height * 2; boxes++; from = -1; }
    }
  }
  was = f;
  return [bytes, boxes];
};
const only = !raw && process.argv[2]?.split(",").map(Number);
for (let p = 0; p < 105; p++) {
  if (only && !only.includes(p + 1)) continue;
  ex.web_midi(0xC0, p ? 0 : 1, 0); run(20); ex.web_midi(0xC0, p, 0); run(400); frame();
  let b = 0, x = 0, n = 0;
  for (const c of [[48, 52, 55, 60, 64, 67, 72, 76], [45, 52, 57, 60, 64, 69, 72, 76]]) {
    for (const on of [1, 0]) { c.forEach((k) => ex.web_midi(on ? 0x90 : 0x80, k, on ? 90 : 0)); for (let k = 0; k < (on ? 20 : 3); k++) { run(12); const [q, w] = frame(); b += q; x += w; n++; } }
  }
  if (raw) continue;
  const name = String.fromCharCode(...Array.from({ length: 10 }, (_, k) => ex.web_test_name(p, k)));
  console.log(`${String(p + 1).padStart(2)} ${name} ${(b / n / 1024).toFixed(1).padStart(5)} KB ${(x / n).toFixed(0).padStart(4)} boxes ${(b / n * 8 / 12000 + x / n * 0.015).toFixed(0).padStart(3)} ms`);
}
