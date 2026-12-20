// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// The Evenkeel page's protocols (fm1link.js) against a simulated FM-1 (firmware/tests/fm1sim.c: felucca-bsp's real
// update entry and loader, Evenkeel's transfers, a flash in memory):
//   node test_install.mjs SIM PACKAGE.fwsc sound-tail.bin FLASH_START.bin FLASH_END.bin
// installs the package, sends the tail, backs up, restores, and leaves the flash in FLASH_END.bin to be checked.
// With ROM.ekpr and WAV_DIR after them (0.9.19): converts the WAV files to a swapped wave ROM and sends it, checks
// the FM-1 plays it, then sends the built-in sounds back.
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import * as L from './fm1link.js';
import * as W from './wavrom.js';
import { readdirSync, writeFileSync } from 'node:fs';

const [sim, pkgF, tailF, flashIn, flashOut, romF, wavDir] = process.argv.slice(2);
const SPLIT = 184426, rom = romF ? new Uint8Array(readFileSync(romF)) : null;
const pkg = new Uint8Array(readFileSync(pkgF)), tail = new Uint8Array(readFileSync(tailF));
Object.assign(L.DELAY, { start: 20, loader: 20, reboot: 20, hs: 300, idleCheck: 3000, idleWrite: 5000, waitLoader: 3000, waitReboot: 3000, reply: 3000 });

const env = { ...process.env, FM1SIM_SPLIT: String(SPLIT), FM1SIM_HEADCRC: rom ? String(L.crc32(rom.subarray(0, SPLIT))) : '0' };
const p = spawn(sim, [flashIn, String(tail.length), String(L.crc32(tail)), flashOut], { stdio: ['pipe', 'pipe', 'inherit'], env });
const queue = [], waiters = [];
let buf = '';
p.stdout.on('data', d => {
  buf += d;
  let i;
  while ((i = buf.indexOf('\n')) >= 0) {
    const line = buf.slice(0, i); buf = buf.slice(i + 1);
    const b = Uint8Array.from(line.match(/../g).map(h => parseInt(h, 16)));
    if (waiters.length) waiters.shift()(b); else queue.push(b);
  }
});
const link = {
  lost: false,
  send: b => p.stdin.write(Buffer.from(b).toString('hex').toUpperCase() + '\n'),
  next: ms => queue.length ? Promise.resolve(queue.shift()) : new Promise(res => {
    const w = v => { clearTimeout(t); res(v); };
    const t = setTimeout(() => { const k = waiters.indexOf(w); if (k >= 0) waiters.splice(k, 1); res(null); }, Math.max(ms, 0));
    waiters.push(w);
  }),
};
const connect = async (want, secs) => {
  const end = Date.now() + secs;
  while (Date.now() < end) {
    const id = await L.handshake(link, 1);
    if (id && want(id)) return { link, id };
  }
  return null;
};
let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(60)} ${c ? 'ok' : 'FAIL'}`); failed += !c; };

const id = await L.handshake(link);
ok(id && id.text === 'FM-1_7073', `handshake: ${id && id.text}`);
const steps = [];
const back = await L.install({ link, id }, pkg, connect, (s, v) => { if (!steps.length || steps[steps.length - 1] !== s) steps.push(s); });
ok(back && back.id.text === 'FM-1_7073', `install: ${steps.join(' > ')}`);
let i = await L.info(link);
ok(i.tailLen === tail.length && !i.tailOk, `info before the sounds: tail ${i.tailLen} B, there: ${i.tailOk}`);
let last = 0;
await L.sendTail(link, tail, f => { last = f; });
i = await L.info(link);
ok(i.tailOk && last === 1, `sounds sent, there: ${i.tailOk}`);
const t0 = Date.now();
const pat = (([x, y, z]) => x === 0 && (y < 9 || (y === 9 && z < 24)))(i.version.split('.').map(Number));   /* (the step patterns, before 0.9.24) */
const b = await L.backup(link, () => {}, pat);
ok(b.internal.length === 96256 && b.internal[7] === 49 && b.internal[1000] === ((1000 * 7) & 255), `backup (${Date.now() - t0} ms)`);
const file = L.backupFile(b), again = L.readBackupFile(file);
ok(again.internal.every((v, k) => v === b.internal[k]), 'backup file round trip');
b.internal[5] = 0x55;
await L.restore(link, b, () => {}, pat);
const b2 = await L.backup(link, () => {}, pat);
ok(b2.internal[5] === 0x55, 'restore');
/* (0.9.22) the librarian and the editor */
if (process.env.TEST_EDITOR) {
  const img = await L.readSpace(link, 0, () => {}, 48);
  ok(img.length === 96256 && img[5] === 0x55, 'librarian: the Internal memory read in 48-byte pieces');
  img.set([1, 2, 3], 0x2000 + 1376 * 9 + 70); img[0x1000 + 170 * 3 + 1] = 0x41;
  await L.writeRanges(link, 0, img, [[0x1000 + 170 * 3, 170], [0x2000 + 1376 * 9, 1376]]);
  const img2 = await L.readSpace(link, 0, () => {}, 48);
  ok(img2[0x2000 + 1376 * 9 + 71] === 2 && img2[0x1000 + 170 * 3 + 1] === 0x41 && img2.every((v, k) => v === img[k]), 'librarian: a voice and a multi sent, the rest as it was');
  let e = await L.editInfo(link);
  await L.editSelect(link, 0, 9); e = await L.editInfo(link);
  let rec = await L.editRead(link);
  ok(e.mem === 0 && e.k === 9 && !e.edited && rec[71] === 2, `editor: Internal A10 taken in (edited ${e.edited})`);
  await L.editWrite(link, 63, Uint8Array.from([77])); await L.editWrite(link, 100, new Uint8Array(60).fill(9));
  rec = await L.editRead(link); e = await L.editInfo(link);
  ok(rec[63] === 77 && rec[100] === 9 && rec[159] === 9 && e.edited, 'editor: changes written (one over 48 bytes, in two)');
  let refused = false; try { await L.editWrite(link, 0, Uint8Array.from([3])); } catch (x) { refused = true; }
  ok(refused, 'editor: the voice mode byte refused');
  await L.editStore(link, 20);
  const img3 = await L.readSpace(link, 0, () => {}, 48);
  ok(img3[0x2000 + 1376 * 20 + 63] === 77 && img3[0x2000 + 1376 * 20 + 159] === 9, 'editor: stored to Internal B05');
  if (process.env.TEST_EDITOR === '24') {
    ok(await L.keysOut(link, 1) && await L.keysOut(link, 0), 'the FM-1\'s notes to the page, on and off (0x7B op 13)');
  }
  if (process.env.TEST_EDITOR >= '23') {
    const v = new Uint8Array(1376).fill(5); v[0] = 10; v[1375] = 99;
    await L.editAudition(link, v);
    rec = await L.editRead(link);
    ok(rec[0] === 10 && rec[1375] === 99 && rec[700] === 5, 'audition: a whole voice in, its mode too');
    await L.multiSelect(link, 0, 3); let m = await L.multiInfo(link);
    let mr = await L.multiRead(link);
    ok(m.multi && m.k === 3 && mr[1] === 0x41 && mr.length === 170, 'multi: Internal multi 4 taken in, read');
    await L.multiWrite(link, 58, Uint8Array.from([3, 0, 7, 100, 64, 64, 40])); m = await L.multiInfo(link);
    mr = await L.multiRead(link);
    ok(mr[60] === 7 && mr[61] === 100 && m.edited, 'multi: a part changed');
    await L.multiStore(link, 12);
    const img4 = await L.readSpace(link, 0, () => {}, 48);
    ok(img4[0x1000 + 170 * 12 + 60] === 7 && img4[0x1000 + 170 * 12 + 1] === 0x41, 'multi: stored as Internal multi 13');
  }
}
if (rom && wavDir) {
  const files = readdirSync(wavDir).map(n => ({ name: n, bytes: new Uint8Array(readFileSync(wavDir + '/' + n)) }));
  const a = await W.assign(files), r = await W.build(a.slots, rom, (await L.info(link)).split);
  ok(r.used <= r.room && r.replaced === a.slots.size, `your waves converted: ${r.replaced} waves, ${r.used} of ${r.room} B`);
  const names = W.waveNames(a.slots);
  const img = W.image(r.ekpr, r.replaced, L.crc32(rom.subarray(0, SPLIT)), names);
  ok(names.get(1) === 'my sound 0' && names.get(114) === 'snare' && img[32 + 10 * 113] === 0x73, `names: ${names.get(1)}, ${names.get(114)}`);
  await L.sendSwap(link, img);
  i = await L.info(link);
  ok(i.swapped && i.swappedWaves === r.replaced && i.tailOk, `your waves sent: plays them ${i.swapped}, ${i.swappedWaves} waves`);
  const bad = Uint8Array.from(img); bad[40] ^= 1;
  let refused = false;
  try { await L.sendSwap(link, bad); } catch (e) { refused = true; }
  i = await L.info(link);
  ok(refused && !i.swapped && !i.tailOk, 'a damaged swapped ROM: turned down, nothing plays from the tail');
  await L.sendSwap(link, img);
  await L.sendTail(link, tail);
  i = await L.info(link);
  ok(!i.swapped && i.tailOk, 'back to the built-in waves');
}
p.stdin.end();
await new Promise(r => p.on('close', r));
console.log(failed ? `${failed} FAILED` : 'all ok');
process.exit(failed ? 1 : 0);
