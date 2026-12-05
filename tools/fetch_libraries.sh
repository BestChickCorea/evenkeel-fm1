#!/bin/bash
# Fetches the recordings waves/sources.txt names, and only those, from the two CC0 libraries on GitHub (Versilian
# Community Sample Library and VSCO 2 Community Edition), into DEST/vcsl and DEST/vsco. About 1 GB; needs git.
#   tools/fetch_libraries.sh DEST
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
dest="${1:?usage: tools/fetch_libraries.sh DEST}"
mkdir -p "$dest"; dest="$(cd "$dest" && pwd)"
for lib in vcsl vsco; do
  repo=$([ $lib = vcsl ] && echo sgossner/VCSL || echo sgossner/VSCO-2-CE)
  if [ ! -d "$dest/$lib/.git" ]; then
    echo "== $repo: the file list"
    GIT_LFS_SKIP_SMUDGE=1 git -c gc.auto=0 clone -q --depth 1 --filter=blob:none --no-checkout "https://github.com/$repo" "$dest/$lib"
    git -C "$dest/$lib" config gc.auto 0
  fi
  git -C "$dest/$lib" ls-tree -r --name-only HEAD > "$dest/$lib.list"
done
python3 "$here/tools/fm1_waves.py" paths "$here/waves/sources.txt" --vcsl-list "$dest/vcsl.list" --vsco-list "$dest/vsco.list" > "$dest/paths.txt"
for lib in vcsl vsco; do
  echo "== $lib: the recordings"
  { grep "^$lib	" "$dest/paths.txt" | cut -f2 | sort -u; echo LICENSE; } > "$dest/$lib.paths"
  (cd "$dest/$lib" && GIT_LITERAL_PATHSPECS=1 git checkout HEAD --pathspec-from-file="../$lib.paths")
done
echo "Done: $(find "$dest/vcsl" "$dest/vsco" -name '*.wav' | wc -l | tr -d ' ') recordings in $dest"
