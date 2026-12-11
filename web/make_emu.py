#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""make_emu.py TEMPLATE WASM ROM P1 P2 OUT: the emulator page, with the firmware, the wave ROM and the factory voices
(the first 0xFE00 bytes of each SY77 image) inside it as base64."""
import base64, sys, datetime
tpl, wasm, rom, p1, p2, out = sys.argv[1:7]
b = lambda f, n=None: base64.b64encode(open(f, 'rb').read()[:n]).decode()
s = open(tpl, encoding='utf-8').read()
build = 'Firmware rebuilt ' + datetime.date.today().strftime('%-d %b %Y') + ' (0.9.16 test).'
for k, v in (('@WASM@', b(wasm)), ('@ROM@', b(rom)), ('@P1@', b(p1, 0xFE00)), ('@P2@', b(p2, 0xFE00)), ('@BUILD@', build)):
    assert k in s, k
    s = s.replace(k, v, 1)
open(out, 'w', encoding='utf-8').write(s)
