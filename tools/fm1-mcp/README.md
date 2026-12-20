# Evenkeel FM1: an MCP server

Lets an assistant (Claude, or any app that speaks the Model Context Protocol) change the FM-1's sound by name, live:
"make it darker", "give it a slower attack and a longer tail", "more like a bell". It reads the voice the FM-1 is
playing, finds the settings it needs, changes them (heard at once), plays notes for you to judge, undoes, and stores
when you ask.

It needs an FM-1 running **Evenkeel FM1 0.9.23 or later**, plugged in over USB. Run by hand (not as the desktop extension) it needs **Node.js 20 or later**.

## Set up

The easy way, with the Claude desktop app: download **Evenkeel FM1.mcpb** from the
[Releases](https://github.com/BestChickCorea/evenkeel-fm1/releases) (0.9.25 on), double-click it (or Settings, Extensions, Install
extension) and choose Install. It carries everything it needs. (It's a desktop extension, like desktop Evenkeel's
Evenkeel.mcpb, not a plugin: the Plugins page's Upload doesn't take it.) Besides this project's code (AGPL-3.0-or-later)
it carries four packages for USB MIDI under their own licences, MIT and 0BSD: @julusian/midi with RtMidi,
node-addon-api, pkg-prebuilds and tslib; THIRD-PARTY-NOTICES.txt inside it lists them.

`node make_mcpb.mjs OUT icon.png`, then `npm install --omit=dev` and zip OUT's contents as `Evenkeel FM1.mcpb`, builds
it. By hand, instead:

1. In this folder: `npm install` (it fetches one package, `@julusian/midi`, for USB MIDI).
2. Add it to your assistant. For the Claude desktop app: Settings, Developer, Edit config, and add to
   `claude_desktop_config.json`:

   ```json
   {
     "mcpServers": {
       "evenkeel-fm1": { "command": "node", "args": ["/full/path/to/tools/fm1-mcp/server.mjs"] }
     }
   }
   ```

   For Claude Code: `claude mcp add evenkeel-fm1 -- node /full/path/to/tools/fm1-mcp/server.mjs`. Other apps: a stdio
   server, run as `node server.mjs`.
3. Restart the app. Ask it, for example: "What's the FM-1 playing?", then "make it warmer and give it a slow swell".

On Windows, only one program can use the FM-1's MIDI port at a time: close the installer page (and any MIDI app using
the FM-1) while the assistant works with it. On a Mac they can share it.

## What it can do

| Tool | |
| --- | --- |
| `fm1_status` | what's playing: voice or multi mode, which voice or multi, its mode and elements, whether it's edited, what PLAY is doing, how busy the FM-1 is |
| `describe_voice` | the voice in words: its elements, algorithm, operators, waves, filters, vibrato, portamento, effects |
| `describe_multi` | the multi in words: each part's voice (by Internal slot and name), volume, pan, tune, note shift; its effects |
| `list_parameters` | every setting as the FM-1's panel has it: id, page, name, value, real units, range, choices. The voice's, the multi's (`multi`), or the FM-1's own (`settings`: PLAY, GLO, the global effects; 0.9.26) |
| `set_parameters` | changes settings (several at once, one undo step), heard at once. The voice's mode is one of them (applied first: it remakes the elements as the FM-1 does), and so is its name; `play.on` turns PLAY on |
| `undo`, `redo` | puts back the last change; makes it again |
| `play_notes` | plays notes, a chord, an arpeggio or a legato line (for glides) so you can hear it (the assistant can't); in a multi, on a part's channel |
| `list_voices`, `select_voice` | the Internal, Preset 1 and Preset 2 voices; one played (voice mode) |
| `list_multis`, `select_multi` | the Internal, Preset 1 and Preset 2 multis; one played (multi mode) |
| `store_voice`, `store_multi` | stores the voice in an Internal slot, or the multi as an Internal multi, with a name (only when you ask; it replaces what's there) |
| `mod_matrix` | the voice's mod matrix (0.9.27): a ready-made one, a random one, or cleared; each route, tempo LFO and lane step is also a setting by name |
| `reference` | how the settings shape a sound: voice, fm, envelopes, filters, samples, effects, multi, play, matrix, recipes |

Multis work with Evenkeel FM1 0.9.23 or later; the FM-1's own settings need 0.9.26 or later, the mod matrix 0.9.27.

## How it knows the settings

`dict.wasm` is the FM-1's own panel code (`engine/evkp_ui.c`) built to WebAssembly: the settings' names, pages,
ranges, units and how a knob turns them are the firmware's, so they can't drift. A new voice mode is made the FM-1's
way too (the elements of a kind it keeps stay, new ones come from the factory voices, built in), and the whole voice
is sent with its mode (page command 0x7B ops 5 and 6). A change is made there as a knob
makes it, and the bytes that changed are written to the FM-1's edit buffer (page command 0x7B), as the installer
page's Edit tab does.

## Building and testing

- `./build.sh ROM.ekpr P1.img P2.img` builds `dict.wasm` (clang with the wasm32 target) and `names.json` (the factory
  voices' names).
- `node test_mcp.mjs FM1SIM FLASH` runs every tool against the simulated FM-1 (`firmware/tests/fm1sim.c`).
