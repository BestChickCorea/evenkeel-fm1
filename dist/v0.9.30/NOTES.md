**0.9.30: elapsed-time checks compared signed.** Four checks of how long ago something happened compared unsigned
against a stamp that can be a millisecond ahead of the clock they're compared with. Such a stamp wrapped to about
4 billion and read as "long ago". Now an early stamp counts as recent:
- **The effects after an overload** (`main.c`): when they come back, and when Auto takes them back to Full. Both are
  stamped in the audio interrupt. This was already guarded in practice.
- **A USB hub's 100 ms poll** (`usb_host.c`): an early stamp polled the hub at once.

Found from a bug in another FM-1 firmware, where a remote's "the computer has gone" check let go of held buttons
mid-press. Evenkeel FM1 has no such check: its link can't press buttons or turn knobs. The link, parameters and save
format are unchanged. The sounds are the same: no need to send them again.

Built with pi32v2-llvm 23.1.8-2 (linux-x64), from source commit `ae5bb1c`.
Firmware package `evenkeel-fm1-0.9.30.fwsc` sha256 `513cbb68c22240528a29b1780de42f870c78fa0196582a270248effc4fb8e4d3`.

**Ran (on a computer):**
- **The new check** (`firmware/tests/check_elapsed.py`): fails on 0.9.29, finding these four; passes now.
- **Install, sounds, backup and restore** against the simulated FM-1.
- **The extension** (61 checks), **the editor** (24 checks), **the emulator with its tools**, **the librarian** and
  **the sequencer**.

**Only read:** the rest of the firmware's timing. Every other stamp is either taken from the same clock reading it's
compared with, or compared with a fresh read in the same context.

**Needs a real FM-1:** nothing new to check; neither the simulator nor the emulator runs this code. The 0.9.29 and
0.9.28 lists still stand.
