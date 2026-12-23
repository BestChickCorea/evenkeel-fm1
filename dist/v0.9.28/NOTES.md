**0.9.28: by the community's FM-1 firmware best practices.** No doubles or 64-bit maths in the firmware (the build
refuses them), M-VAVE's full screen set-up (newer FM-1s' colours), keys held at power-on (OCT- the chip's update mode,
OCT+ safe mode), and these notes. The sounds are the same as 0.9.27's: no need to send them again.

Built with pi32v2-llvm 23.1.8-2 (linux-x64), from source commit `6f4c131`.
Firmware package `evenkeel-fm1-0.9.28.fwsc` sha256 `c6f20c17777c34a1c126074044ebae701b7d4280d7c8fd68c1932eb0c9495482`.

**Ran (on a computer):** the gold renders (576, exact to 0.9.27), PLAY's generators, the settings path, the mod matrix
and its panel pages, the extension against the simulated FM-1 (61 checks), install, backup and restore against the
simulated FM-1, the installer page's Edit tab, the emulator (a tempo LFO on the eighths at 120 bpm), the build's
no-doubles check, the micro-tuning arithmetic for all 8.4 million inputs.

**Only read:** the screen's register values (M-VAVE's FM1 Open `display_setup[]`, via the fm1-dev wiki's Display page).

**Needs a real FM-1:** the screen set-up on older and newer panels, the power-on keys (OCT-, OCT+), the processor load
with a heavy matrix voice, MIDI clock from a DAW over USB and TRS, both flash chips. The owner installed the test build
before release; nothing in this list was recorded as checked.
