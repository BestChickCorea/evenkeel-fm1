#!/bin/bash
# Builds the emulator: the firmware (engine, effects, arpeggiator, panel) as WebAssembly, then one HTML page with it,
# the wave ROM and the factory voices inside. usage: web/build_emu.sh ROM.ekpr P1.img P2.img [OUT.html] [TOOLS.html]
# (0.9.29) TOOLS.html: the installer page built with make_site.py --embed, its Library, Edit and Sequencer under the panel
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
CLANG="${CLANG:-clang}"
out="${4:-Evenkeel FM1 Emulator.html}"
"$CLANG" --target=wasm32 -nostdlib -ffreestanding -mbulk-memory -std=c11 -O2 -Wall -Wextra ${EVK_VERSION:+-DEVK_VERSION=$EVK_VERSION} \
    -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=131072 -Wl,--initial-memory=8388608 \
    -o "$here/fm1.wasm" "$here/fm1_app.c" "$here/../engine/evkp.c" "$here/../engine/evkp_fx.c" "$here/../engine/evkp_arp.c" \
    "$here/../engine/evkp_vf.c" "$here/../engine/evkp_models.c" "$here/../engine/evkp_ui.c" "$here/../engine/evkp_fm1.c"
python3 "$here/make_emu.py" "$here/emu.html" "$here/fm1.wasm" "$1" "$2" "$3" "$out" ${5:+"$5"}
rm -f "$here/fm1.wasm"
echo "Done: $out ($(wc -c < "$out") bytes)"
