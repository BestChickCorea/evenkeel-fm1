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
    return null;
  }
  if (bytes.length === WIDE) return fromImage(Uint8Array.from(bytes), 'Internal memory', name);
  return null;
}
