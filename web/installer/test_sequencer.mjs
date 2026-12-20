// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// The sequencer's song (sequencer.js), on its own:  node test_sequencer.mjs [DISK.T0x ...]
//   a song made here: the pattern track laid out with its repeats, the timeline, a MIDI file written and read back,
//   the edit jobs, a recorded take, the song written into an SY77 disk file; with SY77 disk files, each one's song read and played
//   back through a MIDI file. (0.9.24: checked against desktop Evenkeel's core/Sequence.cpp on 21 SY77 disks: the
//   timelines, MIDI files and jobs the same, byte for byte.)
import * as Q from './sequencer.js';
import { readFileSync } from 'node:fs';
let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(64)} ${c ? 'ok' : 'FAIL'}`); failed += !c; };
const N = (tick, a, b = 100, gate = 48) => ({ tick, kind: Q.NOTE, a, b, gate });
const s = Q.newSong();
s.tempo = 100;
s.tracks[0] = [N(0, 60, 100, 96), N(96, 62), N(384, 64, 90, 400), { tick: 400, kind: Q.CONTROL, a: 1, b: 64, gate: 0 }];
s.tracks[1] = [N(0, 36, 110, 24), N(192, 38)];
s.channel[1] = 9;
s.patterns[0] = { bars: 1, beats: 4, unit: 4, events: [N(0, 72), N(192, 74)] };
s.patterns[1] = { bars: 1, beats: 3, unit: 4, events: [N(0, 76)] };
s.chain = Q.parseChain('1 [ 2 ]x3 1');
const ch = Q.expandChain(s);
ok(ch.length === 384 + 3 * 288 + 384 && ch.events.filter(e => e.a === 76).map(e => e.tick).join() === '384,672,960', 'the pattern track: 1, 2 three times, 1');
ok(Q.chainText(s.chain) === '1 [ 2 ]x3 1', 'the pattern track as text and back');
const tl = Q.timeline(s);
ok(tl.length === Q.barStart(s, 6) && tl.events[0].kind === Q.ON && tl.events.filter(e => e.kind === Q.ON).length === tl.events.filter(e => e.kind === Q.OFF).length,
  'the timeline: every note on has its note off; the song 5 bars');
const at96 = tl.events.filter(e => e.tick === 96);
ok(at96[0].kind === Q.OFF, 'at a clock, note offs first');
const mid = Q.toMidiFile(s), back = Q.readMidiFile(mid), tb = Q.timeline(back);
const key = t => t.events.map(e => [e.tick, e.ch, e.kind, e.a, e.b].join()).sort().join(';');
ok(key(tb) === key(tl) && back.tempo === 100, 'a MIDI file written and read back: the same events, the tempo');
let j = Q.runJob(s, 'transpose', 1, 1, 1, { semis: 5 });
ok(j.tracks[0][0].a === 65 && j.tracks[0][2].a === 64 && s.tracks[0][0].a === 60, 'transpose bar 1 only, the song before it untouched');
j = Q.runJob(s, 'quantize', 1, 1, 9, { div: 4, gate: 0 });
ok(Q.runJob({ ...s, tracks: s.tracks.map((t, i) => i ? t : [N(50, 60)]) }, 'quantize', 1, 1, 9, { div: 4, gate: 0 }).tracks[0][0].tick === 96, 'quantize to 1/4');
j = Q.runJob(s, 'velocity', 1, 1, 9, { rate: 50, offset: 0 });
ok(j.tracks[0][0].b === 82 && j.tracks[0][2].b === 77, 'velocity: halved around 64 (C rounding: halves away from zero)');
j = Q.runJob(s, 'delete', 1, 1, 1, {});
ok(j.tracks[0][0].a === 64 && j.tracks[0][0].tick === 0, 'delete bar 1: the rest moves up');
j = Q.runJob(s, 'getpat', 1, 2, 2, { pat: 9 });
ok(j.patterns[8].bars === 1 && j.patterns[8].events.length === 2, 'get pattern: bar 2 of track 1 as pattern 9');
const take = [N(390, 70), N(20, 71)];
const merged = Q.mergeTake(s.tracks[0], take, 384, 768, true, 24);
ok(merged.map(e => e.a).join() === '60,62,70', 'a take merged: replace from bar 2, quantized');
const rec = Q.takeRecorder(ms => ms / 5);
rec.midi(100, [0x90, 60, 100]); rec.midi(340, [0x80, 60, 0]); rec.midi(500, [0x91, 62, 90]);
const tk = rec.finish(1000);
ok(tk.length === 2 && tk[0].tick === 20 && tk[0].gate === 48 && tk[1].gate === 100, 'live MIDI as a take, notes closed at the end');
// written into an SY77 disk file (a blank one here: the song area's header and nothing else) and read back
const blank = new Uint8Array(0x11400); blank.set(new TextEncoder().encode('COM-KSEQSY1_SEQ '), 0x10800);
const w = Q.writeDiskSong(blank, s, 'test'), r = Q.readDiskSong(w.bytes);
ok(key(Q.timeline(r)) === key(tl) && r.tempo === 100 && Q.chainText(r.chain) === '1 [ 2 ]x3 1' && r.patterns[1].beats === 3 && w.bytes.length % 1024 === 0 &&
  String.fromCharCode(...w.bytes.subarray(0x10822, 0x1082A)) === 'TEST    ', 'an SY77 disk file written and read back: the same song');
let refused = false; try { Q.writeDiskSong(new Uint8Array(0x11400), s); } catch (e) { refused = true; }
ok(refused, 'a file with no song area: refused');
for (const f of process.argv.slice(2)) {
  const d = Q.readDiskSong(new Uint8Array(readFileSync(f)));
  if (!d) { ok(true, `${f.split('/').pop()}: no song`); continue; }
  const t1 = Q.timeline(d), t2 = Q.timeline(Q.readMidiFile(Q.toMidiFile(d)));
  const k = t => t.events.filter(e => e.kind <= 1).map(e => [e.tick, e.ch, e.kind, e.a, e.b].join()).sort().join(';');
  ok(k(t1) === k(t2), `${f.split('/').pop()}: ${Q.lengthBars(d)} bars, ${t1.events.length} events, through a MIDI file`);
  const raw = new Uint8Array(readFileSync(f)), back = Q.readDiskSong(Q.writeDiskSong(raw, d).bytes);
  ok(JSON.stringify(Q.timeline(back)) === JSON.stringify(t1), `${f.split('/').pop()}: written back into its disk file, the same song`);
}
console.log(failed ? `${failed} FAILED` : 'all ok');
process.exit(failed ? 1 : 0);
