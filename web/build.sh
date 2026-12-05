#!/bin/bash
# Builds the test bench: the engine as WebAssembly (clang with the wasm32 target and wasm-ld; no other SDK needed),
# then the page, with the engine, a pocket wave ROM, a voice bank and the quality-test report inside it.
# usage: web/build.sh POCKET.ekpr BANK.ekpb REPORT.json [OUT.html] [MULTI_DIR] [DISK ...]
#   DISK: the SY77 disk files the bank came from, in the same order; the page keeps their memories as the FM-1 will
#   (its voices and multis then play unpacked from them, as on the device)
#   (the ROM from build/evk_pocketrom, the bank from build/evk_pocketbank, the report and Evenkeel's takes from
#   build/pocket_qa; publish the page with the takes beside it as ref/NNN.mp3, or the A/B "Evenkeel" button finds none)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
CLANG="${CLANG:-clang}"
out="${4:-evenkeel-fm1.html}"
"$CLANG" --target=wasm32 -nostdlib -ffreestanding -mbulk-memory -std=c11 -O2 -Wall -Wextra \
    -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=65536 -Wl,--initial-memory=4194304 \
    -o "$here/evkp.wasm" "$here/evkp_wasm.c" "$here/../engine/evkp.c" "$here/../engine/evkp_fx.c" "$here/../engine/evkp_arp.c" "$here/../engine/evkp_vf.c" "$here/../engine/evkp_models.c"
printf '#include "%s/../engine/evkp.h"\n#include <stdio.h>\nint main(void){printf("%%zu %%zu\\n", sizeof(evkp_element), sizeof(evkp_multi));}\n' "$here" > /tmp/evkp_sizes.c
read EVKP_ELEM_SIZE EVKP_MULTI_SIZE < <(cc -o /tmp/evkp_sizes /tmp/evkp_sizes.c && /tmp/evkp_sizes); export EVKP_ELEM_SIZE EVKP_MULTI_SIZE
python3 "$here/make_page.py" "$here/page.html" "$here/evkp.wasm" "$1" "$2" "$3" "$out" "${5:--}" "${@:6}"
rm -f "$here/evkp.wasm"
echo "Done: $out ($(wc -c < "$out") bytes)"
