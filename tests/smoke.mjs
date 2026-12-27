// SPDX-License-Identifier: GPL-3.0-only
// A smoke test of the browser build:  node tests/smoke.mjs  (after ./build_web.sh)
// Boots the firmware, checks silence, holds a chord on every one of the instruments' sounds and checks that sound
// comes out below full scale, then that the screen was drawn.
import fs from "node:fs";
import assert from "node:assert/strict";
import crypto from "node:crypto";
import zlib from "node:zlib";
const { instance } = await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {});
const ex = instance.exports;
ex._initialize?.();
ex.web_boot();
ex.web_test_still(1);                            // (the moon and the idle drift would make every screen differ)
const peak = (blocks) => {
  let p = 0;
  for (let b = 0; b < blocks; b++) {
    ex.web_render(128);
    const l = new Float32Array(ex.memory.buffer, ex.web_out_l(), 128);
    for (const x of l) p = Math.max(p, Math.abs(x));
  }
  return p;
};
// PLAY while the loop runs: it stops with the bar; pressed again (or on the bar's first half beat): now
const halt = (e, tap) => { tap(10); if (e.web_test_play() >> 2 & 1) tap(10); assert.equal(e.web_test_play() >> 2 & 1, 0, "stopped"); };
assert.equal(peak(50), 0, "silent before any key");
{ // the start-up screen: there at power-on, changing, gone after its time; a key ends it at once
  const scr = () => crypto.createHash("sha1").update(new Uint8Array(ex.memory.buffer, ex.web_screen(), 240 * 240 * 2)).digest("hex");
  const a = scr(); const led0 = ex.web_lit_keys(); peak(100); const b = scr();
  assert.ok(ex.web_lit_keys() !== led0, "a light runs up the keys meanwhile");
  assert.notEqual(a, b, "the start-up screen moves");
  peak(700); const home1 = scr(); peak(60);
  assert.equal(scr(), home1, "after it: the HOME page, still");
  const three = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  three._initialize?.(); three.web_boot(); three.web_test_still(1);
  for (let k = 0; k < 60; k++) three.web_render(128);
  three.web_keys(1); for (let k = 0; k < 30; k++) three.web_render(128); three.web_keys(0);
  for (let k = 0; k < 900; k++) three.web_render(128);
  const h3 = crypto.createHash("sha1").update(new Uint8Array(three.memory.buffer, three.web_screen(), 240 * 240 * 2)).digest("hex");
  assert.equal(h3, home1, "a key during it: straight to HOME");
}
// the envelope dot (ENV's picture): one note, the selected operator: attack, then decay, then after the
// key is let go the release, each run from its start towards its end, and nothing once the note is over
{
  const trace = [];
  const step = (n) => { for (let k = 0; k < n; k++) { ex.web_render(128); const v = ex.web_test_env(); trace.push([v >> 8, v & 255]); } };
  peak(700);
  assert.equal(ex.web_test_env() >> 8, 4, "no note: no dot");
  ex.web_keys(1); step(120); ex.web_keys(0); step(1500);
  const stages = trace.map((t) => t[0]).filter((s, i, a) => i === 0 || s !== a[i - 1]);
  console.log("envelope stages:", stages.join(" > "));
  while (stages[0] === 4) stages.shift();          // (the panel is read every 15 ms: a few blocks before the note)
  assert.ok(stages[0] <= 1, "it starts in the attack (or, a fast attack over within a block, the decay)");
  assert.equal(stages.at(-1), 4, "it ends with no dot");
  assert.ok(stages.includes(3), "the release is shown");
  for (const st of [0, 1, 3]) {
    const pr = trace.filter((t) => t[0] === st).map((t) => t[1]);
    for (let i = 1; i < pr.length; i++) assert.ok(pr[i] >= pr[i - 1], `stage ${st}: the dot only moves forward`);
    if (st === 3) assert.ok(pr.at(-1) - pr[0] > 100, `the release runs along its segment (${pr[0]} .. ${pr.at(-1)})`);
  }
}
let worst = 0;
for (let v = 0; v < 105; v++) {
  ex.web_keys(0b10010001);                       // three keys
  const loud = peak(200);                        // ~0.6 s held
  ex.web_keys(0);
  peak(700);                                     // let it ring out
  console.log(`voice ${String(v + 1).padStart(3)}: peak ${loud.toFixed(3)}`);
  assert.ok(loud > 0.01, `voice ${v + 1} makes sound`);
  worst = Math.max(worst, loud);
  ex.web_enc(1, 1); peak(8);                     // ALGORITHM: the instrument's next version, five and round again
  assert.equal(ex.web_test_slot() & 255, v % 5 === 4 ? v - 4 : v + 1, "ALGORITHM on HOME goes through the instrument's versions");
  if (v % 5 === 4) { ex.web_enc(2, 1); peak(8); assert.equal(ex.web_test_slot() & 255, (v + 1) % 105, "PRESETS: next instrument, then the FM kit"); }
}
assert.equal(ex.web_test_slot() & 255, 0, "after the kit, back to instrument one");
assert.ok(worst < 0.98, "no clipping on three notes");
assert.ok(ex.web_screen_draws() > 10, "the screen is drawn");
const fb = new Uint16Array(ex.memory.buffer, ex.web_screen(), 240 * 240);
assert.ok(fb.some((p) => p !== 0), "the frame is not black");
// ALGORITHM and KNOB 1 change the picture
const shot = () => { peak(30); return crypto.createHash("sha1").update(new Uint8Array(ex.memory.buffer, ex.web_screen(), 240 * 240 * 2)).digest("hex"); };
const before = shot();
{ // PRESETS comes back to the version an instrument was left in
  ex.web_enc(1, 1); peak(8); ex.web_enc(1, 1); peak(8); ex.web_enc(2, 1); peak(8);
  assert.equal(ex.web_test_slot() & 255, 5, "the next instrument's first");
  ex.web_enc(2, -1); peak(8); assert.equal(ex.web_test_slot() & 255, 2, "and back: the third version, as it was left");
  ex.web_enc(1, -1); peak(8); ex.web_enc(1, -1); peak(8); assert.equal(ex.web_test_slot() & 255, 0, "ALGORITHM back to the first");
}
ex.web_buttons(1 << 4); peak(10); ex.web_buttons(0); peak(600);   // EDIT: there ALGORITHM wires the operators another way
const edit0 = shot(); assert.notEqual(edit0, before, "EDIT");
ex.web_enc(1, 1); shot(); ex.web_enc(1, 1);     // (two steps: the first one's algorithm 5 and the next are wired alike)
assert.equal(ex.web_test_slot() & 255, 0, "the sound is still the same one");
const alg = shot();
assert.notEqual(alg, edit0, "ALGORITHM redraws the operators");
ex.web_enc(3, 5);
assert.notEqual(shot(), alg, "KNOB 1 changes TONE");
// twelve notes at once: all of them sound, and the output bends over instead of breaking up
{
  for (let k = 0; k < 200 && peak(50) > 0; k++);
  const sum = (mask) => { ex.web_keys(mask); let e = 0, p = 0; for (let b = 0; b < 120; b++) { ex.web_render(128); for (const x of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) { e += x * x; p = Math.max(p, Math.abs(x)); } } ex.web_keys(0); peak(1500); return { e, p }; };
  const six = sum(0b101010101010), twelve = sum(0b111111111111);
  console.log(`six notes: peak ${six.p.toFixed(2)}; twelve: peak ${twelve.p.toFixed(2)}, ${(twelve.e / six.e).toFixed(2)}x the energy`);
  assert.ok(twelve.e > six.e * 1.3, "twelve keys sound fuller than six (more than six notes play)");
  assert.ok(twelve.p < 0.999, "and stay under full scale");
}
// ALGORITHM goes round: 32 steps either way come back to the same algorithm
{
  for (let k = 0; k < 200 && peak(50) > 0; k++);   // (the last voice played is still ringing: the ring would move)
  peak(260); const start = shot();
  for (let k = 0; k < 32; k++) { ex.web_enc(1, -1); peak(8); }
  peak(400); assert.equal(shot(), start, "32 steps down: round to where it was");
  for (let k = 0; k < 32; k++) { ex.web_enc(1, 1); peak(8); }
  peak(400); assert.equal(shot(), start, "32 steps up: round again");
  ex.web_buttons(1 << 6); peak(10); ex.web_buttons(0); peak(30);
}
// pages: EDIT and ENV open on their buttons and show something else
const B = { ENV: 2, EDIT: 4, HOME: 6 }, EN = { SELECT: 0, K1: 3, K3: 5 };
const tap = (b) => { ex.web_buttons(1 << b); peak(10); ex.web_buttons(0); return shot(); };
const calm = () => { peak(260); return shot(); };   // (a knob just turned stands out for 0.7 s: let that pass)
const hold = (b, ms) => { ex.web_buttons(1 << b); peak(Math.ceil(ms * 44.1 / 128)); ex.web_buttons(0); peak(10); };
const home = tap(B.HOME);
const edit = tap(B.EDIT);
assert.notEqual(edit, home, "EDIT is another page");
const env = tap(B.ENV);
assert.notEqual(env, edit, "ENV is another page");
ex.web_enc(EN.K1, 30);
const up = shot();
ex.web_enc(EN.K1, -60);
assert.ok(up !== env || shot() !== env, "ENV: KNOB 1 moves the attack");
tap(B.HOME);
// EDIT: SELECT picks the operator, KNOB 3 its level: all six at 0 is silence
tap(B.EDIT);
ex.web_enc(EN.SELECT, -1); for (let k = 0; k < 6; k++) { shot(); ex.web_enc(EN.SELECT, -1); }
for (let op = 0; op < 6; op++) {
  ex.web_enc(EN.K3, -99); shot();
  ex.web_enc(EN.SELECT, 1); shot();
}
peak(700);
ex.web_keys(0b10010001);
const muted = peak(200);
ex.web_keys(0);
assert.ok(muted < 0.01, `every operator's LEVEL at 0: next to silence (${muted.toFixed(4)})`);   // (level 0 is not minus infinity in this engine)
// LFO and GLO: their pages, and what GLO does to the pitch. The pitch is measured by counting the upward
// zero crossings of one held note over a second, on a fresh sound.
B.LFO = 3; B.GLO = 5; EN.K4 = 6; EN.PRESET = 2;
ex.web_enc(EN.PRESET, 1); shot();                 // a fresh sound: every operator back at its level
ex.web_midi(0xC0, 6, 0); shot();                  // (a sound whose operators at level 0 are exactly silent, as not every sound's are)
hold(0, 900); tap(B.HOME);                        // (FX held: without its effects)
const lfo = tap(B.LFO);
ex.web_enc(EN.K3, 40);
assert.notEqual(shot(), lfo, "LFO: KNOB 3 shows the pitch depth");
const crossings = (key, blocks) => {
  let n = 0, last = 0;
  ex.web_keys(1 << key);
  for (let b = 0; b < blocks; b++) {
    ex.web_render(128);
    for (const x of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) { if (last <= 0 && x > 0) n++; last = x; }
  }
  ex.web_keys(0); peak(700);
  return n;
};
ex.web_enc(EN.K3, -99); shot();                   // no vibrato while measuring
// a plain sine to measure: algorithm 32 (six carriers), operator 1 alone, ratio 1, no detune
for (let k = 0; k < 32; k++) { ex.web_enc(1, 1); peak(8); }
tap(B.EDIT);
for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
EN.K2 = 4;
ex.web_enc(EN.K1, -40); shot(); ex.web_enc(EN.K1, 1); ex.web_enc(EN.K2, -99); ex.web_enc(EN.K3, 99); ex.web_enc(EN.K4, -20); shot();
ex.web_enc(EN.K4, 7); shot();
for (let op = 1; op < 6; op++) { ex.web_enc(EN.SELECT, 1); shot(); ex.web_enc(EN.K3, -99); shot(); }
tap(B.GLO);
const mid = crossings(0, 345);
ex.web_enc(EN.K4, 12); shot();
const upper = crossings(0, 345);
ex.web_enc(EN.K4, -24); shot();
const lower = crossings(0, 345);
console.log(`transpose: ${lower} / ${mid} / ${upper} crossings a second`);
assert.ok(Math.abs(mid - 174.6) < 2, "the lowest key is F3");
assert.ok(Math.abs(upper / mid - 2) < 0.03 && Math.abs(mid / lower - 2) < 0.03, "TRANSP: an octave up and down");
ex.web_enc(EN.K4, 12); shot();
// GLIDE (KNOB 3): a note an octave above the last one starts low and arrives: fewer crossings than without
const high = crossings(12, 100);
ex.web_enc(EN.K3, 99); shot();
crossings(0, 60);
const gliding = crossings(12, 100);
console.log(`glide: ${gliding} crossings while arriving, ${high} without`);
assert.ok(gliding < high * 0.95, "GLIDE: the next note slides up to its pitch");
ex.web_enc(EN.K3, -99); shot();

// SEL on EDIT: an operator off; all six off is silence, exactly
B.SEL = 1; B.ARP = 8; B.SEQ = 9; B.PLAY = 10; B.REC = 11;
tap(B.EDIT);
for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
ex.web_enc(EN.K3, 99); shot();                    // (the measured sine: operator 1 back up)
ex.web_keys(1); const one = peak(100); ex.web_keys(0); peak(400);
assert.ok(one > 0.02, "one operator sounds");
tap(B.SEL);
ex.web_keys(1); const off = peak(100); ex.web_keys(0); peak(100);
assert.equal(off, 0, "SEL: the operator off is silence");
tap(B.SEL);
ex.web_keys(1); assert.ok(peak(100) > 0.02, "SEL again: back on"); ex.web_keys(0); peak(400);

// ARP: on with its button; three keys make a run of single notes; LATCH keeps it going; off with the button
const st = () => { const v = ex.web_test_play(); return { mode: v & 3, playing: (v >> 2) & 1, now: (v >> 4) & 255, keys: (v >> 12) & 255, rec: (v >> 20) & 1, hold: (v >> 21) & 3, cursor: v >> 24 }; };
tap(B.ARP);
assert.equal(st().mode, 1, "ARP: the arpeggiator is on");
assert.equal(peak(100), 0, "no key: nothing plays");
ex.web_keys(0b10010001);
const places = new Set();
let arpPeak = 0;
for (let k = 0; k < 120; k++) { arpPeak = Math.max(arpPeak, peak(4)); places.add(st().now); }
assert.equal(st().keys, 3, "three keys held");
{ // the key of the note it plays is lit: over a while, each of the three keys and no other
  const lit = new Set();
  ex.web_keys(0); ex.web_keys(0b10010001);
  for (let k = 0; k < 300; k++) { peak(2); const m = ex.web_lit_keys(); for (let b = 0; b < 27; b++) if (m >> b & 1) lit.add(b); }
  assert.deepEqual([...lit].sort((a, b) => a - b), [0, 4, 7], "the arpeggiator lights the key of each note it plays");
}
assert.ok(arpPeak > 0.02 && places.size === 3, `it steps through the three notes (${[...places]})`);
ex.web_keys(0); peak(700);
assert.equal(peak(50), 0, "keys up: it stops");
// HOLD (SEL): the keys collect notes one at a time, in the order pressed; a key again takes its note out;
// SEL again clears them
tap(B.SEL);
assert.equal(st().hold, 1, "SEL: HOLD on");
peak(10); assert.equal(ex.web_lit_buttons() >> B.SEL & 1, 1, "HOLD: the SEL light is on");
for (const key of [7, 0, 4]) { ex.web_keys(1 << key); peak(20); ex.web_keys(0); peak(20); }
assert.equal(st().keys, 3, "three keys pressed one after the other: three notes collected");
const order = [];
for (let k = 0; k < 400; k++) { peak(2); const n = st().now; if (order.at(-1) !== n) order.push(n); }
assert.deepEqual(order.slice(1, 7).join(""), order.slice(4, 10).join(""), "it goes round them");
assert.ok(peak(200) > 0.02, "and plays on with the keys up");
// PLAY / STOP stops the arpeggiator with its notes kept, and starts it again
tap(B.PLAY); peak(700);
assert.ok(peak(100) === 0 && st().keys === 3, "PLAY / STOP: the arpeggiator stops, its notes stay");
tap(B.PLAY);
assert.ok(peak(200) > 0.02, "PLAY / STOP again: it runs again");
ex.web_keys(1 << 0); peak(20); ex.web_keys(0); peak(20);
assert.equal(st().keys, 2, "a collected key pressed again: its note is out");
// SEL again: LOOP: the notes go on round, and the keys play over them without joining them
tap(B.SEL);
assert.ok(st().hold === 2 && st().keys === 2, "SEL again: LOOP, the notes stay");
assert.equal(ex.web_lit_buttons() >> B.SEL & 1, 0, "LOOP: the SEL light is off (the keys play again)");
{
  const lit = new Set();
  ex.web_keys(1 << 16);
  for (let k = 0; k < 200; k++) { peak(2); const m = ex.web_lit_keys(); for (let b = 0; b < 27; b++) if (m >> b & 1) lit.add(b); }
  assert.equal(st().keys, 2, "a key played over the loop does not join it");
  assert.deepEqual([...lit].sort((a, b) => a - b), [4, 7, 16], "the loop's notes and the key played light up");
  ex.web_keys(0);
  assert.ok(peak(300) > 0.02, "the key up: the loop goes on");
}
{ // PLAY / STOP has two lights: the green one while it runs, the red one when it was stopped by hand
  let green = 0, red = 0;
  for (let k = 0; k < 400; k++) { peak(1); const l = ex.web_lit_buttons(); green += l >> 14 & 1; red += l >> B.PLAY & 1; }
  assert.ok(green > 300 && green < 400 && red === 0, "running: PLAY's green light, dark for a blink a beat, never the red one (" + green + ")");
  tap(B.PLAY);
  assert.ok((ex.web_lit_buttons() >> B.PLAY & 1) === 1 && (ex.web_lit_buttons() >> 14 & 1) === 0, "stopped by hand: the red one");
  tap(B.PLAY);
}
tap(B.SEL);
assert.ok(st().hold === 1 && st().keys === 2, "SEL once more: HOLD again, to change the notes");
hold(B.SEL, 900);
assert.ok(st().hold === 0 && st().keys === 0, "SEL held: neither HOLD nor LOOP, and the notes are let go");
peak(700);
assert.equal(peak(50), 0, "nothing held, no key down: silent");
tap(B.SEL);
for (const key of [4, 7]) { ex.web_keys(1 << key); peak(20); ex.web_keys(0); peak(20); }
assert.ok(st().hold === 1 && st().keys === 2, "SEL: HOLD, and two notes collected anew");
tap(B.SEL);
tap(B.HOME);
assert.ok(st().mode === 1 && peak(200) > 0.02, "another page: it goes on running");
tap(B.ARP);
assert.ok(st().mode === 1 && st().keys === 2, "ARP pressed: its page, still running");
hold(B.ARP, 900);
assert.ok(st().mode === 0 && st().hold === 0, "ARP held: off, and nothing held");
peak(700);
assert.equal(peak(50), 0, "and silent");
peak(700);
assert.equal(peak(50), 0, "and silent");

// SEQ: REC and four keys one after the other fill four steps; PLAY plays them round; PLAY stops
tap(B.SEQ);
assert.equal(st().mode, 2, "SEQ: the sequencer is on");
tap(B.REC); tap(B.REC);
for (const key of [0, 4, 7, 12]) { ex.web_keys(1 << key); peak(30); ex.web_keys(0); peak(30); }
assert.deepEqual([0, 1, 2, 3, 4].map((i) => ex.web_test_step(i)), [1, 1, 1, 1, 0], "four steps recorded");
assert.equal(st().cursor, 4, "the cursor moved on");
tap(B.REC);
peak(700);
assert.equal(peak(50), 0, "stopped: silent");
tap(B.PLAY);
const steps = new Set();
let seqPeak = 0;
for (let k = 0; k < 800; k++) { seqPeak = Math.max(seqPeak, peak(4)); steps.add(st().now); }
assert.ok(seqPeak > 0.02, "PLAY: it sounds");
assert.equal(steps.size, 16, "it goes round all sixteen steps");
{ // playing: the keys of the recorded notes light as they play (keys 0, 4, 7, 12 were recorded)
  const lit = new Set();
  for (let k = 0; k < 800; k++) { peak(2); const m = ex.web_lit_keys(); for (let b = 0; b < 27; b++) if (m >> b & 1) lit.add(b); }
  assert.deepEqual([...lit].sort((a, b) => a - b), [0, 4, 7, 12], "the sequencer lights the key of each note it plays");
}
halt(ex, tap);
peak(700);
assert.equal(peak(50), 0, "PLAY again: stopped and silent");
tap(B.SEQ);
assert.equal(st().mode, 2, "SEQ pressed again: still on");
hold(B.SEQ, 900);
assert.equal(st().mode, 0, "SEQ held: off");

// FX: each effect alone, switched on with SEL, changes the sound and stays in range; DELAY and REVERB ring on
B.FX = 0;
ex.web_enc(EN.PRESET, 1); shot();                 // a fresh, full sound, its own effects off
hold(B.FX, 900); peak(1500);
const energy = (blocks) => { let e = 0, p = 0; for (let b = 0; b < blocks; b++) { ex.web_render(128); for (const x of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) { e += x * x; p = Math.max(p, Math.abs(x)); } } return { e, p }; };
const hit = () => { ex.web_keys(0b10010001); const held = energy(120); ex.web_keys(0); peak(100); const tail = energy(150); peak(1500); return { held, tail }; };
tap(B.FX);
for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
const dry = hit();
const names = ["DIST", "FILTER", "PHASER", "CHORUS", "DELAY", "REVERB"];
for (let f = 0; f < 6; f++) {
  tap(B.SEL);
  const wet = hit();
  tap(B.SEL);
  console.log(`${names[f].padEnd(6)} held ${(wet.held.e / dry.held.e).toFixed(2)}x  tail ${(wet.tail.e / (dry.tail.e + 1e-9)).toFixed(2)}x  peak ${wet.held.p.toFixed(2)}`);
  assert.ok(Number.isFinite(wet.held.e) && wet.held.p < 0.99, `${names[f]}: in range`);
  assert.ok(Math.abs(wet.held.e / dry.held.e - 1) > 0.02 || Math.abs(wet.tail.e / (dry.tail.e + 1e-9) - 1) > 0.05, `${names[f]}: it changes the sound`);
  if (f >= 4) assert.ok(wet.tail.e > dry.tail.e * 1.5, `${names[f]}: it rings on after the keys are up`);
  ex.web_enc(EN.SELECT, 1); peak(8);
}
const again = hit();
assert.ok(Math.abs(again.held.e / dry.held.e - 1) < 0.05, "all off again: the dry sound");
// the FX light: on while any effect is on, on every page; FX held: all effects off
assert.equal(ex.web_lit_buttons() >> B.FX & 1, 1, "on the FX page its button is lit (the page)");
tap(B.HOME);
assert.equal(ex.web_lit_buttons() >> B.FX & 1, 0, "another page, no effect on: FX dark");
tap(B.FX); tap(B.SEL); ex.web_enc(EN.SELECT, -1); peak(8); tap(B.SEL); tap(B.HOME);
assert.equal(ex.web_lit_buttons() >> B.FX & 1, 1, "two effects on: FX lit on HOME too");
hold(B.FX, 900);
ex.web_keys(0b10010001); const cleared = energy(120); ex.web_keys(0); peak(1500);
assert.ok(Math.abs(cleared.e / dry.held.e - 1) < 0.05, "FX held: every effect off, the dry sound");
tap(B.HOME);
assert.equal(ex.web_lit_buttons() >> B.FX & 1, 0, "and FX dark again");

// OCT+ and OCT-: an octave up and down for the keys pressed after it, shown; both: the middle again
B.OCTDN = 12; B.OCTUP = 13;
tap(B.LFO); ex.web_enc(EN.K3, -99); shot();        // no vibrato while measuring octaves
tap(B.EDIT);                                      // the plain sine again: operator 1 alone
for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
ex.web_enc(EN.K1, -40); shot(); ex.web_enc(EN.K1, 1); ex.web_enc(EN.K2, -99); ex.web_enc(EN.K3, 99); ex.web_enc(EN.K4, -20); shot();
ex.web_enc(EN.K4, 7); shot();
for (let op = 1; op < 6; op++) { ex.web_enc(EN.SELECT, 1); shot(); ex.web_enc(EN.K3, -99); shot(); }
tap(B.HOME); peak(400);
const o0 = crossings(0, 345), quiet = shot();
const o1shot = tap(B.OCTUP);
assert.notEqual(o1shot, quiet, "OCT+: the screen shows the octave");
const o1 = crossings(0, 345);
tap(B.OCTDN); tap(B.OCTDN);
const om = crossings(0, 345);
ex.web_buttons(1 << B.OCTDN | 1 << B.OCTUP); peak(10); ex.web_buttons(0); peak(400);
const oz = crossings(0, 345);
console.log(`octave: ${om} / ${o0} / ${o1} crossings a second, both pressed: ${oz}`);
assert.ok(Math.abs(o1 / o0 - 2) < 0.03 && Math.abs(o0 / om - 2) < 0.03 && Math.abs(oz - o0) <= 1, "OCT+ / OCT-: an octave each; both: back");
{ // DIST on the plain sine: it flattens the wave (peak over RMS: 1.41 for a sine, towards 1 for a square)
  const crest = () => {
    let p = 0, e = 0, n = 0;
    ex.web_keys(1); peak(80);
    for (let b = 0; b < 100; b++) { ex.web_render(128); for (const x of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) { p = Math.max(p, Math.abs(x)); e += x * x; n++; } }
    ex.web_keys(0); peak(700);
    return { crest: p / Math.sqrt(e / n), peak: p };
  };
  const clean = crest();
  tap(B.FX);
  for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
  ex.web_enc(EN.K1, 20); ex.web_enc(EN.K2, 40); shot();          // GAIN 60, TONE 100
  tap(B.SEL);
  const driven = crest();
  tap(B.SEL); ex.web_enc(EN.K1, -20); ex.web_enc(EN.K2, -40); shot(); tap(B.HOME);
  console.log(`distortion on a sine: crest ${clean.crest.toFixed(2)} -> ${driven.crest.toFixed(2)}, peak ${clean.peak.toFixed(2)} -> ${driven.peak.toFixed(2)}`);
  assert.ok(clean.crest > 1.35 && driven.crest < 1.2, "DIST squares a sine off");
  assert.ok(driven.peak > clean.peak && driven.peak < clean.peak * 5, "and it comes out louder than one note went in, not wildly");
}
{ // PHASER on the plain sine: as its notches sweep past the note, the note dips and comes back
  const levels = (key) => {
    const out = [];
    ex.web_keys(1 << key); peak(80);
    for (let w = 0; w < 80; w++) { let e = 0, n = 0; for (let b = 0; b < 17; b++) { ex.web_render(128); for (const x of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) { e += x * x; n++; } } out.push(Math.sqrt(e / n)); }
    ex.web_keys(0); peak(700);
    return Math.min(...out) / Math.max(...out);
  };
  const steady = levels(12);
  tap(B.FX);
  for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
  ex.web_enc(EN.SELECT, 1); peak(8); ex.web_enc(EN.SELECT, 1); peak(8);
  ex.web_enc(EN.K1, 30); ex.web_enc(EN.K2, 40); ex.web_enc(EN.K3, 50); shot();   // RATE 60, DEPTH 100, MIX 100
  tap(B.SEL);
  const swept = levels(12);
  tap(B.SEL); ex.web_enc(EN.K1, -30); ex.web_enc(EN.K2, -40); ex.web_enc(EN.K3, -50); shot(); tap(B.HOME);
  console.log(`phaser on a sine: quietest / loudest moment ${steady.toFixed(2)} -> ${swept.toFixed(2)}`);
  assert.ok(steady > 0.7 && swept < steady / 2, "PHASER: its notch passes through the note");
  // FILTER: low pass far below the note takes it away, far above leaves it; high pass the other way round
  const level = (key) => { ex.web_keys(1 << key); peak(80); const p = peak(60); ex.web_keys(0); peak(700); return p; };
  const open = level(12);
  tap(B.FX);
  for (let k = 0; k < 6; k++) { ex.web_enc(EN.SELECT, -1); peak(8); }
  ex.web_enc(EN.SELECT, 1); peak(8);
  ex.web_enc(EN.K2, -70); ex.web_enc(EN.K3, -20); shot();        // low pass, CUTOFF at the bottom (100 Hz), no resonance
  tap(B.SEL);
  const lowShut = level(12);
  ex.web_enc(EN.K2, 99); shot();
  const lowOpen = level(12);
  ex.web_enc(EN.K1, 2); shot();                                   // high pass, CUTOFF at the top
  const highShut = level(12);
  ex.web_enc(EN.K2, -99); shot();
  const highOpen = level(12);
  tap(B.SEL); ex.web_enc(EN.K1, -2); ex.web_enc(EN.K2, 70); ex.web_enc(EN.K3, 20); shot();
  console.log(`filter on a 349 Hz sine: low pass ${(lowShut / open).toFixed(2)} shut, ${(lowOpen / open).toFixed(2)} open; high pass ${(highShut / open).toFixed(2)} shut, ${(highOpen / open).toFixed(2)} open`);
  assert.ok(lowShut < open * 0.3 && lowOpen > open * 0.8, "FILTER low pass: shut below the note, open above it");
  assert.ok(highShut < open * 0.3 && highOpen > open * 0.7, "FILTER high pass: the other way round");
  assert.ok(lowOpen < open * 1.3, "and wide open it is no louder than without (it used to ring out of control up there)");
  // CHORUS: the copy drifting against the note makes the level waver
  ex.web_enc(EN.SELECT, 1); peak(8); ex.web_enc(EN.SELECT, 1); peak(8);
  ex.web_enc(EN.K1, -100); ex.web_enc(EN.K1, 70); ex.web_enc(EN.K2, 100); ex.web_enc(EN.K3, 100); shot();   // RATE 70, DEPTH 100, MIX 100
  tap(B.SEL);
  const wavering = levels(12);
  tap(B.SEL); ex.web_enc(EN.K1, -40); ex.web_enc(EN.K2, -50); ex.web_enc(EN.K3, -50); shot(); tap(B.HOME);
  console.log(`chorus on a sine: quietest / loudest moment ${steady.toFixed(2)} -> ${wavering.toFixed(2)}`);
  assert.ok(wavering < steady * 0.8, "CHORUS: the note wavers");
}
const running = (blocks) => { let n = 0, last = 0; for (let b = 0; b < blocks; b++) { ex.web_render(128); for (const x of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) { if (last <= 0 && x > 0) n++; last = x; } } return n; };
// the octave moves a note that is held, without starting it again; letting go still ends it
{
  ex.web_keys(1); peak(100);
  const h0 = running(345);
  ex.web_buttons(1 << B.OCTUP | 0); peak(10); ex.web_buttons(0);
  const h1 = running(345);
  ex.web_buttons(1 << B.OCTDN); peak(10); ex.web_buttons(0);
  const h2 = running(345);
  ex.web_keys(0); peak(700);
  console.log(`held note: ${h0} crossings, after OCT+ ${h1}, after OCT- ${h2}`);
  assert.ok(Math.abs(h1 / h0 - 2) < 0.05 && Math.abs(h2 - h0) <= 2, "OCT+ / OCT- move the held note");
  assert.equal(peak(50), 0, "key up: the moved note ends");
}
// the octave moves what is already running: the latched arpeggiator, the playing sequencer
tap(B.ARP); tap(B.SEL);                           // HOLD, one note
ex.web_keys(1); peak(30); ex.web_keys(0); peak(200);
const a0 = running(690);
tap(B.OCTUP); peak(200);
const a1 = running(690);
tap(B.OCTDN); hold(B.ARP, 900); peak(700);
console.log(`arpeggiator running: ${a0} crossings, after OCT+ ${a1}`);
assert.ok(Math.abs(a1 / a0 - 2) < 0.1, "OCT+ moves the running arpeggiator an octave up");
tap(B.SEQ); tap(B.PLAY); peak(200);
const s0 = running(1380);
tap(B.OCTUP); peak(200);
const s1 = running(1380);
tap(B.OCTDN); halt(ex, tap); hold(B.SEQ, 900); peak(700);
console.log(`sequencer playing: ${s0} crossings, after OCT+ ${s1}`);
assert.ok(s0 > 20 && Math.abs(s1 / s0 - 2) < 0.1, "OCT+ moves the playing sequencer an octave up");
ex.web_enc(EN.PRESET, 1); shot(); ex.web_enc(EN.PRESET, -1); shot();

// another sound chosen under held keys: the notes of the one before end (they are not carried into the new
// sound's wiring, which howls); the keys sound again when pressed again
{
  tap(B.HOME); ex.web_keys(0); peak(1500);
  ex.web_keys(0b10010001); const held = peak(200);
  assert.ok(held > 0.02, "a chord held sounds");
  ex.web_enc(EN.PRESET, 1); const during = peak(12);
  assert.ok(during <= held * 1.2, `choosing another sound: nothing louder than the chord (${during.toFixed(3)} / ${held.toFixed(3)})`);
  peak(20); assert.equal(ex.web_test_part_live(0), 0, "the old notes are out");
  peak(1800); const after = peak(300);           // (what rings on is the effects' tail)
  assert.ok(after < 0.002, `and the old notes are out, the keys still down (${after.toFixed(4)})`);
  ex.web_keys(0); peak(20); ex.web_keys(0b10010001);
  assert.ok(peak(200) > 0.02, "pressed again: the new sound");
  ex.web_keys(0); ex.web_enc(EN.PRESET, -1); peak(1500);
}

// the battery: its picture follows the level; running low is said once, large; a computer: green
{
  tap(B.HOME); peak(400);
  const full = calm();
  ex.web_test_battery(2, 0); const two = calm();
  ex.web_test_battery(1, 0); const one = calm();
  assert.ok(new Set([full, two, one]).size === 3, "three bars, two, one: three pictures");
  ex.web_test_battery(0, 0); const low = shot();
  assert.notEqual(low, one, "running low: said on the screen");
  peak(1100); const after = shot();
  assert.notEqual(after, low, "and gone again after a moment (the battery's picture goes on blinking)");
  ex.web_test_battery(0, 1); assert.notEqual(calm(), full, "a computer connected: its own picture");
  ex.web_test_battery(3, 0); assert.equal(calm(), full, "full again: as at the start");
}

// SAVE: a built-in instrument keeps its original; the first save makes a user copy, then later saves replace that copy.
B.SAVE = 7;
{
  const slot = () => ex.web_test_slot() & 255, mine = () => ex.web_test_slot() >> 17;
  const down = ms => { ex.web_buttons(1 << B.SAVE); peak(Math.ceil(ms * 44.1 / 128)); };
  const up = () => { ex.web_buttons(0); peak(10); };
  const name = i => String.fromCharCode(...Array.from({ length: 10 }, (_, k) => ex.web_test_name(i, k))).trimEnd();
  tap(B.HOME);
  const home = slot(), factory = calm(), called = name(home);
  assert.ok(home < 128 && mine() === 0, "on a factory sound, none of yours");
  ex.web_enc(EN.K1, 20); ex.web_enc(EN.K2, -7);     // TONE +20, FEED 0
  calm(); const edited = calm();                    // (past the number just turned)
  assert.notEqual(edited, factory, "the edit shows");
  ex.web_enc(EN.PRESET, 1); shot(); ex.web_enc(EN.PRESET, -1);
  assert.equal(calm(), edited, "not saved: another sound and back, the edit is still there");
  assert.equal(ex.web_flash_writes_count(), 0, "nothing stored yet");
  hold(B.SAVE, 300);
  assert.equal(ex.web_flash_writes_count(), 0, "a short press of SAVE stores nothing");
  down(900);
  assert.equal(ex.web_flash_writes_count(), 3, "SAVE held: stored (a new instrument's first save is all of it, then the pieces)");
  const savedHome = slot();
  assert.ok(savedHome >= 128 && mine() === 1, "the first save makes one user copy");
  assert.equal(ex.web_test_tone(home), 0, "the built-in place keeps its original settings");
  assert.equal(ex.web_test_tone(savedHome), 20, "the edit is in the new copy");
  assert.equal(name(savedHome), called.slice(0, 8).trimEnd() + " 2", "the copy has the instrument's name with a number");
  up();
  assert.equal(ex.web_flash_writes_count(), 3, "letting go stores nothing more");
  peak(400);                                        // ("SAVED" off the screen again)
  const saved = calm();
  assert.equal(slot(), savedHome, "the first save leaves the new copy selected");
  ex.web_enc(EN.PRESET, 1); peak(12);
  assert.ok(slot() < 5, "PRESETS wraps from the only copy to instrument 1");
  ex.web_enc(EN.PRESET, -1); peak(12);
  assert.equal(slot(), savedHome, "one click back selects the saved copy");
  assert.equal(calm(), saved, "the copy reloads with its edits");
  ex.web_enc(EN.K1, -30); peak(12);                 // and again, over it
  down(900); up();
  assert.equal(ex.web_test_tone(savedHome), -10, "saved again: the user copy holds the new edit");
  assert.equal(ex.web_test_tone(home), 0, "saving again still leaves the built-in original alone");
  assert.equal(ex.web_flash_writes_count(), 6, "the pieces only, now that the store is in the flash");
  peak(400);
  const left = calm();

  const flash = new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()).slice();
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const fresh = async () => { const e = (await WebAssembly.instantiate(wasm, {})).instance.exports; e._initialize?.(); return e; };
  const pic = e => crypto.createHash("sha1").update(new Uint8Array(e.memory.buffer, e.web_screen(), 240 * 240 * 2)).digest("hex");
  const two = await fresh();
  new Uint8Array(two.memory.buffer, two.web_nor(), two.web_nor_size()).set(flash);
  two.web_boot(); two.web_test_still(1);
  for (let k = 0; k < 900; k++) two.web_render(128);   // (past the start-up screen)
  assert.equal(two.web_test_slot() & 255, savedHome, "after a restart: the saved copy is selected");
  assert.equal(pic(two), left, "and as it was left");
  // SAVE held while switching on: the factory's sounds again, yours gone, and that is stored
  const four = await fresh();
  new Uint8Array(four.memory.buffer, four.web_nor(), four.web_nor_size()).set(flash);
  four.web_buttons(1 << B.SAVE); four.web_boot(); four.web_test_still(1);
  for (let k = 0; k < 620; k++) four.web_render(128);            // 1.8 s with SAVE down
  four.web_buttons(0);
  assert.equal(four.web_flash_writes_count(), 1, "the factory's sounds are stored");
  assert.equal(four.web_test_slot() >> 17, 0, "none of yours");
  for (let k = 0; k < 1200; k++) four.web_render(128);           // (the word in the footer goes)
  const five = await fresh();
  five.web_boot(); five.web_test_still(1);                       // an instrument that never stored anything
  for (let k = 0; k < 1820; k++) five.web_render(128);
  assert.equal(pic(four), pic(five), "and it shows what a new instrument shows");
  // what the version before kept (128 places, a saved sound in the factory's place: here 3 with TONE +20 and
  // 6 with FEED 0, left on 6): the changed sounds move to yours, the factory's are the factory's again
  const six = await fresh();
  new Uint8Array(six.memory.buffer, six.web_nor(), six.web_nor_size()).set(fs.readFileSync(new URL("fixtures/orb1-store.bin", import.meta.url)), 0x97000);
  six.web_boot(); six.web_test_still(1);
  for (let k = 0; k < 900; k++) six.web_render(128);
  assert.equal(six.web_test_slot() >> 17, 2, "the store before: its two saved sounds are yours now");
  assert.equal(six.web_test_slot() & 255, 129, "and it starts on the one it was left on (now 130)");
  assert.equal(six.web_test_tone(128), 20, "129: the first, with its edit");
  assert.equal(six.web_test_tone(2), 0, "3 is an instrument's");
  assert.equal(six.web_flash_writes_count(), 3, "carried over and stored, then the instruments put in the bank's places, and stored");
  const seven = await fresh();
  new Uint8Array(seven.memory.buffer, seven.web_nor(), seven.web_nor_size()).set(new Uint8Array(six.memory.buffer, six.web_nor(), six.web_nor_size()));
  seven.web_boot(); seven.web_test_still(1);
  for (let k = 0; k < 900; k++) seven.web_render(128);
  assert.equal(seven.web_flash_writes_count(), 0, "the next start: nothing to carry over");
  assert.equal(pic(seven), pic(six), "and the same picture");
}

// sounds from a computer (tools/orrery_load.py): heard without storing; a load into your places only when
// every voice arrived and there is room; the factory's places never; wild values do no harm
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
  e._initialize?.(); e.web_boot(); e.web_test_still(1);
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  run(900);
  const slot = () => e.web_test_slot() & 255, mine = () => e.web_test_slot() >> 17;
  const sx = bytes => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(bytes); e.web_sysex(bytes.length); run(12); };
  const HEAD = [0x7D, 0x6F, 0x72, 0x62];
  const voice = (name, fill) => {
    const v = new Array(128).fill(fill ?? 0);
    if (fill === undefined) {
      for (let k = 0; k < 6; k++) { v.splice(k * 17, 8, 99, 99, 99, 60, 99, 99, 99, 0); v[k * 17 + 14] = 90; v[k * 17 + 15] = 2; }
      v.splice(102, 8, 99, 99, 99, 99, 50, 50, 50, 50); v[110] = 31; v[117] = 24;
    }
    for (let k = 0; k < 10; k++) v[118 + k] = (name.padEnd(10))[k].charCodeAt(0);
    return v;
  };
  const cs = v => (-v.reduce((a, b) => a + b, 0)) & 127;
  let seq = 0;
  const begin = () => { seq = 0; sx([...HEAD, 0]); };
  const wait = (v, place) => { sx([...HEAD, 2, seq >> 7, seq & 127, ...(place === undefined ? [0x7F, 0x7F] : [place >> 7, place & 127]), ...v, cs(v)]); seq++; };
  const answer = () => Array.from(new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n()));
  const pic = () => crypto.createHash("sha1").update(new Uint8Array(e.memory.buffer, e.web_screen(), 240 * 240 * 2)).digest("hex");
  const a = voice("TEST A"), b = voice("TEST B"), wild = voice("WILD\x01\x7f", 127);

  { // ENV on a sound whose envelope has a bend (a DX7's two decay steps by way of a level between): DECAY and
    // SUSTAIN move it and keep the bend, also out to the end of their range and back
    const bent = voice("BENT");
    for (let k = 0; k < 6; k++) bent.splice(k * 17, 8, 99, 80, 30, 60, 99, 40, 70, 0);
    sx([...HEAD, 1, ...bent, cs(bent)]);
    const eg = () => Array.from({ length: 8 }, (_, k) => e.web_test_eg(k));
    e.web_buttons(1 << 2); run(12); e.web_buttons(0); run(12);            // ENV
    assert.deepEqual(eg(), [99, 80, 30, 60, 99, 40, 70, 0], "as it came");
    e.web_enc(4, 5); run(12);
    assert.deepEqual(eg(), [99, 75, 25, 60, 99, 40, 70, 0], "DECAY longer: both steps, the second still slower by as much");
    e.web_enc(5, 10); run(12);
    assert.deepEqual(eg(), [99, 75, 25, 60, 99, 50, 80, 0], "SUSTAIN up: the level between goes with it");
    e.web_enc(5, -99); run(12);
    assert.deepEqual(eg().slice(4), [99, 0, 0, 0], "down to nothing");
    e.web_enc(5, 70); run(12);
    assert.deepEqual(eg().slice(4), [99, 40, 70, 0], "and back: the bend is as the sound had it");
    e.web_enc(4, -5); run(12);
    e.web_buttons(1 << 6); run(12); e.web_buttons(0); run(300);         // HOME
  }
  const before = pic();
  sx([...HEAD, 1, ...a, cs(a)]);
  assert.notEqual(pic(), before, "a voice to hear: the screen says it came");
  assert.ok(slot() < 128 && mine() === 0 && e.web_flash_writes_count() === 0, "heard only: nothing stored, the place as it was");
  sx([...HEAD, 1, ...a, (cs(a) + 1) & 127]); // (a wrong check: ignored)

  begin(); wait(a); wait(b); sx([...HEAD, 3, 3]);
  assert.ok(mine() === 0 && e.web_flash_writes_count() === 0, "one voice short at the end: nothing changes");
  begin(); wait(a); wait(b); wait(wild); sx([...HEAD, 3, 3]);
  assert.deepEqual(answer(), [...HEAD, 0x7F, 3, 1, 0, 3, 1, 0, 1, 2], "and the answer says so: 3 loaded, places 129..131");
  assert.equal(mine(), 3, "three voices, all there: three of yours");
  begin(); wait(a); seq = 0; wait(a); assert.deepEqual(answer().slice(5, 9), [2, 1, 0, 1], "a voice sent twice: taken once, and answered");
  seq = 3; wait(b); assert.deepEqual(answer().slice(5, 9), [2, 0, 0, 1], "a voice out of turn: not taken");
  sx([...HEAD, 6]); assert.deepEqual(answer().slice(5, 11), [6, 1, 0, 3, 1, 0], "asked how things are: 3 of yours, playing 129");
  assert.equal(slot(), 128, "and the first of them plays (129)");
  assert.equal(e.web_flash_writes_count(), 1, "stored once");
  assert.equal(e.web_test_tone(0), 0, "the factory's first place is the factory's");
  e.web_enc(2, 1); run(12); e.web_enc(2, 1); run(12);
  assert.equal(slot(), 130, "the wild one is there too (131)");
  e.web_keys(0b10010001); run(700); e.web_keys(0); run(700);   // and playing it harms nothing
  e.web_enc(2, 1); run(12);
  assert.equal(slot(), 0, "after it: round to the first");
  begin(); wait(b, 129); sx([...HEAD, 3, 1]);
  assert.ok(mine() === 3 && slot() === 129, "a voice for a place by its number: there (130), in place of what was");
  { // a voice with the sound's own settings: TONE, the effects that are on, their values (out of range: brought in)
    const x = [64 + 20, 64, 64 - 10, 0b001100, ...Array(18).fill(40)]; x[4 + 2 * 3] = 14; x[4 + 5 * 3] = 9;
    begin(); sx([...HEAD, 7, 0, 0, 1, 3, ...a, cs(a), ...x, cs(x)]); sx([...HEAD, 3, 1]);
    assert.ok(e.web_test_tone(131) === 20 && (e.web_test_fx(131, 6) & 255) === 0b001100, "its TONE and its effects on (phaser, chorus)");
    assert.ok(e.web_test_fx(131, 6) >> 8 === 14 && e.web_test_fx(131, 15) >> 8 === 2, "their values, a type kept to 0..2");
    // a place read back (for a backup): what was put there, in the form it can be sent again
    sx([...HEAD, 8, 1, 3]);
    const kept = x.slice(); kept[4 + 1 * 3] = 2; kept[4 + 5 * 3] = 2;   // (FILTER's and REVERB's types: 0..2)
    assert.deepEqual(answer(), [...HEAD, 0x7E, 1, 3, 1, ...a, cs(a), ...kept, cs(kept)], "read back: the voice and its settings");
    sx([...HEAD, 8, 1, 100]); assert.deepEqual(answer(), [...HEAD, 0x7E, 1, 100, 0], "an empty place: said so");
    for (let k = 0; k < 105; k++) { // the instruments' sounds too, every one: read, sent to another place, read again: the same to the byte
      sx([...HEAD, 8, 0, k]); const got = answer();
      assert.ok(got.length === 160 && got[7] === 1, "a factory place read");
      { // and every value is in a DX7 voice's range, whatever the bank the factory's sounds come from holds
        const v = got.slice(8, 136), over = [];
        for (let op = 0; op < 6; op++) { for (let j = 0; j < 11; j++) if (v[op * 17 + j] > 99) over.push(op * 17 + j); if (v[op * 17 + 12] >> 3 > 14) over.push(op * 17 + 12); for (const j of [14, 16]) if (v[op * 17 + j] > 99) over.push(op * 17 + j); }
        for (const j of [102, 103, 104, 105, 106, 107, 108, 109, 112, 113, 114, 115]) if (v[j] > 99) over.push(j);
        assert.deepEqual(over, [], `factory sound ${k + 1}: nothing out of range`);
      }
      begin(); sx([...HEAD, 7, 0, 0, 1, 90, ...got.slice(8)]); sx([...HEAD, 3, 1]);
      sx([...HEAD, 8, 1, 90]); assert.deepEqual(answer().slice(8), got.slice(8), `factory sound ${k + 1}: the same after the round`);
      sx([...HEAD, 5, 1, 90]);
    }
    begin(); sx([...HEAD, 7, 0, 0, 1, 3, ...a, cs(a), ...x, (cs(x) + 1) & 127]);
    assert.deepEqual(answer().slice(5, 9), [7, 0, 0, 0], "a wrong check on the settings: not taken");
    sx([...HEAD, 5, 1, 3]);
  }
  sx([...HEAD, 5, 1, 1]); assert.ok(mine() === 2 && slot() === 0, "a place emptied: one fewer, and off it");
  const nm = i => String.fromCharCode(...Array.from({ length: 10 }, (_, k) => e.web_test_name(i, k))).trimEnd();
  const was = nm(3);
  begin(); wait(b, 3); sx([...HEAD, 3, 1]);
  assert.ok(nm(3) === "TEST B" && slot() === 3 && mine() === 2, "a voice for one of the first 128: it replaces the factory's (4)");
  sx([...HEAD, 5, 0, 3]);
  assert.ok(nm(3) === was && mine() === 2, "that place as at first: the factory's sound is back");
  begin(); for (let k = 0; k < 127; k++) wait(a); sx([...HEAD, 3, 127]);
  assert.equal(mine(), 2, "more voices than empty places: nothing changes");
  begin(); for (let k = 0; k < 126; k++) wait(a); sx([...HEAD, 3, 126]);
  assert.equal(mine(), 128, "exactly as many as there is room: all 128 of yours full");
  { // the patterns and the instrument's settings: read, set, stored, and there after a restart (for a backup)
    const pat = []; for (let k = 0; k < 16; k++) pat.push(k % 3 ? 1 : 2, k === 5 ? 1 : 0, 48 + k, 60, 0, 0); pat.push(16);
    sx([...HEAD, 9, 3]); const empty = answer();
    assert.ok(empty.length === 6 + 97 + 1 && empty[5] === 3 && empty[6 + 96] === 16, "a pattern read: 97 bytes, a new one 16 steps long");
    sx([...HEAD, 0x0A, 3, ...pat, cs(pat)]); assert.deepEqual(answer().slice(5, 7), [0x0A, 1], "a pattern set: taken");
    sx([...HEAD, 9, 3]); assert.deepEqual(answer(), [...HEAD, 0x7D, 3, ...pat, cs(pat)], "and read back as it was set");
    sx([...HEAD, 0x0A, 3, ...pat, (cs(pat) + 1) & 127]); assert.deepEqual(answer().slice(5, 7), [0x0A, 0], "a wrong check: not taken");
    const set = [0, 96, 60, 30, 64 + 5, 2, 3, 4, 80, 1, 55], wild = [2, 127, 127, 127, 127, 2, 9, 4, 127, 1, 0];
    sx([...HEAD, 0x0A, 0x7F, ...set, cs(set)]); sx([...HEAD, 9, 0x7F]);
    assert.deepEqual(answer(), [...HEAD, 0x7D, 0x7F, ...set, cs(set)], "the settings set and read back: tempo 96, swing 60, glide 30, transp +5 ..");
    sx([...HEAD, 0x0A, 0x7F, ...wild, cs(wild)]); sx([...HEAD, 9, 0x7F]);
    const tame = answer().slice(6, 17);
    assert.deepEqual(tame, [2, 44, 75, 99, 64 + 12, 2, 4, 4, 100, 1, 20], "out of range: brought in (tempo 300, swing 75, glide 99, transp +12, gates 100 and 20)");
    sx([...HEAD, 0x0A, 0x7F, ...set, cs(set)]);
    const w0 = e.web_flash_writes_count();
    sx([...HEAD, 0x0B]); assert.ok(answer()[6] === 1 && e.web_flash_writes_count() === w0 + 2, "stored: the settings' piece and the tracks'");
    const two = (await WebAssembly.instantiate(wasm, {})).instance.exports; two._initialize?.();
    new Uint8Array(two.memory.buffer, two.web_nor(), two.web_nor_size()).set(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()));
    two.web_boot(); two.web_test_still(1); for (let k = 0; k < 900; k++) two.web_render(128);
    const ask2 = m => { new Uint8Array(two.memory.buffer, two.web_sysex_buf(), 640).set(m); two.web_sysex(m.length); return Array.from(new Uint8Array(two.memory.buffer, two.web_sysex_reply(), two.web_sysex_reply_n())); };
    assert.deepEqual(ask2([...HEAD, 9, 3]).slice(6, 6 + 97), [...pat.slice(0, 96), 8], "after a restart: the pattern (8 steps now: the settings made the rate 1/8, in a one-bar loop)");
    assert.deepEqual(ask2([...HEAD, 9, 0x7F]).slice(6, 17), set, "and the settings");
  }
  { // SAVE with every place of yours taken: a built-in instrument stays unchanged when no copy can be made
    const nm = i => String.fromCharCode(...Array.from({ length: 10 }, (_, k) => e.web_test_name(i, k))).trimEnd();
    e.web_midi(0xB0, 0, 0); e.web_midi(0xC0, 5, 0); run(12);
    const writes = e.web_flash_writes_count(), five = nm(5), six = nm(6), tone = e.web_test_tone(5), had = mine();
    e.web_enc(3, 9); run(12);
    e.web_buttons(1 << 7); run(320); e.web_buttons(0); run(12);
    assert.ok(e.web_flash_writes_count() === writes && slot() === 5, "SAVE held: no space, still on place 6");
    assert.equal(e.web_test_tone(5), tone, "the built-in stays as it came");
    assert.ok(nm(5) === five && nm(6) === six && mine() === had, "nothing was changed");
  }
}

hold(B.FX, 900); tap(B.HOME); peak(2500);         // (from here on a sound without its effects: silence is silence)
// MIDI out: a key sends its note on and off; a note that comes in over MIDI is not sent out again
{
  const n0 = ex.web_test_midi_count();
  ex.web_keys(1 << 3); peak(20);
  assert.equal(ex.web_test_midi_count(), n0 + 1, "a key down: one message out");
  assert.equal(ex.web_test_midi_last() >> 16, 0x90, "a note on");
  const note = ex.web_test_midi_last() >> 8 & 127;
  ex.web_keys(0); peak(20);
  assert.equal(ex.web_test_midi_last(), 0x80 << 16 | note << 8, "the key up: that note off");
  ex.web_midi(0x90, 60, 100); peak(20); ex.web_midi(0x80, 60, 0); peak(700);
  assert.equal(ex.web_test_midi_count(), n0 + 2, "a note in over MIDI is played, not sent back");
  tap(B.ARP); ex.web_keys(0b10001); peak(300); ex.web_keys(0); peak(700);
  assert.ok(ex.web_test_midi_count() > n0 + 6, "the arpeggiator's notes go out too");
  hold(B.ARP, 900);
}

// SEQ, stopped: REC held empties the pattern and leaves it ready to record
{
  tap(B.SEQ); tap(B.REC); tap(B.REC);
  for (const key of [2, 5]) { ex.web_keys(1 << key); peak(30); ex.web_keys(0); peak(30); }
  tap(B.REC);
  const filled = [0, 1, 2, 3, 4, 5, 6, 7].filter((i) => ex.web_test_step(i)).length;
  assert.ok(filled >= 2, "steps recorded");
  hold(B.REC, 900);
  assert.equal([...Array(16).keys()].filter((i) => ex.web_test_step(i)).length, 0, "REC held: the pattern is empty");
  assert.ok(st().rec === 1 && st().cursor === 0, "and it records again from the first step");
  tap(B.REC); tap(B.REC); hold(B.SEQ, 900);
}
// SEQ, REC once: it waits, the first key starts the loop and is its first note; what is played after lands in
// the steps as they pass. PLAY stops it and the keys only play again. REC twice: STEP, key by key, standing still
{
  const steps = () => [...Array(16).keys()].filter((i) => ex.web_test_step(i));
  const press = (key, blocks) => { ex.web_keys(1 << key); peak(blocks); ex.web_keys(0); peak(blocks); };
  tap(B.SEQ); hold(B.REC, 900);                              // an empty track
  assert.equal(ex.web_test_rec(), 1, "REC held: cleared, and REC");
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
  assert.equal(ex.web_test_rec(), 2, "REC again: STEP");
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
  assert.equal(ex.web_test_rec(), 0, "and again: off");
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(60);
  assert.ok(ex.web_test_rec() === 1 && st().playing === 0, "REC once: recording, and waiting for a key");
  assert.ok((ex.web_lit_buttons() >> 15 & 1) === 1 && (ex.web_lit_buttons() >> B.PLAY & 1) === 0, "waiting: PLAY's green light breathes");
  press(3, 20);
  assert.equal(st().playing, 1, "the first key starts the loop");
  assert.deepEqual(steps(), [0], "and is its first step");
  { // PLAY's two lights while the loop runs: green, and with the red one (amber) at the start of the bar
    let green = 0, amber = 0, red = 0;
    for (let k = 0; k < 689; k++) { ex.web_render(128); const l = ex.web_lit_buttons(), g = l >> 14 & 1, r = l >> B.PLAY & 1; green += g; amber += g & r; red += r & ~g & 1; }
    assert.ok(green > 500 && green < 640, "a bar: green most of it, dark for a blink a beat (" + green + " of 689)");
    assert.ok(amber > 25 && amber < 60 && red === 0, "and amber for the first quarter of its first beat (" + amber + ")");
  }
  peak(150); press(7, 20);
  assert.ok(steps().length === 2 && steps()[1] > 1, "a key played later: in a later step (" + steps() + ")");
  peak(400);
  assert.equal(steps().length, 2, "the loop went round: the two notes are kept");
  halt(ex, tap);
  assert.ok(st().playing === 0 && ex.web_test_rec() === 0, "PLAY: stopped, and not recording");
  peak(80);
  assert.ok((ex.web_lit_buttons() >> B.PLAY & 1) === 1 && (ex.web_lit_buttons() >> 14 & 1) === 0, "stopped with a loop recorded: PLAY's red light");
  press(5, 20);
  assert.ok(st().playing === 0 && steps().length === 2, "a key now only plays");
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
  assert.equal(ex.web_test_rec(), 2, "REC twice: STEP");
  ex.web_enc(3, 5); peak(40);
  press(9, 20);
  assert.ok(st().playing === 0 && steps().length === 3, "STEP: a key goes into the cursor's step, the loop stands still");
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
  hold(B.REC, 900);                                          // empty, and REC
  peak(900);                                                 // (the notes played above: died away)
  tap(B.PLAY);
  const click = peak(200);
  assert.ok(click > 0.01 && click < 0.2, "recording an empty loop: the beat is heard, quietly (" + click.toFixed(3) + ")");
  ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(40);
  assert.equal(ex.web_test_rec(), 0, "REC while it plays: off");
  assert.equal(peak(300), 0, "not recording: no click");
  halt(ex, tap);
  // a key held while the loop is recorded: its note lasts as long as it was held, whatever GATE is; GATE then
  // makes all of them shorter or longer together; a step entered by hand lasts one step
  {
    const sounding = (blocks) => { let n = 0; for (let k = 0; k < blocks; k++) { ex.web_render(128); if (ex.web_test_sounding(0)) n++; } return n; };
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);   // REC, waiting
    ex.web_keys(1 << 3); peak(172); ex.web_keys(0); peak(20);         // held for a beat (120 a minute: 172 blocks)
    const long = ex.web_test_step_len(0);
    console.log("a note held a beat: " + long + " steps long at GATE " + ex.web_test_gate());
    assert.ok(Math.abs(long * ex.web_test_gate() / 100 - 4) <= 0.5, "held a beat of sixteenths: sounds four steps");
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);   // recording off, it plays on
    peak(689 - 172 - 60);                                             // to the loop's start
    const once = sounding(689);
    assert.ok(Math.abs(once - 172) < 25, "played back: as long as it was held (" + once + " blocks of 172)");
    ex.web_enc(5, -25); peak(40);
    const short = sounding(689);
    assert.ok(short < once * 0.65 && short > once * 0.35, "GATE halved: half as long (" + short + ")");
    ex.web_enc(5, 25); peak(40);
    halt(ex, tap);
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);   // STEP
    ex.web_enc(3, 8); peak(60);
    ex.web_keys(1 << 5); peak(172); ex.web_keys(0); peak(20);
    assert.ok(ex.web_test_step(8) === 1 && ex.web_test_step_len(8) === 1, "STEP: however long the key is held, one step");
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
    hold(B.REC, 900);
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
    ex.web_buttons(1 << 11); peak(10); ex.web_buttons(0); peak(10);
    assert.equal(ex.web_test_rec(), 0, "left empty and off");
  }
  hold(B.SEQ, 900);
}
// SEQ: SEL held and REC takes back the last recording on the picked track (again: brings it back), and an
// emptied track; SEL held and SELECT copies the picked track onto the next one and goes there
{
  const steps = () => [...Array(16).keys()].filter((i) => ex.web_test_step(i));
  const press = (b) => { ex.web_buttons(1 << b); peak(10); ex.web_buttons(0); peak(10); };
  const with_sel = (b) => { ex.web_buttons(1 << 1); peak(10); ex.web_buttons(1 << 1 | 1 << b); peak(10); ex.web_buttons(1 << 1); peak(10); ex.web_buttons(0); peak(10); };
  const k = (key) => { ex.web_keys(1 << key); peak(20); ex.web_keys(0); peak(20); };
  tap(B.SEQ); hold(B.REC, 900); press(11);                   // an empty track, STEP
  k(3); k(5); press(11);
  assert.deepEqual(steps(), [0, 1], "two steps entered");
  press(11); press(11); k(7); press(11);                     // a second recording: one more
  assert.deepEqual(steps(), [0, 1, 2], "and a third in a second recording");
  with_sel(11);
  assert.deepEqual(steps(), [0, 1], "SEL + REC: the second recording is taken back");
  assert.equal(ex.web_test_rec(), 0, "and REC is as it was");
  with_sel(11);
  assert.deepEqual(steps(), [0, 1, 2], "again: it is back");
  hold(B.REC, 900);
  assert.deepEqual(steps(), [], "REC held: empty");
  with_sel(11);
  assert.deepEqual(steps(), [0, 1, 2], "SEL + REC: the emptied track is back");
  while (ex.web_test_rec()) press(11);
  ex.web_buttons(1 << 1); peak(10); ex.web_enc(0, 1); peak(40); ex.web_buttons(0); peak(10);
  assert.equal(ex.web_test_picked(), 1, "SEL + SELECT: on to the next track");
  assert.deepEqual(steps(), [0, 1, 2], "with the first one's notes");
  with_sel(11);
  assert.deepEqual(steps(), [], "SEL + REC there: the copy is taken back");
  ex.web_enc(0, -1); peak(40);
  assert.ok(ex.web_test_picked() === 0 && steps().length === 3, "the first track kept its notes");
  with_sel(11);
  assert.deepEqual(steps(), [0, 1, 2], "SEL + REC on another track than the one it was about: nothing");
  hold(B.REC, 900); while (ex.web_test_rec()) press(11);
  hold(B.SEQ, 900);
}
// the lights' levels under lit: a glow on the buttons, OCT's side, SAVE breathing while something is not stored
{
  const SAVE = 7, OCTDN = 12, OCTUP = 13;
  const mid = () => ex.web_lit_level(0) | 0, glow = () => ex.web_lit_level(2) | ex.web_lit_level(0), breath = () => ex.web_lit_level(4);
  { const at = ex.web_test_slot() & 255; ex.web_midi(0xC0, 49, 0); peak(90); ex.web_midi(0xC0, at, 0); peak(90); }   // (the sound as its place has it, effects and all)
  tap(B.SEQ); peak(60);
  peak(1500);
  assert.equal(breath() >> SAVE & 1, 0, "tracks changed: they keep themselves, SAVE has nothing to say");
  hold(SAVE, 900); hold(B.SEQ, 900);                         // the tracks stored as they are, the sequencer off
  tap(B.HOME); peak(100);
  assert.equal(ex.web_lit_level(2) >> B.FX & 1 || ex.web_lit_buttons() >> B.FX & 1, 1, "a button not lit glows");
  assert.equal((ex.web_lit_level(2) | ex.web_lit_level(0)) >> B.REC & 1, 0, "REC does not glow (its red would say something)");
  for (let p = 0; p < 105; p++) {
    ex.web_midi(0xC0, p, 0); peak(90);
    assert.equal(breath() >> SAVE & 1, 0, "place " + (p + 1) + " as it was loaded: nothing to save, SAVE does not breathe");
  }
  ex.web_midi(0xC0, 0, 0); peak(90);
  ex.web_enc(3, 5); peak(90);
  assert.equal(breath() >> SAVE & 1, 1, "a value turned: SAVE breathes");
  ex.web_enc(3, -5); peak(90);
  assert.equal(breath() >> SAVE & 1, 0, "turned back: it is the stored sound again");
  ex.web_enc(3, 5); peak(90);
  hold(SAVE, 900); peak(90);
  assert.equal(breath() >> SAVE & 1, 0, "saved: SAVE is still");
  ex.web_enc(3, -5); peak(90); hold(SAVE, 900); peak(90);       // (as it was)
  tap(OCTUP); peak(20);
  assert.ok((mid() >> OCTUP & 1) === 1 && (ex.web_lit_buttons() >> OCTUP & 1) === 0, "an octave up: OCT+ at the mid level");
  tap(OCTUP); peak(20);
  assert.equal(ex.web_lit_buttons() >> OCTUP & 1, 1, "two up: lit");
  tap(OCTDN); tap(OCTDN); tap(OCTDN); peak(20);
  assert.ok((mid() >> OCTDN & 1) === 1 && ((mid() | ex.web_lit_buttons()) >> OCTUP & 1) === 0, "one down: OCT- at the mid level, OCT+ not");
  tap(OCTUP); peak(20);
  assert.equal((mid() | ex.web_lit_buttons()) >> OCTDN & 1, 0, "the middle: neither");
}
// program change over MIDI picks a sound; bank select (CC 0 or CC 32) reaches the places 129..256
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
  e._initialize?.(); e.web_boot(); e.web_test_still(1);
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  run(900);
  const slot = () => e.web_test_slot() & 255;
  e.web_midi(0xC0, 5, 0); run(20);
  assert.equal(slot(), 5, "program change 5: place 6");
  e.web_midi(0xC3, 99, 0); run(20);
  assert.equal(slot(), 99, "on any channel: place 100");
  e.web_midi(0xC0, 105, 0); run(20);
  assert.equal(slot(), 99, "an empty place: the sound stays");
  e.web_midi(0xB0, 0, 1); e.web_midi(0xC0, 0, 0); run(20);
  assert.equal(slot(), 99, "bank 1, an empty place: the sound stays");
  e.web_midi(0xB0, 0, 0); e.web_midi(0xC0, 9, 0); run(20);
  {                                                          // a sound into place 129, as a computer puts it there: place 10's
    const sx = bytes => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(bytes); e.web_sysex(bytes.length); run(12); };
    const HEAD = [0x7D, 0x6F, 0x72, 0x62];
    sx([...HEAD, 8, 0, 9]);
    const got = [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n())];
    sx([...HEAD, 0]); sx([...HEAD, 7, 0, 0, 1, 0, ...got.slice(8, 8 + 129 + 23)]); sx([...HEAD, 3, 1]);
  }
  assert.equal(slot(), 128, "a sound loaded into place 129, and playing");
  e.web_midi(0xC0, 3, 0); run(20);
  assert.equal(slot(), 3, "bank 0 still: place 4");
  e.web_midi(0xB0, 0, 1); e.web_midi(0xB0, 32, 0); e.web_midi(0xC0, 0, 0); run(20);
  assert.equal(slot(), 128, "bank 1 as a DAW sends it, CC 0 = 1 then CC 32 = 0: place 129");
  e.web_midi(0xB0, 0, 0); e.web_midi(0xC0, 3, 0); run(20);
  e.web_midi(0xB0, 32, 1); e.web_midi(0xC0, 0, 0); run(20);
  assert.equal(slot(), 128, "bank 1 by CC 32, program 0: place 129");
  e.web_midi(0xC0, 1, 0); run(20);
  assert.equal(slot(), 128, "the bank is kept: program 1 is the empty place 130, the sound stays");
  e.web_midi(0xB0, 0, 2); e.web_midi(0xC0, 0, 0); run(20);
  assert.equal(slot(), 128, "a bank there is none of: the sound stays");
  e.web_midi(0xB0, 0, 0); e.web_midi(0xB0, 32, 0); e.web_midi(0xC0, 0, 0); run(20);
  assert.equal(slot(), 0, "bank 0 again: place 1");
  e.web_midi(0x90, 60, 100); run(20); e.web_midi(0x80, 60, 0); run(20);   // (notes as before)
  // PRESETS on the FM-1 sends the place out: bank select (CC 0, CC 32), then the program change
  const n0 = e.web_test_midi_count();
  e.web_midi(0xC0, 91, 0); run(20);
  assert.equal(e.web_test_midi_count(), n0, "a program change that came in is not sent back");
  e.web_enc(2, 1); run(20);
  assert.equal(slot(), 99, "PRESETS up: Space, in the version it was last in (place 100)");
  assert.equal(e.web_test_midi_count(), n0 + 3, "three messages out");
  assert.equal(e.web_test_midi_last(), 0xC0 << 16 | 99 << 8, "the last one: program 99");
  e.web_enc(2, 1); run(20);
  assert.equal(slot(), 100, "FM kit before the user bank");
  assert.equal(e.web_test_midi_last(), 0xC0 << 16 | 100 << 8, "program 100 selects the kit");
  e.web_enc(2, 1); run(20);
  assert.equal(slot(), 128, "PRESETS up again: place 129");
  assert.equal(e.web_test_midi_last(), 0xC0 << 16 | 0 << 8, "program 0 (in bank 1)");
}
// parts: a track's notes sound with the track's own patch and play on when the keys' sound is changed
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
  e._initialize?.(); e.web_boot(); e.web_test_still(1);
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  // what sounds over n blocks: how loud at most, and how often the left side crosses zero (the pitch and timbre)
  const hear = n => {
    let peak = 0, cross = 0, was = 0;
    for (let k = 0; k < n; k++) {
      e.web_render(128);
      for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) {
        peak = Math.max(peak, Math.abs(x));
        if (was <= 0 && x > 0) cross++;
        if (x) was = x;
      }
    }
    return { peak, cross };
  };
  run(900);
  const slot = () => e.web_test_slot() & 255, live = part => e.web_test_part_live(part);
  e.web_test_track(1, 0);                                   // track 1: the sound of place 1
  e.web_test_part_note(1, 60, 100);
  const a = hear(150);
  assert.ok(a.peak > 0.01, "a track's note sounds");
  assert.equal(live(1), 1, "one note of track 1");
  assert.equal(live(0), 0, "none of the keys'");
  e.web_keys(1 << 3); run(30);                              // a key: a note of the keys' sound beside it
  assert.equal(live(0), 1, "a key down: one note of the keys'");
  assert.equal(live(1), 1, "the track's goes on");
  e.web_midi(0xC0, 40, 0); run(30);                         // another sound for the keys
  assert.equal(slot(), 40, "program change: place 41");
  assert.equal(live(0), 0, "the keys' note ended with its sound");
  assert.equal(live(1), 1, "the track's note plays on, in its own sound");
  e.web_keys(0); run(10);
  e.web_test_part_note(1, 60, 0); run(4000);
  assert.equal(live(1), 0, "let go: it rings out and ends");
  // the same note in two parts is two notes, let go one by one
  e.web_test_part_note(1, 64, 100); e.web_test_part_note(2, 64, 100); run(10);
  assert.ok(live(1) === 1 && live(2) === 1, "the same note in two tracks: two notes");
  e.web_test_part_note(1, 64, 0); run(4000);
  assert.ok(live(1) === 0 && live(2) === 1, "track 1's let go: track 2's still held");
  e.web_test_part_note(2, 64, 0); run(4000);
  // a track sounds like its own patch, whatever the keys' is: the same note, two different sounds
  e.web_test_track(1, 0); e.web_test_part_note(1, 48, 100); const s1 = hear(200); e.web_test_part_note(1, 48, 0); run(4000);
  e.web_test_track(1, 30); e.web_test_part_note(1, 48, 100); const s2 = hear(200); e.web_test_part_note(1, 48, 0); run(4000);
  assert.ok(s1.peak > 0.01 && s2.peak > 0.01, "both sound");
  assert.ok(Math.abs(s1.cross - s2.cross) > 3 || Math.abs(s1.peak - s2.peak) > 0.02 * Math.max(s1.peak, s2.peak),
            `another patch for the track: another sound (${s1.cross}/${s1.peak.toFixed(3)} against ${s2.cross}/${s2.peak.toFixed(3)})`);
  // with all twelve notes taken by a track, a key still gets one: the oldest gives way
  for (let n = 0; n < 12; n++) e.web_test_part_note(2, 40 + n, 100);
  run(10);
  assert.equal(live(2), 12, "twelve notes of a track");
  e.web_keys(1 << 5); run(10);
  assert.ok(live(0) === 1 && live(2) === 11, "a key down: one of them gives way");
  e.web_keys(0);
}
// the sequencer's four tracks: the picked one is the instrument in the hands, a track left keeps its sound
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
  e._initialize?.(); e.web_boot(); e.web_test_still(1);
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  const tap = b => { e.web_buttons(1 << b); run(30); e.web_buttons(0); run(30); };
  const key = k => { e.web_keys(1 << k); run(30); e.web_keys(0); run(30); };
  const slot = () => e.web_test_slot() & 255, live = part => e.web_test_part_live(part);
  // the most notes of each part sounding at once over n blocks
  const most = n => { const m = [0, 0, 0, 0, 0]; for (let k = 0; k < n; k++) { e.web_render(128); for (let p = 0; p < 5; p++) m[p] = Math.max(m[p], live(p)); } return m; };
  const SEL = 1, SEQ = 9, PLAY = 10, REC = 11, KNOB1 = 3, SELECT = 0;
  run(900);
  e.web_midi(0xC0, 10, 0); run(30);
  tap(SEQ); tap(REC); tap(REC);
  key(3); key(7); key(10);                                  // track 1: three steps, with the sound of place 11
  assert.equal(e.web_test_step(0) + e.web_test_step(1) + e.web_test_step(2), 3, "three steps recorded on track 1");
  tap(REC);
  e.web_enc(SELECT, 1); run(30);                             // on to track 2: empty, so the sound stays in the hands
  assert.equal(slot(), 10, "an empty track picked: the sound stays");
  assert.equal(e.web_test_step(0), 0, "track 2 is empty");
  e.web_midi(0xC0, 40, 0); run(30);                         // another sound for it
  assert.equal(slot(), 40, "PRESETS on track 2: place 41");
  tap(REC); tap(REC); key(5); key(12); tap(REC);
  assert.equal(e.web_test_step(0) + e.web_test_step(1), 2, "two steps recorded on track 2");
  tap(PLAY);
  let m = most(700);
  assert.ok(m[1] > 0, "playing: track 1 sounds on in the sound it kept (its own part)");
  assert.ok(m[0] > 0, "and track 2, the picked one, as the keys do");
  assert.ok(m[2] === 0, "track 2 has no part of its own while it is picked");
  e.web_midi(0xC0, 41, 0); run(30);                         // the picked track changes instrument while it plays
  assert.equal(slot(), 41, "another sound for the picked track");
  m = most(700);
  assert.ok(m[1] > 0 && m[0] > 0, "both go on, track 1 untouched by it");
  e.web_enc(SELECT, -1); run(30);                            // back to track 1: its sound comes back into the hands
  assert.equal(slot(), 10, "track 1 picked again: its sound is the keys' again");
  run(400);
  m = most(700);
  assert.ok(m[2] > 0, "track 2, left, now plays in the sound it had (place 42)");
  assert.ok(m[0] > 0, "track 1 as the keys do");
  assert.ok(m[1] === 0, "and no longer in a part of its own");
  tap(SEL); run(400);                                       // SEL while playing: the picked track silent
  m = most(700);
  assert.ok(m[0] === 0 && m[2] > 0, "track 1 silent, track 2 plays on");
  tap(SEL);
  m = most(700);
  assert.ok(m[0] > 0, "and back");
  halt(e, tap); run(4000);
  assert.ok(live(0) + live(1) + live(2) === 0, "stopped: nothing left sounding");
  // REC held empties the picked track while the others play on: recording a second track, and starting it again
  tap(PLAY); run(200);
  e.web_enc(SELECT, 1); run(30);                            // track 2, with its two notes
  assert.ok(e.web_test_step(0) + e.web_test_step(1) === 2, "track 2 has its notes");
  e.web_buttons(1 << REC); run(300); e.web_buttons(0); run(30);
  let left = 0; for (let k = 0; k < 16; k++) left += e.web_test_step(k);
  assert.equal(left, 0, "REC held while playing: track 2 is empty");
  e.web_enc(SELECT, -1); run(30);
  assert.equal(e.web_test_step(0) + e.web_test_step(1) + e.web_test_step(2), 3, "track 1 still has its three");
  m = most(700);
  assert.ok(m[0] > 0, "and plays on");
  // a rate turned while it plays: the tracks stay on the same beat of the loop (one clock for all of them)
  for (const turn of [1, 1, -3, 2, -1, 1]) {
    run(37); e.web_enc(4, turn); run(53);
    for (let k = 0; k < 40; k++) {
      run(7);
      const beats = [0, 1, 2, 3].map(t => e.web_test_beat(t));
      assert.ok(beats.every(x => x === beats[0]), "the tracks on one beat after a rate was turned: " + beats);
    }
  }
  e.web_enc(4, -1); run(30);
  tap(REC); halt(e, tap); run(2000);                           // (REC held left recording on: off again)
  // the loop longer: both tracks in it still
  e.web_enc(6, 1); run(30);
  tap(PLAY);
  m = most(1400);
  assert.ok(m[0] > 0 && m[2] === 0, "two bars: track 1 plays, track 2 (emptied) is silent");
  halt(e, tap);
}
// the tracks' sounds are stored: back after a restart; a store from before them has none; in a backup and out of one
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    return e;
  };
  const tools = (e) => {
    const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
    return {
      run,
      tap: b => { e.web_buttons(1 << b); run(30); e.web_buttons(0); run(30); },
      key: k => { e.web_keys(1 << k); run(30); e.web_keys(0); run(30); },
      slot: () => e.web_test_slot() & 255,
      most: n => { const m = [0, 0, 0, 0, 0]; for (let k = 0; k < n; k++) { e.web_render(128); for (let p = 0; p < 5; p++) m[p] = Math.max(m[p], e.web_test_part_live(p)); } return m; },
      sx: bytes => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(bytes); e.web_sysex(bytes.length); run(12); },
      reply: () => { const n = e.web_sysex_reply_n(); return [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), n)]; },
      nor: () => new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice(),
    };
  };
  const HEAD = [0x7D, 0x6F, 0x72, 0x62], SEQ = 9, PLAY = 10, REC = 11, SAVE = 7, KNOB1 = 3, SELECT = 0;
  const one = await boot(), a = tools(one);
  a.run(900);
  const before = a.nor();                                   // (a store from before the tracks had sounds: the factory's)
  one.web_midi(0xC0, 10, 0); a.run(30);
  a.tap(SEQ); a.tap(REC); a.tap(REC); a.key(3); a.key(7); a.tap(REC);   // track 1 with the sound of place 11
  one.web_enc(SELECT, 1); a.run(30);
  one.web_midi(0xC0, 40, 0); a.run(30);                     // track 2, picked, with place 41
  a.tap(REC); a.tap(REC); a.key(5); a.tap(REC);
  a.sx([...HEAD, 9, 0x40]);                                 // track 1's kept sound, as a backup reads it
  const kept = a.reply();
  assert.ok(kept.length === 6 + 154 + 1 && kept[5] === 0x40 && kept[6] === 1, "a left track's sound can be read: 154 bytes, in use");
  assert.equal((kept[7] & 1) << 7 | kept[8], 10, "it is from place 11");
  assert.equal((kept[7] >> 1 & 7) - 1, 3, "and says its rate: 1/16");
  assert.equal(kept[7] >> 4, 1, "and the loop's length: one bar");
  a.sx([...HEAD, 9, 0x41]);
  const mine = a.reply();
  assert.ok(mine[6] === 1 && ((mine[7] & 1) << 7 | mine[8]) === 40, "the picked track's is the sound in the hands: place 41");
  a.sx([...HEAD, 0x0A, 0x41, ...kept.slice(6)]); a.run(60);  // a backup's sound for the picked track: into the hands
  assert.equal(a.slot(), 10, "set for the picked track: it is in the hands (place 11)");
  a.sx([...HEAD, 0x0A, 0x41, ...mine.slice(6)]); a.run(60);
  assert.equal(a.slot(), 40, "and back");
  a.sx([...HEAD, 9, 0x41]);
  assert.deepEqual([...a.reply()], [...mine], "read again: the same to the byte");
  one.web_buttons(1 << SAVE); a.run(400); one.web_buttons(0); a.run(60);   // SAVE on the SEQ page: the tracks
  const two = await boot(a.nor()), b = tools(two);          // switched off and on
  b.run(900);
  b.tap(SEQ); b.tap(PLAY);
  let m = b.most(700);
  assert.ok(m[1] > 0, "after a restart track 1 plays in the sound it kept");
  assert.ok(m[0] > 0 && m[2] === 0, "and track 2 is the picked one again, as the keys");
  two.web_enc(SELECT, -1); b.run(30);
  assert.equal(b.slot(), 10, "track 1 picked: its sound (place 11) is back in the hands");
  halt(two, b.tap); b.run(2000);
  // a store written before the tracks had sounds: it starts as before, the tracks follow the keys
  const three = await boot(before), c = tools(three);
  c.run(900);
  c.sx([...HEAD, 9, 0x41]);
  assert.equal(c.reply()[6], 0, "a store from before: no track but the picked one has a sound");
  // out of a backup: the kept sound set from the message, then it plays in its own part
  c.tap(SEQ); c.tap(REC); c.tap(REC); c.key(3); c.key(7); c.tap(REC); three.web_enc(SELECT, 1); c.run(30);
  c.sx([...HEAD, 0x0A, 0x40, ...kept.slice(6)]);
  c.sx([...HEAD, 9, 0x40]);
  const again = c.reply();
  assert.deepEqual(again.slice(6), kept.slice(6), "a track's sound set from a backup reads back the same");
  c.tap(PLAY);
  m = c.most(700);
  assert.ok(m[1] > 0, "and the track plays with it");
  halt(three, c.tap);
  c.sx([...HEAD, 0x0A, 0x40, ...kept.slice(6, 6 + 153), (kept[6 + 154] + 1) & 127]);
  c.sx([...HEAD, 0x0A, 0x40, ...new Array(154).fill(0), 0]);
  c.sx([...HEAD, 9, 0x40]);
  assert.equal(c.reply()[6], 0, "set to none: the track follows the keys again");
}
// each sound looks its own, at rest too (below the names of the values, above its own).
{
  const e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_nor_erase(); e.web_boot(); e.web_test_still(1);
  const run = ms => { for (let k = 0; k < ms * 44.1 / 128; k++) e.web_render(128); };
  run(2500);
  const seen = [], twins = [];
  for (let p = 0; p < 105; p++) {
    e.web_midi(0xC0, p, 0); run(1100);
    const px = new Uint16Array(e.memory.buffer, e.web_screen(), 240 * 240).slice(240 * 24, 240 * 212);
    seen.forEach((q, o) => { if (px.every((v, i) => v === q[i])) twins.push((o + 1) + "=" + (p + 1)); });
    seen.push(px);
  }
  assert.equal(twins.sort().join(" "), "", "each sound has its own picture");
}
// the loop keeps itself (src/keep.c): playing, without SAVE, and whatever moment the power goes
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const SAVE = 7, SEQ = 9, PLAY = 10, REC = 11, SEL = 1, HOME = 6, KNOB1 = 3, KEEP = 0xC8000, KEEP_END = 0xDC000;
  const boot = async (nor, down = 0) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    const mem = () => new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size());
    if (nor) mem().set(nor); else e.web_nor_erase();
    e.web_buttons(down); e.web_boot(); e.web_test_still(1);
    const run = (ms) => { for (let k = 0; k < ms * 44.1 / 128; k++) e.web_render(128); };
    const u = { e, run, nor: () => mem().slice() };
    u.tap = (b) => { e.web_buttons(1 << b); run(60); e.web_buttons(0); run(60); };
    u.hold = (b) => { e.web_buttons(1 << b); run(900); e.web_buttons(0); run(60); };
    u.key = (k) => { e.web_keys(1 << k); run(60); e.web_keys(0); run(60); };
    u.notes = () => { let s = ""; for (let i = 0; i < 16; i++) s += e.web_test_step(i); return s; };
    u.step = (...keys) => { u.tap(REC); u.tap(REC); keys.forEach(u.key); u.tap(REC); };   // STEP, the keys, off
    run(2500);
    return u;
  };
  const store = (nor) => Buffer.from(nor.slice(0x97000, KEEP)).toString("latin1");
  const a = await boot();
  a.tap(HOME); a.e.web_enc(KNOB1, 4); a.run(6000);
  assert.equal(a.e.web_keep_count(), 0, "no loop: nothing keeps itself");
  a.e.web_enc(KNOB1, -4); a.run(60); a.tap(SEQ); a.step(3, 7, 10);
  const A = a.notes();
  assert.ok(A.startsWith("111"), "three steps recorded: " + A);
  a.tap(PLAY); a.run(4000);
  assert.equal(a.e.web_flash_writes_count(), 0, "SAVE was never pressed");
  const norA = a.nor();
  let b = await boot(norA);
  assert.equal(b.notes(), A, "switched off while it played: the loop is back");
  b.run(8000);
  assert.equal(b.e.web_keep_count(), 0, "and as it was kept: nothing is written again");
  const t = await boot(norA);                                // another track, and back to the first: kept once, not again at each start
  t.tap(SEQ); t.e.web_enc(0, 1); t.run(300); t.step(8); t.e.web_enc(0, -1); t.run(15000);
  assert.ok(t.e.web_keep_count() > 0, "a second track: kept");
  const t2 = await boot(t.nor()); t2.run(14000);
  assert.equal(t2.e.web_keep_count(), 0, "two tracks, back as they were: nothing is written again");
  // the power goes at every page of the next save: the loop before it, until the new one is whole; the sounds untouched
  b.tap(SEQ); b.step(5, 5, 5, 5, 5);
  const B5 = b.notes();
  assert.notEqual(B5, A, "another loop");
  let cuts = 0, last = b.nor(), seen = b.e.web_keep_count(), done = 0;
  for (let i = 0; i < 4000 && !done; i++) {
    b.e.web_render(128);
    if (b.e.web_keep_count() === seen) continue;
    seen = b.e.web_keep_count();
    const now = b.nor(), page = now.findIndex((v, k) => v !== last[k]) & ~255, torn = now.slice();
    torn.fill(0xFF, page + 100, page + 256);                  // (and in the middle of the page)
    assert.equal((await boot(torn)).notes(), A, "cut off in page " + cuts + ": the loop before");
    const got = (await boot(now)).notes();
    assert.ok(got === A || got === B5, "cut off after page " + cuts + ": one or the other, whole");
    assert.equal(store(now), store(norA), "what SAVE keeps is not touched");
    done = got === B5; last = now; cuts++;
  }
  assert.ok(done && cuts >= 2, "the new loop counts from its last page on (" + cuts + " pages)");
  // SAVE, another loop, and the saved one again: what comes back is what was there last, not a record from between
  b.hold(SAVE); const saved = b.nor();
  assert.equal((await boot(saved)).notes(), B5, "SAVE keeps it as it always did");
  b.hold(REC); b.run(3000);
  assert.match((await boot(b.nor())).notes(), /^0+$/, "emptied: it stays empty");
  b.e.web_buttons(1 << SEL); b.run(60); b.e.web_buttons(1 << SEL | 1 << REC); b.run(60); b.e.web_buttons(0); b.run(60);
  assert.equal(b.notes(), B5, "SEL + REC: back");
  b.hold(SAVE); b.run(4000);
  assert.equal((await boot(b.nor())).notes(), B5, "and that is what comes back");
  // a factory reset takes it away for good
  const f = await boot(b.nor(), 1 << SAVE); f.e.web_buttons(0); f.run(4000);
  assert.match((await boot(f.nor())).notes(), /^0+$/, "factory reset: no loop");
  // the same factory store a second time, or the same SAVE: no record from the first time counts again, not for a moment
  f.tap(SEQ); f.step(3, 7, 10); f.run(5000);
  assert.equal((await boot(f.nor())).notes(), A, "a loop after the reset: kept");
  const g = await boot(f.nor(), 1 << SAVE);                  // (2.5 s on: the reset was a second ago)
  assert.match((await boot(g.nor())).notes(), /^0+$/, "reset again and off at once: no loop");
  const h = await boot(norA);
  h.tap(SEQ); h.hold(SAVE); const hA = h.notes();            // A, SAVEd; B kept by itself, then SAVEd; A again, SAVEd
  h.hold(REC); h.run(5000); h.hold(SAVE);
  h.e.web_buttons(1 << SEL); h.run(60); h.e.web_buttons(1 << SEL | 1 << REC); h.run(60); h.e.web_buttons(0); h.run(60);
  assert.equal(h.notes(), hA, "back to the first");
  h.hold(SAVE);
  assert.equal((await boot(h.nor())).notes(), hA, "SAVE and off at once: what was saved is there");
  // hours without a pause: never an erase while it sounds, the room runs out slowly, and the last state is kept
  const c = await boot(norA);
  c.tap(SEQ); c.tap(PLAY);
  for (let i = 0; i < 160; i++) { c.e.web_enc(KNOB1 + 2, i & 1 ? 1 : -1); c.run(2600); }
  assert.equal(c.e.web_test_erase_loud(), 0, "no erase while it plays");
  const low = c.e.web_test_keep_free();
  halt(c.e, c.tap); c.step(1, 2, 3, 4, 5, 6); c.run(70000);
  assert.ok(c.e.web_test_keep_free() > low || low > 4, "quiet: room again (" + low + " -> " + c.e.web_test_keep_free() + ")");
  assert.equal(c.e.web_test_erase_loud(), 0, "and still none while something sounded");
  assert.equal((await boot(c.nor())).notes(), c.notes(), "the last loop is the one kept");
  // a computer records over USB: a page would be a gap in the recording, so none while it sounds
  const r = await boot(norA);
  r.e.web_test_recorded(1);
  r.tap(SEQ); r.tap(PLAY); r.e.web_enc(KNOB1 + 2, 1);
  const r0 = r.e.web_keep_count();
  let pages = 0, loud = 0;
  for (let i = 0; i < 30000 * 44.1 / 128; i++) {
    r.e.web_render(128);
    const l = new Float32Array(r.e.memory.buffer, r.e.web_out_l(), 128);
    if (l.some((v) => Math.abs(v) > 1e-3)) loud = i;
    if (r.e.web_keep_count() !== r0 + pages) { pages = r.e.web_keep_count() - r0; assert.ok(i - loud > 10, "recorded: no page while it sounds"); }
  }
  const keys = (ms) => { for (let t = 0; t < ms; t += 200) { r.e.web_keys(1 << 7 + t / 200 % 2); r.run(200); } };   // (no pause)
  keys(600); r.e.web_enc(KNOB1 + 2, 1); const r1 = r.e.web_keep_count(); keys(14000);
  assert.equal(r.e.web_keep_count(), r1, "recorded and sounding: it waits");
  r.e.web_test_load(70); r.e.web_test_recorded(0); keys(6000);
  assert.equal(r.e.web_keep_count(), r1, "over, but the sound needs its time: not yet");
  r.e.web_test_load(0); keys(6000);
  assert.ok(r.e.web_keep_count() > r1, "the recording is over: the loop keeps itself");
  // (a page written in a rest takes sound out of the note that follows it: measured on the FM-1 2026-12-19. So a rest
  // is not enough: only when nobody has played or touched anything for half a minute)
  r.e.web_test_recorded(1); r.e.web_keys(0); halt(r.e, r.tap); r.step(1, 2); const r2 = r.e.web_keep_count(); r.run(12000);
  assert.equal(r.e.web_keep_count(), r2, "recorded, and quiet for some seconds: a rest, it waits");
  r.e.web_keys(1 << 7); r.run(300); r.e.web_keys(0); r.run(25000);
  assert.equal(r.e.web_keep_count(), r2, "a note in between: the wait starts again");
  r.run(12000);
  assert.ok(r.e.web_keep_count() > r2, "recorded, but nobody playing for half a minute: kept");
  // left alone for a minute, then a recording begins and a computer picks a sound: the pages would go out two seconds
  // later, just before the first note. The recording's start and what a computer sends count as somebody playing
  r.e.web_test_recorded(0); r.run(60000); const r3 = r.e.web_keep_count();
  r.e.web_test_recorded(1); r.e.web_midi(0xC0, 20, 0); r.run(25000);
  assert.equal(r.e.web_keep_count(), r3, "a recording just begun, a sound picked from a computer: it waits");
  r.e.web_midi(0xF8, 0, 0); r.run(12000);
  assert.ok(r.e.web_keep_count() > r3, "half a minute on: kept (a clock from the computer does not hold it up)");
  r.e.web_test_recorded(0); r.run(40000); r.e.web_midi(0xC0, 21, 0); const r4 = r.e.web_keep_count(); r.run(6000);
  assert.ok(r.e.web_keep_count() > r4, "no recording: kept after its two seconds, as ever");
  assert.equal((await boot(r.nor())).notes(), r.notes(), "and it comes back");
  // it does not go in: SAVE says so, and takes it
  c.e.web_test_keep_fail(1); c.step(9, 9); c.run(25000);
  assert.equal(c.e.web_lit_level(4) >> SAVE & 1, 1, "not kept: SAVE breathes");
  c.hold(SAVE); c.run(1000);
  assert.equal((await boot(c.nor())).notes(), c.notes(), "and SAVE keeps it");
  // the other area: whatever another firmware left there is no loop
  const junk = a.nor(); for (let i = KEEP; i < KEEP_END; i++) junk[i] = (i * 2654435761 >>> 13) & 255;
  const d = await boot(junk);
  assert.match(d.notes(), /^0+$/, "another firmware's data: no loop");
  d.tap(SEQ); d.step(3, 7, 10); d.run(5000);
  assert.equal((await boot(d.nor())).notes(), A, "and room is made there");
}
// SAVE on the SEQ page: the tracks are stored, no sound goes to a place and nothing is asked
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    return e;
  };
  const e = await boot();
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  const tap = b => { e.web_buttons(1 << b); run(30); e.web_buttons(0); run(30); };
  const key = k => { e.web_keys(1 << k); run(30); e.web_keys(0); run(30); };
  const state = () => e.web_test_slot(), SEQ = 9, REC = 11, SAVE = 7, HOME = 6;
  run(900);
  const w0 = e.web_flash_writes_count();
  tap(SEQ); tap(REC); tap(REC); key(3); key(7); tap(REC);
  e.web_buttons(1 << SAVE); run(200);
  assert.equal(e.web_flash_writes_count(), w0, "SAVE on SEQ, not yet 0.7 s: nothing stored");
  run(200);
  assert.equal(e.web_flash_writes_count(), w0 + 2, "held: the settings' piece and the tracks' are stored");
  run(400); e.web_buttons(0); run(60);
  assert.equal(e.web_flash_writes_count(), w0 + 2, "let go: nothing more");
  assert.equal(state() >> 17, 0, "no sound of yours was made");
  const again = await boot(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice());
  for (let k = 0; k < 900; k++) again.web_render(128);
  assert.equal(again.web_test_step(0) + again.web_test_step(1), 2, "after a restart the track's notes are there");
  tap(HOME);                                                // on another page SAVE is the sound's, as before
  e.web_buttons(1 << SAVE); run(400); e.web_buttons(0); run(60);
  assert.equal(e.web_flash_writes_count(), w0 + 5, "SAVE on HOME: the sound into its place (the settings' piece, the sound's, the tracks')");
  assert.equal(state() >> 17, 1, "the first instrument save makes one user copy");
}
// SAVE on the SEQ page keeps the sound in the hands as it is, edits and effects too: back after a restart
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    return e;
  };
  const e = await boot();
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  const tap = b => { e.web_buttons(1 << b); run(30); e.web_buttons(0); run(30); };
  const FX = 0, SEL = 1, HOME = 6, SAVE = 7, SEQ = 9, KNOB1 = 3, SELECT = 0;
  run(900);
  e.web_midi(0xC0, 20, 0); run(30);
  const fx0 = e.web_test_hands() >> 8;
  tap(HOME); e.web_enc(KNOB1, 20); run(30);                  // TONE up, and the first effect switched the other way
  tap(FX); tap(SEL);
  const hands = e.web_test_hands();
  assert.equal(hands & 255, 20, "TONE edited: 20");
  assert.notEqual(hands >> 8, fx0, "an effect switched");
  tap(SEQ);
  e.web_buttons(1 << SAVE); run(400); e.web_buttons(0); run(60);
  assert.equal(e.web_test_tone(20), 0, "the place itself is as it was: nothing went into it");
  const again = await boot(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice());
  for (let k = 0; k < 900; k++) again.web_render(128);
  assert.equal(again.web_test_slot() & 255, 20, "after a restart: the same place");
  assert.equal(again.web_test_hands(), hands, "and the sound as it was in the hands: the edit and the effect");
}
// a track up to 64 steps long: recorded past the sixteenth, played, stored, in the messages; the keys show a step's notes
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    return e;
  };
  const tools = (e) => {
    const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
    return {
      run,
      tap: b => { e.web_buttons(1 << b); run(30); e.web_buttons(0); run(30); },
      key: k => { e.web_keys(1 << k); run(30); e.web_keys(0); run(30); },
      sx: bytes => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(bytes); e.web_sysex(bytes.length); run(12); },
      reply: () => { const n = e.web_sysex_reply_n(); return [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), n)]; },
    };
  };
  const HEAD = [0x7D, 0x6F, 0x72, 0x62], SEQ = 9, PLAY = 10, REC = 11, SAVE = 7, SELECT = 0, KNOB1 = 3, KNOB4 = 6;
  const cs = v => (-v.reduce((a, b) => a + b, 0)) & 127;
  const e = await boot(), a = tools(e);
  a.run(900);
  a.tap(SEQ);
  e.web_enc(KNOB4, 1); a.run(30);                           // LENGTH: the loop from one bar to two
  a.sx([...HEAD, 9, 0]);
  assert.equal(a.reply()[6 + 96], 32, "two bars of sixteenths: a track 32 steps long");
  e.web_enc(KNOB4, 1); a.run(30);
  a.sx([...HEAD, 9, 0]);
  assert.equal(a.reply()[6 + 96], 48, "three bars: 48 steps");
  e.web_enc(KNOB4, 1); a.run(30);
  a.sx([...HEAD, 9, 0]);
  assert.equal(a.reply()[6 + 96], 64, "four bars: 64 steps");
  e.web_enc(KNOB4, 5); a.run(30);
  a.sx([...HEAD, 9, 0]);
  assert.equal(a.reply()[6 + 96], 64, "and no further");
  a.sx([...HEAD, 9, 1]);
  assert.equal(a.reply()[6 + 96], 64, "the loop is every track's: track 2 is 64 steps too");
  for (let k = 0; k < 30; k++) { e.web_enc(KNOB1, 1); a.run(12); }   // the cursor on step 31, a step a turn
  a.tap(REC); a.tap(REC); a.key(9); a.tap(REC);
  assert.equal(e.web_test_step(30), 1, "a note recorded on step 31");
  assert.equal(e.web_test_step(14), 0, "(and not sixteen steps before it)");
  e.web_enc(KNOB1, -1); a.run(30);                         // back onto it: its note's key is lit
  assert.equal(e.web_lit_keys() & 0x7FFFFFF, 1 << 9, "stopped on a step: the key of its note is lit, no other");
  e.web_enc(KNOB1, -1); a.run(30);
  assert.equal(e.web_lit_keys() & 0x7FFFFFF, 0, "an empty step: no key lit");
  // the cursor goes round: back from step 1 it is on the track's last step (64), on from there on the first
  for (let k = 0; k < 29; k++) { e.web_enc(KNOB1, -1); a.run(12); }
  e.web_enc(KNOB1, -1); a.run(12);
  a.tap(REC); a.tap(REC); a.key(11); a.tap(REC);
  assert.equal(e.web_test_step(63), 1, "back from the first step: the last one (a note recorded on step 64)");
  e.web_enc(KNOB1, 1); a.run(12);                           // (recording moved it on, round to step 1; a turn more: step 2)
  for (let k = 0; k < 28; k++) { e.web_enc(KNOB1, 1); a.run(12); }
  // recording step by step, SEL is a rest: the step stays empty and the cursor moves on
  for (let k = 0; k < 29; k++) { e.web_enc(KNOB1, -1); a.run(12); }   // the cursor on step 1
  a.tap(REC); a.tap(REC); a.key(3); a.tap(1); a.key(5); a.tap(REC);
  assert.deepEqual([e.web_test_step(0), e.web_test_step(1), e.web_test_step(2)], [1, 0, 1], "a note, a rest (SEL), a note");
  a.tap(PLAY);                                              // it comes round: 30 steps of 43 blocks
  let heard = 0;
  for (let k = 0; k < 1500; k++) { e.web_render(128); heard = Math.max(heard, e.web_test_part_live(0)); }
  assert.ok(heard > 0, "playing: the note on step 31 sounds");
  halt(e, a.tap); a.run(2000);
  a.sx([...HEAD, 9, 0x50]);                                 // steps 17..40 of track 1, as a backup reads them
  const half = a.reply();
  assert.ok(half.length === 6 + 144 + 1 && half[5] === 0x50, "the later steps can be read: 144 bytes a half");
  assert.equal(half[6 + (30 - 16) * 6], 1, "step 31 is in them, with its one note");
  e.web_buttons(1 << SAVE); a.run(400); e.web_buttons(0); a.run(60);
  const again = await boot(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice()), b = tools(again);
  b.run(900);
  assert.equal(again.web_test_step(30), 1, "after a restart the note on step 31 is there");
  b.sx([...HEAD, 9, 0]);
  assert.equal(b.reply()[6 + 96], 64, "and the loop is four bars still");
  const blank = new Array(144).fill(0);                     // out of a backup: the later steps set, and read back
  b.sx([...HEAD, 0x0A, 0x50, ...blank, cs(blank)]);
  assert.equal(again.web_test_step(30), 0, "the later steps set from a message: step 31 empty");
  b.sx([...HEAD, 0x0A, 0x50, ...half.slice(6, 6 + 144), half[6 + 144]]);
  assert.equal(again.web_test_step(30), 1, "and set back");
  b.sx([...HEAD, 0x0A, 0x60, ...half.slice(6, 6 + 144), (half[6 + 144] + 1) & 127]);
  assert.equal(again.web_test_step(54), 0, "a wrong check: not taken");
}
// effects a part: a track's own distortion, filter and phaser are its alone; chorus, delay and reverb are shared, a part's share its own
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
  e._initialize?.(); e.web_boot(); e.web_test_still(1);
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  const loud = n => { let s = 0; for (let k = 0; k < n; k++) { e.web_render(128); for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) s += x * x; } return Math.sqrt(s / (n * 128)); };
  const FILTER = 1, REVERB = 5;
  run(900);
  e.web_midi(0xC0, 47, 0); run(30);                         // the keys: place 48 (AIR PAD: the reverb is a large HALL), its effects off
  e.web_buttons(1 << 0); run(400); e.web_buttons(0); run(60);
  assert.equal(e.web_test_hands() >> 8, 0, "the keys' effects are off");
  e.web_test_track(1, 0);
  // a track's note, plain; then through the track's own low-pass at its lowest: far quieter
  e.web_test_track_fx(1, 0, FILTER, 0, 0, 0);
  e.web_test_part_note(1, 84, 100); const plain = loud(150); e.web_test_part_note(1, 84, 0); run(4000);
  e.web_test_track_fx(1, 1 << FILTER, FILTER, 0, 0, 0);
  e.web_test_part_note(1, 84, 100); const dull = loud(150); e.web_test_part_note(1, 84, 0); run(4000);
  assert.ok(plain > 0.005 && dull < plain / 3, `a track's own filter works on its notes (${plain.toFixed(4)} -> ${dull.toFixed(4)})`);
  // the keys beside it are not in that filter: as loud with the track's filter on as without
  e.web_test_track_fx(1, 0, FILTER, 0, 0, 0);
  e.web_keys(1 << 26); const k0 = loud(150); e.web_keys(0); run(4000);
  e.web_test_track_fx(1, 1 << FILTER, FILTER, 0, 0, 0);
  e.web_test_part_note(1, 36, 100); run(3); e.web_test_part_note(1, 36, 0); run(4000);   // (the track has sounded with it)
  e.web_keys(1 << 26); const k1 = loud(150); e.web_keys(0); run(4000);
  assert.ok(Math.abs(k0 - k1) < 0.02 * k0, `the keys' notes do not pass through a track's filter (${k0.toFixed(4)} / ${k1.toFixed(4)})`);
  // the reverb is shared, the share a part's own: a track with it on rings after its note; the same note with it off does not
  e.web_test_track(2, 0);
  e.web_test_track_fx(2, 0, REVERB, 1, 90, 100);
  e.web_test_part_note(2, 72, 100); run(60); e.web_test_part_note(2, 72, 0); run(700); const dry = loud(200); run(6000);
  e.web_test_track_fx(2, 1 << REVERB, REVERB, 1, 90, 100);
  e.web_test_part_note(2, 72, 100); run(60); e.web_test_part_note(2, 72, 0); run(700); const wet = loud(200); run(6000);
  assert.ok(wet > 4 * dry + 0.0002, `a track's share of the reverb rings on (${dry.toFixed(5)} -> ${wet.toFixed(5)})`);
}
// a rate a track: they keep one beat, so three steps of one take the time of four of another
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    return e;
  };
  const e = await boot();
  const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
  const tap = b => { e.web_buttons(1 << b); run(30); e.web_buttons(0); run(30); };
  const key = k => { e.web_keys(1 << k); run(30); e.web_keys(0); run(30); };
  const sx = bytes => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(bytes); e.web_sysex(bytes.length); run(12); };
  const reply = () => { const n = e.web_sysex_reply_n(); return [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), n)]; };
  const HEAD = [0x7D, 0x6F, 0x72, 0x62], SEQ = 9, PLAY = 10, REC = 11, SAVE = 7, SELECT = 0, KNOB2 = 4;
  // how many notes of a part start over n blocks (a part going from none sounding to some)
  const starts = n => { const c = [0, 0, 0, 0, 0], was = [0, 0, 0, 0, 0]; for (let k = 0; k < n; k++) { e.web_render(128); for (let p = 0; p < 5; p++) { const l = e.web_test_part_live(p) > 0 ? 1 : 0; if (l && !was[p]) c[p]++; was[p] = l; } } return c; };
  run(900);
  e.web_midi(0xC0, 60, 0); run(30);                         // (a sound whose notes end when let go)
  tap(SEQ); tap(REC); tap(REC); for (let k = 0; k < 16; k++) key(3); tap(REC);        // track 1: a note on every step, sixteenths
  e.web_enc(SELECT, 1); run(30);
  e.web_enc(KNOB2, 1); run(30);                             // track 2 in sixteenth triplets: RATE 1/16 -> 1/16T,
  tap(REC); tap(REC); for (let k = 0; k < 24; k++) key(7); tap(REC);                  // a note on each of its 24 steps
  sx([...HEAD, 9, 0x41]);
  assert.equal((reply()[7] >> 1 & 7) - 1, 4, "track 2's rate is its own: 1/16T");
  sx([...HEAD, 9, 1]);
  assert.equal(reply()[6 + 96], 24, "in the one-bar loop it has 24 steps");
  sx([...HEAD, 9, 0]);
  assert.equal(reply()[6 + 96], 16, "beside track 1's 16");
  sx([...HEAD, 9, 0x40]);
  assert.equal((reply()[7] >> 1 & 7) - 1, 3, "track 1's stays 1/16");
  tap(PLAY);
  const m0 = e.web_test_midi_count();
  run(1378);                                                // four seconds, eight beats at 120: 32 sixteenths and 48 triplet sixteenths,
  const notes = (e.web_test_midi_count() - m0) / 2;         // each a note on and a note off over MIDI
  assert.ok(Math.abs(notes - 80) <= 3, `eight beats: 32 steps of the one and 48 of the other (${notes} notes; 64 if both were sixteenths)`);
  halt(e, tap); run(2000);
  e.web_buttons(1 << SAVE); run(400); e.web_buttons(0); run(60);
  const again = await boot(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice());
  for (let k = 0; k < 900; k++) again.web_render(128);
  new Uint8Array(again.memory.buffer, again.web_sysex_buf(), 640).set([...HEAD, 9, 0x41]); again.web_sysex(6);
  for (let k = 0; k < 12; k++) again.web_render(128);
  const r2 = [...new Uint8Array(again.memory.buffer, again.web_sysex_reply(), again.web_sysex_reply_n())];
  assert.equal((r2[7] >> 1 & 7) - 1, 4, "after a restart track 2 is in triplets still");
}
// a new instrument's first save, whatever it is, puts the whole store into the flash: nothing is left as the
// erased flash is, to come back as sounds (it did: SAVE on SEQ wrote two pieces and the rest read back as 0xFF)
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    e.web_nor_erase();                                      // (as the page and the instrument have it: erased, all 0xFF)
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    for (let k = 0; k < 900; k++) e.web_render(128);
    return e;
  };
  const name = (e, i) => { let s = ""; for (let k = 0; k < 10; k++) s += String.fromCharCode(e.web_test_name(i, k)); return s; };
  const all = e => [0, 10, 20, 33, 49, 50, 99].map(i => name(e, i)).join("|");
  const flash = e => new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice();
  const run = (e, n) => { for (let k = 0; k < n; k++) e.web_render(128); };
  const hold = (e, b, n) => { e.web_buttons(1 << b); run(e, n); e.web_buttons(0); run(e, 60); };
  const SEQ = 9, SAVE = 7, HOME = 6, PRESETS = 2;
  const fresh = await boot(), names = all(fresh);
  assert.equal(fresh.web_flash_writes_count(), 0, "a new instrument: nothing stored yet");
  hold(fresh, SEQ, 30); hold(fresh, SAVE, 400);             // its first save: on the SEQ page
  const two = await boot(flash(fresh));
  assert.equal(all(two), names, "after SAVE on SEQ and a restart every factory sound is as it was");
  assert.equal(two.web_test_slot() >> 17, 0, "and none of your places holds anything");
  for (let k = 0; k < 140; k++) { two.web_enc(PRESETS, 1); run(two, 6); }
  assert.ok((two.web_test_slot() & 255) < 105, "PRESETS goes round the instruments only");
  const other = await boot();                               // its first save: a sound, on HOME
  other.web_midi(0xC0, 30, 0); run(other, 30);
  hold(other, HOME, 30); hold(other, SAVE, 400);
  const three = await boot(flash(other));
  assert.equal(all(three), names, "after a first SAVE of a sound and a restart, too");
  assert.equal(three.web_test_slot() & 255, 128, "the first saved instrument copy is in place 129");
  // a store left damaged by the earlier fault (places never written: 0xFF) is put right at the start
  const bad = flash(other);
  const at = 0x97000 + 30000;                               // somewhere in the sounds
  bad.fill(0xFF, at, at + 8192);
  const four = await boot(bad);
  assert.equal(all(four), names, "a store with unwritten places: the factory's sounds are back");
  assert.ok((four.web_test_slot() >> 17) <= 1, "and no place of yours is made up");
}
// a store from before the instruments (the first 128 places M-VAVE's bank, made with that version): the instruments take
// its first places, and nothing of one's own goes: sounds put there, the bank's that were changed (5: TONE +9, 100: -7),
// what the tracks play (11, 41), the loop with a step that was not SAVEd
for (const full of [false, true]) {
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const old = zlib.gunzipSync(fs.readFileSync(new URL(`fixtures/bank128-${full ? "full" : "store"}.bin.gz`, import.meta.url)));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor);
    e.web_boot(); e.web_test_still(1);
    for (let k = 0; k < 900; k++) e.web_render(128);
    return e;
  };
  const name = (e, i) => { let s = ""; for (let k = 0; k < 10; k++) s += String.fromCharCode(e.web_test_name(i, k)); return s.trimEnd(); };
  const flash = e => new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice();
  const at = full ? [105, 106, 107, 108] : [129, 131, 132, 133];   // (all of 129..256 taken: the empty places after the instruments)
  let nor = old;
  for (const start of ["the first start", "the next one"]) {
    const e = await boot(nor), places = Array.from({ length: 256 }, (_, i) => i).filter(i => e.web_test_tone(i) !== -128);
    const say = (x) => `${full ? "full, " : ""}${start}: ${x}`;
    assert.equal([0, 4, 10, 40, 49, 50, 99].map(i => name(e, i)).join(), "DUSK WURL,PHASE EP,SOFT ORGAN,STRINGS,SHIMMER,NEON REED,COWBELL", say("the instruments are there"));
    assert.equal(at.map(i => name(e, i) + " " + e.web_test_tone(i)).join(), "PIANO 2 9,SYN LEAD 3 0,GUITAR 3 0,WAVES -7", say("the changed ones, and those the tracks play, are kept"));
    if (full) for (let i = 128; i < 256; i++) assert.equal(name(e, i), "OWN " + (i + 1), say("one's own are where they were"));
    else assert.equal(name(e, 128) + name(e, 130), "MINE AMINE B", say("one's own are where they were"));
    assert.equal(name(e, 100), "TAPE KIT", say("instrument 21 starts at 101"));
    assert.equal(e.web_test_tone(127), -128, say("128 stays free"));
    assert.equal(places.length, full ? 105 + 4 + 128 : 105 + 6, say("and nothing else"));
    assert.equal(e.web_test_slot() & 255, at[2], say("the sound in the hands is the one it was"));
    assert.equal(Array.from({ length: 16 }, (_, i) => e.web_test_step(i)).join(""), "1000100000000000", say("the loop, with the step that was not SAVEd"));
    assert.equal(e.web_lit_level(4) >> 7 & 1, 0, say("nothing to save"));
    assert.equal(e.web_flash_writes_count(), start === "the first start" ? 2 : 0, say("stored once, your places before the instruments"));
    e.web_buttons(1 << 9); for (let k = 0; k < 30; k++) e.web_render(128); e.web_buttons(0); for (let k = 0; k < 30; k++) e.web_render(128);
    const stored = flash(e);
    e.web_enc(0, -1); for (let k = 0; k < 30; k++) e.web_render(128);
    assert.equal(e.web_test_slot() & 255, at[1], say("track 1 has its sound"));
    nor = start === "the first start" ? stored : nor;
  }
}
// a store as 1.3.0 left it (tests/store13.mjs): the bank there was gives way to this one; what is one's own stays, a sound
// of that bank that was changed (E-PIANO, TONE +9) moves to the next empty place, and is still the one in the hands
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor, cut) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (cut !== undefined) e.web_test_store_cut(cut);
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor); else e.web_nor_erase();
    e.web_boot(); e.web_test_still(1);
    for (let k = 0; k < 900; k++) e.web_render(128);
    return e;
  };
  const name = (e, i) => Array.from({ length: 10 }, (_, k) => String.fromCharCode(e.web_test_name(i, k))).join("").trimEnd();
  const whole = (e, i) => name(e, i) + e.web_test_tone(i) + Array.from({ length: 18 }, (_, k) => e.web_test_fx(i, k)).join();
  const fresh = await boot(null), bank = Array.from({ length: 105 }, (_, i) => whole(fresh, i)).join("|");
  let nor = zlib.gunzipSync(fs.readFileSync(new URL("fixtures/bank13-store.bin.gz", import.meta.url)));
  for (const start of ["the first start", "the next one"]) {
    const e = await boot(nor), say = (x) => `from 1.3, ${start}: ${x}`;
    assert.equal(Array.from({ length: 105 }, (_, i) => whole(e, i)).join("|"), bank, say("the bank as on a new one"));
    assert.equal([128, 129].map(i => name(e, i) + " " + e.web_test_tone(i)).join(), "MINE 0,E-PIANO 9", say("one's own, and the changed one"));
    assert.equal(Array.from({ length: 256 }, (_, i) => i).filter(i => e.web_test_tone(i) !== -128).length, 107, say("and nothing else"));
    assert.equal(e.web_test_slot() & 255, 129, say("the changed one is still in the hands"));
    nor = new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice();
  }
  // the power gone after any of the sectors of that first start: nothing of one's own is lost
  const was = zlib.gunzipSync(fs.readFileSync(new URL("fixtures/bank13-store.bin.gz", import.meta.url)));
  for (let cut = 0; cut < 14; cut++) {
    const a = await boot(was, cut), e = await boot(new Uint8Array(a.memory.buffer, a.web_nor(), a.web_nor_size()).slice());
    const all = Array.from({ length: 256 }, (_, i) => i).filter(i => e.web_test_tone(i) !== -128).map(i => name(e, i) + " " + e.web_test_tone(i));
    assert.ok(all.includes("MINE 0") && all.includes("E-PIANO 9"), `from 1.3, the power gone after ${cut} sectors: one's own and the changed one are there`);
  }
}
// a store as 1.5.1 left it (tests/store15.mjs): thirteen places have another sound since. What came with the firmware makes room,
// what was changed stays; a track keeps the sound it was made with, but a kit's gets all of the kit that is there now
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.();
    if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).set(nor); else e.web_nor_erase();
    e.web_boot(); e.web_test_still(1);
    const run = n => { for (let k = 0; k < n; k++) e.web_render(128); };
    run(900);
    const text = b => String.fromCharCode(...b).trimEnd();
    return { e, run, name: i => text(Array.from({ length: 10 }, (_, k) => e.web_test_name(i, k))),
      track: t => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set([0x7D, 0x6F, 0x72, 0x62, 9, 0x40 + t]); e.web_sysex(6); run(12); return [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n())]; } };
  };
  const whole = (b, i) => b.name(i) + b.e.web_test_tone(i) + Array.from({ length: 18 }, (_, k) => b.e.web_test_fx(i, k)).join();
  const fresh = await boot(null), holds = (r, name) => Buffer.from(r).includes(name);
  let nor = zlib.gunzipSync(fs.readFileSync(new URL("fixtures/bank15-store.bin.gz", import.meta.url)));
  for (const start of ["the first start", "the next one"]) {
    const b = await boot(nor), say = (x) => `from 1.5.1, ${start}: ${x}`;
    for (let i = 0; i < 105; i++) if (i !== 70) assert.equal(whole(b, i), whole(fresh, i), say(`place ${i + 1} as on a new one`));
    assert.deepEqual([70, 128, 129].map(i => b.name(i) + " " + b.e.web_test_tone(i)), ["VIBES 9", "MINE 0", "MY KIT 5"], say("the changed ones and one's own stay"));
    assert.equal(Array.from({ length: 256 }, (_, i) => i).filter(i => b.e.web_test_tone(i) !== -128).length, 107, say("and nothing else"));
    assert.equal(b.e.web_test_slot() & 255, 101, say("the kit in the hands is the one in that place"));
    assert.ok(holds(b.track(0), "BELLS") && holds(b.track(1), "BOX KIT") && holds(b.track(2), "MINE"), say("the tracks: their sounds, and the kit"));
    assert.equal(b.e.web_flash_writes_count(), start === "the first start" ? 2 : 0, say("stored once"));
    // MY KIT, a copy of the TIGHT KIT: its own kick, and the other drums of the kit in the TIGHT KIT's place
    const mine = (b.e.web_midi(176, 0, 1), b.e.web_midi(0xC0, 1, 0), b.run(60), b.e.web_test_drum(2)), box = (b.e.web_midi(176, 0, 0), b.e.web_midi(0xC0, 101, 0), b.run(60), b.e.web_test_drum(2)), tape = (b.e.web_midi(0xC0, 100, 0), b.run(60), b.e.web_test_drum(2));
    assert.ok(mine === box && box !== tape, say(`a copy of an old kit has the drums that took its place (${[mine, box, tape]})`));
    nor = new Uint8Array(b.e.memory.buffer, b.e.web_nor(), b.e.web_nor_size()).slice();
  }
}
// another sound while one is heard: no crackle. The wave bends no harder around the change than it did before (an effect that
// is switched in one sample bends it 5 to 40 times as hard); and what rang in an effect that went off does not come back with it
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const fresh = async () => {
    const x = (await WebAssembly.instantiate(wasm, {})).instance.exports; x._initialize?.(); x.web_boot(); x.web_test_still(1);
    const rec = n => { const o = []; for (let k = 0; k < n; k++) { x.web_render(128); o.push(...new Float32Array(x.memory.buffer, x.web_out_l(), 128)); } return o; };
    rec(900); return { x, rec };
  };
  const bend = o => { let m = 0; for (let i = 2; i < o.length; i++) m = Math.max(m, Math.abs(o[i] - 2 * o[i - 1] + o[i - 2])); return m; };
  const chord = [48, 55, 60, 64];
  for (const held of [true, false]) for (const [a, b] of [[15, 20], [41, 43], [47, 49], [49, 50], [6, 11], [31, 32], [46, 81], [11, 12], [92, 1]]) {
    const { x, rec } = await fresh();
    x.web_midi(0xC0, a - 1, 0); rec(200); for (const n of chord) x.web_midi(0x90, n, 100); rec(300);
    if (!held) { for (const n of chord) x.web_midi(0x80, n, 0); rec(20); }
    const before = rec(100); x.web_midi(0xC0, b - 1, 0); const after = rec(60), j = bend([...before.slice(-2), ...after]);
    assert.ok(j < 2.5 * bend(before) + 0.0005, `place ${a} to ${b}, ${held ? "held" : "let go"}: no crackle (${j.toFixed(4)} / ${bend(before).toFixed(4)})`);
  }
  const { x, rec } = await fresh();
  x.web_midi(0xC0, 47, 0); rec(200); for (const n of chord) x.web_midi(0x90, n, 100); rec(400); for (const n of chord) x.web_midi(0x80, n, 0); rec(60);
  x.web_midi(0xC0, 21, 0); rec(200);                        // BASS: no effects; then AIR PAD again, no key down
  x.web_midi(0xC0, 47, 0); const back = rec(400).reduce((m, v) => Math.max(m, Math.abs(v)), 0);
  assert.equal(back, 0, "AIR PAD's old tail does not come back with it");
}
// two cores: some of the tracks are rendered on the second one. What comes out is the same to the sample as with
// one core, whichever tracks it takes (here the second core is the test's: it does its share at once)
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const play = async (two) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports; e._initialize?.(); e.web_boot(); e.web_test_still(1);
    e.web_test_cores(two);
    for (let k = 0; k < 900; k++) e.web_render(128);
    const out = [];
    let shared = 0, most = 0;
    for (let b = 0; b < 1500; b++) {
      if (b % 150 === 0) {                                   // notes come and go on the keys and on the four tracks,
        const p = (b / 150) % 5, on = Math.floor(b / 750) % 2 === 0;   // each track with other effects of its own
        if (p) { e.web_test_track(p, 10 * p); e.web_test_track_fx(p, 63, p % 6, 20 * p, 50, 60); }
        for (const n of [48 + 3 * p, 55 + 2 * p, 60 + p]) e.web_test_part_note(p, n, on ? 100 : 0);
      }
      e.web_render(128);
      const m = e.web_test_shared(); if (m) shared++; most = Math.max(most, m.toString(2).split("1").length - 1);
      out.push(...new Float32Array(e.memory.buffer, e.web_out_l(), 128), ...new Float32Array(e.memory.buffer, e.web_out_r(), 128));
    }
    return { out, shared, most };
  };
  const one = await play(0), two = await play(1);
  assert.equal(one.shared, 0, "one core: nothing is handed over");
  assert.ok(two.shared > 500 && two.most >= 2, "two cores: tracks are handed over, two and more at a time (" + two.shared + " blocks, up to " + two.most + ")");
  assert.ok(one.out.some((x) => Math.abs(x) > 0.05), "and it sounds");
  let differ = -1; for (let k = 0; k < one.out.length && differ < 0; k++) if (one.out[k] !== two.out[k]) differ = k;
  assert.equal(differ, -1, "the same to the sample with one core and with two");
}

// ---- pressure: a held key leant on (src/touch.c touch_pressure, synth.c, app.c), and MIDI's aftertouch
{
  const e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_boot();
  const run = (ms) => { for (let k = 0; k < ms * 44.1 / 128; k++) e.web_render(128); };
  const PLAIN = 0, DRIVEN = 1;
  run(2600);
  e.web_test_touch_init();
  let ms = 0;
  // key 3 lands at 620 and sits; what it reads then, every 5 ms as the scan would have it
  const hold = (d, n) => { let p = 0; for (let i = 0; i < n; i++) { e.web_test_touch(3, 300, PLAIN); e.web_test_touch(3, d, DRIVEN); ms += 5; p = e.web_test_pressure(3, ms, 1); } return p; };
  assert.equal(hold(620, 20), 0, "a key that only sits: no pressure");
  assert.equal(hold(600, 40), 0, "it goes on settling after the note: the rest follows it down");
  assert.equal(hold(596, 30), 0, "a little more is noise");
  const some = hold(560, 30), all = hold(380, 40);
  assert.ok(some > 20 && some < 110, "leant on: some of it, " + some);
  assert.equal(all, 127, "leant on hard: all of it");
  { const back = hold(560, 40); assert.ok(back > 15 && back <= some, "eased half way: about as much as on the way in, a little less (the rest creeps after a long lean), " + back + " " + some); }
  assert.equal(hold(600, 40), 0, "eased all the way: none");
  assert.equal(hold(640, 20), 0, "lighter than it sat: none, and that is the rest now");
  assert.ok(hold(560, 30) > some / 3, "leant on again from there: counted from the new rest");
  assert.equal(e.web_test_pressure(3, ms, 0), 0, "let go");
  // leant on once the key has settled (250 ms): felt, a soft landing too; a key that only settles, however slowly: not
  { const lean = (k, d, n) => { let p = 0; for (let i = 0; i < n; i++) { e.web_test_touch(k, 300, PLAIN); e.web_test_touch(k, d(i), DRIVEN); ms += 5; p = Math.max(p, e.web_test_pressure(k, ms, 1)); } return p; };
    const later = lean(4, (i) => 850 - Math.min(150, Math.max(0, i - 52) * 5), 140); e.web_test_pressure(4, ms, 0);
    assert.ok(later > 60, "leant on 260 ms after a soft landing: felt, " + later);
    assert.equal(lean(5, (i) => 640 - Math.min(20, i), 100), 0, "a key that only settles: nothing"); e.web_test_pressure(5, ms, 0);
    const slow = lean(6, (i) => 700 - Math.min(80, 2 * i), 140); e.web_test_pressure(6, ms, 0);
    assert.ok(slow <= 2, "one that settles slowly and far: next to nothing, it does not swell by itself, " + slow);
    console.log("leant on after a soft landing: " + later + ", a slow landing: " + slow); }
  assert.equal(e.web_test_pressure(22, ms, 1), 0, "a top key has none");
  // what it does to a note: 15 cents each way with all of it, more in a sound whose LFO moves the pitch; none without
  const cents = (q) => q * 1200 / (1 << 24);
  assert.ok(Math.abs(cents(e.web_test_lean_pitch((1 << 24) - 1, 127 << 8, 0)) - 8) < 1, "8 cents up at the LFO's top");
  assert.ok(Math.abs(cents(e.web_test_lean_pitch(0, 127 << 8, 0)) + 8) < 1, "8 down at its bottom");
  assert.ok(Math.abs(cents(e.web_test_lean_pitch(0, 127 << 8, 99)) + 32) < 2, "to 32 where the LFO is deep");
  assert.equal(e.web_test_lean_pitch(123456, 0, 50), 0, "none: the pitch as it is");
  // through the app: the key's note gets it, it goes out as aftertouch, and is over with the key
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const bright = (x) => { let hf = 0, en = 0; for (let i = 1; i < x.length; i++) { hf += (x[i] - x[i - 1]) ** 2; en += x[i] ** 2; } return 10 * Math.log10(hf / en); };
  // the same second of a held pad in two instruments, one of them leant on (by `lean`): how much brighter it is
  const brighter = async (lean) => {
    const out = [];
    for (const on of [0, 1]) {
      const x = (await WebAssembly.instantiate(wasm, {})).instance.exports; x._initialize?.(); x.web_boot();
      const go = (ms) => { for (let k = 0; k < ms * 44.1 / 128; k++) x.web_render(128); };
      go(2600); x.web_midi(0xC0, 40, 0); go(300);   // (STRINGS: modulators to open up)
      const o = []; lean(x, go, on);
      for (let k = 0; k < 350; k++) { x.web_render(128); o.push(...new Float32Array(x.memory.buffer, x.web_out_l(), 128)); }
      out.push(bright(o));
    }
    return out[1] - out[0];
  };
  const byKey = await brighter((x, go, on) => { x.web_keys(1 << 7); go(600); x.web_key_press(7, on ? 127 : 0); go(100); });
  assert.ok(byKey > 3, "a key leant on: brighter, by " + byKey.toFixed(1) + " dB");
  const byNote = await brighter((x, go, on) => { x.web_midi(0x90, 60, 100); go(600); if (on) x.web_midi(0xA0, 60, 127); go(100); });
  assert.ok(byNote > 3, "aftertouch from outside: brighter, by " + byNote.toFixed(1) + " dB");
  const byAll = await brighter((x, go, on) => { x.web_midi(0x90, 60, 100); go(600); if (on) x.web_midi(0xD0, 127, 0); go(100); });
  assert.ok(byAll > 3, "channel pressure: brighter, by " + byAll.toFixed(1) + " dB");
  // a soft note answers to it too, more than a hard one (issue 1), and does not crackle while the pressure moves
  {
    const x = (await WebAssembly.instantiate(wasm, {})).instance.exports; x._initialize?.(); x.web_boot();
    const take = (ms) => { const o = []; for (let k = 0; k < ms * 44.1 / 128; k++) { x.web_render(128); o.push(...new Float32Array(x.memory.buffer, x.web_out_l(), 128)); } return o; };
    const rms = (o) => 10 * Math.log10(o.reduce((a, v) => a + v * v, 0) / o.length + 1e-14);
    const bend = (o) => { let m = 0; for (let i = 2; i < o.length; i++) m = Math.max(m, Math.abs(o[i] - 2 * o[i - 1] + o[i - 2])); return m; };
    take(2600); x.web_midi(0xC0, 0, 0); take(300);   // (an electric piano)
    const up = {};
    for (const v of [45, 120]) {
      x.web_midi(0x90, 60, v); take(200); const plain = rms(take(200)); x.web_midi(0x80, 60, 0); take(900);
      x.web_midi(0x90, 60, v); take(150); x.web_midi(0xA0, 60, 127); const on = take(50), held = take(200);
      up[v] = rms(held) - plain;
      assert.ok(bend(on) < 2 * bend(held), "no crackle as the pressure comes on: " + bend(on).toFixed(4) + " " + bend(held).toFixed(4));
      x.web_midi(0x80, 60, 0); take(900);
    }
    // let go, a leant-on note rings out from where it was; played again while it sounds, no step in the wave
    const tail = {};
    for (const lean of [0, 127]) {                   // (as the same note does that nobody leant on)
      x.web_midi(0x90, 60, 45); take(900); x.web_midi(0xA0, 60, lean); take(300);
      const full = rms(take(60)); x.web_midi(0x80, 60, 0); take(15); tail[lean] = rms(take(40)) - full; take(1500);
    }
    assert.ok(tail[127] > tail[0] - 3, "let go: its tail goes on from there: " + JSON.stringify(tail));
    for (const p of [0, 35]) {
      x.web_midi(0xC0, p, 0); take(600); x.web_midi(0x90, 60, 45); take(300); x.web_midi(0xA0, 60, 127); const held = bend(take(200));
      x.web_midi(0x90, 60, 45); const again = bend(take(10));
      assert.ok(again < 4 * held, "struck again while leant on: no step, " + again.toFixed(4) + " " + held.toFixed(4));
      x.web_midi(0x80, 60, 0); take(900);
    }
    console.log(`leant on: a soft note ${up[45].toFixed(1)} dB louder, a hard one ${up[120].toFixed(1)}`);
    assert.ok(up[45] > 4 && up[45] > up[120] + 2 && up[120] > -1.5 && up[120] < 4, "a soft note gains the most: " + JSON.stringify(up));
  }
  const other = await brighter((x, go, on) => { x.web_midi(0x90, 60, 100); go(600); if (on) x.web_midi(0xA0, 61, 127); go(100); });
  assert.equal(other, 0, "aftertouch on another note: this one as it was");
  e.web_midi(0xC0, 40, 0); run(300);
  e.web_keys(1 << 7); run(300);
  const note = (e.web_test_midi_last() >> 8) & 127;
  e.web_key_press(7, 100); run(60);
  assert.equal(e.web_test_lean(note), 100, "the key's note is leant on");
  assert.equal(e.web_test_midi_last(), 0xA0 << 16 | note << 8 | 100, "out as that note's aftertouch");
  const n0 = e.web_test_midi_count(); run(200);
  assert.equal(e.web_test_midi_count(), n0, "nothing more goes out while it stays");
  e.web_keys(0); run(30);
  assert.equal(e.web_test_lean(note), 0, "key up: over");
  assert.equal(e.web_test_midi_last(), 0x80 << 16 | note << 8, "the note's end is the last thing out");
  e.web_key_press(7, 0); run(1500);
  // MIDI in: aftertouch on a note (over with the note), channel pressure on all
  e.web_midi(0x90, 64, 100); e.web_midi(0xA0, 64, 90); run(30);
  assert.equal(e.web_test_lean(64), 90, "aftertouch from outside");
  e.web_midi(0x80, 64, 0); run(30);
  assert.equal(e.web_test_lean(64), 0, "over with its note");
  e.web_midi(0x90, 64, 100); e.web_midi(0xA0, 64, 90); e.web_midi(0x90, 64, 0);
  assert.equal(e.web_test_lean(64), 0, "and with a note ended by a note-on of no velocity");
  e.web_midi(0xD0, 77, 0); run(30);
  assert.equal(e.web_test_lean(128), 77, "channel pressure");
  e.web_midi(0xD0, 0, 0); run(600);
  // a kit's pads take none
  e.web_midi(0xC0, 100, 0); run(300);
  e.web_keys(1 << 7); e.web_key_press(7, 127); run(60);
  assert.equal(e.web_test_midi_last() >> 16, 0x90, "a pad: no aftertouch out");
  e.web_keys(0); e.web_key_press(7, 0); run(300);
}

// ---- how hard a key is struck (src/touch.c): the readings of a press, as the FM-1's scan hands them over
{
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const fresh = async () => { const e = (await WebAssembly.instantiate(wasm, {})).instance.exports; e._initialize?.(); return e; };
  const ex = await fresh(), PLAIN = 0, DRIVEN = 1, TOP = 2;
  ex.web_test_touch_init();
  // a press of key k that lands at driven reading d: every other reading driven, when it asks for it
  const press = (k, d, n = 6) => { let v = 0; for (let i = 0; i < n && !v; i++) { ex.web_test_touch(k, 300, PLAIN); if (ex.web_test_touch_drive(k)) ex.web_test_touch(k, d, DRIVEN); v = ex.web_test_strength(k, 0); } return v; };
  const up = (k) => { for (let i = 0; i < 4; i++) ex.web_test_touch(k, 1023, PLAIN); ex.web_test_touch_forget(k); };
  assert.equal(ex.web_test_strength(3, 0), 100, "keys that have not read yet play as they always did, at once");
  for (const k of [2, 9]) {                                 // a unit whose keys read on another scale
    for (let i = 0; i < 8; i++) { ex.web_test_touch(k, 300, PLAIN); ex.web_test_touch(k, 930, DRIVEN); }
    assert.ok(ex.web_test_strength(k, 0) === 100 && ex.web_test_strength(k, 1) === 100, "never inside the scale: 100, with no wait");
    up(k);
  }
  for (let i = 0; i < 20; i++) ex.web_test_touch(21, 200, TOP);
  for (let i = 0; i < 6; i++) ex.web_test_touch(21, 204 | 1024, TOP);
  assert.equal(ex.web_test_strength(21, 0), 100, "the top keys too: the line's noise is no reading");
  assert.ok(press(3, 700) < 127 && press(3, 700) !== 100, "one press inside the scale: from now on they are read"); up(3);
  assert.equal(ex.web_test_strength(3, 0), 0, "and the next press is waited for");
  const at = [440, 560, 600, 650, 720, 800, 890].map((d) => { const v = press(3, d); up(3); return v; });
  assert.equal(at[0], 127, "the hardest landing is 127");
  // a key that has learnt nothing yet, as Mika's keys read in ordinary playing (read off the FM-1 2026-12-19: 650 .. 900,
  // the firmer ones 655 .. 700; pressed hard on request 450 .. 530)
  { const firm = press(3, 680); up(3);
    assert.ok(at[1] >= 116 && at[1] <= 122, "the usual firm landing plays about 119, not yet all of it: " + at[1]);
    assert.ok(firm >= 88 && firm <= 100, "a firmer press of a soft player is well up the scale: " + firm);
    const weak = press(3, 790); up(3);
    assert.ok(weak >= 66 && weak <= 80, "an ordinary one is well heard: " + weak);
    const light = press(3, 850); up(3);
    assert.ok(light >= 50 && light <= 64, "and a light one is not lost: " + light); }
  assert.ok(at.every((v, i) => v >= 36 && (!i || v < at[i - 1])), "softer landings are softer: " + at);
  ex.web_test_touch(4, 300, PLAIN); ex.web_test_touch(4, 800, DRIVEN);
  assert.equal(ex.web_test_strength(4, 0), 0, "one reading is not enough: it may have caught the key still falling");
  ex.web_test_touch(4, 300, PLAIN); ex.web_test_touch(4, 560, DRIVEN);
  const caught = ex.web_test_strength(4, 0);
  assert.equal(caught, at[1], "the lower reading counts");
  for (let i = 0; i < 5; i++) { ex.web_test_touch(4, 250, PLAIN); ex.web_test_touch(4, 531, DRIVEN); }
  assert.equal(ex.web_test_strength(4, 0), caught, "leaning on a held key does not change how it was struck");
  up(4); assert.equal(ex.web_test_strength(4, 0), 0, "let go: the next press is read anew");
  // a bounce: open for one reading is not a new press; a light touch that never sits is no strength yet
  press(5, 600); ex.web_test_touch(5, 1023, PLAIN); ex.web_test_touch(5, 300, PLAIN);
  assert.ok(ex.web_test_strength(5, 0) > 0, "one open reading is a bounce");
  ex.web_test_touch(6, 850, PLAIN); ex.web_test_touch(6, 1000, DRIVEN); ex.web_test_touch(6, 700, PLAIN); ex.web_test_touch(6, 990, DRIVEN);
  assert.equal(ex.web_test_strength(6, 0), 0, "a key not seated yet: wait");
  const lightest = ex.web_test_strength(6, 1);
  assert.equal(lightest, 36, "waited long enough: as light as can be, and still to be heard");
  ex.web_test_touch(7, 300, PLAIN); ex.web_test_touch(7, 1010, DRIVEN); ex.web_test_touch(7, 300, PLAIN); ex.web_test_touch(7, 950, DRIVEN);
  assert.equal(ex.web_test_strength(7, 0), 0, "two readings of a key that barely touches: it may be landing yet");
  ex.web_test_touch(7, 300, PLAIN); ex.web_test_touch(7, 600, DRIVEN);
  assert.equal(ex.web_test_strength(7, 0), at[2], "and there it is");
  // each key its own scale: a key whose pill reads lighter learns where its firm presses land
  {
    const hit = (k, d) => { const v = press(k, d); ex.web_test_touch_note(k, v); up(k); return v; };
    assert.equal(ex.web_test_touch_firm(10), 560, "a key not learnt yet: the usual firm landing");
    const first = hit(10, 560);
    assert.ok(first >= 116 && first <= 122, "a press as firm as that plays about 119: " + first);
    assert.equal(hit(11, 500), 127, "and one clearly firmer all of it");
    // key 13 reads firmer: its firm presses land at 490. A few teach it; one stray hit does little
    hit(13, 400);
    assert.ok(ex.web_test_touch_firm(13) >= 540, "one very hard hit: a quarter of the way, " + ex.web_test_touch_firm(13));
    for (let i = 0; i < 40; i++) hit(13, i % 4 ? 600 : 490);
    const f13 = ex.web_test_touch_firm(13);
    assert.ok(f13 >= 488 && f13 < 500, "it has learnt its firm landing: " + f13);
    assert.ok(Math.abs(hit(13, 490) - first) <= 3, "and that plays as a firm press does on the other keys");
    // soft playing teaches nothing, however long (issue 1: it made every press from a medium one on 125 .. 127)
    const steps = () => [800, 700, 640, 560].map((d) => hit(12, d));
    const was = steps();
    for (let i = 0; i < 2000; i++) hit(12, 690 + i % 200);
    assert.deepEqual(steps(), was, "after two thousand soft presses every press plays as before");
    assert.ok(was[0] < was[1] - 15 && was[1] < was[2] - 5 && was[2] < was[3] - 5 && was[1] < 100, "soft, medium and hard apart: " + was);
    for (let i = 0; i < 100; i++) hit(14, 200);
    assert.equal(ex.web_test_touch_firm(14), 480, "never past what the setting allows");
    // TOUCH: LIGHT, MEDIUM, HEAVY, FIXED. Apart when new, and still apart after a lot of hard playing
    const feel = {};
    for (const f of [0, 1, 2]) {
      ex.web_test_feel(f);
      assert.equal(ex.web_test_touch_firm(14), [620, 560, 500][f], "another setting: the keys start anew");
      feel[f] = [800, 700, 600, 520].map((d) => { const v = press(8, d); up(8); return v; });
      for (let i = 0; i < 60; i++) hit(9, 430);
      feel[f + 3] = [800, 700, 600, 520].map((d) => { const v = press(9, d); up(9); return v; });
      assert.ok([...feel[f], ...feel[f + 3]].every((v) => v >= 36), "nothing is lost");
    }
    console.log("TOUCH light " + feel[0] + ", medium " + feel[1] + ", heavy " + feel[2] + "; after hard playing " + feel[3] + " / " + feel[4] + " / " + feel[5]);
    for (const o of [0, 3]) for (const i of [0, 1, 2]) assert.ok(feel[o][i] > feel[o + 1][i] + 3 && feel[o + 1][i] > feel[o + 2][i] + 3, "the lighter the setting, the louder the same press");
    ex.web_test_feel(3);
    for (const d of [440, 600, 800, 890]) { assert.equal(press(8, d), 100, "FIXED: every press the same, at once"); up(8); }
    { const f = ex.web_test_touch_firm(8); hit(8, 420); assert.equal(ex.web_test_touch_firm(8), f, "and nothing is learnt"); }
    assert.equal(ex.web_test_strength(22, 0), 100, "the top keys too");
    ex.web_test_feel(1);
  }
  // what the keys have learnt keeps itself: into a sector of its own once all is quiet, and there again after a start
  {
    const KEYS_AT = 0xC7000, STORE_AT = 0x97000;
    const boot2 = async (nor) => { const x = await fresh(); if (nor) new Uint8Array(x.memory.buffer, x.web_nor(), x.web_nor_size()).set(nor); x.web_boot(); return x; };
    const go = (x, ms) => { for (let k = 0; k < ms * 44.1 / 128; k++) x.web_render(128); };
    const flash = (x) => new Uint8Array(x.memory.buffer, x.web_nor(), x.web_nor_size()).slice();
    const learn = (x, k, d, n) => { for (let j = 0; j < n; j++) { for (let i = 0; i < 4; i++) { x.web_test_touch(k, 300, PLAIN); if (x.web_test_touch_drive(k)) x.web_test_touch(k, d, DRIVEN); } x.web_test_touch_note(k, x.web_test_strength(k, 0)); for (let i = 0; i < 4; i++) x.web_test_touch(k, 1023, PLAIN); x.web_test_touch_forget(k); } };
    const kept = (x) => x.web_test_keys_kept() & 0xFFFF, erased = (x) => x.web_test_keys_kept() >> 16;
    const pages = (nor) => { let n = 0; for (let p = 0; p < 16; p++) if (nor.slice(KEYS_AT + p * 256, KEYS_AT + p * 256 + 256).some(b => b !== 0xFF)) n = p + 1; return n; };
    const blank = new Uint8Array((await fresh()).web_nor_size()).fill(0xFF);   // a flash with nothing in it
    let x = await boot2(blank); go(x, 3000);
    const start = flash(x);
    x.web_test_touch_init(); learn(x, 0, 650, 1);                   // (a first press inside the scale: the keys read)
    go(x, 8000);
    assert.equal(kept(x), 0, "nothing learnt worth keeping: the flash is left alone");
    learn(x, 4, 500, 12); learn(x, 9, 470, 12);
    const f4 = x.web_test_touch_firm(4), f9 = x.web_test_touch_firm(9);
    assert.ok(f4 < 520 && f9 < 500 && f9 < f4, "learnt: " + f4 + " " + f9);
    x.web_keys(1 << 3); go(x, 6000);
    assert.equal(kept(x), 0, "not while a key is held");
    x.web_keys(0); go(x, 2000);
    assert.equal(kept(x), 0, "nor right after: only when it has been quiet a while");
    for (let i = 0; i < 6; i++) { const q = new Uint8Array(x.memory.buffer, x.web_sysex_buf(), 6); q.set([0x7D, 0x6F, 0x72, 0x62, 9, 0x74]); x.web_sysex(6); go(x, 1500); }
    assert.equal(kept(x), 0, "nor while a computer is talking to it: a backup or sounds may be under way");
    go(x, 6000);
    assert.ok(kept(x) === 1 && erased(x) === 0, "quiet: what was learnt goes into the flash, one page, into erased flash with no erase");
    go(x, 70000);
    assert.equal(kept(x), 1, "and not again while nothing more is learnt");
    assert.equal(x.web_test_erase_loud(), 0, "never while something sounded");
    { const a = start, b = flash(x); let diff = 0;
      for (let i = 0; i < a.length; i++) if (a[i] !== b[i] && (i < KEYS_AT || i >= KEYS_AT + 0x1000)) diff++;
      assert.equal(diff, 0, "nothing outside the keys' own sector has changed: what SAVE keeps and the kept loop are as they were");
      assert.equal(pages(b), 1, "one page of it used"); }
    let y = await boot2(flash(x)); go(y, 3000);
    assert.ok(Math.abs(y.web_test_touch_firm(4) - f4) <= 2 && Math.abs(y.web_test_touch_firm(9) - f9) <= 2, "there again after a start: " + y.web_test_touch_firm(4) + " " + y.web_test_touch_firm(9));
    assert.equal(y.web_test_touch_firm(15), 560, "a key never played: the usual");
    y.web_test_touch_init(); learn(y, 0, 650, 1);
    assert.ok(Math.abs(y.web_test_touch_firm(4) - f4) <= 2, "the keys' start does not undo it");
    go(y, 8000);
    assert.equal(kept(y), 0, "nothing new learnt: nothing written");
    learn(y, 15, 450, 20); go(y, 8000);
    assert.ok(kept(y) === 1 && pages(flash(y)) === 2, "more learnt: the next page");
    // the power goes in the middle of a page: the record before it counts, and the next one goes after the broken page
    learn(y, 16, 450, 20); y.web_test_keys_fail(1); go(y, 70000);
    assert.equal(kept(y), 2, "(a page begun)");
    const cut = flash(y);
    let z = await boot2(cut); go(z, 3000);
    assert.ok(z.web_test_touch_firm(15) < 490 && Math.abs(z.web_test_touch_firm(4) - f4) <= 2, "a page cut off: the one before it counts: " + z.web_test_touch_firm(15));
    assert.equal(z.web_test_touch_firm(16), 560, "(what the broken one held is not there)");
    z.web_test_touch_init(); learn(z, 0, 650, 1); learn(z, 16, 450, 20); go(z, 8000);
    assert.ok(kept(z) === 1 && pages(flash(z)) === 4, "and the next record goes after the broken page");
    z = await boot2(flash(z)); go(z, 3000);
    assert.ok(z.web_test_touch_firm(16) < 490 && z.web_test_touch_firm(15) < 490, "and counts after the next start");
    // sixteen pages, then the sector is erased and it starts again; something else lying there is no record
    const junk = blank.slice(); for (let i = 0; i < 0x1000; i++) junk[KEYS_AT + i] = (i * 7 + 3) & 255;
    let w = await boot2(junk); go(w, 3000);
    assert.equal(w.web_test_touch_firm(4), 560, "another firmware's bytes there: the keys start as new ones");
    w.web_test_touch_init(); learn(w, 0, 650, 1); learn(w, 4, 450, 20); go(w, 8000);
    assert.ok(kept(w) === 1 && erased(w) === 1 && pages(flash(w)) === 1, "they are erased first, and the record is the first page");
    w = await boot2(flash(w)); go(w, 3000);
    assert.ok(w.web_test_touch_firm(4) < 490, "and it counts");
    // (a store laid out as before: SAVE and a start still work with the sector in use)
    w.web_buttons(1 << 7); go(w, 900); w.web_buttons(0); go(w, 1500);
    const saved = flash(w);
    assert.ok(saved.slice(STORE_AT, STORE_AT + 4).some(b => b !== 0xFF), "SAVE stores");
    w = await boot2(saved); go(w, 3000);
    assert.ok(w.web_test_touch_firm(4) < 490, "the keys are still there after a SAVE and a start");
    // the TOUCH setting: GLO, SELECT; kept with the keys, without SAVE, and not held up by a record just written
    assert.equal(w.web_test_feel_is(), 1, "MEDIUM until it is turned");
    w.web_buttons(1 << 5); go(w, 60); w.web_buttons(0); go(w, 60);
    const sel = (x, d) => { x.web_enc(EN.SELECT, d); go(x, 60); return x.web_test_feel_is(); };
    assert.deepEqual([sel(w, 1), sel(w, 1), sel(w, 1), sel(w, -1), sel(w, -1), sel(w, -1), sel(w, -1)], [2, 3, 3, 2, 1, 0, 0], "SELECT on GLO: LIGHT MEDIUM HEAVY FIXED, not round");
    go(w, 8000);
    assert.equal(kept(w), 1, "kept once it is quiet");
    sel(w, 1); sel(w, 1); go(w, 8000);
    assert.equal(kept(w), 2, "another one a moment later too, not a minute later");
    w.web_test_keys_fail(1); sel(w, 1); go(w, 30000);
    assert.equal(kept(w), 3, "one the flash does not take is not tried over and over");
    w = await boot2(flash(w)); go(w, 3000);
    assert.equal(w.web_test_feel_is(), 2, "after a start: the last one it took");
    // SAVE takes it along at once, however busy the cable: nothing is kept by itself meanwhile
    { const v = await boot2(flash(w)); go(v, 3000); v.web_buttons(1 << 5); go(v, 60); v.web_buttons(0); go(v, 60); sel(v, -1);
      const ask = () => { new Uint8Array(v.memory.buffer, v.web_sysex_buf(), 6).set([0x7D, 0x6F, 0x72, 0x62, 9, 0x74]); v.web_sysex(6); };
      for (let i = 0; i < 6; i++) { ask(); go(v, 1500); }
      assert.equal(kept(v), 0, "a computer talks to it: not kept by itself");
      ask(); v.web_buttons(1 << 7); go(v, 900); v.web_buttons(0); go(v, 60);
      assert.equal(kept(v), 1, "SAVE: at once");
      const u = await boot2(flash(v)); go(u, 3000); assert.equal(u.web_test_feel_is(), 1, "and there after a start"); }
    w.web_buttons(1 << 4); go(w, 60); w.web_buttons(0); go(w, 60); sel(w, 1);
    assert.equal(w.web_test_feel_is(), 2, "on another page SELECT is another thing's");
    // a record from before the setting (KEY1): keys learnt by soft playing become LIGHT and keep what they had; others MEDIUM
    const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xEDB88320 : c >>> 1; } return ~c >>> 0; };
    for (const [firm, want, now] of [[610, 0, 610], [700, 0, 620], [570, 1, 560], [500, 1, 500]]) {
      const nor = blank.slice(), r = Buffer.alloc(32);
      r.writeUInt32LE(0x3159454B, 0); r.writeUInt32LE(5, 4); r.fill((firm - 400) / 2, 8, 28); r.writeUInt32LE(crc(r.subarray(0, 28)), 28);
      nor.set(r, KEYS_AT);
      const o = await boot2(nor); go(o, 3000);
      assert.equal(o.web_test_feel_is(), want, "keys learnt at " + firm); assert.equal(o.web_test_touch_firm(7), now, "and what they had learnt, as far as the setting goes");
    }
  }
  // the seven top keys: how far the line rises above its rest
  const top = (k, rise) => { for (let i = 0; i < 20; i++) ex.web_test_touch(k, 200, TOP); ex.web_test_touch_forget(k); for (let i = 0; i < 3; i++) ex.web_test_touch(k, (200 + rise) | 1024, TOP); return ex.web_test_strength(k, 0); };
  const t = [20, 27, 34, 40, 43].map((r) => top(22, r));
  assert.ok(t.every((v, i) => v > 1 && (!i || v > t[i - 1])) && t[4] === 127, "the top keys, light to firm: " + t);
  ex.web_test_touch_forget(25);
  assert.equal(ex.web_test_strength(25, 1), 100, "a top key with no reading: 100");
  console.log("strength of a press, light to hard: " + [...at].reverse().join(" ") + "; top keys: " + t.join(" "));
}
{ // ... and what it does: the sound, the looper, the arpeggiator
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const fresh = async () => { const e = (await WebAssembly.instantiate(wasm, {})).instance.exports; e._initialize?.(); return e; };
  const SEQ = 9, ARP = 8, REC = 11;
  const start = async () => { const e = await fresh(); e.web_boot(); e.web_test_still(1); for (let k = 0; k < 900; k++) e.web_render(128); return e; };
  const tools = (e) => { const loud = (n) => { let m = 0; for (let k = 0; k < n; k++) { e.web_render(128); for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) m = Math.max(m, Math.abs(x)); } return m; };
    const tap = (b) => { e.web_buttons(1 << b); loud(30); e.web_buttons(0); loud(30); };
    const key = (k, v, n = 30) => { e.web_key_vel(k, v); e.web_keys(1 << k); const m = loud(n); e.web_keys(0); loud(n); return m; };
    return { loud, tap, key }; };
  const sent = (e) => e.web_test_midi_last() >>> 0;
  const heard = [];
  for (const v of [30, 70, 100, 127]) { const e = await start(); heard.push(tools(e).key(7, v, 120)); }
  assert.ok(heard[0] < heard[1] && heard[1] < heard[2] && heard[2] <= heard[3], "struck harder, louder: " + heard.map((x) => x.toFixed(3)));
  const plain = await start(), p = tools(plain); plain.web_keys(1 << 7); const was = p.loud(120);
  assert.equal(was, heard[2], "no strength given: 100, as before");
  const e = await start(), a = tools(e);                     // recorded step by step: each step keeps its strength
  a.tap(SEQ); a.tap(REC); a.tap(REC);
  for (const v of [20, 63, 100, 127]) a.key(5, v);
  assert.deepEqual([0, 1, 2, 3].map((i) => e.web_test_step(i)), [1, 1, 1, 1], "four steps");
  const kept = [0, 1, 2, 3].map((i) => e.web_test_step_vel(i));
  assert.ok([20, 63, 100, 127].every((v, i) => Math.abs(v - kept[i]) <= 5), "the steps keep how hard they were struck: " + kept);
  e.web_key_vel(0, 40); e.web_key_vel(4, 110); e.web_keys(1); a.loud(20); e.web_keys(1 | 1 << 4); a.loud(20); e.web_keys(0); a.loud(20);
  assert.ok(e.web_test_step(4) === 2 && Math.abs(e.web_test_step_vel(4) - 110) <= 5, "a chord: its hardest key's");
  const g = await start(), q = tools(g);                     // the arpeggiator: every note as hard as its key
  q.tap(ARP); g.web_key_vel(2, 33); g.web_key_vel(9, 120); g.web_keys(1 << 2 | 1 << 9);
  const seen = new Map();
  for (let k = 0; k < 600; k++) { g.web_render(128); const m = sent(g); if ((m >> 16 & 0xF0) === 0x90 && (m & 127)) seen.set(m >> 8 & 127, m & 127); }
  assert.deepEqual([...seen.entries()].sort((x, y) => x[0] - y[0]), [[55, 33], [62, 120]], "the arpeggiator plays each note as hard as its key was struck");
}
{ // FM KIT: sound, choke, live layering and playback on a background track
  const wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const boot = async (saved) => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports;
    e._initialize?.(); e.web_nor_erase();
    if (saved) new Uint8Array(e.memory.buffer, e.web_nor(), saved.length).set(saved);
    e.web_boot(); e.web_test_still(1);
    let sum = 0;
    const run = n => {
      let peak = 0;
      for (sum = 0; n--;) {
        e.web_render(128);
        for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) { peak = Math.max(peak, Math.abs(x)); sum += x * x; }
      }
      return peak;
    };
    run(900);
    if (!saved) { e.web_midi(192, 100, 0); run(30); }
    return {e, run, sum: () => sum, tap(b, n = 30) { e.web_buttons(1 << b); run(n); e.web_buttons(0); run(30); }};
  };
  const attacks = Array.from({length: 12}, () => new Set());
  for (let version = 0; version < 5; version++) {
    const {e, run, sum} = await boot();
    e.web_midi(192, 100 + version, 0); run(30);
    assert.equal(e.web_test_slot() & 255, 100 + version);
    assert.equal(e.web_test_tone(127), -128, "the standalone kit is gone");
    const peaks = new Set();
    for (let note = 60; note < 72; note++) {
      e.web_midi(144, note, 110);
      const peak = run(32);
      assert.ok(peak > .01 && peak < 1, "audible kit key " + note);
      peaks.add(sum());                 // (all of the hit: two toms of one sine peak alike)
      attacks[note - 60].add(sum());
      e.web_midi(128, note, 0); run(500);
    }
    assert.equal(peaks.size, 12, "distinct drum attacks");
    // After silence the motionless picture must still reflect the last patch.
    const picture = note => {
      e.web_midi(144, note, 100); run(30); e.web_midi(128, note, 0); run(1200);
      return new Uint16Array(e.memory.buffer, e.web_screen(), 240 * 240).slice(240 * 24, 240 * 212);
    };
    const kick = picture(60), snare = picture(62), hat = picture(66);
    assert.notDeepEqual(snare, kick, "snare has its own layout");
    assert.notDeepEqual(hat, snare, "hat has its own layout");
    assert.deepEqual(picture(60), kick, "kick restores its layout");
    e.web_enc(2, -1); run(30); e.web_enc(2, 1); run(30);
    assert.equal(e.web_test_slot() & 255, 100 + version, "PRESETS remembers the kit version");
  }
  assert.ok(attacks.every(a => a.size === 5), "all twelve pads change across the five kits");
  { // Copy AMP KIT, rename the copy by SysEx, then listen to the snare after a restart.
    const {e, run, tap} = await boot();
    e.web_midi(192, 104, 0); run(30);
    tap(7, 350);
    assert.equal(e.web_test_slot() & 255, 128);
    const sx = bytes => {
      new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set([0x7D, 0x6F, 0x72, 0x62, ...bytes]);
      e.web_sysex(bytes.length + 4); run(12);
      return Array.from(new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n()));
    };
    const blob = sx([8, 1, 0]).slice(8);
    blob.splice(118, 10, ...Buffer.from("MY AMP    "));
    blob[128] = -blob.slice(0, 128).reduce((a, b) => a + b) & 127;
    sx([0]); sx([7, 0, 0, 1, 0, ...blob]); sx([3, 1]);
    const copy = await boot(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice());
    assert.equal(copy.e.web_test_name(128, 0), 77);
    copy.e.web_midi(176, 0, 1); copy.e.web_midi(192, 0, 0); copy.run(40);
    const glass = await boot();
    glass.e.web_midi(192, 104, 0); glass.run(40);
    for (const x of [copy, glass]) x.e.web_midi(144, 62, 110);
    const other = await boot(); other.run(40); other.e.web_midi(144, 62, 110);     // (TAPE KIT: another snare; the reverb's slow drift makes the same one differ a little)
    const [c, g, o] = [copy, glass, other].map(x => (x.run(60), x.sum()));
    assert.ok(Math.abs(c / g - 1) < .03 && Math.abs(o / g - 1) > .2, `renaming a kit keeps the other drums (${[c, g, o].map(x => x.toFixed(2))})`);
  }
  const tail = async choke => {
    const {e, run} = await boot();
    e.web_midi(144, 70, 110); run(20); e.web_midi(128, 70, 0); run(5);
    if (choke) e.web_midi(144, 66, 110);
    run(20); e.web_midi(128, 66, 0); run(65);
    return run(20);
  };
  assert.ok(await tail(true) < .1 * await tail(false), "closed hat cuts off a released open hat");
  const {e, run, tap} = await boot();
  const SAVE = 7, SEQ = 9, PLAY = 10, REC = 11;
  tap(SAVE, 350);
  assert.equal(e.web_test_slot() & 255, 128, "SAVE copies TAPE KIT");
  for (const slot of [100, 128]) assert.ok(e.web_test_fx(slot, 0) & 64);
  tap(SEQ); tap(REC);
  e.web_keys(1 << 7); run(6); e.web_keys(0); run(5);
  e.web_keys(1 << 13); run(32);
  e.web_keys(1 << 13 | 1 << 9); run(10); e.web_keys(0); run(10);
  assert.deepEqual([e.web_test_step(0), e.web_test_step(1)], [2, 1], "layer the hat, then add a snare while holding it");
  halt(e, tap); tap(SAVE, 350);
  const again = await boot(new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice());
  assert.equal(again.e.web_test_step(0), 2, "drum chord survives restart");
  again.tap(SEQ); again.e.web_enc(0, 1); again.run(30);
  again.e.web_midi(192, 10, 0); again.run(30);
  again.e.web_buttons(1 << PLAY); again.run(10);
  assert.ok(again.e.web_test_part_live(1) >= 2, "drums play together behind the next instrument");
}
{ // SEL held and a track's key (F G A B): silent or back from the next bar on; SEL alone: the picked track, at once
  const e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_nor_erase(); e.web_boot();
  const run = (n) => { let p = 0; for (; n > 0; n--) { e.web_render(128); for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) p = Math.max(p, Math.abs(x)); } return p; };
  const tap = (b) => { e.web_buttons(1 << b); run(10); e.web_buttons(0); run(10); };
  const SEL = 1, HOME = 6, SEQ = 9, PLAY = 10, REC = 11, BAR = 689;                      // 120 a minute: 689 blocks to a bar
  const mute = () => e.web_test_mute() & 255, waits = () => e.web_test_mute() >> 8;
  const steps = () => [...Array(16).keys()].filter((i) => e.web_test_step(i));
  run(900); tap(SEQ); tap(REC); run(20);
  e.web_keys(1 << 12); run(40); e.web_keys(0); run(130);                                    // beat 1, 2 .. of track 1
  for (let k = 0; k < 3; k++) { e.web_keys(1 << 12); run(40); e.web_keys(0); run(132); }
  tap(REC); assert.equal(steps().length, 4, "four beats recorded");
  const toBeat = (b) => { let n = 0; while (e.web_test_beat(0) !== b && n++ < 2 * BAR) run(1); assert.ok(n < 2 * BAR, "the loop runs"); };
  const beatOf = () => e.web_test_beat(0);
  toBeat(1); const was = steps().join();
  e.web_buttons(1 << SEL); run(10);
  assert.equal(mute(), 0, "SEL held: nothing yet");
  assert.equal(e.web_lit_keys() & 0b1010101, 0b1010101, "the four tracks' keys are lit");
  e.web_keys(1 << 0); run(10);
  assert.deepEqual([mute(), waits()], [0, 1], "a track's key: it waits for the bar");
  e.web_keys(0); run(10); e.web_buttons(0); run(10);
  assert.deepEqual([mute(), waits()], [0, 1], "SEL let go after it: nothing more");
  let heard = 0, n = 0; while (!mute() && n++ < 2 * BAR) { run(1); heard = Math.max(heard, e.web_test_sounding(0)); }
  assert.ok(heard && beatOf() === 0 && n < BAR, "it plays on to the bar's end and is silent from the next one's first step");
  assert.equal(waits(), 0); assert.equal(e.web_test_sounding(0), 0, "nothing of it sounds over the bar");
  for (let k = 0; k < BAR; k++) { run(1); assert.equal(e.web_test_sounding(0), 0, "silent"); }
  // from HOME, back in; the page stays; two presses: nothing changes; other keys make no note meanwhile
  tap(HOME); toBeat(2); e.web_buttons(1 << SEL); run(12); e.web_keys(1 << 0); run(12); e.web_keys(0); run(12);
  assert.equal(waits(), 1); e.web_keys(1 << 0); run(12); e.web_keys(0); run(12); assert.equal(waits(), 0, "again before the bar: not");
  e.web_keys(1 << 0 | 1 << 2); run(12); e.web_keys(0); run(12); assert.equal(waits(), 3, "two at once");
  run(400);
  { const out = new Set(), go = (n) => { while (n--) { run(1); out.add(e.web_test_midi_last() >> 8 & 127); out.add(e.web_test_midi_last() & 127); out.add(e.web_test_midi_last() >> 16 & 127); } };
    toBeat(1); e.web_keys(1 << 3); go(12); e.web_buttons(0); go(12); e.web_keys(0); go(12);
    assert.ok(!out.has(56), "another key with SEL held is no note, nor when SEL goes up first");
    e.web_keys(1 << 3); go(12); e.web_keys(0); go(12); assert.ok(out.has(56), "without SEL it is"); }
  assert.deepEqual([mute(), waits()], [2, 0], "track 1 is back, track 2 silent");
  n = 0; while (!e.web_test_sounding(0) && n++ < BAR) run(1); assert.ok(n < BAR, "track 1 plays again");
  { // ALGORITHM on SEQ picks the version, as on HOME; on EDIT it wires the operators
    const x = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports; x._initialize?.(); x.web_nor_erase(); x.web_boot();
    const go = (n) => { while (n--) x.web_render(128); }, slot = () => x.web_test_slot() & 255; go(1000);
    for (const page of [HOME, SEQ, 8]) { const at = slot(); x.web_buttons(1 << page); go(12); x.web_buttons(0); go(12); x.web_enc(1, 1); go(20); assert.equal(slot(), at + 1, "the next version"); }
    const at = slot(); x.web_buttons(1 << 4); go(12); x.web_buttons(0); go(12); x.web_enc(1, 1); go(20); assert.equal(slot(), at, "EDIT: the same sound"); }
  // SEL alone on SEQ: at once, when let go; it takes the place of one waiting
  tap(SEQ); toBeat(1); e.web_buttons(1 << SEL); run(12); e.web_keys(1); run(12); e.web_keys(0); run(12); e.web_buttons(0); run(12);
  assert.equal(waits(), 1); e.web_buttons(1 << SEL); run(12); assert.equal(mute() & 1, 0); e.web_buttons(0); run(12);
  assert.deepEqual([mute() & 1, waits()], [1, 0], "SEL: silent at once"); tap(SEL); assert.equal(mute() & 1, 0, "and back");
  // SEL + REC and SEL + SELECT leave the tracks sounding
  e.web_buttons(1 << SEL); run(12); e.web_buttons(1 << SEL | 1 << REC); run(12); e.web_buttons(1 << SEL); run(12); e.web_buttons(0); run(12);
  assert.equal(mute() & 1, 0, "SEL + REC: not silenced");
  e.web_buttons(1 << SEL); run(12); e.web_buttons(1 << SEL | 1 << REC); run(12); e.web_buttons(1 << SEL); run(12); e.web_buttons(0); run(12);
  assert.equal(steps().join(), was, "the notes are as they were");
  // stopped before the bar: what waits is done; stopped, SEL and a key: a note as before
  toBeat(1); e.web_buttons(1 << SEL); run(12); e.web_keys(1); run(12); e.web_keys(0); run(12); e.web_buttons(0); run(12); halt(e, tap);
  assert.deepEqual([mute() & 1, waits()], [1, 0], "PLAY / STOP: it does not wait any longer");
  e.web_buttons(1 << SEL); run(12); e.web_keys(1 << 2); assert.ok(run(60) > 0.01, "stopped: the key plays"); e.web_keys(0); e.web_buttons(0); run(10);
}
{ // LENGTH on FREE: the first recording has no beat; REC on the "one" makes the tempo and the bars of it
  const SEL = 1, HOME = 6, SAVE = 7, SEQ = 9, PLAY = 10, REC = 11, MS = 44.1 / 128;
  const boot = async (nor) => {
    const e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
    e._initialize?.(); e.web_nor_erase(); if (nor) new Uint8Array(e.memory.buffer, e.web_nor(), nor.length).set(nor);
    e.web_boot();
    let at = 0;                                                                             // (blocks, so no rounding adds up)
    const run = (n) => { let p = 0; at += n; for (; n > 0; n--) { e.web_render(128); for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) p = Math.max(p, Math.abs(x)); } return p; };
    const until = (n) => run(Math.max(0, Math.round(n) - at));
    const tap = (b, n = 12) => { e.web_buttons(1 << b); run(n); e.web_buttons(0); run(12); };
    const loop = () => { const v = e.web_test_loop(); return { bars: v & 255, bpm: v >> 8 & 0xFFFF, open: v >> 24 & 1, free: v >> 25 & 1, playing: v >> 26 & 1 }; };
    const steps = () => [...Array(loop().bars * 16).keys()].filter((k) => e.web_test_step(k)).join();
    // beats: [when, how long, key ..], in beats of `bpm`, each up to `sloppy` ms off; then REC at beat `end`
    const play = (bpm, end, notes, sloppy = 0, press = REC) => {
      const b = 60000 / bpm * MS, t0 = at + 1, ev = [];
      notes.forEach(([w, l, ...ks], n) => { const j = n ? ((n * 7919) % 21 - 10) / 10 * sloppy * MS : 0; for (const k of ks) ev.push([w * b + j, 1 << k, 1], [(w + l) * b + j, 1 << k, 0]); });
      ev.push([end * b, 0, 2]); ev.sort((x, y) => x[0] - y[0]);
      let mask = 0;
      for (const [w, bit, on] of ev) { until(t0 + w); if (on === 2) break; mask = on ? mask | bit : mask & ~bit; e.web_keys(mask); }
      e.web_keys(0); tap(press);
    };
    run(900); return { e, run, tap, loop, steps, play };
  };
  const fresh = async () => { const m = await boot(); m.tap(SEQ); m.e.web_enc(6, -1); m.run(20); assert.equal(m.loop().free, 1, "LENGTH left of 1: FREE"); m.tap(REC); m.run(40); return m; };
  const eighths = (n) => [...Array(n).keys()].map((k) => [k / 2, .3, 7 + k % 5]);
  const beats = (n) => [...Array(n).keys()].map((k) => [k, .4, 7 + k % 5]);
  const cases = [
    [92, 8, beats(8), 2], [80, 8, beats(8), 2], [120, 4, beats(4), 1], [100, 8, eighths(16), 2], [140, 16, beats(16), 4], [76, 16, eighths(32), 4],
    [100, 12, eighths(24), 3], [88, 4, eighths(8), 1], [128, 8, [[0, 1, 0, 7], [1.5, .5, 9], [3, 1, 0], [4, 1, 0, 7], [5.5, .5, 9], [7, .5, 12]], 2]];
  await Promise.all(cases.map(async ([bpm, end, notes, bars]) => {
    const m = await fresh(); m.play(bpm, end, notes, 12);
    const l = m.loop();
    assert.deepEqual([l.bars, l.open, l.playing], [bars, 0, 1], `${bpm}: ${bars} bars`);
    assert.ok(Math.abs(l.bpm - bpm) <= 1, `${bpm} played, ${l.bpm} found`);
    assert.equal(m.steps(), [...new Set(notes.map((n) => Math.round(n[0] * 4)))].join(), `${bpm}: every note on its step`);
  }));
  const m = await fresh(), { e, run, tap, loop, steps, play } = m;
  // while it runs: open, nothing repeats, SELECT and SEL leave it alone; from HOME REC ends it as well
  e.web_keys(1 << 12); run(30); e.web_keys(0); run(300);
  assert.deepEqual([loop().open, loop().playing], [1, 1]);
  e.web_enc(0, 1); run(12); assert.equal(e.web_test_picked(), 0, "SELECT: it stays on its track"); tap(SEL); assert.equal(e.web_test_mute(), 0);
  run(1500); assert.ok(run(400) < .02, "no beat ticks, nothing comes back by itself");
  // SEL + REC: away with it, ready again
  e.web_buttons(1 << SEL); run(12); e.web_buttons(1 << SEL | 1 << REC); run(12); e.web_buttons(1 << SEL); run(12); e.web_buttons(0); run(12);
  assert.deepEqual([loop().open, loop().playing, e.web_test_rec(), steps()], [0, 0, 1, ""], "taken back: waiting for the first key");
  tap(HOME); play(100, 8, beats(8)); assert.deepEqual([loop().bars, loop().bpm, steps()], [2, 100, "0,4,8,12,16,20,24,28"], "ended from HOME");
  assert.ok(run(600) > .02, "the loop sounds");
  tap(SEQ); e.web_enc(0, 1); run(20); tap(REC); e.web_keys(1 << 3); run(40); e.web_keys(0); run(40); tap(REC);
  assert.deepEqual([loop().bars, loop().bpm], [2, 100], "the second track goes into it"); assert.ok(steps().length);
  // emptied one after the other: while a track is left it plays on, then it is FREE again
  e.web_buttons(1 << REC); run(300); e.web_buttons(0); run(20); assert.deepEqual([loop().playing, steps()], [1, ""]);
  if (e.web_test_rec()) tap(REC);
  e.web_enc(0, -1); run(20); e.web_buttons(1 << REC); run(300); e.web_buttons(0); run(20);
  assert.deepEqual([loop().playing, loop().free, e.web_test_rec()], [0, 1, 1], "nothing left: it stops and waits for a new first recording");
  // PLAY ends it and stands still; a note just before the end is the next round's first
  play(120, 4, [[0, .4, 7], [2, .4, 9], [3.95, .05, 11]], 0, PLAY);
  const first = loop().bpm; assert.ok(Math.abs(first - 120) <= 3, `about 120 (${first})`);
  assert.deepEqual([loop().bars, loop().playing, steps()], [1, 0, "0,8"], "PLAY: a loop, stopped");
  // emptied and played anew at another tempo: SEL + REC brings the one before back, in its own bars and tempo; again: the new one
  const back = () => { e.web_buttons(1 << SEL); run(12); e.web_buttons(1 << SEL | 1 << REC); run(12); e.web_buttons(1 << SEL); run(12); e.web_buttons(0); run(12); };
  e.web_buttons(1 << REC); run(300); e.web_buttons(0); run(20); if (e.web_test_rec() !== 1) tap(REC);
  play(90, 8, beats(8), 0, PLAY); assert.deepEqual([loop().bars, loop().bpm], [2, 90]);
  back(); assert.deepEqual([loop().bars, loop().bpm, steps()], [1, first, "0,8"], "the one before");
  back(); assert.deepEqual([loop().bars, loop().bpm, steps()], [2, 90, "0,4,8,12,16,20,24,28"], "and the new one"); back();
  // kept with the loop: FREE is still there after switching off
  tap(SAVE, 350); run(50);
  const nor = new Uint8Array(e.memory.buffer, e.web_nor(), e.web_nor_size()).slice(), n2 = await boot(nor);
  assert.deepEqual([n2.loop().free, n2.steps()], [1, "0,8"], "after switching off");
  // up from FREE: a loop with a beat, as before
  const o = await fresh(); o.tap(REC); o.tap(REC); o.e.web_enc(6, 1); o.run(20); assert.equal(o.loop().free, 0); o.tap(REC); o.e.web_keys(1); o.run(20); o.e.web_keys(0); o.run(20);
  assert.deepEqual([o.loop().open, o.loop().playing], [0, 1]);
  // never ended: after half a minute it ends by itself
  const q = await fresh(); q.e.web_keys(1); q.run(20); q.e.web_keys(0); q.run(10800);
  assert.deepEqual([q.loop().open, q.loop().playing, q.e.web_test_rec()], [0, 1, 0]);
}
{ // REC early or late at the end of a free recording: the notes say where the "one" was, and the loop goes on in the player's time
  const PLAY = 10, REC = 11, MS = 44.1 / 128, wasm = fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url));
  const riff = [[0, 1.4, 0, 7, 11], [1.5, .5, 16], [2, .5, 19], [2.5, .5, 16], [3, .5, 11], [3.5, .5, 14], [4, .9, 2, 9, 14], [5, .5, 18], [5.5, .5, 14], [6, .9, 4, 11, 16], [7, .5, 19], [7.5, .4, 18]];
  const boot = async () => {
    const e = (await WebAssembly.instantiate(wasm, {})).instance.exports; e._initialize?.(); e.web_nor_erase(); e.web_boot();
    let at = 0; const run = (n) => { for (; n > 0; n--, at++) e.web_render(128); }, tap = (b) => { e.web_buttons(1 << b); run(12); e.web_buttons(0); run(12); };
    const loop = () => { const v = e.web_test_loop(); return { bars: v & 255, bpm: v >> 8 & 0xFFFF, playing: v >> 26 & 1, stop: v >> 27 & 1 }; };
    run(900); tap(9); e.web_enc(6, -1); run(20); tap(REC); run(40);
    return { e, run, tap, loop, now: () => at, steps: () => [...Array(loop().bars * 16).keys()].filter((k) => e.web_test_step(k)).join() };
  };
  const want = riff.map((n) => n[0] * 4).join();
  await Promise.all([[84, -150], [84, -80], [84, 80], [84, 150], [84, 200], [110, 150], [110, -100], [96, 120, 1], [84, 150, 1]].map(async ([bpm, late, again]) => {
    const { e, run, loop, now, steps } = await boot(), b = 60000 / bpm * MS, t0 = now() + 1, ev = [], say = `${bpm}, REC ${late} ms${again ? ", the next round begun" : ""}: `;
    riff.concat(again ? [[8, 1, 0, 7, 11]] : []).forEach(([w, l, ...ks], n) => { const j = n && w < 8 ? ((n * 7919) % 21 - 10) * MS : 0; for (const k of ks) ev.push([w * b + j, 1 << k, 1], [(w + l) * b + j, 1 << k, 0]); });
    ev.push([8 * b + late * MS, 0, 2]); ev.sort((x, y) => x[0] - y[0]);
    let mask = 0; for (const [w, bit, on] of ev) { run(Math.max(0, Math.round(t0 + w) - now())); if (on === 2) break; mask = on ? mask | bit : mask & ~bit; e.web_keys(mask); }
    e.web_buttons(1 << REC); run(12); e.web_buttons(0); e.web_keys(0); run(12);
    assert.deepEqual([loop().bars, steps()], [2, want], say + "every note on its step"); assert.ok(Math.abs(loop().bpm - bpm) <= 1, say + loop().bpm);
    let was = e.web_test_beat(0), n = 0; while (n++ < 3000) { run(1); const x = e.web_test_beat(0); if (!x && was) break; was = x; }
    const off = (now() - t0 - (now() - t0 > 12 * b ? 16 : 8) * b) / MS; assert.ok(Math.abs(off) < 60, say + `the next "one" ${off.toFixed(0)} ms from the player's`);
  }));
  // PLAY: the loop stops when the bar is over; what is played over its end sounds on and starts nothing
  const { e, run, tap, loop } = await boot();
  tap(REC); tap(REC); e.web_enc(6, 1); run(20); tap(REC);                                    // one bar, 120: 689 blocks
  e.web_keys(1); run(40); e.web_keys(0); run(130); e.web_keys(1 << 7); run(40); e.web_keys(0); run(100);
  const beat = () => e.web_test_beat(0), to = (b) => { let n = 0; while (beat() === b && n++ < 1500) run(1); while (beat() !== b && n++ < 1500) run(1); assert.ok(n < 1500); };
  to(2); tap(PLAY); assert.deepEqual([loop().playing, loop().stop, e.web_test_rec()], [1, 1, 0], "PLAY: it waits for the bar, and records no more");
  let red = 0, green = 0; for (let k = 0; k < 120; k++) { run(1); const l = e.web_lit_buttons(); red += l >> PLAY & 1; green += l >> 14 & 1; } assert.ok(red > 30 && green > 30, "its light says so");
  let n = 0; while (loop().playing && n++ < 700) { assert.ok(beat() >= 2); run(1); } assert.ok(n > 100 && n < 700, "the bar is played to its end"); assert.equal(e.web_test_sounding(0), 0);
  e.web_keys(1 << 12); run(400); assert.equal(loop().playing, 0, "a chord on the one"); e.web_keys(0); run(60);
  tap(PLAY); to(1); tap(PLAY); tap(PLAY); assert.equal(loop().playing, 0, "twice: at once");
  tap(PLAY); to(3); to(0); tap(PLAY); assert.equal(loop().playing, 0, "a little after the bar line: at once");
  tap(PLAY); to(2); tap(PLAY); tap(REC); run(900); assert.deepEqual([loop().playing, loop().stop, e.web_test_rec()], [1, 0, 1], "REC while it waits: it goes on, recording");
  { // a note a little before its step, REC right after it, before the "one": it is not struck again; stopped at once, the next start has its first note
    const b = 60000 / 120 * MS, take = async (rate, at) => {                                // (quarter notes on the beats, then one at beat `at`; rate: a step is 1/4 or 1/8T)
      const x = await boot(); x.e.web_enc(4, rate); x.run(20);
      const t0 = x.now() + 1, hit = (w, k, l) => { x.run(Math.max(0, Math.round(t0 + w * b) - x.now())); x.e.web_keys(1 << k); x.run(l); x.e.web_keys(0); };
      for (let k = 0; k < 7; k++) hit(k, 7 + k % 5, 40); hit(at, 14, 6); x.e.web_buttons(1 << REC); x.run(6); x.e.web_buttons(0); return x;
    };
    const x = await take(-1, 7.54); let n = 0, heard = 0;
    while (x.e.web_test_beat(0) === 7 && n < 200) { x.run(1); n++; if (x.e.web_test_beat(0) === 7) heard += x.e.web_test_sounding(0); } assert.ok(n > 30); assert.equal(heard, 0, "not struck again");
    const y = await take(-3, 7.56); y.run(4); halt(y.e, y.tap); y.run(20);
    y.e.web_buttons(1 << PLAY); y.run(14); y.e.web_buttons(0); assert.ok(y.e.web_test_sounding(0) > 0, "PLAY: its first note is there"); }
}
{ // the looper looks like HOME: every track in its instrument's colour, brighter while it sounds; the picked track wide outside, the others small inside; HOME's ring in the middle
  const PLAY = 10, REC = 11, e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_nor_erase(); e.web_boot();
  const run = (n) => { while (n--) e.web_render(128); }, tap = (b) => { e.web_buttons(1 << b); run(12); e.web_buttons(0); run(12); };
  const rgb = (x, y) => { const v = new DataView(e.memory.buffer).getUint16(e.web_screen() + 2 * (y * 240 + x)); return [v >> 8 & 0xF8, v >> 3 & 0xFC, v << 3 & 0xF8]; };
  // the brightest place of a track's line (not the green mark going round), a little beside a step (from the left, where nothing is played)
  const line = (r) => { let best = [0, 0, 0]; for (let a = 250; a < 260; a++) for (let d = -4; d <= 4; d++) { const c = rgb(Math.round(120 + (r + d) * Math.sin(a * Math.PI / 180)), Math.round(121 - (r + d) * Math.cos(a * Math.PI / 180))); if (c[1] <= c[0] * 1.1 && c[0] + c[1] + c[2] > best[0] + best[1] + best[2]) best = c; } return best; };
  run(1000); for (let i = 0; i < 3; i++) { e.web_enc(2, 1); run(12); } tap(9); run(300);
  const hand = () => Math.abs(e.web_test_lpos() * 360 / (44100 * 60 * 4) - 255) < 25;   // (the green hand is where line() looks)
  const lit = (c) => c[0] + c[1] + c[2], orange = (c) => c[0] > c[1] * 1.3 && c[1] > c[2] * 1.3, grey = (c) => Math.max(...c) - Math.min(...c) <= 12 && lit(c) > 60;
  assert.ok(orange(line(72)) && grey(line(28)) && grey(line(38)) && grey(line(48)), `guitar on track 1, nothing on the others: ${line(72)} / ${line(28)}`);
  assert.ok(orange(rgb(136, 121)) || orange(rgb(135, 121)), "HOME's ring in the middle");
  tap(REC); e.web_keys(1); run(60); e.web_keys(0); run(30); tap(REC); run(300);
  e.web_enc(0, 1); run(20); e.web_enc(2, 1); run(300);                                       // track 2: the bass
  const red = (c) => c[0] > c[1] * 2 && c[0] > c[2] * 1.5;
  let most = 0, least = 999; for (let k = 0; k < 140; k++) { run(5); if (hand()) continue; assert.ok(orange(line(28)) && red(line(72)), `each its own: ${line(28)} / ${line(72)}`); most = Math.max(most, lit(line(28))); least = Math.min(least, lit(line(28))); }
  assert.ok(most > least * 1.8, `the guitar's line lights up as it sounds (${least} .. ${most})`);
  // track 1 without a sound of its own: it follows the keys, so it has their colour, and lights up as well. A sound of one's own in the hands: white, the ring in the middle too
  const HEAD = [0x7D, 0x6F, 0x72, 0x62], sx = (b) => { new Uint8Array(e.memory.buffer, e.web_sysex_buf(), 640).set(b); e.web_sysex(b.length); run(12); };
  sx([...HEAD, 9, 0x40]); const kept = [...new Uint8Array(e.memory.buffer, e.web_sysex_reply(), e.web_sysex_reply_n())].slice(6), sum = kept.slice(0, 154).reduce((x, y) => x + y) & 127;
  sx([...HEAD, 0x0A, 0x40, ...new Array(154).fill(0), 0]); run(300);
  most = 0; least = 999; for (let k = 0; k < 140; k++) { run(5); if (hand()) continue; assert.ok(red(line(28)), `the keys' colour: ${line(28)}`); most = Math.max(most, lit(line(28))); least = Math.min(least, lit(line(28))); }
  assert.ok(most > least * 1.8, `and it lights up (${least} .. ${most})`);
  const mine = kept.slice(0, 154); [..."MY SOUND 1"].forEach((ch, i) => { mine[4 + 118 + i] = ch.charCodeAt(0); });
  const total = mine.reduce((x, y) => x + y) & 127; sx([...HEAD, 0x0A, 0x41, ...mine, kept[154] === sum ? total : 128 - total & 127]); run(300);
  const sun = () => { let best = [0, 0, 0]; for (let x = 128; x < 146; x++) { const c = rgb(x, 121); if (lit(c) > lit(best)) best = c; } return best; };
  for (let k = 0; k < 140; k++) { run(5); assert.ok(grey(sun()), `the ring in the middle, white: ${sun()}`); }
}
{ // the looper shows the melody: the higher a note, the further out; a circle and the sun at every length; one hand, red while recording; STEP's ring only when it stands still or is turned
  const e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_nor_erase(); e.web_boot();
  const run = (n) => { while (n--) e.web_render(128); }, tap = (b) => { e.web_buttons(1 << b); run(20); e.web_buttons(0); run(20); }, turn = (k, n) => { for (let i = 0; i < Math.abs(n); i++) { e.web_enc(k, Math.sign(n)); run(25); } };
  const px = (x, y) => new Uint16Array(e.memory.buffer, e.web_screen(), 57600)[y * 240 + x], rgb = (x, y) => { const v = px(x, y), w = (v & 255) << 8 | v >> 8; return [w >> 11 << 3, (w >> 5 & 63) << 2, (w & 31) << 3]; };
  const playing = () => e.web_test_loop() >>> 26 & 1, stop = () => { if (playing()) { tap(10); run(1600); } assert.equal(playing(), 0); };
  const at = (a, from, to) => { for (let r = to; r > from; r--) if (px(Math.round(120 + r * Math.sin(a * Math.PI / 180)), Math.round(121 - r * Math.cos(a * Math.PI / 180)))) return r; return 0; };   // the outermost line there
  const whites = () => { let n = 0; for (let y = 42; y < 212; y++) for (let x = 30; x < 210; x++) n += rgb(x, y).every((c) => c > 220); return n; };
  run(1000); for (let i = 0; i < 3; i++) { e.web_enc(2, 1); run(12); } tap(9); tap(11);
  for (const k of [0, 4, 7, 12]) { e.web_keys(1 << k); run(20); e.web_keys(0); run(0.5 * 344 - 20 | 0); }                      // a note a beat, upwards
  const reds = () => { let n = 0; for (let y = 28; y < 216; y++) for (let x = 20; x < 220; x++) { const c = rgb(x, y); n += Math.abs(Math.hypot(x - 120, y - 121) - 91) < 3 && c[0] > 180 && c[1] < 100 && c[2] < 100; } return n; };
  assert.ok(reds() > 10, "recording: the hand is red"); tap(11); run(300); assert.equal(reds(), 0, "and then it is not");
  assert.ok(whites() < 8, `no ring for STEP while it plays (${whites()} px)`); turn(3, 1); assert.ok(whites() > 15, "but when STEP is turned"); stop(); turn(3, -1); run(700);
  assert.ok(whites() > 15, "and when the loop stands still");
  const steps = [...Array(16).keys()].filter((i) => e.web_test_step(i)); assert.equal(steps.length, 4);
  const far = steps.map((i) => at(i * 22.5, 50, 87)); assert.ok(far.every((r, i) => !i || r > far[i - 1] + 2), `the melody goes up, the line goes out: ${far}`);
  const sun = () => [130, 131, 132, 133, 134, 135, 136, 137].some((x) => px(x, 121)), marks = (n) => [...Array(n).keys()].every((i) => at(i * 360 / n, 88, 94));
  for (const bars of [2, 3, 4]) { turn(6, 1); run(700); assert.equal(e.web_test_loop() & 255, bars); assert.ok(sun() && marks(bars), `${bars} bars: the sun, a mark a bar`); const gaps = []; for (let a = 100; a < 350; a += 2) if (!at(a, 56, 88)) gaps.push(a); assert.ok(gaps.length < 4, `${bars} bars: a line all round, but at ${gaps}`); }
  turn(6, -3); const rest = () => { run(700); return new Uint16Array(e.memory.buffer, e.web_screen() + 480 * 42, 240 * 176).slice(); };
  for (const k of [3, 4, 5, 6]) { const was = rest(); assert.deepEqual(was, rest(), "stopped it stands still"); turn(k, k === 4 ? -2 : 3); const n = rest().reduce((m, x, i) => m + (x !== was[i]), 0); assert.ok(n > 4, `SEQ KNOB ${k - 2} is seen (${n} px)`); }
}
{ // SEQ, four long notes at RATE 1/4, GATE 100: how long they sound lies on the track's line, not beside it
  const e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_nor_erase(); e.web_boot();
  const run = (n) => { while (n--) e.web_render(128); }, tap = (b) => { e.web_buttons(1 << b); run(20); e.web_buttons(0); run(20); }, turn = (k, n) => { for (let i = 0; i < Math.abs(n); i++) { e.web_enc(k, Math.sign(n)); run(25); } };
  const px = (a, r) => new Uint16Array(e.memory.buffer, e.web_screen(), 57600)[Math.round(121 - r * Math.cos(a * Math.PI / 180)) * 240 + Math.round(120 + r * Math.sin(a * Math.PI / 180))];
  run(1000); for (let i = 0; i < 3; i++) { e.web_enc(2, 1); run(12); } tap(9); turn(4, -9); turn(5, 60);
  tap(11); for (const k of [0, 12, 2, 11]) { e.web_keys(1 << k); run(154); e.web_keys(0); run(18); } tap(11); if (e.web_test_loop() >>> 26 & 1) { tap(10); run(1600); } run(700);
  assert.ok([0, 1, 2, 3].every((i) => e.web_test_step(i)), "four quarters");
  let beside = 0;
  for (let a = 0; a < 360; a += 2) { if (a % 90 < 14 || a % 90 > 76) continue; let was = 0, two = 0; for (let r = 54; r < 89; r++) if (px(a, r)) { two |= was && r - was > 1; was = r; } beside += two; }
  assert.ok(beside < 3, `one line, not two (${beside} places)`);
}
{ // ARP looks like the looper: the notes in the instrument's colours, hollow, full while they sound; HOLD and LOOP a word with a light
  const ARP = 8, SEL = 1, e = (await WebAssembly.instantiate(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)), {})).instance.exports;
  e._initialize?.(); e.web_nor_erase(); e.web_boot();
  const run = (n) => { while (n--) e.web_render(128); }, tap = (b) => { e.web_buttons(1 << b); run(12); e.web_buttons(0); run(12); };
  const rgb = (x, y) => { const v = new DataView(e.memory.buffer).getUint16(e.web_screen() + 2 * (y * 240 + x)); return [v >> 8 & 0xF8, v >> 3 & 0xFC, v << 3 & 0xF8]; };
  const orange = (c) => c[0] > c[1] * 1.3 && c[1] > c[2] * 1.3 && c[0] > 60, dark = (c) => c[0] + c[1] + c[2] < 30;
  run(1000); for (let i = 0; i < 3; i++) { e.web_enc(2, 1); run(12); } tap(ARP); run(300);
  assert.ok(orange(rgb(136, 121)) || orange(rgb(135, 121)), "no notes yet: HOME's ring");
  e.web_keys(1 | 1 << 12); run(100);
  // two notes an octave apart, once round the spiral: the low one over the sun (120, 81), the high one right outside it (120, 57)
  let full = [0, 0], both = 0; const N = 400;
  for (let k = 0; k < N; k++) { run(3); const at = [rgb(120, 81), rgb(120, 57)].map((c) => !dark(c)); at.forEach((on, i) => { full[i] += on; }); both += at[0] && at[1]; assert.ok([81, 57].every((y) => [124, 125, 126].some((x) => orange(rgb(x, y)))), "both notes in the guitar's colour"); }
  assert.ok(full[0] > N / 8 && full[1] > N / 8 && full[0] + full[1] < N * 0.8 && !both, `each full while it sounds, one at a time: ${full}`);
  e.web_keys(0); run(300); assert.ok([124, 125, 126].every((x) => !orange(rgb(x, 81))) && [124, 125, 126].some((x) => !dark(rgb(x, 81))), "keys up: grey");
  const word = () => { let n = 0; for (let y = 30; y < 44; y++) for (let x = 180; x < 236; x++) n += rgb(x, y)[2] > 150; return n; };
  assert.equal(word(), 0); tap(SEL); run(300); assert.ok(word() > 40, "HOLD, top right");
}
// FX for a track or for ALL (KNOB 4), an effect only while SEL is held, what rings out, knobs turned fast
{
  const FX = 0, SEL = 1, HOME = 6, SEQ = 9, PLAY = 10, REC = 11, SELECT = 0, K1 = 3, K2 = 4, K4 = 6;
  const wasm = new WebAssembly.Module(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)));
  const boot = () => {
    const e = new WebAssembly.Instance(wasm, {}).exports;
    e._initialize?.(); e.web_nor_erase(); e.web_boot(); e.web_test_still(1);
    const run = n => { while (n--) e.web_render(128); };
    const loud = n => { let s = 0; for (let k = 0; k < n; k++) { e.web_render(128); for (const x of new Float32Array(e.memory.buffer, e.web_out_l(), 128)) s += x * x; } return Math.sqrt(s / (n * 128)); };
    const press = (b, n = 14) => { e.web_buttons(1 << b); run(n); e.web_buttons(0); run(14); };
    const turn = (k, n, gap = 60) => { for (let i = 0; i < Math.abs(n); i++) { e.web_enc(k, Math.sign(n)); run(gap); } };
    run(1000);
    return { e, run, loud, press, turn, hands: () => e.web_test_hands() >> 8, all: () => e.web_test_all() & 63, who: () => e.web_test_fxfor() & 255 };
  };
  { // no looper: SOUND or ALL, a click apart; the sound's own effects stay out of it
    const t = boot();
    t.press(FX, 420); assert.equal(t.hands(), 0, "FX held: the sound's effects off");
    t.turn(K4, 1); assert.equal(t.who(), 4, "KNOB 4: ALL");
    t.turn(SELECT, 1); t.press(SEL);
    assert.ok(t.all() === 2 && t.hands() === 0, "SEL on ALL: ALL's FILTER on, the sound's effects as they were");
    t.e.web_keys(1 << 20); const open = t.loud(150);
    t.turn(K2, -99, 8); t.run(200);
    const shut = t.loud(60); t.e.web_keys(0); t.run(1500);
    t.press(SEL); t.e.web_keys(1 << 20); const off = t.loud(150); t.e.web_keys(0); t.run(1500);
    assert.ok(shut < open / 4 && Math.abs(open / off - 1) < 0.15, `ALL's filter: open as good as off, shut far quieter (${off.toFixed(4)} ${open.toFixed(4)} ${shut.toFixed(4)})`);
    t.turn(K4, -1); assert.equal(t.who(), 0, "and back to the sound");
    t.press(SEL); assert.ok(t.hands() === 2 && t.all() === 0, "SEL: the sound's again");
    t.press(FX, 420); assert.equal(t.hands(), 0, "FX held");
  }
  { // with the looper: the tracks and ALL. A track is picked when the knob rests; on the way to ALL none is
    const t = boot();
    t.press(SEQ); t.press(FX);
    t.turn(K4, 2, 30); assert.equal(t.e.web_test_picked(), 0, "turning: track 1 still picked");
    t.run(200); assert.ok(t.e.web_test_picked() === 2 && t.who() === 2, "rested on 3: picked");
    t.turn(K4, 5, 30); t.run(300); assert.ok(t.e.web_test_picked() === 2 && t.who() === 4, "past 4 to ALL: 3 stays picked");
    t.turn(K4, -3, 30); t.run(300); assert.ok(t.e.web_test_picked() === 1 && t.who() === 1, "back to 2: picked");
    t.turn(K4, 1, 5); t.e.web_keys(1); t.run(20); assert.equal(t.e.web_test_picked(), 2, "a key right after: for the track turned to");
  }
  { // held SEL: the effect only so long; DELAY rings on after it, FX held shuts it at once
    const t = boot();
    t.press(FX, 420); t.turn(SELECT, 4);
    t.press(SEL); assert.equal(t.hands(), 16, "a tap: DELAY on and stays"); t.press(SEL); assert.equal(t.hands(), 0, "a tap: off");
    t.run(3000);
    const echo = how => {                             // a note, DELAY on for it; how loud it is 1.2 s after
      if (how) { t.e.web_buttons(1 << SEL); t.run(20); assert.equal(t.hands(), 16, "SEL down: on at once"); }
      t.e.web_keys(1 << 12); t.run(150); t.e.web_keys(0);
      if (how) { t.e.web_buttons(0); t.run(14); assert.equal(t.hands(), 0, "let go after a while: off again"); }
      if (how === 2) t.press(FX, 420); else t.run(434);
      const l = t.loud(150); t.run(6000); return l;
    };
    const dry = echo(0), thrown = echo(1), cut = echo(2);
    assert.ok(thrown > 3 * dry + 1e-4, `what was sent into DELAY rings on (${dry.toFixed(5)} -> ${thrown.toFixed(5)})`);
    assert.ok(cut < thrown / 3, `FX held: silent (${cut.toFixed(5)})`);
    assert.equal(t.e.web_test_fxfor() >> 8, 0, "rung out: nothing runs on");
    // SELECT, a page or another sound while SEL is down: nothing stays on that SEL switched for a moment
    t.e.web_buttons(1 << SEL); t.run(300); t.turn(SELECT, 1); t.e.web_buttons(0); t.run(20); assert.equal(t.hands(), 0, "SELECT while SEL is held");
    t.e.web_buttons(1 << SEL); t.run(300); t.e.web_buttons(1 << SEL | 1 << HOME); t.run(14); t.e.web_buttons(0); t.run(20); assert.equal(t.hands(), 0, "HOME while SEL is held");
  }
  { // DELAY on in silence for long, a note just before SEL is let go: its echo still comes
    const t = boot();
    t.press(FX, 420); t.turn(SELECT, 4);
    const late = on => { if (on) t.e.web_buttons(1 << SEL); t.run(1200); t.e.web_keys(1 << 12); t.run(40); t.e.web_keys(0); t.e.web_buttons(0); t.run(300); const l = t.loud(200); t.run(5000); return l; };
    const dry = late(0), wet = late(1);
    assert.ok(wet > 3 * dry + 1e-4, `a note struck just before SEL is let go rings on (${dry.toFixed(5)} -> ${wet.toFixed(5)})`);
  }
  { // ALL's REVERB let go while a track has REVERB of its own: the tail stays
    const t = boot(), REVERB = 5;
    t.press(FX, 420); t.turn(K4, 1); t.turn(SELECT, 5); t.turn(K2, 40); t.e.web_test_track(1, 0); t.e.web_test_track_fx(1, 1 << REVERB, REVERB, 1, 50, 30);
    const ring = on => { if (on) t.e.web_buttons(1 << SEL); t.run(30); t.e.web_keys(1 << 12); t.run(170); t.e.web_keys(0); t.run(60); t.e.web_buttons(0); t.run(250); const l = t.loud(60); t.run(5000); return l; };
    const dry = ring(0), wet = ring(1);
    assert.ok(wet > 3 * dry + 1e-5, `ALL's tail beside a track's (${dry.toFixed(6)} -> ${wet.toFixed(6)})`);
  }
  { // a free recording stays on its track: KNOB 4 does not pick another in the middle of it
    const t = boot(), LENGTH = 6;
    t.press(SEQ); t.turn(LENGTH, -1); t.press(REC); t.e.web_keys(1); t.run(60); t.e.web_keys(0); t.run(60);
    assert.ok(t.e.web_test_loop() >> 24 & 1, "a free recording runs");
    t.press(FX); t.turn(K4, 1, 30); t.run(300); assert.ok(t.e.web_test_picked() === 0 && t.who() === 0, "KNOB 4: still track 1");
    t.turn(K4, 4, 10); t.run(100);
  }
  for (let ms = 0; ms < 6; ms++) { // SEL and KNOB 4 in the same moment: what SEL switched stays switched
    const t = boot(); t.press(FX, 420); t.run(ms);
    t.e.web_enc(K4, 1); t.e.web_buttons(1 << SEL); t.run(14); t.e.web_buttons(0); t.run(14); assert.equal(t.hands(), 1, "SEL with KNOB 4: on");
  }
  { // a knob turned slowly is exact, turned fast it goes further, and never further than its end
    const t = boot();
    t.press(FX); t.turn(K4, 1); t.turn(SELECT, 1);
    const cut = () => t.e.web_test_all() >> 16 & 255, c0 = cut();
    t.turn(K2, -10, 60); assert.equal(cut(), c0 - 10, "ten slow clicks: ten steps");
    t.turn(K2, 10, 10); const c1 = cut(); assert.ok(c1 === 99, `ten fast ones: further (${c1})`);
    t.run(100); t.turn(K2, -30, 10); assert.equal(cut(), 9, "thirty fast ones: ninety steps");
    t.turn(K1, 1, 10); t.turn(K1, 1, 10); assert.equal(t.e.web_test_all() >> 8 & 255, 2, "a TYPE: one at a time, however fast");
  }
  // ---- a sound that is changed: fast knobs, kept edits, the sound before, a copy's name
  const EDIT = 4, K3 = 5, PRESET = 2, ALGO = 1, SAVE = 7;
  const i8 = v => (v << 24) >> 24, shape = t => { const v = t.e.web_test_shape(); return { tone: i8(v & 255), attack: i8(v >> 8 & 255), release: i8(v >> 16 & 255), before: v >> 24 & 1, edited: v >> 25 & 1 }; };
  { // turned fast: larger steps, a RATIO one at a time, and TONE stops in the middle
    const t = boot();
    t.press(HOME, 20); t.turn(K1, 10, 60); assert.equal(shape(t).tone, 10, "slow: a step a click");
    t.run(100); t.turn(K1, 10, 10); assert.ok(shape(t).tone >= 30, `fast: further (${shape(t).tone})`);
    t.run(100); let at0 = 0; for (let i = 0; i < 40; i++) { t.turn(K1, -1, 10); at0 |= shape(t).tone === 0; } assert.ok(at0 && shape(t).tone === -64, "through the middle, not past it");
    t.press(EDIT, 20); const r = t.e.web_test_op() >> 8 & 255; t.turn(K1, 4, 10); assert.equal(t.e.web_test_op() >> 8 & 255, r + 4, "RATIO: one at a time, however fast");
  }
  { // another sound and back: the edits are there; MIDI brings the sound as it is stored; SEL + HOME takes them back, and again gives them back
    const t = boot();
    t.press(HOME, 20); t.turn(K1, 9, 60); t.press(EDIT, 20); t.turn(K3, -5, 60); const lv = t.e.web_test_op() & 255; t.press(HOME, 20);
    t.turn(PRESET, 1, 60); assert.deepEqual([shape(t).tone, shape(t).edited], [0, 0], "the next sound as it came");
    t.turn(K1, 4, 60); t.turn(PRESET, -1, 60); assert.deepEqual([shape(t).tone, t.e.web_test_op() & 255, shape(t).edited], [9, lv, 1], "PRESETS back: with its edits");
    t.turn(PRESET, 1, 60); assert.equal(shape(t).tone, 4, "the other's too"); t.turn(PRESET, -1, 60);
    t.turn(ALGO, 1, 60); assert.equal(shape(t).tone, 0); t.turn(ALGO, -1, 60); assert.equal(shape(t).tone, 9, "ALGORITHM and back");
    t.e.web_midi(0xC0, 40, 0); t.run(30); t.e.web_midi(0xC0, 0, 0); t.run(30); assert.equal(shape(t).tone, 0, "over MIDI: as stored");
    t.turn(PRESET, 1, 60); t.turn(PRESET, -1, 60); assert.equal(shape(t).tone, 9, "and the edits are still there");
    const undo = () => { t.e.web_buttons(1 << SEL); t.run(40); t.e.web_buttons(1 << SEL | 1 << HOME); t.run(40); t.e.web_buttons(0); t.run(40); };
    undo(); assert.deepEqual([shape(t).tone, shape(t).edited, shape(t).before], [0, 0, 0], "SEL + HOME: undone");
    undo(); assert.deepEqual([shape(t).tone, t.e.web_test_op() & 255], [9, lv], "again: back");
    undo(); t.turn(PRESET, 1, 60); t.turn(PRESET, -1, 60); assert.equal(shape(t).tone, 0, "undone stays undone");
  }
  { // SEL held on HOME: the sound before; whatever else is touched is for the sound as it is
    const t = boot(), hold = (ms, more = 0) => { t.e.web_buttons(1 << SEL | more); t.run(Math.round(ms / 2.9)); };
    t.press(HOME, 20); hold(500); assert.equal(shape(t).before, 0, "nothing changed: nothing to compare"); hold(0); t.e.web_buttons(0); t.run(30);
    t.turn(K1, 20, 60); hold(200); assert.equal(shape(t).before, 0, "a short press: not"); hold(300); assert.deepEqual([shape(t).before, shape(t).tone], [1, 0], "SEL held: the sound before");
    t.e.web_buttons(0); t.run(30); assert.deepEqual([shape(t).before, shape(t).tone], [0, 20], "let go: with the edits");
    hold(500); t.turn(K1, 1, 30); assert.deepEqual([shape(t).before, shape(t).tone], [0, 21], "a knob meanwhile: turns the sound as it is"); t.run(600); assert.equal(shape(t).before, 0); t.e.web_buttons(0); t.run(30);
    hold(500); assert.equal(shape(t).before, 1); t.e.web_buttons(1 << SEL | 1 << EDIT); t.run(30); assert.deepEqual([shape(t).before, shape(t).tone], [0, 21], "a page meanwhile"); t.e.web_buttons(0); t.run(30); t.press(HOME, 20);
    hold(500); t.e.web_midi(0xC0, 40, 0); t.run(30); t.e.web_buttons(0); t.run(30); assert.equal(shape(t).tone, 0); t.turn(PRESET, 0); 
    t.e.web_midi(0xC0, 5, 0); t.run(30); t.turn(PRESET, -1, 60); assert.equal(shape(t).tone, 21, "a sound over MIDI meanwhile: the edits are kept");
    hold(500); t.e.web_buttons(1 << SEL | 1 << SAVE); t.run(900); t.e.web_buttons(0); t.run(60); assert.deepEqual([t.e.web_test_slot() & 255, shape(t).tone, shape(t).edited], [128, 21, 0], "SAVE meanwhile: what is saved is the sound as it is");
    // the loop plays: SEL and a key at once is a mute and nothing else
    t.turn(K1, 5, 60); t.press(SEQ); t.press(REC); t.e.web_keys(1); t.run(60); t.e.web_keys(0); t.run(60); t.press(REC); t.press(HOME, 20);
    hold(500); assert.equal(shape(t).before, 0, "the loop plays: SEL waits longer"); t.e.web_keys(1); t.run(60); t.e.web_keys(0); t.run(600); assert.equal(shape(t).before, 0, "SEL and a key: only the mute"); t.e.web_buttons(0); t.run(30);
    hold(900); assert.deepEqual([shape(t).before, shape(t).tone], [1, 21], "held longer: the sound before, a saved one's as it was saved"); t.e.web_buttons(0); t.run(30); assert.equal(shape(t).tone, 26);
  }
  { // SAVE held first and SEL with it: the edits are saved; an operator off is kept too; what was undone stays so, whatever MIDI did before
    const t = boot(), OP1 = () => t.e.web_test_oper() >> 0 & 63;
    t.press(HOME, 20); t.turn(K1, 20, 60); t.e.web_buttons(1 << SAVE); t.run(30); t.e.web_buttons(1 << SAVE | 1 << SEL); t.run(300); t.e.web_buttons(0); t.run(30);
    assert.deepEqual([t.e.web_test_slot() & 255, t.e.web_test_tone(128), shape(t).tone], [128, 20, 20], "SAVE, then SEL: saved with the edits");
    t.turn(PRESET, 1, 60); t.press(EDIT, 20); t.press(SEL, 20); assert.equal(OP1(), 1, "OP 1 off"); t.turn(PRESET, 1, 60); assert.equal(OP1(), 0); t.turn(PRESET, -1, 60); assert.equal(OP1(), 1, "and still off after another sound");
    const p = t.e.web_test_slot() & 255; t.press(HOME, 20); t.turn(K1, 7, 60); t.turn(PRESET, 1, 60); t.e.web_midi(0xC0, p, 0); t.run(30); assert.equal(shape(t).tone, 0); t.turn(K1, 3, 60);
    t.e.web_buttons(1 << SEL); t.run(14); t.e.web_buttons(1 << SEL | 1 << HOME); t.run(14); t.e.web_buttons(0); t.run(14);
    t.turn(PRESET, 1, 60); t.turn(PRESET, -1, 60); assert.deepEqual([t.e.web_test_slot() & 255, shape(t).tone], [p, 0], "undone, also the older edits");
  }
  { // sounds loaded from a computer: the edits of the one in the hands are kept
    const t = boot(), sx = b => { new Uint8Array(t.e.memory.buffer, t.e.web_sysex_buf(), 640).set(b); t.e.web_sysex(b.length); t.run(12); };
    t.press(HOME, 20); t.turn(K1, 9, 60);
    const v = [...Array(128).keys()].map(i => i < 118 ? 0 : 65), H = [0x7D, 0x6F, 0x72, 0x62]; v.push(-v.reduce((a, b) => a + b, 0) & 127);
    sx([...H, 0]); sx([...H, 2, 0, 0, 0x7F, 0x7F, ...v]); sx([...H, 3, 1]); assert.equal(t.e.web_test_slot() & 255, 128, "the loaded one plays");
    t.turn(PRESET, 1, 60); assert.deepEqual([t.e.web_test_slot() & 255, shape(t).tone], [0, 9], "and the edits are there");
  }
  { // a sound only heard from a computer: the instrument it was heard on has its edits still, and it is saved under its own name
    const t = boot(), sx = b => { new Uint8Array(t.e.memory.buffer, t.e.web_sysex_buf(), 640).set(b); t.e.web_sysex(b.length); t.run(12); };
    const v = [...Array(118).fill(0), ..."WOBBLE EP ".split("").map(c => c.charCodeAt(0))]; v.push(-v.reduce((a, b) => a + b, 0) & 127);
    t.press(HOME, 20); t.turn(K1, 9, 60); sx([0x7D, 0x6F, 0x72, 0x62, 1, ...v]); assert.equal(shape(t).tone, 0, "heard");
    t.turn(PRESET, 1, 60); t.turn(PRESET, -1, 60); assert.deepEqual([t.e.web_test_slot() & 255, shape(t).tone], [0, 9], "the instrument again, with its edits");
    sx([0x7D, 0x6F, 0x72, 0x62, 1, ...v]); t.e.web_buttons(1 << SAVE); t.run(300); t.e.web_buttons(0); t.run(30);
    assert.equal([...Array(10).keys()].map(k => String.fromCharCode(t.e.web_test_name(128, k))).join(""), "WOBBLE EP ", "saved under its own name");
  }
  { // ALL's effect held on with SEL stays on when a sound comes over MIDI
    const t = boot(); t.press(FX, 420); t.turn(K4, 1); t.turn(SELECT, 1); t.e.web_buttons(1 << SEL); t.run(200); assert.equal(t.all(), 2);
    t.e.web_midi(0xC0, 40, 0); t.run(30); assert.equal(t.all(), 2, "another sound: ALL's goes on"); t.e.web_buttons(0); t.run(30); assert.equal(t.all(), 0, "SEL let go: off");
  }
  { // a chord held while the two are compared goes on and does not crack
    const t = boot(); t.press(HOME, 20); t.turn(K1, 20, 60); t.e.web_keys(1 | 1 << 4 | 1 << 7); t.run(300);
    const step = ms => { let m = 0, was = null; for (let i = 0; i < ms * 44.1 / 128; i++) { t.e.web_render(128); const l = new Float32Array(t.e.memory.buffer, t.e.web_out_l(), 128); for (const x of l) { if (was !== null) m = Math.max(m, Math.abs(x - was)); was = x; } } return m; };
    const calm = step(200); t.e.web_buttons(1 << SEL); const there = step(500), v = t.loud(100); t.e.web_buttons(0); const back = step(200);
    assert.ok(v > 1e-3 && Math.max(there, back) < 2.5 * calm, `no crack: ${calm.toFixed(4)}, there ${there.toFixed(4)}, back ${back.toFixed(4)}`);
  }
  { // a copy's name: the instrument's with the next free number; its look stays
    const t = boot(), name = i => [...Array(10).keys()].map(k => String.fromCharCode(t.e.web_test_name(i, k))).join("");
    const look = n => { new Uint8Array(t.e.memory.buffer, t.e.web_sysex_buf(), 10).set([...n.padEnd(10)].map(c => c.charCodeAt(0))); return t.e.web_test_look(); };
    const copy = (n, k) => { const b = n.slice(0, 8).trim(); return b + (k > 9 && b.length > 7 ? "" : " ") + k; };
    for (let i = 0; i < 105; i++) for (const k of [2, 9, 10, 99]) assert.equal(look(copy(name(i), k)), look(name(i)), `${name(i)} -> ${copy(name(i), k)}: the same look`);
    for (const n of ["HELLO 2", "INIT", "2", " 2", "", "ZZ 100"]) assert.equal(look(n), -1, n);
    const save = () => { t.e.web_buttons(1 << SAVE); t.run(900); t.e.web_buttons(0); t.run(60); return name(t.e.web_test_slot() & 255); };
    t.press(HOME, 20); t.e.web_midi(0xC0, 55, 0); t.run(30); t.turn(K1, 5, 60);
    assert.equal(save(), "SOFT PLU 2"); t.turn(K1, 5, 60); assert.equal(save(), "SOFT PLU 2", "saved again: the same sound, the same name");
    t.e.web_midi(0xC0, 55, 0); t.run(30); t.turn(K1, 5, 60); assert.equal(save(), "SOFT PLU 3");
  }
  // ---- every knob is seen in the picture under the values, on every page; and the picture is one: HOME's ring in the middle
  for (const [page, b] of [["HOME", HOME], ["EDIT", EDIT], ["ENV", 2], ["GLO", 5], ["ARP", 8]]) {
    const t = boot(); t.press(b, 20);
    const pic = () => { t.run(700); return new Uint16Array(t.e.memory.buffer, t.e.web_screen() + 240 * 2 * 42, 240 * 176).slice(); };   // (the values, the names and the footer left out)
    t.e.web_keys(1 | 1 << 4 | 1 << 7); t.run(300); t.e.web_keys(0); t.run(1500);
    for (const k of [3, 4, 5, 6]) {
      const was = pic(), again = pic(); assert.deepEqual(was, again, page + ": at rest it stands still");
      t.turn(k, 6, 10); t.turn(k, -1, 60); let p = pic();
      if (p.every((x, i) => x === was[i])) { t.turn(k, -12, 10); p = pic(); }          // (it was at its end)
      const n = p.reduce((s, x, i) => s + (x !== was[i]), 0);
      if (page === "GLO" && k === 5) continue;                                       // (GLIDE is seen as it moves: below)
      if (page === "HOME" && k > 4) continue;                                        // (ATTACK, RELEASE: seen in the ring while it sounds)
      assert.ok(n > 4, `${page} KNOB ${k - 2} is seen in the picture (${n} px)`);
    }
    const at = (x, y) => t.e && new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600)[y * 240 + x];
    assert.ok([[120, 105], [120, 137], [104, 121], [136, 121]].every(([x, y]) => at(x, y) || at(x, y - 1) || at(x, y + 1) || at(x - 1, y) || at(x + 1, y)), page + ": the ring in the middle");
  }
  { // ENV, left to right: ATTACK moves the top to the right, SUSTAIN lifts the white line; a key let go early: a thin line from there to the end
    const t = boot(); t.press(2, 20); t.turn(6, 99, 10); t.run(700);
    const f = () => new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600), px = (x, y) => { const v = f()[y * 240 + x], w = (v & 255) << 8 | v >> 8; return [w >> 11 << 3, w >> 3 & 0xfc, w << 3 & 0xf8]; };
    const top = () => { let m = 0; for (let x = 20; x < 100; x++) { const [r, , b] = px(x, 72); if (b > 150 && r < 100) m = Math.max(m, x); } return m; };
    const a0 = top(); t.turn(3, 40, 10); t.run(700); const a1 = top(); assert.ok(a0 && a1 > a0 + 10, `ENV: ATTACK moves the top (${a0} -> ${a1})`);
    const line = () => { for (let y = 60; y < 200; y++) if (px(150, y).every((v) => v > 200)) return y; return 0; };
    const s0 = line(); t.turn(5, 30, 10); t.run(700); const s1 = line(); assert.ok(s1 && s1 < s0 - 25, `ENV: SUSTAIN lifts the line (${s0} -> ${s1})`);
    const thin = () => { let n = 0; for (let y = 60; y < 189; y++) for (let x = 172; x < 216; x++) { const [r, g, b] = px(x, y); n += r > 20 && r < 90 && Math.abs(r - g) < 12 && Math.abs(g - b) < 12; } return n; };
    t.turn(3, -99, 10); t.turn(3, 20, 10); t.run(700); const none = thin(); t.e.web_test_still(0); t.e.web_keys(1); t.run(60); t.e.web_keys(0); t.run(20); const some = thin(); assert.ok(some > none + 15, `ENV: let go before the sustain: a line down to the end (${none} -> ${some})`);
  }
  { // ... each operator from its own height: one with a low SUSTAIN, picked while the note fades, does not fall from the first one's
    const t = boot(); t.e.web_midi(0xC0, 45, 0); t.run(700); t.press(2, 20); t.turn(6, 99, 10); t.turn(0, 1, 60); t.turn(5, -99, 10); t.turn(5, 30, 60); t.turn(4, -99, 10); t.turn(3, -99, 10); t.turn(6, 99, 10); t.turn(0, -1, 60); t.run(700); t.e.web_test_still(0);
    const planet = () => { const f = new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600); let n = 0, sy = 0; for (let y = 60; y < 200; y++) for (let x = 158; x < 226; x++) { const v = f[y * 240 + x], w = (v & 255) << 8 | v >> 8; if ((w & 31) > 20 && (w >> 11) < 20) { n++; sy += y; } } return n ? sy / n : 0; };
    t.e.web_keys(1); t.run(1500); t.e.web_keys(0); t.run(30); const one = planet(); t.turn(0, 1, 30); const two = planet();
    assert.ok(one > 60 && one < 120 && two > one + 30, `ENV: each operator falls from its own height (${one.toFixed(0)}, ${two.toFixed(0)})`);
  }
  { // ... and its planet never leaps while a note sounds: short notes in a row, let go before the sustain, and one held to the end
    const t = boot(); t.e.web_midi(0xC0, 55, 0); t.run(300); t.press(2, 20); t.turn(4, -40, 20); t.turn(6, 30, 20); t.run(700); t.e.web_test_still(0);
    const planet = () => { const f = new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600), D = [[3, 0], [-3, 0], [0, 3], [0, -3], [2, 2], [-2, 2], [2, -2], [-2, -2], [1, 0], [0, 1], [-1, 0], [0, -1]];
      for (let y = 60; y < 198; y++) for (let x = 22; x < 220; x++) { const q = f[y * 240 + x]; if (q && D.every(([a, b]) => f[(y + b) * 240 + x + a] === q)) return [x, y]; } return null; };
    let far = 0, seen = 0, last = 0;
    for (const [hold, rest] of [[60, 40], [60, 40], [20, 80], [1500, 300]]) {
      let was = null; t.e.web_keys(1);
      for (let i = 0; i < hold + rest; i += 10) { if (i === hold) t.e.web_keys(0); t.run(10); const at = i >= 20 && planet(); if (at) { seen++; last = at[0]; if (was) far = Math.max(far, Math.hypot(at[0] - was[0], at[1] - was[1])); was = at; } }
    }
    assert.ok(seen > 100 && far < 40 && last > 150, `ENV: the planet goes its way without a leap (seen ${seen}, longest step ${far.toFixed(0)} px, last at x ${last})`);
    t.run(3000); t.turn(5, 60, 20); t.turn(6, 60, 20); t.run(700);   // two notes, the newer one's end first: the older one's planet is where it belongs, not on the way from the start
    t.e.web_midi(0x90, 60, 100); t.run(500); t.e.web_midi(0x90, 67, 100); t.run(300); t.e.web_midi(0x80, 60, 0); t.run(100); const at = planet(); assert.ok(at && at[0] > 80, `ENV: held (${at})`);
  }
  { // DIST is a tape: a high note driven hard gets next to nothing that is not its own overtone (folded back: a harsh, wrong tone), and a chord comes out at every GAIN about as loud
    const t = boot(), N = 8192, take = (gain, notes) => { t.e.web_test_track(1, 0); t.e.web_test_track_fx(1, 1, 0, gain, 99, 30); t.run(20); for (const n of notes) t.e.web_test_part_note(1, n, 100); t.run(60);
      const b = new Float64Array(N); for (let p = 0; p < N; p += 128) { t.e.web_render(128); b.set(new Float32Array(t.e.memory.buffer, t.e.web_out_l(), 128), p); } for (const n of notes) t.e.web_test_part_note(1, n, 0); t.run(1500); return b; };
    const b = take(80, [91]), f0 = 440 * 2 ** (22 / 12), bin = (hz) => { let re = 0, im = 0; for (let i = 0; i < N; i++) { const w = (0.5 - 0.5 * Math.cos(2 * Math.PI * i / N)) * b[i], a = 2 * Math.PI * hz * i / 44100; re += w * Math.cos(a); im += w * Math.sin(a); } return Math.hypot(re, im); };
    const own = bin(f0); let odd = 0; for (let k = 1; k < 60; k++) { const hz = k * 311, h = hz / f0; if (Math.abs(h - Math.round(h)) > 0.12) odd = Math.max(odd, bin(hz)); }
    for (const k of [15, 17, 19, 21, 23, 25]) { const hz = Math.abs(44100 - k * f0); if (Math.abs(hz / f0 - Math.round(hz / f0)) > 0.05) odd = Math.max(odd, bin(hz)); }
    assert.ok(own > 1 && odd < own / 300, `DIST: no wrong tones on a high note (${(20 * Math.log10(odd / own)).toFixed(0)} dB)`);
    const loud = [10, 30, 50, 80, 100].map((g) => { const x = take(g, [53, 57, 60, 64]); return 10 * Math.log10(x.reduce((s, v) => s + v * v, 0) / N); });
    for (const n of [48, 60, 67, 72]) {   // silence stays silence: nothing is left standing once the note is gone, driven as hard as it goes
      const s = boot(); s.e.web_midi(0xC0, 12, 0); s.e.web_test_keys_fx(1, 0, 100, 60, 100); s.run(50); s.e.web_midi(0x90, n, 100); s.run(200);
      const l = () => Math.max(...new Float32Array(s.e.memory.buffer, s.e.web_out_l(), 128).map(Math.abs)), on = l(); s.e.web_midi(0x80, n, 0); s.run(2000);
      assert.ok(on > 0.01 && l() < 1e-5, `DIST: silent after note ${n} (${on} -> ${l()})`);
    }
    assert.ok(Math.max(...loud) - Math.min(...loud) < 6 && loud[0] > -40, `DIST: GAIN turns the sound, not the loudness (${loud.map((v) => v.toFixed(1))} dB)`);
  }
  { // FILTER: RES is heard all over its knob, not only at the end of it, and never shrieks. DELAY: a tape, so a loud repeat is held together more than a soft one, and it all dies away. Snares and hats: hiss, not a few tones
    const peak = (t, n) => { let m = 0; for (let i = 0; i < n; i++) { t.e.web_render(128); for (const v of new Float32Array(t.e.memory.buffer, t.e.web_out_l(), 128)) m = Math.max(m, Math.abs(v)); } return m; };
    const ring = [0, 12, 60, 100].map((res) => { const t = boot(); t.e.web_midi(0xC0, 12, 0); t.run(30); t.e.web_test_keys_fx(3, 0, 45, 80, 30); t.e.web_test_keys_fx(3, 1, 0, 35, res); t.run(80); for (const n of [53, 57, 60, 64]) t.e.web_midi(0x90, n, 100); t.run(30); return peak(t, 250); });
    assert.ok(ring[1] < ring[0] * 1.15 && ring[2] > ring[0] * 1.6 && ring[3] > ring[2] && ring[3] < ring[0] * 3.5, `FILTER: RES (${ring.map((v) => v.toFixed(2))})`);
    const echo = [30, 125].map((v) => { const t = boot(); t.e.web_midi(0xC0, 104, 0); t.run(30); t.e.web_test_keys_fx(16, 4, 100, 90, 100); t.run(80); for (const n of [60, 62, 64, 69]) t.e.web_midi(0x90, n, v); const dry = peak(t, 200); t.run(40); const wet = peak(t, 100); t.run(9000); return [wet / dry, peak(t, 4)]; });
    assert.ok(echo[0][0] > 0.6 && echo[1][0] < echo[0][0] * 0.93 && echo[0][1] < 1e-5 && echo[1][1] < 1e-5, `DELAY: a tape (${echo.map((e) => e.map((v) => v.toFixed(3)))})`);
    // (a drum's hiss: how much of the sound above 1 kHz stands ten times out of what is around it. A few tones: half of it to all of it, a bell; noise, a dull one too: next to nothing)
    const N = 2048, tones = (x) => { const p = []; for (let k = 47; k < N / 2; k++) { const c = 2 * Math.cos(2 * Math.PI * k / N); let a = 0, b = 0; for (let i = 0; i < N; i++) { const v = x[i] * (0.5 - 0.5 * Math.cos(2 * Math.PI * i / N)) + c * a - b; b = a; a = v; } p.push(a * a + b * b - c * a * b); }
      const all = p.reduce((q, v) => q + v, 0); return p.reduce((q, v, i) => { const l = p.slice(Math.max(0, i - 24), i + 25).sort((a, b) => a - b); return v > 10 * l[l.length >> 1] ? q + v : q; }, 0) / all; };
    for (let kit = 0; kit < 5; kit++) for (const [name, note] of [["snare", 62], ["closed hat", 66], ["pedal hat", 68], ["open hat", 70]]) for (const vel of [50, 110]) {
      const t = boot(); t.e.web_midi(0xC0, 100 + kit, 0); t.run(60); t.e.web_midi(0x90, note, vel); const x = [], take = (n) => { for (let i = 0; i < n; i++) { t.e.web_render(128); x.push(...new Float32Array(t.e.memory.buffer, t.e.web_out_l(), 128)); } };
      take(30); t.e.web_midi(0x80, note, 0); take(20); const hit = tones(x.slice(400, 400 + N)), after = tones(x.slice(4000, 4000 + N));   // held; just let go
      assert.ok(Math.max(...x.map(Math.abs)) > 0.02 && hit < 0.35 && after < 0.35, `kit ${kit}, ${name} at ${vel}: hiss, not a bell (${(100 * hit).toFixed(0)}, ${(100 * after).toFixed(0)} % in tones)`);
      t.run(3000); x.length = 0; take(2); assert.ok(Math.max(...x.map(Math.abs)) < 1e-5, `kit ${kit}, ${name}: it ends`); }
  }
  { // LFO: it always turns, so by its colours: PITCH white, LEVEL orange, both gone at 0; RATE: more waves; SHAPE: a square one has two heights
    const t = boot(), T = 121; t.press(3, 20);
    const px = () => { t.run(700); return new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600).slice(); };
    const reach = () => { const f = px(), r = []; for (let a = 0; a < 720; a++) { let far = 0; for (let d = 30; d < 88; d++) { const v = f[Math.round(T - Math.cos(a * Math.PI / 360) * d) * 240 + Math.round(120 + Math.sin(a * Math.PI / 360) * d)]; /* (soft: any grey of it; RATE's planet is blue) */ if ((v >> 8 & 31) > 9 && (v & 0xF8) > 80) far = d; } r.push(far); } return r; };
    t.turn(5, -99, 10); t.turn(6, -99, 10); const none = reach(); assert.ok(none.every(x => !x), "PITCH at 0: no white line");
    t.turn(5, 99, 10); t.turn(4, -5, 60); t.turn(4, 3, 60);                      // SQR
    const count = () => { const r = reach().map((x, i, a) => x || a[i - 1] || a[i - 2] || 0); let n = 0; for (let i = 0; i < 720; i++) n += r[i] > 70 && r[(i + 719) % 720] <= 70; return n; };
    t.turn(3, -99, 10); const slow = count(); t.turn(3, 99, 10); const fast = count(); assert.ok(slow >= 2 && slow <= 5 && fast >= 8, `RATE: more waves round the ring (${slow} -> ${fast})`);
    const other = () => px().slice(240 * 42, 240 * 200).filter(v => { const w = (v & 255) << 8 | v >> 8; return (w >> 11) > 25 && ((w >> 5) & 63) > 20 && ((w >> 5) & 63) < 40 && (w & 31) < 8; }).length;
    const o0 = other(); t.turn(6, 99, 10); const o1 = other(); assert.ok(o1 > o0 + 100, `LEVEL: an orange line (${o0} -> ${o1})`);
  }
  { // LFO: LEVEL as deep as PITCH: both are seen
    const t = boot(); t.press(3, 20); t.turn(5, 99, 10); t.turn(6, 99, 10); t.run(700);
    const f = new Uint16Array(t.e.memory.buffer, t.e.web_screen() + 240 * 2 * 42, 240 * 150); let white = 0, orange = 0;
    for (const v of f) { const w = (v & 255) << 8 | v >> 8, r = w >> 11, g = w >> 6 & 31, b = w & 31; white += r > 26 && g > 26 && b > 26; orange += r > 26 && g < 22 && b < 10; }
    assert.ok(white > 60 && orange > 60, `PITCH and LEVEL as deep: ${white} white, ${orange} orange`);
  }
  { // ARP: a note an octave up stands right outside the same note, and OCT grows outwards
    const t = boot(); t.press(8, 20); t.press(1, 20); for (const k of [0, 4, 7]) { t.e.web_keys(1 << k); t.run(20); t.e.web_keys(0); t.run(20); } t.press(10, 20); t.run(700);
    const at = (x, y) => new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600)[y * 240 + x];
    const rings = () => { t.run(700); const r = []; for (let y = 84; y > 34; y--) if ([115, 125].every((x) => [-1, 0, 1].some((d) => at(x + d, y))) && !r.some((q) => q - y < 9)) r.push(y); return r; };   // up from the sun: the lowest note, and its octaves
    let was = 0; for (const o of [1, 2, 3]) { if (o > 1) t.turn(4, 1, 20); const r = rings(); assert.ok(r.length >= was, `OCT ${o}: ${r}`); if (o > 1) assert.ok(r.length > was, `OCT ${o} is a turn more: ${r}`); was = r.length; }
  }
  { // ARP: a single note, played twice or up and down: GATE is seen; two keys an octave apart with OCT 2: the one that sounds is lit, though another stands on its place
    for (const m of [3, 6]) {
      const t = boot(); t.press(8, 20); t.turn(3, m, 20); t.press(1, 20); t.e.web_keys(1); t.run(20); t.e.web_keys(0); t.run(20); t.press(10, 20);
      const pic = () => { t.run(700); return new Uint16Array(t.e.memory.buffer, t.e.web_screen() + 240 * 2 * 42, 240 * 176).slice(); };
      const was = pic(); t.turn(6, 6, 20); const n = pic().reduce((s, x, i) => s + (x !== was[i]), 0); assert.ok(n > 4, `one note, MODE ${m}: GATE is seen (${n} px)`);
    }
    const t = boot(); t.press(8, 20); t.turn(3, 1, 20); t.turn(4, 1, 20); t.turn(6, 40, 20); t.e.web_keys(1 | 1 << 12); t.run(400);
    const at = (x, y) => new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600)[y * 240 + x]; let lit = 0, all = 0;
    for (let i = 0; i < 400; i++) { t.run(3); all++; for (let y = 84, on = 0; y > 40; y--) if ([-3, 0, 3].every((d) => at(120 + d, y))) { if (++on > 4) { lit++; break; } } else on = 0; }
    assert.ok(lit > all * 0.8, `a note is lit nearly all the time with a long GATE: ${lit} of ${all}`);
  }
  { // ARP: GATE is seen however long the pass is
    const t = boot(); t.press(8, 20); t.turn(3, 3, 20); t.turn(4, 2, 20); t.e.web_keys(0b10010110101); t.run(300); t.e.web_keys(0); t.run(1500);
    const pic = () => { t.run(700); return new Uint16Array(t.e.memory.buffer, t.e.web_screen() + 240 * 2 * 42, 240 * 176).slice(); };
    let was = pic(); for (let i = 0; i < 4; i++) { t.turn(6, i ? 2 : -2, 20); const p = pic(), n = p.reduce((s, x, i) => s + (x !== was[i]), 0); assert.ok(n > 4, `GATE in a pass of 36 notes (${n} px)`); was = p; }
  }
  { // GLO: its numbers for a moment as it opens; TEMPO turned: the planet goes on from where it is
    const t = boot(); t.run(5000); t.e.web_test_still(0);
    const strip = () => { const f = new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600); let n = 0; for (let y = 10; y < 28; y++) for (let x = 0; x < 58; x++) { const v = f[y * 240 + x], w = (v & 255) << 8 | v >> 8; n += (w & 31) > 26 && w >> 11 < 14; } return n; };
    t.press(5, 20); t.run(60); assert.ok(strip() > 20, "GLO opened: TEMPO's number"); t.run(1200); assert.equal(strip(), 0, "then its name");
    const at = () => { const f = new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600); let sx = 0, sy = 0; for (let y = 60; y < 182; y++) for (let x = 60; x < 180; x++) { const v = f[y * 240 + x], w = (v & 255) << 8 | v >> 8; if (w === ((64 >> 3) << 11 | (150 >> 2) << 5 | 31)) { sx += x - 120; sy += 121 - y; } } return Math.atan2(sx, sy) * 57.3; };
    let a = at(); for (let i = 0; i < 12; i++) { t.turn(3, 1, 0); t.run(12); const b = at(), d = (b - a + 540) % 360 - 180; assert.ok(d > -4 && d < 25, `TEMPO turned: no leap (${d.toFixed(0)} degrees)`); a = b; }
  }
  { // GLO: GLIDE slides the white note to the key played, at 0 it is there at once
    const t = boot(); t.e.web_test_still(0); t.press(5, 20);
    const whites = () => { const f = new Uint16Array(t.e.memory.buffer, t.e.web_screen(), 57600), s = []; for (let y = 50; y < 190; y++) for (let x = 40; x < 200; x++) if (f[y * 240 + x] === 0xffff) { const r = Math.hypot(x - 120, y - 121); if (r > 61 && r < 71) s.push(Math.atan2(x - 120, 121 - y) * 57.3); } return s; };
    const go = () => { t.e.web_keys(1); t.run(600); t.e.web_keys(1 << 26); t.run(20); const w = whites(); t.e.web_keys(0); return w.reduce((a, b) => a + b, 0) / w.length; };
    const jump = go(); t.turn(5, 60, 10); t.run(400); const slide = go(); assert.ok(jump > 140 && slide < 60, `GLIDE: at 0 at the key (${jump.toFixed(0)}), above it on the way (${slide.toFixed(0)})`);
  }
}
console.log("ok");
// PUMP (ALL): a kit's kick pushes the other parts down and they come back; a kit is never pushed; no other drum does it
{
  const FX = 0, SEL = 1, SEQ = 9, SELECT = 0, K1 = 3, K2 = 4, K4 = 6;
  const wasm = new WebAssembly.Module(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)));
  const boot = (on, depth = 0, time = 0) => {
    const e = new WebAssembly.Instance(wasm, {}).exports;
    e._initialize?.(); e.web_nor_erase(); e.web_boot(); e.web_test_still(1);
    const run = n => { while (n--) e.web_render(128); };
    const press = b => { e.web_buttons(1 << b); run(14); e.web_buttons(0); run(14); };
    const turn = (k, n) => { for (let i = 0; i < Math.abs(n); i++) { e.web_enc(k, Math.sign(n)); run(60); } };
    const rec = n => { const o = []; for (let k = 0; k < n; k++) { e.web_render(128); o.push(...new Float32Array(e.memory.buffer, e.web_out_l(), 128)); } return o; };
    run(1000); e.web_midi(0xC0, 10, 0); run(60);                       // SOFT ORGAN: as loud as long as it is held
    press(FX); turn(K4, 1); turn(SELECT, 8); if (on) press(SEL); turn(K1, depth); turn(K2, time);
    e.web_test_keys_fx(0, 0, 0, 0, 0); e.web_test_track(1, 100); e.web_test_track(2, 10); run(60);
    return { e, run, rec, turn, press, all: () => e.web_test_all() >>> 0, who: () => e.web_test_fxfor() & 255 };
  };
  const rms = (o, from, to) => Math.sqrt(o.slice(from * 44.1 | 0, to * 44.1 | 0).reduce((a, x) => a + x * x, 0) / ((to - from) * 44.1));
  { // where it is: past REVERB, only on ALL
    const t = boot(true);
    assert.deepEqual([t.all() & 127, t.all() >> 8 & 255, t.all() >> 16 & 255, t.who()], [0, 60, 40, 4], "PUMP: DEPTH 60, TIME 40, on ALL");
    t.turn(5, 9); assert.equal(t.all() >>> 24, 0, "KNOB 3 has nothing to set");
    t.press(6); assert.equal(t.e.web_lit_buttons() >> FX & 1, 1, "FX is lit on HOME while PUMP is on"); t.press(FX);
    t.turn(K4, -1); t.press(SEL); assert.equal(t.e.web_test_hands() >> 8, 32, "back on a sound: REVERB is picked, not PUMP");
  }
  // the organ held under one drum hit; the hit alone (the kit's part, never pushed) taken away again
  const hear = (on, depth, time, part, pad, held = true) => {
    const t = boot(on, depth, time);
    if (held) { if (part === 0) t.e.web_midi(0x90, 60, 100); else t.e.web_test_part_note(part, 60, 100); }
    t.run(400); if (pad) t.e.web_test_part_note(1, pad, 120);
    return t.rec(500);
  };
  for (const part of [0, 2]) {
    const with_ = hear(true, 40, 0, part, 60), kick = hear(true, 40, 0, part, 60, false), calm = hear(true, 40, 0, part, 0);
    const organ = with_.map((x, i) => x - kick[i]), at = (a, b) => rms(organ, a, b) / rms(calm, a, b);
    assert.ok(at(15, 60) < 0.12, `part ${part}: the kick pushes it down (${at(15, 60).toFixed(3)})`);
    assert.ok(at(150, 200) > 0.25 && at(150, 200) < 0.95, `part ${part}: on its way back (${at(150, 200).toFixed(3)})`);
    assert.ok(Math.abs(at(400, 700) - 1) < 0.03, `part ${part}: all back after TIME (${at(400, 700).toFixed(3)})`);
    let most = 0; for (let i = 1; i < 2000; i++) most = Math.max(most, Math.abs(organ[i] - organ[i - 1]));
    let was = 0; for (let i = 1; i < 2000; i++) was = Math.max(was, Math.abs(calm[i] - calm[i - 1]));
    assert.ok(most < 1.5 * was, `part ${part}: no click (${(most / was).toFixed(2)})`);
  }
  const same = (a, b) => a.every((x, i) => x === b[i]);
  assert.ok(same(hear(true, 40, 0, 2, 62), hear(false, 40, 0, 2, 62)), "a snare pushes nothing");
  assert.ok(same(hear(true, 40, 0, 0, 60, false), hear(false, 40, 0, 0, 60, false)), "the kit itself is not pushed");
  const back = time => { const a = hear(true, 40, time, 2, 60), k = hear(true, 40, time, 2, 60, false); return rms(a.map((x, i) => x - k[i]), 200, 260); };
  assert.ok(back(50) < 0.5 * back(-40), "a longer TIME: longer down");
  { // the picture: both knobs change it, a kick moves it; not a line of it while it is off
    const t = boot(true); t.e.web_test_still(0); t.run(500);
    const shot = () => Buffer.from(t.e.memory.buffer.slice(t.e.web_screen() + 480 * 44, t.e.web_screen() + 480 * 212)).toString("latin1");
    t.e.web_test_still(1); t.run(60); const a = shot(); t.turn(K1, 20); t.run(400); const b = shot(); t.turn(K2, 20); t.run(400); const c = shot();
    assert.ok(a !== b && b !== c, "DEPTH and TIME are in the picture");
    t.e.web_test_still(0); t.e.web_test_part_note(1, 60, 120); t.run(20); assert.notEqual(shot(), c, "a kick is in the picture");
  }
}
{ // ARP over the loop: the loop plays on, the arpeggio on its clock; REC writes it into the picked track
  const mod = new WebAssembly.Module(fs.readFileSync(new URL("../build/emu/orrery.wasm", import.meta.url)));
  const SEL = 1, HOME = 6, ARP = 8, SEQ = 9, PLAY = 10, REC = 11, BEAT = 44100 * 60;
  const start = () => {
    const e = new WebAssembly.Instance(mod, {}).exports; e._initialize?.(); e.web_nor_erase(); e.web_boot(); e.web_test_still(1);
    const run = (n) => { while (n--) e.web_render(128); }, hold = (b, n) => { e.web_buttons(1 << b); run(n); e.web_buttons(0); run(14); }, tap = (b) => hold(b, 14);
    const turn = (k, d) => { for (let i = 0; i < Math.abs(d); i++) { e.web_enc(k, Math.sign(d)); run(30); } };
    const st = () => { const w = e.web_test_play(); return { mode: w & 3, playing: w >> 2 & 1, keys: w >> 12 & 255, rec: w >> 20 & 1, hold: w >> 21 & 3 }; };
    // the notes the arpeggiator starts in n blocks: how far from one of the loop's sixteenths each came
    const onsets = (n) => { const o = []; let was = e.web_test_arp_step(); while (n--) { const at = e.web_test_lpos(); e.web_render(128); if (e.web_test_arp_step() !== was) { was = e.web_test_arp_step(); const x = at % (BEAT / 4) / (BEAT / 4); o.push(Math.min(x, 1 - x)); } } return o; };
    run(1100); return { e, run, tap, hold, turn, st, onsets };
  };
  const loop = (t) => { t.tap(SEQ); t.tap(REC); for (const k of [7, 9, 7]) { t.e.web_keys(1 << k); t.run(20); t.e.web_keys(0); t.run(100); } t.tap(REC); assert.ok(t.st().playing && !t.st().rec, "a loop goes round"); };
  const steps = (e, n = 16) => Array.from({ length: n }, (_, i) => e.web_test_step_note(i));
  {
    const t = start(), e = t.e; loop(t); const kept = steps(e);
    t.tap(ARP); assert.deepEqual([t.st().mode, t.st().playing], [3, 1], "ARP: the loop plays on");
    assert.equal(e.web_lit_buttons() >> SEQ & 1, 1, "and SEQ stays lit");
    t.run(37); e.web_keys(1 << 4 | 1 << 11);
    const o = t.onsets(1400); assert.ok(o.length > 28 && o.slice(1).every((x) => x < 0.03), "each note starts with a step of the loop: " + o.slice(0, 6).map((x) => x.toFixed(2)));
    e.web_keys(0); t.run(40); assert.equal(e.web_test_sounding(4), 0, "keys let go: only the arpeggio ends"); assert.equal(t.st().playing, 1);
    assert.deepEqual(steps(e), kept, "nothing was written without REC");
    t.tap(SEQ); assert.deepEqual([t.st().mode, t.st().playing], [2, 1], "SEQ, with no notes held: the arpeggiator is off, the loop plays");
    t.tap(ARP); t.tap(SEL); e.web_keys(1 << 4); t.run(20); e.web_keys(0); t.run(20);
    t.tap(SEQ); assert.deepEqual([t.st().mode, t.st().keys, t.st().hold], [3, 1, 2], "SEQ, with HOLD: it goes on, and the keys play");
    t.tap(HOME); t.tap(PLAY); t.run(800); assert.deepEqual([t.st().playing, t.st().keys], [0, 1], "PLAY on HOME stops the loop, not the arpeggio");
    let was = e.web_test_arp_step(); t.run(300); assert.ok(e.web_test_arp_step() > was + 4, "which goes on alone");
    t.tap(PLAY); assert.equal(t.st().playing, 1); t.run(200); assert.ok(t.onsets(600).every((x) => x < 0.03), "the loop again: together again");
    t.tap(ARP); t.tap(PLAY); was = e.web_test_arp_step(); t.run(300); assert.ok(e.web_test_arp_step() === was && t.st().playing, "PLAY on ARP stops the arpeggio, not the loop");
    t.tap(PLAY); t.run(100); t.hold(ARP, 260); assert.deepEqual([t.st().mode, t.st().playing], [2, 1], "ARP held: off, the loop plays on");
    t.tap(ARP); t.tap(SEL); e.web_keys(1 << 4); t.run(20); e.web_keys(0); t.run(20); t.hold(SEQ, 260);
    was = e.web_test_arp_step(); t.run(300); assert.ok(t.st().mode === 1 && e.web_test_arp_step() > was + 4, "SEQ held: off, the arpeggio goes on");
  }
  { // recording it: an empty track, the arpeggiator at 1/8
    const t = start(), e = t.e; loop(t); const one = steps(e);
    t.turn(0, 1); t.tap(ARP); t.turn(5, -2); t.tap(SEL);
    for (const k of [4, 7, 11]) { e.web_keys(1 << k); t.run(20); e.web_keys(0); t.run(20); }
    t.tap(REC); assert.equal(t.st().rec, 1); t.run(1500);
    assert.equal(e.web_test_trate(), 1, "an empty track takes the arpeggiator's rate");
    const had = steps(e, 8); assert.ok(had.every((n) => [57, 60, 64].includes(n)) && new Set(had).size === 3, "every eighth has a note of it: " + had);
    t.tap(REC); assert.equal(t.st().keys, 0, "REC off: the arpeggiator lets go, the track has it");
    t.run(400); assert.equal(e.web_test_sounding(4), 0); let heard = 0; for (let i = 0; i < 700; i++) { t.run(1); heard |= e.web_test_sounding(1); } assert.ok(heard, "and plays it");
    t.tap(SEQ); e.web_buttons(1 << SEL); t.run(14); e.web_buttons(1 << SEL | 1 << REC); t.run(14); e.web_buttons(0); t.run(14);
    assert.ok(steps(e, 8).every((n) => !n), "SEL + REC takes it back"); t.turn(0, -1); assert.deepEqual(steps(e), one, "the other track is as it was");
  }
  { // REC with the loop standing still: it starts with the arpeggio, from the top
    const t = start(), e = t.e; t.tap(ARP); t.tap(SEL); for (const k of [4, 11]) { e.web_keys(1 << k); t.run(20); e.web_keys(0); t.run(20); }
    t.tap(SEQ); assert.deepEqual([t.st().mode, t.st().playing], [3, 0]); t.tap(REC); assert.equal(t.st().playing, 1, "REC starts the loop"); t.run(1600);
    assert.deepEqual(steps(e, 4), [57, 64, 57, 64], "from its first note");
    t.hold(REC, 260); t.run(1600); assert.deepEqual([t.st().rec, t.st().keys, steps(e, 2).sort().join()], [1, 2, "57,64"], "REC held: the track empty, the arpeggio recorded anew");
    t.turn(0, 1); t.run(1600); assert.ok(!t.st().rec && !t.st().keys && steps(e).every((n) => !n), "another track picked: the recording ends, nothing is written there");
    t.turn(0, -1); assert.deepEqual(steps(e, 2).sort(), [57, 64], "and the first one has it"); assert.equal(t.st().playing, 1);
  }
  { // over a track with notes: SEL + REC while it records brings them back for good; SEQ held: the arpeggio goes on
    const t = start(), e = t.e; loop(t); const one = steps(e); t.tap(ARP); t.tap(SEL); for (const k of [4, 11]) { e.web_keys(1 << k); t.run(20); e.web_keys(0); t.run(20); }
    t.tap(SEQ); t.tap(REC); t.run(900); assert.notDeepEqual(steps(e), one);
    e.web_buttons(1 << SEL); t.run(14); e.web_buttons(1 << SEL | 1 << REC); t.run(14); e.web_buttons(0); t.run(1600);
    assert.deepEqual([steps(e), t.st().rec, t.st().keys], [one, 0, 2], "taken back, and it stays so; the arpeggio plays on");
    t.tap(REC); t.run(400); t.hold(SEQ, 260); const was = e.web_test_arp_step(); t.run(300);
    assert.ok(t.st().mode === 1 && t.st().keys === 2 && e.web_test_arp_step() > was + 4, "SEQ held while it records: the arpeggio goes on");
  }
}
