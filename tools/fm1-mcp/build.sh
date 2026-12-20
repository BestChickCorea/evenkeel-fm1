#!/bin/sh
# Evenkeel FM1 - the parameter dictionary's WebAssembly (dict.wasm), from the FM-1's own panel code (engine/evkp_ui.c)
# and the wave ROM's info table (the model engines' presets).
# and the factory voices' names (names.json) from the factory P1 and P2 images.
#   tools/fm1-mcp/build.sh ROM.ekpr P1.img P2.img
set -e
here=$(cd "$(dirname "$0")" && pwd)
rom=${1:?usage: build.sh ROM.ekpr P1.img P2.img}
node "$here/names.mjs" "${2:?the factory P1 image}" "${3:?the factory P2 image}" "$here/names.json"

python3 - "$rom" "$here/dict_rom.h" <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
n = d[6] | d[7] << 8
t = d[:12 + 24 * n]
with open(sys.argv[2], 'w') as f:
    f.write('/* the wave ROM\'s header and info table (%d entries), for the dictionary: made by build.sh */\n' % n)
    f.write('static const uint8_t kDictRom[%d] = {' % len(t))
    f.write(','.join(str(b) for b in t))
    f.write('};\n')
PY
python3 - "$2" "$3" "$here/dict_presets.h" <<'PY'
import sys
out = ['/* the factory Preset 1 and 2 memories, for the dictionary (a new voice mode\'s elements): made by build.sh */']
for name, f in (('kDictP1', sys.argv[1]), ('kDictP2', sys.argv[2])):
    d = open(f, 'rb').read()
    out.append('static const uint8_t %s[%d] = {%s};' % (name, len(d), ','.join(str(b) for b in d)))
open(sys.argv[3], 'w').write('\n'.join(out) + '\n')
PY
clang --target=wasm32 -nostdlib -ffreestanding -mbulk-memory -std=c11 -O2 -I"$here/../../engine" \
  -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=65536 -Wl,--initial-memory=1048576 \
  -o "$here/dict.wasm" "$here/dict.c" "$here/../../engine/evkp_vf.c" "$here/../../engine/evkp.c" "$here/../../engine/evkp_models.c" "$here/../../engine/evkp_fx.c" "$here/../../engine/evkp_arp.c"
echo "Done: $here/dict.wasm ($(wc -c < "$here/dict.wasm") bytes)"
