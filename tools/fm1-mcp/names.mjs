// Evenkeel FM1 - the factory voices' and multis' names for the MCP server (names.json): node names.mjs P1.img P2.img OUT
import * as L from '../../web/installer/library.js';
import { readFileSync, writeFileSync } from 'node:fs';
const [p1, p2, out] = process.argv.slice(2);
const multis = f => { const d = readFileSync(f); return Array.from({ length: 16 }, (_, k) => String.fromCharCode(...d.subarray(0x1000 + 170 * k, 0x1000 + 170 * k + 20)).replace(/[^\x20-\x7e]/g, ' ').trim() || '(empty)'); };
const names = f => L.fromImage(new Uint8Array(readFileSync(f)), 'P', 'P').voices.map(v => (v ? v.name : '').trim() || '(empty)');
writeFileSync(out, JSON.stringify({ preset1: names(p1), preset2: names(p2), preset1Multis: multis(p1), preset2Multis: multis(p2) }, null, 1) + '\n');
