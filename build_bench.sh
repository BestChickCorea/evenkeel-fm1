#!/bin/bash
# Builds Evenkeel FM1's test bench from your SY77 disks, on a Mac or Linux:
#   ./build_bench.sh DISK.T05 [DISK.T04 ...]          (add --quick to skip the A/B takes and the report: much faster)
# It needs: Evenkeel's source next to this folder (or EVENKEEL_DIR=...), Evenkeel run once (it builds its wave ROM on
# first start; or WAVE_ROM=... to point at it), CMake, a clang that can build WebAssembly (on a Mac: brew install llvm),
# Python 3 with numpy and scipy, git (it fetches about 1 GB of CC0 recordings the first time), and for the A/B takes
# ffmpeg (brew install ffmpeg). The bench ends up in bench/: open bench/index.html.
set -euo pipefail
cd "$(dirname "$0")"
here="$PWD"

quick=0
disks=()
for a in "$@"; do
  if [ "$a" = "--quick" ]; then quick=1; else disks+=("$(cd "$(dirname "$a")" && pwd)/$(basename "$a")"); fi
done
if [ ${#disks[@]} -eq 0 ]; then
  echo "Give it your SY77 disk images:  ./build_bench.sh /path/to/DISK.T05 [more ...]  [--quick]"
  exit 1
fi

say() { printf '\n== %s\n' "$*"; }
need() { command -v "$1" >/dev/null 2>&1 || { echo "$1 isn't installed. $2"; exit 1; }; }
need cmake "With Homebrew: brew install cmake"
need python3 "Install Python 3 (python.org, or brew install python)"
need git "Install git (xcode-select --install on a Mac)"
python3 -c "import numpy, scipy" 2>/dev/null || { echo "Python needs numpy and scipy: python3 -m pip install numpy scipy"; exit 1; }

EVENKEEL_DIR="${EVENKEEL_DIR:-$here/../evenkeel}"
[ -f "$EVENKEEL_DIR/core/FmEngine.h" ] || { echo "Evenkeel's source isn't at $EVENKEEL_DIR. Put the evenkeel folder next to this one, or set EVENKEEL_DIR."; exit 1; }

if [ -z "${WAVE_ROM:-}" ]; then
  case "$(uname)" in
    Darwin) WAVE_ROM="$HOME/Library/Application Support/Evenkeel/Wave ROM" ;;
    *)      WAVE_ROM="$HOME/.config/Evenkeel/Wave ROM" ;;
  esac
fi
[ -d "$WAVE_ROM" ] || { echo "Evenkeel's wave ROM isn't at \"$WAVE_ROM\". Open Evenkeel once (it builds it on first start), or set WAVE_ROM."; exit 1; }

# a clang that builds WebAssembly: Homebrew's LLVM on a Mac (Apple's clang has no WebAssembly linker)
if [ -z "${CLANG:-}" ]; then
  for c in "$(brew --prefix llvm 2>/dev/null)/bin/clang" /opt/homebrew/opt/llvm/bin/clang /usr/local/opt/llvm/bin/clang clang; do
    [ -x "$c" ] || command -v "$c" >/dev/null 2>&1 || continue
    if echo 'int f(void){return 1;}' | "$c" --target=wasm32 -nostdlib -Wl,--no-entry -Wl,--export=f -x c - -o /tmp/evkp_probe.wasm >/dev/null 2>&1; then CLANG="$c"; break; fi
  done
fi
[ -n "${CLANG:-}" ] || { echo "No clang here can build WebAssembly. On a Mac: brew install llvm   then run this again."; exit 1; }
export CLANG

GEN=(); command -v ninja >/dev/null 2>&1 && GEN=(-G Ninja)
say "Building the tools (against Evenkeel at $EVENKEEL_DIR)"
cmake -S . -B build "${GEN[@]}" -DCMAKE_BUILD_TYPE=Release -DEVENKEEL_DIR="$EVENKEEL_DIR" >/dev/null
cmake --build build --parallel

data="$here/bench-data"; mkdir -p "$data" "$here/bench"
say "The recordings (Versilian's CC0 libraries; only the first time)"
tools/fetch_libraries.sh "$data/libraries" | tail -1
say "The wave folder (the recordings, and Evenkeel's own waves where they have nothing)"
python3 tools/fm1_waves.py build waves/sources.txt "$data/libraries/vcsl" "$data/libraries/vsco" "$WAVE_ROM" "$data/waves" | tail -1
say "The FM1 wave ROM (512 KB)"
build/evk_pocketrom "$data/waves" "$data/pocket.ekpr" --budget 512 --wavs "$data/pocket-wavs" | tail -2
say "The voice bank"
build/evk_pocketbank "$data/voices.ekpb" "${disks[@]}" | grep -v "leaves out"

report="-"; mdir="-"
if [ $quick -eq 0 ]; then
  say "Evenkeel's takes and the voice report (a few minutes)"
  rm -rf "$data/qa"
  build/pocket_qa "$data/pocket.ekpr" "$data/pocket-wavs" "$data/waves" "$data/voices.ekpb" "$data/qa" "${disks[@]}" | tail -3
  report="$data/qa/report.json"
  say "The multis: each disk's song through them, both ways (a few minutes more)"
  rm -rf "$data/multis"
  build/pocket_multi_test "$data/pocket.ekpr" "$data/pocket-wavs" "$data/waves" "$data/voices.ekpb" "$data/multis" 30 "${disks[@]}" | tail -3
  mdir="$data/multis"
  if command -v ffmpeg >/dev/null 2>&1; then
    rm -rf "$here/bench/ref"; mkdir -p "$here/bench/ref"
    # each take at the voice's listening level (quiet voices raised; the bench raises the FM1's side the same)
    python3 tools/ab_levels.py "$report" | while read -r n gain; do
      ffmpeg -nostdin -loglevel error -y -i "$data/qa/ref/$n.wav" -af "volume=${gain}dB" -codec:a libmp3lame -b:a 96k "$here/bench/ref/$n.mp3"
    done
    python3 tools/ab_levels.py "$mdir/multis.json" | while read -r n gain; do
      m=$(printf "%02d" $((10#$n)))
      ffmpeg -nostdin -loglevel error -y -i "$mdir/multi/$m.wav" -af "volume=${gain}dB" -codec:a libmp3lame -b:a 96k "$here/bench/ref/m$m.mp3"
    done
    echo "$(ls "$here/bench/ref" | wc -l | tr -d ' ') takes"
  else
    echo "ffmpeg isn't installed (brew install ffmpeg), so the A/B button for Evenkeel's take won't find any."
  fi
fi

say "The bench page"
web/build.sh "$data/pocket.ekpr" "$data/voices.ekpb" "$report" "$here/bench/index.html" "$mdir" "${disks[@]}"

echo
echo "Done. Open bench/index.html in Chrome, Edge or Firefox (double-click it). Keep bench/ref next to it."
