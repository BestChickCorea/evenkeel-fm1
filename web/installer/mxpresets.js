// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the mod matrix in a voice's record (0.9.27; engine/evkp_vf.h evkp_mx_*), and ready-made matrices.
// The block: 57 bytes at 1216 (21 at 1354 in a 4FM mono voice: no step lanes); 'M' 0x31, 4 routes of 4 bytes, the 2
// tempo LFOs, the 2 step lanes, a check byte. Used by the installer page's Edit tab and the MCP server.
export const MX_SOURCES = ['None', 'Main LFO', 'Sub LFO', 'Pitch EG', 'Filter EG', 'Velocity', 'Key', 'Mod wheel', 'Wheel 2', 'Aftertouch',
  'Breath', 'Foot', 'Expression', 'Bend', 'Random', 'Tempo LFO1', 'Tempo LFO2', 'Lane A', 'Lane B'];
export const MX_DESTS = ['Off', 'Pitch', 'Op level', 'Cutoff', 'Resonance', 'Level', 'Pan', 'LFO speed', 'Vibrato', 'Tremolo'];
export const MX_CURVES = ['Linear', 'Slow start', 'Fast start', 'S-curve', 'Stepped'];
export const MX_SMOOTH = ['Off', '10 ms', '20 ms', '35 ms', '50 ms', '75 ms', '100 ms', '150 ms', '200 ms', '300 ms', '450 ms', '600 ms', '800 ms', '1 s', '1.5 s', '2 s'];
export const MX_DIVS = ['4 bars', '2 bars', '1 bar', '1/2', '1/4 dot', '1/4', '1/4 trip', '1/8 dot', '1/8', '1/8 trip', '1/16 dot', '1/16', '1/16 trip', '1/32'];
export const MX_SHAPES = ['Sine', 'Triangle', 'Saw up', 'Saw down', 'Square', 'S&H'];
const EMPTY = [77, 0x31, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 5, 15, 11, ...Array(16).fill(0), 15, 11, ...Array(16).fill(0)];

export const mxAt = r => (r[0] > 9 ? -1 : r[0] === 2 ? 1354 : 1216);
export const mxLen = r => (mxAt(r) < 0 ? 0 : r[0] === 2 ? 21 : 57);
const sum = (r, a, n) => { let t = 0x5A; for (let i = 0; i < n - 1; i++) t += r[a + i]; return t & 255; };
export function mxValid(r) { const a = mxAt(r), n = mxLen(r); return a >= 0 && r[a] === 77 && r[a + 1] === 0x31 && r[a + n - 1] === sum(r, a, n); }
export function mxSeal(r) { const a = mxAt(r), n = mxLen(r); if (a < 0) return; r[a] = 77; r[a + 1] = 0x31; r[a + n - 1] = sum(r, a, n); }
export function mxInit(r) { const a = mxAt(r), n = mxLen(r); if (a < 0) return; for (let i = 0; i < n - 1; i++) r[a + i] = EMPTY[i]; mxSeal(r); }
/* the block's bytes (a copy), the empty one when the voice has none */
export function mxBytes(r) { const a = mxAt(r), n = mxLen(r); if (a < 0) return null; return mxValid(r) ? Array.from(r.subarray(a, a + n)) : EMPTY.slice(0, n); }
const s8 = b => (b > 127 ? b - 256 : b);

/* the matrix read into words: { routes: [{source, dest, amount, curve, element, op, smooth}], lfos: [{rate, shape, restart}],
   lanes: [{length, rate, glide, steps}] | null } */
export function mxRead(r) {
  const b = mxBytes(r);
  if (!b) return null;
  const routes = [0, 1, 2, 3].map(k => { const x = b.slice(2 + 4 * k, 6 + 4 * k);
    return { source: x[0] & 31, dest: x[1] & 15, amount: s8(x[2]), curve: (x[0] >> 5) & 7, element: x[3] & 7, op: (x[3] >> 3) & 7, smooth: x[1] >> 4 }; });
  const lfos = [18, 19].map(o => ({ rate: b[o] & 15, shape: (b[o] >> 4) & 7, restart: b[o] >> 7 }));
  const lanes = b.length < 57 ? null : [20, 38].map(o => ({ length: (b[o] & 15) + 1, rate: b[o + 1], glide: b[o] >> 7, steps: b.slice(o + 2, o + 18).map(s8) }));
  return { on: mxValid(r), routes, lfos, lanes };
}
/* a matrix put into the record (sealed): m as mxRead gives it (lanes left out of a 4FM mono voice) */
export function mxWrite(r, m) {
  const a = mxAt(r);
  if (a < 0) throw new Error('A drum set has no mod matrix.');
  mxInit(r);
  (m.routes || []).slice(0, 4).forEach((x, k) => { const o = a + 2 + 4 * k;
    r[o] = (x.source & 31) | ((x.curve || 0) & 7) << 5; r[o + 1] = (x.dest & 15) | ((x.smooth || 0) & 15) << 4;
    r[o + 2] = Math.max(-100, Math.min(100, x.amount | 0)) & 255; r[o + 3] = ((x.element || 0) & 7) | ((x.op || 0) & 7) << 3; });
  (m.lfos || []).slice(0, 2).forEach((l, k) => { r[a + 18 + k] = (l.rate & 15) | (l.shape & 7) << 4 | (l.restart ? 128 : 0); });
  if (mxLen(r) === 57) (m.lanes || []).slice(0, 2).forEach((l, k) => { const o = a + 20 + 18 * k;
    r[o] = (Math.max(1, Math.min(16, l.length || 16)) - 1) | (l.glide ? 128 : 0); r[o + 1] = l.rate ?? 11;
    for (let j = 0; j < 16; j++) r[o + 2 + j] = Math.max(-100, Math.min(100, (l.steps || [])[j] | 0)) & 255; });
  mxSeal(r);
}
export const mxClear = r => { if (mxAt(r) >= 0) mxInit(r); };
/* in words, for the page and the assistant */
export function mxDescribe(r) {
  const m = mxRead(r);
  if (!m) return 'No mod matrix (a drum set).';
  const on = m.routes.filter(x => x.source && x.dest && x.amount);
  if (!on.length) return 'Mod matrix: nothing routed.';
  const used = new Set(on.map(x => x.source));
  const parts = on.map(x => `${MX_SOURCES[x.source]} -> ${MX_DESTS[x.dest]} ${x.amount > 0 ? '+' : ''}${x.amount}%${x.element ? ` (element ${x.element}${x.op ? ` OP${x.op}` : ''})` : x.op ? ` (OP${x.op})` : ''}${x.curve ? `, ${MX_CURVES[x.curve]}` : ''}${x.smooth ? `, smooth ${MX_SMOOTH[x.smooth]}` : ''}`);
  let s = `Mod matrix: ${parts.join('; ')}.`;
  m.lfos.forEach((l, k) => { if (used.has(15 + k)) s += ` Tempo LFO ${k + 1}: ${MX_SHAPES[l.shape]} every ${MX_DIVS[l.rate]}${l.restart ? ', restarting at each note' : ''}.`; });
  if (m.lanes) m.lanes.forEach((l, k) => { if (used.has(17 + k)) s += ` Lane ${'AB'[k]}: ${l.length} steps of ${MX_DIVS[l.rate]}${l.glide ? ', gliding' : ''}: ${l.steps.slice(0, l.length).join(' ')}.`; });
  return s;
}

/* ready-made matrices: starting points (any of them onto the voice being edited, then changed as any matrix). Sources and
   destinations by name; lfos and lanes as they're needed */
const R = (source, dest, amount, more = {}) => ({ source: MX_SOURCES.indexOf(source), dest: MX_DESTS.indexOf(dest), amount, ...more });
const L = (rate, shape, restart = 0) => ({ rate: MX_DIVS.indexOf(rate), shape: MX_SHAPES.indexOf(shape), restart });
const LN = (rate, steps, glide = 0) => ({ length: steps.length, rate: MX_DIVS.indexOf(rate), glide, steps });
export const MX_PRESETS = [
  { name: 'Tempo wobble', description: 'the filter opens and closes every eighth note: hold a chord', routes: [R('Tempo LFO1', 'Cutoff', 55)], lfos: [L('1/8', 'Sine')] },
  { name: 'Triplet wobble', description: 'a deep cutoff and level wobble in eighth-note triplets', routes: [R('Tempo LFO1', 'Cutoff', 75, { curve: 3 }), R('Tempo LFO1', 'Level', 12)], lfos: [L('1/8 trip', 'Sine')] },
  { name: 'Trance gate', description: 'the level chopped in sixteenths by lane A: hold a pad', routes: [R('Lane A', 'Level', 100, { smooth: 1 })], lanes: [LN('1/16', [100, -100, 100, 100, -100, 100, -100, 100, 100, -100, 100, -100, 100, 100, -100, -100])] },
  { name: 'Filter sequence', description: 'lane A steps the cutoff in sixteenths, a sequencer feel on one held note', routes: [R('Lane A', 'Cutoff', 60)], lanes: [LN('1/16', [80, -40, 20, -80, 60, -20, 0, -60, 100, -40, 40, -80, 20, -20, 60, -100])] },
  { name: 'Octaves and fifths', description: 'lane A moves the pitch to octaves and fifths: one key plays a line', routes: [R('Lane A', 'Pitch', 100)], lanes: [LN('1/16', [0, 100, 58, 100, 0, 58, 100, 58])] },
  { name: 'Gliding bassline', description: 'lane A glides the pitch between steps, an acid-style slide', routes: [R('Lane A', 'Pitch', 100), R('Lane B', 'Cutoff', 50)], lanes: [LN('1/16', [0, 0, 100, 0, 25, 0, 58, 0], 1), LN('1/16', [100, -50, 0, -80, 60, -60, 20, -100])] },
  { name: 'Sample and hold bleeps', description: 'random cutoff steps in sixteenths, with a little random pitch', routes: [R('Tempo LFO1', 'Cutoff', 70), R('Tempo LFO1', 'Pitch', 4)], lfos: [L('1/16', 'S&H')] },
  { name: 'Ping-pong pan', description: 'the sound jumps left and right every eighth note', routes: [R('Tempo LFO1', 'Pan', 85, { smooth: 2 })], lfos: [L('1/8', 'Square')] },
  { name: 'Tremolo in time', description: 'a level tremolo on the sixteenths', routes: [R('Tempo LFO1', 'Level', 35)], lfos: [L('1/16', 'Sine')] },
  { name: 'Swell each note', description: 'each note rises in level and brightness over a bar (the tempo LFO restarts at the note)', routes: [R('Tempo LFO2', 'Level', 40, { curve: 1 }), R('Tempo LFO2', 'Cutoff', 45)], lfos: [L('1/4', 'Sine'), L('1/2', 'Saw up', 1)] },
  { name: 'Slow drift', description: 'a little pitch drift and a slow pan over bars: analog life', routes: [R('Tempo LFO1', 'Pitch', 1, { smooth: 9 }), R('Tempo LFO2', 'Pan', 45)], lfos: [L('4 bars', 'S&H'), L('2 bars', 'Triangle')] },
  { name: 'Mod wheel wah', description: 'the mod wheel opens the filter (smoothed)', routes: [R('Mod wheel', 'Cutoff', 70, { smooth: 6 }), R('Mod wheel', 'Resonance', 30)] },
  { name: 'Aftertouch vibrato', description: 'pressing harder adds vibrato', routes: [R('Aftertouch', 'Vibrato', 60, { smooth: 6 })] },
  { name: 'Velocity brightness', description: 'harder notes brighter (FM operators louder) and a little louder', routes: [R('Velocity', 'Cutoff', 45), R('Velocity', 'Op level', 25, { op: 2 })] },
  { name: 'Random pan per note', description: 'each note somewhere else in the stereo field', routes: [R('Random', 'Pan', 70)] },
  { name: 'Brighter up the keys', description: 'the cutoff follows the keys more strongly', routes: [R('Key', 'Cutoff', 40)] },
];
export function mxPreset(name) {
  const want = String(name).toLowerCase();
  return MX_PRESETS.find(p => p.name.toLowerCase() === want) || MX_PRESETS.find(p => p.name.toLowerCase().startsWith(want));
}
/* a random matrix: wild 0 gentle, 1 bold, 2 unhinged */
export function mxRandom(seed = Date.now(), wild = 1) {
  let s = seed >>> 0 || 1; const rnd = () => { s ^= s << 13; s >>>= 0; s ^= s >> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; };
  const pick = a => a[Math.floor(rnd() * a.length)];
  const src = [15, 15, 16, 17, 17, 18, 5, 6, 14, 1, 7], dst = [3, 3, 3, 5, 6, 1, 4, 9, 8, 2];
  const n = 1 + Math.floor(rnd() * (wild + 2)), scale = [35, 70, 100][wild];
  const routes = [];
  for (let k = 0; k < Math.min(4, n); k++) {
    const d = pick(dst);
    routes.push({ source: pick(src), dest: d, amount: Math.round((rnd() * 2 - 1) * (d === 1 ? scale / 4 : scale)), curve: rnd() < 0.3 ? Math.floor(rnd() * 5) : 0, smooth: rnd() < 0.3 ? 1 + Math.floor(rnd() * 8) : 0 });
  }
  const lfos = [0, 1].map(() => ({ rate: 3 + Math.floor(rnd() * 11), shape: Math.floor(rnd() * 6), restart: rnd() < 0.2 ? 1 : 0 }));
  const lanes = [0, 1].map(() => ({ length: pick([4, 8, 8, 16, 16, 3, 5, 7]), rate: pick([8, 9, 11, 11, 11, 12]), glide: rnd() < 0.25 ? 1 : 0,
    steps: Array.from({ length: 16 }, () => Math.round((rnd() * 2 - 1) * 100)) }));
  return { routes, lfos, lanes };
}
