// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - talking to an FM-1 over USB-MIDI SysEx, for the Evenkeel page (web/installer/index.html) and its
// test (test_install.mjs, against firmware/tests/fm1sim.c).
//   * the install: M-VAVE's update protocol, as felucca-bsp's tools/fm1_install.py speaks it (MPL-2.0; written
//     here again in JavaScript): the running firmware reads parts of the package and starts the update loader, the
//     loader reads the whole package and writes it, the FM-1 restarts and its identity is checked;
//   * Evenkeel's own transfers in the same framing (firmware/evk_page.c): the wave ROM's tail, backups and restores.
// A link is { send(bytes), next(timeoutMs) -> the next SysEx (Uint8Array, F0..F7) or null, lost }.

export const HS_QUERY = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
export const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];
const FINISH_CHECK = 0xE0000000, FINISH_WRITE = 0xF0000000, MAXDATA = 512;
const BLOCKS = 20, BLK = 0x30, KEEP = 0x2F;
const LOADER_MARK = new TextEncoder().encode('FELUCCA-LOADER-1');
export const PORT_RE = /fm-1|evenkeel|felucca|ota|composite|sinco|usb-midi/i;
export const DELAY = { start: 2000, loader: 3000, reboot: 3000, hs: 1000, idleCheck: 8000, idleWrite: 180000, waitLoader: 30000, waitReboot: 40000, reply: 3000 };
const sleep = ms => new Promise(r => setTimeout(r, ms));

export function pack7(data) {
  const out = []; let acc = 0, nb = 0;
  for (const b of data) { acc |= b << nb; nb += 8; while (nb >= 7) { out.push(acc & 0x7F); acc >>>= 7; nb -= 7; } }
  if (nb) out.push(acc & 0x7F);
  return out;
}
export function unpack7(s) {
  const out = []; let acc = 0, nb = 0;
  for (const b of s) { acc |= (b & 0x7F) << nb; nb += 7; while (nb >= 8) { out.push(acc & 0xFF); acc >>>= 8; nb -= 8; } }
  return Uint8Array.from(out);
}
const sum8 = (a, from, to) => { let s = 0; for (let i = from; i < to; i++) s += a[i]; return s & 0xFF; };

/* a message in the update's framing: 00 59 cmd len24 body ~sum(body) */
export function message(cmd, body = []) {
  const n = body.length, m = [0x00, 0x59, cmd, n & 0xFF, (n >> 8) & 0xFF, (n >> 16) & 0xFF, ...body];
  m.push(~sum8(m, 6, m.length) & 0xFF);
  return Uint8Array.from([0xF0, ...pack7(m), 0xF7]);
}
export function parseMessage(pkt) {
  if (!pkt || pkt.length < 2 || pkt[0] !== 0xF0 || pkt[pkt.length - 1] !== 0xF7) return null;
  const d = unpack7(pkt.subarray(1, pkt.length - 1));
  if (d.length < 7 || d[0] !== 0 || d[1] !== 0x59) return null;
  return { cmd: d[2], d };
}
function response(addr, data, fl = 0) {
  const n = data.length;
  const body = [0x00, 0x59, 0x30, (n + 8) & 0xFF, ((n + 8) >> 8) & 0xFF, 0, fl,
    addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF, n & 0xFF, (n >> 8) & 0xFF, 0, ...data];
  body.push(~sum8(body, 6, body.length) & 0xFF);
  return Uint8Array.from([0xF0, ...pack7(body), 0xF7]);
}
function parseRequest(pkt) {
  const m = parseMessage(pkt);
  if (!m || m.cmd !== 0x30 || m.d.length !== 15 || ((~sum8(m.d, 6, 14)) & 0xFF) !== m.d[14]) return null;
  const u = m.d, rd32 = o => (u[o] | u[o + 1] << 8 | u[o + 2] << 16 | u[o + 3] << 24) >>> 0;
  return { fl: u[6], addr: rd32(7), n: u[11] | u[12] << 8 | u[13] << 16 };
}
export function parseIdentity(pkt) {
  const m = parseMessage(pkt);
  if (!m || m.cmd !== 0x11 || m.d.length !== 34) return null;
  let t = ''; for (let i = 6; i < 33 && m.d[i]; i++) t += String.fromCharCode(m.d[i]);
  const k = /^([^_]+)_(\d+)$/.exec(t);
  return k ? { text: t, model: k[1], version: +k[2], loader: k[1].toLowerCase().startsWith('ota-') } : null;
}
const modelOf = t => t.split('_')[0].replace(/^ota-/, '');

/* ---- the package */
export function productOf(raw) {
  if (raw.length < BLOCKS * BLK) throw new Error('Not an FM-1 package (too short).');
  let s = '';
  for (let i = 0; i < BLOCKS; i++) { const m = raw[i * BLK + KEEP]; if (m !== 0x7D) s += String.fromCharCode((m - i - 1) & 0xFF); }
  return s;
}
export function logicalImage(raw) {
  const out = new Uint8Array(raw.length - BLOCKS);
  let o = 0;
  for (let i = 0; i < BLOCKS; i++) { out.set(raw.subarray(i * BLK, i * BLK + KEEP), o); o += KEEP; }
  out.set(raw.subarray(BLOCKS * BLK), o);
  return out;
}
function hasMark(raw) {
  outer: for (let i = 0; i + LOADER_MARK.length <= raw.length; i++) {
    for (let j = 0; j < LOADER_MARK.length; j++) if (raw[i + j] !== LOADER_MARK[j]) continue outer;
    return true;
  }
  return false;
}
export function checkPackage(raw) {
  const product = productOf(raw);
  if (!/^[^_]+_\d+$/.test(product)) throw new Error(`Not an FM-1 package (identity "${product}").`);
  if (!hasMark(raw)) throw new Error('This package has no update loader of the kind this page installs with.');
  return { product, image: logicalImage(raw) };
}

/* ---- the device */
export async function handshake(link, tries = 3) {
  for (let t = 0; t < tries; t++) {
    link.send(Uint8Array.from(HS_QUERY));
    const end = Date.now() + DELAY.hs;
    while (Date.now() < end) {
      const p = await link.next(end - Date.now());
      if (!p) break;
      const id = parseIdentity(p);
      if (id) return id;
    }
  }
  return null;
}
async function serve(link, image, finish, idle, progress) {
  let served = 0, last = Date.now();
  for (;;) {
    const pkt = await link.next(1000);
    if (!pkt) {
      if (link.lost) return { served, finished: false, lost: true };
      if (Date.now() - last > idle) return { served, finished: false, lost: false };
      continue;
    }
    const r = parseRequest(pkt);
    if (!r) continue;
    last = Date.now();
    if (r.addr === FINISH_CHECK || r.addr === FINISH_WRITE) {
      link.send(response(r.addr, [...new TextEncoder().encode('success'), 0]));
      if (r.addr === finish) return { served, finished: true, lost: false };
      continue;
    }
    if (r.n > MAXDATA || r.addr + r.n > image.length) throw new Error(`The FM-1 asked for ${r.addr.toString(16)}+${r.n}, outside the package.`);
    link.send(response(r.addr, image.subarray(r.addr, r.addr + r.n), r.fl));
    served++;
    progress(r.addr + r.n);
  }
}
/* install a package. connect(want) finds the FM-1 again (it changes ports as it restarts): -> { link, id } or null.
   step(name, value) reports: 'start', 'check' (reads), 'loader', 'write' (0-100), 'reboot', 'done' */
export async function install(dev, raw, connect, step = () => {}) {
  const { product, image } = checkPackage(raw);
  if (modelOf(dev.id.text) !== modelOf(product)) throw new Error(`This FM-1 reports ${dev.id.text}; the package is for ${product}.`);
  let ota = dev;
  if (!dev.id.loader) {
    step('start', dev.id.text);
    dev.link.send(Uint8Array.from(UPGRADE));
    await sleep(DELAY.start);
    let reads = 0;
    const r = await serve(dev.link, image, FINISH_CHECK, DELAY.idleCheck, () => step('check', ++reads));
    if (!r.finished) throw new Error(`The FM-1 ${r.lost ? 'was disconnected' : 'stopped answering'} after ${r.served} requests. Nothing was written.`);
    step('loader');
    await sleep(DELAY.loader);
    ota = await connect(id => id.loader, DELAY.waitLoader);
    if (!ota) throw new Error('The update loader did not appear. Replug the USB cable and install again: the FM-1 stays in update mode until it is done.');
  }
  step('write', 0);
  ota.link.send(Uint8Array.from(UPGRADE));
  await sleep(DELAY.start);
  const w = await serve(ota.link, image, FINISH_WRITE, DELAY.idleWrite, end => step('write', Math.min(99, Math.floor(end * 100 / image.length))));
  if (!w.finished) throw new Error(`The loader ${w.lost ? 'was disconnected' : 'stopped answering'}. Replug the USB cable and install again to finish.`);
  step('write', 100);
  step('reboot');
  await sleep(DELAY.reboot);
  const back = await connect(id => !id.loader, DELAY.waitReboot);
  if (!back) throw new Error('The FM-1 did not come back: switch it off and on.');
  if (back.id.text !== product) throw new Error(`Written, but the FM-1 reports ${back.id.text} (expected ${product}).`);
  step('done', back.id.text);
  return back;
}

/* ---- Evenkeel's transfers */
async function ask(link, cmd, body, want = cmd) {
  link.send(message(cmd, body));
  const end = Date.now() + DELAY.reply;
  while (Date.now() < end) {
    const p = await link.next(end - Date.now());
    if (!p) break;
    const m = parseMessage(p);
    if (m && m.cmd === want) return m.d.subarray(6, m.d.length - 1);
  }
  throw new Error('The FM-1 did not answer (is it running Evenkeel FM1?).');
}
const u32 = v => [v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF, (v >>> 24) & 0xFF];
const rd32 = (b, o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
export async function info(link) {
  const b = await ask(link, 0x70, []);
  if (b[0] !== 0x45 || b[1] !== 0x4B || b[2] !== 0x46 || b[3] !== 0x31) throw new Error('Not Evenkeel FM1.');
  const r = { version: `${b[4]}.${b[5]}.${b[6]}`, tailOk: !!(b[7] & 1), flashOk: !!(b[7] & 2), split: rd32(b, 8), tailLen: rd32(b, 12), tailCrc: rd32(b, 16), tailAt: rd32(b, 20) };
  if (b.length >= 29) { r.flashId = rd32(b, 24) & 0xFFFFFF; r.flashMode = b[28]; }   /* 0.7.5 and later */
  if (b.length >= 32) { r.swapped = b[29] === 1; r.swappedWaves = b[30] | b[31] << 8; }   /* 0.9.19 and later: a swapped wave ROM */
  const [x, y, z] = r.version.split('.').map(Number);
  r.canSwap = x > 0 || y > 9 || (y === 9 && z >= 19);
  return r;
}
export function crc32(data) {
  let c = ~0;
  for (let i = 0; i < data.length; i++) { c ^= data[i]; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); }
  return ~c >>> 0;
}
/* the processor's load (0.7.6 and later; null before): the busiest audio half lately (0.8.4 and later: of the last 0.1-0.2 s;
 * before, since the last ask) and since start, in %
 * of its time, the element voice limits and those in use, how many times it had to cut voices */
export async function load(link) {
  try {
    const b = await ask(link, 0x76, []);
    if (b.length < 8) return null;
    const r = { peak: b[0], max: b[1], limitFm: b[2], limitWm: b[3], fm: b[4], wm: b[5], cuts: b[6] };
    if (b.length >= 16 && b[14]) r.test = { idle: b[8], c4: b[9], c6: b[10], four: b[11], eight: b[12], cores: b[15] & 15,
      clockSet: b[13] & 3, clockStock: !!(b[13] & 4), vdc14: b[13] >> 4, sysvdd: b[15] >> 4 };
    /* 0.8.4 on: where the time went since the last ask (% of the halves' time, sent in half percents); 0.8.7 on, the
       reverb networks' own share too (inside the reverb units'), and the chip's own speeds at start */
    if (b.length >= 33) {
      r.parts = { fm: b[16] / 2, sample: b[17] / 2, cycle: b[18] / 2, model: b[19] / 2, fxMod: b[20] / 2, fxRev: b[21] / 2,
        fxRest: b[22] / 2, keys: b[23] / 2, fdn: b[24] / 2, voices: b[25] / 2 };
      if (b.length >= 38 && (b[37] === 1 || b[37] === 2)) r.chip = { panC: b[26], panRep: b[27], repState: b[28], sumOp: b[37] === 2,    /* (0.9.4 on) */
        repNested: b[29], loopC: b[32] / 10, loopRep: b[33] / 10, repRun: b[36] ? 1 << b[36] : 0,
        diag: b.length >= 46 ? Array.from(b.slice(38, 46)) : null };   /* (0.9.5 on: repState a mask, rep_diagnose) */
      else if (b[26]) r.chip = { fchain: b[26] / 10, load: b[27] / 10, loadBusy: b[28] / 10, flashHit: b[29] / 10, flashMiss: b[30],
        cvt: b[31] / 10, loopC: b[32] / 10, loopRep: b[33] / 10 };    /* (0.9.2 on: the two loops; before, b[32] was the float chain from the flash) */
      if (b.length >= 36) { r.fxOff = !!(b[34] & 1); r.twoCores = !!(b[34] & 2); r.gaveUp = (b[34] >> 2) & 31; r.autoLight = !!(b[34] & 0x80); r.stack1 = b[35] * 32; }
      if (b.length >= 52) r.fmParts = { setup: b[46] / 2, ctrl: b[47] / 2, eg: b[48] / 2, ops: b[49] / 2, sum: b[50] / 2, out: b[51] / 2 };   /* (0.9.10 on) */
      if (b.length >= 37 && r.chip && r.chip.repRun === undefined) r.chip.repRun = b[36] ? 1 << b[36] : 0;   /* (0.9.3 on: the longest count rep summed right) */
    } else if (b.length >= 25) r.parts = { fm: b[16] / 2, sample: b[17] / 2, cycle: b[18] / 2, model: b[19] / 2, fxMod: b[20] / 2,
      fxRev: b[21] / 2, fxRest: b[22] / 2, keys: b[23] / 2, voices: b[24] / 2 };
    return r;
  } catch (e) { return null; }
}
const hex6 = v => v.toString(16).toUpperCase().padStart(6, '0');
/* why the FM-1 won't write: its flash didn't pass the check at start (0.7.4 tells no more than that) */
export function flashOffText(i) {
  const seen = i.flashId !== undefined ? ` (it read the flash's id as ${hex6(i.flashId)}, read mode ${i.flashMode})` : '';
  return `Evenkeel FM1 couldn't confirm this FM-1's flash chip at start${seen}, so it keeps the flash locked: the sounds, ` +
         'saved voices and settings can\'t be stored. Nothing is damaged.';
}
/* into the chip's own update mode (the mask-ROM UBOOT), where a rescue tool can put a firmware on */
export function enterRescue(link) { link.send(Uint8Array.from([0xF0, 0x22, 0x24, 0x35, 0x7D, 0xF7])); }
/* the wave ROM's tail (sound-tail.bin) into its place; progress(0..1) */
export async function sendTail(link, tail, progress = () => {}) {
  const i = await info(link);
  if (!i.flashOk) throw new Error(flashOffText(i));
  if (i.tailLen !== tail.length || i.tailCrc !== crc32(tail)) throw new Error('These sounds are for another build of Evenkeel FM1.');
  for (let off = 0; off < tail.length; off += 512) {
    const chunk = tail.subarray(off, Math.min(off + 512, tail.length));
    const r = await ask(link, 0x71, [...u32(off), ...chunk]);
    if (r[0] === 3) throw new Error(flashOffText(i));
    if (r[0] === 2) throw new Error(`The FM-1 could not write its flash (at ${off}, code -${r[1]}). Send the sounds again; if it happens again, note the code.`);
    if (r[0]) throw new Error(`The FM-1 turned down the sounds (at ${off}).`);
    progress((off + chunk.length) / tail.length);
  }
  const done = await ask(link, 0x72, []);
  if (done[0]) throw new Error('The sounds arrived damaged: send them again.');
  return true;
}
/* (0.9.19) a swapped wave ROM (wavrom.js image()) into the tail's flash, then checked and played; progress(0..1) */
export async function sendSwap(link, img, progress = () => {}) {
  const i = await info(link);
  if (!i.canSwap) throw new Error(`The FM-1 runs Evenkeel ${i.version}: install this version first (your waves need 0.9.19 or later).`);
  if (!i.flashOk) throw new Error(flashOffText(i));
  for (let off = 0; off < img.length; off += 512) {
    const chunk = img.subarray(off, Math.min(off + 512, img.length));
    const r = await ask(link, 0x77, [...u32(off), ...chunk]);
    if (r[0] === 3) throw new Error(flashOffText(i));
    if (r[0] === 2) throw new Error(`The FM-1 could not write its flash (at ${off}, code -${r[1]}). Send them again; if it happens again, note the code.`);
    if (r[0]) throw new Error(`The FM-1 turned the waves down (at ${off}).`);
    progress((off + chunk.length) / img.length);
  }
  const done = await ask(link, 0x78, []);
  if (done[0]) throw new Error('The waves arrived damaged, or they were made for another build of Evenkeel FM1: send them again.');
  return true;
}
const SPACES = [{ name: 'internal', len: 96256 }, { name: 'settings', len: 64 }, { name: 'patterns', len: 7236 }];
/* a backup: the internal memory (voices, multis), the settings, and from a firmware before 0.9.24 its step patterns
 * (patterns false: none, an empty part in the file); progress(0..1) */
export async function backup(link, progress = () => {}, patterns = true) {
  const spaces = SPACES.map(s => !patterns && s.name === 'patterns' ? { ...s, len: 0 } : s);
  const total = spaces.reduce((a, s) => a + s.len, 0), out = {};
  let done = 0;
  for (const [k, s] of spaces.entries()) {
    const b = new Uint8Array(s.len);
    for (let off = 0; off < s.len; off += 32) {
      const n = Math.min(32, s.len - off);
      const r = await ask(link, 0x73, [k, ...u32(off), n]);
      if (r.length !== n) throw new Error('The FM-1 sent a short answer.');
      b.set(r, off);
      done += n; progress(done / total);
    }
    out[s.name] = b;
  }
  return out;
}
/* (the patterns only where both the backup and the FM-1 have them) */
export async function restore(link, parts, progress = () => {}, patterns = true) {
  const spaces = SPACES.filter(s => s.name !== 'patterns' || (patterns && parts.patterns && parts.patterns.length));
  const total = spaces.reduce((a, s) => a + s.len, 0);
  let done = 0;
  for (const s of spaces) {
    const k = SPACES.indexOf(s), b = parts[s.name];
    if (!b || b.length !== s.len) throw new Error(`The backup's ${s.name} is not the right size.`);
    for (let off = 0; off < s.len; off += 512) {
      const chunk = b.subarray(off, Math.min(off + 512, s.len));
      const r = await ask(link, 0x74, [k, ...u32(off), ...chunk]);
      if (r[0]) throw new Error('The FM-1 refused the backup.');
      done += chunk.length; progress(done / total);
    }
  }
  await ask(link, 0x75, []);
}
/* (0.9.22) the librarian: one memory read whole, parts of it written (the RAM copy), then kept and played */
export async function readSpace(link, k, progress = () => {}, step = 32) {   /* (step 48: 0.9.22 and later) */
  const len = SPACES[k].len, b = new Uint8Array(len);
  for (let off = 0; off < len; off += step) {
    const n = Math.min(step, len - off);
    const r = await ask(link, 0x73, [k, ...u32(off), n]);
    if (r.length !== n) throw new Error('The FM-1 sent a short answer.');
    b.set(r, off); progress((off + n) / len);
  }
  return b;
}
/* a few bytes of a memory (0x73: at most 48 from 0.9.22) */
export async function readBytes(link, k, off, n) {
  const r = await ask(link, 0x73, [k, ...u32(off), n]);
  if (r.length !== n) throw new Error('The FM-1 sent a short answer.');
  return r;
}
export async function writeRanges(link, k, img, ranges, progress = () => {}) {
  const total = ranges.reduce((a, [o, n]) => a + n, 0);
  let done = 0;
  for (const [o0, n0] of ranges)
    for (let off = o0; off < o0 + n0; off += 512) {
      const chunk = img.subarray(off, Math.min(off + 512, o0 + n0));
      const r = await ask(link, 0x74, [k, ...u32(off), ...chunk]);
      if (r[0]) throw new Error('The FM-1 refused the change.');
      done += chunk.length; progress(done / total);
    }
  const c = await ask(link, 0x75, []);
  if (c[0]) throw new Error('The FM-1 couldn\'t keep the change (its flash).');
}
/* (0.9.22) the editor: the voice being played, its edit buffer read, changed, stored, another voice taken in */
export async function editInfo(link) {
  const r = await ask(link, 0x7B, [0]);
  if (r.length < 5) throw new Error('This Evenkeel FM1 has no editor (0.9.22 or later).');
  return { mem: r[1], k: r[2], edited: !!r[3], multi: !!r[4] };
}
export async function editRead(link) {
  const rec = new Uint8Array(1376);
  for (let off = 0; off < 1376; off += 48) {
    const n = Math.min(48, 1376 - off);
    const b = await ask(link, 0x7B, [1, off & 255, off >> 8, n], 0x7C);
    if (b.length !== n) throw new Error('The FM-1 sent a short answer.');
    rec.set(b, off);
  }
  return rec;
}
export async function editWrite(link, off, bytes) {
  for (let o = 0; o < bytes.length; o += 48) {
    const r = await ask(link, 0x7B, [2, (off + o) & 255, (off + o) >> 8, ...bytes.subarray(o, Math.min(o + 48, bytes.length))]);
    if (r[0]) throw new Error('The FM-1 refused the change.');
  }
}
export async function editStore(link, k) { const r = await ask(link, 0x7B, [3, k]); if (r[0]) throw new Error('The FM-1 couldn\'t store it.'); }
/* (0.9.23) the audition: a whole record into the edit buffer, played (nothing stored) */
export async function editAudition(link, rec) {
  for (let off = 0; off < rec.length; off += 48) {
    const r = await ask(link, 0x7B, [5, off & 255, off >> 8, ...rec.subarray(off, Math.min(off + 48, rec.length))]);
    if (r[0]) throw new Error('The FM-1 refused the voice.');
  }
  const p = await ask(link, 0x7B, [6]);
  if (p[0]) throw new Error('The FM-1 couldn\'t play it.');
}
/* (0.9.23) the multi being played */
export async function multiInfo(link) { const r = await ask(link, 0x7B, [8]); if (r.length < 5) throw new Error('This Evenkeel FM1 has no multi editor (0.9.23 or later).'); return { mem: r[1], k: r[2], edited: !!r[3], multi: !!r[4] }; }
export async function multiRead(link) {
  const rec = new Uint8Array(170);
  for (let off = 0; off < 170; off += 48) { const n = Math.min(48, 170 - off); const b = await ask(link, 0x7B, [9, off & 255, off >> 8, n], 0x7C); if (b.length !== n) throw new Error('The FM-1 sent a short answer.'); rec.set(b, off); }
  return rec;
}
export async function multiWrite(link, off, bytes) {
  for (let o = 0; o < bytes.length; o += 48) { const r = await ask(link, 0x7B, [10, (off + o) & 255, (off + o) >> 8, ...bytes.subarray(o, Math.min(o + 48, bytes.length))]); if (r[0]) throw new Error('The FM-1 refused the change.'); }
}
export async function multiStore(link, k) { const r = await ask(link, 0x7B, [11, k]); if (r[0]) throw new Error('The FM-1 couldn\'t store it.'); }
export async function multiSelect(link, mem, k) { const r = await ask(link, 0x7B, [12, mem, k]); if (r[0]) throw new Error('The FM-1 couldn\'t take that multi.'); }
/* (0.9.24) the notes played on the FM-1 sent to the page (on 1), or not (0) */
export async function keysOut(link, on) { const r = await ask(link, 0x7B, [13, on ? 1 : 0]); return r[0] === 0; }
/* (0.9.26) the FM-1's settings (GLO, PLAY, the global rack: 64 bytes), read and changed live as the panel changes them */
export async function settingsRead(link) {
  const b = new Uint8Array(64);
  for (let off = 0; off < 64; off += 48) { const n = Math.min(48, 64 - off); const r = await ask(link, 0x7B, [15, off, 0, n], 0x7C); if (r.length !== n) throw new Error('The FM-1 sent a short answer.'); b.set(r, off); }
  return b;
}
export async function settingsWrite(link, off, bytes) {
  for (let o = 0; o < bytes.length; o += 48) { const r = await ask(link, 0x7B, [16, off + o, 0, ...bytes.subarray(o, Math.min(o + 48, bytes.length))]); if (r[0]) throw new Error('The FM-1 refused the setting.'); }
}
export async function editSelect(link, mem, k) { const r = await ask(link, 0x7B, [4, mem, k]); if (r[0]) throw new Error('The FM-1 couldn\'t take that voice.'); }
/* a backup file: "EKFM1BAK", then the three parts' lengths, then the parts (the emulator page's format too) */
export function backupFile(parts) {
  const ps = SPACES.map(s => parts[s.name]);
  const out = new Uint8Array(20 + ps.reduce((a, p) => a + p.length, 0));
  out.set(new TextEncoder().encode('EKFM1BAK'));
  const dv = new DataView(out.buffer);
  let o = 20;
  ps.forEach((p, i) => { dv.setUint32(8 + 4 * i, p.length, true); out.set(p, o); o += p.length; });
  return out;
}
export function readBackupFile(b) {
  if (new TextDecoder().decode(b.subarray(0, 8)) !== 'EKFM1BAK') throw new Error('That is not an Evenkeel FM1 backup.');
  const dv = new DataView(b.buffer, b.byteOffset);
  let o = 20; const parts = {};
  SPACES.forEach((s, i) => { const n = dv.getUint32(8 + 4 * i, true); parts[s.name] = b.slice(o, o + n); o += n; });
  return parts;
}
