**0.9.29: a one-screen editor that explains itself, and the page's tools on the emulator.** The installer page's
Edit tab is now one workspace that fits the window:
- six main controls;
- a picture of the voice that is also the menu;
- a plain sentence under every setting;
- draggable envelopes, Undo/Redo, Compare and All controls.

Under its panel, the emulator gets the page's Edit, Library and Sequencer. The firmware is 0.9.28's apart from the
version number, and the sounds are the same: no need to send them again.

Built with pi32v2-llvm 23.1.8-2 (linux-x64), from source commit `0a104ff`.
Firmware package `evenkeel-fm1-0.9.29.fwsc` sha256 `89837d038acc7a0efec311c0b8f9d724671fb342347ec915dc93e31350e9efa7`.

**Ran (on a computer):**
- **The firmware:**
  - rebuilt as 0.9.28 with the editor commands moved to their own file, byte for byte the published 0.9.28 package;
  - as 0.9.29, one byte from it.
- **Install, sounds, backup and restore** against the simulated FM-1.
- **The extension** against the simulated FM-1 (61 checks).
- **The one-screen editor** against the simulated FM-1 (24 checks):
  - every setting of 60 voices reachable;
  - a slider sends its byte;
  - undo, reset, Compare both ways;
  - an envelope drag and a main-control drag each one undo step;
  - a change made on the FM-1 reaching the page;
  - the voice mode, the name, the FM-1's settings.
- **The emulator with its tools** in a browser:
  - the editor following the panel;
  - a rename showing on its screen;
  - Store into its memory;
  - Play sounding;
  - the Library reading it.
- **The page's layout:** 1440×800 with no page scroll, 390 wide with no sideways scroll.
- **The librarian's and the sequencer's tests.**

**Only read:** nothing new.

**Needs a real FM-1:** the editor following the FM-1's knobs (it re-reads the voice every two seconds while nothing
is being changed), main controls that move several settings at once as heard, Compare on hardware, a drum-set voice
in the new editor. The 0.9.28 list still stands: the screen set-up on older and newer panels, the power-on keys, the
processor load with a heavy matrix voice, MIDI clock over USB and TRS, both flash chips.
