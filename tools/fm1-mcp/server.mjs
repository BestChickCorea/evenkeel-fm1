#!/usr/bin/env node
// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - an MCP server (Model Context Protocol, over stdio) for an FM-1 running Evenkeel FM1 0.9.23 or later:
// an assistant reads the voice or multi being played, finds its settings by name (the FM-1's own panel, dict.wasm),
// changes them (heard at once), undoes, plays notes to hear it by, and stores. Over USB MIDI with the page's protocol
// (web/installer/fm1link.js; the FM-1's page commands 0x70-0x7B).
//   node server.mjs                  the FM-1 on USB MIDI (npm install: @julusian/midi)
//   node server.mjs --sim FM1SIM ... the simulated FM-1 (firmware/tests/fm1sim.c), for tests
// (0.9.26) multis too (list, play, describe, store), the FM-1's own settings (GLO, PLAY, the global rack: Evenkeel FM1
// 0.9.26 or later), redo.
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import * as K from '../../web/installer/fm1link.js';
import { loadDictionary, MODE_ID } from './dict.mjs';
import { REFERENCE, hintFor } from './reference.mjs';
import * as MX from '../../web/installer/mxpresets.js';

const here = fileURLToPath(new URL('.', import.meta.url));
const VERSION = '0.9.30';
const SLOT = k => `${'ABCD'[k >> 4]}${(k & 15) + 1}`;
const BANKS = ['internal', 'preset1', 'preset2'];
/* the voice's and the multi's names, kept beside the panel's settings */
const NAME_ID = 'voice.name', MULTI_NAME_ID = 'multi.name';
const ALIASES = { mode: MODE_ID, 'voice-mode': MODE_ID, 'voice.mode': MODE_ID, name: NAME_ID, 'portamento-time': 'main.time', 'glide-time': 'main.time',
  'portamento-mode': 'pitch-and-volume.portamento', master: 'program-change.master', 'master-volume': 'program-change.master' };
const MEM_NAMES = ['Internal', 'Preset 1', 'Preset 2'];
const atLeast = (v, z) => { const [, y, w] = v.split('.').map(Number); return y > 9 || (y === 9 && w >= z); };
const log = (...a) => process.stderr.write(`[fm1-mcp] ${a.join(' ')}\n`);

/* ------------------------------------------------------------------ the FM-1 */
function linkOver(sendRaw) {
  const queue = [], waiters = [];
  const link = {
    lost: false,
    send: b => sendRaw(Array.from(b)),
    next: ms => queue.length ? Promise.resolve(queue.shift()) : new Promise(res => {
      const w = v => { clearTimeout(t); res(v); };
      const t = setTimeout(() => { const i = waiters.indexOf(w); if (i >= 0) waiters.splice(i, 1); res(null); }, Math.max(ms, 0));
      waiters.push(w);
    }),
    receive(b) { if (b[0] !== 0xF0) return; if (waiters.length) waiters.shift()(b); else queue.push(b); },
  };
  return link;
}
async function openMidi() {
  let midi;
  try { const m = await import('@julusian/midi'); midi = m.default || m; }
  catch { throw new Error('The MIDI package is missing: run "npm install" in tools/fm1-mcp.'); }
  const input = new midi.Input(), output = new midi.Output();
  const find = (port, n) => { for (let i = 0; i < n; i++) if (K.PORT_RE.test(port.getPortName(i))) return i; return -1; };
  const ii = find(input, input.getPortCount()), oi = find(output, output.getPortCount());
  if (ii < 0 || oi < 0) throw new Error('No FM-1 among the MIDI ports: is it plugged in and on? (Close the installer page on Windows: one program at a time.)');
  input.ignoreTypes(false, true, true);
  input.openPort(ii); output.openPort(oi);
  const link = linkOver(b => output.sendMessage(b));
  input.on('message', (dt, m) => link.receive(Uint8Array.from(m)));
  link.name = input.getPortName(ii);
  link.close = () => { input.closePort(); output.closePort(); };
  return link;
}
function openSim(args) {
  const p = spawn(args[0], args.slice(1), { stdio: ['pipe', 'pipe', 'pipe'], env: process.env });
  const link = linkOver(b => { if (b[0] === 0xF0) p.stdin.write(Buffer.from(b).toString('hex').toUpperCase() + '\n'); else link.notes.push(b); });
  link.notes = [];
  let buf = '';
  p.stdout.on('data', d => { buf += d; let i; while ((i = buf.indexOf('\n')) >= 0) { const l = buf.slice(0, i).trim(); buf = buf.slice(i + 1); if (l) link.receive(Uint8Array.from(Buffer.from(l, 'hex'))); } });
  p.stderr.on('data', () => {});
  link.name = 'simulated FM-1';
  link.close = () => p.stdin.end();
  return link;
}
let link = null, fm1 = null;
async function connect() {
  if (link && !link.lost) return link;
  const sim = process.argv.indexOf('--sim');
  link = sim >= 0 ? openSim(process.argv.slice(sim + 1)) : await openMidi();
  try { fm1 = await K.info(link); }
  catch (e) { link.close(); link = null; throw new Error(`The FM-1 didn't answer as Evenkeel FM1 (${e.message})`); }
  const [, y, z] = fm1.version.split('.').map(Number);
  if (y < 9 || (y === 9 && z < 23)) { link.close(); link = null; throw new Error(`The FM-1 runs Evenkeel FM1 ${fm1.version}: 0.9.23 or later is needed (the installer page updates it).`); }
  log('connected:', link.name, 'Evenkeel FM1', fm1.version);
  return link;
}

/* ------------------------------------------------------------------ what's being played, and the changes' undo */
const dict = await loadDictionary(here + 'dict.wasm');
const factory = JSON.parse(readFileSync(here + 'names.json', 'utf8'));
const undo = [], redo = [];   /* [{ kind: 'voice'|'multi'|'settings', at: 'mem/k' ('fm1': the settings), before: Uint8Array, what }] */
async function current() {
  const l = await connect();
  const e = await K.editInfo(l);
  const m = await K.multiInfo(l).catch(() => null);
  return { voice: e, multi: m, playing: e.multi ? 'multi' : 'voice' };
}
async function readVoice() { const r = await K.editRead(await connect()); dict.setVoice(r); return r; }
async function readMulti() { const r = await K.multiRead(await connect()); dict.setMulti(r); return r; }
/* (0.9.26) the FM-1's settings */
async function readSettings() {
  const l = await connect();
  if (!atLeast(fm1.version, 26)) throw new Error(`The FM-1's own settings (PLAY, GLO, the global effects) need Evenkeel FM1 0.9.26 or later; it runs ${fm1.version} (the installer page updates it).`);
  const r = await K.settingsRead(l); dict.setSettings(r); return r;
}
/* the Internal voices' names, for the multis' parts (read once, again after a store) */
let heads = null;
async function internalHeads(again = false) {
  if (heads && !again) return heads;
  const l = await connect(); heads = [];
  for (let k = 0; k < 64; k++) heads.push(await K.readBytes(l, 0, 0x2000 + 1376 * k, 11));
  dict.setInternalHeads(heads);
  return heads;
}
const read = kind => kind === 'multi' ? readMulti() : kind === 'settings' ? readSettings() : readVoice();
const edited = kind => kind === 'multi' ? dict.multi() : kind === 'settings' ? dict.settings() : dict.voice();
const kindOf = c => c.settings ? 'settings' : c.multi ? 'multi' : 'voice';
async function where(kind) { if (kind === 'settings') return 'fm1'; const c = await current(); return kind === 'multi' ? `${c.multi.mem}/${c.multi.k}` : `${c.voice.mem}/${c.voice.k}`; }
const nameOf = (b, from, n) => String.fromCharCode(...b.subarray(from, from + n)).replace(/[^\x20-\x7e]/g, ' ').trim();
/* the bytes that changed, written as runs (the voice: from byte 1; byte 0, its mode, isn't written here) */
async function writeDiff(kind, before, after) {
  const l = await connect(), runs = [];
  if (kind === 'voice' && before[0] !== after[0]) {
    /* another mode: the whole voice in (page command 0x7B ops 5 and 6, the audition's: the mode too), played */
    await K.editAudition(l, after);
    return after.length;
  }
  for (let i = kind === 'multi' ? 0 : 1; i < after.length; i++) {      /* (the settings: not their mark, byte 0) */
    if (before[i] === after[i]) continue;
    let j = i; while (j + 1 < after.length && (after[j + 1] !== before[j + 1] || (j + 2 < after.length && after[j + 2] !== before[j + 2]))) j++;
    runs.push([i, j + 1 - i]); i = j;
  }
  for (const [o, n] of runs) {
    if (kind === 'voice') await K.editWrite(l, o, after.subarray(o, o + n));
    else if (kind === 'settings') await K.settingsWrite(l, o, after.subarray(o, o + n));
    else await K.multiWrite(l, o, after.subarray(o, o + n));
  }
  return runs.reduce((a, [, n]) => a + n, 0);
}
let playingMulti = false;
function scopeOf(a) {
  if (a.settings) return { settings: true, playingMulti };
  if (a.multi) return { multi: true, part: a.part || 1 };
  const el = a.element === undefined || a.element === 'common' || a.element === 0 ? 'common' : Number(a.element);
  return { element: el, operator: a.operator, key: a.key };
}

/* ------------------------------------------------------------------ the tools */
const SCOPE_PROPS = {
  element: { type: ['integer', 'string'], description: '"common" (default) or the element 1-4' },
  operator: { type: 'integer', minimum: 1, maximum: 6, description: 'An FM element\'s operator, 1-6 (default 1)' },
  key: { type: 'integer', minimum: 36, maximum: 96, description: 'A drum set\'s key (MIDI note 36-96)' },
  multi: { type: 'boolean', description: 'The multi\'s settings instead (its parts and effects)' },
  part: { type: 'integer', minimum: 1, maximum: 16, description: 'With multi: the part (default 1)' },
  settings: { type: 'boolean', description: 'The FM-1\'s own settings instead (not a voice\'s): GLO (velocity curve, MIDI, master volume, effects quality), PLAY (on, kind, tempo, rate, gate, the arpeggio, Turing, Markov, chords), the global effects rack' } };
const RO = { readOnlyHint: true, openWorldHint: false };
const TOOLS = [
  { name: 'fm1_status', title: 'What the FM-1 is playing',
    description: 'The FM-1: its firmware, whether it plays a voice (voice mode) or a multi (multi mode) and which (memory, slot, name, mode, elements, edited or not), what PLAY is doing, how busy it is, and what Undo and Redo would do. Call this first.',
    inputSchema: { type: 'object', properties: {} }, annotations: RO },
  { name: 'describe_voice', title: 'The voice, in words',
    description: 'The voice being played or edited, summed up: its mode and elements (an FM element\'s algorithm and its operators\' frequencies and levels; a sample element\'s source and wave), each element\'s level, key range, filters, envelope and vibrato, portamento, and the effects. Use list_parameters for every setting.',
    inputSchema: { type: 'object', properties: {} }, annotations: RO },
  { name: 'describe_multi', title: 'The multi, in words',
    description: 'The multi being played (or the one multi mode would play): its name, each part\'s voice (an Internal slot and its name), volume, pan, tune and note shift (parts off left out), and its effects.',
    inputSchema: { type: 'object', properties: {} }, annotations: RO },
  { name: 'list_parameters', title: 'Settings with ids, values and ranges',
    description: 'Settings as the FM-1\'s panel has them: id, page, name, value (the number to set), what it reads as (real units), range, choices for a list. Scope: the voice being played (element "common": volume, portamento, controllers, pitch, effects; a drum set\'s keys with key; or 1-4, with operator 1-6 for an FM element\'s operators); multi true for the multi (part 1-16); settings true for the FM-1\'s own settings (PLAY, GLO, the global effects). Filter with page and/or search words.',
    inputSchema: { type: 'object', properties: { ...SCOPE_PROPS,
      page: { type: 'string', description: 'Part of a page\'s name: "Envelope", "Filter 1", "Oscillator", "Effects", "LFO", "Play"' },
      search: { type: 'string', description: 'Words in the id or name (all of them): "cutoff", "rate", "level", "tempo"' },
      choices: { type: 'boolean', description: 'Each list setting\'s choices too (default true)' } } },
    annotations: RO },
  { name: 'set_parameters', title: 'Change settings (heard at once)',
    description: 'Changes settings as turning the FM-1\'s knobs does: heard at once (some on the next note); the voice\'s and the multi\'s changes not stored until store_voice or store_multi; the FM-1\'s own settings (settings true) kept by the FM-1 as when changed on its panel. The voice\'s mode ("mode") is applied first and remakes the elements; the voice\'s name is "name" (10 characters), the multi\'s "multi.name" (20); portamento time is "portamento-time". Each change: id (from list_parameters), its scope (element, operator, key; or multi and part; or settings) and value (a number within the range, or a choice\'s text). One call changes one thing: the voice, the multi or the settings. All the changes are one undo step. Returns each setting before and after.',
    inputSchema: { type: 'object', properties: {
      changes: { type: 'array', minItems: 1, items: { type: 'object', properties: {
        id: { type: 'string' }, element: { type: ['integer', 'string'] }, operator: { type: 'integer', minimum: 1, maximum: 6 },
        key: { type: 'integer', minimum: 36, maximum: 96 }, multi: { type: 'boolean' }, part: { type: 'integer', minimum: 1, maximum: 16 },
        settings: { type: 'boolean' }, value: { type: ['integer', 'string'] } }, required: ['id', 'value'] } },
      description: { type: 'string', description: 'A few words for the undo (e.g. "darker: lower cutoff")' } }, required: ['changes'] },
    annotations: { readOnlyHint: false, destructiveHint: false, idempotentHint: true, openWorldHint: false } },
  { name: 'undo', title: 'Undo the last change',
    description: 'Puts back what the last set_parameters changed (on the voice or multi it changed, if it\'s still the one being played; or the settings).',
    inputSchema: { type: 'object', properties: {} }, annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'redo', title: 'Redo what was undone',
    description: 'Makes again the change the last undo put back.',
    inputSchema: { type: 'object', properties: {} }, annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'play_notes', title: 'Play notes on the FM-1',
    description: 'Plays notes on the FM-1 so the person hears the sound (you can\'t: ask them how it sounds). Notes as MIDI numbers (60 middle C) or names (C4, F#3); together as a chord unless arpeggio_ms is set; legato makes each note last until the next one starts (for glides and mono leads). In a multi, channel is the part.',
    inputSchema: { type: 'object', properties: {
      notes: { type: 'array', minItems: 1, maxItems: 32, items: { type: ['integer', 'string'] } },
      velocity: { type: 'integer', minimum: 1, maximum: 127, description: 'Default 100' },
      duration_ms: { type: 'integer', minimum: 50, maximum: 10000, description: 'How long each note is held (default 800; with legato, the last note\'s)' },
      arpeggio_ms: { type: 'integer', minimum: 0, maximum: 2000, description: 'The gap between notes\' starts (default 0: a chord)' },
      legato: { type: 'boolean', description: 'With arpeggio_ms: each note held until just after the next starts (default false)' },
      channel: { type: 'integer', minimum: 1, maximum: 16, description: 'MIDI channel (default 1; in a multi: the part)' } }, required: ['notes'] },
    annotations: RO },
  { name: 'list_voices', title: 'The voices in a memory',
    description: 'The voices in a memory by slot (A1-D16) and name: internal (the person\'s own, read from the FM-1), preset1, preset2 (the factory voices).',
    inputSchema: { type: 'object', properties: { bank: { type: 'string', enum: BANKS, description: 'Default internal' } } }, annotations: RO },
  { name: 'select_voice', title: 'Play a voice (voice mode)',
    description: 'The FM-1 plays (and the tools edit) a voice: bank and slot (A1-D16). From multi mode it goes back to voice mode. Changes not stored to the voice before are lost: say so first if fm1_status shows it edited. (The same slot again drops unstored changes.)',
    inputSchema: { type: 'object', properties: { bank: { type: 'string', enum: BANKS }, slot: { type: 'string', description: 'A1-D16' } }, required: ['bank', 'slot'] },
    annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'store_voice', title: 'Store the voice in an Internal slot',
    description: 'Stores the voice being played, with its changes, in an Internal slot (A1-D16), replacing the voice there; optionally with a new name (10 characters). Only when the person asks: list_voices first and say which voice will be replaced.',
    inputSchema: { type: 'object', properties: { slot: { type: 'string', description: 'A1-D16 (Internal)' }, name: { type: 'string', maxLength: 10 } }, required: ['slot'] },
    annotations: { readOnlyHint: false, destructiveHint: true, idempotentHint: false, openWorldHint: false } },
  { name: 'list_multis', title: 'The multis in a memory',
    description: 'The multis in a memory, 1-16, by name: internal (the person\'s own), preset1, preset2 (the factory ones).',
    inputSchema: { type: 'object', properties: { bank: { type: 'string', enum: BANKS, description: 'Default internal' } } }, annotations: RO },
  { name: 'select_multi', title: 'Play a multi (multi mode)',
    description: 'The FM-1 plays a multi (multi mode): 16 parts, part n on MIDI channel n, each an Internal voice. bank and number (1-16). Unstored changes to the multi before are lost (fm1_status shows them). select_voice goes back to voice mode.',
    inputSchema: { type: 'object', properties: { bank: { type: 'string', enum: BANKS }, number: { type: 'integer', minimum: 1, maximum: 16 } }, required: ['bank', 'number'] },
    annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'store_multi', title: 'Store the multi in an Internal multi',
    description: 'Stores the multi being played, with its changes, as Internal multi 1-16, replacing the one there; optionally with a new name (20 characters). Only when the person asks: list_multis first and say which will be replaced.',
    inputSchema: { type: 'object', properties: { number: { type: 'integer', minimum: 1, maximum: 16 }, name: { type: 'string', maxLength: 20 } }, required: ['number'] },
    annotations: { readOnlyHint: false, destructiveHint: true, idempotentHint: false, openWorldHint: false } },
  { name: 'mod_matrix', title: 'The voice\'s mod matrix: ready-made, random or cleared',
    description: 'The voice\'s mod matrix (Evenkeel FM1 0.9.27 or later): 4 routes from a source (LFOs, envelopes, velocity, key, wheels, aftertouch, random, 2 tempo LFOs, 2 step lanes on the beat) to a destination (pitch, operator level, cutoff, resonance, level, pan, LFO speed, vibrato, tremolo). preset: one of the ready-made ones by name (reference topic "matrix" lists them); random: a random one (wildness 0 gentle, 1 bold, 2 unhinged); clear: nothing routed. One undo step, heard at once, not stored. Each route, LFO and lane step is also a setting (list_parameters search "route", "lane", "tempo").',
    inputSchema: { type: 'object', properties: { preset: { type: 'string' }, random: { type: 'integer', minimum: 0, maximum: 2 }, clear: { type: 'boolean' } } },
    annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'reference', title: 'How the FM-1\'s settings shape a sound',
    description: 'Background for sound design on the FM-1 (an SY77-style synth): topics "voice" (modes, elements, the common settings), "fm" (algorithms, operators, frequencies, levels, feedback), "envelopes" (rates, levels, what higher means), "filters", "samples" (sample elements, waves, model engines), "effects", "multi" (parts, channels, voice and multi mode), "play" (PLAY: arpeggio, Turing, Markov, chords), "recipes" (how to get common sounds and changes).',
    inputSchema: { type: 'object', properties: { topic: { type: 'string', enum: Object.keys(REFERENCE) } }, required: ['topic'] },
    annotations: RO },
];
const INSTRUCTIONS = `This server edits the sound of a Yamaha-SY77-style FM synth, an M-VAVE FM-1 running Evenkeel FM1, live over USB.
- Start with fm1_status, then describe_voice (or describe_multi in multi mode). Find settings with list_parameters (narrow it with page or search) before changing them: every setting has an id, a range and what it reads as.
- Three things can be changed: the voice being played (voice mode), the multi (multi true: its parts and effects), and the FM-1's own settings (settings true: PLAY's arpeggiator, Turing machine, Markov, chords and tempo; master volume; velocity curve; the global effects). select_voice and select_multi switch between voice and multi mode.
- The voice's mode (voice-mode.voice-mode, or "mode": 1-4 FM or sample elements, mono or poly, or a drum set) remakes its elements: change it first, on its own or as the first change, then list the elements again.
- Change settings with set_parameters, several at once, in the numbers list_parameters gives (or a choice's text). Each call is one undo step (undo, redo); nothing is stored until store_voice or store_multi, which replace what's there: only when the person asks.
- You can't hear the FM-1. After a change, play_notes and ask the person how it sounds; describe what you changed in plain words and musical terms. For leads with portamento use legato; for PLAY hold notes a few seconds.
- Read reference (topics: voice, fm, envelopes, filters, samples, effects, multi, play, recipes) for how the settings shape a sound. Envelope rates: higher is faster.
- A voice can have a mod matrix (0.9.27): 4 routes, 2 tempo LFOs and 2 16-step lanes on PLAY's tempo or MIDI clock. Its settings are among the voice's common ones (ids mod-route-1.source ... , tempo-lfos..., lane-a..., lane-a-steps.step-1 ...); mod_matrix puts in a ready-made one (reference topic "matrix").
- Voices are named by memory and slot (Internal A1-D16, Preset 1, Preset 2), elements 1-4 and operators 1-6; multis by memory and number 1-16.`;

const slotName = (mem, k) => `${MEM_NAMES[mem] || 'memory ' + mem} ${SLOT(k)}`;
async function call(name, a) {
  switch (name) {
    case 'fm1_status': {
      const c = await current(), r = await readVoice(), l = await K.load(link).catch(() => null);
      const v = c.voice, lines = [`Evenkeel FM1 ${fm1.version} on ${link.name}.`];
      playingMulti = !!v.multi;
      const voiceLine = `${slotName(v.mem, v.k)} "${nameOf(r, 1, 10)}", ${dict.modeName(dict.mode())}, ${dict.elements()} element${dict.elements() === 1 ? '' : 's'}${v.edited ? ', edited (not stored)' : ''}`;
      if (v.multi && c.multi) {
        const m = await readMulti();
        lines.push(`Multi mode: ${MEM_NAMES[c.multi.mem]} multi ${c.multi.k + 1} "${nameOf(m, 0, 20)}"${c.multi.edited ? ', edited (not stored)' : ''}. Part n plays MIDI channel n; describe_multi for its parts. (A voice's changes aren't heard in multi mode: select_voice goes back to voice mode.)`);
        lines.push(`The voice the editor holds: ${voiceLine}.`);
      } else {
        lines.push(`Voice mode: ${voiceLine}.`);
        if (c.multi) lines.push(`Multi mode would play ${MEM_NAMES[c.multi.mem]} multi ${c.multi.k + 1} (select_multi).`);
      }
      if (atLeast(fm1.version, 26)) {
        const st = await readSettings(), set = dict.list({ settings: true, playingMulti }), g = id => (set.find(p => p.id === id) || {}).text;
        lines.push(`PLAY: ${g('play.on') === 'On' ? `on, ${g('play.kind')}` : `off (kind ${g('play.kind')})`}, ${g('play.tempo')}, ${g('play.rate')}. Master ${g('program-change.master')}; effects from ${g('effects.effects-from')}.`);
        void st;
      } else lines.push(`(The FM-1's own settings, PLAY among them, can be changed from 0.9.26 on.)`);
      if (l) lines.push(`Busy: ${l.peak}% of the processor lately; voices in use ${l.fm} FM, ${l.wm} sample, of ${l.limitFm} and ${l.limitWm}.`);
      lines.push(undo.length ? `Undo would put back: ${undo[undo.length - 1].what}.` : 'Nothing to undo.');
      if (redo.length) lines.push(`Redo would make again: ${redo[redo.length - 1].what}.`);
      return lines.join('\n');
    }
    case 'describe_voice': {
      const r = await readVoice(), out = [];
      out.push(`"${nameOf(r, 1, 10)}": ${dict.modeName(dict.mode())}.`);
      const common = dict.list({ element: 'common' }), cg = id => (common.find(p => p.id === id) || {}).text;
      out.push(`Common: Volume ${cg('main.volume')}, Portamento ${cg('pitch-and-volume.portamento')} (time ${cg('main.time')}), Wheel range ${cg('main.wheel-range')}, Random pitch ${cg('pitch-and-volume.random-pitch')}.`);
      out.push(`Effects: ${common.filter(p => /^effects\./.test(p.id) && /mode|type|balance|level/i.test(p.name)).map(p => `${p.name} ${p.text}`).join(', ')}.`);
      if (atLeast(fm1.version, 27) && MX.mxAt(r) >= 0) out.push(MX.mxDescribe(r));
      for (let e = 1; e <= dict.elements(); e++) {
        const el = dict.list({ element: e }), g = id => (el.find(p => p.id === id) || {}).text;
        let s = `Element ${e} (${dict.isFm(e) ? 'FM' : 'sample'}): level ${g('element.level')}, notes ${g('element.lowest-note')}-${g('element.highest-note')}, note shift ${g('element.note-shift')}, detune ${g('element.detune')}`;
        if (dict.isFm(e)) {
          s += `, algorithm ${g('algorithm-and-inputs.algorithm')}. Operators:`;
          for (let o = 1; o <= 6; o++) {
            const op = dict.list({ element: e, operator: o }), h = id => (op.find(p => p.id === id) || {}).text;
            s += ` ${o}: ${h('oscillator.coarse')}${h('oscillator.frequency') === 'Fixed' ? ' (fixed)' : ''} level ${h('output-level-and-scaling.output-level')} env ${['rate-1', 'rate-2', 'rate-3', 'rate-4'].map(x => h('envelope.' + x)).join('/')};`;
          }
        } else s += `, source ${g('source.source')}, wave ${g('source.wave')}; envelope rates ${['rate-1-hold', 'rate-2', 'rate-3', 'rate-4'].map(x => g('envelope.' + x) || '').filter(Boolean).join('/')}, release ${g('envelope.release')}.`;
        s += ` Filters: 1 ${g('filter-1.type')} ${g('filter-1.cutoff')}, 2 ${g('filter-2.type')} ${g('filter-2.cutoff')}, resonance ${g('resonance-and-sensitivity.resonance')}.`;
        const vib = g('lfo.pitch-depth');
        if (vib && vib !== '0') s += ` Vibrato: depth ${vib}, ${g('lfo.speed')}, delay ${g('lfo.delay')}.`;
        out.push(s);
      }
      return out.join('\n');
    }
    case 'describe_multi': {
      const c = await current(); await internalHeads(); const m = await readMulti();
      const out = [`${MEM_NAMES[c.multi.mem]} multi ${c.multi.k + 1} "${nameOf(m, 0, 20)}"${c.multi.edited ? ' (edited, not stored)' : ''}${c.voice.multi ? '' : ' (not playing: the FM-1 is in voice mode; select_multi plays it)'}.`];
      let on = 0;
      for (let p = 1; p <= 16; p++) {
        const ps = dict.list({ multi: true, part: p }), g = id => ps.find(q => q.id === id);
        const v = g('main.voice');
        if (!v || v.value < 0) continue;
        on++;
        out.push(`Part ${p} (channel ${p}): ${v.text}, volume ${g('main.volume').text}, pan ${g('multi-parts.pan').text}, tune ${g('multi-parts.tune').text}, note shift ${g('multi-parts.note-shift').text}, outputs ${g('multi-parts.outputs').text}.`);
      }
      if (!on) out.push('Every part is off.');
      const fx = dict.list({ multi: true, part: 1 }).filter(p => /^multi-effects\./.test(p.id) && /mode|type|balance|level/i.test(p.name));
      out.push(`Effects: ${fx.map(p => `${p.name} ${p.text}`).join(', ')}.`);
      return out.join('\n');
    }
    case 'list_parameters': {
      const scope = scopeOf(a);
      if (scope.settings) { const c = await current(); playingMulti = !!c.voice.multi; scope.playingMulti = playingMulti; await readSettings(); }
      else if (scope.multi) { await internalHeads(); await readMulti(); } else await readVoice();
      let ps = dict.list(scope, { choices: a.choices !== false });
      if (scope.multi) ps.unshift({ id: MULTI_NAME_ID, page: 'Multi', name: 'Name', value: JSON.stringify(nameOf(dict.multi(), 0, 20)), text: '20 characters', min: 0, max: 0, isName: true });
      else if (!scope.settings && scope.element === 'common' && !scope.key) ps.splice(1, 0, { id: NAME_ID, page: 'Voice', name: 'Name', value: JSON.stringify(nameOf(dict.voice(), 1, 10)), text: '10 characters', min: 0, max: 0, isName: true });
      if (a.page) ps = ps.filter(p => `${p.page}${p.uses ? ' play' : ''}`.toLowerCase().includes(String(a.page).toLowerCase()));
      if (a.search) { const w = String(a.search).toLowerCase().split(/\s+/).filter(Boolean); ps = ps.filter(p => w.every(x => (p.id + ' ' + p.name + ' ' + p.page).toLowerCase().includes(x))); }
      if (!ps.length) return 'No settings match here. (Without page or search, list_parameters gives them all for the scope.)';
      const head = scope.settings ? 'The FM-1\'s own settings' : scope.multi ? `The multi, part ${scope.part}` : scope.element === 'common' ? (scope.key ? `The drum set's key ${scope.key}` : 'The voice\'s common settings') : `Element ${scope.element}${dict.isFm(scope.element) ? `, operator ${scope.operator || 1}` : ''}`;
      const rows = ps.map(p => {
        if (p.isName) return `${p.id}: Name = ${p.value} (text, up to ${p.id === NAME_ID ? 10 : 20} characters)`;
        let s = `${p.id}: ${p.name} = ${p.value}`;
        if (String(p.value) !== p.text) s += ` (${p.text})`;
        if (p.id === MODE_ID) s += ' (changing it remakes the elements: kinds the new mode keeps stay, new ones come from the factory voices; do it first, then list the elements again)';
        if (p.id === 'main.time') s += ' (portamento time)';
        if (p.id === 'main.voice') s += ' (an Internal voice 0-63 = A1-D16, -1 off)';
        if (p.uses) s += ` {PLAY kinds: ${p.uses}}`;
        s += p.choices ? ` choices: ${p.choices.map((c, i) => `${p.min + i} ${c}`).join(', ')}` : ` [${p.min}..${p.max}]`;
        const h = hintFor(p.page, p.name);
        return h ? `${s}  - ${h}` : s;
      });
      return `${head}: ${ps.length} settings.\n${rows.join('\n')}`;
    }
    case 'set_parameters': {
      const changes = a.changes || [];
      const kind = kindOf(changes[0] || {});
      if (changes.some(c => kindOf(c) !== kind)) throw new Error('The voice\'s, the multi\'s and the FM-1\'s own settings in separate calls, please.');
      const playing = await current();
      playingMulti = !!playing.voice.multi;
      if (kind === 'voice' && playing.voice.multi) throw new Error('The FM-1 plays a multi: a voice\'s changes wouldn\'t be heard. Change the multi\'s settings (multi true), or select_voice to play a voice.');
      if (kind === 'multi') await internalHeads();
      const before = await read(kind), done = [];
      /* the voice's mode first (it remakes the elements the other changes are on), then in the order given */
      const ordered = changes.map(c => ({ ...c, id: ALIASES[c.id] || c.id })).sort((x, y) => (y.id === MODE_ID) - (x.id === MODE_ID));
      for (const c of ordered) {
        if (c.id === NAME_ID || c.id === MULTI_NAME_ID) {
          if (kind === 'settings') throw new Error('The settings have no name.');
          const len = kind === 'voice' ? 10 : 20, at = kind === 'voice' ? 1 : 0, b = edited(kind);
          const was = nameOf(b, at, len), nm = String(c.value).replace(/[^\x20-\x7e]/g, ' ').padEnd(len).slice(0, len);
          b.set(Uint8Array.from(nm, ch => ch.charCodeAt(0)), at);
          if (kind === 'multi') dict.setMulti(b); else dict.setVoice(b);
          done.push({ page: 'Name', name: 'Name', before: { text: `"${was}"` }, after: { text: `"${nm.trim()}"` } });
          continue;
        }
        done.push(dict.set({ ...scopeOf(c), playingMulti }, c.id, c.value));
      }
      const after = edited(kind);
      const n = await writeDiff(kind, before, after);
      undo.push({ kind, at: await where(kind), before, what: a.description || done.map(d => d.name).join(', ') });
      if (undo.length > 50) undo.shift();
      redo.length = 0;
      return done.map(d => `${d.page}, ${d.name}: ${d.before.text} -> ${d.after.text}${d.clamped ? ' (as far as it goes)' : ''}`).join('\n') + (n ? '' : '\n(Nothing changed: it was already so.)');
    }
    case 'undo': case 'redo': {
      const from = name === 'undo' ? undo : redo, to = name === 'undo' ? redo : undo;
      const u = from.pop();
      if (!u) return name === 'undo' ? 'Nothing to undo.' : 'Nothing to redo.';
      if ((await where(u.kind)) !== u.at) { from.push(u); return `The FM-1 plays another ${u.kind} now: "${u.what}" can't be ${name}ne there.`; }
      const now = await read(u.kind);
      await writeDiff(u.kind, now, u.before);    /* (another mode: the whole voice back) */
      if (u.kind === 'multi') dict.setMulti(u.before); else if (u.kind === 'settings') dict.setSettings(u.before); else dict.setVoice(u.before);
      to.push({ ...u, before: now });
      return `${name === 'undo' ? 'Undone' : 'Redone'}: ${u.what}.`;
    }
    case 'play_notes': {
      const l = await connect();
      const notes = a.notes.map(n => typeof n === 'number' ? n : noteNumber(n));
      const vel = a.velocity || 100, dur = a.duration_ms || 800, gap = a.arpeggio_ms || 0, ch = ((a.channel || 1) - 1) & 15;
      const legato = !!a.legato && gap > 0, wait = ms => new Promise(r => setTimeout(r, ms));
      if (legato) {
        /* each note on, then the one before off a moment after: a held line (glides with portamento) */
        for (let i = 0; i < notes.length; i++) {
          l.send([0x90 | ch, notes[i] & 127, vel]);
          if (i) { await wait(25); l.send([0x80 | ch, notes[i - 1] & 127, 0]); }
          await wait(i < notes.length - 1 ? Math.max(0, gap - (i ? 25 : 0)) : dur);
        }
        l.send([0x80 | ch, notes[notes.length - 1] & 127, 0]);
      } else {
        notes.forEach((n, i) => setTimeout(() => l.send([0x90 | ch, n & 127, vel]), i * gap));
        await wait((notes.length - 1) * gap + dur);
        notes.forEach(n => l.send([0x80 | ch, n & 127, 0]));
      }
      return `Played ${notes.join(' ')}${legato ? ' legato' : ''} on channel ${ch + 1}. Ask the person how it sounds.`;
    }
    case 'list_voices': {
      const bank = a.bank || 'internal';
      const names = bank === 'internal' ? (await internalHeads(true)).map(b => b[0] === 0xFF ? '(empty)' : nameOf(b, 1, 10)) : factory[bank];
      if (!names) throw new Error('bank: internal, preset1 or preset2.');
      return names.map((n, k) => `${SLOT(k)} ${n}`).join('\n');
    }
    case 'list_multis': {
      const bank = a.bank || 'internal';
      let names;
      if (bank === 'internal') {
        const l = await connect(); names = [];
        for (let k = 0; k < 16; k++) { const b = await K.readBytes(l, 0, 0x1000 + 170 * k, 20); names.push(b[0] === 0xFF ? '(empty)' : nameOf(b, 0, 20) || '(no name)'); }
      } else names = factory[bank + 'Multis'];
      if (!names) throw new Error('bank: internal, preset1 or preset2.');
      return names.map((n, k) => `${k + 1} ${n}`).join('\n') + (bank === 'internal' ? '' : '\n(Factory multis play Internal voices by slot: their parts sound as the Internal voices there.)');
    }
    case 'select_voice': {
      const mem = BANKS.indexOf(a.bank), k = slotNumber(a.slot);
      if (mem < 0) throw new Error('bank: internal, preset1 or preset2.');
      const was = await current();
      await K.editSelect(await connect(), mem, k);
      playingMulti = false;
      const r = await readVoice();
      return `${was.voice.multi ? 'Voice mode again. ' : ''}The FM-1 plays ${slotName(mem, k)} "${nameOf(r, 1, 10)}" (${dict.modeName(dict.mode())}).`;
    }
    case 'select_multi': {
      const mem = BANKS.indexOf(a.bank), k = Math.round(Number(a.number)) - 1;
      if (mem < 0) throw new Error('bank: internal, preset1 or preset2.');
      if (!(k >= 0 && k < 16)) throw new Error('number: 1-16.');
      await K.multiSelect(await connect(), mem, k);
      playingMulti = true;
      return 'Multi mode.\n' + await call('describe_multi', {});
    }
    case 'store_voice': {
      const k = slotNumber(a.slot), l = await connect();
      if (a.name != null) {
        const nm = String(a.name).replace(/[^\x20-\x7e]/g, ' ').padEnd(10).slice(0, 10);
        await K.editWrite(l, 1, Uint8Array.from(nm, ch => ch.charCodeAt(0)));
      }
      await K.editStore(l, k);
      const r = await readVoice();
      for (const s of [undo, redo]) for (let i = s.length - 1; i >= 0; i--) if (s[i].kind === 'voice') s.splice(i, 1);
      heads = null;
      return `Stored as Internal ${SLOT(k)} "${nameOf(r, 1, 10)}".`;
    }
    case 'store_multi': {
      const k = Math.round(Number(a.number)) - 1, l = await connect();
      if (!(k >= 0 && k < 16)) throw new Error('number: 1-16.');
      if (a.name != null) {
        const nm = String(a.name).replace(/[^\x20-\x7e]/g, ' ').padEnd(20).slice(0, 20);
        await K.multiWrite(l, 0, Uint8Array.from(nm, ch => ch.charCodeAt(0)));
      }
      await K.multiStore(l, k);
      const m = await readMulti();
      for (const s of [undo, redo]) for (let i = s.length - 1; i >= 0; i--) if (s[i].kind === 'multi') s.splice(i, 1);
      return `Stored as Internal multi ${k + 1} "${nameOf(m, 0, 20)}".`;
    }
    case 'mod_matrix': {
      await connect();
      if (!atLeast(fm1.version, 27)) throw new Error(`The mod matrix needs Evenkeel FM1 0.9.27 or later; it runs ${fm1.version}.`);
      const c = await current();
      if (c.voice.multi) throw new Error('The FM-1 plays a multi: select_voice first (the matrix is a voice\'s).');
      const before = await readVoice(), after = Uint8Array.from(before);
      if (MX.mxAt(after) < 0) throw new Error('A drum set has no mod matrix.');
      let what;
      if (a.clear) { MX.mxClear(after); what = 'the mod matrix cleared'; }
      else if (a.preset != null) { const p = MX.mxPreset(a.preset); if (!p) throw new Error(`No ready-made matrix "${a.preset}": ${MX.MX_PRESETS.map(x => x.name).join(', ')}.`); MX.mxWrite(after, p); what = `the mod matrix "${p.name}"`; }
      else if (a.random != null) { MX.mxWrite(after, MX.mxRandom(Date.now(), a.random)); what = 'a random mod matrix'; }
      else return MX.mxDescribe(before);
      await writeDiff('voice', before, after);
      dict.setVoice(after);
      undo.push({ kind: 'voice', at: await where('voice'), before, what }); if (undo.length > 50) undo.shift(); redo.length = 0;
      return `${what[0].toUpperCase()}${what.slice(1)}.\n${MX.mxDescribe(after)}${after[0] === 2 ? '\n(A 4FM mono voice: no step lanes.)' : ''}`;
    }
    case 'reference': return REFERENCE[a.topic] || `Topics: ${Object.keys(REFERENCE).join(', ')}.`;
    default: throw new Error(`No tool ${name}.`);
  }
}
function slotNumber(s) {
  const m = /^([A-Da-d])\s*(\d{1,2})$/.exec(String(s).trim());
  if (!m || +m[2] < 1 || +m[2] > 16) throw new Error('slot: A1-D16.');
  return 'ABCD'.indexOf(m[1].toUpperCase()) * 16 + (+m[2] - 1);
}
function noteNumber(s) {
  const m = /^([A-Ga-g])([#b]?)(-?\d)$/.exec(String(s).trim());
  if (!m) { const n = Number(s); if (Number.isInteger(n)) return n; throw new Error(`"${s}" isn't a note (C4, F#3 or 60).`); }
  return 12 * (+m[3] + 1) + [9, 11, 0, 2, 4, 5, 7]['ABCDEFG'.indexOf(m[1].toUpperCase())] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0);
}

/* ------------------------------------------------------------------ MCP over stdio (JSON-RPC 2.0, a message a line) */
const send = m => process.stdout.write(JSON.stringify(m) + '\n');
let chain = Promise.resolve();
async function handle(msg) {
  const { id, method, params = {} } = msg;
  const reply = result => id !== undefined && send({ jsonrpc: '2.0', id, result });
  const fail = (code, message) => id !== undefined && send({ jsonrpc: '2.0', id, error: { code, message } });
  switch (method) {
    case 'initialize':
      return reply({ protocolVersion: params.protocolVersion || '2025-06-18', capabilities: { tools: { listChanged: false } },
        serverInfo: { name: 'evenkeel-fm1', title: 'Evenkeel FM1', version: VERSION }, instructions: INSTRUCTIONS });
    case 'ping': return reply({});
    case 'tools/list': return reply({ tools: TOOLS });
    case 'tools/call': {
      try { return reply({ content: [{ type: 'text', text: await call(params.name, params.arguments || {}) }] }); }
      catch (e) { if (link && /did not answer/.test(e.message)) { try { link.close(); } catch {} link = null; } return reply({ content: [{ type: 'text', text: e.message }], isError: true }); }
    }
    default:
      if (method && method.startsWith('notifications/')) return;
      return fail(-32601, `Unknown method ${method}`);
  }
}
let inBuf = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', d => {
  inBuf += d;
  let i;
  while ((i = inBuf.indexOf('\n')) >= 0) {
    const line = inBuf.slice(0, i).trim(); inBuf = inBuf.slice(i + 1);
    if (!line) continue;
    let msg; try { msg = JSON.parse(line); } catch { send({ jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }); continue; }
    chain = chain.then(() => handle(msg)).catch(e => log('error', e.stack));    /* (one at a time: the FM-1 answers in turn) */
  }
});
process.stdin.on('end', () => { chain.then(() => { if (link) link.close(); process.exit(0); }); });
