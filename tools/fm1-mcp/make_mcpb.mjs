// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the Claude desktop extension's folder (Evenkeel FM1.mcpb, before packing): the server, the page's
// link it uses, the manifest (its tool list read from server.mjs), the icon. Then, where npm can reach its registry:
//   cd OUT && npm install --omit=dev && zip -qr "../Evenkeel FM1.mcpb" .
//   node make_mcpb.mjs OUT ICON.png
import { mkdirSync, copyFileSync, writeFileSync, readFileSync, rmSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
const here = fileURLToPath(new URL('.', import.meta.url));
const [out, icon] = process.argv.slice(2);
rmSync(out, { recursive: true, force: true });
const S = out + '/server/tools/fm1-mcp/', W = out + '/server/web/installer/';
mkdirSync(S, { recursive: true }); mkdirSync(W, { recursive: true });
for (const f of ['server.mjs', 'dict.mjs', 'dictcore.mjs', 'dict.wasm', 'reference.mjs', 'names.json']) copyFileSync(here + f, S + f);
copyFileSync(here + '../../web/installer/fm1link.js', W + 'fm1link.js');
copyFileSync(here + '../../web/installer/mxpresets.js', W + 'mxpresets.js');
copyFileSync(icon, out + '/icon.png');
copyFileSync(here + '../../LICENSE', out + '/LICENSE');
copyFileSync(here + '../../LICENSES/AGPL-3.0-or-later.txt', out + '/AGPL-3.0-or-later.txt');
writeFileSync(out + '/THIRD-PARTY-NOTICES.txt', `Evenkeel FM1's MCP server (AGPL-3.0-or-later, see LICENSE) carries these packages for USB MIDI, each under its
own licence, whose text is beside it in node_modules:
  @julusian/midi (MIT, node_modules/@julusian/midi/LICENSE), with RtMidi (Copyright (c) 2003-2023 Gary P. Scavone,
    MIT-style: its notice heads node_modules/@julusian/midi/vendor/rtmidi/RtMidi.h)
  node-addon-api (MIT, node_modules/node-addon-api/LICENSE.md)
  pkg-prebuilds (MIT, node_modules/pkg-prebuilds/LICENSE)
  tslib (0BSD, node_modules/tslib/LICENSE.txt)
The source: https://github.com/BestChickCorea/evenkeel-fm1 (tools/fm1-mcp).
`);
const pkg = JSON.parse(readFileSync(here + 'package.json', 'utf8'));
writeFileSync(out + '/package.json', JSON.stringify({ name: pkg.name, version: pkg.version, private: true, type: 'module', dependencies: pkg.dependencies }, null, 2) + '\n');
const src = readFileSync(here + 'server.mjs', 'utf8');
const tools = [...src.matchAll(/\{ name: '([a-z0-9_]+)', title: '(?:[^'\\]|\\.)*',\s*description: '((?:[^'\\]|\\.)*)'/g)].map(m => ({ name: m[1], description: m[2].replace(/\\'/g, "'") }));
writeFileSync(out + '/manifest.json', JSON.stringify({
  manifest_version: '0.3', name: 'evenkeel-fm1', display_name: 'Evenkeel FM1', version: pkg.version,
  description: 'Lets Claude change the sound of an M-VAVE FM-1 running Evenkeel FM1, live over USB: voices, effects, multis, by name.',
  long_description: 'With the FM-1 plugged in over USB (running Evenkeel FM1 0.9.23 or later), Claude can see the voice or multi it plays, find any setting by name (the FM-1\'s own panel: the same names, ranges and units), change it, the voice\'s mode included, play notes for you to judge (Claude can\'t hear), undo, and store a voice when you ask. Changes are heard at once and nothing is stored until you say so.\n\nOn Windows, close the installer page while Claude works with the FM-1: one program at a time can use its MIDI port.',
  author: { name: 'Evenkeel' }, icon: 'icon.png',
  server: { type: 'node', entry_point: 'server/tools/fm1-mcp/server.mjs',
    mcp_config: { command: 'node', args: ['${__dirname}/server/tools/fm1-mcp/server.mjs'], env: {} } },
  tools, keywords: ['synthesizer', 'FM-1', 'SY77', 'sound design', 'MIDI'],
  compatibility: { platforms: ['darwin', 'win32'], runtimes: { node: '>=20.0.0' } },
}, null, 2) + '\n');
console.log(`${out}: ${tools.length} tools`);
