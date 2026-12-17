// SPDX-License-Identifier: GPL-3.0-only
// What the instruments sound like, in numbers:  node tests/listen.mjs [OUTDIR for .wav files] [place]
// For three notes and two strengths: the loudest moment, the loudness, how fast it fades, and how strong the
// note's partials are (dB below the strongest) at the start and half a second in.
import fs from "node:fs";
const dir = process.argv[2] && process.argv[2] !== "-" ? process.argv[2] : null, only = +process.argv[3] || 0;
const { instance } = await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {});
const ex = instance.exports, FS = 44100;
ex._initialize?.(); ex.web_boot(); ex.web_master(1023);
const take = (ms) => { const n = Math.round(ms * FS / 128000), o = new Float32Array(n * 128); for (let b = 0; b < n; b++) { ex.web_render(128); const l = new Float32Array(ex.memory.buffer, ex.web_out_l(), 128), r = new Float32Array(ex.memory.buffer, ex.web_out_r(), 128); for (let i = 0; i < 128; i++) o[b * 128 + i] = (l[i] + r[i]) / 2; } return o; };
const db = (x) => 20 * Math.log10(x + 1e-9), rms = (a, f, t) => { let s = 0; const i0 = f * FS | 0, i1 = t * FS | 0; for (let i = i0; i < i1; i++) s += a[i] * a[i]; return Math.sqrt(s / (i1 - i0)); };
const part = (a, f, at) => { const n = 4096, i0 = at * FS | 0; let c = 0, s = 0; for (let i = 0; i < n; i++) { const w = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / n); c += a[i0 + i] * w * Math.cos(2 * Math.PI * f * i / FS); s += a[i0 + i] * w * Math.sin(2 * Math.PI * f * i / FS); } return Math.hypot(c, s) * 4 / n; };
const wav = (f, a) => { const b = Buffer.alloc(44 + a.length * 2); b.write("RIFF"); b.writeUInt32LE(36 + a.length * 2, 4); b.write("WAVEfmt ", 8); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(FS, 24); b.writeUInt32LE(FS * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write("data", 36); b.writeUInt32LE(a.length * 2, 40); a.forEach((x, i) => b.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(x * 32767))), 44 + i * 2)); fs.writeFileSync(f, b); };
take(2500);
for (let v = 0; v < 128; v++) {
  const name = Array.from({ length: 10 }, (_, k) => String.fromCharCode(ex.web_test_name(v, k))).join("").trim();
  if (!name || ex.web_test_tone(v) === -128) break;
  if (only && v + 1 !== only) continue;
  ex.web_midi(0xC0, v, 0); take(400);
  const all = [];
  const low = /BASS|KICK|OUD|DRONE/.test(name) ? 12 : name === "GONG" ? 24 : /MUSIC|CELESTA|XYLO|COWBELL|TOY/.test(name) ? -12 : 0;
  console.log(`\n${v + 1} ${name}`);
  for (const [note, vel] of [[48, 100], [60, 100], [60, 45], [60, 120], [76, 100]]) {
    ex.web_midi(0x90, note, vel);
    const a = take(1500); ex.web_midi(0x80, note, 0); const r = take(1200);
    all.push(a, r); take(1500);
    const f = 440 * 2 ** ((note - low - 69) / 12), P = (at) => { const h = [0.5, 1, 2, 3, 4, 5, 6, 8, 10, 14].map((k) => k * f < 20000 ? part(a, k * f, at) : 0), m = Math.max(...h); return h.map((x) => { const d = db(x / m); return (d < -60 ? "." : d.toFixed(0)).padStart(4); }).join(""); };
    let pk = 0; for (const x of a) pk = Math.max(pk, Math.abs(x));
    let t90 = 0, m = 0; for (let i = 0; i < 100; i++) m = Math.max(m, rms(a, i * 0.01, i * 0.01 + 0.02)); while (t90 < 1.4 && rms(a, t90, t90 + 0.02) < m * 0.8) t90 += 0.01;
    console.log(`  n${note} v${String(vel).padEnd(3)} peak ${db(pk).toFixed(1).padStart(6)} rms ${db(rms(a, 0.02, 0.6)).toFixed(1).padStart(6)} up ${(t90 * 1000).toFixed(0).padStart(4)}ms at1.2s ${(db(rms(a, 1.1, 1.3)) - db(m)).toFixed(0).padStart(4)} off+.3s ${(db(rms(r, 0.25, 0.35)) - db(m)).toFixed(0).padStart(4)} | start${P(0.02)} | .5s${P(0.5)}`);
  }
  const ch = [48, 55, 60, 64, 67]; for (const n of ch) ex.web_midi(0x90, n, 100);
  const c = take(1800); for (const n of ch) ex.web_midi(0x80, n, 0); all.push(c, take(1500)); let pk = 0; for (const x of c) pk = Math.max(pk, Math.abs(x));
  console.log(`  chord peak ${db(pk).toFixed(1)} rms ${db(rms(c, 0.02, 0.6)).toFixed(1)}`);
  if (dir) { fs.mkdirSync(dir, { recursive: true }); wav(`${dir}/${String(v + 1).padStart(2, "0")}-${name.toLowerCase()}.wav`, all.reduce((p, x) => { p.push(...x); return p; }, [])); }
  take(3000);
}
