#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""model_rom.py waves/models.txt OUT.ekpr [IN.ekpr]: the model engines' wave entries (flag 4: a type and twelve
settings, no samples), added to a wave ROM (IN.ekpr; without it, a ROM of only the models). The entries go after the
ROM's own; its samples' offsets move by the entries' bytes. Entry: number-1, flags 4, rate 0, root 60, level (half dB),
type, the settings, the rest 0. A list's numbers from 157 up are wave numbers themselves (waves/models2.txt); below,
the old count from 161 (waves/models.txt)."""
import struct, sys
TYPES = {'pluck': 0, 'tonewheel': 1, 'modal': 2, 'scan': 3, 'formant': 4, 'analog': 5, 'morph': 6, 'drum': 7}
def read(path):
    rows = []
    for line in open(path):
        line = line.split('#')[0].strip()
        if not line: continue
        num, name, kind, sets, level = [x.strip() for x in line.split('|')]
        vals = [int(v) for v in sets.split()]
        assert len(vals) == 12, name
        rows.append((int(num), name, TYPES[kind], vals, int(level)))
    return rows
def entry(num, kind, vals, level):
    e = bytearray(24)
    e[0] = (num if num >= 157 else 160 + num) - 1; e[1] = 4; struct.pack_into('<H', e, 2, 0); e[4] = 60; e[5] = level & 255; e[6] = kind
    e[7:19] = bytes(vals)
    return bytes(e)
if __name__ == '__main__':
    rows = read(sys.argv[1])
    ents, data, ver = [], b'', 1
    if len(sys.argv) > 3:
        rom = open(sys.argv[3], 'rb').read()
        assert rom[:4] == b'EKPR'
        ver, n = struct.unpack_from('<HH', rom, 4)
        head = 12 + 24 * n
        for k in range(n):
            e = bytearray(rom[12 + 24 * k:36 + 24 * k])
            if not e[1] & 4: struct.pack_into('<I', e, 18, struct.unpack_from('<I', e, 18)[0] + 24 * len(rows))
            ents.append(bytes(e))
        data = rom[head:]
    ents += [entry(num, kind, vals, level) for num, name, kind, vals, level in rows]
    out = b'EKPR' + struct.pack('<HHI', ver, len(ents), 12 + 24 * len(ents) + len(data)) + b''.join(ents) + data
    open(sys.argv[2], 'wb').write(out)
    print('%s: %d entries (%d models), %d bytes' % (sys.argv[2], len(ents), len(rows), len(out)))
