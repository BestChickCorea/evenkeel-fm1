#!/usr/bin/env node
// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - an MCP server (Model Context Protocol, over stdio) for an FM-1 running Evenkeel FM1 0.9.23 or later:
// an assistant reads the voice or multi being played, finds its settings by name (the FM-1's own panel, dict.wasm),
// changes them (heard at once), undoes, plays notes to hear it by, and stores. Over USB MIDI with the page's protocol
// (web/installer/fm1link.js; the FM-1's page commands 0x70-0x7B).
//   node server.mjs                  the FM-1 on USB MIDI (npm install: @julusian/midi)
//   node server.mjs --sim FM1SIM ... the simulated FM-1 (firmware/tests/fm1sim.c), for tests
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import * as K from '../../web/installer/fm1link.js';
import { loadDictionary, MODE_ID } from './dict.mjs';
import { REFERENCE, hintFor } from './reference.mjs';

const here = fileURLToPath(new URL('.', import.meta.url));
const VERSION = '0.9.26';
const SLOT = k => `${'ABCD'[k >> 4]}${(k & 15) + 1}`;
const BANKS = ['internal', 'preset1', 'preset2'];
/* the voice's and the multi's names, kept beside the panel's settings */
const NAME_ID = 'voice.name', MULTI_NAME_ID = 'multi.name';
const ALIASES = { mode: MODE_ID, 'voice-mode': MODE_ID, 'voice.mode': MODE_ID, name: NAME_ID };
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
const undo = [];               /* [{ kind: 'voice'|'multi', at: 'mem/k', before: Uint8Array, what }] */
async function current() {
  const l = await connect();
  const e = await K.editInfo(l);
  const m = await K.multiInfo(l).catch(() => null);
  return { voice: e, multi: m, playing: e.multi ? 'multi' : 'voice' };
}
async function readVoice() { const r = await K.editRead(await connect()); dict.setVoice(r); return r; }
async function readMulti() { const r = await K.multiRead(await connect()); dict.setMulti(r); return r; }
const nameOf = (b, from, n) => String.fromCharCode(...b.subarray(from, from + n)).replace(/[^\x20-\x7e]/g, ' ').trim();
/* the bytes that changed, written as runs (the voice: from byte 1; byte 0, its mode, isn't written here) */
async function writeDiff(kind, before, after) {
  const l = await connect(), runs = [];
  if (kind === 'voice' && before[0] !== after[0]) {
    /* another mode: the whole voice in (page command 0x7B ops 5 and 6, the audition's: the mode too), played */
    await K.editAudition(l, after);
    return after.length;
  }
  for (let i = kind === 'voice' ? 1 : 0; i < after.length; i++) {
    if (before[i] === after[i]) continue;
    let j = i; while (j + 1 < after.length && (after[j + 1] !== before[j + 1] || (j + 2 < after.length && after[j + 2] !== before[j + 2]))) j++;
    runs.push([i, j + 1 - i]); i = j;
  }
  for (const [o, n] of runs) {
    if (kind === 'voice') await K.editWrite(l, o, after.subarray(o, o + n));
    else await K.multiWrite(l, o, after.subarray(o, o + n));
  }
  return runs.reduce((a, [, n]) => a + n, 0);
}
function scopeOf(a) {
  if (a.multi) return { multi: true, part: a.part || 1 };
  const el = a.element === undefined || a.element === 'common' || a.element === 0 ? 'common' : Number(a.element);
  return { element: el, operator: a.operator, key: a.key };
}

/* ------------------------------------------------------------------ the tools */
const TOOLS = [
  { name: 'fm1_status', title: 'What the FM-1 is playing',
    description: 'The FM-1: its firmware, whether it plays a voice or a multi (memory, slot, name, mode, elements, edited or not), how busy it is, and what Undo would put back. Call this first.',
    inputSchema: { type: 'object', properties: {} }, annotations: { readOnlyHint: true, openWorldHint: false } },
  { name: 'describe_voice', title: 'The voice, in words',
    description: 'The voice being played or edited, summed up: its mode and elements (an FM element\'s algorithm and its operators\' frequencies and levels; a sample element\'s source and wave), each element\'s level, key range, filters and envelope, and the effects. Use list_parameters for every setting.',
    inputSchema: { type: 'object', properties: {} }, annotations: { readOnlyHint: true, openWorldHint: false } },
  { name: 'list_parameters', title: 'Settings with ids, values and ranges',
    description: 'The settings of the voice being played, as the FM-1\'s panel has them: id, page, name, value (the number to set), what it reads as (real units), range, choices for a list. Scope: element "common" (the voice\'s own: volume, controllers, pitch, effects; a drum set\'s keys with key) or 1-4 (with operator 1-6 for an FM element\'s operator settings); multi true for the multi (with part 1-16). Filter with page and/or search words.',
    inputSchema: { type: 'object', properties: {
      element: { type: ['integer', 'string'], description: '"common" (default) or the element 1-4' },
      operator: { type: 'integer', minimum: 1, maximum: 6, description: 'An FM element\'s operator, 1-6 (default 1)' },
      key: { type: 'integer', minimum: 36, maximum: 96, description: 'A drum set\'s key (MIDI note 36-96)' },
      multi: { type: 'boolean', description: 'The multi\'s settings instead (its parts and effects)' },
      part: { type: 'integer', minimum: 1, maximum: 16, description: 'With multi: the part (default 1)' },
      page: { type: 'string', description: 'Part of a page\'s name: "Envelope", "Filter 1", "Oscillator", "Effects", "LFO"' },
      search: { type: 'string', description: 'Words in the id or name (all of them): "cutoff", "rate", "level"' },
      choices: { type: 'boolean', description: 'Each list setting\'s choices too (default true)' } } },
    annotations: { readOnlyHint: true, openWorldHint: false } },
  { name: 'set_parameters', title: 'Change settings (heard at once)',
    description: 'Changes settings of the voice (or multi) being played, as turning the FM-1\'s knobs does: heard at once (some settings on the next note), not stored. The voice\'s mode ("mode") is applied first and remakes the elements; the voice\'s name is "name" (10 characters), the multi\'s "multi.name" (20). Each change: id (from list_parameters), its scope (element, operator, key; or multi and part) and value (a number within the range, or a choice\'s text). All the changes are one undo step. Returns each setting before and after.',
    inputSchema: { type: 'object', properties: {
      changes: { type: 'array', minItems: 1, items: { type: 'object', properties: {
        id: { type: 'string' }, element: { type: ['integer', 'string'] }, operator: { type: 'integer', minimum: 1, maximum: 6 },
        key: { type: 'integer', minimum: 36, maximum: 96 }, multi: { type: 'boolean' }, part: { type: 'integer', minimum: 1, maximum: 16 },
        value: { type: ['integer', 'string'] } }, required: ['id', 'value'] } },
      description: { type: 'string', description: 'A few words for the undo (e.g. "darker: lower cutoff")' } }, required: ['changes'] },
    annotations: { readOnlyHint: false, destructiveHint: false, idempotentHint: true, openWorldHint: false } },
  { name: 'undo', title: 'Undo the last change',
    description: 'Puts back what the last set_parameters changed (on the voice or multi it changed, if it\'s still the one being played).',
    inputSchema: { type: 'object', properties: {} }, annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'play_notes', title: 'Play notes on the FM-1',
    description: 'Plays notes on the FM-1 so the person hears the sound (you can\'t: ask them how it sounds). Notes as MIDI numbers (60 middle C) or names (C4, F#3); together as a chord unless arpeggio is set.',
    inputSchema: { type: 'object', properties: {
      notes: { type: 'array', minItems: 1, maxItems: 16, items: { type: ['integer', 'string'] } },
      velocity: { type: 'integer', minimum: 1, maximum: 127, description: 'Default 100' },
      duration_ms: { type: 'integer', minimum: 50, maximum: 8000, description: 'How long each note is held (default 800)' },
      arpeggio_ms: { type: 'integer', minimum: 0, maximum: 2000, description: 'The gap between notes\' starts (default 0: a chord)' },
      channel: { type: 'integer', minimum: 1, maximum: 16, description: 'MIDI channel (default 1; a multi: the part\'s)' } }, required: ['notes'] },
    annotations: { readOnlyHint: true, openWorldHint: false } },
  { name: 'list_voices', title: 'The voices in a memory',
    description: 'The voices in a memory by slot (A1-D16) and name: internal (the person\'s own, read from the FM-1), preset1, preset2 (the factory voices).',
    inputSchema: { type: 'object', properties: { bank: { type: 'string', enum: BANKS, description: 'Default internal' } } },
    annotations: { readOnlyHint: true, openWorldHint: false } },
  { name: 'select_voice', title: 'Play another voice',
    description: 'The FM-1 plays (and the tools edit) another voice: bank and slot (A1-D16). Changes not stored to the voice before are lost: say so first if fm1_status shows it edited.',
    inputSchema: { type: 'object', properties: { bank: { type: 'string', enum: BANKS }, slot: { type: 'string', description: 'A1-D16' } }, required: ['bank', 'slot'] },
    annotations: { readOnlyHint: false, destructiveHint: false, openWorldHint: false } },
  { name: 'store_voice', title: 'Store the voice in an Internal slot',
    description: 'Stores the voice being played, with its changes, in an Internal slot (A1-D16), replacing the voice there; optionally with a new name (10 characters). Only when the person asks: list_voices first and say which voice will be replaced.',
    inputSchema: { type: 'object', properties: { slot: { type: 'string', description: 'A1-D16 (Internal)' }, name: { type: 'string', maxLength: 10 } }, required: ['slot'] },
    annotations: { readOnlyHint: false, destructiveHint: true, idempotentHint: false, openWorldHint: false } },
  { name: 'reference', title: 'How the FM-1\'s settings shape a sound',
    description: 'Background for sound design on the FM-1 (an SY77-style synth): topics "voice" (modes, elements, the common settings), "fm" (algorithms, operators, frequencies, levels, feedback), "envelopes" (rates, levels, what higher means), "filters", "samples" (sample elements, waves, model engines), "effects", "recipes" (how to get common sounds and changes).',
    inputSchema: { type: 'object', properties: { topic: { type: 'string', enum: Object.keys(REFERENCE) } }, required: ['topic'] },
    annotations: { readOnlyHint: true, openWorldHint: false } },
];
const INSTRUCTIONS = `This server edits the sound of a Yamaha-SY77-style FM synth, an M-VAVE FM-1 running Evenkeel FM1, live over USB.
- Start with fm1_status, then describe_voice. Find settings with list_parameters (narrow it with page or search) before changing them: every setting has an id, a range and what it reads as.
- The voice's mode (voice-mode.voice-mode, or "mode": 1-4 FM or sample elements, mono or poly, or a drum set) remakes its elements: change it first, on its own or as the first change, then list the elements again.
- Change settings with set_parameters, several at once, in the numbers list_parameters gives (or a choice's text). Each call is one undo step; nothing is stored until store_voice, which replaces a voice: only when the person asks.
- You can't hear the FM-1. After a change, play_notes and ask the person how it sounds; describe what you changed in plain words and musical terms.
- Read reference (topics: voice, fm, envelopes, filters, samples, effects, recipes) for how the settings shape a sound. Envelope rates: higher is faster.
- Voices are named by memory and slot (Internal A1-D16, Preset 1, Preset 2), elements 1-4 and operators 1-6.`;

async function call(name, a) {
  switch (name) {
    case 'fm1_status': {
      const c = await current(), r = await readVoice(), l = await K.load(link).catch(() => null);
      const v = c.voice, lines = [`Evenkeel FM1 ${fm1.version} on ${link.name}.`];
      lines.push(`Voice: ${['Internal', 'Preset 1', 'Preset 2'][v.mem] || 'memory ' + v.mem} ${SLOT(v.k)} "${nameOf(r, 1, 10)}", ${dict.modeName(dict.mode())}, ${dict.elements()} element${dict.elements() === 1 ? '' : 's'}${v.edited ? ', edited (not stored)' : ''}.`);
      if (v.multi && c.multi) { const m = await readMulti(); lines.push(`It plays a multi: ${['Internal', 'Preset 1', 'Preset 2'][c.multi.mem]} multi ${c.multi.k + 1} "${nameOf(m, 0, 20)}"${c.multi.edited ? ', edited' : ''} (in multi mode a voice's changes aren't heard: multi true edits the multi's parts and effects; select_voice plays a voice again).`); }
      if (l) lines.push(`Busy: ${l.peak}% of the processor lately; voices in use ${l.fm} FM, ${l.wm} sample, of ${l.limitFm} and ${l.limitWm}.`);
      lines.push(undo.length ? `Undo would put back: ${undo[undo.length - 1].what}.` : 'Nothing to undo.');
      return lines.join('\n');
    }
    case 'describe_voice': {
      const r = await readVoice(), out = [], get = (scope, id) => { const p = dict.list(scope).find(q => q.id === id); return p ? p.text : '?'; };
      out.push(`"${nameOf(r, 1, 10)}": ${dict.modeName(dict.mode())}.`);
      const common = dict.list({ element: 'common' });
      const pick = ids => ids.map(id => common.find(p => p.id === id)).filter(Boolean).map(p => `${p.name} ${p.text}`).join(', ');
      out.push(`Common: ${pick(['main.volume', 'pitch-and-volume.portamento', 'main.wheel-range'])}.`);
      out.push(`Effects: ${common.filter(p => /^effects\./.test(p.id) && /mode|type|balance|level/i.test(p.name)).map(p => `${p.name} ${p.text}`).join(', ')}.`);
      for (let e = 1; e <= dict.elements(); e++) {
        const el = dict.list({ element: e }), g = id => (el.find(p => p.id === id) || {}).text;
        let s = `Element ${e} (${dict.isFm(e) ? 'FM' : 'sample'}): level ${g('element.level')}, notes ${g('element.lowest-note')}-${g('element.highest-note')}`;
        if (dict.isFm(e)) {
          s += `, algorithm ${g('algorithm-and-inputs.algorithm')}. Operators:`;
          for (let o = 1; o <= 6; o++) {
            const op = dict.list({ element: e, operator: o }), h = id => (op.find(p => p.id === id) || {}).text;
            s += ` ${o}: ${h('oscillator.coarse')}${h('oscillator.frequency') === 'Fixed' ? ' (fixed)' : ''} level ${h('output-level-and-scaling.output-level')} env ${['rate-1', 'rate-2', 'rate-3', 'rate-4'].map(x => h('envelope.' + x)).join('/')};`;
          }
        } else s += `, source ${g('source.source')}, wave ${g('source.wave')}; envelope rates ${['rate-1-hold', 'rate-2', 'rate-3', 'rate-4'].map(x => g('envelope.' + x) || '').filter(Boolean).join('/')}.`;
        s += ` Filters: 1 ${g('filter-1.type')} ${g('filter-1.cutoff')}, 2 ${g('filter-2.type')} ${g('filter-2.cutoff')}, resonance ${g('resonance-and-sensitivity.resonance')}.`;
        out.push(s);
      }
      void get;
      return out.join('\n');
    }
    case 'list_parameters': {
      const scope = scopeOf(a);
      if (scope.multi) await readMulti(); else await readVoice();
      let ps = dict.list(scope, { choices: a.choices !== false });
      if (scope.multi) ps.unshift({ id: MULTI_NAME_ID, page: 'Multi', name: 'Name', value: JSON.stringify(nameOf(dict.multi(), 0, 20)), text: '20 characters', min: 0, max: 0, isName: true });
      else if (scope.element === 'common' && !scope.key) ps.splice(1, 0, { id: NAME_ID, page: 'Voice', name: 'Name', value: JSON.stringify(nameOf(dict.voice(), 1, 10)), text: '10 characters', min: 0, max: 0, isName: true });
      if (a.page) ps = ps.filter(p => p.page.toLowerCase().includes(String(a.page).toLowerCase()));
      if (a.search) { const w = String(a.search).toLowerCase().split(/\s+/).filter(Boolean); ps = ps.filter(p => w.every(x => (p.id + ' ' + p.name + ' ' + p.page).toLowerCase().includes(x))); }
      if (!ps.length) return 'No settings match here. (Without page or search, list_parameters gives them all for the scope.)';
      const head = scope.multi ? `The multi, part ${scope.part}` : scope.element === 'common' ? (scope.key ? `The drum set's key ${scope.key}` : 'The voice\'s common settings') : `Element ${scope.element}${dict.isFm(scope.element) ? `, operator ${scope.operator || 1}` : ''}`;
      const rows = ps.map(p => {
        let s = `${p.id}: ${p.name} = ${p.value}`;
        if (String(p.value) !== p.text) s += ` (${p.text})`;
        if (p.isName) return `${p.id}: Name = ${p.value} (text, up to ${p.id === NAME_ID ? 10 : 20} characters)`;
        if (p.id === MODE_ID) s += ' (changing it remakes the elements: kinds the new mode keeps stay, new ones come from the factory voices; do it first, then list the elements again)';
        s += p.choices ? ` choices: ${p.choices.map((c, i) => `${p.min + i} ${c}`).join(', ')}` : ` [${p.min}..${p.max}]`;
        const h = hintFor(p.page, p.name);
        return h ? `${s}  - ${h}` : s;
      });
      return `${head}: ${ps.length} settings.\n${rows.join('\n')}`;
    }
    case 'set_parameters': {
      const changes = a.changes || [];
      const multi = changes.some(c => c.multi);
      if (multi && changes.some(c => !c.multi)) throw new Error('A multi\'s settings and a voice\'s in separate calls, please.');
      const before = multi ? await readMulti() : await readVoice(), done = [];
      const playing = await current();
      if (!multi && playing.voice.multi) throw new Error('The FM-1 plays a multi: a voice\'s changes wouldn\'t be heard. Change the multi\'s settings (multi true), or select_voice to play a voice.');
      /* the voice's mode first (it remakes the elements the other changes are on), then in the order given */
      const ordered = changes.map(c => ({ ...c, id: ALIASES[c.id] || c.id })).sort((x, y) => (y.id === MODE_ID) - (x.id === MODE_ID));
      for (const c of ordered) {
        if (c.id === NAME_ID || c.id === MULTI_NAME_ID) {
          const len = c.id === NAME_ID ? 10 : 20, at = c.id === NAME_ID ? 1 : 0, b = multi ? dict.multi() : dict.voice();
          const was = nameOf(b, at, len), nm = String(c.value).replace(/[^\x20-\x7e]/g, ' ').padEnd(len).slice(0, len);
          b.set(Uint8Array.from(nm, ch => ch.charCodeAt(0)), at);
          if (multi) dict.setMulti(b); else dict.setVoice(b);
          done.push({ page: 'Name', name: 'Name', before: { text: `"${was}"` }, after: { text: `"${nm.trim()}"` } });
          continue;
        }
        done.push(dict.set(scopeOf(c), c.id, c.value));
      }
      const after = multi ? dict.multi() : dict.voice();
      const n = await writeDiff(multi ? 'multi' : 'voice', before, after);
      const c = await current();
      undo.push({ kind: multi ? 'multi' : 'voice', at: multi ? `${c.multi.mem}/${c.multi.k}` : `${c.voice.mem}/${c.voice.k}`, before, what: a.description || done.map(d => d.name).join(', ') });
      if (undo.length > 50) undo.shift();
      return done.map(d => `${d.page}, ${d.name}: ${d.before.text} -> ${d.after.text}${d.clamped ? ' (as far as it goes)' : ''}`).join('\n') + (n ? '' : '\n(Nothing changed: it was already so.)');
    }
    case 'undo': {
      const u = undo.pop();
      if (!u) return 'Nothing to undo.';
      const c = await current(), at = u.kind === 'multi' ? `${c.multi.mem}/${c.multi.k}` : `${c.voice.mem}/${c.voice.k}`;
      if (at !== u.at) return `The FM-1 plays another ${u.kind} now: "${u.what}" can't be undone there.`;
      const now = u.kind === 'multi' ? await readMulti() : await readVoice();
      await writeDiff(u.kind, now, u.before);    /* (another mode: the whole voice back) */
      if (u.kind === 'multi') dict.setMulti(u.before); else dict.setVoice(u.before);
      return `Undone: ${u.what}.`;
    }
    case 'play_notes': {
      const l = await connect();
      const notes = a.notes.map(n => typeof n === 'number' ? n : noteNumber(n));
      const vel = a.velocity || 100, dur = a.duration_ms || 800, gap = a.arpeggio_ms || 0, ch = ((a.channel || 1) - 1) & 15;
      notes.forEach((n, i) => setTimeout(() => l.send([0x90 | ch, n & 127, vel]), i * gap));
      await new Promise(r => setTimeout(r, (notes.length - 1) * gap + dur));
      notes.forEach(n => l.send([0x80 | ch, n & 127, 0]));
      return `Played ${notes.join(' ')} on channel ${ch + 1}. Ask the person how it sounds.`;
    }
    case 'list_voices': {
      const bank = a.bank || 'internal';
      let names;
      if (bank === 'internal') {
        const l = await connect(); names = [];
        for (let k = 0; k < 64; k++) { const b = await K.readBytes(l, 0, 0x2000 + 1376 * k, 11); names.push(b[0] === 0xFF ? '(empty)' : nameOf(b, 1, 10)); }
      } else names = factory[bank];
      return names.map((n, k) => `${SLOT(k)} ${n}`).join('\n');
    }
    case 'select_voice': {
      const mem = BANKS.indexOf(a.bank), k = slotNumber(a.slot);
      if (mem < 0) throw new Error('bank: internal, preset1 or preset2.');
      await K.editSelect(await connect(), mem, k);
      const r = await readVoice();
      return `The FM-1 plays ${['Internal', 'Preset 1', 'Preset 2'][mem]} ${SLOT(k)} "${nameOf(r, 1, 10)}" (${dict.modeName(dict.mode())}).`;
    }
    case 'store_voice': {
      const k = slotNumber(a.slot), l = await connect();
      if (a.name != null) {
        const nm = String(a.name).replace(/[^\x20-\x7e]/g, ' ').padEnd(10).slice(0, 10);
        await K.editWrite(l, 1, Uint8Array.from(nm, ch => ch.charCodeAt(0)));
      }
      await K.editStore(l, k);
      const r = await readVoice();
      undo.length = 0;
      return `Stored as Internal ${SLOT(k)} "${nameOf(r, 1, 10)}".`;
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
