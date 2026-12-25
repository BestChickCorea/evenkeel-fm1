<h1 align="center">Evenkeel FM1</h1>

<p align="center"><b>A six-operator FM and sample synth for the M-VAVE FM-1.</b><br>
Free firmware that you install from a web page, with no tools to download. Try it in your browser first.</p>

<p align="center">
  <a href="https://bestchickcorea.github.io/evenkeel-fm1/"><img alt="Install it" src="https://img.shields.io/badge/Install_it-in_Chrome_or_Edge-a07cf0?style=for-the-badge"></a>
  <a href="https://bestchickcorea.github.io/evenkeel-fm1/emulator.html"><img alt="Try the emulator" src="https://img.shields.io/badge/Try_it_first-the_emulator-3fb68b?style=for-the-badge"></a>
  <a href="https://bestchickcorea.github.io/evenkeel-fm1/guide.html"><img alt="Quick start and guide" src="https://img.shields.io/badge/Quick_start-and_guide-e8a93c?style=for-the-badge"></a>
  <a href="https://github.com/BestChickCorea/evenkeel-fm1/releases/latest"><img alt="Download the latest release" src="https://img.shields.io/github/v/release/BestChickCorea/evenkeel-fm1?style=for-the-badge&label=Download&color=4a9eed"></a>
</p>

<p align="center">
  <a href="https://bestchickcorea.github.io/evenkeel-fm1/emulator.html"><img src="docs/img/panel.png" width="860" alt="The Evenkeel FM1 panel in the emulator, playing a chord, with the FLOW page drawing the voice's operators and its waveform"></a><br>
  <sub>The emulator runs the same firmware in your browser: click it, then play with your computer keyboard.</sub>
</p>

<table>
<tr>
<td width="33%" valign="top" align="center">
<a href="https://bestchickcorea.github.io/evenkeel-fm1/"><img src="docs/img/installer.png" alt="The installer page"></a><br>
<h3><a href="https://bestchickcorea.github.io/evenkeel-fm1/">The installer</a></h3>
Plug in the FM-1 and click <b>Connect</b>, then <b>Install</b>. It takes about a minute. The same page also has a librarian, a one-screen voice editor that explains every setting, a sequencer and your own waves.
</td>
<td width="33%" valign="top" align="center">
<a href="https://bestchickcorea.github.io/evenkeel-fm1/emulator.html"><img src="docs/img/emulator.png" alt="The emulator"></a><br>
<h3><a href="https://bestchickcorea.github.io/evenkeel-fm1/emulator.html">The emulator</a></h3>
The whole FM-1 panel with the real firmware. Turn the knobs, open every page and hear every voice, with no FM-1 needed. The installer page's editor, librarian and sequencer work on it too.
</td>
<td width="33%" valign="top" align="center">
<a href="https://bestchickcorea.github.io/evenkeel-fm1/guide.html"><img src="docs/img/guide.png" alt="The quick start and guide"></a><br>
<h3><a href="https://bestchickcorea.github.io/evenkeel-fm1/guide.html">The guide</a></h3>
Five minutes to your first sound, then every page, button and setting explained.
</td>
</tr>
</table>

## What it turns the FM-1 into

<img src="docs/img/screens.png" width="440" align="right" alt="Six of the FM-1's screens: HOME, ENV, FLOW, FLT, LFO and SCL">

- **Six-operator FM and sampled sounds**: voices of up to four elements, each one FM or a recorded wave, with filters, envelopes and LFOs.
- **Three banks of 64 voices**: two banks of factory voices to start from, plus one of your own.
- **Sixteen-part multis**, with each voice's own effects or one set for the whole multi.
- **MIDI in over USB or TRS**, or play a USB keyboard plugged straight into the FM-1.
- **Model synths**: Analog, Wave morph and Synth drum.
- **PLAY**: hold, an arpeggiator, a Turing machine, a Markov chain and chords. It follows MIDI clock from your DAW.
- **A mod matrix in every voice**: four routes, with tempo LFOs and step lanes.
- **Your own WAV files** as waves, sent from the page.
- **On the FM-1's own keys, knobs and screen**: no computer needed once it's installed.

<br clear="right">

<table>
<tr>
<td width="55%"><img src="docs/img/library.png" alt="The librarian on the installer page"></td>
<td valign="top">
<h3>A librarian in the browser</h3>
Open SY77, TG77 and SY99 disks, DX7 and TX81Z SysEx, or Evenkeel backups. Hear any voice before you keep it, then drag it onto a slot. Nothing changes on the FM-1 until you send it.
<h3>Ask Claude to design a sound</h3>
<a href="tools/fm1-mcp/README.md"><b>Evenkeel FM1.mcpb</b></a> on the <a href="https://github.com/BestChickCorea/evenkeel-fm1/releases/latest">Releases page</a> lets Claude (or another assistant) play and change the voice on your FM-1, and store it when you ask.
</td>
</tr>
</table>

> **Unofficial firmware, at your own risk.** Evenkeel FM1 isn't made, supported or endorsed by M-VAVE or Yamaha.
> Each release passes its tests in the emulator and against a simulated FM-1, and it has run on a real FM-1, but not
> on many. You can always go back: any FM-1 installer puts the stock firmware back (see below). SY77 is a Yamaha
> product name, used here only to say which voice files it reads.

**Free, and it stays free.** If it gave your FM-1 a second life, you can [buy me a coffee](https://buymeacoffee.com/bestchickcorea). Bug reports and voices you made help just as much.

---

## About this project

Evenkeel FM1 is Evenkeel's engine rewritten in plain C for the FM-1's own firmware. It comes with a browser test bench
that runs the same C inside a model of the FM-1's limits, so every voice is played, compared and signed off before
anything goes on the device. It's a separate project from Evenkeel; the plan is in the work order doc (Evenkeel FM1 work order).

## Installing

Unofficial firmware, at your own risk: not made, supported or endorsed by M-VAVE or Yamaha. Each release passes its
tests in the emulator and against a simulated FM-1 before it goes out, and it has run on a real FM-1, but not on many.

New to it? The [quick start and guide](https://bestchickcorea.github.io/evenkeel-fm1/guide.html)
gets you playing in five minutes and explains every page.

The easiest way to install: open the installer page at https://bestchickcorea.github.io/evenkeel-fm1/ in Chrome or Edge (or
try the [emulator](https://bestchickcorea.github.io/evenkeel-fm1/emulator.html) first). Or download
`Evenkeel-FM1-<version>.zip` from [Releases](../../releases) and unzip it: the same pages work offline. You need:
- an M-VAVE FM-1;
- Chrome or Edge on a computer (Web MIDI; Safari and Firefox won't do);
- a USB cable that carries data, plugged straight into the computer, and nothing else using the FM-1 (close the DAW).

Try it first if you like: `Evenkeel FM1 Emulator.html` runs the same firmware in the browser, no FM-1 needed.

1. **Back up first** (optional, recommended). The page can't read out the stock firmware; if you want a copy, read it
   out with [M-Flasher](https://github.com/jvitkauskas/m-flasher). If Evenkeel is already on, **Back up** on the page
   saves your voices, multis and settings to a file.
2. Open `Evenkeel FM1.html` in Chrome or Edge and allow MIDI when it asks. The page holds the firmware and the
   sounds; nothing is downloaded.
3. **Connect FM-1**, then **Install Evenkeel FM1**: the FM-1 checks the package, restarts into its update mode and
   writes it (about a minute). Don't unplug it.
4. **Send the sounds**: half of the sample waves don't fit the package and go over next (about half a minute).
5. Updating later: the same steps with the newer page. Voices, multis and settings stay on the FM-1.

Evenkeel FM1 plays its own voices and sounds: it doesn't read other FM-1 firmwares' projects, patterns or samples.
Its own **Back up** files open in the emulator and restore on any FM-1 running Evenkeel FM1.

`SHA256SUMS` lists the files' checksums; `evenkeel-fm1-<version>.fwsc` and `sound-tail.bin` are the same package and
sounds the page holds, for other tools.

### Going back to stock, or if it goes wrong
- Any FM-1 installer can put another firmware on, M-VAVE's official V15 included
  ([The Firmware Hub](https://thefirmwarehub.com/) has them).
- Install cut off? Connect and install again: the FM-1 waits in update mode until it's done.
- Won't start? Two failed starts in a row drop the FM-1 into its update mode by itself; install again from the page.
- Keys held while switching on (0.9.28): **OCT−** goes straight to the chip's update mode (any installer, or the rescue
  script, finds it there); **OCT+** starts in safe mode (the settings' defaults, one core, the factory waves, Preset 1
  A1; the saved settings kept unless one is changed). Both are read before any voice, setting or sound loads.
- If no installer finds it, `fm1_rescue_evenkeel.py` (in the zip, and `firmware/bsp/tools/`) puts M-VAVE's stock
  firmware back through the chip's own update mode (its mask-ROM UBOOT):
  ```
  python3 -m venv ~/fm1-rescue && ~/fm1-rescue/bin/pip install pyusb libusb-package
  sudo ~/fm1-rescue/bin/python3 fm1_rescue_evenkeel.py V15.fwsc V16.fwsc            # check and back up only
  sudo ~/fm1-rescue/bin/python3 fm1_rescue_evenkeel.py V15.fwsc V16.fwsc --write    # then write stock
  ```
  The packages are M-VAVE's own (m-vave.com/download, PC Firmware); give it every version you have and it picks the
  one that matches the FM-1's bootloader. It reads and saves the whole flash before it writes anything. Mac or Linux;
  the script's header has the details.
- "Flash locked" on the page: Evenkeel couldn't confirm the FM-1's flash chip, so it stores nothing until it can.
  Install again, or go back to stock with the rescue script.

Status: 0.9.29 (24 Dec 2026). What changed in each version is listed below, newest first.

## Claude (or another assistant) at the FM-1's knobs

`tools/fm1-mcp/` is an MCP server: an assistant reads the voice or multi the FM-1 plays, finds any setting by name,
the voice's mode included, changes it (heard at once), plays notes for you to judge, undoes and redoes, switches
between voice and multi mode, and stores a voice or a multi when you ask. From 0.9.26 it also sets the FM-1's own
settings: PLAY (the arpeggiator, Turing machine, Markov chain, chords, tempo), master volume, the global effects. Its settings are the FM-1's own panel code built to WebAssembly (`dict.wasm`), so the names, ranges and units
are the firmware's. For the Claude desktop app it packs as a desktop extension, **Evenkeel FM1.mcpb**, on the Releases page
from 0.9.25 (double-click it; it carries four MIT/0BSD packages for USB MIDI); any other MCP app runs `node tools/fm1-mcp/server.mjs`. It needs Evenkeel FM1 0.9.23 or later; see its
[README](tools/fm1-mcp/README.md).

## Support

Evenkeel FM1 is free and stays free: a spare-time project, made and tested by one person. If it gave your FM-1 a
second life or saved you an evening, you can buy me a coffee: [buymeacoffee.com/bestchickcorea](https://buymeacoffee.com/bestchickcorea).
It's never needed: bug reports, voices you made and word of mouth help just as much.

## What's here
- `engine/`: the engine (`evkp.h`, `evkp.c`), the SY77's effects (`evkp_fx.*`) and the operator waves
  (`evkp_waves.inc`). C11, single-precision float (the FM-1's chip has an FPU), no library calls, no allocation.
  - FM elements: six operators with the SY77's routing (registers, feedback paths, accumulator, noise), its 16
    operator waves, the EGs with hold and loop, key and velocity scaling.
  - Sample elements from the pocket wave ROM, decoded as they play; drum sets.
  - Per element: the pitch EG, both LFOs, both filters with their EGs, resonance, the dynamic pan.
  - The SY77's polyphony: 16 FM and 16 sample element voices shared by all notes, up to four elements a note. A new
    note takes the oldest notes' voices (released ones first), which fade out over 64 samples rather than click.
  - Portamento (the voice's time and mode; CC 65 switches it, on by default as on the SY77), micro tuning (the
    voice's table, for the elements whose switch is on), and sample elements playing the FM element ("waveform = FM":
    the FM element's sound through the sample element's EG and filters; when the FM element takes the sample element
    back in, a sample of delay closes the loop, as on the hardware).
  - An arpeggiator (`evkp_arp.*`), an addition the SY77 didn't have: up, down, up-down, as played, random; 1-4
    octaves; 1/4 to 1/32 steps with triplets; gate or tie; latch; 40-240 BPM. It sits in front of the engine and
    plays each step on its sample. Since 0.9.13 the FM-1 uses only its latch, with the mode off, as HOLD.
  - Savings that make no sound: silent operators and wide-open filters are skipped, released notes end once they're
    below about -90 dB.
  - Work counters and a load model (`evkp_load`): the share of the FM-1's chip the work takes. The per-piece costs
    are measured (`tools/pocket_cost`); the one factor to the FM-1 assumes an SY77 FM element costs what one of the
    FM-1's DX7 notes does (about 5%). To be calibrated on the device.
- `web/`: the test bench (`build.sh`), the engine built to WebAssembly in a page that plays like the FM-1 (screen,
  four encoders, keys, computer keyboard, MIDI) with meters for processing, element voices, memory and flash, and a
  quality test per voice: A/B against Evenkeel's own take of the same phrase, the comparison figures, a verdict and a
  note, and a report to paste back.
- `waves/sources.txt`: where each wave of the wave ROM comes from. Waves are numbered as the SY77's (1-112, and the
  Drums 1 card's 12), so SY77 voices find a wave of the same kind; 62 of the 112 and all 12 drum card waves (piano, brass, winds, strings, organs,
  mallets, bells, drums) are recordings from Versilian Studios' two CC0 libraries, the Versilian Community Sample
  Library and VSCO 2 Community Edition; the rest (electric guitars and basses, choirs, the synth waves, effects) are
  Evenkeel's own synthesised waves.
- `desktop/`: Evenkeel's data in the pocket's formats: the pocket wave ROM (`PocketRom`) and voice banks (`PocketVoice`).
- `tools/`:
  - `fetch_libraries.sh DEST`: fetches just the recordings `waves/sources.txt` names (about 1 GB) from the two
    libraries on GitHub
  - `fm1_waves.py build waves/sources.txt VCSL VSCO EVENKEEL_WAVE_ROM OUT`: the wave folder: each recording trimmed,
    pitched by measurement (the libraries disagree on which C is middle C), looped where it sustains (struck sounds
    held at their post-attack level so they loop, as the SY77's short waves do), and set to the level of Evenkeel's
    wave of the same number, which was matched to the SY77's; `plan` and `paths` show what it would use
  - `evk_pocketrom WAVE_ROM_FOLDER pocket.ekpr --budget 256 [--wavs DIR] [--demo DISK out.wav "Voice" ...]`
  - `evk_pocketbank voices.ekpb DISK.T0x [...]`
  - `pocket_qa pocket.ekpr pocket-wavs WAVE_ROM_FOLDER voices.ekpb OUTDIR DISK.T0x [...]`: Evenkeel's takes
    (`OUTDIR/ref/NNN.wav`, encode them to MP3 for the bench) and the voice report (`OUTDIR/report.json`)
  - `pocket_engine_test pocket.ekpr pocket-wavs DISK.T0x [--nosavings] [--xm] [--wav out.wav] [voices]`: the two
    engines voice by voice (`--xm` switches every sample element of the voices with both kinds to "waveform = FM",
    since no disk voice here uses it)
  - `pocket_arp_test`: the arpeggiator's modes and step timing
  - `pocket_vf_test DISK ...`: the C reader of the SY77's memory against the desktop converter, every voice and multi
  - `gen_vf_presets OUT.inc`: the preset pan memories and micro tunings the reader needs (Evenkeel's rebuilds)
  - `pocket_multi_test pocket.ekpr pocket-wavs full-waves bank.ekpb OUTDIR SECONDS DISK ...`: each multi on its disk's
    song, both engines; the takes, the songs' events and the report for the bench (POCKET_MULTI_SOLO=n: part n alone)
  - `pocket_poly_test pocket.ekpr voices.ekpb`: the SY77's polyphony and stealing
  - `pocket_test`: the ROM's codec, resampler, budget, loops and levels
  - `pocket_cost pocket.ekpr`: what each piece of the engine costs, for the load model; `pocket_cost --fx
    engine/evkp_fx_cost.inc`: each effect type's cost, written where the engine reads it
  - `pocket_fx_test DISK ... [--wav DIR] [--bytes HEX]`: the FM1's effects against Evenkeel's, the same sound into
    both: every effect setting on the disks, and each type alone
  - `pocket_qa` and `pocket_multi_test` play through the voice's or multi's effects; POCKET_DRY=1 for without
  - `evk_pocketwaves engine/evkp_waves.inc`: the operator waves from Evenkeel's tables

## Build
The bench is a folder you open by double-clicking its page: no web server, no internet, nothing to install. It
needs no building unless you want to remake it (other disks, or after a change), on a Mac or Linux:
```
./build_bench.sh /path/to/DISK.T05 [more disks]     # add --quick to skip Evenkeel's takes and the report
```
It needs Evenkeel's source next to this folder, Evenkeel opened once (for its wave ROM), CMake, Python 3, Homebrew's
LLVM on a Mac (`brew install llvm`: Apple's clang can't build WebAssembly) and ffmpeg for the takes. Open bench/index.html when
it's done. By hand:
The engine alone needs only a C compiler. The tools use Evenkeel's core, from a copy of Evenkeel next to this folder:
```
cmake -S . -B build -DEVENKEEL_DIR=../evenkeel && cmake --build build -j4
```
The bench: `web/build.sh pocket.ekpr voices.ekpb report.json bench/index.html`, then the takes beside it as
`bench/ref/NNN.mp3`.

## Unreleased (for 0.9.30): elapsed-time checks compared signed
- Four checks of how long ago something happened compared unsigned against a stamp that can be ahead of the loop's
  clock. A stamp a millisecond early then wrapped to about 4 billion and read as "long ago". Now
  `(int32_t)(now - stamp) > N`, so an early stamp counts as recent:
  - `firmware/main.c`: when the effects come back after an overload, and when Auto takes them back to Full. Both
    stamps are written in the audio interrupt, which can run after the loop read `now`. It was guarded in practice,
    since the same interrupt also clears the quiet count those checks need.
  - `firmware/bsp/chip/usb_host.c`: the hub's 100 ms poll interval, stamped while a hub is set up, after the caller
    read `now`. An early stamp polled the hub at once instead of 100 ms later.
- Found from a bug in another FM-1 firmware, where a remote's "the computer has gone" check let go of held buttons
  mid-press. Evenkeel FM1 has no such check: its link can't press buttons or turn knobs.
- New test: `firmware/tests/check_elapsed.py`. It finds every stamp taken from the live clock and fails if one is
  compared unsigned against an earlier clock reading; it fails on 0.9.29. No change to the link, the parameters, the
  save format or behaviour otherwise.

## 0.9.29: a one-screen editor that explains itself; the tools on the emulator (24 Dec 2026)
- **Edit, on one screen.** The installer page's Edit tab opens a workspace that fits the window (1440×800 with no
  scrolling; it stacks on a phone):
  - a top bar with the voice, Play, Undo/Redo, Compare and Store;
  - six main controls (Volume, Brightness, Resonance, Attack, Release, Reverb mix) that move every element together;
  - a picture of how the voice is made that is also the menu: elements, each FM element's operators wired by its
    algorithm, filters, LFO, pitch envelope, effects, the mod matrix;
  - one editor for the part picked, with a plain sentence under every setting;
  - envelopes you drag, ↺ and double-click to go back to the loaded value, one undo step a drag;
  - All controls (every setting at once) and ⚙ for the FM-1's own settings.

  The settings come from the panel's own code (the assistant's dictionary, `tools/fm1-mcp/dictcore.mjs`), so names,
  ranges and units are the firmware's. Turning the FM-1's knobs shows up on the page.
- **The emulator gets the tools.** Under its panel, the installer page's Edit, Library and Sequencer work on the
  emulator as on an FM-1. They're answered by the firmware's own code: the update framing, the page's transfers, and
  the editor commands, now in `firmware/evk_edit.c`.
- The firmware is 0.9.28's with the new version number (one byte differs). The sounds are the same: no need to send
  them again.

## 0.9.28: by the community's best practices (23 Dec 2026)
Checked against the FM-1 firmware best practices (19 rules and a release checklist) and brought in line:
- **No doubles or 64-bit maths in the firmware** (rules 9, 10): PLAY's step timing in samples (256ths), the matrix's
  beat as whole beats and a fraction with each division a whole-number ratio, a voice's micro tuning in whole numbers
  (the same values for all 8.4 million inputs). `build.py` now stops if a software-double or 64-bit helper is linked
  (0.9.27 had 24). The app is 2.8 KB smaller than 0.9.27.
- **M-VAVE's full screen set-up** (rule 6): porch, gate, VCOM, voltages, frame rate, power and gamma, in M-VAVE's order
  (FM1 Open's `display_setup[]`, as the fm1-dev wiki and fm1-base send it), and the display on after the first clear.
  The newer FM-1s' panels show washed-out colours or no reds without it. Evenkeel has always run the panel at M-VAVE's
  12 MHz, the speed the rule's "safe" setting would fall back to, so no setting is needed. The update loader keeps its
  short set-up (its screen shows only progress).
- **A rescue key and safe mode** (rule 15): OCT- held at power-on, the chip's update mode; OCT+ held, safe mode.
- **Release notes** give the compiler, the source commit and what was and wasn't tried on a real FM-1
  (`dist/<tag>/NOTES.md`, added to the release by the workflow).
- Kept as it is: the package identity `FM-1_7073`. Installers recognise a firmware by it (no registry; our page and
  loader resume a cut-off install by it), so it stays fixed rather than counting up; our page compares versions.
- Not this project's shape: rules 1 and 3 (start from fm1-base, hardware through `plat.h`). Evenkeel predates them; its
  board layer is felucca-bsp's (MPL-2.0), and the same engine runs in the simulator and the browser emulator.
- Checked: the gold renders (576 exact), PLAY's generators, the settings, the matrix and panel tests, `test_mcp.mjs`,
  `test_install.mjs`, the page's Edit tab against the simulated FM-1, the emulator (a tempo LFO on the eighths). The
  screen set-up and the power-on keys run only on an FM-1.

## 0.9.27: a mod matrix and step lanes in each voice; MIDI clock (20 Dec 2026)
- **Mod matrix** (desktop Evenkeel's, smaller): 4 routes from a source (the LFOs and EGs, velocity, key, the wheels,
  aftertouch, breath, foot, expression, bend, random, 2 tempo LFOs, 2 step lanes) to a destination (pitch, operator
  level, cutoff, resonance, level, pan, LFO speed, vibrato, tremolo), with a curve, an element and operator, and
  smoothing; 2 tempo LFOs (4 bars to 1/32, six shapes, on the beat or restarting at each note); 2 step lanes of up to
  16 steps, jumping or gliding. Desktop Evenkeel's ranges and source and destination numbers (feedback and the effects
  sends left out).
- In the voice's record, where the SY77 keeps nothing: 57 bytes at 1216 (`evkp_mx_*` in `engine/evkp_vf.h`: a mark,
  the routes, the LFOs, the lanes, a check byte), or 21 at 1354 in a 4FM mono voice (its fourth element fills the
  record to there: no lanes). So it's stored, copied, backed up and auditioned with the voice, kept through a change of
  voice mode, and left out of SY77 files; a voice without one (every voice so far) plays exactly as before.
- On the FM-1: LFO, then LFO again for each route, the tempo LFOs and the lanes. On the page: Edit's Mod matrix, with
  16 ready-made ones (`web/installer/mxpresets.js`), Random and Clear. The assistant: every setting by name, and
  `mod_matrix` (ready-made, random, clear).
- **MIDI clock** in (USB and the TRS jack): its tempo for the lanes, the tempo LFOs and PLAY; its Start sets the beat
  to the start. Half a second without it, PLAY's tempo again.
- Costs: the app 8.1 KB larger (14.5 KB left), RAM 3.6 KB (11.3 KB left); 4 routes on 8 notes about 5% more of the
  processor (measured on a computer). The sounds are the same: no need to send them again.
- Checked: the gold renders (576 exact), `firmware/tests/mxtest.c` (the lanes on the eighths at 120 and 60 bpm,
  velocity to level, MIDI clock at 100 bpm, the 4FM mono block), the panel pages driven as the FM-1 drives them, the
  emulator (a tempo LFO swelling on the quarter notes), the page's Edit tab against the simulated FM-1, `test_mcp.mjs`
  and `test_install.mjs`.

## 0.9.26: the assistant gets multis and the FM-1's own settings (20 Dec 2026)
- The FM-1's settings (GLO, PLAY, the global effects rack) read and changed live from USB, applied the way the panel
  applies them (page command 0x7B ops 15 and 16; `evkp_ui_settings_write`). Not the bytes the firmware keeps for
  itself (its mark, the levels' fix, the voice to start on, the USB port's use) and not voice/multi mode (ops 4 and
  12 do that). Before, a page could only change them with a commit that restarted the FM-1.
- The MCP server (`tools/fm1-mcp`, 15 tools): multis (`list_multis`, `select_multi`, `describe_multi`,
  `store_multi`; a multi's parts named by their Internal voices), the FM-1's settings (`settings: true` in
  `list_parameters` and `set_parameters`; `play.on` is the PLAY button), `redo`, portamento time by that name, the
  vibrato in `describe_voice`, legato notes in `play_notes` (glides), reference topics `multi` and `play`. Multis
  work from 0.9.23; the settings need 0.9.26.
- Nothing else changes: the sounds are the same (no need to send them again), RAM the same, the app 184 bytes larger.
- Checked: `settest` (the settings written through the panel's code: refused bytes kept, PLAY turned on and off and
  heard arpeggiating, the global rack's first use, the octave), the gold renders (576 exact), PLAY's generators,
  `test_mcp.mjs` (52 checks) and `test_install.mjs` against the simulated FM-1, the emulator and the page loading clean.

## The MCP server (20 Dec 2026)
- `tools/fm1-mcp`: ten tools (status, describe the voice, list and set settings, undo, play notes, list and select
  voices, store, a sound-design reference). The settings come from `dict.wasm`, built from `engine/evkp_ui.c` with the
  wave ROM's info table and the factory memories: a change is made as a knob makes it, and the bytes that changed are
  written to the edit buffer (0x7B op 2; a new voice mode, made the FM-1's way, as a whole voice with ops 5 and 6).
- `make_mcpb.mjs` makes the Claude desktop extension's folder (then `npm install` and a zip: `Evenkeel FM1.mcpb`),
  with the licence and THIRD-PARTY-NOTICES.txt. The extension is attached to the 0.9.25 release.
- Checked: `test_mcp.mjs` against the simulated FM-1 (every tool; a mode change, then element 4 and the name, undone
  whole), and on an FM-1 from the Claude desktop app.

## 0.9.25: PLAY: hold, an arpeggiator, a Turing machine, a Markov chain, chords (19 Dec 2026)
- **PLAY** (HOLD in 0.9.13-0.9.24): a tap turns what the keys play on or off; held, its page (the kind, tempo, rate,
  gate, then the kind's own settings). The top bar says which is on. Off at power-on; the kind is kept.
  - **Hold**, as HOLD was (the kind at first, so the button does what it did).
  - **Arpeggio**: up, down, up and down, as played, random; 1-4 octaves; latch; each key made a chord first if one is
    set.
  - **Turing**: after Music Thing Modular's Turing Machine: a loop of 2-16 bits, its outgoing bit turned over by
    chance (Change 0 %: locked), read as a note of the scale (10 scales, any key) over 1-4 octaves from the root (the
    lowest key held, else the last one); the keys move it and don't sound.
  - **Markov**: learns from what you play which pitch class follows which (12 x 12 counts) and plays on in that
    manner, the octave nearest its last note around where you play; Change: how often any note of the scale instead;
    Learned: Forget it.
  - **Chords**: each key a chord: major, minor, 7, maj 7, min 7, sus 2, sus 4, power, octave, or the scale's own triad
    or 7th chord on that degree.
- The stepped kinds start their notes on the audio block's first sample, the block whole (what took the arpeggiator off
  in 0.9.13 was splitting blocks at its steps): up to 2.9 ms late, the steps' spacing true on average. They cost what
  the notes they play cost.
- The settings' old ARP and SEQ bytes hold PLAY's (the layout unchanged; bit 7 of seqClick marks them set, so a backup
  from before starts them at Hold, 1/16, 120 bpm, C major).
- The update loader built by pi32v2-llvm 23.1.8-2 too (8131 B; `--loader-llvm` no longer used): installed on an FM-1
  from the 0.9.24 and 0.9.25 test builds without a fault.
- Checked: the engine (`gentest`: the arpeggio's order and its steps within a block of their time, a chord arpeggiated,
  a locked Turing loop repeating in the scale, Markov playing back what it learned, the scale's 7th chord), the
  emulator driven through PLAY's pages and each kind, the voices bit for bit as before (gold: 576 exact), HOLD ALL OK.

## 0.9.24: a sequencer on the installer page; the FM-1's own step sequencer gone (19 Dec 2026; a test build, published in 0.9.25)
- **Sequencer tab** (`web/installer/sequencer.js`, ported from desktop Evenkeel's `core/Sequence.cpp`, `SongPlayer.cpp`
  and the disk reader in `VoiceFileDisk.cpp`): the song on an SY77 or TG77 disk file (tracks 1-15, the pattern track
  with its repeats, the tempo, the time signatures) or a MIDI file, played to the FM-1 over Web MIDI, each event sent
  ahead at its time, each track on its channel (a multi's parts). Mute, solo, loop, tempo, a jump to any bar, the
  FM-1's load while it plays. The song jobs 1-16 and pattern jobs 1-3, undo, the pattern track as text
  (`1 2 [ 3 4 ]x3 5`). Checked against the desktop's code on 21 SY77 disks: the same timelines, MIDI files and job
  results, byte for byte (`test_sequencer.mjs` runs the rest without the disks).
- **Saved** as a MIDI file (type 1), or **written into an SY77 disk file** (.T0x): the disk the song came from, or one
  picked, its voices and multis kept; the song area as the SY77 keeps it (header, a time signature a bar, the
  pattern table and track, each track's block, F1, F8 to the next 1 KB). The 21 disks written back read the same in
  the page and in desktop Evenkeel's own reader (the same timelines and MIDI files, byte for byte). Not yet loaded on
  an SY77.
- **Recording from the FM-1**: page command 0x7B op 13 has the FM-1 send the notes played on it (its keys, the TRS
  jack's MIDI in) out over USB until the page says stop or the link is new (`evkp_fm1.noteOut`); a count-in bar,
  replace or overdub, quantize.
- **The FM-1's own step sequencer removed** (engine/evkp_seq.c, its patterns, the panel's leftover step pages): the
  arrangement lives on the page. 14.5 KB of RAM back (its 7.2 KB of patterns and the flash state's copy of them) and
  3.7 KB of code. The kept state is version 2 (the settings alone); a version 1 state (with the patterns) still loads,
  its settings kept. Backups from 0.9.24 have no patterns part; older backups restore (their patterns ignored).
- Checked: `test_sequencer.mjs`, the simulated FM-1 (`TEST_EDITOR=24 test_install.mjs`), the page driven in a browser
  against it (a disk song played: every note sent at its time, every note let go; a mute, a job, undo, a take
  recorded, saved as a MIDI file and as a disk file), the voices bit for bit as 0.9.23 (gold: 576 exact), HOLD ALL OK,
  the emulator.

## 0.9.23: hear a file's voice before keeping it; effects, drum keys and multis in Edit (19 Dec 2026)
- **Audition**: in the Library, a file's voice plays on the FM-1 when you pick it (its edit buffer, nothing stored);
  **Back to the FM-1's voice** returns to the voice or multi it was playing. Page command 0x7B op 5 writes the edit
  buffer whole, its mode too; op 6 plays it as a voice of its own (`evkp_ui_rec_replaced`, leaving multi mode).
- **Edit**: the effects (mode, stereo mixes, the two modulation and two reverb units with each type's own settings,
  named as the panel names them), a drum set's 61 keys (wave, level, fine, shift, pan, outputs, alternate), and a
  **Multi** tab: name, effects and the 16 parts (voice, volume, pan, tune, shift, outputs), each change played at once,
  stored to an Internal multi (0x7B ops 8-12: `evkp_ui_mrec_changed`, `evkp_ui_store_multi_to`, `evkp_ui_select_multi`).
- **pi32v2-llvm 23.1.8-2** for the app (`pi32v2-llvm-23.1.8-2-linux-x64.tar.xz`, SHA-256
  `8d56aeb31eb3ea3ac9e75e103253961330e5fa3993469f5dc0b27ad9631902ef`), on Julius Vitkauskas' advice: the linker's
  `-pi32v2-far-thunks` in place of `-pi32v2-large-program` (a long-call thunk only where a 4-byte call can't reach: one,
  RAM code to `releaseNote`), and the anti-aliasing filter's two sections unrolled (`#pragma clang loop unroll(full)` in
  `aaRun`; evkp.c is built with `-fno-unroll-loops`): flash code 4,156 B smaller, RAM code 264 B smaller, anti-aliased
  sample voices some 10% faster than JieLi's compiler built them (his measurement). The update loader is still built by
  23.1.8-1 (`--loader-llvm`), byte for byte as 0.9.20-0.9.22 had it, until -2's loader is tried on an FM-1 (0.9.25: it
  was, and installs fine: the loader is -2's from 0.9.25 on).
- Checked: the simulated FM-1 (`TEST_EDITOR=23 test_install.mjs`: the audition, a multi read, changed, stored), the
  page driven in a browser against it (audition, effects, drum keys, multi), the engine (the audition from multi mode,
  a drum set, a multi's part changed and stored), the voices bit for bit as 0.9.22 (gold: 576 exact), HOLD ALL OK, the
  emulator.

## 0.9.22: a librarian and an editor on the installer page; interrupts on at the end of the start (19 Dec 2026)
- **The installer page in tabs**: Install, Library, Edit, Your waves.
- **Library** (`web/installer/library.js`): the FM-1's Internal memory read (0x73, 48 bytes at a time) beside a file:
  SY77/TG77 disk files, SY77 SysEx (desktop Evenkeel's `core/SysEx.cpp`, ported), DX7 / DX7II / TX802 and TX81Z /
  DX21 / DX100 banks, Evenkeel backups and voices. Voices and multis put, swapped (multis follow), renamed, cleared;
  voices bring the pan memories and micro tuning they use. Only the changed parts are sent (0x74), then kept (0x75).
  Out: SY77 SysEx (a voice, the bank), DX7 SysEx (a voice, 32-voice banks: one FM element on a DX7 algorithm),
  Evenkeel voice and bank files.
- **DX7 voices**: each algorithm wired in the SY77's own terms (input sources, registers, the accumulator), checked
  against the DX7's chart (all 32, `test_library.mjs`); the X-Factory EG and output-level tables, msfa's level scaling,
  pitch EG and LFO arithmetic. **Four-operator voices**: the 8 algorithms on OP1-OP4, the TX81Z's waves as the SY77's
  first 8, its EG on the SY77's segments, its 64 ratios.
- **Edit**: the voice being played, every setting, each change played at once (page command 0x7B: the panel's edit
  buffer read, written, stored to a slot, another voice taken in; `evkp_ui_rec_changed`, `evkp_ui_store_to`,
  `evkp_ui_select`). The algorithm rewires the operators as the SY77's job does.
- **Interrupts on only at the end of the start**: felucca-bsp's `irq_restore` always ran `sti`, so the first flash read
  or chip test turned them on before `fm1_irq_enable_all`, and the audio interrupt rendered while the engine was still
  being set up. Now it turns them back on only if `irq_save` found them on (`fm1_irq_live`).
- Checked: the simulated FM-1 (install, sounds, backup, restore, the librarian's reads and writes, the editor, your
  waves: `TEST_EDITOR=1 test_install.mjs`), `test_library.mjs`, the voices bit for bit as before (gold: 576 exact),
  HOLD ALL OK, the emulator; and on an FM-1.

## 0.9.20: built by an open compiler (19 Dec 2026)
- **The open toolchain**: the firmware, the app and its update loader, is built by Julius Vitkauskas's
  [pi32v2-llvm](https://github.com/jvitkauskas/pi32v2-llvm) (release 23.1.8-1, LLVM 23.1.8 at 580601c) instead of
  JieLi's compiler: no closed tools from source to package. The sound is the same bit for bit; the firmware is 9 KB
  smaller and the effects run 7-15% faster (sample voices 2-4% slower). JieLi's AC79 SDK's three Apache-2.0 files
  (the first-stage loader, two config blobs) are still in the package.
- Build: `firmware/build.py ROM.ekpr P1.img P2.img --keep-split 184426 --version 0.9.20` with pi32v2-llvm's `bin`
  directory in `--llvm DIR`, `$PI32V2_LLVM` or `~/.pi32v2-llvm/bin` (the release's `pi32v2-llvm-23.1.8-1-linux-x64.tar.xz`,
  SHA-256 `8d013f7bd8491f7328cb08789554fac22fdd7e6a43b58513aa7281c6c7c9e198`); JieLi's toolchain isn't needed.
  `--compiler jieli` builds with JieLi's as before. The open build needs `-mllvm -pi32v2-large-program=true` (calls
  between the RAM and flash code are more than the 4 MiB a short call reaches) and `-fno-unroll-loops` on `evkp.c`
  (unrolled, its RAM code is 3.7 KB more than the 24 KB it has); `-ffp-contract=off` keeps the floats as JieLi's.
- The effects start clean after a voice change: their balance and level are the new voice's at once (they glided
  from the last voice's), and their LFO and output rings restart.

## 0.9.19: your own waves, one wave list, a newer USB host (19 Dec 2026)
- **Your own waves**: the installer page swaps the wave ROM for WAV files (`web/installer/wavrom.js`, a port of
  `desktop/PocketRom.cpp`): converted in the browser, sent into the tail's flash (0x93000-0xE0000) with two new
  commands (0x77 write, 0x78 check and play; `firmware/evk_page.c` has the format: an `EKSW` header, the waves' names,
  an EKPR). Named files (`026 ….wav`, `c003 ….wav`) take their wave, the others fill from wave 1; unreplaced waves
  stay built-in (free when in the package: an entry's offset with bit 31 set; copied or shortened when not). Each is
  set to the level of the built-in wave it replaces; the screen shows your files' names. Back to the built-in waves is
  Send the sounds. The engine plays a swapped ROM through `evkp_set_rom_swap` (`romSwap`).
- **One wave list**: the card's 12 drum waves are waves 113-124 after the 112; the Source list has no "Card wave"
  (the voice data keeps them as the SY77 does, source 1), and drum keys lose their Source.
- felucca-bsp's USB host (2026-12-17, `usb_host.c` and its headers: a 512 B configuration buffer, hub ports retried as
  the root port, slow devices reset again, SET_ADDRESS again after a reset); the codec started before the screen (no
  pop at power-on, fm1-base 85fb705); the effects' setup compiled small (`configure`, 12 KB of program space back).
- `make_site.py` takes the wave ROM too: `make_site.py PACKAGE.fwsc sound-tail.bin VERSION OUT.html ROM.ekpr`.

## 0.9.18: TRS MIDI in, a USB keyboard, large type (10 Dec 2026)
- **TRS MIDI in**, always on: fm1-base's `device/midi_uart.c` (Charles Vestal, MPL-2.0; from Felucca 1.0) as
  `firmware/midi_uart.c`: PH8, UART1 RX at 31250 baud, DMA into a ring, polled from TIMER5 beside `usb_poll`, into
  usb.c's MIDI ring as source 2 (cable 1). fm1-base's `tests/trs_test.c` passes against it.
- **GLO, USB and view, USB port: Computer / Keyboard**: the BSP's USB-MIDI host (`FELUCCA_USB_HOST`, from Melodee;
  `docs/USB_HOST.md`) for a class-compliant controller through a powered hub (the port gives no power). Every power-on
  starts as the computer's device; Keyboard takes over 3 s later only if no computer has configured the FM-1, so
  the page and updates always find it. A lost keyboard lets its notes go.
- **Large type**: hold GLO for the page's four settings large, a row each (the knobs still work; a tap still opens
  GLO). GLO, Large view On: each knob's name and value large for 1.5 s as it turns. The fonts drawn twice their size,
  sampled between their pixels, so no larger font is stored. The settings' last byte (a pad) holds both.

## 0.9.17: FLOW, the battery, the real version (10 Dec 2026)
- **FLOW** (the REC button): the voice's signal flow. An FM element's algorithm: its six operators in the order they
  run (OP6 first); what goes into each (from another operator through a register, blue; feedback, amber; from the
  one just before, the short arrow; the sample element, the accumulator and noise as W, S and N tags); what each
  adds to the output (green, down to the line going out); a bar for each operator's output level. A sample element:
  its source and its two filters. Then the whole voice (its elements, the effects, out), and the sound itself live
  below: the output, every second sample, in a ring the effects' render fills (`evkp_fm1.scope`), steadied on a
  rising zero crossing, taken once a frame, 20 frames a second while FLOW shows. Hold EDIT and press a white key for
  another element.
- **The battery** at the top right: ADC ch3 (PB1's divider), every 2 s, smoothed, on the stock firmware's scale as
  fm1-x0x (Charles Vestal), Melodee and dxsloop read it (591 full, 561 two thirds, 531 a third); a bolt on USB power
  (there's no charging line). FLOW shows the raw reading.
- The FM-1 tells the page its real version (0.9.13-0.9.16 said 0.9.12): `firmware/build.py --version`.

## 0.9.16: the factory voices' sustain (10 Dec 2026)
- 98 of the 128 factory voices had FM operators (658 in all) whose last key-on step was left at rate 63, level 63:
  after the decay the note jumped back to full and held there. Short notes never got that far; held ones (HOLD most
  of all) faded, then restarted, or one part came in late when its operator got there. Each such operator's Level 4
  is now its Level 3: the note sustains where its decay got to (`evkp_fm1_fix_sustain_voice`; the images
  `recovered/Evenkeel FM1 Factory P1/P2 (0.9.16, sustains fixed).img`).
- Internal's copies of factory voices (the same name and voice mode) are fixed the same way, once, at the first start
  ("Internal: sustains fixed"; settings.levelled 2), and kept in silence. Voices of other names aren't touched.
- The sample elements' envelopes that rise again after a dip (Upright, Saloon Pno, Archtop, and the strings' and
  pads' swells) are as they were: some are meant.
- Checked: the voices left alone render bit for bit as before (gold), HOLD's cases, the Internal fix (every copy
  then equals its fixed factory voice; a second run changes nothing; a renamed voice untouched), the install, sounds,
  backup and restore against the simulated FM-1. Build: as 0.9.13's, with the (0.9.16, sustains fixed) images.

## 0.9.15: both flash chips named (10 Dec 2026)
- Evenkeel FM1 has always run on both FM-1 flash chips: the first units' Puya P25Q80 (85 60 14) and the UC25HQ80
  (B3 60 14) of the units sold since autumn 2026, and any other standard 1 MiB SPI NOR. But only the first ID was
  written in the app (the others passed the general test), so The Firmware Hub, which looks for both IDs in the
  package, listed it for the first FM-1s only. Both are now named in the app (`fl_known`, kept as words). Nothing
  else changed.

## 0.9.14: no skips under a held note (10 Dec 2026)
- A held note (HOLD) skipped now and then, like a CD. Two causes, both fixed:
  - The settings were written to the flash 3 s after a change once no key was down, and the audio stops while the
    flash is written (it plays from the flash): with HOLD that was mid-note. The MASTER knob's wobble (a step or two
    on its own) counted as a change. Now the settings are kept only in silence (no key down, nothing held, no element
    sounding), and the knob has to move by 3 before it counts.
  - Effects quality Auto went to Light under load and back to Full a few seconds later, emptying the effects each
    time; near the limit, under a held chord, that repeated. Now Full (and the effects after Effects off: too busy)
    come back only in silence, and the change of quality empties only the effects, no longer the dry signal's short
    alignment buffers (which dropped the whole sound for up to a few dozen samples).
- Checked: the 576 voice renders bit for bit as before (gold), HOLD's 16 cases, quality switches under held chords
  (the dry sound carries on), the install, sounds, backup and restore against the simulated FM-1.

## 0.9.13: FLT, MIX and HOLD in place of the arpeggiator and sequencer; no load test at start (10 Dec 2026)
- Evenkeel FM1 is for sound design: the arpeggiator's modes and the step sequencer are off the panel. Their timing
  split the audio blocks (each piece a render of its own, the setup again each time), which on a busy FM-1 made them
  stumble; the engine renders whole blocks again.
- **FLT** (the ARP button until now): the current element's two filters, then their resonance and sensitivity, one
  press away (in EDIT they were pages 23-36). Hold EDIT and press a white key for another element.
- **MIX** (the SEQ button): the voice's elements side by side, a page each for level, detune, note shift and pan; in
  multi mode the 16 parts' volumes and pans.
- **HOLD** (the PLAY button): notes sound on after the keys are let go (the panel's or MIDI's), until a new chord
  replaces them or HOLD is pressed again (the arpeggiator's latch, with its mode off: `evkp_arp.c`). It shows at the
  top right and lights PLAY. It starts off at power-on; a new voice lets the held notes go. REC does nothing for now.
- The start: no load test, no Load test / Effects / Chip screens. Only the engine's rep loops are checked against
  its C (a few ms, silent, as before), and the FM loop is the one every FM-1 measured fastest (the whole-number one).
- The settings' arpeggiator and sequencer bytes and the patterns stay where they were, unused, so 0.9.12's backups
  still restore and the settings carry over. The wave ROM is split where 0.9.12 split it (`build.py --keep-split
  184426`), so sound-tail.bin is 0.9.12's and an FM-1 updated from 0.9.12 needs no new Send the sounds.
- Checked: the 576 voice renders bit for bit as 0.9.12 (gold), HOLD in 16 cases (keys, MIDI, a new chord, on and off
  mid-note, a new voice), the install, sounds, backup and restore against the simulated FM-1, the emulator's pages.
- Build: `firmware/build.py recovered/fm1.ekpr "recovered/Evenkeel FM1 Factory P1 (as the emulator held it).img"
  "recovered/Evenkeel FM1 Factory P2 (as the emulator held it).img" --keep-split 184426` (0.9.12 rebuilds byte for byte
  from these without --keep-split).

## Names (5 Dec 2026, after 0.9.12; the firmware unchanged, byte for byte)
- Evenkeel FM1's own names no longer use the SY77's: engine/evkp_sy77.* is engine/evkp_vf.* ("vf": the voice-file
  format), EVKP_SY77_* is EVKP_VF_*, evkp_sy77_* is evkp_vf_*, the browser exports sy77_voice/_multi/_unpack are
  vf_voice/_multi/_unpack, and the tools gen_vf_presets.cpp and pocket_vf_test.cpp. Desktop Evenkeel's Sy77Disk.h is
  VoiceFileDisk.h (0.28.2). The text still says which files Evenkeel FM1 reads.

## 0.9.12: the FM element's setup once a note (5 Dec 2026)
- **What 0.9.11 measured** inside the FM elements (an FM chord held, 6 + 6 voices): the operators' loops 18 % of
  each half, their EGs 10.5, the control steps 8.5, the output (float, filters, pan) 10, the setup 4.5, the sum 4.5:
  the loops a third, the rest around them.
- **The setup, once.** Which input each operator reads, its gain in whole numbers, the sum's switches and which
  operators write the feedback registers were worked out every block (32 samples); now at the element's first block,
  and again only when its voice is edited under its notes (evkp_synth.voiceGen, bumped by the edit). They live where
  a sample element keeps its wave's state (an FM element has none: a union, no more RAM). The zero input is a
  buffer in RAM never written, not a local filled each block.
- **No copy for "waveform = FM" when nothing takes it:** the FM element adds its output to the note's fmOut only
  when an element of the note plays "waveform = FM".
- The work-out itself (fmInputs) is in the flash, called through a pointer: it runs once a note, and the RAM's
  code room (24 KB) had no space for it (516 bytes left now, the setup gone from renderFmInt).
- Bit for bit as before: all 192 voices; FM voices edited mid-note (43); FM + "waveform = FM" voices edited mid-note
  (93, perf/abfm.c and abxm.c against 0.9.11's engine).

## 0.9.11: the FM element's timing, one set a core (5 Dec 2026)
- 0.9.10's parts added up to about three times the FM elements' whole time (its EGs read over 127 %): both cores
  added into one set of counters, which the firmware cleared as it read them. Now each core keeps its own
  (evkp_prof_fm[core], written only by that core) and they are never cleared: the report takes the difference
  since its last look.

## 0.9.10: where an FM element's time goes (5 Dec 2026)
- **Timing points inside the whole-number FM element** (renderFmInt, EVKP_PROF builds): its setup each block, the
  control steps, the operators' EGs, the operators' loops, the sum, and the output (to float, the filters, the pan),
  each in evkp_prof_fm[] (both cores' FM elements together). The page shows them under "Inside the FM elements"
  (load report: 52 bytes, b[46..51]). A measurement build: what the next FM pass goes after comes from it.
- The licence notes: LICENSES/UIowa-MIS.txt (the University of Iowa recordings in some waves: free for any use,
  credited); the installer page's footer names the sounds' sources.

## 0.9.9: faster sample elements; the licence notes (5 Dec 2026)
- **Sample elements in runs.** renderWm read and wrote its wave's state in the element's struct every sample (some
  20 loads and stores a sample, about 7 cycles each on the FM-1). Now it works in runs (to the next control step or
  the end of the EG's run): the source first (wmStream for a sampled wave: the interpolation, the ADPCM decoder's
  place and state in locals through the run; a single cycle or Morph, a model, or FM in, each in its own loop),
  then the EG across the run. Bit for bit as before: all 192 voices, and every model wave, every single cycle and
  sampled waves, plain and with drive, crush and tap, a bend and odd block sizes (perf/abwm.c, 312 cases).
- **The lettering's licence.** The panel's lettering stays DejaVu (its own free licence; everything else that ships
  is CC0). Each release folder now carries LICENSES/ (DejaVu.txt and the AGPL), and the installer page's footer
  says so. The 32 single cycles are AKWF's (CC0).

## 0.9.8: the Analog pulse centred (5 Dec 2026)
- **Analog's pulse** (its Pulse wave, and Square, and the sub) took its mean the wrong way: it added 2 pw - 1
  instead of taking it away, so away from a 50 % width the wave sat off centre (PWM Pad: a large DC offset, headroom
  lost before the limiter, a thump where a note starts). Now centred. Square and the sub (50 %) are as they were; no
  factory voice changes (all 192, bit for bit). Desktop Evenkeel 0.28.1 has the same fix with the engine.

## 0.9.7: Effects quality Auto (5 Dec 2026)
- **GLO > Effects quality: Auto** (now the default for new settings; an FM-1 already set keeps its choice). The effects
  run at Full; when a half takes over 85 % of its time, the first step is the effects to Light (about 30 % less of
  their time on a busy rack, and the second core's room goes to the notes), before any voice fades or the effects go.
  The screen says "Effects to Light: busy". Full again comes last on the way back: once every voice is back and the
  load has stayed under 60 % for about 4 seconds ("Effects Full again"). Each switch starts the rack empty (a tail cut
  once). The page shows "effects at Light (Auto, busy)" while it lasts (load report b[34] bit 7).
- The assembly trial ends here: rep stays on the operators' sum (14.5 cycles an element in C, 10 under rep; 8 notes
  134 % -> 131 %), the rest is C.

## 0.9.6: the page's report fixed; rep kept only where it pays (5 Dec 2026)
- **The page's load report, fixed.** The firmware's message buffer (bsp/chip/ota.c) held a 32-byte body; the load
  report has been 36 bytes since 0.8.9 and 46 in 0.9.5, written past the buffer's end. It worked by chance until
  0.9.5, when the page showed nothing. The buffer now holds 64.
- **rep on the pan: right, but slower.** With the count fixed (0.9.5) both loops matched C bit for bit; the pan's
  loop then took 33 cycles a sample under rep against 30 in C (0.9.4's 19 was the second pass not running). Its
  floating-point chain waits on each result; C hides that by doing left and right together, which rep's 32 bytes
  can't hold. Back to C.
- **rep kept on the operators' sum** (whole numbers: a load, a load, an add, a store), and now timed at the start:
  the page shows it a element in C and under rep.

## 0.9.5: rep, the count register (5 Dec 2026)
- 0.9.4's start check found rep differing from C (both loops: C kept, the pan's loop 30 cycles a sample in C, 19
  under rep). One cause found: the pan's two passes used one count, and the hardware loop likely counts its register
  down; the asm told the compiler the register was kept, so the second pass ran with what the first left. Now each rep
  takes its count as changed ("+r").
- Each loop goes on by itself (evkp_rep_on: 1 the pan, 2 the operators' sum), as its own check passes.
- rep_diagnose at the start: copy, add in place, add, float multiply and the pan's side under rep against C at counts
  1..16, how many times a count of 5 ran, and what the count register held after; the page shows them (load report:
  46 bytes, b[38..45]).

## 0.9.4: the hardware loop in the voices (5 Dec 2026)
- **rep, at work.** 0.9.3 measured it: a 16-bit sum's element 14 cycles in the compiler's loop, 5.5 under rep (runs
  of 16 at most: longer runs sum wrong). Two of the voices' loops now run under it, in runs of 16 (EVKP_REP, the
  FM-1's build only): the pan into left and right (panRun: every element, every sample; its 12 instructions too many
  for rep's 32 bytes, so it goes as two passes, left then right, each the same operations in the same order as the
  C loop) and the FM operators' sum (accAdd, whole numbers).
- **Checked on the FM-1 itself, at every start.** Before the load test, evkp_rep_check runs both loops both ways on
  made-up samples (runs of 1 to 40) and compares them bit for bit; then again a hundred times with the key scan's
  timer nesting into them (the audio held off a moment), as it nests into the render. rep is used only if both pass;
  otherwise the C loops stay. The page says which, and the pan's loop in cycles a sample both ways.
- **Tried and left out:** the FM operator's loop two samples a pass (the compiler then keeps fewer values in
  registers: three or four reloads from the stack a pass, more than the branch it saves), and the filters' loop under
  rep (16 instructions: past rep's 32 bytes, and each sample needs the one before).
- The chip test's older measurements (multiply-add, loads, flash, conversions) are retired for the RAM they ran from;
  their numbers are in main.c.

## 0.9.3: the hardware-loop test, done right (5 Dec 2026)
- 0.9.2's chip test read 0 for rep: one run of 1024 hadn't looped at all (the count is likely held in fewer bits).
  Now the test first finds the longest count, 1024 down to 16, at which rep sums the same as the C loop, and times
  1024 elements in runs of that length (a call each run included). The page says which length; "summed wrong at
  every count" if none. The load report is 37 bytes (b[36]: that length as a power of two).

## 0.9.2: Internal to the new levels, emptying a slot, the settings fixed, FM loop and hardware-loop trial (5 Dec 2026)
- **The settings, fixed.** Bytes 28-63 of the settings were spare in 0.8.2; from 0.8.3 the new settings went there one
  build after another, while the firmware kept the voice to start on in "the first spare bytes", which moved with
  each build. So an update could read the old start voice as Effects quality (Light), Effects from (Global, with an
  empty rack: no effects) or Output: what 0.8.x sounded like at times. Now the layout has its own number (magic 0xE9),
  the start voice its own bytes (lastMem, lastK at 61-62), and an older block (0xE8) keeps bytes 0-27 (keys, MIDI,
  arpeggiator, sequencer, play mode) and starts the rest afresh (evkp_ui_settings_migrate): Effects quality Full,
  Effects from each voice, Output Limiter.
- **Internal to the new levels, once.** Internal's voices that are copies of a factory voice (its name and voice mode
  found in Preset 1 or 2) take that voice's 0.9.1 levels: its volume and its elements' or keys' levels, nothing else
  (evkp_fm1_relevel_internal). On the FM-1 at the first start (stored about a minute in, "Internal: new levels" and
  how many), in the emulator when it loads a kept Internal.
- **SAVE: Action** (its fourth card): Store the voice, or Empty the slot (as a fresh bank D). Storing over another
  voice says so: "Stored / I A04 over Smoky Alto".
- **The whole-number FM loop by its inputs** (renderFmInt, the loop the FM-1 picks): an operator with no inputs, or
  only the first, doesn't load the others (about 7 cycles a load), and each run's last sample is outside the loop, so
  the loop has no test in it. Bit for bit as before (all 192 voices, every FM loop).
- **The hardware loop, measured.** The assembler takes `rep rN { ... }` (up to 16 instruction words; the count in a
  register): the chip test's last two numbers are a 16-bit sum's element in the compiler's loop (a load, an add, a
  counted branch back) and under rep (no branch). The FM operator's loop is longer than rep can hold; what rep saves
  on short loops decides whether the mixing and filter loops are worth writing so.

## 0.9.1: one loudness for everything, and the output's dynamics (4 Dec 2026)
Loudness here: the loudest 100 ms of the first 1.5 s (a 100 Hz high-pass first, so the bass doesn't rule), through the
whole instrument (bench tool loud.c): a voice's C major triad at C4, velocity 100 (a kit's kick, snare and hat); a model
wave alone on one sample element at C4. Before: the 128 factory voices from -40 to -16 dB (half of them -33 to -25),
the 56 model waves from -43 (Shamisen) to -10 dB (Marimba, its peaks over full scale).
- **Every model wave at -24 dB** (their entries' levels; waves/models2.txt and the 32 of the recovered ROM).
- **The output 14 dB up** (the master gain 6.4 at MASTER 127, was 1.28), and **every factory voice levelled to -18
  dB** at it (tools/level_voices.py: its volume first, then its elements' or keys' levels): 123 of 128 within 1.5 dB
  (95, 160, 174 and the two kits short of it, their levels already at the top). Peaks under 1.12 of the codec's 2.
  Voices stored in Internal before keep their own levels, so they are 14 dB louder now (the limiter holds them).
- **GLO, Effects, Output: Limiter** (the default), **Glue + limiter**, or **Off**. After the master gain, in runs of
  16 samples, each run's peak looked at first (16 samples of look at no delay): the limiter never lets it past 1.8
  (the codec clips at 2), down at once, back over 80 ms; glue a 3:1 compressor above 0.35 (9 dB under full scale,
  followed with a 5 ms attack and a 150 ms release) with 3 dB back, then the limiter. A few dozen operations a run.

## 0.9.0: three new engines: Analog, Wave morph, Synth drum (4 Dec 2026)
0.8.9 on the FM-1: two cores, the second's deepest stack 2400 B of 4352; Hall Grand 4 notes 66-75 %, 8 notes 139-146 %.
- **Analog** (engine type 5, evkp_models.c): two band-limited oscillators (PolyBLEP saw, square and pulse; a
  triangle; a stack of three detuned saws), oscillator 2 at an interval or detuned or hard-synced to oscillator 1 (at
  1 to 4 times its pitch), a sub oscillator an octave down, noise, pulse-width modulation by its own LFO, and drift.
- **Wave morph** (type 6, played in evkp.c): two of the 32 single cycles from their RAM copies, blended (A to B), the
  blend moved by a sweep over time, an LFO and velocity. Both waves take a copy slot (four in all); without two free
  it plays wave A alone.
- **Synth drum** (type 7): kick and tom (a sine falling to its pitch), snare (two body tones and band-passed wires),
  closed and open hat (six metallic squares through a high band), clap (three quick bursts and the room), rim,
  cowbell; tune, decay, tone, snap, pitch sweep, key follow, noise. A drum ends its element when it has died away.
- 24 new model waves (Models 33-56, wave numbers 189-212: waves/models2.txt, added by tools/model_rom.py to the ROM):
  8 Analog, 6 Morph, 10 drums, levels set to sit with the 32 (sustained about -31 dB, drums' first 50 ms -24 dB, one
  sample element at C4). The ROM grows by 24 entries, so the sounds' tail changes: the Evenkeel page sends it again.
- The element's model pages (EDIT, a sample element on Models): Analog 11 settings, Wave morph 8, Synth drum 8.
- On the computer: each new wave's element 3-4 us a half (the old models 3-11 us); all 192 bank voices sound the same.

## 0.8.9: the second core's stack; the effects last to go (4 Dec 2026)
- **0.8.8 lost its second core.** Its notes ran there on the second core's stack, 2816 bytes; the render's frame was
  3352 (the three element loops inlined into one function, their buffers added up), so the first half with notes there
  ran off the stack: a fault, the core given up, barred until power-off (the load test said 1c). Now the element
  loops are functions of their own (the deepest path about 2.3 KB) and the second core's stack is 4608 bytes.
- **The effects are the last to go under load.** On one core a voice fades first; the effects go only once one note's
  worth is all that's left (they had gone first: the dry sound, and the effects back only after a quiet moment, what
  0.8.8 sounded like on one core). On two, the second core's share of the notes comes down first.
- The screen says so when the effects go off for the load and come back, and when the second core is given up; the
  Evenkeel page shows one or two cores, why the second was given up, its deepest stack and whether the effects are off.

## 0.8.8: the notes on both cores, a global rack of its own (4 Dec 2026)
0.8.7 on the FM-1, Hall Grand, 3 notes: the first core 71.5 % (FM elements 44, sample elements 21), the second 32.5 %
(the reverb units 30, of which their networks 6); the effects' cold and warm runs the same (the flash's cache is no
matter). The first core was the limit and the second two-thirds idle.
- **The notes on both cores.** The second core does the effects for the last half, then some of the notes; this core
  the rest, at the same time (evkp_render_groups_core, evkp_split_assign, the render hook synth.render, main.c's
  dual_render). How much the second core takes (share: an FM element 2, a sample element 1) follows the two cores'
  times half by half: more while it finishes first, less when this core waits for it. Its output is checked as the
  effects' always were (finite, in range); a failure retires it (one core from then on). The same sound: on the
  computer, split any way, every bank voice within -115 dB of one core's (only the order of the sums differs). The
  arpeggiator's and sequencer's notes still land on their sample: the hook runs for each stretch between them.
- **The FM operators' amplitude in runs of 16 samples** (4 before): their EG still steps each sample; the amplitude is
  worked out once a run and ramped across it. And a sample element's EG and amplitude the same way (they were worked out
  each sample). All 192 bank voices, every FM loop: level within 0.11 dB, brightness within 0.35 dB, attacks
  included. On the computer 16 % fewer instructions for Hall Grand's 4 notes.
- **The half-rate units in three passes** (the input filtered down, the effect, the output filtered up and mixed),
  each a tight loop: the same sound bit for bit.
- **The global rack, its own pages.** With Effects from: Global, the FX page is the global rack's, condensed: Global
  effects (Effects from, Effects quality, the Modulation type, the Reverb type), Modulation, Reverb, Reverb 2 or delay
  (each its type, balance and first two settings). It is one chain for everything: both output groups summed into it,
  Modulation -> Reverb -> Reverb 2 or delay (the rack's mode 2, with Modulation 2 and the stereo mixes off).

## 0.8.7: the global effects rack (4 Dec 2026)
- **Effects from: Each voice / Global** (GLO page 4, under Effects quality, and the FX page's first card; kept with the
  settings). Global: one rack for every voice and multi, in place of their own (the same SY77 effect section, so it
  costs what a voice's does, and no more: never both). Switched on the first time, it starts as a copy of what is
  playing; the FX page then edits it (the voice's own effects are left as they are). Its tails ring on across a change
  of voice or multi. The settings keep it in 29 of their spare bytes (fxGlobal at 29, the rack at 30-58).
- The Evenkeel page shows the reverb networks' own share of the effects' time (inside the reverb units'), and the
  load test's effects message the first, cold run of each (in brackets: the flash's cache not yet holding the code).
- 0.8.6 on the FM-1: the load test 32/32/32/100/212 (4 notes 131 -> 100, 8 notes 255 -> 212); the chip: a float
  multiply-add 5.1 cycles, a RAM load 7.0 (6.8 with the other core reading RAM: no contention), a byte from the flash
  7.1 in its cache and over 255 missing it, int16 -> float -> int16 18.6, the float chain from the flash 4.9 (code in
  the flash's cache runs as fast as from the RAM).

## 0.8.6: fewer trips to memory (4 Dec 2026)
0.8.5's chip test: a float multiply-add 5.3 cycles, four at once 4.9 (no overlap), a whole-number one 4.9, a 16-bit
load from RAM 7.0, a byte from the flash past its cache over 25, int16 -> float -> int16 17.3. The FM-1 is bound by its
loads and stores, not its arithmetic. So, each a rule for all the engine and the same sound bit for bit (all 192 bank
voices with each FM loop against 0.8.5's renders; the effects against 0.8.5's on the 44 types):
- **The EG in a register.** An operator's EG stepped a run of samples at once (stepEgN): the level loaded and stored
  once a run, not each sample.
- **The filters and the pan in registers.** The FM loops and the sample element run their filters and their pan over
  each run between control steps (filterRun, panRun), the state held in registers, not loaded and stored each sample;
  and their buffers are marked restrict, so the compiler knows a store to the output can't change the settings.
- **The effects:** the delay lines' clamp to 16 bits in whole numbers (min and max, no branch); the reverb network
  (fdnProcess, Full) in the RAM; the units' buffers restrict.
- The sample-by-sample FM loop (0) moved to the flash (only for an element whose operator takes feedback from a later
  one, and the load test), for the room.
- **The key scan at 5 kHz** (the BSP's 10 kHz took 5 % of every half: its LED pulses wait inside it); a frame of the 11
  columns is 455 Hz. USB polled at 1.7 kHz.
- **The chip test, again:** the flash chain fixed (0.8.5's was worked out by the compiler, 0), the flash read both in
  its cache and missing it (now in whole cycles, up to 255), and the RAM load again while the second core reads RAM
  flat out (do the cores slow each other?). Its buffer is the halves' (4 KB of RAM back).

## 0.8.5: the chip's own speeds (4 Dec 2026)
- At start, after the load test, seven short loops timed with interrupts off (main.c, chip_test), in tenths of a cycle
  an operation: a float multiply-add in a chain and four at once, a whole-number multiply-add in a chain, a 16-bit load
  from RAM, a byte from the flash 64 bytes apart (a cache miss each), int16 -> float -> int16, and the float chain run
  from the flash. Shown on the screen third ("Chip, 1/10 cycles an op") and on the Evenkeel page. 0.8.4's numbers had
  one FM element at about 20 % of a half (some 1,600 cycles a sample) and one hall reverb at 30 %, far more than the
  code's instruction counts: these say which of the chip's parts is the slow one.

## 0.8.4: where the time goes, and the effects sleep sooner (4 Dec 2026)
- **The Evenkeel page shows where the time goes**, twice a second while connected: the voices' share of each half on the
  first core (FM elements, sample elements, single cycles, models, the rest), the effects' on the second (modulation
  units, reverb units, the rest of the rack) and the key scan (10 kHz, inside the voices' time). The engine adds each
  part's time to a counter (evkp.h, EVKP_PROF: TIMER4, 24 MHz; two reads a part, nothing on other platforms); the load
  report (0x76) carries them as 9 more bytes.
- The page's "now" is the busiest half of the last 0.1-0.2 s (it was the busiest since the last ask, a second): it falls
  when the load does.
- **The effects sleep sooner.** 0.8.3 kept a unit awake for as long as its whole memory (1.1 s for a reverb unit) after
  silence in and out; now as long as its longest way through: the longest delay line, and each reverb network's
  pre-delay, diffusers and longest line (a hall: about 0.2 s). Still never in the middle of a pre-delay.

## 0.8.3: lighter effects, an effects quality setting, single cycles from RAM (4 Dec 2026)
- **GLO, page 4: Effects quality** (kept with the settings): **Full**, the SY77's effects as before; **Light**, every
  type still there for about 0.55-0.75 of Full's time: the reverb network four lines and two diffusers instead of eight
  and four (the longer line of each pair, turned up 4 dB: the same level and decay on noise, within 0.6 dB and 0.5 dB a
  second), the half-rate filters 15 taps instead of 31 (flat to 7.5 kHz), the early reflections every other tap (+3 dB),
  the Symphonic one delay tap a side instead of two; **Off**, the sound dry. Against Evenkeel's effects
  (pocket_fx_test, all 173 settings): Full 0.03 dB mean, 0.32 dB worst; Light 0.11 dB mean, 1.43 dB worst overall (its
  tails differ more: a few dB in some rooms and halls).
- **Full, cheaper for the same sound** (each a rule for every type; fxb on the computer, ns a sample before -> after):
  - the modulation units' LFO turned by a step each sample (sin, cos), not worked out twice or four times a sample
    (Chorus 24 -> 14, Flanger 23 -> 13, Symphonic 32 -> 15, Tremolo 15 -> 8; within -70 dB of before);
  - the reverb network's lines hold exactly their delay, read and written in one place (bit for bit as before);
  - the reverb types that hear only the middle of their input filter only that on the way to half the rate (Hall
    43 -> 36);
  - the balance and level glide only while they move; the rack skips its delay rings while they delay nothing.
- **Reverb after a short sound, fixed.** A unit went to sleep after 4 blocks (12 ms) of silence in and out, so after a
  short sound followed by silence a reverb with a pre-delay or long lines slept before its tail came out and was never
  heard. It now waits as long as its memory holds.
- **Single cycles** (the 32 SINGLE CYCLE waves) play from copies kept in RAM: the cycle decoded once, and six
  octave-down copies (63-tap half-band), the one read chosen by the pitch (up to 1.5 samples a sample: any folding stays
  above 15 kHz). About 4 times faster (12.4 -> 3.7 us a note on the computer); the same harmonics within 1.5 dB as
  before at every note tried (C2 to C7, all 32), and less folded noise between them. Four cycles at once (8 KB); a fifth
  plays the old way. The panel's strips are 8 rows now (16 took the 11.5 KB).
- The load test's second message is now **"Effects, a busy rack (%)"**: Symphonic, Chorus, Rev Hall and Early Ref 2 on 4
  notes, at Full and at Light, timed on this core.

## 0.8.2: the FM loop timed three ways, overload without the glitches (4 Dec 2026)
- **Overload, fixed.** Over 85 % of a half's time, one sounding note now fades out (the voice limit is set just under
  what's playing). Before, the limit came down from the pool's 16 two at a time, so with 4 notes playing nothing that
  sounded was touched until four overloads in a row stopped everything: the cut-off notes. The effects are switched off
  only when they are what's slow (one core, or the other core still busy after the voices); with two cores they had
  been switched off first every time, for nothing (the dry sound). The voices come back one every 2 quiet seconds.
- **The FM element, three ways, the fastest kept.** The load test times 4 notes of the voice with each FM loop, by this
  core's voice time alone, and keeps the fastest (shown after the load test: "FM loops, 4 notes (%)"; the load line
  ends "F" and the one it kept):
  - 0, as before: sample by sample, every operator's inputs decoded each sample;
  - 1, an operator at a time over each stretch between control steps (up to 32 samples), reading its inputs from the
    buffers of the operators before it: the same sound bit for bit (all 192 bank voices, a chord held and let go);
  - 2, the same in whole numbers (Q24 signals; the modulation to phase in one wrapping multiply, no clamp or floor;
    the amplitude Q16): within 0.1 dB in level and a few Hz in brightness of the others on every bank voice.
  On the computer (valgrind, the first preset): 4 notes 788 000 instructions a half, 735 000 and 696 000; the FM-1's
  own floating point and whole-number speeds decide which wins there. An element whose operator takes feedback from one
  computed after it still goes sample by sample (loop 0).
- The model engines' code moved to the flash (called through pointers), to make room in the fast RAM for the loops.

## 0.8.1: starts on its own (4 Dec 2026)
- **The FM-1 now starts Evenkeel at power-on.** Until now no version did on an FM-1 under m-bootloader (and likely
  others): every power-on went to the chip's update mode (a dark screen, no backlight), and only the rescue tool's
  restart ran it. The cause was Evenkeel's own boot counter (two failed starts in a row: update mode), kept in RAM that
  survives a reset but holds whatever is there at power-on. The compiler, seeing only the magic word ever stored, cut
  the record down to a one-byte "seen" flag, so the leftovers at power-on read as "failed twice" (felucca-bsp#17, the
  same bug). The record is now volatile: its magic word is checked whole and a record that isn't one starts fresh.
  The second core's bar (the same kind of record) too.
- Nothing else changed: the sound and the load are 0.8.0's. On the device, 0.8.0 measured 19/36/40/141/255 % (idle,
  C4, C6, 4 notes, 8 notes), two cores, 360 MHz (against 0.7.8's 22/77/82/198/255).

## 0.8.0: stock power and clock, the render in RAM (4 Dec 2026)
From the fm1-dev wiki (Second Core, Performance, Clocks and Power):
- **The supplies as M-VAVE's firmware runs them.** The boot loaders leave VDC14 at 3 (1.40 V) and SYSVDD (core and
  RAM) at 11 (1.26 V); M-VAVE's V15 raises them as it starts (read from its code: 7 and 15). The second core's misreads
  were all seen at the boot loaders' levels; on one unit that misread, VDC14 5 with SYSVDD 15 ran 15 minutes clean
  (Jangada). Evenkeel now raises VDC14 to 5 (1.50 V) and SYSVDD to 15 (1.38 V) at power-on, before anything else runs:
  Jangada's levels, within V15's, a step at a time (felucca-bsp's fm1_vdc14_raise, fm1_sysvdd_raise).
- **The stock clock.** M-VAVE's V15 bootloader and m-bootloader 2.3 on hand over 360 MHz; V16's and m-bootloader
  1.2, 320 (11 % slower). Evenkeel sets the stock 360 MHz at power-on (felucca-bsp's fm1_clock_stock).
- **The second core's idle loop** pauses 32 nops between looks at its mailbox (on kmplngj's unit, the bad jobs went to
  none in 41 419 sub-blocks with that), and a look that doesn't make sense is taken again, up to three times, before
  it counts as a misread.
- **The voices' render in RAM** (EVKP_HOT: section .ram_text.evkp, 19.9 of RAMTEXT's 24 KiB): the elements, the EGs,
  LFOs, filters, the sample streams and the model engines. A DUB-1 test on the wiki: peaks 6-35 % lower and no
  dropouts with the DSP in SRAM, same arithmetic. Calls between flash and RAM are out of a call's reach (23 bits):
  the small helpers are always inlined, and the arpeggiator calls the render through a pointer. The effects stay in
  the flash: the second core runs them.
- The load test shows the clock ("360"; "*": raised at start), "2c" / "1c"; the page also the supplies' levels.
The sound is the same as 0.7.9's (bit for bit on the computer). The wave ROM's split moved: send the sounds again.

## 0.7.9: two cores, lighter effects (4 Dec 2026)
What other FM-1 and small-synth firmwares do about load, and what of it is here:
- **Felucca** (the same chip): its FM6 is msfa (Dexed's DX7 core) in integer, envelopes once per 32-sample block
  with the gain ramped across it, a 1024-point sine table, operators one at a time over a block; a shared budget of
  8 voices that sheds the quietest when two halves run over 85 %; the second core runs part of the mix (its default
  since 1.6.1), with felucca-bsp's checked jobs and a fallback to one core; a load figure on the screen.
- **Melodee, X0X, Jangada** (FM-1 firmwares): the second core's start, the check word on each job and the
  retirement for units whose second core misreads RAM (felucca-bsp's fm1_cpu1.h comes from them).
- **msfa / Dexed, MicroDexed** (DX7 on a 180 MHz Teensy: about 16 voices, effects moved off it): integer operators,
  envelopes and gains per block, linear gain ramps.
- **Synthstrom Deluge**: renders in windows, envelopes per window, levels ramped across; culls releasing voices
  first, then the oldest; per-sound priorities.
- **Mutable Instruments (Plaits)**: control-rate work once a block, per-sample work kept to the oscillator.
Done here:
- **The second core** runs the effects (felucca-bsp's checked jobs, FM1_CPU1_FALLBACK): this core renders the voices
  while the other does the effects of the half before (2.9 ms more latency); a half costs the longer of the two,
  not their sum. Any failure (a misread job, a fault, a late job, an output that isn't finite or in range) retires
  it for good and the effects come back on this core. The load test says "2 cores" or "1 core".
- **The FM operators**: their amplitude (EG level through the dB curve, AM, levels) once per run of 4 samples and
  ramped across it, the control step on a run's start; their routing worked out once a call (no branches per
  operator-sample); the modulation turned into phase in one conversion (2^24 a cycle) without a floor.
- **The operator waves in RAM** (EVKP_RAM_WAVES, 16 KiB): every operator reads its wave every sample, and the
  FM-1's constants are in the flash.
- **The early reflections**: their taps' places, fractions and gains worked out once a block, not per tap-sample.
- The render split for the cores: evkp_fm1_render_voices, evkp_fm1_render_fx.
The sound, against 0.7.7 on 13 voices (levels in 5.8 ms frames, spectra in 64 bands): identical on most, within
0.2 dB typically and 2.8 dB at worst in one voice's attack.

## 0.7.8: safe under load (4 Dec 2026)
The first load test on an FM-1 (first preset, 1FM+1WM, two reverbs): idle 46 %, one note 86 % at C4 and 90 % at C6,
4 notes 207 %, 8 notes over 255 %; the cycle counter doesn't run there (0 MHz). Against valgrind's instruction
counts that is about 600 000 instructions a half: the effects alone took about 245 000, a 1FM+1WM note about 170 000.
The engine needs to get several times faster for the FM-1 (the next work); this release keeps it safe meanwhile.
- The effects sleep when nothing goes in and their tails have died away (a unit's input and output both silent for
  4 blocks): idle drops from about 274 000 instructions a half to 30 000. The FDN reverb reads its fixed taps as
  whole samples, and the half-rate filters keep their history in rings instead of shifting it.
- Overload is handled in the audio interrupt: over 80 % of a half's time the effects are bypassed first (dry), then
  voices are cut; four halves in a row over their time stop everything (a hard silence), so the main loop, the keys
  and the watchdog always get their turn: no more stuck notes or restarts from it. The main loop brings the effects
  back (emptied) after 3 quiet seconds, then the voices.
- The load test at start leaves the effects empty.

## 0.7.7: the load test (3 Dec 2026)
0.7.6 broke up even more on the FM-1 and the page's load line never came: the processor is short even for a few
notes, so the main loop starves. To get the real numbers, the firmware now times itself at start, before the audio
runs: the current voice idle, one note at C4 and at C6, 4 notes and 8 notes, each as the worst half's share of its
time, and the clock (core 0's cycle counter against TIMER4). The screen shows "Load test (%)" with
idle/C4/C6/4/8 and the MHz for 20 s (when the sounds are all there); the page shows them too (0x76, 16 bytes).

## 0.7.6: the load (3 Dec 2026)
On the first real FM-1, high notes broke up and notes stuck: the processor fell behind. The voice cutting lived in the
main loop, and an overloaded audio interrupt starves the main loop, so nothing cut and no key release got through.
A sample element also costs more the higher it plays (it reads, decodes and filters `step` stored samples for each
one it gives: two octaves up, four times the work).
- The cutting is in the audio interrupt now: a half that takes over 80 % of its time lowers both element voice
  limits by two (down to two) and fades the notes over them out at once (`evkp_overload`), at most once every eight
  halves. The main loop only adds voices back, two at a time, after five quiet seconds.
- The page shows the load once a second (command 0x76): the busiest half now and since start, the voices in use and
  the limits, and how often it had to cut.

## 0.7.5: the flash check (3 Dec 2026)
On the first real FM-1, 0.7.4 installed and ran but wouldn't take the sounds ("could not write its flash (at 0)"): its
check of the flash chip at start (JEDEC id 85 60 14, the stock Puya part, and nothing else) failed, so it kept the
flash locked, which also stops saving voices and settings and, in 0.7.4, taking an update.
- Any standard SPI NOR of 1 MiB or more now passes (manufacturer byte not 00 or FF, capacity code 14-18).
- Updates no longer depend on the check: the update's own writes report their failures.
- The page reads what the check saw (the id, the controller's read mode; info is 32 bytes now) and says it in plain
  words; a write failure gives the driver's code. A 0.7.4 with its flash locked gets a Rescue mode button (the chip's
  UBOOT, for fm1_rescue.py or The Firmware Hub's rescue page), since it can't be updated from the page.
- `fm1sim` with FM1SIM_NOFLASH=1 plays an FM-1 whose check failed.

## 0.7.4: names (3 Dec 2026)
Yamaha's own terms are gone from the firmware, the pages and the code: the element kinds are FM and WM (voice modes
"1FM poly", "1FM+1WM" ...), the third modulation effect is Ensemble, and a sample element playing the FM element is
cross-modulation (`xm` in the code). Identifiers follow (EVKP_WM, `wmSource`, `fmOut` ...), and so do the names of
Evenkeel's files the desktop tools use (core/FmEngine, FmAlgorithms, WmWaves).
- The factory voices have names of their own: the old ones echoed the SY77's presets slot for slot. All 128 are
  checked: 10 characters at most, no two alike, none the same as an SY77 preset or a model preset
  (`tools/factory/names.py` has the names and the checks, and writes them into an image).
- Preset 2's multis had Preset 1's names; each multi is now named for what its parts play, and no two share a name
  (Init Multi 8-16, the empty ones, keep theirs).
- Wave names the synth's maker coined are Texture 1-6, Vox Attack and Breath Vox; the six micro tunings that play as
  equal temperament are Extra 1-6.
- The SY77 is named only to say which voice files Evenkeel FM1 reads: not in its headline, tagline or panel.

## 0.7.3, the device: firmware, package and the Evenkeel page (3 Dec 2026)
**Not yet run on a real FM-1.** Everything below is built and tested off the device; the first unit is the test.

- `firmware/`: Evenkeel FM1 for the FM-1, on [felucca-bsp](https://github.com/hugelton/felucca-bsp) (`firmware/bsp`,
  MPL-2.0, vendored: the chip, USB-MIDI, the flash, the update entry and loader, the FM-1's keys, LEDs, pot, screen and
  codec). `main.c` is the hardware around `engine/evkp_fm1.c`, the instrument as one piece, which the emulator page
  (`web/fm1_app.c`) runs too: the same panel, engine, sequencer and multis on both. Audio in the I2S interrupt (128
  frames at 44.1 kHz), the keys and USB on TIMER5, the panel in the main loop (the screen in 16-row strips, only the
  changed ones sent). Fewer voices when a half buffer takes over 85 % of its time, back up slowly.
- Build: `firmware/build.py ROM.ekpr P1.img P2.img` (pi32v2-llvm since 0.9.20, JieLi's Linux toolchain before; `-mcpu=r3` for its floating point; the
  three AC79 SDK files the package carries) writes `firmware/build/evenkeel-fm1.fwsc` (identity FM-1_7073) and
  `sound-tail.bin`. The app slot holds the code (215 KB), the factory voices and 228 KB of the wave ROM; the other
  245 KB (the tail) goes to flash 0x93000 after the install, sent by the page (until then those waves are silent;
  the ROM is cut between waves). Internal memory at 0xE5000, settings and patterns at 0xFD000; RAM 403 of 432 KB.
- The Evenkeel page (`web/installer/`, built by `make_site.py`: one HTML file with the package, the sounds and the
  wave ROM inside): Connect, Install (M-VAVE's update protocol over Web MIDI, as felucca-bsp's `fm1_install.py`), the sounds,
  Back up and Restore (the emulator's backup format), your own waves (0.9.19), the Library and Edit tabs (0.9.22). Chrome or Edge.
- `firmware/tests/fm1sim.c`: an FM-1 simulated on a computer with felucca-bsp's real update entry and loader and
  Evenkeel's transfers; `web/installer/test_install.mjs` installs, sends the sounds, backs up and restores against
  it (the flash after it: the app area exactly the package's, the app decrypting to app.bin, the tail in place, the
  head untouched); the page itself was driven against it the same way in a browser.
- `firmware/tests/check_elapsed.py` (0.9.30): every stamp taken from the live clock compared signed against an earlier
  clock reading (a stamp ahead of the loop's `now` reads as recent, not as long ago).
- First things to check on a unit: that it starts (the r3 floating point, the screen), the load with busy voices
  and multis, the keys' and encoders' mapping (felucca-bsp's measured table), the sounds' transfer.

## 0.7.3: the step sequencer and multis (3 Dec 2026)
- The step sequencer (engine/evkp_seq.c): 16 patterns of up to 64 steps, each step a note or a chord of up to four,
  its velocity and gate, a rest or a tie; rate 1/4 to 1/32 (triplets too), swing, a click. PLAY starts and stops it;
  REC while stopped is step entry (keys, OCT- rest, OCT+ tie), REC while playing records live onto the nearest step
  (overdub or replace). Jobs: clear, copy to the next pattern, double, transpose. It plays on its own sample, as the
  arpeggiator does; the patterns (7.2 KB) are kept as the device would keep them in flash.
- Multi mode is back on the panel: HOME on the HOME screen (or GLO, Play mode) switches. Sixteen parts, one a MIDI
  channel, each its voice (from the multi's own memory), volume, pan, tune, note shift and outputs; and one effects
  chain, the multi's (the voices' own effects are not used, as on the SY77). The keys play the chosen part.
  SAVE stores a multi into Internal (M01-M16); a multi brought from a preset then plays Internal's voices.

## 0.7.2: the panel, rebuilt (3 Dec 2026)
The FM-1's screen, buttons, encoders, keys and lights, as one piece of plain C (engine/evkp_ui.c, evkp_ui.h) that the
device and the emulator both run, rebuilt page for page against the lost 0.9 build's screens (recovered from its
emulator): HOME, EDIT (the voice's common pages, every element's pages, an FM element's six operators, a drum set's
keys), FX, SCL, ENV (with the envelope drawn), LFO, GLO, SAVE (place, name, OCT+ stores; hold SAVE to undo the
edits), ARP and SEQ (its pages; the song recorder itself is not rebuilt yet). What's new on it: a sample element's
Character page (drive, crush, what an FM element hears) and, for a model-engine wave, its engine's own settings
(the element keeps its own copy once changed). Fixed from the lost build: the wave number (it showed one too many).

The emulator: `web/build_emu.sh recovered/fm1.ekpr "recovered/Evenkeel FM1 Factory P1.J01img"
"recovered/Evenkeel FM1 Factory P2.J01img" "Evenkeel FM1 Emulator.html"` (clang with the wasm32 target, Python 3)
makes one page with the firmware (web/fm1_app.c and the engine), the wave ROM and the factory voices inside it.
`node tools/emu_drive.js` runs the same firmware headless from a script of presses and turns (as recovered/ui.js runs
the lost one), writing the screens and the sound. Its output is level-matched to the lost build (MASTER 100).

The fonts are DejaVu Sans and Serif, drawn into tools/gen_font.py's tables: DejaVu's licence is free (it may be
embedded and changed), but it is not CC0; see "Licence and what ships".

## 0.7.1: matched to the recovered build (3 Dec 2026)
The two emulator pages of the lost build gave back its wave ROM, its factory voices and its compiled engine and
panel (`recovered/`, see its README). `recovered/oracle.js` and `recovered/ui.js` run that compiled build headless
(panel buttons, encoders, keys; screens and sound out), the reference every rebuilt part is checked against.
- The model engines read the lost build's settings (its panel shows them; `evkp_models.h` lists them), so the
  recovered ROM's model waves (157-188, and 23 25 35 45) play here; levels, decays and brightness fitted against
  the lost build wave by wave (pluck and organ within about 2 dB of its envelope, the struck ones within a few).
  Wave sources: 3 single cycle (125-156), 4 model engine (157 on).
- Attack and cycles waves (flag 2): after the recorded attack, K single cycles of N 8-bit samples (a 16-byte head:
  K, log2 N, period and time and gain in 16.16), passed through over the time and then held. Read from the
  recovered ROM; the cycles' level, gain/256, measured to meet the attack's end on all 18 such waves, and the
  spectrum over time matches the lost build's (Sacks Pack: centroids within 10 Hz from 0.1 to 1.5 s).
- Character (`evkp_element.drive/crush/tap`): drive (soft saturation up to x8, 1/sqrt back out) and crush (12 to 3
  bits) on the wave before its EG; the FM element hears the raw wave, the wave after them, or after the filters.
- `m_ex2` in the models: accurate to 1e-7 (a resonator's pole radius is 0.99998...; at 1e-5 the struck sounds died
  in a third of a second whatever their decay).
- The lost build showed a sample element's wave as the number two above what it played (Stone Pno's piano shown as
  "2 Trumpet"): a fault of its panel's label only, found comparing its sound; not to be carried over.
- Its engine played about 10 dB louder overall than this one: to be found when the output stage is rebuilt.
- Tools: `tools/voice_render.c` (a voice of an image, one note; DRIVE CRUSH TAP SRC WAVE to change its sample
  elements); `tools/make_bank.c` (SY77 images to the bench's voice bank).
- The bench page again: `web/build.sh recovered/fm1.ekpr BANK.ekpb - OUT.html - IMAGE...` (the struct sizes the page
  reads the bank with are now put in at build time). Built as `Evenkeel FM1 Bench 0.7.1.html`: the rebuilt engine,
  the recovered ROM and the factory voices; one file, opens with a double-click.

## 0.7.0: the model engines (rebuilt 3 Dec 2026)
The cloud workspace that held 0.6.3 to 0.9 (the panel, the sequencer, the rebuilt wave ROM, the fitted factory
voices, the speed work, the second core, the firmware) was lost on 3 Dec; this rebuild starts from 0.6.2.
- `engine/evkp_models.*`: five small synths that stand where a sampled wave would, in a sample element.
- `waves/models.txt` and `tools/model_rom.py`: model waves of our own into a wave ROM (the recovered ROM already
  has the lost build's 32).
- On the FM-1: about 11 KB of code and 1 KB of tables; 592 bytes of state a sample element slot.

## 0.6.2: factory voices, the pilot
Our own versions of the SY77's 128 presets, for the FM1 and for Evenkeel, made by `tools/factory`:
- `prep.py` turns a preset recording from your collecting sessions into what the fitter reads (the audio, and the
  phrase it played, lined up by the session's measured latency).
- `fac_fit DUMP.syx SLOT REC WAVES OUT --name NAME` makes one voice. From Yamaha's preset it takes only the
  structure, as decided: the voice mode, each FM element's algorithm, each sample element's wave and filter types,
  key and velocity ranges, output groups, and the effect routing and types (for a drum kit: which wave on which key,
  output groups, the choke group). Everything else starts from Evenkeel's own fresh elements and is tuned until the
  voice sounds like the recording: Evenkeel's engine on the FM1's CC0 waves, compared as log-mel spectrograms, moved
  by an evolution strategy (sep-CMA-ES; about 2,000 renders a voice, 15 minutes here). Drum kits go key by key:
  pitch and pan by the sound's shape, the keys' levels from the recording's, then the kit's volume and effects. No
  value is read from the dump.
- Each fit is also measured against a yardstick: Yamaha's own voice played by Evenkeel on the same waves (for
  comparison only; never shipped).
- `listen_page.py` makes a page to hear the recording, ours and the yardstick side by side.

The pilot, 8 voices (distance from the recording, ours against the yardstick; lower is closer):

| After | Ours | Yardstick |
|---|---|---|
| P1 GrandPiano | 3.33 dB | 2.99 dB |
| P1 Dyno E.Pno | 3.37 dB | 4.89 dB |
| P1 Jazz Organ | 4.53 dB | 5.11 dB |
| P1 Brass1 Sct | 4.84 dB | 5.18 dB |
| P1 FullString | 4.77 dB | 6.19 dB |
| P2 Syn Bass | 1.49 dB | 2.04 dB |
| P2 Mini Lead! | 2.74 dB | 4.21 dB |
| P2 Drum 1 | 8.23 dB | 9.80 dB |

Ours come out closer than Yamaha's own data on our waves in 7 of 8 (they're tuned to these waves; Yamaha's voices
were made for the SY77's). The drum kit is furthest: the CC0 kicks are a different drum from the SY77's, which no
setting fixes; that's for the wave folder (another recording for those waves). The names are placeholders until you
choose them.

## 0.6.1: high and low notes on one recording (strings trial)
Your report: the strings' high notes stick out. Measured against Evenkeel on held notes: the FM1's string voices
were up to 4 dB louder and much brighter from about C4 up (Orchestral at C5: 3.2 kHz against 1.8), and up to 15 dB
quieter and duller two octaves down. The cause is the one recording a wave: the whole keyboard is one viola-section
recording at D3, sped up or slowed down, so its tone moves with the pitch; Evenkeel has eleven recordings.
- Engine, a rule for every sample element: a sample played more than one stored sample an output sample (well
  above its recording) goes through a low-pass at the output's top first, so what lies above doesn't fold back
  down as harsh tones. Cost: two filter sections on each stored sample read, only for those notes (counted as
  filter work in the load model); about 40 bytes a sample element voice. It changes little on the strings (their
  recordings hold little up there), but it's right for every wave.
- Builder: a wave may keep more than one recording (`evk_pocketrom --zones 3 --zone-waves ...`): the one nearest the
  middle and the ones nearest notes 40 and 86 where it has them an octave away; each key plays the nearest, split
  halfway as Evenkeel's are. The engine finds it at note-on, nothing per sample. A recording costs its share of the
  ROM (about 4 KB for Strings).
- The trial bench keeps three recordings for the Strings wave (26) alone, within the same 512 KB. String voices on
  held notes against Evenkeel: at C5 and up within 1.5 dB and close in brightness (Orchestral at C5: 1.9 kHz
  against 1.8); two octaves down within 5 dB (was 15). As heard over the test phrase, 170 voices within 1 dB (168).
  Open: whether every wave should get this. 70 of the 112 waves have recordings two octaves apart or more; two
  more each is about 570 KB, which doesn't fit, so it would take a rule for which waves gain most per byte.

## Step 5 (0.6.0): the effects
`engine/evkp_fx.c` is Evenkeel's effect section (core/Effects.cpp) in C: both modulation units (chorus, flanger,
ensemble, tremolo), both reverb units with all 40 types (reverbs, delays, reflections, tone controls,
distortion, the combined and independent types), the three routings and stereo mix 1 and 2. Each voice plays
through its own effects and each multi through its own; the 29 bytes are kept as the SY77 stores them (in the
voice and the multi, and read straight from the SY77 memory). The engine now renders the two output groups
separately (`evkp_render_groups`), each element to the groups the voice gives it (in a multi, the part's).

To fit the FM-1's memory, three rules, each for every type:
- Delay memory is 16-bit (Evenkeel's is 32-bit float): 84 dB below full scale. Values are cut toward zero, so the
  feedback loops can't keep a last-bit hum going.
- The reverbs proper run at half the sample rate, so their tails stop at 11 kHz (at 44.1 kHz). Their damping and
  their fixed delays are set so the tails lose their top end as fast as Evenkeel's do.
- Delays and reflections run at the full rate when they fit a unit's memory as set, and at half the rate when they
  don't (the longest delays, the largest rooms).
A unit at half the rate is 30 samples late (0.7 ms; its half-band filters, flat to 9 kHz), and the rack delays its
other paths to match, so the dry sound and the processed sound never meet a moment apart. Filter states are flushed
to zero once a block before they go denormal (on this desktop a tail otherwise cost six times as much).

Cost: 116 KB of memory (2 x 5.8 KB modulation, 2 x 48 KB reverb), replacing the 48 KB stand-in reverb; RAM is now
336 of 512 KB by the bench's estimate. Processing: 65 ns a sample for a reverb, 15-50 for a modulation unit
(`pocket_cost --fx`); a typical voice's effects about 5% of the FM-1 in the load model (at most 9%).

How close:
- `pocket_fx_test`, the same sound into both effect racks: all 187 settings on your disks and each of the 44 types
  alone, mean 0.04 dB apart, the largest 0.38 dB; tails within 2 dB.
- Voice by voice through their effects (`pocket_qa`): the engines on the same waves within 1 dB on 183 of 190 voices
  (186 dry), as heard against Evenkeel's full recordings 168 (169 dry). The effects add nothing of their own; the
  voices that differ differed dry.
- Multis through their effects (`pocket_multi_test`): as before; the differences are the shared voices' stealing.
- Load: with the effects, 6 voices' busiest block goes past 100% of the modelled chip (at most 104%, eight notes of
  two FM and two sample elements); the busiest multi block 97%. The model is still an estimate until it's
  measured on the device.

The bench: the Effects knob (where Space was) switches them off and on, an Effects panel shows the routing and
units in play (and which run at half rate), and Evenkeel's takes and the A/B are made through the effects, with
2.5 s for the tails.

## Listening test, 18 Nov 2026
All 190 voices marked on the bench: 172 sound right, 18 don't. Two were the bench's fault, fixed in 0.1.3: it sent
the mod wheel (0) and volume (100) as soon as sound started, which muted OrganicRay (its volume is on the wheel) and
played every FM1 A/B 4 dB below Evenkeel's take. Four use what step 2 adds: portamento (Long Ago 1 and 2, ResWheel
2) and micro tuning (BowedVibes). The other twelve play the same as Evenkeel on the same waves; the difference is the
256 KB wave ROM (lost top end where resonant filters ring, short loops without the motion of long ones, softer
attacks, hiss in quiet tails), for step 6.

## Step 4 (0.5.0): the SY77's own memory
- The FM1 keeps voices as the SY77 does: an image of its internal memory, laid out as the SY77's own disk files
  (the first 0xFE00 bytes of an "All" or "Synth All" file: micro tunings, pan memories, 16 multis, 48 voices of 720
  bytes and 16 of 1,376). One memory is 63.5 KB of flash for 64 voices and 16 multis. A disk image, a SysEx dump
  turned into one, or the browser librarian (step 7) writes it as it is.
- `engine/evkp_vf.c` reads it in C on the device: a voice is unpacked into the engine's form (2.3 KB) when a part
  takes it, into one of 16 slots (37.6 KB of memory with all 16 parts playing); a multi points its parts at its
  memory's voices. The SY77's preset pan memories and micro tunings it needs are Evenkeel's own rebuilds
  (`engine/evkp_vf_presets.inc`, written by `gen_vf_presets`; 7 KB).
- `pocket_vf_test`: all 320 voices and 80 multis on your five disks unpack byte for byte as the desktop converter
  makes them (so everything measured so far holds on the device's way).
- The bench keeps the disks' memories as the FM-1 will and plays every voice and multi unpacked from them (190 of
  190 voices found there); the flash meter shows one memory, the working-memory meter the 16 unpacked voices.

## Step 3 (0.4.0): multi mode
- The engine plays a voice (every MIDI channel) or a multi: 16 parts, one a channel, each with its voice, volume,
  pan (the voice's own, or a fixed one), tuning (1.171875-cent steps) and note shift, and its own controllers,
  sustain and portamento. The parts share the 16 FM + 16 sample element voices, as on the SY77: when a song asks for
  more, notes already let go give up their tails first (oldest first), then held notes. A part whose outputs are both
  off is silent. Controller 11 (expression) works on the parts, as in Evenkeel; 120 cuts a part's notes, 123 lets
  them go. Cost on the FM-1: 232 bytes a part (3.7 KB), nothing per note.
- The bank file carries the disks' multis (version 2: after the voices, 140 bytes each; the same multi on two disks
  goes in once): 12 from your five disks. Parts on card or preset voices are off; the bank has the disks' voices.
- `pocket_multi_test` plays each multi on its disk's song (the first 30 s), both engines, dry. Part by part the
  engines agree (each part within 1.1 dB on the two multis checked that way); the differences in whole
  multis come from the shared voices, which Evenkeel doesn't have (each of its parts is a synth of its own): on
  your songs, tails cut short in 11 of 12 multis, held notes taken in 3 (Fminor, SY77 B and one Chick Corea Demo).
  The FM-1's load peaks at 92% on a multi (engine only).
- The bench: a Multis list; the quality test plays the disk's song through the multi against Evenkeel's take, shows
  the parts, and counts the shared voices' casualties; the keys and knobs play the part you pick, and a MIDI
  keyboard plays each channel's part.
- Settled in step 5: a multi's output groups replace each element's own for the elements the voice plays; an element
  the voice switches off (one only heard through another, say) stays off. Evenkeel lets it sound in a multi; the
  FM1 doesn't, and the comparisons hold Evenkeel to the FM1's way. Worth checking against a real SY77 one day.

## 0.3.3: the clicks in the strings
Two clicks where the ROM joins a cut attack to its loop (the rule, so every such wave, not only strings): the 10 ms
fade at the join ran into the loop at its full level while the engine still played it at the attack's level, a
short bump up to 7 dB (a click inside each note, wherever the note runs past the join); and each time round, the
loop's end faded into that join rather than into what led up to the loop in the recording, a level step at the
seam (6 dB on Strings). Both fixed in the ROM builder; nothing changes on the FM-1.

## 0.3.2: the attack curve, fitted
The attack ramp was a straight line in dB from the cut to the loop, which left a string swell too quiet in its middle
(what sounded staccato). It's now the curve a swell follows, quick at first and then settling (one time constant,
fitted to the recording; the same two bytes). Against the full recordings: 170 of 190 voices within 1 dB (165 in
0.3.1); worst 50 ms of ArielStrng 4.6 dB, ExString 4.4, SupraStrng 5.1, ElmoString 5.1, Strings 2 5.3. Orchestral's
worst stays 10 dB: the first 80 ms of its lowest note, where Evenkeel plays a recording made near that note, which
starts more slowly than the one the FM1 keeps.

## 0.3.1: fixes from the listening test, as rules
How fixes are made from here (also in the work order): in the builder first (it costs the FM-1 nothing); in the
engine only for a general rule, with its cost stated; no one-off fixes for a voice or a wave.
- Attack ramps (a curve since 0.3.2). Where a wave's attack is longer than its share of the ROM (string sections'
  slow swells), the builder keeps its start and records how the level rose to the loop (two bytes in the wave's entry that
  were empty); the engine plays it back. Any wave gets this, yours included: 25 of 124 do. Cost on the FM-1: no ROM,
  16 bytes of memory per sounding sample element (0.5 KB at 32), one multiply a sample. The string voices' worst
  50 ms against the full recordings: Orchestral 10.1 dB (unchanged), ArielStrng 7.6 to 4.7, ExString 7.7 to 4.2,
  SupraStrng 6.7 to 4.9, ElmoString 8.0 to 6.6, Strings 2 7.4 to 5.3.
- Looping is a rule, not a list: a sound that rings or holds for over 0.6 s loops, a short hit plays once.
- The A/B plays a quiet voice louder on both sides alike (towards the bank's median, as far as its peak allows), so
  it's as easy to judge; nothing on the FM-1 changes. Most of the voices marked quiet are as quiet on Evenkeel, and
  were in 0.2 with Evenkeel's own waves: they're programmed that way.
- Known, not fixed yet: voices whose FM element takes the sample element as its input (53 in your bank; Tenor SaXm
  and JAZZ!-3/AV were marked) depend on which recording plays, and the FM1 keeps one recording a wave where Evenkeel
  keeps up to 16. Played on Evenkeel with that one recording, Tenor SaXm sounds as it does on the FM1.

## Step 6, first half (0.3.0): the recordings, 512 KB
The wave folder is now built from Versilian Studios' CC0 recordings (62 of the 112 waves and the 12 drum card waves;
Evenkeel's own synthesised waves for the rest), and the FM1 wave ROM is 512 KB, which leaves the flash at an
estimated 749 of 1,024 KB. Against Evenkeel playing the same recordings in full, as you'd hear it: median 0.26 dB,
164 of 190 voices within 1 dB, the largest 3.3 dB (BowedVibes); with Evenkeel's own waves at 256 KB it was 0.29 dB,
164, and 3.9 dB. The voices keep their balance: each wave is set to the level of Evenkeel's wave of the same number,
and 189 of 190 voices play within 3 dB of their level on Evenkeel's waves (BowedVibes +6.3 dB). The ROM builder now
joins a long attack's start straight to its loop when the attack doesn't fit, so a slow swell (strings, breathy winds)
loops on its sustained sound, not on the swell.

## Step 2 (0.2.0)
Against Evenkeel's engine on the same waves, the voices that use what step 2 adds: BowedVibes (micro tuning) 0.00 dB,
ResWheel 2 (portamento) +1.25 dB, Long Ago 1 and 2 (portamento) -0.85 and +0.83 dB. "Waveform = FM", which none of
your disk voices uses, tested by switching the 36 voices on EVENKEEL.T05 that have both kinds of element: largest
difference 2.05 dB (Melodium), the other 35 within 1 dB. The rest still match as in 0.1 (largest overall difference on any disk 2.13 dB).

## Where it stands (0.1.0)
- Against Evenkeel's engine on the same waves, 190 voices from your disks: median level difference 0.07 dB, 186
  within 1 dB. As you'd hear it (the 256 KB pocket ROM against Evenkeel's full ROM): median 0.3 dB, 165 within 1 dB.
- The savings: 16-22% fewer operators computed, half the filter work, with the comparison figures unchanged.
- The load model, playing the test phrase: median busiest block 50% of the FM-1; 34 voices pass 80%, none 100%
  (2FM+2WM voices with eight notes held reach 90-99%). Engine only; the effects come in step 5.
- Memory: the engine's state is 52 KB for all 32 element voices.

## Licence and what ships
- Code: Evenkeel FM1's own code is AGPL-3.0-or-later (LICENSE) with an additional permission for the JieLi SDK boot
  files and compiler runtime that the firmware package carries (LICENSES/Evenkeel-FM1-JieLi-SDK-exception.txt). The
  board support code under firmware/bsp/ is felucca-bsp's, MPL-2.0 (firmware/bsp/LICENSING.md). firmware/midi_uart.c (the TRS
  input, 0.9.18) is fm1-base's, MPL-2.0 too (the same licence text: firmware/bsp/LICENSE).
- Sounds: the wave ROM that ships is the recovered lost build's (recovered/fm1.ekpr). Its own credits (the footer of
  recovered/app.html): Versilian Studios' Versilian Community Sample Library and VSCO 2 Community Edition (CC0,
  confirmed in their LICENSE files), "the University of Iowa Electronic Music Studios' instrument samples (free for
  any use)", "FreePats and Karoryfer recordings (CC0)" (FreePats sets carry their own licences, so only its CC0 ones
  qualify; Karoryfer's Shiny Guitar is CC0-1.0), Kristoffer Ekstrand's Adventure Kid Waveforms (AKWF, CC0: the 32
  single cycles, 125-156), and Evenkeel's own synthesised waves. The Iowa samples are free for any use without
  restrictions, but not a formal CC0 dedication: they ship under the Studios' own terms, credited, with their text in
  LICENSES/UIowa-MIS.txt (in the source and each release folder); the rest of the ROM is CC0. The per-wave list of
  the lost build (waves/extra.txt and its sources) wasn't recovered; waves/sources.txt here is the earlier
  Versilian-only folder's.
  CC0 asks for no credit; the libraries are credited here anyway. No audio from the SY77 or its cards, and no recordings of
  your own synth, go in a build.
- Fonts: the panel's lettering is drawn from DejaVu Sans and DejaVu Serif (Bitstream Vera's licence: free to use,
  embed, change and ship, but not public domain). Kept by choice (5 Dec 2026): everything that ships is CC0 except
  this lettering, which ships under DejaVu's own free licence, and the University of Iowa recordings in some waves
  (free for any use, LICENSES/UIowa-MIS.txt). DejaVu's conditions, as Evenkeel FM1 meets them: the
  licence text goes with every copy (LICENSES/DejaVu.txt, in the source and in each release folder, from 0.9.9; the
  installer page's footer says so); the font isn't sold on its own; and no font file is shipped (the firmware holds
  glyph tables drawn from it), so nothing needs renaming. A CC0 font can still replace it (tools/gen_font.py takes
  any TrueType file; Aileron, CC0, was the candidate); the layout won't change.
- Voices: a public build ships its own factory voices, made on these waves (with names of their own), not the
  SY77's factory voices or bought voice sets. People load their own disks through the browser.
