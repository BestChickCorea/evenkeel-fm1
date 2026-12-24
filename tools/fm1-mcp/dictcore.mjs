// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the parameter dictionary (the part that runs anywhere: Node and the installer page): the FM-1's panel (dict.wasm, built from engine/evkp_ui.c) asked about a
// voice's or a multi's settings. A scope says which settings:
//   { element: 'common' }                        the voice's own (mode, volume, controllers, pitch, effects, drum keys)
//   { element: 1-4, operator: 1-6 }              an element's (an FM element's operator: 1-6, OP1 first)
//   { element: 'common', key: 36-96 }            a drum set's key
//   { multi: true, part: 1-16 }                  the multi's (its name aside: parts, effects)
//   { settings: true }                           (0.9.26) the FM-1's own: GLO, PLAY (every kind's), the global rack;
//                                                "play.on" is PLAY's button (what the keys play on or off)
// The voice's mode (MODE_ID, among the common settings, first) remakes the elements as the FM-1 does: those of a kind
// the new mode keeps stay, new ones come from the factory voices.
// Each setting: { id, page, name, value, text, min, max, choices? }: value the number the panel turns, text what it
// reads as (real units), choices for a list (each value's text). Ids are the page and the name, lower case:
// "oscillator.coarse", "filter-1.cutoff", "envelope.rate-1".
const slug = s => s.toLowerCase().replace(/^\d+\s+/, '').replace(/['’]/g, '').replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');

export const MODE_ID = 'voice-mode.voice-mode';
/* the dictionary from dict.wasm's bytes (Node: dict.mjs's loadDictionary; the installer page: its own copy) */
export async function makeDictionary(wasmBytes) {
  const { instance } = await WebAssembly.instantiate(wasmBytes, {});
  const x = instance.exports, mem = () => new Uint8Array(x.memory.buffer);
  const str = p => { const m = mem(); let e = p; while (m[e]) e++; return new TextDecoder().decode(m.subarray(p, e)); };
  const rec = () => mem().subarray(x.dict_rec(), x.dict_rec() + 1376);
  const mrec = () => mem().subarray(x.dict_mrec(), x.dict_mrec() + 170);
  const sets = () => mem().subarray(x.dict_settings(), x.dict_settings() + x.dict_settings_size());
  const PLAY_ON = 15;    /* evkp_ui_settings.arpLatch: PLAY on */
  /* PLAY's settings more than one kind uses, listed under Play (the panel shows them on each kind's page) */
  const SHARED = { 'Turing machine.Change': 'Turing, Markov', 'Turing machine.Scale': 'Turing, Markov, Chords', 'Turing machine.Key': 'Turing, Markov, Chords',
    'Arpeggio.Octaves': 'Arpeggio, Turing, Markov', 'Arpeggio.Chord': 'Arpeggio (added to each note), Chords (the chord played)' };

  function collect(scope) {
    if (scope.settings) return x.dict_collect(-2, 0, 36, scope.playingMulti ? 1 : 0, 0);
    const multi = !!scope.multi;
    const el = multi ? 0 : scope.element === 'common' || scope.element == null ? -1 : scope.element - 1;
    if (!multi && el >= 0 && el >= x.dict_elements()) throw new Error(`This voice has ${x.dict_elements()} element${x.dict_elements() === 1 ? '' : 's'}.`);
    const op = Math.max(0, Math.min(5, (scope.operator || 1) - 1));
    return x.dict_collect(el, op, scope.key || 36, multi ? 1 : 0, Math.max(0, Math.min(15, (scope.part || 1) - 1)));
  }
  function describe(i, withChoices) {
    const page = str(x.dict_page(i)) || 'main', name = str(x.dict_label(i));
    const p = { page: page.replace(/^\d+\s+/, ''), name, value: x.dict_get(i), text: str(x.dict_text(i)), min: x.dict_lo(i), max: x.dict_hi(i), isList: !!x.dict_is_list(i) };
    if (withChoices && x.dict_is_list(i) && p.max - p.min < 130) {
      p.choices = [];
      for (let v = p.min; v <= p.max; v++) p.choices.push(str(x.dict_text_of(i, v)));
    }
    return p;
  }
  /* the settings in a scope, each with an id (page.name) */
  function list(scope, { choices = false } = {}) {
    const n = collect(scope), out = [], seen = new Map();
    for (let i = 0; i < n; i++) {
      const p = describe(i, choices);
      if (scope.settings) {
        const sh = SHARED[`${p.page}.${p.name}`];
        if (sh) { p.page = 'Play'; p.uses = sh; }
        else if (/^(Arpeggio|Turing machine|Markov|Chords)$/.test(p.page)) p.uses = p.page === 'Turing machine' ? 'Turing' : p.page;
      }
      let id = `${slug(p.page) || 'main'}.${slug(p.name)}`;
      const k = (seen.get(id) || 0) + 1; seen.set(id, k);
      if (k > 1) id += `-${k}`;
      out.push({ id, ...p, index: i });
    }
    if (scope.settings) {
      const on = sets()[PLAY_ON] ? 1 : 0, k = out.findIndex(p => p.page === 'Play');
      out.splice(k < 0 ? out.length : k, 0, { id: 'play.on', page: 'Play', name: 'On', value: on, text: on ? 'On' : 'Off', min: 0, max: 1,
        ...(choices ? { choices: ['Off', 'On'] } : {}), index: -1 });
    }
    /* (the voice's mode first: changing it remakes the elements, so it goes before anything else) */
    const m = out.findIndex(p => p.id === MODE_ID);
    if (m > 0) out.unshift(...out.splice(m, 1));
    return out;
  }
  /* a setting changed, as a knob turns it: value a number, or one of its choices' text -> { before, after } */
  function set(scope, id, value) {
    const all = list(scope, { choices: true }), p = all.find(q => q.id === id) || all.find(q => q.id.endsWith('.' + id));
    if (!p) throw new Error(`No setting "${id}" here: list_parameters gives the ids.`);
    let v = value;
    if (typeof v === 'string' && !/^-?\d+$/.test(v.trim())) {
      const want = v.trim().toLowerCase();
      const c = p.choices || [];
      let k = c.findIndex(t => t.toLowerCase() === want);
      if (k < 0) k = c.findIndex(t => t.toLowerCase().startsWith(want));
      if (k < 0) throw new Error(`"${value}" isn't one of ${p.id}'s choices${c.length ? ': ' + c.join(', ') : ''}.`);
      v = p.min + k;
    }
    v = Math.round(Number(v));
    if (!Number.isFinite(v)) throw new Error(`${p.id}: a number from ${p.min} to ${p.max}${p.choices ? ', or one of its choices' : ''}.`);
    if (p.id === 'play.on') {
      const was = sets()[PLAY_ON] ? 1 : 0, now = Math.max(0, Math.min(1, v)); sets()[PLAY_ON] = now;
      return { id: p.id, name: p.name, page: p.page, before: { value: was, text: was ? 'On' : 'Off' }, after: { value: now, text: now ? 'On' : 'Off' }, clamped: v < 0 || v > 1 };
    }
    collect(scope);
    const before = { value: x.dict_get(p.index), text: str(x.dict_text(p.index)) };
    x.dict_set(p.index, Math.max(p.min, Math.min(p.max, v)));
    const after = { value: x.dict_get(p.index), text: str(x.dict_text(p.index)) };
    return { id: p.id, name: p.name, page: p.page, before, after, clamped: v < p.min || v > p.max };
  }
  /* (the installer page) a setting changed by its index in the scope's last list, without listing again (a slider's
     drag); and one list setting's choices, when they're needed */
  function setAt(scope, index, v) { collect(scope); x.dict_set(index, v); return { value: x.dict_get(index), text: str(x.dict_text(index)) }; }
  function choicesOf(scope, index) {
    collect(scope);
    const lo = x.dict_lo(index), hi = x.dict_hi(index), c = [];
    for (let v = lo; v <= hi; v++) c.push(str(x.dict_text_of(index, v)));
    return c;
  }
  function textOf(scope, index, v) { collect(scope); return str(x.dict_text_of(index, v)); }
  return {
    setAt, choicesOf, textOf,
    /* the voice and the multi the dictionary works on: copies in, changed copies out */
    setVoice(r) { rec().set(r.subarray(0, 1376)); },
    voice: () => Uint8Array.from(rec()),
    setMulti(m) { mrec().set(m.subarray(0, 170)); },
    multi: () => Uint8Array.from(mrec()),
    /* the Internal voices' heads (mode byte and name, 11 bytes each, from voice 0), for the parts' names */
    setInternalHeads(heads) { const m = mem(), at = x.dict_internal(); heads.forEach((h, k) => m.set(h.subarray(0, 11), at + 0x2000 + 1376 * k)); },
    setSettings(b) { sets().set(b.subarray(0, sets().length)); },
    settings: () => Uint8Array.from(sets()),
    mode: () => x.dict_mode(), modeName: m => str(x.dict_mode_name(m)), elements: () => x.dict_elements(), isFm: e => !!x.dict_is_fm(e - 1),
    waveName: v => str(x.dict_wave_name(v)),
    list, set,
  };
}
