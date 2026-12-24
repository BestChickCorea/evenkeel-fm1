// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the librarian's formats (0.9.22): the FM-1's Internal memory, SY77/TG77 disk files, SY77 SysEx and
// the Evenkeel files, read and written in the browser (and in node, for the tests).
//
// The FM-1 keeps its Internal memory as the SY77 keeps its own (engine/evkp_vf.h), every voice in a wide record:
//   0x200, 0x310  the two micro tunings (128 notes x 2 bytes, then a 10-character name: 266 bytes each)
//   0x800         32 pan memories, 27 bytes each
//   0x1000        16 multis, 170 bytes each (name: 20 characters)
//   0x2000        64 voices, 1376 bytes each (mode, name 1-10, ... element switches at 66 + 9e, elements from 102;
//                 the FM1's own model settings at 1312 + 16e)
// An SY77 disk file ("SY1" header, .T0x / .J0x) has the same layout to 0xFE00, but voices 1-48 in 720-byte records (the
// elements from 84, two switch blocks) and 49-64 at 0xA800. A voice moving between them is widened (evkp_ui_widen) or
// narrowed. An empty slot: mode 0xFF, the name "Empty".
//
// SY77 SysEx (Yamaha's "SY77 MIDI Data Format", voice and multi bulk dumps; desktop Evenkeel's core/SysEx.cpp, ported):
//   F0 43 0n 7A <count MSB, LSB> "LM  8101VC" 00 x14 <memory: 00 internal, 7F edit buffer> <number> <data> <sum> F7
// The data is the disk record with the fields wider than 7 bits split in two.

export const WIDE = 0x2000 + 64 * 1376, NARROW = 0xFE00, REC = 1376, SIZE_A = 720;
export const MULTIS = 0x1000, MULTI_SZ = 170, PANS = 0x800, PAN_SZ = 27, MICRO = [0x200, 0x310], MICRO_SZ = 266;
const VOICE_A = 0x2000, VOICE_B = 0xA800;
const LAYOUT = ['F', 'FF', 'FFFF', 'F', 'FF', 'W', 'WW', 'WWWW', 'FW', 'FFWW'];
export const MODE_NAMES = ['1 FM mono', '2 FM mono', '4 FM mono', '1 FM', '2 FM', '1 AWM', '2 AWM', '4 AWM', '1 FM + 1 AWM', '2 FM + 2 AWM', 'Drum set'];
export const validMode = m => m >= 0 && m <= 10;
export const elements = mode => (mode === 10 ? '' : LAYOUT[mode] || '');

export function recordOffset(size, k) { return size >= WIDE ? VOICE_A + REC * k : k < 48 ? VOICE_A + SIZE_A * k : VOICE_B + REC * (k - 48); }
export function recordSize(size, k) { return size >= WIDE || k >= 48 ? REC : SIZE_A; }
export const multiOffset = m => MULTIS + MULTI_SZ * m;
export const panOffset = b => PANS + PAN_SZ * b;

const text = (b, at, n) => { let s = ''; for (let i = 0; i < n; i++) { const c = b[at + i]; s += c >= 32 && c <= 126 ? String.fromCharCode(c) : c ? '?' : ' '; } return s.replace(/\s+$/, ''); };
const putText = (b, at, n, s) => { for (let i = 0; i < n; i++) { const c = i < s.length ? s.charCodeAt(i) : 32; b[at + i] = c >= 32 && c <= 126 ? c : 63; } };
export const voiceName = rec => text(rec, 1, 10);
export const setVoiceName = (rec, s) => putText(rec, 1, 10, s);
export const multiName = rec => text(rec, 0, 20);
export const setMultiName = (rec, s) => putText(rec, 0, 20, s);
export const isEmpty = rec => !validMode(rec[0]);

/* a record of any size as the FM-1 keeps it (evkp_ui_widen) */
export function widen(r) {
  if (r.length >= REC) return Uint8Array.from(r.subarray(0, REC));
  const out = new Uint8Array(REC);
  out.set(r.subarray(0, 84));
  for (let e = 2; e < 4; e++) out.set([127, 0, 64, 0, 127, 1, 127, 32, 6], 66 + 9 * e);
  if (r[0] === 10) { out.set(r.subarray(84, Math.min(r.length, SIZE_A)), 84); return out; }
  out.set(r.subarray(84, SIZE_A), 102);
  return out;
}
/* back to an SY77 slot of 720 bytes (1-48): voices of four elements don't fit there; 0 then */
export function narrow(rec) {
  const mode = rec[0];
  if (mode === 2 || mode === 7 || mode === 9) return null;
  const out = new Uint8Array(SIZE_A);
  out.set(rec.subarray(0, 84));
  if (mode === 10) out.set(rec.subarray(84, SIZE_A), 84);
  else out.set(rec.subarray(102, 102 + SIZE_A - 84), 84);
  return out;
}
export function emptyRecord() { const r = new Uint8Array(REC); r[0] = 0xFF; setVoiceName(r, 'Empty'); return r; }

/* ---------------------------------------------------------------- a voice and what it brings with it */
// { name, mode, rec (1376), pans: {b: 27 bytes} (the image's own pan memories its elements use), micro: {sel, data} }
export function panRefs(rec) {
  const out = [];
  const lay = elements(rec[0]);
  for (let e = 0; e < lay.length; e++) { const b = rec[66 + 9 * e + 7]; if (b < 32 && !out.includes(b)) out.push(b); }
  return out;
}
export function usesMicro(rec) {
  const lay = elements(rec[0]);
  let any = false;
  for (let e = 0; e < lay.length; e++) any = any || (rec[66 + 9 * e + 8] & 1) === 1;
  return any && (rec[58] === 0 || rec[58] === 1) ? rec[58] : -1;
}
export function voiceFrom(img, k) {
  const size = img.length >= WIDE ? WIDE : NARROW;
  const at = recordOffset(size, k), n = recordSize(size, k);
  const rec = widen(img.subarray(at, at + n));
  const v = { name: voiceName(rec), mode: rec[0], rec, pans: {}, micro: null };
  if (isEmpty(rec)) return v;
  for (const b of panRefs(rec)) v.pans[b] = Uint8Array.from(img.subarray(panOffset(b), panOffset(b) + PAN_SZ));
  const sel = usesMicro(rec);
  if (sel >= 0) v.micro = { sel, data: Uint8Array.from(img.subarray(MICRO[sel], MICRO[sel] + MICRO_SZ)) };
  return v;
}
const same = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);
/* which voices of the image (wide) use pan memory b / micro tuning sel, slot `except` left out */
function panUsers(img, b, except) { const u = []; for (let k = 0; k < 64; k++) if (k !== except && panRefs(img.subarray(recordOffset(WIDE, k), recordOffset(WIDE, k) + REC)).includes(b)) u.push(k); return u; }
function microUsers(img, sel, except) { const u = []; for (let k = 0; k < 64; k++) if (k !== except && usesMicro(img.subarray(recordOffset(WIDE, k), recordOffset(WIDE, k) + REC)) === sel) u.push(k); return u; }
/* puts a voice into slot k of the FM-1's image; its pan memories go in beside it (into a free pan memory when its own
   number holds another that a voice there uses). Returns notes for the user (what couldn't go as it was). */
export function putVoice(img, k, v) {
  const notes = [];
  const rec = Uint8Array.from(v.rec);
  const remap = {};
  for (const [bs, data] of Object.entries(v.pans || {})) {
    const b = +bs;
    const here = img.subarray(panOffset(b), panOffset(b) + PAN_SZ);
    if (same(here, data) || !panUsers(img, b, k).length) { img.set(data, panOffset(b)); continue; }
    let free = -1;
    for (let c = 0; c < 32 && free < 0; c++) {
      const there = img.subarray(panOffset(c), panOffset(c) + PAN_SZ);
      if (same(there, data)) free = c; else if (!panUsers(img, c, k).length && !Object.keys(v.pans).includes(String(c))) free = c;
    }
    if (free < 0) { notes.push(`${v.name}: no free pan memory for its pan ${b + 1}; it keeps the one here`); continue; }
    img.set(data, panOffset(free)); remap[b] = free;
  }
  const lay = elements(rec[0]);
  for (let e = 0; e < lay.length; e++) { const w = 66 + 9 * e + 7; if (remap[rec[w]] !== undefined) rec[w] = remap[rec[w]]; }
  if (v.micro) {
    const at = MICRO[v.micro.sel], here = img.subarray(at, at + MICRO_SZ);
    if (!same(here, v.micro.data)) {
      if (!microUsers(img, v.micro.sel, k).length) img.set(v.micro.data, at);
      else notes.push(`${v.name}: micro tuning ${v.micro.sel + 1} here is another that other voices use; it plays that one`);
    }
  }
  img.set(rec, recordOffset(WIDE, k));
  return notes;
}
export function clearVoice(img, k) { img.set(emptyRecord(), recordOffset(WIDE, k)); }

/* a multi: its record and the internal voices its parts play (memory 0, voice < 64) */
export function multiFrom(img, m) {
  const rec = Uint8Array.from(img.subarray(multiOffset(m), multiOffset(m) + MULTI_SZ));
  const parts = [];
  for (let c = 0; c < 16; c++) { const x = 58 + 7 * c; if ((rec[x + 1] & 3) === 0 && rec[x + 2] < 64) parts.push({ ch: c, voice: rec[x + 2] }); }
  return { name: multiName(rec), rec, parts };
}
export function putMulti(img, m, mu, voiceMap) {
  const rec = Uint8Array.from(mu.rec);
  if (voiceMap) for (let c = 0; c < 16; c++) { const x = 58 + 7 * c; if ((rec[x + 1] & 3) === 0 && voiceMap[rec[x + 2]] !== undefined) rec[x + 2] = voiceMap[rec[x + 2]]; }
  img.set(rec, multiOffset(m));
}

/* ---------------------------------------------------------------- a source: what a file holds */
// { kind, title, voices: [voice or null] (with slot numbers where the file has them), multis: [multi], image? }
export function fromImage(img, kind, title) {
  const voices = [], multis = [];
  for (let k = 0; k < 64; k++) { const v = voiceFrom(img, k); voices.push(isEmpty(v.rec) ? null : Object.assign(v, { slot: k })); }
  for (let m = 0; m < 16; m++) { const mu = multiFrom(img, m); if (mu.name.trim()) multis.push(Object.assign(mu, { slot: m })); }
  return { kind, title, voices, multis, image: img };
}
/* an SY77 / TG77 disk file ("All" .T0x, "Synth All" .J0x): its first 0xFE00 bytes */
export function readDisk(bytes) {
  if (bytes.length < NARROW || String.fromCharCode(...bytes.subarray(0, 3)) !== 'SY1') return null;
  const kind = String.fromCharCode(...bytes.subarray(4, 10));
  if (kind === 'SEQALL') throw new Error('A "Seq All" disk file holds songs only, no voices.');
  return fromImage(Uint8Array.from(bytes.subarray(0, NARROW)), 'SY77 disk', text(bytes, 0x20, 40) || 'SY77 disk');
}

/* ---------------------------------------------------------------- SY77 SysEx */
const BLOCKS = [1, 2, 4, 1, 2, 1, 2, 4, 2, 4];
function pairOut(o, x) { o.push(x >> 7, x & 0x7F); }
function fmOpOut(o, b) {
  for (let i = 0; i < 18; i++) o.push(b[i]);
  o.push(0);
  const a0 = b[19] & 15, a1 = b[19] >> 4;
  o.push((a1 >> 3) & 1, ((a1 & 7) << 4) | a0);
  for (let i = 20; i < 25; i++) o.push(b[i]);
  o.push(b[25] >> 7, b[25] & 0x7F, b[26], b[27]);
  for (let i = 28; i < 32; i++) o.push(b[i]);
  for (let i = 32; i < 36; i++) pairOut(o, b[i]);
  o.push(b[36], b[37], b[38]);
}
function filterOut(o, b) { for (let i = 0; i < 21; i++) o.push(b[i]); for (let i = 21; i < 25; i++) pairOut(o, b[i]); }
function fmElementOut(o, e) {
  for (let i = 0; i < 6; i++) fmOpOut(o, e.subarray(39 * i));
  for (let i = 234; i < 260; i++) o.push(e[i]);
  filterOut(o, e.subarray(260)); filterOut(o, e.subarray(285));
  for (let i = 310; i < 313; i++) o.push(e[i]);
}
function wmElementOut(o, e) {
  o.push(e[0], e[1] >> 7, e[1] & 0x7F);
  for (let i = 2; i < 26; i++) o.push(i === 25 ? 0 : e[i]);
  filterOut(o, e.subarray(26)); filterOut(o, e.subarray(51));
  for (let i = 76; i < 92; i++) o.push(e[i]);
  for (let i = 92; i < 96; i++) pairOut(o, e[i]);
  for (let i = 96; i < 99; i++) o.push(e[i]);
}
function bulk(sig, head, pay) {
  const body = [...sig].map(c => c.charCodeAt(0)).concat(head, pay);
  let sum = 0;
  for (const x of body) sum += x;
  return [0xF0, 0x43, 0x00, 0x7A, (body.length >> 7) & 0x7F, body.length & 0x7F, ...body, (-sum) & 0x7F, 0xF7];
}
/* one voice (a wide record) as an SY77 voice bulk dump into internal slot k (0-63), or the edit buffer (k < 0) */
export function voiceSysEx(rec, k) {
  const mode = rec[0];
  if (!validMode(mode)) return null;
  const pay = Array.from(rec.subarray(0, 66));
  if (mode === 10) {
    for (let i = 0; i < 61; i++) { const e = rec.subarray(66 + 7 * i); pay.push(e[0], e[1], e[2] >> 7, e[2] & 0x7F, e[3], e[4], e[5], e[6]); }
  } else {
    for (let i = 0; i < BLOCKS[mode]; i++) pay.push(...rec.subarray(66 + 9 * i, 75 + 9 * i));
    let p = 102;
    for (const t of LAYOUT[mode]) { if (t === 'F') { fmElementOut(pay, rec.subarray(p)); p += 313; } else { wmElementOut(pay, rec.subarray(p)); p += 99; } }
  }
  if (pay.some(x => x > 0x7F)) return null;
  const head = new Array(14).fill(0).concat(k < 0 ? [0x7F, 0] : [0, k]);
  return bulk('LM  8101VC', head, pay);
}
export function multiSysEx(rec, m) {
  if (rec.some(x => x > 0x7F)) return null;
  return bulk('LM  8101MU', new Array(15).fill(0).concat([m]), Array.from(rec));
}
export function panSysEx(data, b) { return bulk('LM  8101PN', new Array(15).fill(0).concat([b]), Array.from(data)); }
export function microSysEx(data, sel) { return bulk('LM  8101MT', new Array(15).fill(0).concat([sel]), Array.from(data)); }

class Reader {
  constructor(p) { this.p = p; this.at = 0; this.ok = true; }
  get() { if (this.at >= this.p.length) { this.ok = false; return 0; } return this.p[this.at++]; }
  pair() { const hi = this.get(), lo = this.get(); return ((hi & 1) << 7) | (lo & 0x7F); }
  copy(to, at, n) { for (let i = 0; i < n; i++) to[at + i] = this.get(); }
}
function fmOpIn(r, b, o) {
  r.copy(b, o, 18); r.get();
  const hi = r.get(), lo = r.get();
  b[o + 19] = ((((hi & 1) << 3) | ((lo >> 4) & 7)) << 4) | (lo & 15);
  r.copy(b, o + 20, 5);
  b[o + 25] = r.pair(); b[o + 26] = r.get(); b[o + 27] = r.get();
  r.copy(b, o + 28, 4);
  for (let i = 32; i < 36; i++) b[o + i] = r.pair();
  b[o + 36] = r.get(); b[o + 37] = r.get(); b[o + 38] = r.get();
}
function filterIn(r, b, o) { r.copy(b, o, 21); for (let i = 21; i < 25; i++) b[o + i] = r.pair(); }
function fmElementIn(r, e, o) {
  for (let i = 0; i < 6; i++) fmOpIn(r, e, o + 39 * i);
  r.copy(e, o + 234, 26); filterIn(r, e, o + 260); filterIn(r, e, o + 285); r.copy(e, o + 310, 3);
}
function wmElementIn(r, e, o) {
  e[o] = r.get(); e[o + 1] = r.pair();
  for (let i = 2; i < 26; i++) { const x = r.get(); if (i !== 25) e[o + i] = x; }
  filterIn(r, e, o + 26); filterIn(r, e, o + 51);
  r.copy(e, o + 76, 16);
  for (let i = 92; i < 96; i++) e[o + i] = r.pair();
  r.copy(e, o + 96, 3);
}
/* the messages of a byte stream (F0 .. F7) */
export function messages(data) {
  const out = [];
  for (let i = 0; i < data.length;) {
    if (data[i] !== 0xF0) { i++; continue; }
    let j = i + 1;
    while (j < data.length && data[j] !== 0xF7) j++;
    if (j >= data.length) break;
    out.push(data.subarray(i, j + 1)); i = j + 1;
  }
  return out;
}
const sigOf = m => m.length > 16 ? String.fromCharCode(...m.subarray(6, 16)) : '';
function sumOk(m) { let s = 0; for (let i = 6; i < m.length - 1; i++) s += m[i]; return (s & 0x7F) === 0; }
/* a voice bulk dump: { slot (-1: the edit buffer), rec (wide) } or throws */
export function voiceFromSysEx(m) {
  const bc = (m[4] << 7) | m[5];
  if (6 + bc + 2 !== m.length) throw new Error('the byte count doesn\'t match the message');
  if (!sumOk(m)) throw new Error('checksum error (damaged in transfer)');
  const body = m.subarray(6, 6 + bc);
  const edit = body[24] === 0x7F, slot = edit ? -1 : body[25];
  if (!edit && (body[24] !== 0 || slot > 63)) throw new Error('a memory other than internal I01-I64');
  const r = new Reader(body.subarray(26));
  const mode = body[26];
  const rec = new Uint8Array(REC);
  rec[62] = 3;
  if (mode === 10) {
    r.copy(rec, 0, 66);
    for (let i = 0; i < 61; i++) { const o = 66 + 7 * i; rec[o] = r.get(); rec[o + 1] = r.get(); rec[o + 2] = r.pair(); r.copy(rec, o + 3, 4); }
  } else if (validMode(mode)) {
    r.copy(rec, 0, 66);
    for (let e = 0; e < 4; e++) rec.set([127, 0, 64, 0, 127, 1, 127, 32, 6], 66 + 9 * e);
    for (let i = 0; i < BLOCKS[mode]; i++) r.copy(rec, 66 + 9 * i, 9);
    let p = 102;
    for (const t of LAYOUT[mode]) { if (t === 'F') { fmElementIn(r, rec, p); p += 313; } else { wmElementIn(r, rec, p); p += 99; } }
  } else throw new Error('an unknown voice mode');
  if (!r.ok || r.at !== r.p.length) throw new Error('its length doesn\'t fit its voice mode');
  return { slot, rec };
}
/* every voice, multi, pan memory and micro tuning in a SysEx file (SY77, TG77): a source */
export function readSysEx(data, title = 'SysEx') {
  const W = new Uint8Array(WIDE);      // (a scratch image: slot numbers kept)
  for (let k = 0; k < 64; k++) W.set(emptyRecord(), recordOffset(WIDE, k));
  const voices = new Array(64).fill(null), extra = [], multis = [], problems = [];
  let n = 0;
  for (const m of messages(data)) {
    n++;
    if (m[1] !== 0x43 || m[3] !== 0x7A) continue;
    const sig = sigOf(m);
    try {
      if (sig === 'LM  8101VC') {
        const { slot, rec } = voiceFromSysEx(m);
        const v = { name: voiceName(rec), mode: rec[0], rec, pans: {}, micro: null };
        if (slot >= 0) { voices[slot] = Object.assign(v, { slot }); W.set(rec, recordOffset(WIDE, slot)); }
        else extra.push(v);
      } else if (sig === 'LM  8101MU' && m.length === 32 + MULTI_SZ + 2 && sumOk(m)) {
        const slot = m[31] & 15;
        W.set(m.subarray(32, 32 + MULTI_SZ), multiOffset(slot));
        const mu = multiFrom(W, slot);
        multis.push(Object.assign(mu, { slot }));
      } else if (sig === 'LM  8101PN' && m.length >= 32 + PAN_SZ + 2 && sumOk(m) && m[31] < 32) {
        W.set(m.subarray(32, 32 + PAN_SZ), panOffset(m[31]));
      } else if (sig === 'LM  8101MT' && m.length >= 32 + MICRO_SZ + 2 && sumOk(m) && m[31] < 2) {
        W.set(m.subarray(32, 32 + MICRO_SZ), MICRO[m[31]]);
      }
    } catch (e) { problems.push(`message ${n}: ${e.message}`); }
  }
  // the pan memories and tunings that came along, now that all of it is in
  for (const v of voices.concat(extra)) if (v) { v.pans = panData(W, v.rec); v.micro = microData(W, v.rec); }
  extra.forEach((v, i) => { v.slot = -1; v.label = `Edit buffer ${i + 1}`; });
  return { kind: 'SysEx', title, voices: voices.concat(extra), multis, problems, image: W };
}
function panData(img, rec) { const p = {}; for (const b of panRefs(rec)) if (img.subarray(panOffset(b), panOffset(b) + PAN_SZ).some(x => x)) p[b] = Uint8Array.from(img.subarray(panOffset(b), panOffset(b) + PAN_SZ)); return p; }
function microData(img, rec) { const s = usesMicro(rec); return s >= 0 && img.subarray(MICRO[s], MICRO[s] + MICRO_SZ).some(x => x) ? { sel: s, data: Uint8Array.from(img.subarray(MICRO[s], MICRO[s] + MICRO_SZ)) } : null; }

/* the whole Internal memory as SY77 SysEx: the pan memories and tunings voices use, the voices, the multis */
export function bankSysEx(img) {
  const out = [];
  const pans = new Set(); let micro = new Set();
  for (let k = 0; k < 64; k++) { const rec = img.subarray(recordOffset(WIDE, k), recordOffset(WIDE, k) + REC); if (isEmpty(rec)) continue; panRefs(rec).forEach(b => pans.add(b)); const s = usesMicro(rec); if (s >= 0) micro.add(s); }
  for (const b of [...pans].sort((a, c) => a - c)) out.push(...panSysEx(img.subarray(panOffset(b), panOffset(b) + PAN_SZ), b));
  for (const s of micro) out.push(...microSysEx(img.subarray(MICRO[s], MICRO[s] + MICRO_SZ), s));
  let skipped = 0;
  for (let k = 0; k < 64; k++) { const rec = img.subarray(recordOffset(WIDE, k), recordOffset(WIDE, k) + REC); if (isEmpty(rec)) continue; const m = voiceSysEx(rec, k); if (m) out.push(...m); else skipped++; }
  for (let m = 0; m < 16; m++) { const s = multiSysEx(img.subarray(multiOffset(m), multiOffset(m) + MULTI_SZ), m); if (s) out.push(...s); }
  return { bytes: Uint8Array.from(out), skipped };
}
/* one voice as SY77 SysEx (to the edit buffer, or a slot), with the pan memories and micro tuning it uses */
export function voiceFileSysEx(v, k = -1) {
  const out = [];
  for (const [b, d] of Object.entries(v.pans || {})) out.push(...panSysEx(d, +b));
  if (v.micro) out.push(...microSysEx(v.micro.data, v.micro.sel));
  const m = voiceSysEx(v.rec, k);
  if (!m) return null;
  out.push(...m);
  return Uint8Array.from(out);
}

/* ---------------------------------------------------------------- Evenkeel's own files */
// A voice: "EKFM1VC1", then the wide record, then (count) pan memories as [number, 27 bytes], then a micro tuning as
// [table (0xFF none), 266 bytes]. A bank: an Evenkeel FM1 backup ("EKFM1BAK", fm1link.js) or the Internal memory alone.
export function voiceFile(v) {
  const pans = Object.entries(v.pans || {});
  const out = new Uint8Array(8 + REC + 1 + pans.length * (1 + PAN_SZ) + 1 + MICRO_SZ);
  out.set([...'EKFM1VC1'].map(c => c.charCodeAt(0)));
  out.set(v.rec, 8);
  let o = 8 + REC;
  out[o++] = pans.length;
  for (const [b, d] of pans) { out[o++] = +b; out.set(d, o); o += PAN_SZ; }
  out[o++] = v.micro ? v.micro.sel : 0xFF;
  if (v.micro) out.set(v.micro.data, o);
  return out;
}
export function readVoiceFile(b) {
  if (b.length < 8 + REC + 2 || String.fromCharCode(...b.subarray(0, 8)) !== 'EKFM1VC1') return null;
  const rec = Uint8Array.from(b.subarray(8, 8 + REC));
  let o = 8 + REC;
  const pans = {}, np = b[o++];
  for (let i = 0; i < np; i++) { pans[b[o]] = Uint8Array.from(b.subarray(o + 1, o + 1 + PAN_SZ)); o += 1 + PAN_SZ; }
  const sel = b[o++];
  const micro = sel < 2 ? { sel, data: Uint8Array.from(b.subarray(o, o + MICRO_SZ)) } : null;
  return { name: voiceName(rec), mode: rec[0], rec, pans, micro };
}

/* a bank: "EKFM1BNK", then the Internal memory as the FM-1 keeps it (its voices, multis, pan memories, tunings) */
export function bankFile(img) { const out = new Uint8Array(8 + WIDE); out.set([...'EKFM1BNK'].map(c => c.charCodeAt(0))); out.set(img.subarray(0, WIDE), 8); return out; }

/* ---------------------------------------------------------------- any file: what it is */
export function readAny(bytes, name, readBackupFile) {
  if (bytes.length >= 8) {
    const magic = String.fromCharCode(...bytes.subarray(0, 8));
    if (magic === 'EKFM1VC1') { const v = readVoiceFile(bytes); return { kind: 'Evenkeel voice', title: name, voices: [Object.assign(v, { slot: -1 })], multis: [] }; }
    if (magic === 'EKFM1BNK' && bytes.length >= 8 + WIDE) return fromImage(Uint8Array.from(bytes.subarray(8, 8 + WIDE)), 'Evenkeel bank', name);
    if (magic === 'EKFM1BAK') { const p = readBackupFile(bytes); return fromImage(p.internal, 'Evenkeel backup', name); }
  }
  if (bytes.length >= 3 && String.fromCharCode(...bytes.subarray(0, 3)) === 'SY1') return readDisk(bytes);
  if (bytes[0] === 0xF0) {
    const s = readSysEx(bytes, name);
    if (s.voices.some(v => v) || s.multis.length) return s;
    return readDx7(bytes, name) || readTx(bytes, name);
  }
  if (bytes.length === 4096) return readDx7(bytes, name);
  if (bytes.length === WIDE) return fromImage(Uint8Array.from(bytes), 'Internal memory', name);
  return null;
}

/* ---------------------------------------------------------------- DX7, DX7II, TX802: six-operator FM voices */
// A DX7 voice becomes an FM element of one voice (mode 3, "1 AFM poly"). Its algorithm is wired operator by operator in
// the SY77's own terms (input sources, registers, the accumulator: engine/evkp.c renderFm), so every DX7 algorithm
// plays as its chart draws it, and the element takes the SY77 algorithm of the same shape where there is one. The EG
// rates and levels go through the X-Factory DX7-to-SY77 table (desktop Evenkeel's FmEngine.cpp), output levels through
// its output-level table; the rest is the DX7's own arithmetic (msfa / Dexed) matched to the FM-1's engine.
// The DX7's algorithms: modulation edges "from>to", carriers, and its feedback (the operator that takes it, from whom)
const DX7_ALGS = [
  ['6>5 5>4 4>3 2>1', '1 3', 6, 6], ['6>5 5>4 4>3 2>1', '1 3', 2, 2], ['6>5 5>4 3>2 2>1', '1 4', 6, 6], ['6>5 5>4 3>2 2>1', '1 4', 6, 4],
  ['6>5 4>3 2>1', '1 3 5', 6, 6], ['6>5 4>3 2>1', '1 3 5', 6, 5], ['6>5 5>3 4>3 2>1', '1 3', 6, 6], ['6>5 5>3 4>3 2>1', '1 3', 4, 4],
  ['6>5 5>3 4>3 2>1', '1 3', 2, 2], ['3>2 2>1 6>4 5>4', '1 4', 3, 3], ['3>2 2>1 6>4 5>4', '1 4', 6, 6], ['2>1 6>3 5>3 4>3', '1 3', 2, 2],
  ['2>1 6>3 5>3 4>3', '1 3', 6, 6], ['6>4 5>4 4>3 2>1', '1 3', 6, 6], ['6>4 5>4 4>3 2>1', '1 3', 2, 2], ['6>5 4>3 5>1 3>1 2>1', '1', 6, 6],
  ['6>5 4>3 5>1 3>1 2>1', '1', 2, 2], ['6>5 5>4 4>1 3>1 2>1', '1', 3, 3], ['3>2 2>1 6>4 6>5', '1 4 5', 6, 6], ['3>1 3>2 6>4 5>4', '1 2 4', 3, 3],
  ['3>1 3>2 6>4 6>5', '1 2 4 5', 3, 3], ['2>1 6>3 6>4 6>5', '1 3 4 5', 6, 6], ['3>2 6>4 6>5', '1 2 4 5', 6, 6], ['6>3 6>4 6>5', '1 2 3 4 5', 6, 6],
  ['6>4 6>5', '1 2 3 4 5', 6, 6], ['3>2 5>4 6>4', '1 2 4', 6, 6], ['3>2 5>4 6>4', '1 2 4', 3, 3], ['5>4 4>3 2>1', '1 3 6', 5, 5],
  ['4>3 6>5', '1 2 3 5', 6, 6], ['5>4 4>3', '1 2 3 6', 5, 5], ['6>5', '1 2 3 4 5', 6, 6], ['', '1 2 3 4 5 6', 6, 6]];
const edgesOf = s => s ? s.split(' ').map(e => e.split('>').map(Number)) : [];
/* the wiring of a DX7 algorithm (0-31): per operator OP6..OP1 [src0, src1, dst, oac0, oac1, shift0, shift1] (input
   sources: 1 the operator before, 3-5 registers this sample, 6-8 last sample's, 9 the sum; the sum = oac0 * out +
   oac1 * sum), the feedback at level fb */
export function dx7Wiring(alg, fb) { return wiringFor(DX7_ALGS[alg], fb); }
function wiringFor([es, cs, fbOp, fbFrom], fb) {
  const alg = es;
  const E = edgesOf(es), C = cs.split(' ').map(Number);
  const mods = k => E.filter(([, t]) => t === k).map(([f]) => f).sort((a, b) => b - a);
  const accOp = [1, 2, 3, 4, 5, 6].find(k => mods(k).length > 2) || 0;   /* (three modulators: summed first) */
  const reg = {};
  let nreg = 0;
  for (let j = 6; j >= 1; j--) {
    const readers = E.filter(([f]) => f === j).map(([, t]) => t).filter(t => t !== accOp);
    if (readers.some(t => t !== j - 1) || fbFrom === j) reg[j] = ++nreg;
  }
  if (nreg > 3) throw new Error(`algorithm ${alg}: more than three registers`);
  const w = [];
  let summing = false, out = false;
  for (let k = 6; k >= 1; k--) {
    const ins = [];
    if (k === accOp) ins.push([9, 7]);
    else for (const m of mods(k)) ins.push([m === k + 1 ? 1 : 2 + reg[m], 7]);
    if (k === fbOp) ins.push([5 + reg[fbFrom], fb & 7]);
    if (ins.length > 2) throw new Error(`algorithm ${alg}: operator ${k} has more than two inputs`);
    while (ins.length < 2) ins.push([0, 0]);
    let o0 = 0, o1 = 1;                                   /* the sum kept */
    if (accOp && k > accOp && mods(accOp).includes(k)) { o0 = 1; o1 = summing ? 1 : 0; summing = true; }
    else if (C.includes(k)) { o0 = 1; o1 = out ? 1 : 0; out = true; }
    else if (k === accOp) { o0 = 0; o1 = 0; }            /* (the modulators' sum used: cleared for the carriers) */
    w.push([ins[0][0], ins[1][0], reg[k] || 0, o0, o1, ins[0][1], ins[1][1]]);
  }
  return w;
}
/* what a wiring plays: the modulation edges "from>to" (same sample), the feedback edges, the carriers */
export function analyseWiring(w) {
  const edges = new Set(), fbs = new Set(), lastWriter = [0, 0, 0, 0], reg = [0, 0, 0, 0];
  let acc = new Set();
  for (let i = 0; i < 6; i++) if (w[i][2]) lastWriter[w[i][2]] = 6 - i;
  for (let i = 0; i < 6; i++) {
    const op = 6 - i;
    [[w[i][0], w[i].length > 5 ? w[i][5] : 7], [w[i][1], w[i].length > 6 ? w[i][6] : 7]].forEach(([c, lv]) => {
      if (!c || (w[i].length > 5 && !lv)) return;
      if (c === 1 && op < 6) edges.add(`${op + 1}>${op}`);
      else if (c >= 3 && c <= 5 && reg[c - 2]) edges.add(`${reg[c - 2]}>${op}`);
      else if (c >= 6 && c <= 8 && lastWriter[c - 5]) fbs.add(`${lastWriter[c - 5]}>${op}`);
      else if (c === 9) for (const a of acc) edges.add(`${a}>${op}`);
    });
    if (w[i][2]) reg[w[i][2]] = op;
    if (w[i][3] <= 1) { const n = new Set(w[i][4] ? acc : []); if (w[i][3]) n.add(op); acc = n; }
  }
  return { edges: [...edges].sort().join(' '), fb: [...fbs].sort().join(' '), carriers: [...acc].sort().join(' ') };
}
const SY77_ALGS = {
  1: [[0, 8, 0, 1, 0], [1, 7, 0, 0, 1], [1, 6, 1, 0, 1], [1, 0, 2, 0, 1], [1, 0, 3, 0, 1], [1, 0, 0, 1, 0]],
  2: [[0, 0, 1, 1, 0], [0, 0, 2, 0, 1], [1, 9, 3, 1, 0], [1, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 2, 0, 1, 0]],
  3: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 1, 0]],
  4: [[6, 7, 1, 1, 0], [7, 0, 2, 0, 1], [1, 7, 3, 0, 1], [1, 8, 0, 0, 1], [1, 9, 0, 0, 1], [1, 0, 0, 1, 0]],
  5: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 0, 1, 0]],
  6: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [9, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 1, 0]],
  7: [[0, 8, 3, 0, 1], [1, 0, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 0, 0, 1], [1, 0, 0, 1, 0]],
  8: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 9, 0, 0, 1], [1, 0, 0, 1, 0]],
  9: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [9, 0, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 0, 0, 1], [1, 0, 0, 1, 0]],
  10: [[6, 7, 1, 0, 1], [1, 6, 0, 1, 0], [8, 6, 3, 0, 1], [1, 6, 0, 0, 1], [1, 7, 2, 0, 1], [1, 9, 0, 1, 0]],
  11: [[6, 0, 1, 1, 0], [0, 0, 2, 1, 1], [0, 0, 3, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 9, 0, 1, 0]],
  12: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 0, 0, 1], [1, 0, 2, 0, 1], [0, 0, 0, 0, 1], [1, 4, 0, 1, 0]],
  13: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 2, 0, 1], [0, 0, 0, 0, 1], [1, 4, 0, 1, 0]],
  14: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [9, 0, 0, 0, 1], [1, 0, 0, 1, 0]],
  15: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [9, 0, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 0, 1, 0]],
  16: [[6, 10, 1, 1, 0], [0, 0, 2, 0, 1], [1, 0, 0, 1, 1], [0, 0, 3, 0, 1], [1, 0, 0, 0, 1], [1, 9, 0, 1, 0]],
  17: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 2, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 4, 0, 1, 0]],
  18: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 9, 0, 1, 0]],
  19: [[0, 6, 1, 0, 1], [7, 0, 2, 1, 0], [6, 8, 0, 1, 1], [8, 0, 3, 0, 1], [1, 3, 0, 0, 1], [1, 9, 0, 1, 0]],
  20: [[6, 7, 1, 1, 0], [6, 7, 2, 1, 1], [7, 6, 0, 1, 1], [7, 6, 0, 1, 1], [8, 7, 3, 0, 1], [1, 9, 0, 1, 0]],
  21: [[6, 10, 1, 1, 0], [1, 0, 2, 0, 1], [1, 8, 0, 0, 1], [1, 6, 3, 0, 1], [1, 0, 0, 1, 0], [10, 6, 0, 1, 1]],
  22: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 1, 0], [0, 0, 0, 1, 1]],
  23: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 0, 0, 1], [1, 0, 0, 1, 0], [0, 0, 0, 1, 1]],
  24: [[0, 6, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 0, 1, 0], [0, 0, 0, 1, 1]],
  25: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [9, 0, 0, 0, 1], [1, 0, 0, 1, 0], [0, 0, 0, 1, 1]],
  26: [[0, 8, 3, 0, 1], [1, 0, 1, 0, 1], [0, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 3, 0, 1, 0], [0, 0, 0, 1, 1]],
  27: [[6, 0, 1, 1, 0], [0, 0, 0, 1, 1], [8, 0, 3, 0, 1], [1, 7, 2, 0, 1], [1, 9, 0, 1, 0], [2, 6, 0, 1, 1]],
  28: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [9, 0, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 0, 1, 0], [0, 0, 0, 1, 1]],
  29: [[0, 8, 3, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1], [9, 0, 0, 1, 0], [0, 0, 0, 1, 1]],
  30: [[0, 0, 1, 1, 0], [1, 0, 2, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 1, 0], [0, 8, 3, 0, 1], [1, 0, 0, 1, 1]],
  31: [[0, 0, 1, 1, 0], [0, 0, 2, 0, 1], [1, 9, 0, 0, 1], [1, 0, 0, 1, 0], [8, 0, 3, 0, 1], [1, 0, 0, 1, 1]],
  32: [[0, 0, 1, 1, 0], [0, 0, 2, 0, 1], [1, 0, 0, 0, 1], [1, 9, 0, 1, 0], [8, 0, 3, 0, 1], [1, 0, 0, 1, 1]],
  33: [[0, 0, 1, 1, 0], [2, 0, 0, 1, 1], [2, 7, 2, 0, 1], [1, 9, 0, 1, 0], [8, 2, 3, 0, 1], [1, 2, 0, 1, 1]],
  34: [[0, 0, 1, 1, 0], [1, 0, 2, 0, 1], [1, 0, 0, 1, 0], [0, 0, 3, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 1, 1]],
  35: [[0, 0, 0, 1, 0], [7, 0, 3, 0, 1], [1, 9, 0, 1, 0], [10, 0, 2, 0, 1], [1, 6, 0, 0, 1], [1, 2, 1, 1, 1]],
  36: [[0, 0, 2, 1, 0], [0, 0, 3, 0, 1], [1, 9, 0, 1, 0], [6, 0, 1, 0, 1], [0, 0, 0, 0, 1], [1, 3, 0, 1, 1]],
  37: [[0, 8, 3, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 0, 1], [1, 0, 0, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1]],
  38: [[10, 0, 1, 1, 0], [0, 0, 2, 0, 1], [1, 9, 3, 0, 1], [1, 0, 0, 1, 0], [0, 0, 0, 1, 1], [6, 0, 0, 1, 1]],
  39: [[0, 0, 1, 1, 0], [0, 0, 2, 0, 1], [1, 0, 3, 0, 1], [1, 9, 0, 1, 0], [0, 0, 0, 1, 1], [0, 0, 0, 1, 1]],
  40: [[0, 0, 2, 1, 0], [1, 0, 3, 0, 1], [1, 0, 0, 1, 0], [0, 6, 1, 0, 1], [1, 0, 0, 1, 1], [3, 10, 0, 1, 1]],
  41: [[0, 0, 2, 1, 0], [8, 0, 3, 0, 1], [1, 9, 0, 1, 0], [0, 6, 1, 0, 1], [1, 0, 0, 1, 1], [3, 0, 0, 1, 1]],
  42: [[6, 0, 1, 0, 1], [1, 0, 0, 1, 0], [7, 0, 2, 0, 1], [1, 0, 0, 1, 1], [8, 0, 3, 0, 1], [1, 0, 0, 1, 1]],
  43: [[6, 7, 1, 1, 0], [1, 7, 2, 0, 1], [1, 3, 0, 1, 0], [4, 3, 0, 1, 1], [4, 3, 0, 1, 1], [4, 3, 0, 1, 1]],
  44: [[0, 6, 1, 0, 1], [1, 7, 0, 1, 0], [3, 8, 2, 1, 1], [3, 7, 3, 1, 1], [3, 8, 0, 1, 1], [3, 7, 0, 1, 1]],
  45: [[0, 0, 1, 1, 0], [0, 0, 2, 1, 1], [2, 0, 3, 1, 1], [2, 0, 0, 1, 1], [2, 0, 0, 1, 1], [2, 0, 0, 1, 1]],
};
/* the SY77 algorithm of the same shape (its edges and carriers, feedback aside), else one with as many carriers */
const SY77_SHAPES = {};
for (const [n, w] of Object.entries(SY77_ALGS)) { const a = analyseWiring(w); const key = `${a.edges}|${a.carriers}`; if (!SY77_SHAPES[key]) SY77_SHAPES[key] = +n; }
export function dx7Shape(alg) { const [es, cs] = DX7_ALGS[alg]; return { edges: edgesOf(es).map(e => e.join('>')).sort().join(' '), carriers: cs.split(' ').sort().join(' '), fb: `${DX7_ALGS[alg][3]}>${DX7_ALGS[alg][2]}` }; }
export function sy77AlgFor(alg) {
  const s = dx7Shape(alg), n = SY77_SHAPES[`${s.edges}|${s.carriers}`];
  return n || [0, 1, 21, 37, 43, 44, 45][s.carriers.split(' ').length] || 1;
}

const X_EG = [0,1,1,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,12,12,13,14,15,15,16,17,18,18,19,20,21,22,23,24,25,26,27,
  28,29,30,31,32,33,34,35,36,37,38,39,40,40,41,42,42,43,43,43,44,45,45,46,47,47,48,48,49,49,50,50,51,52,52,53,53,54,54,55,
  55,56,56,56,57,57,58,58,59,59,60,60,61,61,61,62,62,62,63,63];
const X_OUT = [0,5,9,13,17,20,23,25,27,29,31,33,35,37,39,41,42,43,45,46];
const dxOut = l => (l < 20 ? X_OUT[l] : l + 28);
const eg = v => X_EG[Math.max(0, Math.min(99, v))];
/* the DX7's level scaling (msfa ScaleCurve), in output-level steps */
const EXP_SCALE = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 14, 16, 19, 23, 27, 33, 39, 47, 56, 66, 80, 94, 110, 126, 142, 158, 174, 190, 206, 222, 238, 250];
function scaleCurve(group, depth, curve) {
  let s = curve === 0 || curve === 3 ? (group * depth * 329) >> 12 : (EXP_SCALE[Math.min(group, EXP_SCALE.length - 1)] * depth * 329) >> 15;
  return curve < 2 ? -s : s;
}
const PITCHENV = [-128, -116, -104, -95, -85, -76, -68, -61, -56, -52, -49, -46, -43, -41, -39, -37, -35, -33, -32, -31, -30, -29, -28, -27, -26, -25, -24, -23,
  -22, -21, -20, -19, -18, -17, -16, -15, -14, -13, -12, -11, -10, -9, -8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
  17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 38, 40, 43, 46, 49, 53, 58, 65, 73, 82, 92, 103, 115, 127];
/* the FM-1's LFO speeds and delays (engine/evkp.c lfoHz, lfoDelaySeconds), to find the DX7's nearest */
const MAIN_LFO = [[0, 1 / 32.5], [1, 1 / 16.5], [2, 1 / 6.5], [3, 1 / 4.65], [4, 1 / 3.25], [5, 1 / 2.7], [6, 1 / 2.15], [7, 1 / 1.8], [8, 1 / 1.6], [9, 1 / 1.4],
  [10, 1 / 1.3], [11, 1 / 1.15], [12, 0.93], [13, 1], [25, 2], [37, 3], [51, 4], [63, 5], [66, 6], [70, 8], [75, 10], [78, 12], [84, 15], [92, 20], [96, 22], [97, 23], [98, 23.7], [99, 24.4]];
const LFO_DELAY = [[0, 0.02], [20, 0.1025], [40, 0.3025], [60, 0.7275], [80, 2.1475], [99, 4.7875]];
function interpLog(t, s) {
  if (s <= t[0][0]) return t[0][1];
  for (let i = 0; i + 1 < t.length; i++) if (s <= t[i + 1][0]) { const f = (s - t[i][0]) / (t[i + 1][0] - t[i][0]); return 2 ** (Math.log2(t[i][1]) + f * (Math.log2(t[i + 1][1]) - Math.log2(t[i][1]))); }
  return t[t.length - 1][1];
}
const nearest = (f, target) => { let best = 0, bd = Infinity; for (let s = 0; s <= 99; s++) { const d = Math.abs(Math.log2(f(s) / target)); if (d < bd) { bd = d; best = s; } } return best; };
const lfoHz = s => 1.035 * interpLog(MAIN_LFO, s);
const lfoDelay = d => (d <= 0 ? 0 : interpLog(LFO_DELAY, d) / 1.4);
function dxLfoHz(speed) { let sr = speed === 0 ? 1 : (165 * speed) >> 6; sr *= sr < 160 ? 11 : 11 + ((sr - 160) >> 4); return sr * 25190424 / 2 ** 32; }
function dxLfoDelay(delay) { const a = 99 - delay; if (a === 99) return 0; return 170.5 / ((16 + (a & 15)) << (1 + (a >> 4))); }

const COMMON_40 = [2, 0, 1, 64, 12, 64, 1, 0, 13, 64, 12, 0, 10, 0, 2, 0, 14, 0, 2, 0, 1, 0, 3, 127, 0, 0];   /* bend 2, the wheel on vibrato, volume 127 */
/* a DX7 voice (the 155 parameters of a single-voice dump, VCED order) as a wide record */
export function dx7Record(p) {
  const rec = new Uint8Array(REC);
  rec[0] = 3;                                                   /* 1 AFM poly */
  putText(rec, 1, 10, p.name);
  rec.set(COMMON_40, 40);
  for (let e = 0; e < 4; e++) rec.set([127, 0, 64, 0, 127, 1, 127, 32, 6], 66 + 9 * e);
  rec[66 + 2] = Math.max(0, Math.min(127, 64 + (p[144] - 24)));    /* transpose: the element's note shift */
  const el = 102, c = el + 234;
  const wiring = dx7Wiring(p[134] & 31, p[135] & 7);
  const carriers = DX7_ALGS[p[134] & 31][1].split(' ').length;
  for (let i = 0; i < 6; i++) {                                  /* i: OP6 first, as both keep them */
    const d = p.subarray(21 * i, 21 * i + 21), b = el + 39 * i, op = 6 - i, w = wiring[i];
    for (let r = 0; r < 4; r++) { rec[b + r] = eg(d[r]); rec[b + 6 + r] = eg(d[4 + r]); }
    /* the DX7 holds at L3 and releases at R4 to L4, starting from L4: the SY77's R4 (instant) holds L3 as L4 */
    rec[b + 3] = 63; rec[b + 9] = eg(d[6]);
    rec[b + 4] = eg(d[3]); rec[b + 5] = 63; rec[b + 10] = eg(d[7]); rec[b + 11] = eg(d[7]);
    rec[b + 12] = 3; rec[b + 13] = 63; rec[b + 14] = eg(d[7]);
    rec[b + 15] = Math.min(7, d[13]);                             /* rate scaling */
    rec[b + 16] = [0, 3, 4, 7][d[14] & 3];                        /* amplitude modulation sensitivity */
    rec[b + 17] = Math.min(7, d[15]);                             /* velocity */
    rec[b + 19] = w[0] | (w[1] << 4);
    rec[b + 20] = w[2] | (w[3] << 2) | (w[4] << 4);
    rec[b + 21] = w[5] | (w[6] << 3);
    const carrier = DX7_ALGS[p[134] & 31][1].split(' ').map(Number).includes(op);
    rec[b + 22] = carrier ? (carriers <= 1 ? 0 : carriers === 2 ? 1 : carriers) : 0;
    rec[b + 23] = 0;                                              /* sine */
    rec[b + 24] = ((p[143] & 7) << 2) | (1 << 1) | (d[17] & 1);   /* pitch modulation sensitivity, the pitch EG on, fixed */
    rec[b + 25] = p[136] ? 0x80 : 0;                              /* key sync, phase 0 */
    rec[b + 26] = d[20] >= 7 ? Math.min(15, d[20] - 7) : 16 | Math.min(15, 7 - d[20]);   /* detune (sign and size) */
    rec[b + 27] = dxOut(d[16]);
    /* level scaling: the break point and the far ends of both curves, 48 semitones out */
    const bpNote = d[8] + 21;
    rec[b + 28] = Math.max(0, bpNote - 48); rec[b + 29] = bpNote; rec[b + 30] = bpNote; rec[b + 31] = Math.min(127, bpNote + 48);
    const os = [scaleCurve(16, d[9], d[11] & 3), 0, 0, scaleCurve(16, d[10], d[12] & 3)];
    for (let j = 0; j < 4; j++) rec[b + 32 + j] = 128 + Math.max(-127, Math.min(127, os[j]));
    rec[b + 36] = 0;
    if (d[17] & 1) { rec[b + 37] = (d[18] & 3) + 1; rec[b + 38] = d[19]; }
    else { rec[b + 37] = d[18] & 31; rec[b + 38] = d[19]; }
  }
  /* the element's common block: algorithm, pitch EG, LFO */
  rec[c] = sy77AlgFor(p[134] & 31) - 1;
  const oct = [0, 1, 2, 3].map(j => PITCHENV[Math.min(99, p[130 + j])] / 32);
  const span = Math.max(...oct.map(Math.abs));
  const range = span <= 0.25 ? 3 : span <= 0.5 ? 2 : span <= 1 ? 1 : 0, full = [4, 1, 0.5, 0.25][range];
  const pl = x => 64 + Math.max(-64, Math.min(63, Math.round(x / full * 63)));
  for (let j = 0; j < 3; j++) rec[c + 1 + j] = eg(p[126 + j]);
  rec[c + 4] = eg(p[129]);
  rec[c + 5] = pl(oct[3]); rec[c + 6] = pl(oct[0]); rec[c + 7] = pl(oct[1]); rec[c + 8] = pl(oct[2]); rec[c + 9] = pl(oct[3]);
  rec[c + 10] = range; rec[c + 11] = 0; rec[c + 12] = 0;
  rec[c + 13] = nearest(lfoHz, dxLfoHz(p[137]));
  rec[c + 14] = p[138] ? nearest(d => lfoDelay(d) || 1e-3, Math.max(1e-3, dxLfoDelay(p[138]))) : 0;
  rec[c + 15] = Math.round(p[139] / 99 * 127); rec[c + 16] = Math.round(p[140] / 99 * 127); rec[c + 17] = 0;
  rec[c + 18] = Math.min(5, p[142]); rec[c + 19] = 0;
  /* the filters through (thru, open), their EG levels at rest */
  for (const f of [el + 260, el + 285]) {
    rec[f] = 0; rec[f + 1] = 127; rec[f + 2] = 0;
    for (let j = 9; j < 16; j++) rec[f + j] = 64;
    for (let j = 21; j < 25; j++) rec[f + j] = 128;
  }
  return rec;
}
/* a 128-byte packed voice (a 32-voice bulk dump's) as the 155 parameters */
export function dx7Unpack(v) {
  const p = new Uint8Array(156);
  for (let i = 0; i < 6; i++) {
    const s = v.subarray(17 * i), d = p.subarray(21 * i);
    for (let j = 0; j < 11; j++) d[j] = s[j];
    d[11] = s[11] & 3; d[12] = (s[11] >> 2) & 3;
    d[13] = s[12] & 7; d[20] = (s[12] >> 3) & 15;
    d[14] = s[13] & 3; d[15] = (s[13] >> 2) & 7;
    d[16] = s[14];
    d[17] = s[15] & 1; d[18] = (s[15] >> 1) & 31;
    d[19] = s[16];
  }
  for (let j = 0; j < 8; j++) p[126 + j] = v[102 + j];
  p[134] = v[110] & 31; p[135] = v[111] & 7; p[136] = (v[111] >> 3) & 1;
  for (let j = 0; j < 4; j++) p[137 + j] = v[112 + j];
  p[141] = v[116] & 1; p[142] = (v[116] >> 1) & 7; p[143] = (v[116] >> 4) & 7;
  p[144] = v[117];
  for (let j = 0; j < 10; j++) p[145 + j] = v[118 + j];
  return p;
}
const dxName = p => String.fromCharCode(...p.subarray(145, 155)).replace(/[^\x20-\x7e]/g, ' ').replace(/\s+$/, '');
function dx7Voice(p, label) {
  const params = Object.assign(p, { name: dxName(p) });
  for (let i = 0; i < 155; i++) if (params[i] > 127) params[i] &= 127;
  const rec = dx7Record(params);
  return { name: voiceName(rec), mode: 3, rec, pans: {}, micro: null, from: label };
}
/* DX7 / DX7II / TX802 files: 32-voice bulk dumps (F0 43 0n 09 20 00, 4096 bytes), single voices (F0 43 0n 00 01 1B),
   a bare 4096-byte bank; the DX7II's and TX802's supplements (AMEM) are passed over */
export function readDx7(data, title = 'DX7') {
  const voices = [], problems = [];
  const bank = (b, n) => { for (let k = 0; k < 32; k++) voices.push(dx7Voice(dx7Unpack(b.subarray(128 * k, 128 * k + 128)), `${n} ${k + 1}`)); };
  if (data.length === 4096 && data[0] !== 0xF0) bank(data, 'Bank');
  let nb = 0;
  for (const m of messages(data)) {
    if (m[1] !== 0x43) continue;
    if (m[3] === 0x09 && m.length >= 4104) {
      let s = 0; for (let i = 6; i < 6 + 4096; i++) s += m[i];
      if (((s + m[6 + 4096]) & 0x7F) !== 0) problems.push(`bank ${nb + 1}: checksum error`);
      bank(m.subarray(6, 6 + 4096), `Bank ${++nb}`);
    } else if (m[3] === 0x00 && m.length >= 163 && m[4] === 0x01 && m[5] === 0x1B) {
      voices.push(dx7Voice(Uint8Array.from(m.subarray(6, 6 + 155)), 'Voice'));
    }
  }
  if (!voices.length) return null;
  voices.forEach(v => { v.slot = -1; });
  return { kind: 'DX7', title, voices, multis: [], problems };
}

/* ---------------------------------------------------------------- back to a DX7 (as much as a DX7 holds) */
// The voice's first FM element, if its wiring is one of the DX7's 32 algorithms: its operators, pitch EG and LFO, in
// the DX7's ranges. A second element, sample elements, filters, effects and the SY77's extra operator waves, input
// levels and EG segments are left behind. Null (with why) when the element can't be a DX7 voice.
const invEg = sy => { let best = 0; for (let d = 0; d <= 99; d++) if (Math.abs(X_EG[d] - sy) < Math.abs(X_EG[best] - sy)) best = d; return best; };
const invOut = tl => { let best = 0; for (let d = 0; d <= 99; d++) if (Math.abs(dxOut(d) - tl) < Math.abs(dxOut(best) - tl)) best = d; return best; };
const smv = (v, bits) => { const mag = v & ((1 << bits) - 1); return (v >> bits) & 1 ? -mag : mag; };
export function dx7FromRecord(rec) {
  const lay = elements(rec[0]);
  const e = lay.indexOf('F');
  if (e < 0) return { why: 'no FM element' };
  let at = 102; for (let i = 0; i < e; i++) at += lay[i] === 'F' ? 313 : 99;
  const el = rec.subarray(at, at + 313), c = el.subarray(234);
  const w = [];
  for (let i = 0; i < 6; i++) { const b = el.subarray(39 * i); w.push([b[19] & 15, b[19] >> 4, b[20] & 3, (b[20] >> 2) & 3, (b[20] >> 4) & 1, b[21] & 7, (b[21] >> 3) & 7]); }
  const got = analyseWiring(w);
  let alg = -1;
  for (let a = 0; a < 32 && alg < 0; a++) {
    const s = dx7Shape(a);
    if (s.edges === got.edges && s.carriers === got.carriers && (!got.fb || got.fb === s.fb)) alg = a;
  }
  if (alg < 0) return { why: 'its algorithm has no DX7 counterpart' };
  const p = new Uint8Array(156);
  const fbOp = DX7_ALGS[alg][2];
  let fb = 0;
  for (let i = 0; i < 6; i++) {
    const b = el.subarray(39 * i), d = p.subarray(21 * i);
    d[0] = invEg(b[0]); d[1] = invEg(b[1]); d[2] = invEg(b[2]); d[3] = invEg(b[4]);
    d[4] = invEg(b[6]); d[5] = invEg(b[7]); d[6] = invEg(b[8]); d[7] = invEg(b[10]);
    const bpN = b[29], osL = b[32] - 128, osR = b[35] - 128;
    d[8] = Math.max(0, Math.min(99, bpN - 21));
    d[9] = Math.min(99, Math.round(Math.abs(osL) * 4096 / (16 * 329))); d[11] = osL > 0 ? 3 : 0;
    d[10] = Math.min(99, Math.round(Math.abs(osR) * 4096 / (16 * 329))); d[12] = osR > 0 ? 3 : 0;
    d[13] = Math.max(0, Math.min(7, smv(b[15], 3)));
    d[14] = [0, 1, 1, 1, 2, 2, 3, 3][b[16] & 7];
    d[15] = Math.min(7, Math.abs(smv(b[17], 3)));
    d[16] = invOut(b[27]);
    d[17] = b[24] & 1;
    d[18] = d[17] ? Math.max(0, Math.min(3, b[37] - 1)) : Math.min(31, b[37]);
    d[19] = Math.min(99, b[38]);
    d[20] = Math.max(0, Math.min(14, 7 + smv(b[26], 4)));
    if (6 - i === fbOp) for (const [code, lv] of [[w[i][0], w[i][5]], [w[i][1], w[i][6]]]) if (code >= 6 && code <= 8) fb = lv;
  }
  const range = c[10] & 3, full = [4, 1, 0.5, 0.25][range];
  const toDx = v => { const oct = (v - 64) / 63 * full; let best = 50; for (let l = 0; l < 100; l++) if (Math.abs(PITCHENV[l] / 32 - oct) < Math.abs(PITCHENV[best] / 32 - oct)) best = l; return best; };
  p[126] = invEg(c[1]); p[127] = invEg(c[2]); p[128] = invEg(c[3]); p[129] = invEg(c[4]);
  p[130] = toDx(c[6]); p[131] = toDx(c[7]); p[132] = toDx(c[8]); p[133] = toDx(c[9]);
  p[134] = alg; p[135] = fb; p[136] = el[25] >> 7;
  p[137] = nearest(dxLfoHz, lfoHz(c[13]));
  p[138] = c[14] ? nearest(d => dxLfoDelay(d) || 1e-3, Math.max(1e-3, lfoDelay(c[14]))) : 0;
  p[139] = Math.round(Math.min(127, c[15]) / 127 * 99); p[140] = Math.round(Math.min(127, c[16]) / 127 * 99);
  p[141] = 1; p[142] = Math.min(5, c[18]); p[143] = (el[24] >> 2) & 7;
  p[144] = Math.max(0, Math.min(48, 24 + rec[66 + 9 * e + 2] - 64));
  for (let j = 0; j < 10; j++) p[145 + j] = rec[1 + j] >= 32 && rec[1 + j] <= 126 ? rec[1 + j] : 32;
  return { params: p, alg, dropped: [lay.length > 1 && 'its other elements', 'filters and effects'].filter(Boolean) };
}
export function dx7Pack(p) {
  const v = new Uint8Array(128);
  for (let i = 0; i < 6; i++) {
    const d = p.subarray(21 * i), s = v.subarray(17 * i);
    for (let j = 0; j < 11; j++) s[j] = d[j];
    s[11] = (d[11] & 3) | ((d[12] & 3) << 2); s[12] = (d[13] & 7) | ((d[20] & 15) << 3);
    s[13] = (d[14] & 3) | ((d[15] & 7) << 2); s[14] = d[16]; s[15] = (d[17] & 1) | ((d[18] & 31) << 1); s[16] = d[19];
  }
  for (let j = 0; j < 8; j++) v[102 + j] = p[126 + j];
  v[110] = p[134] & 31; v[111] = (p[135] & 7) | ((p[136] & 1) << 3);
  for (let j = 0; j < 4; j++) v[112 + j] = p[137 + j];
  v[116] = (p[141] & 1) | ((p[142] & 7) << 1) | ((p[143] & 7) << 4);
  v[117] = p[144];
  for (let j = 0; j < 10; j++) v[118 + j] = p[145 + j];
  return v;
}
const dxSum = a => { let s = 0; for (const x of a) s += x; return (-s) & 0x7F; };
export function dx7SingleSysEx(p) { const d = Array.from(p.subarray(0, 155)); return Uint8Array.from([0xF0, 0x43, 0x00, 0x00, 0x01, 0x1B, ...d, dxSum(d), 0xF7]); }
/* the DX7's INIT VOICE, for the slots of a bank that can't be DX7 voices */
export function dx7Init() {
  const p = new Uint8Array(156);
  for (let i = 0; i < 6; i++) { const d = p.subarray(21 * i); d.set([99, 99, 99, 99, 99, 99, 99, 0, 39, 0, 0, 0, 0, 0, 0, 0, i === 5 ? 99 : 0, 0, 1, 0, 7]); }
  p.set([99, 99, 99, 99, 50, 50, 50, 50, 0, 0, 1, 35, 0, 0, 0, 1, 0, 3, 24], 126);
  p.set([...'INIT VOICE'].map(ch => ch.charCodeAt(0)), 145);
  return p;
}
export function dx7BankSysEx(paramsList) {
  const bank = new Uint8Array(4096);
  for (let k = 0; k < 32; k++) bank.set(dx7Pack(paramsList[k] || dx7Init()), 128 * k);
  return Uint8Array.from([0xF0, 0x43, 0x00, 0x09, 0x20, 0x00, ...bank, dxSum(bank), 0xF7]);
}

/* ---------------------------------------------------------------- TX81Z, DX21, DX27, DX100, DX11: four operators */
// The four operators become OP1-OP4 of an FM element (OP5 and OP6 silent), wired as the TX81Z's 8 algorithms (operator 4
// takes the feedback); its 8 waves the SY77's first 8 operator waves (the AFM's waves 1-8 are the TX81Z's). The
// four-operator EG (attack, decay 1 to its level, decay 2 while held, release) is laid onto the SY77's segments.
const TX_ALGS = [['4>3 3>2 2>1', '1'], ['4>2 3>2 2>1', '1'], ['4>1 3>2 2>1', '1'], ['4>3 3>1 2>1', '1'],
  ['4>3 2>1', '1 3'], ['4>3 4>2 4>1', '1 2 3'], ['4>3', '1 2 3'], ['', '1 2 3 4']].map(([e, c]) => [e, c, 4, 4]);
const TX_RATIOS = (() => { const r = [0.5, 0.5 * Math.SQRT2, Math.PI / 4, 0.5 * Math.sqrt(3)]; for (let n = 1; n <= 15; n++) r.push(n, n * Math.SQRT2, n * Math.PI / 2, n * Math.sqrt(3)); return r.sort((a, b) => a - b); })();
const TX_ORDER = [4, 2, 3, 1];          /* the operators' order in the packed voice */
/* a packed four-operator voice (128 bytes; the TX81Z's extras at 73-83) as a wide record; notes: what was approximated */
export function txRecord(v) {
  const rec = new Uint8Array(REC), notes = [];
  rec[0] = 3;
  putText(rec, 1, 10, String.fromCharCode(...v.subarray(57, 67)).replace(/[^\x20-\x7e]/g, ' ').replace(/\s+$/, ''));
  rec.set(COMMON_40, 40);
  rec[40] = Math.min(12, v[47]);                                      /* pitch bend range */
  for (let e = 0; e < 4; e++) rec.set([127, 0, 64, 0, 127, 1, 127, 32, 6], 66 + 9 * e);
  rec[66 + 2] = Math.max(0, Math.min(127, 64 + (v[46] - 24)));
  const alg = v[40] & 7, fb = (v[40] >> 3) & 7, ams = (v[45] >> 2) & 3, pms = (v[45] >> 4) & 7;
  const shape = TX_ALGS[alg], wiring = wiringFor(shape, fb);
  const carriers = shape[1].split(' ').map(Number);
  const el = 102, c = el + 234;
  for (let i = 0; i < 6; i++) {
    const b = el + 39 * i, op = 6 - i, w = wiring[i];
    rec[b + 12] = 3; rec[b + 13] = 63; rec[b + 37] = 1;
    for (let j = 28; j < 32; j++) rec[b + j] = [0, 60, 60, 127][j - 28];
    for (let j = 32; j < 36; j++) rec[b + j] = 128;
    rec[b + 19] = w[0] | (w[1] << 4); rec[b + 20] = w[2] | (w[3] << 2) | (w[4] << 4); rec[b + 21] = w[5] | (w[6] << 3);
    if (op > 4) { rec[b + 27] = 0; continue; }                       /* OP5, OP6: silent */
    const k = TX_ORDER.indexOf(op), d = v.subarray(10 * k, 10 * k + 10), x = v.subarray(73 + 2 * k, 75 + 2 * k);
    const ar = d[0] & 31, d1r = d[1] & 31, d2r = d[2] & 31, rr = d[3] & 15, d1l = d[4] & 15;
    const r = q => Math.min(63, Math.round(q * 63 / 31));
    const lv1 = Math.round(d1l / 15 * 63);
    rec[b + 14] = 0;                                                  /* from silence */
    rec[b + 0] = r(ar); rec[b + 6] = 63;                              /* attack to full */
    rec[b + 1] = r(d1r); rec[b + 7] = lv1;                            /* decay 1 to its level */
    rec[b + 2] = r(d2r); rec[b + 8] = d2r ? 0 : lv1;                  /* decay 2 while held */
    rec[b + 3] = 63; rec[b + 9] = d2r ? 0 : lv1;
    rec[b + 4] = Math.min(63, rr * 4 + 3); rec[b + 5] = 63; rec[b + 10] = 0; rec[b + 11] = 0;
    rec[b + 15] = ((d[9] >> 3) & 3) * 2;                              /* rate scaling */
    rec[b + 16] = (d[6] >> 6) & 1 ? [0, 3, 4, 7][ams] : 0;            /* amplitude modulation */
    rec[b + 17] = d[6] & 7;                                           /* velocity */
    rec[b + 22] = carriers.includes(op) ? (carriers.length <= 1 ? 0 : carriers.length === 2 ? 1 : carriers.length) : 0;
    rec[b + 23] = (x[1] >> 4) & 7;                                    /* the wave: W1-W8 */
    rec[b + 24] = (pms << 2) | (0 << 1);
    rec[b + 25] = (v[40] >> 6) & 1 ? 0x80 : 0;
    const dt = (d[9] & 7) - 3;
    rec[b + 26] = dt >= 0 ? Math.min(15, dt * 2) : 16 | Math.min(15, -dt * 2);
    rec[b + 27] = dxOut(Math.min(99, d[7]));
    /* level scaling: the four-operator voices turn down above the break point */
    rec[b + 28] = 0; rec[b + 29] = 48; rec[b + 30] = 48; rec[b + 31] = 127;
    rec[b + 35] = 128 - Math.min(127, Math.round(d[5] / 99 * 48));
    if ((x[0] >> 3) & 1) {                                            /* fixed frequency */
      const hz = (((d[8] & 0x3C) << 2) | (x[1] & 15)) * 2 ** ((x[0] & 7) + 1) * 0.5 || 8;
      const dec = Math.max(0, Math.min(3, Math.floor(Math.log10(hz))));
      rec[b + 24] |= 1; rec[b + 37] = dec + 1; rec[b + 38] = Math.max(0, Math.min(99, Math.round(100 * Math.log10(hz / 10 ** dec))));
      notes.push(`OP${op} fixed at about ${Math.round(hz)} Hz`);
    } else {
      const ratio = TX_RATIOS[d[8] & 63] * (1 + (x[1] & 15) / 32);
      const crs = ratio < 1 ? 0 : Math.floor(ratio), base = crs || 0.5;
      rec[b + 37] = Math.min(31, crs); rec[b + 38] = Math.max(0, Math.min(99, Math.round((ratio / base - 1) * 100)));
    }
  }
  rec[c] = sy77AlgFor4(alg) - 1;
  /* no pitch EG (the DX21's is passed over); the LFO */
  rec[c + 1] = rec[c + 2] = rec[c + 3] = rec[c + 4] = 63;
  for (let j = 5; j < 10; j++) rec[c + j] = 64;
  rec[c + 10] = 1;
  rec[c + 13] = nearest(lfoHz, dxLfoHz(v[41])); rec[c + 14] = v[42] ? nearest(d => lfoDelay(d) || 1e-3, Math.max(1e-3, dxLfoDelay(v[42]))) : 0;
  rec[c + 15] = Math.round(Math.min(99, v[43]) / 99 * 127); rec[c + 16] = Math.round(Math.min(99, v[44]) / 99 * 127);
  rec[c + 18] = [1, 3, 0, 5][v[45] & 3];                             /* saw up, square, triangle, S&H */
  for (const f of [el + 260, el + 285]) { rec[f + 1] = 127; for (let j = 9; j < 16; j++) rec[f + j] = 64; for (let j = 21; j < 25; j++) rec[f + j] = 128; }
  return { rec, notes };
}
function sy77AlgFor4(alg) {
  const [es, cs] = TX_ALGS[alg];
  const key = `${edgesOf(es).map(e => e.join('>')).sort().join(' ')}|${cs.split(' ').sort().join(' ')}`;
  return SY77_SHAPES[key] || [0, 1, 21, 37, 43, 44, 45][cs.split(' ').length] || 1;
}
export function txWiringShape(alg) { const [es, cs] = TX_ALGS[alg]; return { edges: edgesOf(es).map(e => e.join('>')).sort().join(' '), carriers: cs.split(' ').sort().join(' '), fb: '4>4' }; }
export function txWiring(alg, fb) { return wiringFor(TX_ALGS[alg], fb); }
/* TX81Z / DX21 / DX27 / DX100 / DX11 files: 32-voice bulk dumps (F0 43 0n 04 20 00, 4096 bytes) */
export function readTx(data, title = 'TX81Z') {
  const voices = [], problems = [];
  let nb = 0;
  for (const m of messages(data)) {
    if (m[1] !== 0x43 || m[3] !== 0x04 || m.length < 4104) continue;
    let s = 0; for (let i = 6; i < 6 + 4096; i++) s += m[i];
    if (((s + m[6 + 4096]) & 0x7F) !== 0) problems.push(`bank ${nb + 1}: checksum error`);
    nb++;
    for (let k = 0; k < 32; k++) {
      const { rec, notes } = txRecord(m.subarray(6 + 128 * k, 6 + 128 * k + 128));
      voices.push({ name: voiceName(rec), mode: 3, rec, pans: {}, micro: null, slot: -1, notes });
    }
  }
  return voices.length ? { kind: 'TX81Z / DX21 / DX100', title, voices, multis: [], problems } : null;
}

/* ---------------------------------------------------------------- the editor: an FM element's algorithm */
// As the SY77's Algorithm job (desktop Evenkeel's applyAlgorithm): the operators rewired, inputs that stay keep their
// level, a new modulation input starts at 7, a new feedback, sample or noise input at 0; the carriers' output
// correction set by how many there are.
const fbLike = c => (c >= 6 && c <= 8) || c === 2 || c === 10;
export function applyAlgorithm(rec, at, n) {
  const w = SY77_ALGS[n];
  if (!w) return false;
  const carriers = analyseWiring(w).carriers.split(' ').filter(Boolean).map(Number);
  for (let i = 0; i < 6; i++) {
    const b = at + 39 * i, old0 = rec[b + 19] & 15, old1 = rec[b + 19] >> 4, lv0 = rec[b + 21] & 7, lv1 = (rec[b + 21] >> 3) & 7;
    const s0 = w[i][0], s1 = w[i][1];
    const level = (oc, ol, c) => (!c ? 0 : oc && fbLike(oc) === fbLike(c) ? ol : fbLike(c) ? 0 : 7);
    rec[b + 19] = s0 | (s1 << 4);
    rec[b + 20] = (rec[b + 20] & ~0x1F) | w[i][2] | (w[i][3] << 2) | (w[i][4] << 4);
    rec[b + 21] = (rec[b + 21] & 0xC0) | level(old0, lv0, s0) | (level(old1, lv1, s1) << 3);
    rec[b + 22] = carriers.includes(6 - i) ? (carriers.length <= 1 ? 0 : carriers.length === 2 ? 1 : carriers.length) : 0;
  }
  rec[at + 234] = n - 1;
  return true;
}
export function elementOffsets(rec) {
  const lay = elements(rec[0]), out = [];
  let at = 102;
  for (const t of lay) { out.push({ type: t, at }); at += t === 'F' ? 313 : 99; }
  return out;
}
/* (the one-screen editor's picture) an FM element's wiring: edges [from, to] (from bends to), feedback [from, to], and the
   operators heard (carriers), operators numbered 1-6 */
export function wiringOf(rec, at) {
  const w = []; for (let i = 0; i < 6; i++) { const b = at + 39 * i; w.push([rec[b + 19] & 15, rec[b + 19] >> 4, rec[b + 20] & 3, (rec[b + 20] >> 2) & 3, (rec[b + 20] >> 4) & 1, rec[b + 21] & 7, (rec[b + 21] >> 3) & 7]); }
  const a = analyseWiring(w), pairs = t => (t ? t.split(' ').map(x => x.split('>').map(Number)) : []);
  return { edges: pairs(a.edges), fb: pairs(a.fb), carriers: a.carriers ? a.carriers.split(' ').map(Number) : [] };
}
export function wiringText(rec, at) {
  const w = []; for (let i = 0; i < 6; i++) { const b = at + 39 * i; w.push([rec[b + 19] & 15, rec[b + 19] >> 4, rec[b + 20] & 3, (rec[b + 20] >> 2) & 3, (rec[b + 20] >> 4) & 1, rec[b + 21] & 7, (rec[b + 21] >> 3) & 7]); }
  const a = analyseWiring(w);
  return `${a.edges || 'no modulation'}; out ${a.carriers}${a.fb ? `; feedback ${a.fb}` : ''}`;
}

/* ---------------------------------------------------------------- the effects (the record's 29 bytes from 11): the
   panel's own names and ranges (engine/evkp_ui.c kEffects, fxKind, revName, fxMax) */
export const FX_MODES = ["0: off", "1: two chains", "2: Rev 1+2 on group 1", "3: Mod 1 L + Mod 2 R into Revs"], MOD_TYPES = ["0 Through", "1 St.Chorus", "2 St.Flange", "3 Ensemble", "4 Tremolo"], REV_TYPES = ["0 Through", "1 Rev.Hall", "2 Rev.Room", "3 Rev.Plate", "4 Rev.Church", "5 Rev.Club", "6 Rev.Stage", "7 Bath Room", "8 Metal Rev", "9 Single Dly", "10 Delay L,R", "11 St.Echo", "12 Doubler 1", "13 Doubler 2", "14 Ping-Pong", "15 Pan Refl.", "16 Early Ref.", "17 Gate Rev.", "18 Reverse Gate", "19 FB E.Ref.", "20 FB Gate", "21 FB Reverse", "22 S.Dly&Rev", "23 L/R Dly&Rev", "24 Tunnel Rev.", "25 Tone Ctrl 1", "26 Dly+Tone1", "27 L/R Dly+Tone1", "28 Tone Ctrl 2", "29 Dly+Tone2", "30 L/R Dly+Tone2", "31 Dist+Rev", "32 Dist+S.Dly", "33 Dist+L/R Dly", "34 Distortion", "35 Ind.Delay", "36 Ind.Tone", "37 Ind.Dist", "38 Ind.Rev", "39 Ind.Dly&Rev", "40 Ind.Rev&Dly"], PART_OUTPUTS = ["Off", "Output 1", "Output 2", "Both"];
const K = { NONE: 0, MODFREQ: 1, PCT100: 2, MODDELAY: 3, PCT99: 4, PHASE: 5, REVTIME: 6, LPF: 7, HPF: 8, INITDELAY: 9, DELAY300: 10, DELAY152: 11, DELAY50: 12, ROOMSIZE: 13, DIRECTION: 14, GAINDB: 15, BRILLIANCE: 16, HIGHCTL: 17 };
const MOD_KINDS = [[0, 0, 0, 0], [1, 2, 2, 0], [1, 2, 3, 4], [1, 2, 0, 0], [1, 2, 5, 0]];
const MOD_NAMES = [[], ['Mod frequency', 'Pitch mod depth', 'Amp mod depth'], ['Mod frequency', 'Mod depth', 'Mod delay', 'Feedback'], ['Mod frequency', 'Mod depth'], ['Mod frequency', 'Mod depth', 'Phase']];
const RV = [6, 7, 9], ER = [13, 7, 9], FBER = [13, 7, 4];
const REV_KINDS = [[0, 0, 0], RV, RV, RV, RV, RV, RV, RV, RV, [10, 10, 4], [10, 10, 4], [11, 11, 4], [12, 8, 7], [12, 12, 7], [11, 11, 4], [13, 4, 14], ER, ER, ER, FBER, FBER, FBER,
  [6, 11, 4], [6, 11, 11], [6, 11, 4], [15, 15, 15], [16, 10, 4], [16, 10, 4], [8, 15, 7], [16, 10, 4], [16, 10, 4], [6, 2, 2], [10, 4, 2], [10, 4, 2], [2, 8, 7], [11, 11, 4], [16, 16, 15],
  [2, 2, 7], [6, 6, 17], [11, 4, 6], [6, 11, 4]];
function revName(t, i) {
  const k = REV_KINDS[t][i];
  const sw = { 9: ['Delay time', 'Feedback delay', 'Feedback'], 12: ['Delay time', 'HPF', 'LPF'], 14: ['Pre-delay', 'Delay time', 'Feedback'], 15: ['Room size', 'Feedback', 'Direction'],
    23: ['Reverb time', 'Left delay', 'Right delay'], 25: ['Low (800 Hz)', 'Mid (1.26 kHz)', 'High (3 kHz)'], 28: ['HPF', 'Mid (1.26 kHz)', 'LPF'], 31: ['Reverb time', 'Distortion', 'Dist/rev balance'],
    32: ['Delay time', 'Feedback', 'Distortion'], 33: ['Delay time', 'Feedback', 'Distortion'], 34: ['Distortion', 'HPF', 'LPF'], 36: ['Left brilliance', 'Right brilliance', 'Mid (1.26 kHz)'],
    37: ['Left distortion', 'Right distortion', 'LPF'], 38: ['Left reverb time', 'Right reverb time', 'High control'], 39: ['Delay time', 'Feedback', 'Reverb time'] };
  if ([10, 11, 13, 35].includes(t)) return i === 0 ? 'Left delay' : i === 1 ? 'Right delay' : k === K.LPF ? 'LPF' : 'Feedback';
  if (sw[t]) return sw[t][i];
  return { 6: 'Reverb time', 7: 'LPF', 8: 'HPF', 9: 'Initial delay', 13: 'Room size', 4: 'Feedback', 16: 'Brilliance', 10: 'Delay time', 11: 'Delay time', 12: 'Delay time' }[k] || null;
}
const FX_MAX = { 1: 99, 2: 100, 3: 74, 4: 99, 5: 16, 6: 41, 7: 14, 8: 8, 9: 50, 10: 75, 11: 38, 12: 100, 13: 27, 14: 1, 15: 12, 16: 12, 17: 9 };
/* a unit's settings (base: the record's byte of the effects' mode, 11 for a voice, 20 for a multi): [name, byte, max] */
export function fxParams(rec, base, unit) {
  const out = [];
  if (unit < 2) { const at = base + 1 + 7 * unit, ty = Math.min(4, rec[at]); MOD_KINDS[ty].forEach((k, i) => { if (k) out.push([MOD_NAMES[ty][i], at + 3 + i, FX_MAX[k]]); }); }
  else { const at = base + 15 + 6 * (unit - 2), ty = Math.min(40, rec[at]); REV_KINDS[ty].forEach((k, i) => { if (k) out.push([revName(ty, i), at + 3 + i, FX_MAX[k]]); }); }
  return out;
}
