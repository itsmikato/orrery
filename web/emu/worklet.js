// SPDX-License-Identifier: GPL-3.0-only
// orrery in an AudioWorklet: orrery.wasm is the whole firmware against a simulated FM-1 (web/hal_web.c). Each render
// quantum asks it for 128 frames, which runs the device's clock forward; between quanta the page's input goes in
// and, about 30 times a second (4 when the page is hidden), the screen, the lights and any changed flash go out.
// From Felucca's web/emu/worklet.js (hugelton/Felucca, GPL-3.0, Copyright (C) 2026 Leo Kuroshita (@kurogedelic),
// Hügelton Instruments), after X0X's (charlesvestal/fm1-x0x, GPL-3.0). Changed for orrery, 2026.

// The flash the page keeps: orrery's store (src/app.c, from 0x97000), only the sectors that hold something (an
// erased sector is all 0xFF). {offset: bytes}
export const STORE_AREAS = [[0x97000, 0xE0000]];
export function storeSectors(nor) {
  const out = {};
  for (const [a, b] of STORE_AREAS)
    for (let off = a; off < b; off += 4096) {
      const s = nor.subarray(off, off + 4096);
      if (s.some((v) => v !== 0xFF)) out[off] = s.slice();
    }
  return out;
}
export function restoreSectors(nor, sectors) {
  for (const [k, v] of Object.entries(sectors || {})) {
    const off = +k, b = v instanceof Uint8Array ? v : new Uint8Array(v);
    if (STORE_AREAS.some(([a, e]) => off >= a && off + 4096 <= e && off % 4096 === 0) && b.length === 4096)
      nor.set(b, off);
  }
}

export const HOLD_MS = 24;

// The panel's knobs from a MIDI controller (the page's Web MIDI in): CC 20..26 turn SELECT, ALGORITHM, PRESETS,
// KNOB 1..4 (the encoder roles), a detent a step; CC 27 sets MASTER (a pot on the FM-1: absolute in every mode). The
// firmware does not know them, so they stay here. mode, as the controller sends a turn:
//   abs  absolute (the default): by how far the value moves, so it takes over from anywhere without a jump; last:
//        the value each knob CC sent before (the first one only takes its place)
//   bin  relative, 64 +- n (65 = +1, 63 = -1)
//   twos relative, two's complement (1 = +1, 127 = -1)
//   sign relative, sign bit (1 = +1, 65 = -1)
// -> {role, n} | {master: 0..1023} | null (not one of them: on to the firmware)
// A backup written by tools/orrery_load.py --backup, put back: the sounds into their places, the settings, the
// tracks. ask(bytes) sends one of the firmware's messages (src/app.c app_sysex; without the F0 / F7) and gives
// its answer, as the page does through the worklet and a test does on the firmware itself. -> a line saying
// what went in; throws with one saying what did not
const BK_HEAD = [0x7D, 0x6F, 0x72, 0x62];
const bkCheck = (v) => (-v.reduce((a, b) => a + b, 0)) & 127;
export async function restoreBackup(b, ask, progress = () => {}) {
  if (!b || (b.orrery_backup ?? b.orbit_backup) !== 1 || !Array.isArray(b.sounds)) throw new Error("not a backup orrery_load.py wrote");
  const answer = async (body) => {              // -> [ok, n, a, b] of the firmware's "7F cmd ok nh nl ah al bh bl"
    const r = await ask([...BK_HEAD, ...body]);
    if (!r || r.length < 13 || r[4] !== 0x7F || r[5] !== body[0]) throw new Error("the instrument does not answer");
    return [r[6], r[7] << 7 | r[8], r[9] << 7 | r[10], r[11] << 7 | r[12]];
  };
  const sounds = b.sounds.filter((s) => s.place >= 1 && s.place <= 256 && s.voice?.length === 128 && s.settings?.length === 22);
  let done = 0;
  for (let at = 0; at < sounds.length; at += 64) {   // (in loads of 64: each is stored as a whole)
    const part = sounds.slice(at, at + 64);
    await answer([0]);
    for (let k = 0; k < part.length; k++) {
      const v = part[k].voice.map((t) => t & 127), x = part[k].settings.map((t) => t & 127), p = part[k].place - 1;
      const [ok, got] = await answer([7, k >> 7, k & 127, p >> 7, p & 127, ...v, bkCheck(v), ...x, bkCheck(x)]);
      if (!ok || got !== k + 1) throw new Error(`place ${part[k].place} was not taken (${done} sounds are in)`);
      progress(at + k + 1, sounds.length);
    }
    if ((await answer([3, part.length & 127]))[0] !== 1) throw new Error(`the sounds could not be stored (${done} are in)`);
    done += part.length;
  }
  let more = "";
  if (b.settings?.length === 11 && [4, 16].includes(b.patterns?.length)) {   // (16: from when there were sixteen patterns)
    const parts = [[0x7F, b.settings], ...b.patterns.slice(0, 4).map((d, i) => [i, d]).filter(([, d]) => d.length === 97)];
    if (b.tracks?.length === 4) parts.push(...b.tracks.map((d, i) => [0x40 + i, d]).filter(([, d]) => d.length === 154));
    if (b.more?.length === 20) parts.push(...b.more.map((d, i) => [0x50 + i, d]).filter(([, d]) => d.length === 144));
    for (const [i, raw] of parts) {
      const d = raw.map((t) => t & 127);
      if (!(await answer([0x0A, i, ...d, bkCheck(d)]))[0]) throw new Error("the sounds are in, but not the tracks and settings");
    }
    if (!(await answer([0x0B]))[0]) throw new Error("the sounds are in, but the tracks and settings could not be stored");
    more = ", the tracks and the settings";
  }
  return `${done} sounds${more} loaded (the backup of ${b.made ?? "?"})`;
}

export const KNOB_CC = 20, MASTER_CC = 27, KNOB_MODES = ["abs", "bin", "twos", "sign"];
export function midiKnob(last, cc, value, mode = "abs") {
  if (cc === MASTER_CC) return { master: Math.round(value * 1023 / 127) };
  const role = cc - KNOB_CC;
  if (role < 0 || role >= 7) return null;
  if (mode === "bin") return { role, n: value - 64 };
  if (mode === "twos") return { role, n: value < 64 ? value : value - 128 };
  if (mode === "sign") return { role, n: value < 64 ? value : 64 - value };
  const was = last[role];
  last[role] = value;
  return { role, n: was === undefined ? 0 : value - was };
}

if (typeof registerProcessor === "function") {
  const clock = globalThis.performance ? () => globalThis.performance.now() : () => Date.now();
  class Orrery extends AudioWorkletProcessor {
    constructor() {
      super();
      this.ex = null;
      this.sentDraws = -1;
      this.sentWrites = -1;
      this.sentLeds = "";
      this.lastFrame = 0;
      this.period = 1 / 30;
      this.busy = 0;
      this.frames = 0;
      this.queue = [];                                // button / key changes, each held >= HOLD_MS of device time
      this.nextOk = 0;
      this.port.onmessage = (e) => this.onMessage(e.data);
    }

    async onMessage(m) {
      if (m.type === "load") {
        try {
          const { instance } = await WebAssembly.instantiate(m.wasm, {});
          const ex = instance.exports;
          ex._initialize();
          ex.web_nor_erase();
          restoreSectors(new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()), m.sectors);
          ex.web_master(m.master ?? 700);
          ex.web_boot();
          this.ex = ex;
          this.sentWrites = ex.web_flash_writes_count() + ex.web_keep_count();
          this.port.postMessage({ type: "ready", rate: ex.web_sample_rate() });
        } catch (err) {
          this.port.postMessage({ type: "error", message: String(err && err.message || err) });
        }
        return;
      }
      const ex = this.ex;
      if (!ex) return;
      if (m.type === "buttons" || m.type === "keys") this.queue.push(m);
      else if (m.type === "enc") ex.web_enc(m.role, m.n | 0);
      else if (m.type === "master") ex.web_master(m.value | 0);
      else if (m.type === "midi") ex.web_midi(m.data[0] | 0, m.data[1] | 0, m.data[2] | 0);
      else if (m.type === "sysex") {              // one of the firmware's messages (a backup being loaded): its answer back
        const data = m.data.slice(0, 640);
        new Uint8Array(ex.memory.buffer, ex.web_sysex_buf(), 640).set(data);
        ex.web_sysex_reply_n();                   // (an answer nobody fetched: forgotten)
        ex.web_sysex(data.length);
        const n = ex.web_sysex_reply_n();
        this.port.postMessage({ type: "sysex", id: m.id, data: Array.from(new Uint8Array(ex.memory.buffer, ex.web_sysex_reply(), n)) });
      }
      else if (m.type === "visible") this.period = m.on ? 1 / 30 : 1 / 4;
    }

    publish() {
      const ex = this.ex, mem = ex.memory.buffer;
      const msg = { type: "frame" };
      const leds = [ex.web_lit_buttons(), ex.web_lit_keys(), ex.web_lit_level(0), ex.web_lit_level(1), ex.web_lit_level(2), ex.web_lit_level(3)];
      const key = leds.join(",");
      if (key !== this.sentLeds) {
        this.sentLeds = key;
        msg.leds = leds;
      }
      if (this.frames >= 44100) {                     // the share of real time spent running the device
        msg.load = this.busy / (this.frames / 44.1);
        this.busy = this.frames = 0;
      }
      const transfer = [];
      const draws = ex.web_screen_draws();
      if (draws !== this.sentDraws) {
        this.sentDraws = draws;
        msg.fb = new Uint16Array(mem, ex.web_screen(), 240 * 240).slice();
        transfer.push(msg.fb.buffer);
      }
      const writes = ex.web_flash_writes_count() + ex.web_keep_count();
      if (writes !== this.sentWrites) {               // a save is done within one main-loop pass: whole here
        this.sentWrites = writes;
        msg.sectors = storeSectors(new Uint8Array(mem, ex.web_nor(), ex.web_nor_size()));
      }
      if (msg.leds || msg.fb || msg.sectors || msg.load !== undefined) this.port.postMessage(msg, transfer);
    }

    // A click's down and up can arrive within one render quantum, but the FM-1's contacts never close for less than
    // its debounce, and the UI reads them once a frame: each change of the buttons or the keys stays HOLD_MS of the
    // device's time before the next one goes in (a tap: down for a frame and more, then up).
    input() {
      const ex = this.ex, now = ex.web_now_ms();
      while (this.queue.length && now - this.nextOk >= 0) {
        const m = this.queue.shift();
        if (m.type === "buttons") ex.web_buttons(m.mask >>> 0);
        else ex.web_keys(m.mask >>> 0);
        this.nextOk = now + HOLD_MS;
      }
    }

    process(inputs, outputs) {
      const ex = this.ex;
      if (!ex) return true;
      if (this.queue.length) this.input();
      const out = outputs[0], n = out[0].length;
      const t0 = clock();
      ex.web_render(n);
      this.busy += clock() - t0;
      this.frames += n;
      out[0].set(new Float32Array(ex.memory.buffer, ex.web_out_l(), n));
      if (out[1]) out[1].set(new Float32Array(ex.memory.buffer, ex.web_out_r(), n));
      if (currentTime - this.lastFrame >= this.period) {
        this.lastFrame = currentTime;
        this.publish();
      }
      return true;
    }
  }
  registerProcessor("orrery", Orrery);
}
