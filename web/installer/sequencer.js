// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the sequencer of the installer page (0.9.24), organised like the SY77's (Song and Pattern modes):
// tracks 1-15 hold recorded data, track 16 is the pattern track (a chain of patterns 1-99 with repeat marks), 96 clocks
// a quarter note. Ported from desktop Evenkeel's core/Sequence.cpp, core/SongPlayer.cpp and core/VoiceFileDisk.cpp
// (the SY77 disk's song area): the disk's song read, the pattern track laid out, the song edit jobs 1-16 and pattern
// jobs 1-3, a recorded take merged, standard MIDI files written and read. The playing (Web MIDI to the FM-1's multi
// parts) is the page's.
//
// A song: { name, tempo, beats, unit, channel[16] (each track's MIDI channel; 15 the pattern track's), tracks[15]
// (events sorted by tick), patterns[99] ({ bars (0 = empty), beats, unit, events }), chain ([{ kind, value }]: kind
// 0 play pattern `value`, 1 repeat start, 2 repeat end `value` times), meters ([{ bar, beats, unit }] where bars differ
// from beats/unit), barsMin }. An event: { tick, kind (0 note, 1 control, 2 bend, 3 aftertouch), a, b, gate }:
// note key velocity, control number value, bend lsb msb, aftertouch value.

export const PPQ = 96, TRACKS = 15;
export const NOTE = 0, CONTROL = 1, BEND = 2, AFTERTOUCH = 3;
export const PLAY = 0, REPEAT_BEGIN = 1, REPEAT_END = 2;

export function newSong() {
  return { name: '', tempo: 120, beats: 4, unit: 4, channel: Array.from({ length: 16 }, (_, i) => i),
    tracks: Array.from({ length: TRACKS }, () => []), patterns: Array.from({ length: 99 }, () => emptyPattern()),
    chain: [], meters: [], barsMin: 0 };
}
export const emptyPattern = () => ({ bars: 0, beats: 4, unit: 4, events: [] });
export const cloneSong = s => JSON.parse(JSON.stringify(s));
export const sortEvents = t => t.sort((x, y) => x.tick - y.tick);   // (stable in every current engine)
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
const lround = x => x < 0 ? -Math.round(-x) : Math.round(x);   // (C's: halves away from zero)
const noteEnd = e => e.kind === NOTE ? e.tick + Math.max(1, e.gate) : e.tick;

// ---------------------------------------------------------------- bars and time signatures
export const ticksPerBar = (beats, unit) => Math.floor(PPQ * 4 * beats / unit);
export function meterAt(s, bar) {
  let b = s.beats, u = s.unit;
  for (const c of s.meters) { if (c.bar > bar) break; b = c.beats; u = c.unit; }
  return [b, u];
}
export const barLength = (s, bar) => ticksPerBar(...meterAt(s, bar));
export function barStart(s, bar) {
  bar = Math.max(1, bar);
  if (!s.meters.length) return (bar - 1) * ticksPerBar(s.beats, s.unit);
  let t = 0, at = 1, len = ticksPerBar(s.beats, s.unit);
  for (const c of s.meters) {
    if (c.bar >= bar) break;
    t += Math.max(0, c.bar - at) * len;
    at = Math.max(at, c.bar);
    len = ticksPerBar(c.beats, c.unit);
  }
  return t + (bar - at) * len;
}
export function barAt(s, tick) {
  if (!s.meters.length) return Math.floor(tick / ticksPerBar(s.beats, s.unit)) + 1;
  let t = 0, at = 1, len = ticksPerBar(s.beats, s.unit);
  for (const c of s.meters) {
    const next = t + Math.max(0, c.bar - at) * len;
    if (tick < next) break;
    t = next; at = Math.max(at, c.bar); len = ticksPerBar(c.beats, c.unit);
  }
  return at + Math.floor((tick - t) / len);
}
export function tidyMeters(s) {
  s.meters.sort((a, b) => a.bar - b.bar);
  const out = [];
  let b = s.beats, u = s.unit;
  for (const c0 of s.meters) {
    const c = { bar: clamp(c0.bar, 1, 999), beats: clamp(c0.beats, 1, 32), unit: clamp(c0.unit, 1, 16) };
    if (out.length && out[out.length - 1].bar === c.bar) { out.pop(); if (out.length) { b = out[out.length - 1].beats; u = out[out.length - 1].unit; } else { b = s.beats; u = s.unit; } }
    if (c.beats === b && c.unit === u) continue;
    out.push(c); b = c.beats; u = c.unit;
  }
  s.meters = out;
}

// ---------------------------------------------------------------- the pattern track
// Every chained pattern placed one after another, repeats unrolled (nested repeats work; an unmatched end repeat
// repeats from the start). -> { events, length }
export function expandChain(s) {
  const out = [];
  let pos = 0, i = 0, guard = 0;
  const stack = [];
  while (i < s.chain.length && ++guard < 100000 && pos < 999 * 32 * 384) {
    const st = s.chain[i];
    if (st.kind === PLAY) {
      const p = st.value >= 1 && st.value <= 99 ? s.patterns[st.value - 1] : null;
      if (p && p.bars > 0) {
        const len = p.bars * ticksPerBar(p.beats, p.unit);
        for (const e of p.events)
          if (e.tick < len) { const x = { ...e, tick: e.tick + pos }; if (x.kind === NOTE) x.gate = Math.min(x.gate, len - e.tick); out.push(x); }
        pos += len;
      }
      ++i;
    } else if (st.kind === REPEAT_BEGIN) { stack.push({ begin: i + 1, remaining: -1 }); ++i; }
    else {
      if (!stack.length) stack.push({ begin: 0, remaining: -1 });
      const f = stack[stack.length - 1];
      if (f.remaining < 0) f.remaining = clamp(st.value, 1, 99) - 1;
      if (f.remaining > 0) { --f.remaining; i = f.begin; } else { stack.pop(); ++i; }
    }
  }
  sortEvents(out);
  return { events: out, length: pos };
}
export function lengthTicks(s) {
  let end = 0;
  for (const t of s.tracks) for (const e of t) end = Math.max(end, noteEnd(e));
  end = Math.max(end, expandChain(s).length);
  const bars = Math.max(Math.max(0, s.barsMin), end === 0 ? 0 : barAt(s, end - 1));
  return barStart(s, bars + 1);
}
export const lengthBars = s => { const t = lengthTicks(s); return t === 0 ? 0 : barAt(s, t - 1); };
export const isEmpty = s => s.tracks.every(t => !t.length) && expandChain(s).length === 0;

// ---------------------------------------------------------------- what plays
// Every track's events (and the pattern track's) as note-ons and -offs on their channels, sorted (note-offs first at a
// tick, so a repeated note starts again cleanly). -> { events: [{ tick, ch, kind: 'on'|'off'|'cc'|'bend'|'at', a, b,
// track (0-14, 15 the pattern track) }], length }
export const ON = 0, OFF = 1, CC = 2, PB = 3, AT = 5;
export function timeline(s) {
  const ev = [];
  const add = (list, ch, track) => {
    for (const e of list) {
      if (e.kind === NOTE) {
        if (e.a > 127 || e.b < 1 || e.b > 127) continue;
        ev.push({ tick: e.tick, ch, kind: ON, a: e.a, b: e.b, track });
        ev.push({ tick: e.tick + Math.max(1, e.gate), ch, kind: OFF, a: e.a, b: 0, track });
      } else if (e.kind === CONTROL) ev.push({ tick: e.tick, ch, kind: CC, a: e.a & 127, b: e.b & 127, track });
      else if (e.kind === BEND) ev.push({ tick: e.tick, ch, kind: PB, a: e.a & 127, b: e.b & 127, track });
      else if (e.kind === AFTERTOUCH) ev.push({ tick: e.tick, ch, kind: AT, a: e.a & 127, b: 0, track });
    }
  };
  for (let i = 0; i < TRACKS; ++i) add(s.tracks[i], s.channel[i] & 15, i);
  add(expandChain(s).events, s.channel[15] & 15, 15);
  ev.sort((x, y) => x.tick !== y.tick ? x.tick - y.tick : (y.kind === OFF) - (x.kind === OFF));
  return { events: ev, length: lengthTicks(s) };
}
// the MIDI bytes of a timeline event
export function midiBytes(e) {
  switch (e.kind) {
    case ON: return [0x90 | e.ch, e.a, e.b];
    case OFF: return [0x80 | e.ch, e.a, 0];
    case CC: return [0xB0 | e.ch, e.a, e.b];
    case PB: return [0xE0 | e.ch, e.a, e.b];
    case AT: return [0xD0 | e.ch, e.a];
  }
  return [];
}

// ---------------------------------------------------------------- the SY77 disk's song (core/VoiceFileDisk.cpp)
// Events: 8n/9n advance n clocks; An dd advance; Bn dd advance 2048 more; Cn kk vv a note (gate 4n); Dn gg kk vv a
// note (gate 4 (n << 7 | gg)); FB cc vv control; FD vv aftertouch; FE ll mm bend.
function parseTrack(b, from, to) {
  const ev = [];
  let tick = 0, i = from, notes = 0;
  while (i < to) {
    const s = b[i];
    let j = i + 1;
    while (j < to && b[j] < 0x80) ++j;
    const x = k => b[i + 1 + k], nx = j - i - 1, h = s >> 4;
    if (h === 8 || h === 9) tick += s & 0x1F;
    else if (h === 0xA && nx === 1) tick += ((s & 15) << 7) | x(0);
    else if (h === 0xB && nx === 1) tick += 2048 + (((s & 15) << 7) | x(0));
    else if (h === 0xC && nx === 2) { ev.push({ tick, kind: NOTE, a: x(0), b: x(1), gate: 4 * (s & 15) }); ++notes; }
    else if (h === 0xD && nx === 3) { ev.push({ tick, kind: NOTE, a: x(1), b: x(2), gate: 4 * (((s & 15) << 7) | x(0)) }); ++notes; }
    else if (s === 0xFB && nx === 2) ev.push({ tick, kind: CONTROL, a: x(0), b: x(1), gate: 0 });
    else if (s === 0xFD && nx === 1) ev.push({ tick, kind: AFTERTOUCH, a: x(0), b: 0, gate: 0 });
    else if (s === 0xFE && nx === 2) ev.push({ tick, kind: BEND, a: x(0), b: x(1), gate: 0 });
    i = j;
  }
  return { events: ev, length: tick, notes };
}
// A time signature byte: (beats - 1) * 8 + sixteenths a beat (0x1C 4/4, 0x04 1/4)
export function decodeMeter(v) {
  const b = (v >> 3) + 1, six = v & 7;
  if (v > 0x7F || (six !== 4 && six !== 2 && six !== 1)) return null;
  return [b, 16 / six];
}
const keep = e => e.kind !== NOTE || (e.a <= 127 && e.b >= 1 && e.b <= 127);
const tidyEvents = evs => sortEvents(evs.filter(keep).map(e => ({ ...e, a: e.a & 127, b: e.b & 127, gate: e.kind === NOTE ? Math.max(1, e.gate) : 0 })));
// A whole SY77 disk file (.T0x, the song area from 0x10800): its song, or null when it has none
export function readDiskSong(d) {
  const HDR = 0x10800, SONG0 = 0x11400, TABLE = 0x10C26, AREA = 0x10C23, METERS = 0x1083C, TRACKFLAGS = 0x1082A, PTRACK = TABLE + 99 * 9;
  if (d.length <= SONG0) return null;
  const s = newSong();
  s.tempo = clamp(d[HDR + 0x1C] || 120, 30, 250);
  for (let k = 0; k < 16; ++k) s.channel[k] = d[HDR + 0x2C + k] < 16 ? d[HDR + 0x2C + k] : k;
  // the tracks: blocks F0 n ... F2 from the song area on, the first for each track
  const seen = new Array(16).fill(false);
  let songLen = 0;
  for (let a = SONG0; a + 1 < d.length; ++a) {
    if (d[a] !== 0xF0 || d[a + 1] > 0x0F) continue;
    let e = a + 2;
    while (e < d.length && d[e] !== 0xF2) ++e;
    if (e >= d.length) break;
    const n = d[a + 1];
    if (n !== 15 && !seen[n]) {
      const t = parseTrack(d, a + 2, e);
      if (t.notes > 0 || t.events.length) { songLen = Math.max(songLen, t.length); s.tracks[n] = tidyEvents(t.events); }
      seen[n] = true;
    }
    a = a + 1;
  }
  // the time signature: one byte a bar; the most used is the song's, the others changes
  const meters = d.length > METERS + 999 ? Array.from(d.subarray(METERS, METERS + 999)) : [];
  if (meters.length) {
    const uses = new Map(), bars = clamp(Math.floor(songLen / 384) + 1, 1, meters.length);
    for (let b = 0; b < bars; ++b) { const m = decodeMeter(meters[b]); if (m) uses.set(m.join('/'), (uses.get(m.join('/')) || 0) + 1); }
    let best = 0;
    for (const [m, n] of [...uses.entries()].sort((x, y) => { const a = x[0].split('/').map(Number), b = y[0].split('/').map(Number); return a[0] - b[0] || a[1] - b[1]; })) if (n > best) { best = n; [s.beats, s.unit] = m.split('/').map(Number); }
    for (let b = 0; b < bars; ++b) { const m = decodeMeter(meters[b]); if (m) s.meters.push({ bar: b + 1, beats: m[0], unit: m[1] }); }
    tidyMeters(s);
  }
  // track 16: pattern numbers 1-99, 0x80 repeat start, 0x80 + n repeat end (n more times), 0xFF the end
  if (d.length > PTRACK + 256 && (d[TRACKFLAGS + 1] & 0x80)) {
    const t = [];
    let depth = 0, ok = false;
    for (let a = PTRACK; a < PTRACK + 256; ++a) {
      const b = d[a];
      if (b === 0xFF) { ok = true; break; }
      if (b >= 1 && b <= 99) t.push(b);
      else if (b === 0x80) { ++depth; t.push(b); }
      else if (b >= 0x81 && b <= 0x80 + 99) { --depth; t.push(b); }
      else break;
      if (depth < -1) break;
    }
    if (ok) for (const b of t) s.chain.push(b === 0x80 ? { kind: REPEAT_BEGIN, value: 1 } : b > 0x80 ? { kind: REPEAT_END, value: clamp(b - 0x80 + 1, 2, 99) } : { kind: PLAY, value: b });
  }
  // the patterns: blocks tagged 15, numbered by the table at 0x10C26 (9 bytes a pattern: in use, time signature, bars,
  // start, end) when it matches them, else in the order stored
  const blocks = [];
  let offset = 0;
  for (let a = SONG0; a + 1 < d.length; ++a) {
    if (d[a] !== 0xF0 || d[a + 1] > 0x0F) continue;
    let e = a + 2;
    while (e < d.length && d[e] !== 0xF2) ++e;
    if (e >= d.length) break;
    if (d[a + 1] === 15) { blocks.push({ at: a + 2, len: e - a - 2, offset }); offset += e - a - 2 + 3; }
    a = e;
  }
  if (blocks.length && d.length >= TABLE + 99 * 9) {
    const v3 = p => d[p] * 512 + d[p + 1] * 256 + d[p + 2];
    const numberOf = blocks.map(() => 0), barsOf = blocks.map(() => 0), meterOf = blocks.map(() => 0x1C);
    let matched = 0;
    if (v3(AREA) === offset)
      for (let i = 0; i < 99; ++i) {
        const r = TABLE + 9 * i;
        if (d[r] !== 1) continue;
        const st = v3(r + 3), en = v3(r + 6);
        for (let k = 0; k < blocks.length; ++k)
          if (blocks[k].offset === st && en === st + blocks[k].len + 2 && numberOf[k] === 0) { numberOf[k] = i + 1; meterOf[k] = d[r + 1]; barsOf[k] = d[r + 2]; ++matched; break; }
      }
    const byTable = matched === blocks.length;
    blocks.forEach((b, k) => {
      const number = byTable ? numberOf[k] : k + 1;
      if (number < 1 || number > 99) return;
      const t = parseTrack(d, b.at, b.at + b.len);
      const m = byTable ? decodeMeter(meterOf[k]) || [4, 4] : [4, 4];
      const bar = PPQ * 4 * m[0] / m[1];
      const bars = clamp(byTable && barsOf[k] >= 1 ? barsOf[k] : Math.floor((t.length + bar - 1) / bar), 1, 32);
      const len = bars * ticksPerBar(m[0], m[1]);
      s.patterns[number - 1] = { bars, beats: m[0], unit: m[1], events: tidyEvents(t.events).filter(e => e.tick < len) };
    });
  }
  s.barsMin = songLen === 0 ? 0 : barAt(s, songLen - 1);
  return isEmpty(s) ? null : s;
}

// ---------------------------------------------------------------- song edit jobs (the SY77's 1-16), bars 1-based, inclusive
const spanOf = (s, from, to) => { from = Math.max(1, from); to = Math.max(from, to); return [barStart(s, from), barStart(s, to + 1)]; };
const inSpan = (e, sp) => e.tick >= sp[0] && e.tick < sp[1];
export const quantizeTicks = div => div > 0 ? Math.floor(384 / div) : 0;   // 4 -> 96 (1/4), 6 -> 64 (quarter triplets) ... 48 -> 8
export const DIVISIONS = [4, 6, 8, 12, 16, 24, 32, 48];
export const JOBS = [
  { id: 'quantize', name: 'Quantize', args: [['Grid (1/n)', 'div', 16, DIVISIONS], ['Lengths too', 'gate', 0, [0, 1]]] },
  { id: 'gate', name: 'Modify gate time', args: [['Rate %', 'rate', 100, 0, 200], ['Offset (clocks)', 'offset', 0, -9999, 9999]] },
  { id: 'velocity', name: 'Modify velocity', args: [['Rate %', 'rate', 100, 0, 200], ['Offset', 'offset', 0, -99, 99]] },
  { id: 'crescendo', name: 'Crescendo', args: [['Range', 'range', 20, -99, 99]] },
  { id: 'transpose', name: 'Transpose', args: [['Semitones', 'semis', 12, -127, 127]] },
  { id: 'thin', name: 'Thin out', args: [['Aftertouch', 'at', 1, [0, 1]], ['Bend', 'bend', 1, [0, 1]], ['Controllers', 'cc', 1, [0, 1]]] },
  { id: 'erase', name: 'Erase events', args: [['Aftertouch', 'at', 1, [0, 1]], ['Bend', 'bend', 1, [0, 1]], ['Controllers', 'cc', 1, [0, 1]]] },
  { id: 'noteshift', name: 'Note shift', args: [['From note', 'from', 36, 0, 127], ['To note', 'to', 38, 0, 127]] },
  { id: 'clock', name: 'Clock move', args: [['Clocks', 'clocks', 0, -99, 99]] },
  { id: 'copy', name: 'Copy measures', args: [['To track', 'dst', 1, 1, 15], ['To bar', 'bar', 1, 1, 999], ['Times', 'times', 1, 1, 99]] },
  { id: 'erasem', name: 'Erase measures', args: [] },
  { id: 'delete', name: 'Delete measures (every track)', args: [], all: true },
  { id: 'create', name: 'Create measures (every track)', args: [['Bars', 'count', 1, 1, 99]], all: true },
  { id: 'mix', name: 'Mix track', args: [['Into track', 'dst', 2, 1, 15]] },
  { id: 'erasetrack', name: 'Erase track', args: [], noRange: true },
  { id: 'clear', name: 'Clear song', args: [], all: true, noRange: true },
  { id: 'getpat', name: 'Get pattern (bars to a pattern)', args: [['Pattern', 'pat', 1, 1, 99]] },
  { id: 'putpat', name: 'Put pattern (into the track)', args: [['Pattern', 'pat', 1, 1, 99]], fromOnly: true },
  { id: 'copypat', name: 'Copy pattern', args: [['From pattern', 'pfrom', 1, 1, 99], ['To pattern', 'pat', 2, 1, 99]], all: true, noRange: true },
];
// Runs job `id` on track `track` (1-15) over bars from-to with args `a`; returns the song changed (a copy)
export function runJob(s0, id, track, from, to, a) {
  const s = cloneSong(s0), t = s.tracks[track - 1], sp = spanOf(s, from, to);
  const notes = f => { for (const e of t) if (e.kind === NOTE && inSpan(e, sp)) f(e); };
  switch (id) {
    case 'quantize': {
      const g = quantizeTicks(a.div);
      notes(e => { const b0 = barStart(s, barAt(s, e.tick)); e.tick = b0 + lround((e.tick - b0) / g) * g; if (a.gate) e.gate = Math.max(g, lround(e.gate / g) * g); });
      sortEvents(t); break;
    }
    case 'gate': notes(e => { e.gate = clamp(lround(e.gate * clamp(a.rate, 0, 200) / 100) + a.offset, 1, 8188); }); break;
    case 'velocity': notes(e => { e.b = clamp(64 + lround((e.b - 64) * clamp(a.rate, 0, 200) / 100) + a.offset, 1, 127); }); break;
    case 'crescendo': notes(e => { e.b = clamp(e.b + lround(clamp(a.range, -99, 99) * (e.tick - sp[0]) / (sp[1] - sp[0])), 1, 127); }); break;
    case 'transpose': notes(e => { e.a = clamp(e.a + a.semis, 0, 127); }); break;
    case 'thin': {
      const count = new Map();
      s.tracks[track - 1] = t.filter(e => {
        const thin = inSpan(e, sp) && ((e.kind === AFTERTOUCH && a.at) || (e.kind === BEND && a.bend) || (e.kind === CONTROL && a.cc && !(e.a >= 64 && e.a <= 69)));
        if (!thin) return true;
        const k = e.kind * 256 + (e.kind === CONTROL ? e.a : 0), n = count.get(k) || 0;
        count.set(k, n + 1);
        return !(n & 1);
      });
      break;
    }
    case 'erase': s.tracks[track - 1] = t.filter(e => !(inSpan(e, sp) && ((e.kind === AFTERTOUCH && a.at) || (e.kind === BEND && a.bend) || (e.kind === CONTROL && a.cc)))); break;
    case 'noteshift': notes(e => { if (e.a === a.from) e.a = clamp(a.to, 0, 127); }); break;
    case 'clock': for (const e of t) if (inSpan(e, sp)) e.tick = Math.max(0, e.tick + clamp(a.clocks, -99, 99)); sortEvents(t); break;
    case 'copy': {
      const len = sp[1] - sp[0], piece = t.filter(e => inSpan(e, sp)).map(e => ({ ...e, tick: e.tick - sp[0] }));
      let dst = s.tracks[a.dst - 1];
      for (let k = 0; k < clamp(a.times, 1, 99); ++k) {
        const d = barStart(s, Math.max(1, a.bar)) + k * len, ds = [d, d + len];
        dst = dst.filter(e => !inSpan(e, ds));
        for (const x of piece) dst.push({ ...x, tick: x.tick + d });
      }
      s.tracks[a.dst - 1] = sortEvents(dst);
      break;
    }
    case 'erasem': s.tracks[track - 1] = t.filter(e => !inSpan(e, sp)); break;
    case 'delete': {
      const len = sp[1] - sp[0], f = Math.max(1, from), count = Math.max(f, to) - f + 1;
      for (let k = 0; k < TRACKS; ++k) s.tracks[k] = s.tracks[k].filter(e => !inSpan(e, sp)).map(e => e.tick >= sp[1] ? { ...e, tick: e.tick - len } : e);
      const keepM = meterAt(s, f + count), m = [];
      for (const c of s.meters) { if (c.bar < f) m.push(c); else if (c.bar >= f + count) m.push({ ...c, bar: c.bar - count }); }
      m.push({ bar: f, beats: keepM[0], unit: keepM[1] });
      s.meters = m; tidyMeters(s);
      s.barsMin = Math.max(0, s.barsMin - count);
      break;
    }
    case 'create': {
      const bar = Math.max(1, from), n = clamp(a.count, 1, 99), at = barStart(s, bar), len = n * barLength(s, bar);
      for (const tr of s.tracks) for (const e of tr) if (e.tick >= at) e.tick += len;
      for (const c of s.meters) if (c.bar > bar) c.bar += n;
      s.barsMin = Math.max(s.barsMin, bar - 1) + n; s.barsMin = Math.max(s.barsMin, lengthBars(s));
      break;
    }
    case 'mix': s.tracks[a.dst - 1] = sortEvents(s.tracks[a.dst - 1].concat(t.filter(e => inSpan(e, sp)).map(e => ({ ...e })))); break;
    case 'erasetrack': s.tracks[track - 1] = []; break;
    case 'clear': s.tracks = s.tracks.map(() => []); s.chain = []; s.barsMin = 0; break;
    case 'getpat': {
      const f = Math.max(1, from), l = clamp(to, f, f + 31), gsp = spanOf(s, f, l);
      s.patterns[a.pat - 1] = { bars: l - f + 1, beats: s.beats, unit: s.unit, events: t.filter(e => inSpan(e, gsp)).map(e => ({ ...e, tick: e.tick - gsp[0] })) };
      break;
    }
    case 'putpat': {
      const p = s.patterns[a.pat - 1];
      if (!p.bars) break;
      const at = barStart(s, Math.max(1, from)), len = p.bars * ticksPerBar(p.beats, p.unit), ds = [at, at + len];
      s.tracks[track - 1] = sortEvents(t.filter(e => !inSpan(e, ds)).concat(p.events.filter(x => x.tick < len).map(x => ({ ...x, tick: x.tick + at }))));
      break;
    }
    case 'copypat': if (a.pfrom !== a.pat) s.patterns[a.pat - 1] = JSON.parse(JSON.stringify(s.patterns[a.pfrom - 1])); break;
  }
  return s;
}

// ---------------------------------------------------------------- recording
// A recorded take (events with song clocks) merged into a track: replace erases [from, to) first; notes quantized to
// q clocks (0 off)
export function mergeTake(track, take, from, to, replace, q) {
  if (q > 0) for (const e of take) if (e.kind === NOTE) e.tick = lround(e.tick / q) * q;
  const sp = [from, to];
  const out = replace ? track.filter(e => !inSpan(e, sp)) : track.slice();
  for (const e of take) if (inSpan(e, sp)) out.push(e);
  return sortEvents(out);
}
// Live MIDI (performance.now() times) into events: `at(ms)` gives the song clock; note-offs close their notes
export function takeRecorder(at) {
  const open = new Map(), events = [];
  return {
    events,
    midi(ms, d) {
      const st = d[0] & 0xF0, ch = d[0] & 15, tick = Math.max(0, lround(at(ms)));
      if (st === 0x90 && d[2]) { const e = { tick, kind: NOTE, a: d[1], b: d[2], gate: 1, ch }; events.push(e); open.set(ch * 128 + d[1], e); }
      else if (st === 0x80 || (st === 0x90 && !d[2])) { const e = open.get(ch * 128 + d[1]); if (e) { e.gate = Math.max(1, tick - e.tick); open.delete(ch * 128 + d[1]); } }
      else if (st === 0xB0) events.push({ tick, kind: CONTROL, a: d[1], b: d[2], gate: 0, ch });
      else if (st === 0xE0) events.push({ tick, kind: BEND, a: d[1], b: d[2], gate: 0, ch });
      else if (st === 0xD0) events.push({ tick, kind: AFTERTOUCH, a: d[1], b: 0, gate: 0, ch });
    },
    finish(ms) { for (const e of open.values()) e.gate = Math.max(1, lround(at(ms)) - e.tick); open.clear(); return sortEvents(events); },
  };
}

// ---------------------------------------------------------------- standard MIDI files
function vlq(o, v) { const b = [v & 0x7F]; while ((v >>>= 7) > 0) b.push(0x80 | (v & 0x7F)); while (b.length) o.push(b.pop()); }
const be32 = (o, v) => o.push((v >>> 24) & 255, (v >>> 16) & 255, (v >>> 8) & 255, v & 255);
function chunk(out, ev, name) {
  ev = ev.map((e, i) => ({ ...e, i })).sort((a, b) => a.tick !== b.tick ? a.tick - b.tick : a.order !== b.order ? a.order - b.order : a.i - b.i);
  const d = [];
  if (name) { d.push(0, 0xFF, 0x03); vlq(d, name.length); for (const c of name) d.push(c.charCodeAt(0) & 0x7F); }
  let last = 0;
  for (const e of ev) { vlq(d, e.tick - last); last = e.tick; d.push(...e.bytes); }
  d.push(0, 0xFF, 0x2F, 0);
  out.push(0x4D, 0x54, 0x72, 0x6B); be32(out, d.length);
  for (const b of d) out.push(b);
}
// Type 1: a tempo track, tracks 1-15, the pattern track
export function toMidiFile(s) {
  const out = [0x4D, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 1, 0, TRACKS + 2, 0, PPQ];
  const tempo = [];
  const us = Math.floor(60000000 / clamp(s.tempo, 30, 250));
  tempo.push({ tick: 0, order: 0, bytes: [0xFF, 0x51, 0x03, (us >> 16) & 255, (us >> 8) & 255, us & 255] });
  const sig = (tick, beats, unit) => { let d = 0; while ((1 << d) < unit) ++d; tempo.push({ tick, order: 0, bytes: [0xFF, 0x58, 0x04, beats, d, 24, 8] }); };
  const m1 = meterAt(s, 1);
  sig(0, m1[0], m1[1]);
  for (const c of s.meters) if (c.bar > 1) sig(barStart(s, c.bar), c.beats, c.unit);
  const raw = (list, ch) => {
    const o = [];
    for (const e of list) {
      if (e.kind === NOTE) { o.push({ tick: e.tick, order: 1, bytes: [0x90 | ch, e.a, e.b] }); o.push({ tick: e.tick + Math.max(1, e.gate), order: 0, bytes: [0x80 | ch, e.a, 0] }); }
      else if (e.kind === CONTROL) o.push({ tick: e.tick, order: 1, bytes: [0xB0 | ch, e.a, e.b] });
      else if (e.kind === BEND) o.push({ tick: e.tick, order: 1, bytes: [0xE0 | ch, e.a, e.b] });
      else if (e.kind === AFTERTOUCH) o.push({ tick: e.tick, order: 1, bytes: [0xD0 | ch, e.a] });
    }
    return o;
  };
  chunk(out, tempo, s.name || 'Evenkeel');
  for (let t = 0; t < TRACKS; ++t) chunk(out, raw(s.tracks[t], s.channel[t] & 15), `Track ${t + 1}`);
  chunk(out, raw(expandChain(s).events, s.channel[15] & 15), 'Pattern track');
  return Uint8Array.from(out);
}
// A standard MIDI file (type 0 or 1) as a song: each channel that plays on a track of its own (in the order they
// first appear, at most 15; the 16th and later channels join the last track), clocks rescaled to 96 a quarter note,
// the first tempo and time signature the song's, the later time signatures its changes. Throws on a file it can't read.
export function readMidiFile(b) {
  const str = (p, n) => String.fromCharCode(...b.subarray(p, p + n));
  const u32 = p => ((b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3]) >>> 0, u16 = p => (b[p] << 8) | b[p + 1];
  let p = 0;
  while (p + 8 <= b.length && str(p, 4) !== 'MThd') ++p;      // (a RIFF RMID wrapper, or junk before)
  if (p + 14 > b.length) throw new Error('Not a standard MIDI file.');
  const format = u16(p + 8), ntr = u16(p + 10), div = u16(p + 12);
  if (div & 0x8000) throw new Error('This MIDI file counts time in SMPTE frames, which isn\'t read here.');
  if (format > 1) throw new Error('A type 2 MIDI file (separate patterns) isn\'t read here.');
  p += 8 + u32(p + 4);
  const scale = PPQ / div, raw = [];
  let tempo = 0, meters = [], name = '';
  for (let k = 0; k < ntr && p + 8 <= b.length; ++k) {
    if (str(p, 4) !== 'MTrk') { p += 8 + u32(p + 4); --k; continue; }
    const end = Math.min(b.length, p + 8 + u32(p + 4));
    let q = p + 8, tick = 0, run = 0;
    const vq = () => { let v = 0, c; do { c = b[q++]; v = (v << 7) | (c & 0x7F); } while (c & 0x80 && q < end); return v; };
    while (q < end) {
      tick += vq();
      let st = b[q];
      if (st & 0x80) ++q; else st = run;
      if (st === 0xFF) {
        const type = b[q++], len = vq();
        if (type === 0x51 && len === 3 && !tempo) tempo = Math.round(60000000 / ((b[q] << 16) | (b[q + 1] << 8) | b[q + 2]));
        if (type === 0x58 && len >= 2) meters.push({ tick, beats: b[q], unit: 1 << b[q + 1] });
        if (type === 0x03 && !name && k === 0) name = str(q, Math.min(len, 24)).replace(/[^\x20-\x7E]/g, '');
        if (type === 0x2F) break;
        q += len; continue;
      }
      if (st === 0xF0 || st === 0xF7) { q += vq(); continue; }
      run = st;
      const hi = st & 0xF0, n = hi === 0xC0 || hi === 0xD0 ? 1 : 2, d1 = b[q], d2 = n > 1 ? b[q + 1] : 0;
      q += n;
      raw.push({ tick: Math.round(tick * scale), st, d1, d2, trk: k });
    }
    p = end;
  }
  raw.sort((x, y) => x.tick - y.tick);
  const s = newSong();
  s.name = name;
  s.tempo = clamp(tempo || 120, 30, 250);
  // tracks by channel
  const trackOf = new Map();
  for (const r of raw) {
    const ch = r.st & 15, hi = r.st & 0xF0;
    if (hi === 0xC0) continue;                                   // (program changes: the FM-1's multi says the voices)
    if (!trackOf.has(ch)) { const t = Math.min(trackOf.size, TRACKS - 1); trackOf.set(ch, t); s.channel[t] = ch; }
  }
  const open = new Map();
  for (const r of raw) {
    const ch = r.st & 15, hi = r.st & 0xF0, t = trackOf.get(ch);
    if (t === undefined) continue;
    const tr = s.tracks[t];
    if (hi === 0x90 && r.d2) { const e = { tick: r.tick, kind: NOTE, a: r.d1, b: r.d2, gate: 1 }; tr.push(e); const key = ch * 128 + r.d1; (open.get(key) || open.set(key, []).get(key)).push(e); }
    else if (hi === 0x80 || hi === 0x90) { const l = open.get(ch * 128 + r.d1); const e = l && l.shift(); if (e) e.gate = Math.max(1, r.tick - e.tick); }
    else if (hi === 0xB0) tr.push({ tick: r.tick, kind: CONTROL, a: r.d1, b: r.d2, gate: 0 });
    else if (hi === 0xE0) tr.push({ tick: r.tick, kind: BEND, a: r.d1, b: r.d2, gate: 0 });
    else if (hi === 0xD0) tr.push({ tick: r.tick, kind: AFTERTOUCH, a: r.d1, b: 0, gate: 0 });
  }
  for (const l of open.values()) for (const e of l) e.gate = PPQ;   // (a note never let go: a quarter note)
  s.tracks.forEach(sortEvents);
  if (meters.length) {
    meters.sort((x, y) => x.tick - y.tick);
    const first = meters.filter(m => m.tick === 0).pop();
    if (first) { s.beats = clamp(first.beats, 1, 32); s.unit = clamp(first.unit, 1, 16); }
    for (const m of meters) if (m.tick > 0) {
      const at = Math.round(m.tick * scale);
      s.meters.push({ bar: barAt(s, at) + (at > barStart(s, barAt(s, at)) ? 1 : 0), beats: m.beats, unit: m.unit });
      tidyMeters(s);
    }
  }
  let end = 0;
  for (const t of s.tracks) for (const e of t) end = Math.max(end, noteEnd(e));
  s.barsMin = end ? barAt(s, end - 1) : 0;
  if (isEmpty(s)) throw new Error('No notes in this MIDI file.');
  return s;
}

// ---------------------------------------------------------------- a summary of a track, for the page's overview
export function trackSummary(list) {
  let notes = 0, lo = 127, hi = 0;
  for (const e of list) if (e.kind === NOTE) { ++notes; lo = Math.min(lo, e.a); hi = Math.max(hi, e.a); }
  return { events: list.length, notes, lo, hi };
}

// ---------------------------------------------------------------- the pattern track as text: "1 2 [ 3 4 ]x3 5"
export function chainText(chain) {
  return chain.map(c => c.kind === PLAY ? String(c.value) : c.kind === REPEAT_BEGIN ? '[' : `]x${c.value}`).join(' ');
}
export function parseChain(text) {
  const out = [];
  for (const tok of text.trim().split(/[\s,]+/).filter(Boolean)) {
    let m;
    if (tok === '[') out.push({ kind: REPEAT_BEGIN, value: 1 });
    else if ((m = /^\](?:x(\d+))?$/i.exec(tok))) out.push({ kind: REPEAT_END, value: clamp(+(m[1] || 2), 2, 99) });
    else if (/^\d+$/.test(tok) && +tok >= 1 && +tok <= 99) out.push({ kind: PLAY, value: +tok });
    else throw new Error(`"${tok}" isn't a pattern (1-99), [ or ]x2-]x99.`);
  }
  return out;
}

// ---------------------------------------------------------------- the song written into an SY77 disk file (.T0x)
// Into a copy of `disk` (an SY77 disk file with a song area: its voices, multis and the song header's other bytes kept):
// the tempo, name, tracks' channels and which tracks hold data (0x1082A: a bit a track, bit 15 the pattern track), a
// time signature a bar (0x1083C, 999 bytes), the pattern table (0x10C26: in use, time signature, bars, the block's
// first and last byte in the pattern area, as (x << 9 | y << 8 | z) in three bytes; 0x10C23 the area's size), the
// pattern track (0x10FA1, 0xFF ends it), then from 0x11400 each track's block (F0 n, its events, F2), the patterns'
// blocks (F0 0F ... F2), F1, and F8 to the next 1 KB. Rests: 8n (under 32 clocks), An dd (under 2048), Bn dd (2048
// more, as many as it takes); notes Cn kk vv (gate 4n, under 64 clocks) or Dn gg kk vv. The SY77 itself also splits
// rests at bar lines as it records; a reader adds them up either way. -> { bytes, notes } or throws
export function writeDiskSong(disk, s, name = s.name) {
  const HDR = 0x10800, SONG0 = 0x11400, TABLE = 0x10C26, AREA = 0x10C23, METERS = 0x1083C, PTRACK = TABLE + 99 * 9;
  if (disk.length < SONG0 || String.fromCharCode(...disk.subarray(HDR, HDR + 8)) !== 'COM-KSEQ')
    throw new Error('That file has no song area: an SY77 or TG77 disk file (.T0x, not a Synth All .J0x) is needed to write into.');
  const meterByte = (beats, unit) => {
    const six = unit === 4 ? 4 : unit === 8 ? 2 : unit === 16 ? 1 : 0;
    if (!six || beats < 1 || beats > 16) throw new Error(`The SY77 can't keep a time signature of ${beats}/${unit} (1-16 beats of 1/4, 1/8 or 1/16).`);
    return (beats - 1) << 3 | six;
  };
  const enc = (list, end = 0) => {
    const o = [];
    let t = 0;
    const rest = dl => {
      while (dl > 0) {
        if (dl < 32) { o.push(0x80 | dl); dl = 0; }
        else if (dl < 2048) { o.push(0xA0 | (dl >> 7), dl & 127); dl = 0; }
        else { const k = Math.min(dl - 2048, 2047); o.push(0xB0 | (k >> 7), k & 127); dl -= 2048 + k; }
      }
    };
    for (const e of list) {
      rest(e.tick - t); t = Math.max(t, e.tick);
      if (e.kind === NOTE) {
        const g = clamp(Math.round(e.gate / 4), 0, 2047);
        if (g < 16) o.push(0xC0 | g, e.a & 127, clamp(e.b, 1, 127)); else o.push(0xD0 | (g >> 7), g & 127, e.a & 127, clamp(e.b, 1, 127));
      } else if (e.kind === CONTROL) o.push(0xFB, e.a & 127, e.b & 127);
      else if (e.kind === AFTERTOUCH) o.push(0xFD, e.a & 127);
      else if (e.kind === BEND) o.push(0xFE, e.a & 127, e.b & 127);
    }
    rest(end - t);                                  /* (a track runs to the song's end, as the SY77 keeps them) */
    return o;
  };
  const songEnd = lengthTicks(s);
  const d = new Uint8Array(Math.max(disk.length, SONG0));
  d.set(disk.subarray(0, Math.min(disk.length, SONG0)));
  d[HDR + 0x1C] = clamp(s.tempo, 30, 250);
  const nm = (name || '').toUpperCase().replace(/[^ -~]/g, ' ').padEnd(8).slice(0, 8);
  for (let i = 0; i < 8; ++i) d[HDR + 0x22 + i] = nm.charCodeAt(i);
  for (let k = 0; k < 16; ++k) d[HDR + 0x2C + k] = s.channel[k] & 15;
  for (let b = 1; b <= 999; ++b) d[METERS + b - 1] = meterByte(...meterAt(s, b));
  // the blocks: tracks 1-15, then the patterns in use
  const body = [];
  let flags = 0, notes = 0;
  s.tracks.forEach((t, k) => {
    if (!t.length) return;
    flags |= 1 << k; notes += t.filter(e => e.kind === NOTE).length;
    body.push(0xF0, k, ...enc(t, songEnd), 0xF2);
  });
  const area = [];
  for (let i = 0; i < 99; ++i) {
    const r = TABLE + 9 * i, p = s.patterns[i];
    d.fill(0, r, r + 9); d[r + 1] = 0x1C; d[r + 2] = 1;
    if (!p.bars) continue;
    const ev = enc(p.events.filter(e => e.tick < p.bars * ticksPerBar(p.beats, p.unit))), st = area.length, en = st + ev.length + 2;
    d[r] = 1; d[r + 1] = meterByte(p.beats, p.unit); d[r + 2] = clamp(p.bars, 1, 32);
    d[r + 3] = st >> 9; d[r + 4] = (st >> 8) & 1; d[r + 5] = st & 255;
    d[r + 6] = en >> 9; d[r + 7] = (en >> 8) & 1; d[r + 8] = en & 255;
    area.push(0xF0, 0x0F, ...ev, 0xF2);
    notes += p.events.filter(e => e.kind === NOTE).length;
  }
  d[AREA] = area.length >> 9; d[AREA + 1] = (area.length >> 8) & 1; d[AREA + 2] = area.length & 255;
  // the pattern track
  const chain = s.chain.map(c => c.kind === PLAY ? c.value : c.kind === REPEAT_BEGIN ? 0x80 : 0x80 + clamp(c.value, 2, 99) - 1);
  if (chain.length > 255) throw new Error('The pattern track is too long for the SY77 (255 steps).');
  d.fill(0xFF, PTRACK, PTRACK + 256);
  chain.forEach((b, i) => { d[PTRACK + i] = b; });
  if (chain.length) flags |= 0x8000;
  d[HDR + 0x2A] = flags & 255; d[HDR + 0x2B] = flags >> 8;
  const song = body.concat(area, [0xF1]);
  const total = Math.ceil((SONG0 + song.length) / 0x400) * 0x400;
  const out = new Uint8Array(total);
  out.set(d.subarray(0, SONG0)); out.set(song, SONG0); out.fill(0xF8, SONG0 + song.length);
  return { bytes: out, notes };
}
