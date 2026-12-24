#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""make_emu.py TEMPLATE WASM ROM P1 P2 OUT [TOOLS.html]: the emulator page, with the firmware, the wave ROM and the
factory voices (the first 0xFE00 bytes of each SY77 image) inside it as base64, and (0.9.29) the installer page's
tools (make_site.py --embed) to run under the panel. EVK_VERSION (as for the compiler: 0,9,29) names the build."""
import base64, os, sys, datetime
tpl, wasm, rom, p1, p2, out = sys.argv[1:7]
tools = sys.argv[7] if len(sys.argv) > 7 else None
b = lambda f, n=None: base64.b64encode(open(f, 'rb').read()[:n]).decode()
s = open(tpl, encoding='utf-8').read()
version = os.environ.get('EVK_VERSION', '0,9,28').replace(',', '.')
build = 'Firmware rebuilt ' + datetime.date.today().strftime('%-d %b %Y') + f' ({version}).'
for k, v in (('@WASM@', b(wasm)), ('@ROM@', b(rom)), ('@P1@', b(p1, 0xFE00)), ('@P2@', b(p2, 0xFE00)), ('@BUILD@', build), ('@TOOLS@', b(tools) if tools else '')):
    assert k in s, k
    s = s.replace(k, v, 1)
open(out, 'w', encoding='utf-8').write(s)
