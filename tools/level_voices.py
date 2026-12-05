#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""level_voices.py LOUD.txt P1.img P2.img TARGET_DB: the factory voices brought to one loudness (0.9.1). LOUD.txt is
the bench's measure of each (slot 64-191: its loudest 100 ms of a C major triad at C4, a drum kit's kick, snare and
hat, through the whole instrument). Each voice's volume (r[63]: (v/127)^2) moves first; past 127 the rest goes to
its elements' levels (0.42 dB a step) or a kit's keys' ((x/127)^2). The images are changed in place."""
import math, re, sys
VOICE_A, SIZE_A, VOICE_B, SIZE_B = 0x2000, 720, 0xA800, 1376
LAYOUT = {0: 1, 3: 1, 1: 2, 4: 2, 2: 4, 5: 1, 6: 2, 7: 4, 8: 2, 9: 4}
def off(k): return VOICE_A + SIZE_A * k if k < 48 else VOICE_B + SIZE_B * (k - 48)
loud = {}
for line in open(sys.argv[1]):
    m = re.match(r'\s*(\d+) .*: +(-?[\d.]+) dB', line)
    if m: loud[int(m[1])] = float(m[2])
imgs = [bytearray(open(p, 'rb').read()) for p in sys.argv[2:4]]
target = float(sys.argv[4]); short = []
for slot, L in sorted(loud.items()):
    img = imgs[0 if slot < 128 else 1]; r = off(slot % 64)
    mode, v = img[r], img[r + 63]
    want = 40 * math.log10(max(v, 1) / 127) + (target - L)        # the volume's gain, dB
    if want <= 0: img[r + 63] = max(1, min(127, round(127 * 10 ** (want / 40)))); continue
    img[r + 63] = 127
    if mode == 10:
        for i in range(61):
            x = r + 66 + 7 * i + 3
            if img[x]: img[x] = min(127, round(img[x] * 10 ** (want / 40)))
    else:
        steps = round(want / 0.42)
        for i in range(LAYOUT.get(mode, 0)):
            x = r + 66 + 9 * i
            if img[x] + steps > 127: short.append((slot, img[x] + steps - 127))
            img[x] = min(127, img[x] + steps)
for p, img in zip(sys.argv[2:4], imgs): open(p, 'wb').write(img)
print('levelled %d voices to %.1f dB; elements short of it: %s' % (len(loud), target, short[:12]))
