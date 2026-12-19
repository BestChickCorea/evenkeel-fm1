// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - your own WAV files as the FM-1's wave ROM (0.9.19). The page turns them into a swapped wave ROM
// (firmware/evk_page.c, 0x77/0x78) on the computer: nothing is uploaded anywhere.
//
// What it makes, all little-endian:
//   "EKSW" u16 1 u16 waves replaced, u32 the EKPR's bytes, u32 the CRC32 of the names and the EKPR, u32 the CRC32
//   of the built-in ROM's first part (the one in the firmware package), u16 the names' bytes (124 x 10), 10 bytes 0;
//   the names (each wave's, as the FM-1's screen shows it: from your file's name; empty where the built-in name
//   stays), then an EKPR (desktop/PocketRom.h): waves 1-124, the 32
//   single cycles (125-156) and the model engines' entries (157 on). An entry whose data is the built-in ROM's first
//   part keeps its offset there with bit 31 set (it costs nothing); every other wave's data is in the swapped ROM.
//   It fills the flash the rest of the built-in ROM had (0x93000-0xE0000): 314,120 bytes after the header and names.
//
// The waves are packed as desktop/PocketRom.cpp packs Evenkeel's (this is its port): one recording a wave (the one
// nearest the middle of the keyboard), at the lowest rate that keeps all but -30 dB of its sound (up to 22,050 Hz
// for a looped wave, 32,000 for a one-shot), its attack and a short crossfaded loop, or a one-shot faded where its
// share ends, 4:1 as IMA ADPCM. The bytes are shared out so the whole ROM fits: what needs little gives the rest to
// what needs more. Waves you don't replace keep the built-in ones: free when they're in the firmware package, copied
// when they're not, and a built-in one-shot is shortened too when the space runs out.

export const NAME = 10, NAMES = 124 * NAME;          // each wave's name on the FM-1's screen
export const SWAP_ROOM = 0xE0000 - 0x93000 - 32 - NAMES;     // the EKPR's bytes at most
export const WAVES = 124;
const HEADER = 12, ENTRY = 24;

const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
  107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
  876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
  5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
  27086, 29794, 32767];
const ADJ = [-1, -1, -1, -1, 2, 4, 6, 8];
const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const rd16 = (b, o) => b[o] | b[o + 1] << 8;
const rd32 = (b, o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
const wr16 = (b, o, v) => { b[o] = v & 255; b[o + 1] = (v >>> 8) & 255; };
const wr32 = (b, o, v) => { for (let i = 0; i < 4; i++) b[o + i] = (v >>> (8 * i)) & 255; };
export function crc32(data, c = 0) {
  c = ~c;
  for (let i = 0; i < data.length; i++) { c ^= data[i]; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); }
  return ~c >>> 0;
}

// ---- the codec
export function adpcmEncode(x, st) {
  const s = clamp(Math.round(x * 32767), -32768, 32767);
  let diff = s - st.p, step = STEP[st.i], code = 0;
  if (diff < 0) { code = 8; diff = -diff; }
  let delta = step >> 3;
  if (diff >= step) { code |= 4; diff -= step; delta += step; }
  step >>= 1; if (diff >= step) { code |= 2; diff -= step; delta += step; }
  step >>= 1; if (diff >= step) { code |= 1; delta += step; }
  st.p = clamp(st.p + ((code & 8) ? -delta : delta), -32768, 32767);
  st.i = clamp(st.i + ADJ[code & 7], 0, 88);
  return code;
}
export function adpcmDecode(code, st) {
  const step = STEP[st.i];
  let delta = step >> 3;
  if (code & 4) delta += step;
  if (code & 2) delta += step >> 1;
  if (code & 1) delta += step >> 2;
  st.p = clamp(st.p + ((code & 8) ? -delta : delta), -32768, 32767);
  st.i = clamp(st.i + ADJ[code & 7], 0, 88);
  return st.p / 32768;
}

// ---- reading WAV files
// "C3", "f#2", "Bb-1" (Yamaha's octaves: C3 = 60); -1 if not a note name
export function parseNoteName(t) {
  if (t.length < 2 || t.length > 4) return -1;
  const pc = { A: 9, B: 11, C: 0, D: 2, E: 4, F: 5, G: 7 }, c = t[0].toUpperCase();
  if (!(c in pc)) return -1;
  let note = pc[c], i = 1;
  if (t[i] === '#' || t[i] === 's') { note++; i++; } else if (t[i] === 'b' && i + 1 < t.length) { note--; i++; }
  if (i >= t.length || !/^-?\d$/.test(t.slice(i))) return -1;
  const midi = note + 12 * (parseInt(t.slice(i), 10) + 2);
  return midi >= 0 && midi <= 127 ? midi : -1;
}
// a file's name as Evenkeel's sample folders have them: "026 Strings C3.wav", "P026 ...", "c003 ..." (a card wave,
// 113-124 here): its slot (0: none named) and the note it was recorded at (-1: none named)
export function parseName(name) {
  const stem = name.replace(/\.[^.]*$/, '');
  let m = /^\s*(c|card)\s*(\d{1,3})(?=\D|$)/i.exec(stem), slot = 0, rest = stem;
  if (m) { const n = +m[2]; slot = n >= 1 && n <= 12 ? 112 + n : -1; rest = stem.slice(m[0].length); }
  else if ((m = /^\s*p?(\d{1,3})(?=\D|$)/i.exec(stem))) { const n = +m[1]; slot = n >= 1 && n <= 112 ? n : -1; rest = stem.slice(m[0].length); }
  let root = -1;
  for (const tok of rest.split(/[ _.()]+/)) if (root < 0) root = parseNoteName(tok);
  return { slot, root };
}
// PCM 8/16/24/32-bit or 32-bit float, any channels (mixed to one), with the sampler chunk's root and first loop
export function readWav(bytes) {
  const b = bytes, dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const tag = o => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]);
  if (b.length < 12 || tag(0) !== 'RIFF' || tag(8) !== 'WAVE') throw new Error('not a WAV file');
  let fmt = null, data = null, root = -1, loop = null;
  for (let o = 12; o + 8 <= b.length;) {
    const id = tag(o), n = dv.getUint32(o + 4, true), at = o + 8;
    if (id === 'fmt ' && n >= 16) {
      let format = dv.getUint16(at, true);
      if (format === 0xFFFE && n >= 40) format = dv.getUint16(at + 24, true);
      fmt = { format, ch: dv.getUint16(at + 2, true), rate: dv.getUint32(at + 4, true), bits: dv.getUint16(at + 14, true) };
    } else if (id === 'data') data = [at, Math.min(n, b.length - at)];
    else if (id === 'smpl' && n >= 36) {
      root = dv.getUint32(at + 12, true);
      if (dv.getUint32(at + 28, true) >= 1 && n >= 60) loop = [dv.getUint32(at + 44, true), dv.getUint32(at + 48, true) + 1];
    }
    o = at + n + (n & 1);
  }
  if (!fmt || !data) throw new Error('no audio in it');
  const { format, ch, bits } = fmt, bps = bits >> 3;
  if (!ch || !(format === 1 && [8, 16, 24, 32].includes(bits)) && !(format === 3 && bits === 32)) throw new Error(`a WAV kind not taken (format ${format}, ${bits}-bit)`);
  const frames = Math.floor(data[1] / (bps * ch)), x = new Float32Array(frames);
  for (let i = 0; i < frames; i++) {
    let s = 0;
    for (let c = 0; c < ch; c++) {
      const o = data[0] + (i * ch + c) * bps;
      s += format === 3 ? dv.getFloat32(o, true) : bits === 8 ? (b[o] - 128) / 128 : bits === 16 ? dv.getInt16(o, true) / 32768 :
        bits === 24 ? ((b[o] | b[o + 1] << 8 | b[o + 2] << 16) << 8 >> 8) / 8388608 : dv.getInt32(o, true) / 2147483648;
    }
    x[i] = s / ch;
  }
  if (loop && !(loop[0] < loop[1] && loop[1] <= frames)) loop = null;
  return { x, rate: fmt.rate, root: root > 0 && root <= 127 ? root : -1, loopStart: loop ? loop[0] : -1, loopEnd: loop ? loop[1] : -1 };
}

// ---- signal
function highPass(sr, f, q = 0.707) {
  const w = 2 * Math.PI * f / sr, cw = Math.cos(w), al = Math.sin(w) / (2 * q), a0 = 1 + al;
  return { b0: (1 + cw) / 2 / a0, b1: -(1 + cw) / a0, b2: (1 + cw) / 2 / a0, a1: -2 * cw / a0, a2: (1 - al) / a0, z1: 0, z2: 0 };
}
const run = (q, x) => { const y = q.b0 * x + q.z1; q.z1 = q.b1 * x - q.a1 * y + q.z2; q.z2 = q.b2 * x - q.a2 * y; return y; };
function energyAbove(x, sr, f) {
  if (f >= sr * 0.49) return 0;
  const a = highPass(sr, f), b = highPass(sr, f);
  let hi = 0, all = 0;
  for (let i = 0; i < x.length; i++) { const y = run(b, run(a, x[i])); hi += y * y; all += x[i] * x[i]; }
  return all > 0 ? hi / all : 0;
}
function chooseRate(x, sr, maxRate) {
  for (const r of [11025, 16000, 22050, 32000, 44100]) {
    if (r >= maxRate) return maxRate;
    if (energyAbove(x, sr, 0.45 * r) < 1e-3) return r;
  }
  return maxRate;
}
function sincTaps(d, half, cut) {
  const w = 0.42 + 0.5 * Math.cos(Math.PI * d / half) + 0.08 * Math.cos(2 * Math.PI * d / half);
  return cut * (d === 0 ? 1 : Math.sin(Math.PI * cut * d) / (Math.PI * cut * d)) * w;
}
export function resample(x, ratio, count = Infinity) {
  if (Math.abs(ratio - 1) < 1e-9) return Float32Array.from(x.subarray(0, Math.min(x.length, count)));
  const n = Math.min(Math.floor(x.length * ratio), count), out = new Float32Array(n);
  const cut = Math.min(1, ratio) * 0.94, half = Math.ceil(24 / cut);
  for (let i = 0; i < n; i++) {
    const t = i / ratio, c = Math.floor(t);
    let acc = 0, ws = 0;
    for (let k = c - half + 1; k <= c + half; k++) {
      const d = t - k;
      if (Math.abs(d) >= half) continue;
      const h = sincTaps(d, half, cut);
      ws += h;
      if (k >= 0 && k < x.length) acc += h * x[k];
    }
    out[i] = ws ? acc / ws : acc;
  }
  return out;
}
function resamplePeriodic(x, n) {
  const m = x.length;
  if (!m || n <= 0) return new Float32Array(0);
  if (n === m) return Float32Array.from(x);
  const out = new Float32Array(n), ratio = n / m, cut = Math.min(1, ratio) * 0.94, half = Math.ceil(24 / cut);
  for (let i = 0; i < n; i++) {
    const t = i / ratio, c = Math.floor(t);
    let acc = 0, ws = 0;
    for (let k = c - half + 1; k <= c + half; k++) {
      const d = t - k;
      if (Math.abs(d) >= half) continue;
      const h = sincTaps(d, half, cut);
      ws += h; acc += h * x[((k % m) + m) % m];
    }
    out[i] = acc / ws;
  }
  return out;
}
function bestLoop(x, start, want, lo, hi) {
  const w = Math.min(256, Math.max(32, Math.floor(want / 4)));
  hi = Math.min(hi, x.length - start - w);
  if (hi <= lo) return Math.max(1, Math.min(want, x.length - start));
  let best = -2, bestL = clamp(want, lo, hi);
  for (let L = lo; L <= hi; L++) {
    let xy = 0, xx = 0, yy = 0;
    for (let i = 0; i < w; i++) { const a = x[start + i], b = x[start + L + i]; xy += a * b; xx += a * a; yy += b * b; }
    const c = xy / Math.sqrt(xx * yy + 1e-20) - 0.2 * Math.abs(L - want) / Math.max(1, want);
    if (c > best) { best = c; bestL = L; }
  }
  return bestL;
}

// ---- the built-in ROM
function entriesOf(rom) {
  if (rom.length < HEADER || String.fromCharCode(...rom.subarray(0, 4)) !== 'EKPR') throw new Error('not a wave ROM');
  const n = rd16(rom, 6), out = [];
  for (let k = 0; k < n; k++) {
    const e = rom.subarray(HEADER + ENTRY * k, HEADER + ENTRY * (k + 1)), flags = e[1], off = rd32(e, 18), samples = rd32(e, 10);
    let size = 0;
    if (!(flags & 4)) {
      size = (samples + 1) >> 1;
      if (flags & 2) { const h = off + size; size += 16 + rom[h] * (1 << rom[h + 1]); }   // the attack's cycles block
    }
    out.push({ number: e[0] + 1, flags, off, size, samples, rate: rd16(e, 2), root: e[4], bytes: Uint8Array.from(e) });
  }
  return out;
}
// a built-in entry decoded (its ADPCM; not a cycles block's)
function decodeEntry(rom, en) {
  const e = en.bytes, looped = e[1] & 1, loopStart = rd32(e, 14), gain = Math.pow(10, ((e[5] << 24) >> 24) / 40);
  const st = { p: 0, i: Math.min(e[9], 88) }, atLoop = { p: (rd16(e, 6) << 16) >> 16, i: Math.min(e[8], 88) }, x = new Float32Array(en.samples);
  for (let i = 0; i < en.samples; i++) {
    if (looped && i === loopStart) { st.p = atLoop.p; st.i = atLoop.i; }
    const b = rom[en.off + (i >> 1)];
    x[i] = gain * adpcmDecode((i & 1) ? b >> 4 : b & 15, st);
  }
  return x;
}

// ---- the plan: which file plays which wave
// files: [{name, bytes}] or [{name, read: async () => bytes}] (read only when needed: of a wave's several
// recordings only the one nearest the middle of the keyboard is read). Named files go to their wave; the others
// fill the waves from 1 up, in the order of their names, skipping named ones. Returns {slots: Map(wave ->
// [{name, wav, root}]), notes: [text]}. (A gain.txt, which Evenkeel's sample folders may have, isn't needed: build()
// sets each wave's level to the built-in one it replaces.)
export async function assign(files) {
  const notes = [], named = new Map(), loose = [];
  const wavs = files.filter(f => /\.wav$/i.test(f.name)).sort((a, b) => a.name.localeCompare(b.name, undefined, { numeric: true }));
  for (const f of wavs) {
    const { slot, root } = parseName(f.name), c = { f, root };
    if (slot > 0) { if (!named.has(slot)) named.set(slot, []); named.get(slot).push(c); }
    else { if (slot < 0) notes.push(`${f.name}: no such wave number, taken as an unnumbered file`); loose.push(c); }
  }
  const load = async c => {
    try {
      const wav = readWav(c.f.bytes || await c.f.read());
      if (!wav.x.length) throw new Error('empty');
      return { name: c.f.name, wav, root: c.root >= 0 ? c.root : wav.root >= 0 ? wav.root : 60 };
    } catch (e) { notes.push(`${c.f.name}: ${e.message}, left out`); return null; }
  };
  const slots = new Map();
  for (const [w, cs] of [...named].sort((a, b) => a[0] - b[0])) {
    // the recording nearest the middle (note 64), by the note in its name; the next one if it can't be read
    const order = cs.slice().sort((a, b) => Math.abs((a.root >= 0 ? a.root : 60) - 64) - Math.abs((b.root >= 0 ? b.root : 60) - 64));
    for (const c of order) { const t = await load(c); if (t) { slots.set(w, [t]); break; } }
  }
  let w = 1;
  for (const c of loose) {
    while (w <= WAVES && (slots.has(w) || named.has(w))) w++;
    if (w > WAVES) { notes.push(`${c.f.name}: all ${WAVES} waves are taken, left out`); continue; }
    const t = await load(c);
    if (t) slots.set(w, [t]);
  }
  return { slots, notes };
}

// ---- building it
// slots: from assign(); rom: the built-in ROM (all of it); split: where its first part ends (the FM-1 says, info);
// names: the 124 waves' names (for the report); progress(0..1), with a pause each wave so a page stays alive. Returns {image (header + EKPR, padded to whole 4 KiB sectors),
// report: [{wave, name, from, rate, seconds, kind}], used, room}
export async function build(slots, rom, split, names = [], progress = () => {}) {
  const tick = f => { progress(f); return new Promise(r => setTimeout(r, 0)); };
  const built = entriesOf(rom), plans = [], fixed = [];
  // levels: each of your waves is set to the level of the built-in wave it replaces (they were matched to the
  // SY77's against its FM elements), or the built-in waves' middle level where that one is a model engine
  const rmsOf = (x, rate) => { const n = Math.min(x.length, Math.floor(0.5 * rate)); let e = 0; for (let i = 0; i < n; i++) e += x[i] * x[i]; return n ? Math.sqrt(e / n) : 0; };
  const level = new Map();
  for (const en of built) if (en.number <= WAVES && !(en.flags & 4) && !level.has(en.number)) level.set(en.number, rmsOf(decodeEntry(rom, en), en.rate));
  const sorted = [...level.values()].filter(v => v > 0).sort((a, b) => a - b), middle = sorted[sorted.length >> 1] || 0.1;
  // what each wave keeps: yours, or the built-in entries (a model's, one in the package, or one to copy or shorten)
  for (let wave = 1; wave <= WAVES; wave++) {
    const mine = slots.get(wave);
    if (mine && mine.length) {
      const z = mine.reduce((a, c) => Math.abs(c.root - 64) < Math.abs(a.root - 64) ? c : a);
      const p = userPlan(wave, z), have = rmsOf(p.x, p.rate), want = level.get(wave) || middle;
      if (have > 1e-6) { const k = want / have; for (let i = 0; i < p.x.length; i++) p.x[i] *= k; }
      plans.push(p);
      await tick(0.7 * wave / WAVES);
      continue;
    }
    for (const en of built.filter(e => e.number === wave)) {
      if (en.flags & 4) fixed.push({ en, kind: 'model' });
      else if (en.off + en.size <= split) fixed.push({ en, kind: 'package' });
      else if ((en.flags & 1) || (en.flags & 2)) fixed.push({ en, kind: 'copy' });
      else plans.push(builtPlan(en, rom));
    }
  }
  for (const en of built.filter(e => e.number > WAVES)) fixed.push({ en, kind: (en.flags & 4) ? 'model' : en.off + en.size <= split ? 'package' : 'copy' });
  // the bytes copied (shared data once), then the share for the rest
  const copied = new Map();
  for (const f of fixed) if (f.kind === 'copy' && !copied.has(f.en.off)) copied.set(f.en.off, f.en.size);
  const entries = plans.length + fixed.length;
  let room = SWAP_ROOM - HEADER - ENTRY * entries - [...copied.values()].reduce((a, b) => a + b, 0);
  const avail = 2 * (room - plans.length);
  if (avail < 0) throw new Error('the built-in waves you keep leave no room: replace more of them');
  const used = cap => plans.reduce((t, p) => t + Math.min(p.need, Math.max(p.least, cap)), 0);
  let lo = 0, hi = plans.reduce((m, p) => Math.max(m, p.need), 0);
  if (used(0) > avail) throw new Error('too many waves for the space, even at their shortest');
  while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (used(mid) <= avail) lo = mid; else hi = mid - 1; }
  for (const p of plans) p.given = Math.min(p.need, Math.max(p.least, lo));
  // the EKPR
  const parts = [], report = [];
  let at = HEADER + ENTRY * entries;
  const tab = new Uint8Array(HEADER + ENTRY * entries), rows = [];
  const copyAt = new Map();
  for (const p of plans) {
    const { y, entry } = encodePlan(p);
    wr32(entry, 18, at); parts.push(y); rows.push({ number: p.number, root: entry[4], entry });
    report.push({ wave: p.number, name: names[p.number - 1] || '', from: p.from, rate: p.rate, seconds: (rd32(entry, 10) / p.rate), kind: entry[1] & 1 ? 'loop' : 'one-shot' });
    at += y.length;
    await tick(0.7 + 0.3 * parts.length / Math.max(1, plans.length));
  }
  for (const f of fixed) {
    const entry = Uint8Array.from(f.en.bytes);
    if (f.kind === 'package') wr32(entry, 18, (0x80000000 | f.en.off) >>> 0);
    else if (f.kind === 'copy') {
      if (!copyAt.has(f.en.off)) { copyAt.set(f.en.off, at); parts.push(rom.subarray(f.en.off, f.en.off + f.en.size)); at += f.en.size; }
      wr32(entry, 18, copyAt.get(f.en.off));
    }
    rows.push({ number: f.en.number, root: entry[4], entry });
    if (f.en.number <= WAVES) report.push({ wave: f.en.number, name: names[f.en.number - 1] || '', from: '', rate: f.en.rate,
      seconds: f.kind === 'model' ? 0 : f.en.samples / Math.max(1, f.en.rate), kind: f.kind === 'model' ? 'model' : 'built-in' });
  }
  rows.sort((a, b) => a.number - b.number || a.root - b.root);     // (a wave's recordings in order of their notes)
  tab.set([0x45, 0x4B, 0x50, 0x52]); wr16(tab, 4, 1); wr16(tab, 6, entries); wr32(tab, 8, at);
  rows.forEach((r, k) => tab.set(r.entry, HEADER + ENTRY * k));
  const ekpr = new Uint8Array(at);
  ekpr.set(tab); let o = tab.length;
  for (const p of parts) { ekpr.set(p, o); o += p.length; }
  if (at > SWAP_ROOM) throw new Error(`it came to ${at} bytes, over the ${SWAP_ROOM} there's room for`);
  report.sort((a, b) => a.wave - b.wave);
  return { ekpr, report, split, used: at, room: SWAP_ROOM, replaced: [...slots.keys()].filter(w => w <= WAVES).length };
}
// the swapped ROM as the FM-1 takes it: its header, the EKPR, padded to whole 4 KiB sectors
// names: Map(wave -> name), from waveNames()
export function image(ekpr, replaced, headCrc, names = new Map()) {
  const len = 32 + NAMES + ekpr.length, out = new Uint8Array(Math.ceil(len / 4096) * 4096).fill(0xFF);
  out.set([0x45, 0x4B, 0x53, 0x57]); wr16(out, 4, 1); wr16(out, 6, replaced);
  wr32(out, 8, ekpr.length); wr32(out, 16, headCrc); out.fill(0, 20, 32 + NAMES); wr16(out, 20, NAMES);
  for (const [w, n] of names) for (let k = 0; k < Math.min(NAME, n.length); k++) out[32 + NAME * (w - 1) + k] = n.charCodeAt(k);
  out.set(ekpr, 32 + NAMES);
  wr32(out, 12, crc32(out.subarray(32, 32 + NAMES + ekpr.length)));
  return out;
}
// each wave's name for the FM-1's screen, from its file's name: the wave number, a note name and ".wav" left out,
// the letters the screen has (others as ?), at most 10: "026 Strings C3.wav" is "Strings", "my pad.wav" "my pad"
export function waveNames(slots) {
  const out = new Map();
  for (const [w, takes] of slots) {
    if (w > WAVES || !takes.length) continue;
    let t = takes[0].name.replace(/\.[^.]*$/, '').replace(/^\s*(c|card|p)?\s*\d{1,3}(?=\D|$)/i, '');
    t = t.split(/[ _]+/).filter(x => x && parseNoteName(x.replace(/[()]/g, '')) < 0).join(' ');
    t = [...t].map(c => c >= ' ' && c <= '~' ? c : '?').join('').trim().slice(0, NAME).trim();
    out.set(w, t || `Wave ${w}`);
  }
  return out;
}

const MAX_SECONDS = 8;        // (what a wave can keep is far less; the rest of a long file isn't read)
function userPlan(number, z) {
  const w = z.wav, looped = w.loopStart >= 0 && w.loopEnd > w.loopStart;
  const src = looped ? w.x : w.x.subarray(0, Math.min(w.x.length, Math.round(MAX_SECONDS * w.rate)));
  const p = { number, from: z.name, root: z.root, looped };
  p.rate = chooseRate(src.subarray(0, Math.min(src.length, w.rate * 2)), w.rate, looped ? 22050 : 32000);
  const ratio = p.rate / w.rate, oneCycle = looped && w.loopStart === 0 && w.loopEnd === w.x.length;
  p.x = oneCycle ? resamplePeriodic(w.x, Math.max(8, Math.round(w.x.length * ratio))) : resample(src, ratio);
  let end = p.x.length;
  while (end > 1 && Math.abs(p.x[end - 1]) < 0.001) end--;
  if (looped) {
    p.loopStart = oneCycle ? 0 : clamp(Math.floor(w.loopStart * ratio), 0, p.x.length - 1);
    p.loopLen = oneCycle ? p.x.length : clamp(Math.floor((w.loopEnd - w.loopStart) * ratio), 1, p.x.length - p.loopStart);
    const period = p.rate / (440 * Math.pow(2, (p.root - 69) / 12)), minLoop = Math.max(256, Math.ceil(2 * period));
    const attack = Math.min(p.loopStart, Math.floor(0.6 * p.rate));
    p.need = attack + Math.min(p.loopLen, Math.floor(0.5 * p.rate));
    p.least = Math.min(p.need, Math.floor(0.01 * p.rate) + minLoop);
  } else {
    p.x = p.x.subarray(0, end);
    p.need = Math.min(end, Math.floor(2 * p.rate));
    p.least = Math.min(p.need, Math.floor(0.03 * p.rate));
  }
  return p;
}
function builtPlan(en, rom) {        // a built-in one-shot, to be shortened if the space runs out
  const x = decodeEntry(rom, en);
  return { number: en.number, from: '', root: en.root, looped: false, rate: en.rate, x, need: x.length, least: Math.min(x.length, Math.floor(0.03 * en.rate)) };
}

function encodePlan(p) {
  let y, loopStart = -1, swellTau = 0, swellDb = 0;
  if (p.looped) {
    const period = p.rate / (440 * Math.pow(2, (p.root - 69) / 12)), minLoop = Math.max(256, Math.ceil(2 * period));
    let L, S, before = null;
    if (p.loopStart + p.loopLen <= p.given) { S = p.loopStart; L = p.loopLen; }
    else {
      L = Math.max(minLoop, Math.min(p.loopLen, Math.max(minLoop, p.given >> 1)));
      S = Math.max(0, p.given - L);
      if (S + L > p.x.length) S = Math.max(0, p.x.length - L);
      if (p.loopStart > S) {
        // the attack is longer than its share: keep its start, then straight on into the original loop; what the
        // cut takes out is kept as the swell the engine plays (bytes 22-23)
        const rms = (a, n) => { let e = 0, c = 0; for (let i = Math.max(0, a); i < Math.min(a + n, p.x.length); i++, c++) e += p.x[i] * p.x[i]; return c ? Math.sqrt(e / c) : 0; };
        const w = Math.max(64, Math.floor(0.02 * p.rate));
        const atJoin = rms(S - w, 2 * w), atLoop = rms(p.loopStart, Math.max(w, Math.min(p.loopLen, Math.floor(0.2 * p.rate))));
        if (atJoin > 1e-6 && atLoop > 1e-6) {
          swellDb = clamp(20 * Math.log10(atJoin / atLoop), -63, 63);
          const d0 = 1 - atJoin / atLoop;
          let num = 0, den = 0;
          for (let t = 0; S + t + w < p.loopStart; t += w >> 1) {
            const r = (1 - rms(S + t - (w >> 1), w) / atLoop) / d0;
            if (r > 0.05 && r < 1) { num += t * t; den += -t * Math.log(r); }
          }
          const tau = den > 0 ? num / den : (p.loopStart - S) / 3;
          swellTau = Math.floor(clamp(tau, 64, 255 * 128));
        }
        const g = swellTau > 0 ? atJoin / atLoop : 1;
        const take = Math.min(L, p.x.length - p.loopStart);
        const sp = new Float32Array(S + take);
        sp.set(p.x.subarray(0, S)); sp.set(p.x.subarray(p.loopStart, p.loopStart + take), S);
        const J = Math.min(S, take, Math.max(16, Math.floor(0.01 * p.rate)));
        for (let i = 0; i < J; i++) { const t = (i + 1) / (J + 1); sp[S - J + i] = p.x[S - J + i] * (1 - t) + p.x[p.loopStart - J + i] * g * t; }
        const B = Math.min(p.loopStart, Math.max(64, Math.floor(0.05 * p.rate)));
        before = p.x.slice(p.loopStart - B, p.loopStart);
        p.x = sp; L = Math.min(L, take);
      }
      L = bestLoop(p.x, S, L, Math.max(16, Math.floor(L * 0.85)), L);
    }
    L = Math.min(L, p.x.length - S);
    const X = Math.min(Math.floor(L / 3), Math.max(16, Math.floor(0.02 * p.rate)));
    y = Float32Array.from(p.x.subarray(0, S + L));
    const src = Float32Array.from(y), E = S + L, B = before ? before.length : 0;
    for (let i = 0; i < X; i++) {
      const t = (i + 1) / (X + 1), g1 = Math.sqrt(1 - t), g2 = Math.sqrt(t);
      let lead;
      if (B >= X) lead = before[B - X + i]; else { let j = S - X + i; if (j < 0) j += L; lead = src[j]; }
      y[E - X + i] = src[E - X + i] * g1 + lead * g2;
    }
    loopStart = S;
  } else {
    y = Float32Array.from(p.x.subarray(0, p.given));
    if (p.given < p.x.length) {
      const f = Math.max(1, Math.floor(p.given * 15 / 100));
      for (let i = 0; i < f; i++) y[p.given - f + i] *= 0.5 * (1 + Math.cos(Math.PI * (i + 1) / f));
    }
  }
  // packed at full scale, its level kept in half-dB steps
  let peak = 1e-6;
  for (const v of y) peak = Math.max(peak, Math.abs(v));
  const gainHalfDb = clamp(Math.ceil(40 * Math.log10(peak / 0.95)), -120, 120), toFull = Math.pow(10, -gainHalfDb / 40);
  for (let i = 0; i < y.length; i++) y[i] = clamp(y[i] * toFull, -1, 1);
  const data = new Uint8Array((y.length + 1) >> 1);
  const enc = (from, to, st, write) => { for (let i = from; i < to; i++) { const c = adpcmEncode(y[i], st); if (write) data[i >> 1] |= (i & 1) ? c << 4 : c; } };
  let startIndex = 0, bestErr = Infinity;
  for (let idx = 0; idx <= 88; idx++) {
    const t = { p: 0, i: idx }; let err = 0;
    for (let i = 0; i < Math.min(y.length, 64); i++) { adpcmEncode(y[i], t); err += (t.p / 32768 - y[i]) ** 2; }
    if (err < bestErr) { bestErr = err; startIndex = idx; }
  }
  const st = { p: 0, i: startIndex }, S = loopStart >= 0 ? loopStart : y.length;
  enc(0, S, st, true);
  let atLoop = { p: 0, i: 0 };
  if (loopStart >= 0) {
    atLoop = { ...st };
    enc(S, y.length, atLoop, false);
    enc(S, y.length, { ...atLoop }, true);
  }
  const e = new Uint8Array(ENTRY);
  e[0] = p.number - 1; e[1] = loopStart >= 0 ? 1 : 0;
  wr16(e, 2, p.rate); e[4] = clamp(Math.round(p.root), 0, 127); e[5] = gainHalfDb & 255;
  wr16(e, 6, atLoop.p & 0xFFFF); e[8] = atLoop.i; e[9] = startIndex;
  wr32(e, 10, y.length); wr32(e, 14, Math.max(0, loopStart));
  if (loopStart >= 0 && swellTau > 0 && Math.abs(swellDb) >= 0.5) {
    e[22] = clamp(Math.floor((swellTau + 64) / 128), 1, 255);
    e[23] = clamp(Math.round(swellDb * 2), -127, 127) & 255;
  }
  return { y: data, entry: e };
}
