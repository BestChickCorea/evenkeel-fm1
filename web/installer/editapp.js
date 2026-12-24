// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the installer page's one-screen editor (the Edit tab): a top bar, six main controls, a picture of how
// the voice is made (also the menu), and one editor for the part picked in it, with plain descriptions. A second view,
// All controls, has every setting. The settings come from the FM-1's own panel code (dict.wasm: the dictionary the
// assistant extension uses), so their names, ranges, units and what shows in each mode are the firmware's.
// Inlined into the page's script by make_site.py (it shares the page's names: ed, dev, evk, LIB, el, $, ...).

const EA = { D: null, open: false, view: 'main', multi: false, explain: true, part: { kind: 'voice' }, saved: null, undo: [], redo: [],
  cmp: false, newGesture: true, lastChange: 0, lastKeyTarget: null, down: 0, tick: 0, drumKey: 36, note: '', loading: false };
const eaSleep = ms => new Promise(r => setTimeout(r, ms));
const b64bytes = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
async function eaDict() { if (!EA.D) EA.D = await DICTCORE.makeDictionary(b64bytes(DICT_WASM)); return EA.D; }
const ok22 = () => !!dev && !!evk && atLeast(evk.version, '0.9.22');

/* one conversation with the FM-1 at a time: the page's load query waits while the editor talks (the "polling" flag) */
async function linkUse(fn) {
  while (polling || busy) await eaSleep(8);
  polling = true;
  try { return await fn(); } finally { polling = false; }
}

/* ---------------------------------------------------------------- sending: the bytes that changed, the newest of each */
let eaWhole = false;                                       /* the voice's mode changed: the whole voice goes, as the FM-1 takes a new mode */
edSend = o => { ed.dirty.set(o, true); edFlush(); };
edFlush = async function () {
  if (ed.sending || (!ed.dirty.size && !eaWhole) || !dev) return;
  ed.sending = true;
  try {
    while (ed.dirty.size || eaWhole) {
      if (eaWhole) { eaWhole = false; ed.dirty.clear(); const r = Uint8Array.from(ed.rec); await linkUse(() => editAudition(dev.link, r)); continue; }
      const offs = [...ed.dirty.keys()].sort((a, b) => a - b); ed.dirty.clear();
      const runs = []; let i = 0;
      while (i < offs.length) { let j = i; while (j + 1 < offs.length && offs[j + 1] === offs[j] + 1 && offs[j + 1] - offs[i] < 48) j++; runs.push([offs[i], offs[j] + 1]); i = j + 1; }
      await linkUse(async () => { for (const [a, b] of runs) await editWrite(dev.link, a, ed.rec.subarray(a, b)); });
      await eaSleep(25);
    }
  } catch (e) { eaSay(e.message); }
  ed.sending = false;
};
/* the dictionary's copy of the voice, changed: into the page's, and sent */
function eaApply() {
  const nr = EA.D.voice();
  if (nr[0] !== ed.rec[0]) { ed.rec.set(nr); eaWhole = true; }
  else for (let i = 0; i < nr.length; i++) if (nr[i] !== ed.rec[i]) { ed.rec[i] = nr[i]; ed.dirty.set(i, true); }
  edFlush();
}
function eaGesture() {
  const now = Date.now();
  if (EA.newGesture) { EA.undo.push(Uint8Array.from(ed.rec)); if (EA.undo.length > 100) EA.undo.shift(); EA.redo = []; EA.newGesture = false; }
  EA.lastChange = now;
  eaButtons();
}
function eaRestore(r) {
  if (r[0] !== ed.rec[0]) { ed.rec.set(r); eaWhole = true; }
  else for (let i = 0; i < r.length; i++) if (r[i] !== ed.rec[i]) { ed.rec[i] = r[i]; ed.dirty.set(i, true); }
  edFlush(); EA.newGesture = true; eaRender();
}
function eaUndo() { if (!EA.undo.length || EA.cmp) return; EA.redo.push(Uint8Array.from(ed.rec)); eaRestore(EA.undo.pop()); eaSay('Undone.'); }
function eaRedo() { if (!EA.redo.length || EA.cmp) return; EA.undo.push(Uint8Array.from(ed.rec)); eaRestore(EA.redo.pop()); eaSay('Redone.'); }

/* ---------------------------------------------------------------- the parts of a voice */
const EA_PAGES = {
  voice: /^(voice mode|main|pitch and volume|pitch|controllers)$/i, effects: /^effects$/i, matrix: /^(mod route \d|tempo lfos|lane [ab]( steps)?)$/i,
  drum: /^drum/i, fm: /^algorithm and inputs$/i, op: /^(algorithm and inputs|oscillator|envelope|output level and scaling|sensitivity)$/i,
  wave: /^(source|character|envelope|output level|sensitivity)$/i, element: /^element$/i, filter: /^(filter [12]|resonance and sensitivity)$/i,
  lfo: /^lfo$/i, pitch: /^pitch envelope$/i };
const EA_COMMON = new Set(['voice', 'effects', 'matrix', 'drum']);
function eaScope(p) {
  if (p.kind === 'drum') return { element: 'common', key: EA.drumKey };
  if (EA_COMMON.has(p.kind)) return { element: 'common' };
  return { element: p.el, operator: p.kind === 'op' ? p.op : 1 };
}
function eaItems(p) {
  const D = EA.D; D.setVoice(ed.rec);
  let items;
  try { items = D.list(eaScope(p)); } catch (e) { return []; }
  items = items.filter(it => EA_PAGES[p.kind].test(it.page));
  if (p.kind === 'fm') items = items.filter(it => /^algorithm$/i.test(it.name));
  if (p.kind === 'op') items = items.filter(it => !/^algorithm$/i.test(it.name));
  if (p.kind === 'drum') items = items.filter(it => /^drum/i.test(it.page));
  return items;
}
function eaParts(r) {
  const out = [{ kind: 'voice', label: 'Voice' }];
  if (r[0] === 10) out.push({ kind: 'drum', label: 'Drum keys' });
  else {
    LIB.elementOffsets(r).forEach((x, i) => {
      const e = i + 1;
      if (x.type === 'F') { out.push({ kind: 'fm', el: e, label: `Element ${e}: FM` }); for (let k = 1; k <= 6; k++) out.push({ kind: 'op', el: e, op: k, label: `Element ${e}, operator ${k}` }); }
      else out.push({ kind: 'wave', el: e, label: `Element ${e}: wave` });
      out.push({ kind: 'filter', el: e, label: `Element ${e}: filters` }, { kind: 'element', el: e, label: `Element ${e}: level, keys, pan` },
        { kind: 'lfo', el: e, label: `Element ${e}: LFO` }, { kind: 'pitch', el: e, label: `Element ${e}: pitch envelope` });
    });
  }
  out.push({ kind: 'effects', label: 'Effects' });
  if (fwAtLeast(27) && r[0] !== 10) out.push({ kind: 'matrix', label: 'Mod matrix' });
  return out;
}
const samePart = (a, b) => a.kind === b.kind && (a.el || 0) === (b.el || 0) && (a.op || 0) === (b.op || 0);
const partText = p => PART_TEXT[p.kind === 'element' ? 'element' : p.kind] || '';

/* ---------------------------------------------------------------- one setting's control */
function eaSet(p, it, v) {
  if (EA.cmp) return null;
  eaGesture();
  EA.D.setVoice(ed.rec);
  EA.D.list(eaScope(p));                                  /* (the scope's list, so the index is this setting's) */
  const r = EA.D.setAt(eaScope(p), it.index, v);
  it.value = r.value; it.text = r.text;
  eaApply();
  return r;
}
function eaSavedValue(p, it) {
  if (!EA.saved || EA.saved[0] !== ed.rec[0]) return null;
  EA.D.setVoice(EA.saved);
  let v = null;
  try { const q = EA.D.list(eaScope(p)).find(x => x.id === it.id); if (q) v = q.value; } catch (e) { /* (not in the saved voice) */ }
  EA.D.setVoice(ed.rec);
  return v;
}
function eaReset(p, it, after) {
  const v = eaSavedValue(p, it);
  if (v === null) { eaSay(EA.saved ? 'The voice mode changed since it was loaded: this setting has no loaded value to go back to.' : 'Nothing loaded to go back to.'); return; }
  EA.newGesture = true;
  eaSet(p, it, v);
  eaSay(`${it.name}: back to ${it.text}, as loaded.`);
  after && after();
}
let eaUid = 0;
function eaControl(p, it, opts = {}) {
  const row = el('div', 'ectl'), id = 'ec' + (++eaUid), key = `${p.kind}.${p.el || 0}.${p.op || 0}.${it.id}`;
  row.dataset.key = key; row.dataset.id = it.id;
  const head = el('div', 'ectl-h'), lab = el('label', '', it.name), val = el('output', 'ectl-v', it.text);
  lab.htmlFor = id; val.setAttribute('for', id);
  const rs = el('button', 'ectl-r', '↺'); rs.type = 'button'; rs.title = `Back to the loaded value`; rs.setAttribute('aria-label', `Reset ${it.name} to the loaded value`);
  head.append(lab, val, rs);
  row.append(head);
  const desc = DESCRIBE(it.page, it.name);
  if (desc && EA.explain && !opts.quiet) { const d = el('div', 'ectl-d', desc); d.id = id + 'd'; row.append(d); }
  const after = () => { val.textContent = it.text; if (opts.after) opts.after(); };
  const n = it.max - it.min + 1;
  if (it.isList && n <= 5) {
    const g = el('div', 'eseg'); g.setAttribute('role', 'radiogroup'); g.setAttribute('aria-labelledby', id + 'l'); lab.id = id + 'l';
    const ch = EA.D.choicesOf(eaScope(p), it.index);
    ch.forEach((t, i) => {
      const b = el('button', '', t.replace(/^\d+\s+/, '')); b.type = 'button'; b.setAttribute('role', 'radio');
      const on = it.min + i === it.value; b.setAttribute('aria-checked', String(on)); b.className = on ? 'on' : '';
      if (i === 0) b.id = id;
      b.onclick = () => { EA.newGesture = true; eaSet(p, it, it.min + i); eaRender(); };
      g.append(b);
    });
    row.append(g);
  } else if (it.isList) {
    const s = document.createElement('select'); s.id = id;
    EA.D.choicesOf(eaScope(p), it.index).forEach((t, i) => s.append(new Option(t, String(it.min + i))));
    s.value = String(it.value);
    s.onchange = () => { EA.newGesture = true; eaSet(p, it, +s.value); eaRender(); };
    row.append(s);
  } else {
    const w = el('div', 'erng'), rng = document.createElement('input'), num = document.createElement('input');
    rng.type = 'range'; num.type = 'number'; rng.id = id;
    for (const x of [rng, num]) { x.min = it.min; x.max = it.max; x.step = 1; x.value = it.value; }
    num.setAttribute('aria-label', `${it.name}, exact value`);
    if (desc) rng.setAttribute('aria-describedby', id + 'd');
    rng.setAttribute('aria-valuetext', it.text);
    const put = v => { v = Math.max(it.min, Math.min(it.max, Math.round(+v || 0))); eaSet(p, it, v); rng.value = num.value = it.value; rng.setAttribute('aria-valuetext', it.text); after(); };
    rng.oninput = () => put(rng.value); num.onchange = () => { EA.newGesture = true; put(num.value); };
    rng.ondblclick = () => eaReset(p, it, () => { rng.value = num.value = it.value; after(); });
    w.append(rng, num); row.append(w);
  }
  lab.ondblclick = () => eaReset(p, it, eaRender);
  rs.onclick = () => eaReset(p, it, eaRender);
  return row;
}

/* ---------------------------------------------------------------- an envelope, dragged */
/* spec: start [id or fixed], stages [[rate id, level id or fixed]], hold index (the stage the key holds at), release stages */
const EA_ENV = {
  op: { start: 'level-0', stages: [['rate-1', 'level-1'], ['rate-2', 'level-2'], ['rate-3', 'level-3'], ['rate-4', 'level-4']], hold: 4, rel: [['release-1', 'release-level-1'], ['release-2', 'release-level-2']], names: ['Attack', 'Decay 1', 'Decay 2', 'Decay 3', 'Release 1', 'Release 2'] },
  wave: { start: 0, stages: [['rate-1-hold', 63], ['rate-2', 'level-2'], ['rate-3', 'level-3'], ['rate-4', 0]], hold: 3, rel: [['release', 0]], names: ['Attack', 'Decay 1', 'Decay 2', 'Fade while held', 'Release'] },
  pitch: { start: 'level-0', stages: [['rate-1', 'level-1'], ['rate-2', 'level-2'], ['rate-3', 'level-3']], hold: 3, rel: [['release', 'release-level']], names: ['Into the note', 'Then', 'Then', 'After the key'] },
  filter: { start: 'eg-level-0', stages: [['eg-rate-1', 'eg-level-1'], ['eg-rate-2', 'eg-level-2'], ['eg-rate-3', 'eg-level-3'], ['eg-rate-4', 'eg-level-4']], hold: 4, rel: [['release-1', 'release-level-1'], ['release-2', 'release-level-2']], names: ['Stage 1', 'Stage 2', 'Stage 3', 'Stage 4', 'Release 1', 'Release 2'] },
};
function eaEnvelope(p, items, kind, prefix, title) {
  const spec = EA_ENV[kind], find = s => items.find(it => it.id === `${prefix}.${s}`);
  const wrap = el('div', 'eenv'), svgNS = 'http://www.w3.org/2000/svg';
  wrap.append(el('div', 'eenv-t', title));
  if (EA.explain) wrap.append(el('div', 'ectl-d', 'Drag a point: sideways for how long that stage takes (its rate: further right is slower), up and down for its level. Or focus a point and use the arrow keys. The exact numbers are below.'));
  const W = 520, H = 130, svg = document.createElementNS(svgNS, 'svg');
  svg.setAttribute('viewBox', `0 0 ${W} ${H + 16}`); svg.setAttribute('class', 'eenv-g'); svg.setAttribute('role', 'group'); svg.setAttribute('aria-label', `${title}: its shape`);
  const lv = x => (typeof x === 'number' ? { fixed: x } : find(x));
  const lvItem = lv(spec.start) || { fixed: 0 };
  const range = (() => { const any = [spec.start, ...spec.stages.map(s => s[1])].map(lv).find(x => x && !x.fixed && x.max !== undefined); return any ? [any.min, any.max] : [0, 63]; })();
  const yOf = v => 6 + (H - 12) * (1 - (v - range[0]) / (range[1] - range[0]));
  const wOf = r => 8 + 58 * Math.pow(1 - Math.max(0, Math.min(63, r)) / 63, 1.4);
  const draw = () => {
    svg.replaceChildren();
    if (range[0] < 0) { const z = document.createElementNS(svgNS, 'line'); z.setAttribute('x1', 0); z.setAttribute('x2', W); z.setAttribute('y1', yOf(0)); z.setAttribute('y2', yOf(0)); z.setAttribute('class', 'eenv-z'); svg.append(z); }
    const pts = []; let x = 10;
    const startV = lvItem.fixed !== undefined ? lvItem.fixed : lvItem.value;
    pts.push({ x, y: yOf(startV), lv: lvItem.fixed === undefined ? lvItem : null, rt: null, name: 'Start' });
    spec.stages.forEach(([ri, li], k) => { const rt = find(ri), l = lv(li); if (!rt) return; x += wOf(rt.value); pts.push({ x, y: yOf(l.fixed !== undefined ? l.fixed : l.value), lv: l.fixed === undefined ? l : null, rt, name: spec.names[k] }); });
    const holdX = x; x += 46;
    const last = pts[pts.length - 1]; pts.push({ x, y: last.y, hold: true });
    spec.rel.forEach(([ri, li], k) => { const rt = find(ri), l = lv(li); if (!rt) return; x += wOf(rt.value); pts.push({ x, y: yOf(l.fixed !== undefined ? l.fixed : l.value), lv: l.fixed === undefined ? l : null, rt, name: spec.names[spec.stages.length + k] }); });
    const sc = (W - 20) / Math.max(W - 20, x);
    pts.forEach(q => { q.x = 10 + (q.x - 10) * sc; });
    const path = document.createElementNS(svgNS, 'polyline');
    path.setAttribute('points', pts.map(q => `${q.x},${q.y}`).join(' ')); path.setAttribute('class', 'eenv-l'); svg.append(path);
    const hl = document.createElementNS(svgNS, 'text'); hl.setAttribute('x', 10 + (holdX - 10) * sc + 4); hl.setAttribute('y', H + 13); hl.setAttribute('class', 'eenv-k'); hl.textContent = 'key held  ·  let go →'; svg.append(hl);
    pts.forEach(q => {
      if (q.hold || (!q.rt && !q.lv)) return;
      const g = document.createElementNS(svgNS, 'g'); g.setAttribute('tabindex', '0'); g.setAttribute('role', 'slider'); g.setAttribute('class', 'eenv-p');
      const tell = () => `${q.name}: ${q.rt ? `rate ${q.rt.value}` : ''}${q.rt && q.lv ? ', ' : ''}${q.lv ? `level ${q.lv.value}` : ''}`;
      g.setAttribute('aria-label', `${title}, ${q.name}. Left and right: its time; up and down: its level.`);
      g.setAttribute('aria-valuetext', tell()); g.setAttribute('aria-valuenow', String(q.lv ? q.lv.value : q.rt.value));
      g.dataset.key = `env.${p.kind}.${p.el || 0}.${p.op || 0}.${prefix}.${q.name}`;
      const hit = document.createElementNS(svgNS, 'circle'); hit.setAttribute('cx', q.x); hit.setAttribute('cy', q.y); hit.setAttribute('r', 16); hit.setAttribute('class', 'eenv-hit');
      const dot = document.createElementNS(svgNS, 'circle'); dot.setAttribute('cx', q.x); dot.setAttribute('cy', q.y); dot.setAttribute('r', 6); dot.setAttribute('class', 'eenv-d');
      const t = document.createElementNS(svgNS, 'title'); t.textContent = tell();
      g.append(t, hit, dot); svg.append(g);
      const change = (dr, dl) => {
        if (q.rt && dr) eaSet(p, q.rt, Math.max(q.rt.min, Math.min(q.rt.max, q.rt.value + dr)));
        if (q.lv && dl) eaSet(p, q.lv, Math.max(q.lv.min, Math.min(q.lv.max, q.lv.value + dl)));
        syncBoxes(); draw();
        const f = svg.querySelector(`[data-key="${CSS.escape(g.dataset.key)}"]`); if (f) f.focus({ preventScroll: true });
      };
      g.onkeydown = e => {
        const big = e.shiftKey || e.key.startsWith('Page') ? 8 : 1;
        const m = { ArrowLeft: [big, 0], ArrowRight: [-big, 0], ArrowUp: [0, big], ArrowDown: [0, -big], PageUp: [0, 8], PageDown: [0, -8] }[e.key];
        if (!m) return; e.preventDefault(); change(m[0], m[1]);
      };
      g.onpointerdown = e => {
        e.preventDefault(); EA.newGesture = true; EA.down++;
        const r0 = q.rt ? q.rt.value : 0, l0 = q.lv ? q.lv.value : 0, x0 = e.clientX, y0 = e.clientY, box = svg.getBoundingClientRect(), k = (H + 16) / box.height;
        const per = (range[1] - range[0]) / (H - 12);
        /* (on the window: each change redraws the shape, and this point with it) */
        const move = ev => {
          const dr = q.rt ? Math.round(-(ev.clientX - x0) * k / 2.2) - (q.rt.value - r0) : 0;
          const dl = q.lv ? Math.round(-(ev.clientY - y0) * k * per) - (q.lv.value - l0) : 0;
          if (dr || dl) change(dr, dl);
        };
        const up = () => { window.removeEventListener('pointermove', move); window.removeEventListener('pointerup', up); window.removeEventListener('pointercancel', up); EA.down = Math.max(0, EA.down - 1); };
        window.addEventListener('pointermove', move); window.addEventListener('pointerup', up); window.addEventListener('pointercancel', up);
      };
    });
  };
  wrap.append(svg);
  /* the exact numbers */
  const boxes = el('div', 'eenv-n'), ids = [spec.start, ...spec.stages.flat(), ...spec.rel.flat()].filter(s => typeof s === 'string');
  const inputs = [];
  for (const s of ids) {
    const it = find(s); if (!it) continue;
    const lab = el('label', 'eenv-b'), n = document.createElement('input');
    n.type = 'number'; n.min = it.min; n.max = it.max; n.value = it.value; n.dataset.id = it.id; n.setAttribute('aria-label', `${title}: ${it.name}`);
    n.onchange = () => { EA.newGesture = true; eaSet(p, it, Math.max(it.min, Math.min(it.max, Math.round(+n.value || 0)))); n.value = it.value; draw(); };
    lab.append(el('span', '', it.name.replace(/^EG /, '').replace('Release level', 'Rel. level')), n); boxes.append(lab); inputs.push([n, it]);
  }
  const syncBoxes = () => inputs.forEach(([n, it]) => { if (document.activeElement !== n) n.value = it.value; });
  wrap.append(boxes);
  draw();
  return { node: wrap, ids: new Set(ids.map(s => `${prefix}.${s}`)) };
}

/* ---------------------------------------------------------------- the editor: one part's controls */
function eaEditor(p, into) {
  const items = eaItems(p), used = new Set(), box = into;
  const get = suf => items.find(it => it.id.endsWith('.' + suf) || it.id === suf);
  const add = (it, o) => { if (!it || used.has(it.id)) return; used.add(it.id); box.append(eaControl(p, it, o)); };
  const more = (title, list) => { const xs = list.filter(it => it && !used.has(it.id)); if (!xs.length) return; const d = el('details', 'emore'); d.append(el('summary', '', title)); xs.forEach(it => { used.add(it.id); d.append(eaControl(p, it)); }); box.append(d); };
  const pageItems = re => items.filter(it => re.test(it.page));
  switch (p.kind) {
    case 'voice': {
      const nm = el('div', 'ectl'), lab = el('label', '', 'Name'), inp = document.createElement('input');
      inp.type = 'text'; inp.maxLength = 10; inp.value = LIB.voiceName(ed.rec); inp.id = 'eaName'; lab.htmlFor = 'eaName'; inp.className = 'ename';
      inp.oninput = () => { eaGesture(); LIB.setVoiceName(ed.rec, inp.value); for (let o = 1; o <= 10; o++) ed.dirty.set(o, true); edFlush(); const t = $('eaTitle'); if (t) t.textContent = inp.value || '(no name)'; };
      inp.onfocus = () => { EA.newGesture = true; };
      nm.append(el('div', 'ectl-h'), inp); nm.firstChild.append(lab); box.append(nm);
      for (const it of items) if (!/controllers/i.test(it.page)) add(it, it.id === 'voice-mode.voice-mode' ? { after: () => {} } : {});
      more('Controllers: what the wheels, breath, aftertouch and pedals do', pageItems(/controllers/i));
      break;
    }
    case 'fm': {
      for (const it of items) add(it);
      box.append(el('p', 'ectl-d', 'Pick an operator in the picture to change it. The bottom row (filled) is heard; the operators above (outlined) bend the sound of the one their line goes to; a loop is feedback.'));
      break;
    }
    case 'op': {
      add(get('output-level'));
      add(get('frequency')); add(get('coarse')); add(get('fine'));
      const env = eaEnvelope(p, items, 'op', 'envelope', 'Envelope: this operator\'s level over a note'); env.ids.forEach(i => used.add(i)); box.append(env.node);
      add(get('wave')); add(get('detune'));
      add(items.find(it => /sensitivity/i.test(it.page) && /^velocity$/i.test(it.name)));
      more('More: envelope timing, sensitivity, key scaling, inputs', items);
      break;
    }
    case 'wave': {
      add(get('source')); add(get('wave'));
      const fixed = get('frequency'); add(fixed);
      if (fixed && fixed.value === 0) used.add((get('fixed-note') || {}).id);
      add(get('source.fine'));
      const env = eaEnvelope(p, items, 'wave', 'envelope', 'Envelope: the volume over a note'); env.ids.forEach(i => used.add(i)); box.append(env.node);
      add(items.find(it => /sensitivity/i.test(it.page) && /^velocity$/i.test(it.name)));
      more('More: character, envelope mode, sensitivity, key scaling', items.filter(it => it.id !== (get('fixed-note') || {}).id || !fixed || fixed.value !== 0));
      break;
    }
    case 'filter': {
      for (const n of [1, 2]) {
        const pre = `filter-${n}`, f = items.filter(it => it.id.startsWith(pre + '.')), type = f.find(it => it.id === `${pre}.type`);
        box.append(el('div', 'esub', `Filter ${n}`));
        add(type);
        if (!type || type.value === 0) { f.forEach(it => used.add(it.id)); continue; }
        add(f.find(it => it.id === `${pre}.cutoff`));
        if (n === 1 || !f.find(it => it.id === 'filter-1.type' && it.value)) { /* (resonance belongs to both) */ }
        const env = eaEnvelope(p, items, 'filter', pre, `Filter ${n}'s envelope: how its cutoff moves over a note`); env.ids.forEach(i => used.add(i)); box.append(env.node);
        more(`Filter ${n}: what moves it, key scaling`, f);
      }
      box.append(el('div', 'esub', 'Both filters'));
      for (const it of items) if (/resonance/i.test(it.page)) add(it);
      break;
    }
    case 'pitch': {
      add(get('range'));
      const env = eaEnvelope(p, items, 'pitch', 'pitch-envelope', 'The pitch over a note (the middle line is the note itself)'); env.ids.forEach(i => used.add(i)); box.append(env.node);
      more('More', items);
      break;
    }
    case 'lfo': {
      for (const it of items) if (!/-2$|^lfo\.(mode|time)$/.test(it.id)) add(it);
      more('The second LFO (FM elements)', items);
      break;
    }
    case 'effects': {
      let unitOff = false;
      for (const it of items) {
        if (/^effects\.type/.test(it.id)) { box.append(el('div', 'esub', ['Modulation 1', 'Modulation 2', 'Reverb 1', 'Reverb 2'][+(it.id.match(/type-(\d)/) || [0, 1])[1] - 1])); add(it); unitOff = it.value === 0; if (unitOff) box.append(el('p', 'ectl-d', 'Off (Through): pick a type to hear it.')); continue; }
        if (unitOff) { used.add(it.id); continue; }
        add(it);
      }
      break;
    }
    case 'matrix': {
      box.append(eaMatrixTools());
      const routes = [1, 2, 3, 4].map(k => items.filter(it => it.id.startsWith(`mod-route-${k}.`)));
      const srcOf = rr => (rr.find(it => /\.source$/.test(it.id)) || {}).value || 0;
      const usedSrc = new Set(routes.map(srcOf));
      routes.forEach((rr, k) => {
        box.append(el('div', 'esub', `Route ${k + 1}`));
        const s = rr.find(it => /\.source$/.test(it.id)); add(s);
        if (!s || s.value === 0) { rr.forEach(it => used.add(it.id)); return; }
        rr.forEach(it => add(it));
      });
      const lfoItems = n => items.filter(it => it.id.startsWith('tempo-lfos.lfo-' + n));
      for (const n of [1, 2]) { if (usedSrc.has(14 + n)) { box.append(el('div', 'esub', `Tempo LFO ${n}`)); lfoItems(n).forEach(it => add(it)); } else lfoItems(n).forEach(it => used.add(it.id)); }
      for (const [L, s] of [['a', 17], ['b', 18]]) {
        const li = items.filter(it => it.id.startsWith(`lane-${L}.`) || it.id.startsWith(`lane-${L}-steps.`));
        if (usedSrc.has(s) && li.length) { box.append(el('div', 'esub', `Lane ${L.toUpperCase()}`)); li.forEach(it => add(it, /steps/.test(it.id) ? { quiet: true } : {})); } else li.forEach(it => used.add(it.id));
      }
      if (![15, 16, 17, 18].some(s => usedSrc.has(s))) box.append(el('p', 'ectl-d', 'The tempo LFOs and step lanes appear here when a route uses one as its source. They follow PLAY\'s tempo, or MIDI clock from a DAW.'));
      break;
    }
    case 'drum': {
      const pick = el('div', 'ectl'), lab = el('label', '', 'Key'), s = document.createElement('select'); s.id = 'eaDrumKey'; lab.htmlFor = s.id;
      for (let k = 36; k <= 96; k++) s.append(new Option(NOTE(k), String(k)));
      s.value = String(EA.drumKey); s.onchange = () => { EA.drumKey = +s.value; eaRender(); };
      pick.append(el('div', 'ectl-h'), s); pick.firstChild.append(lab); box.append(pick);
      for (const it of items) add(it);
      break;
    }
    default: for (const it of items) add(it);
  }
  return items;
}
function eaMatrixTools() {
  const r = ed.rec, row = el('div', 'emx');
  const sel = document.createElement('select'); sel.setAttribute('aria-label', 'Put in a ready-made matrix');
  sel.append(new Option('Ready-made matrices…', ''));
  MX.MX_PRESETS.forEach(p => sel.append(new Option(`${p.name}: ${p.description}`, p.name)));
  const put = m => { EA.newGesture = true; eaGesture(); const a = MX.mxAt(r); if (m) MX.mxWrite(r, m); else MX.mxClear(r); for (let i = 0; i < MX.mxLen(r); i++) ed.dirty.set(a + i, true); edFlush(); eaRender(); };
  sel.onchange = () => { if (sel.value) put(MX.mxPreset(sel.value)); };
  const rnd = el('button', 'ghost', 'Random'); rnd.type = 'button'; rnd.onclick = () => put(MX.mxRandom(Date.now(), 1));
  const clr = el('button', 'ghost', 'Clear'); clr.type = 'button'; clr.onclick = () => put(null);
  row.append(sel, rnd, clr);
  return row;
}

/* ---------------------------------------------------------------- the picture: how the voice is made (and the menu) */
function eaPicture(r) {
  const svgNS = 'http://www.w3.org/2000/svg', els = r[0] === 10 ? [] : LIB.elementOffsets(r);
  const W = window.innerWidth < 760 ? 400 : 640, colW = els.length ? Math.min(150, (W - 40) / els.length) : 150, H = 430;
  const svg = document.createElementNS(svgNS, 'svg'); svg.setAttribute('viewBox', `0 0 ${W} ${H}`); svg.setAttribute('class', 'epic-g');
  svg.setAttribute('role', 'group'); svg.setAttribute('aria-label', 'How this voice is made: pick a part to edit it');
  const nodes = [];
  const mk = (tag, a) => { const e = document.createElementNS(svgNS, tag); for (const k in a) e.setAttribute(k, a[k]); return e; };
  const line = (x1, y1, x2, y2, cls = 'epic-w') => svg.append(mk('line', { x1, y1, x2, y2, class: cls }));
  const node = (part, x, y, w, h, label, sub, shape) => {
    const sel = samePart(part, EA.part), g = mk('g', { tabindex: '0', role: 'button', class: `epic-n${sel ? ' sel' : ''}${shape === 'heard' ? ' heard' : ''}` });
    g.setAttribute('aria-pressed', String(sel)); g.setAttribute('aria-label', `${part.label}${sub ? ', ' + sub : ''}${sel ? ' (editing)' : ''}`);
    g.dataset.key = `pic.${part.kind}.${part.el || 0}.${part.op || 0}`;
    if (shape === 'op' || shape === 'heard') g.append(mk('circle', { cx: x + w / 2, cy: y + h / 2, r: Math.min(w, h) / 2 - 1, class: 'epic-s' }));
    else g.append(mk('rect', { x, y, width: w, height: h, rx: 8, class: 'epic-s' }));
    const t = mk('text', { x: x + w / 2, y: y + h / 2 + (sub ? -2 : 4), class: 'epic-t' }); t.textContent = label; g.append(t);
    if (sub) { const s = mk('text', { x: x + w / 2, y: y + h / 2 + 12, class: 'epic-u' }); s.textContent = sub; g.append(s); }
    const pick = () => { EA.part = part; eaRender(); const f = document.querySelector(`[data-key="${g.dataset.key}"]`); if (f) f.focus({ preventScroll: true }); };
    g.onclick = pick;
    g.onkeydown = e => {
      if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); pick(); return; }
      const i = nodes.indexOf(g), m = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[e.key];
      if (m) { e.preventDefault(); nodes[(i + m + nodes.length) % nodes.length].focus(); }
    };
    nodes.push(g); svg.append(g);
  };
  /* the voice, the matrix */
  node({ kind: 'voice', label: 'Voice' }, 20, 10, 150, 40, 'Voice', 'name, volume, glide');
  if (fwAtLeast(27) && r[0] !== 10) node({ kind: 'matrix', label: 'Mod matrix' }, W - 170, 10, 150, 40, 'Mod matrix', MX.mxDescribe(r).includes('nothing routed') ? 'nothing routed' : 'in use');
  const x0 = (W - colW * Math.max(1, els.length)) / 2, top = 74, bot = 340;
  if (r[0] === 10) {
    node({ kind: 'drum', label: 'Drum keys' }, W / 2 - 90, 150, 180, 60, 'Drum keys', '61 keys, a wave each');
    line(W / 2, 210, W / 2, bot);
  }
  els.forEach((x, i) => {
    const e = i + 1, cx = x0 + colW * i, mid = cx + colW / 2;
    if (x.type === 'F') {
      /* the six operators, by the algorithm's wiring: heard ones on the bottom row */
      let w = LIB.wiringOf(r, x.at);
      if (!w.carriers.length) { const c = Uint8Array.from(r); LIB.applyAlgorithm(c, x.at, r[x.at + 234] + 1); w = LIB.wiringOf(c, x.at); }
      const depth = {}, heard = new Set(w.carriers);
      for (let op = 1; op <= 6; op++) depth[op] = heard.has(op) ? 0 : -1;
      for (let pass = 0; pass < 6; pass++) for (const [a, b] of w.edges) if (depth[b] >= 0 && depth[a] < depth[b] + 1) depth[a] = Math.min(4, depth[b] + 1);
      for (let op = 1; op <= 6; op++) if (depth[op] < 0) depth[op] = 1;
      const rows = {}; for (let op = 1; op <= 6; op++) (rows[depth[op]] = rows[depth[op]] || []).push(op);
      const maxD = Math.max(...Object.keys(rows).map(Number)), R = Math.min(17, colW / 6.4), pos = {};
      const yBase = top + 150 - R - 4, dy = Math.min(42, (150 - 30 - 2 * R) / Math.max(1, maxD));
      for (const d in rows) rows[d].forEach((op, j) => { const n = rows[d].length; pos[op] = { x: cx + colW * (j + 1) / (n + 1), y: yBase - d * dy }; });
      node({ kind: 'fm', el: e, label: `Element ${e}: FM` }, cx + 6, top, colW - 12, 22, `Element ${e} · FM`, null);
      for (const [a, b] of w.edges) line(pos[a].x, pos[a].y + R, pos[b].x, pos[b].y - R, 'epic-m');
      for (const [a, b] of w.fb) { const q = pos[a]; svg.append(mk('path', { d: `M${q.x + R * 0.7},${q.y - R * 0.7} a${R * 0.8},${R * 0.8} 0 1,0 ${-R * 1.4},0`, class: 'epic-m' })); void b; }
      for (let op = 1; op <= 6; op++) node({ kind: 'op', el: e, op, label: `Element ${e}, operator ${op}` }, pos[op].x - R, pos[op].y - R, 2 * R, 2 * R, String(op), null, heard.has(op) ? 'heard' : 'op');
      line(mid, yBase + R, mid, 236);
    } else {
      const wv = EA.D ? (() => { try { EA.D.setVoice(r); const it = EA.D.list({ element: e }).find(q => q.id === 'source.wave'); return it ? it.text.replace(/^\d+\s+/, '') : ''; } catch (er) { return ''; } })() : '';
      node({ kind: 'wave', el: e, label: `Element ${e}: wave` }, cx + 6, top, colW - 12, 150, `Element ${e} · wave`, wv);
      line(mid, top + 150, mid, 236);
    }
    node({ kind: 'filter', el: e, label: `Element ${e}: filters` }, cx + 6, 262, colW - 12, 30, 'Filters', null);
    node({ kind: 'element', el: e, label: `Element ${e}: level, keys, pan` }, cx + 6, 300, colW - 12, 30, 'Level · keys', null);
    node({ kind: 'lfo', el: e, label: `Element ${e}: LFO` }, cx + 6, 236 - 0, (colW - 16) / 2, 22, 'LFO', null);
    node({ kind: 'pitch', el: e, label: `Element ${e}: pitch envelope` }, cx + 10 + (colW - 16) / 2, 236, (colW - 16) / 2, 22, 'Pitch', null);
    line(mid, 330, W / 2, bot + 6);
  });
  node({ kind: 'effects', label: 'Effects' }, W / 2 - 110, bot + 6, 220, 36, 'Effects', 'chorus, reverb, delay');
  line(W / 2, bot + 42, W / 2, bot + 58);
  const out = mk('text', { x: W / 2, y: bot + 74, class: 'epic-u' }); out.textContent = 'Out'; svg.append(out);
  if (els.some(x => x.type === 'F')) { const k = mk('text', { x: 20, y: H - 6, class: 'epic-k' }); k.textContent = 'Operators: filled = heard · outlined = bends the one below · loop = feedback'; svg.append(k); }
  return svg;
}

/* ---------------------------------------------------------------- the six main controls (each moves every element together) */
function eaPinnedDefs(r) {
  const D = EA.D, els = r[0] === 10 ? [] : LIB.elementOffsets(r), out = [];
  const T = (scope, id, inv = false) => { try { D.setVoice(r); const it = D.list(scope).find(q => q.id === id); return it ? { scope, it, inv } : null; } catch (e) { return null; } };
  const per = fn => els.flatMap((x, i) => fn(x, i + 1)).filter(Boolean);
  const carriers = (x) => { let w = LIB.wiringOf(r, x.at); if (!w.carriers.length) { const c = Uint8Array.from(r); LIB.applyAlgorithm(c, x.at, r[x.at + 234] + 1); w = LIB.wiringOf(c, x.at); } return w.carriers; };
  out.push({ key: 'volume', name: 'Volume', desc: 'How loud this voice is.', targets: [T({ element: 'common' }, 'main.volume')].filter(Boolean) });
  out.push({ key: 'bright', name: 'Brightness', desc: 'Darker ← → brighter: every element\'s low-pass cutoff, together.', none: 'No element has a low-pass filter: set one under Filters.',
    targets: per((x, e) => [1, 2].map(n => { const t = T({ element: e, operator: 1 }, `filter-${n}.type`); return t && /low/i.test(t.it.text) ? T({ element: e, operator: 1 }, `filter-${n}.cutoff`) : null; })) });
  out.push({ key: 'reso', name: 'Resonance', desc: 'A ringing edge at the brightness point: every element\'s resonance, together.', targets: per((x, e) => [T({ element: e, operator: 1 }, 'resonance-and-sensitivity.resonance')]) });
  out.push({ key: 'attack', name: 'Attack', desc: 'How notes begin: slow swell ← → instant (every element\'s heard part, together).',
    targets: per((x, e) => (x.type === 'F' ? carriers(x).map(op => T({ element: e, operator: op }, 'envelope.rate-1')) : [T({ element: e }, 'envelope.rate-1-hold')])) });
  out.push({ key: 'release', name: 'Release', desc: 'How long notes ring after you let go: short ← → long.', inv: true,
    targets: per((x, e) => (x.type === 'F' ? carriers(x).map(op => T({ element: e, operator: op }, 'envelope.release-1', true)) : [T({ element: e }, 'envelope.release', true)])) });
  const rv = T({ element: 'common' }, 'effects.type-3');
  out.push({ key: 'reverb', name: 'Reverb mix', desc: 'Dry ← → roomy: the first reverb\'s balance.', none: 'Reverb 1 is off: pick a type under Effects.',
    targets: rv && rv.it.value ? [T({ element: 'common' }, 'effects.balance-3')].filter(Boolean) : [] });
  D.setVoice(ed.rec);
  return out;
}
function eaPinned(into) {
  for (const d of eaPinnedDefs(ed.rec)) {
    const box = el('div', 'epin1'), id = 'ep' + d.key, h = el('div', 'ectl-h'), lab = el('label', '', d.name), val = el('output', 'epin-v', '');
    lab.htmlFor = id; val.setAttribute('for', id); h.append(lab); box.append(h); box.dataset.key = 'pin.' + d.key;
    if (!d.targets.length) { box.append(el('div', 'ectl-d', d.none || '')); box.classList.add('off'); into.append(box); continue; }
    const f = d.targets[0].it, inv = v => (d.inv ? f.max + f.min - v : v);
    const mean = () => Math.round(d.targets.reduce((a, t) => a + t.it.value, 0) / d.targets.length);
    const rng = document.createElement('input'); rng.type = 'range'; rng.id = id; rng.min = f.min; rng.max = f.max; rng.value = inv(mean());
    const show = () => { val.textContent = d.targets[0].it.text + (d.targets.length > 1 ? ` (${d.targets.length} moved together)` : ''); rng.setAttribute('aria-valuetext', val.textContent); };
    show();
    let base = null;
    const startGesture = () => { base = { m: mean(), v: d.targets.map(t => t.it.value) }; };
    rng.onpointerdown = () => { EA.newGesture = true; startGesture(); };
    rng.onkeydown = () => { if (!base || Date.now() - EA.lastChange > 1000) { EA.newGesture = true; startGesture(); } };
    rng.oninput = () => {
      if (EA.cmp) { rng.value = inv(mean()); return; }
      if (!base) startGesture();
      const delta = inv(+rng.value) - base.m;
      eaGesture();
      EA.D.setVoice(ed.rec);
      d.targets.forEach((t, i) => { EA.D.list(t.scope); const v = Math.max(t.it.min, Math.min(t.it.max, base.v[i] + delta)); const res = EA.D.setAt(t.scope, t.it.index, v); t.it.value = res.value; t.it.text = res.text; });
      eaApply(); show();
    };
    rng.onchange = () => { base = null; eaRender(); };
    const rs = el('button', 'ectl-r', '↺'); rs.type = 'button'; rs.setAttribute('aria-label', `Reset ${d.name} to the loaded values`);
    const reset = () => { if (!EA.saved || EA.saved[0] !== ed.rec[0]) { eaSay('Nothing loaded to go back to.'); return; } EA.newGesture = true; eaGesture();
      const saved = d.targets.map(t => { EA.D.setVoice(EA.saved); const q = EA.D.list(t.scope).find(x => x.id === t.it.id); return q ? q.value : t.it.value; });
      EA.D.setVoice(ed.rec); d.targets.forEach((t, i) => { EA.D.list(t.scope); EA.D.setAt(t.scope, t.it.index, saved[i]); }); eaApply(); eaRender(); eaSay(`${d.name}: back to the loaded values.`); };
    rs.onclick = reset; rng.ondblclick = reset; rs.classList.add('epin-r'); h.append(rs);
    box.append(rng, val);
    if (EA.explain) box.append(el('div', 'ectl-d', d.desc));
    into.append(box);
  }
}

/* ---------------------------------------------------------------- the FM-1's own settings (the gear) */
async function eaSettings() {
  const dlg = $('eaGearDlg'), body = $('eaGearBody'); body.replaceChildren();
  if (!dev || !evk || !atLeast(evk.version, '0.9.26')) { body.append(el('p', 'ectl-d', 'The FM-1\'s own settings can be changed here from Evenkeel FM1 0.9.26 on. Install it from the Install tab.')); dlg.showModal(); return; }
  body.append(el('p', 'ectl-d', PART_TEXT.settings));
  let cur;
  try { cur = await linkUse(() => settingsRead(dev.link)); } catch (e) { body.append(el('p', 'ectl-d', e.message)); dlg.showModal(); return; }
  const D = await eaDict(); D.setSettings(cur);
  const scope = { settings: true };
  const groups = new Map();
  for (const it of D.list(scope)) { if (!groups.has(it.page)) groups.set(it.page, []); groups.get(it.page).push(it); }
  for (const [pg, its] of groups) {
    const d = el('details', 'emore'); d.append(el('summary', '', pg));
    for (const it of its) {
      const row = el('div', 'ectl'), lab = el('label', '', it.name), v = el('output', 'ectl-v', it.text), h = el('div', 'ectl-h'), id = 'gs' + (++eaUid);
      lab.htmlFor = id; h.append(lab, v); row.append(h);
      const desc = DESCRIBE(pg, it.name); if (desc) row.append(el('div', 'ectl-d', desc));
      const send = async val => {
        D.setSettings(cur); const r = D.set(scope, it.id, val); const next = D.settings();
        for (let i = 1; i < next.length; i++) if (next[i] !== cur[i]) { let j = i; while (j + 1 < next.length && next[j + 1] !== cur[j + 1]) j++; const a = i, b = j + 1; await linkUse(() => settingsWrite(dev.link, a, next.subarray(a, b))); i = j; }
        cur = next; v.textContent = r.after.text;
      };
      if (it.isList || it.id === 'play.on') {
        const s = document.createElement('select'); s.id = id;
        const ch = it.id === 'play.on' ? ['Off', 'On'] : D.choicesOf(scope, it.index);
        ch.forEach((t, i) => s.append(new Option(t, String(it.min + i)))); s.value = String(it.value);
        s.onchange = () => send(+s.value).catch(e => eaSay(e.message)); row.append(s);
      } else {
        const r = document.createElement('input'); r.type = 'range'; r.id = id; r.min = it.min; r.max = it.max; r.value = it.value;
        r.onchange = () => send(+r.value).catch(e => eaSay(e.message)); row.append(r);
      }
      d.append(row);
    }
    body.append(d);
  }
  dlg.showModal();
}

/* ---------------------------------------------------------------- the whole view, drawn */
function eaSay(t) { EA.note = t || ''; const n = $('eaNote'); if (n) n.textContent = EA.note; }
function eaButtons() {
  const on = ok22() && !busy && !!ed.rec, b = id => $(id);
  if (!b('eaUndo')) return;
  b('eaUndo').disabled = !EA.undo.length || EA.cmp; b('eaRedo').disabled = !EA.redo.length || EA.cmp;
  b('eaCompare').disabled = !on || !EA.saved; b('eaCompare').setAttribute('aria-pressed', String(EA.cmp)); b('eaCompare').textContent = EA.cmp ? 'Comparing: back to my edits' : 'Compare';
  b('eaPlay').disabled = b('eaPanic').disabled = !dev;
  b('eaView').textContent = EA.view === 'main' ? 'All controls' : 'Main view'; b('eaView').setAttribute('aria-pressed', String(EA.view === 'all'));
  b('eaExplain').setAttribute('aria-pressed', String(EA.explain)); b('eaExplain').textContent = EA.explain ? 'Explanations: on' : 'Explanations: off';
  const st = $('eaStatus');
  st.textContent = dev ? (EMBED ? `The emulator · Evenkeel ${evk ? evk.version : ''}` : evk ? `${dev.name || 'FM-1'} · Evenkeel ${evk.version}` : `${dev.name || 'FM-1'} (not running Evenkeel)`) : EMBED ? 'The emulator is off' : 'No FM-1 connected';
  $('eaDot').className = 'dot' + (dev && evk ? ' on' : '');
  $('eaConnect').hidden = !!dev;
  $('eaVoiceTab').setAttribute('aria-pressed', String(!EA.multi)); $('eaMultiTab').setAttribute('aria-pressed', String(EA.multi));
}
function eaRender() {
  const app = $('edApp'); if (!app || app.hidden) return;
  const focusKey = document.activeElement && document.activeElement.closest && (document.activeElement.closest('[data-key]') || {}).dataset ? document.activeElement.closest('[data-key]').dataset.key : null;
  const focusTag = document.activeElement ? document.activeElement.tagName : '';
  const edScroll = $('eaEditor') ? $('eaEditor').scrollTop : 0;
  eaButtons();
  $('eaMain').hidden = EA.multi || EA.view !== 'main'; $('eaAll').hidden = EA.multi || EA.view !== 'all'; $('eaMulti').hidden = !EA.multi; $('eaPins').hidden = EA.multi;
  $("edBar").hidden = $("edStoreGrp").hidden = EA.multi; $("mBar").hidden = !EA.multi;
  if (EA.multi) return;
  const pins = $('eaPins'), pic = $('eaPic'), edt = $('eaEditor'), all = $('eaAll');
  pins.replaceChildren(); pic.replaceChildren(); edt.replaceChildren(); all.replaceChildren();
  if (!ed.rec || !EA.D) {
    pic.append(el('div', 'eempty', !dev ? (EMBED ? 'Turn the emulator on (click its screen above) to edit the voice it plays. Your changes play as you make them, and turning its knobs shows up here.' : 'Connect the FM-1 (the Connect button above) to edit the voice it plays. Its changes play as you make them, like turning its knobs.')
      : !evk ? 'This FM-1 isn\'t running Evenkeel FM1: install it from the Install tab first.' : !ok22() ? `The FM-1 runs Evenkeel ${evk.version}: the editor needs 0.9.22 or later (Install tab).` : 'Reading the voice the FM-1 plays…'));
    return;
  }
  const r = ed.rec, i = ed.info || {};
  if (!LIB.validMode(r[0])) { pic.append(el('div', 'eempty', 'An empty slot: pick a voice above, or put one in this slot in the Library.')); return; }
  const parts = eaParts(r);
  if (!parts.some(p => samePart(p, EA.part))) EA.part = parts[0];
  if (EA.view === 'main') {
    eaPinned(pins);
    const head = el('div', 'epic-h');
    const t = el('div', 'ename-t', LIB.voiceName(r) || '(no name)'); t.id = 'eaTitle';
    head.append(t, el('div', 'edsub', `${auditionFrom ? 'From a file (heard, not stored)' : `${MEMS[i.mem] || ''} ${i.k !== undefined ? slotName(i.k) : ''}`} · ${LIB.MODE_NAMES[r[0]] || ''}${EA.undo.length ? ' · edited' : ''}${EA.cmp ? ' · comparing with the loaded sound' : ''}`));
    const p0 = parts.find(q => samePart(q, EA.part));
    head.append(el('div', 'epic-ed', `Editing: ${p0 ? p0.label : ''}`));
    pic.append(head, eaPicture(r));
    const p = parts.find(q => samePart(q, EA.part));
    const eh = el('div', 'eed-h'); eh.append(el('h3', '', p.label));
    if (EA.explain) eh.append(el('p', 'ectl-d', partText(p)));
    edt.append(eh);
    const body = el('div', 'eed-b'); edt.append(body);
    eaEditor(p, body);
    if (EA.cmp) edt.classList.add('cmp'); else edt.classList.remove('cmp');
  } else {
    all.append(el('p', 'ectl-d', 'Every setting of this voice, part by part. The main view has the same settings, a part at a time.'));
    const grid = el('div', 'eallg');
    for (const p of parts) { const c = el('section', 'eallc'); c.append(el('h3', '', p.label)); const b = el('div', ''); c.append(b); eaEditor(p, b); grid.append(c); }
    all.append(grid);
  }
  if ($('eaEditor')) $('eaEditor').scrollTop = edScroll;
  if (focusKey) { const f = app.querySelector(`[data-key="${CSS.escape(focusKey)}"]`); if (f) { const t = f.matches('g,button,input,select') ? f : f.querySelector(focusTag === 'SELECT' ? 'select' : focusTag === 'BUTTON' ? 'button' : focusTag === 'INPUT' ? 'input' : 'input,select,button') || f.querySelector('input,select,button'); if (t) t.focus({ preventScroll: true }); } }
  eaSay(EA.note);
}
edRender = eaRender;

/* ---------------------------------------------------------------- loading, comparing, playing, following the FM-1 */
function eaLoad() {
  if (!ok22()) return Promise.resolve();
  if (!EA.loadP) EA.loadP = eaLoad1().finally(() => { EA.loadP = null; });
  return EA.loadP;
}
async function eaLoad1() {
  EA.loading = true;
  try {
    await eaDict();
    while (ed.sending || ed.dirty.size) await eaSleep(20);
    const [info, rec] = await linkUse(async () => [await editInfo(dev.link), await editRead(dev.link)]);
    ed.info = info; ed.rec = rec; EA.saved = Uint8Array.from(rec); EA.undo = []; EA.redo = []; EA.cmp = false; EA.newGesture = true;
    if (info.multi) EA.multi = EA.multi || false;
    $('edPick').value = String(info.mem * 64 + info.k); $('edTo').value = String(info.mem === 0 ? info.k : 0);
  } catch (e) { eaSay(e.message); }
  EA.loading = false;
  edButtons();                                    /* (Store needs a voice read) */
  eaRender();
}
edGet = eaLoad;
async function eaCompare() {
  if (!EA.saved || !ed.rec || !dev) return;
  while (ed.sending || ed.dirty.size) await eaSleep(20);
  EA.cmp = !EA.cmp;
  try { await linkUse(() => editAudition(dev.link, EA.cmp ? EA.saved : ed.rec)); }
  catch (e) { EA.cmp = !EA.cmp; eaSay(e.message); }
  eaSay(EA.cmp ? 'Comparing: the FM-1 plays the sound as it was loaded. Your edits are kept: press again to hear them.' : 'Back to your edits.');
  eaRender();
}
function eaPlay() {
  if (!dev) return;
  const ch = 0, notes = [60, 64, 67];
  for (const n of notes) dev.link.send(Uint8Array.from([0x90 | ch, n, 96]));
  setTimeout(() => { for (const n of notes) dev.link.send(Uint8Array.from([0x80 | ch, n, 0])); }, 1200);
}
function eaPanic() {
  if (!dev) return;
  for (let c = 0; c < 16; c++) { dev.link.send(Uint8Array.from([0xB0 | c, 64, 0])); dev.link.send(Uint8Array.from([0xB0 | c, 123, 0])); dev.link.send(Uint8Array.from([0xB0 | c, 120, 0])); }
  eaSay('All notes off.');
}
/* the FM-1's knobs: which voice it plays (every 0.7 s), and the voice itself again (every 2 s) while nothing is being changed here */
setInterval(async () => {
  if (!EA.open || EA.multi || !ok22() || busy || polling || ed.sending || ed.dirty.size || eaWhole || EA.cmp || EA.loading || EA.down) return;
  if (Date.now() - EA.lastChange < 1500) return;
  const ae = document.activeElement; if (ae && ae.closest && ae.closest('#edApp') && ae.matches('input[type=range]') && EA.down) return;
  if (!ed.rec) { eaLoad(); return; }
  try {
    const info = await linkUse(() => editInfo(dev.link));
    if (!ed.info || info.mem !== ed.info.mem || info.k !== ed.info.k) { await eaLoad(); eaSay('The FM-1 changed voice: here it is.'); return; }
    ed.info = info;
    if (++EA.tick % 3) return;
    if (ed.sending || ed.dirty.size || EA.down || Date.now() - EA.lastChange < 1500) return;
    const rec = await linkUse(() => editRead(dev.link));
    if (ed.sending || ed.dirty.size || EA.down || Date.now() - EA.lastChange < 1500) return;
    let diff = false; for (let k = 0; k < rec.length; k++) if (rec[k] !== ed.rec[k]) { diff = true; break; }
    if (diff) { ed.rec = rec; eaRender(); eaSay('Changed on the FM-1: shown here.'); }
  } catch (e) { /* (the next round tries again) */ }
}, 700);

/* ---------------------------------------------------------------- the app's frame */
function eaOpen(on) {
  EA.open = on; $('edApp').hidden = !on; document.documentElement.classList.toggle('eaopen', on);
  if (on) { if (ok22() && !ed.rec) eaLoad(); else eaDict().then(eaRender); }
}
{
  const app = $('edApp');
  app.addEventListener('pointerdown', () => { EA.newGesture = true; }, true);
  app.addEventListener('keydown', e => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') { if (e.target.matches('input[type=text]')) return; e.preventDefault(); if (e.shiftKey) eaRedo(); else eaUndo(); return; }
    if (['Shift', 'Control', 'Alt', 'Meta', 'Tab'].includes(e.key)) return;
    if (EA.lastKeyTarget !== e.target || Date.now() - EA.lastChange > 1000) EA.newGesture = true;
    EA.lastKeyTarget = e.target;
  }, true);
  app.addEventListener('pointerdown', e => { if (e.target.matches('input[type=range]')) EA.down++; }, true);
  window.addEventListener('pointerup', () => { if (EA.down) EA.down = 0; }, true);
  $('eaBack').onclick = () => { showTab('install'); history.replaceState(null, '', '#install'); };
  $('eaConnect').onclick = () => $('connect').click();
  $('eaUndo').onclick = eaUndo; $('eaRedo').onclick = eaRedo; $('eaCompare').onclick = eaCompare;
  $('eaPlay').onclick = eaPlay; $('eaPanic').onclick = eaPanic;
  $('eaView').onclick = () => { EA.view = EA.view === 'main' ? 'all' : 'main'; eaRender(); };
  $('eaExplain').onclick = () => { EA.explain = !EA.explain; try { localStorage.setItem('evkExplain', EA.explain ? '1' : '0'); } catch (e) { /* (no storage) */ } eaRender(); };
  try { if (localStorage.getItem('evkExplain') === '0') EA.explain = false; } catch (e) { /* (no storage) */ }
  $('eaGear').onclick = () => eaSettings();
  $('eaGearClose').onclick = () => $('eaGearDlg').close();
  $('eaVoiceTab').onclick = () => { EA.multi = false; eaRender(); };
  $('eaMultiTab').onclick = () => { EA.multi = true; eaRender(); if (!mm.rec && dev) mGet(); };
}
