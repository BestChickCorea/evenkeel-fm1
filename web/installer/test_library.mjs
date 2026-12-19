// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// The librarian's formats (library.js), on their own:  node test_library.mjs P1.img
//   the factory voices through SY77 SysEx and back; every DX7 and TX81Z algorithm wired as its chart draws it;
//   a DX7 bank and a TX81Z bank read, written as wide records, a DX7 voice back to DX7 parameters.
import * as L from './library.js';
import { readFileSync } from 'node:fs';
let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(64)} ${c ? 'ok' : 'FAIL'}`); failed += !c; };
const p1 = new Uint8Array(readFileSync(process.argv[2]));
const src = L.fromImage(p1, 'P1', 'P1');
let n = 0, bad = 0;
for (const v of src.voices) {
  if (!v) continue; n++;
  const m = L.voiceSysEx(v.rec, v.slot);
  const back = L.voiceFromSysEx(Uint8Array.from(m)).rec;
  const again = L.voiceSysEx(back, v.slot);
  if (!again || again.length !== m.length || again.some((x, i) => x !== m[i])) bad++;
}
ok(n > 0 && bad === 0, `P1: ${n} voices to SY77 SysEx, back, and to SysEx again the same`);
const empty = new Uint8Array(L.WIDE); for (let k = 0; k < 64; k++) L.clearVoice(empty, k);
const bank = L.bankSysEx(empty).bytes;
ok(bank.length === 16 * (34 + 170) && L.messages(bank).length === 16, 'an empty bank: its 16 multis only');
let wired = 0;
for (let a = 0; a < 32; a++) { const g = L.analyseWiring(L.dx7Wiring(a, 7)), w = L.dx7Shape(a); wired += g.edges === w.edges && g.carriers === w.carriers && g.fb === w.fb; }
ok(wired === 32, `DX7: ${wired} of 32 algorithms wired as the DX7 draws them`);
wired = 0;
for (let a = 0; a < 8; a++) { const g = L.analyseWiring(L.txWiring(a, 7)), w = L.txWiringShape(a); wired += g.edges === w.edges && g.carriers === w.carriers && g.fb === w.fb; }
ok(wired === 8, `TX81Z: ${wired} of 8 algorithms wired`);
const dx = new Uint8Array(4096);
for (let k = 0; k < 32; k++) { const v = dx.subarray(128 * k); for (let i = 0; i < 6; i++) v.set([99, 80, 60, 50, 99, 90, 80, 0, 39, 0, 0, 0, 7 << 3, 0, 80, 2, 0], 17 * i); v.set([99, 99, 99, 99, 50, 50, 50, 50, k, 7 | 8, 35, 0, 0, 0, 0x34, 24], 102); v.set([...'INIT VOICE'].map(c => c.charCodeAt(0)), 118); }
let s = 0; for (const x of dx) s += x;
const r = L.readAny(Uint8Array.from([0xF0, 0x43, 0, 9, 0x20, 0, ...dx, (-s) & 0x7F, 0xF7]), 'dx7');
ok(r && r.kind === 'DX7' && r.voices.length === 32 && r.voices.every(v => v.mode === 3 && v.name === 'INIT VOICE'), 'DX7: a 32-voice bank read');
const back = r.voices.map(v => L.dx7FromRecord(v.rec));
ok(back.every((b, a) => b.params && b.alg === a), 'DX7: each voice back to DX7 parameters, on its algorithm');
const tx = new Uint8Array(4096);
for (let k = 0; k < 32; k++) { const v = tx.subarray(128 * k); for (let i = 0; i < 4; i++) v.set([31, 10, 0, 6, 12, 0, 2, 90, 4, 3], 10 * i); v[40] = k & 7; v.set([...'TX VOICE  '].map(c => c.charCodeAt(0)), 57); }
s = 0; for (const x of tx) s += x;
const t = L.readAny(Uint8Array.from([0xF0, 0x43, 0, 4, 0x20, 0, ...tx, (-s) & 0x7F, 0xF7]), 'tx');
ok(t && t.voices.length === 32 && t.voices[0].name === 'TX VOICE', 'TX81Z: a 32-voice bank read');
console.log(failed ? `${failed} FAILED` : 'all ok');
process.exit(failed ? 1 : 0);
