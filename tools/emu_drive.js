// emu_drive.js WASM ROM P1 P2 SCRIPT OUTDIR: drive the rebuilt firmware headless (as recovered/ui.js drives the lost one)
//   b N | bd N | bu N | e N D | k N V | w MS | s NAME | wav NAME   (see recovered/ui.js)
const fs = require('fs'), path = require('path'), cp = require('child_process');
const [wasm, romF, p1F, p2F, script, out] = process.argv.slice(2);
const x = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasm)), {}).exports;
const sr = 44100, M = () => new Uint8Array(x.memory.buffer);
const rom = fs.readFileSync(romF), p1 = fs.readFileSync(p1F), p2 = fs.readFileSync(p2F);
M().set(rom, x.rom_buffer()); x.init(sr, rom.length);
M().set(p1.subarray(0, 0xFE00), x.image_buffer(1)); M().set(p2.subarray(0, 0xFE00), x.image_buffer(2));
M().set(p1.subarray(0, 0xFE00), x.image_buffer(0)); x.widen(0); x.empty_slots(0, 48, 16);
x.ui_start(64);
fs.mkdirSync(out, { recursive: true });
let samples = 0, L = [], R = [];
const now = () => Math.floor(samples * 1000 / sr);
function render(ms) { const n = Math.round(ms * sr / 1000); for (let i = 0; i < n; i += 128) { x.render(128); samples += 128; L.push(new Float32Array(x.memory.buffer, x.left(), 128).slice()); R.push(new Float32Array(x.memory.buffer, x.right(), 128).slice()); if ((samples / 128) % 64 === 0) x.ui_frame(now()); } x.ui_frame(now()); }
function shot(name) {
  x.ui_frame(now());
  const fb = new Uint16Array(x.memory.buffer.slice(x.ui_fb(), x.ui_fb() + 240 * 240 * 2));
  const ppm = Buffer.alloc(15 + 240 * 240 * 3); ppm.write('P6\n240 240\n255\n', 0);
  for (let i = 0; i < 240 * 240; i++) { const p = fb[i]; ppm[15 + i * 3] = (p >> 11) << 3; ppm[16 + i * 3] = ((p >> 5) & 63) << 2; ppm[17 + i * 3] = (p & 31) << 3; }
  fs.writeFileSync(path.join(out, name + '.ppm'), ppm);
}
function wav(name) {
  const n = L.length * 128, b = Buffer.alloc(44 + n * 4);
  b.write('RIFF', 0); b.writeUInt32LE(36 + n * 4, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(2, 22);
  b.writeUInt32LE(sr, 24); b.writeUInt32LE(sr * 4, 28); b.writeUInt16LE(4, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(n * 4, 40);
  let o = 44; for (let k = 0; k < L.length; k++) for (let i = 0; i < 128; i++) { b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, L[k][i])) * 32767), o); b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, R[k][i])) * 32767), o + 2); o += 4; }
  fs.writeFileSync(path.join(out, name + '.wav'), b); L = []; R = [];
}
render(100);
for (const line of fs.readFileSync(script, 'utf8').split('\n')) {
  const a = line.trim().split(/\s+/); if (!a[0] || a[0].startsWith('#')) continue;
  const n = a.slice(1).map(Number);
  if (a[0] === 'b') { x.ui_button(n[0], 1); render(30); x.ui_button(n[0], 0); render(30); }
  else if (a[0] === 'bd') { x.ui_button(n[0], 1); render(30); }
  else if (a[0] === 'bu') { x.ui_button(n[0], 0); render(30); }
  else if (a[0] === 'e') { x.ui_encoder(n[0], n[1]); render(20); }
  else if (a[0] === 'k') { x.ui_key(n[0], n[1]); }
  else if (a[0] === 'w') render(n[0]);
  else if (a[0] === 's') shot(a[1]);
  else if (a[0] === 'wav') wav(a[1]);
}
for (const f of fs.readdirSync(out)) if (f.endsWith('.ppm')) cp.execSync(`python3 -c "from PIL import Image; Image.open('${path.join(out, f)}').save('${path.join(out, f.replace('.ppm', '.png'))}')"; rm '${path.join(out, f)}'`);
