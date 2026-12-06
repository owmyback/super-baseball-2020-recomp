#!/usr/bin/env bash
# Fetches neogeorecomp at the revision this port is built on and applies our
# patches (patches/): the Neo Geo CD board, the high-level CD BIOS, and a
# Musashi MULS timing fix. Safe to run again: a patched tree is left alone.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
dir=$root/third_party/neogeorecomp
url=https://github.com/sp00nznet/neogeorecomp.git
rev=af96b2b4b39b42b392b17bcaa6a74a5f27088202     # v0.2.0
ngcd=$root/patches/neogeorecomp-ngcd.patch
muls=$root/patches/musashi-muls-timing.patch

if [ ! -d "$dir/.git" ]; then
    mkdir -p "$root/third_party"
    git clone --quiet "$url" "$dir"
fi
git -C "$dir" rev-parse --quiet --verify "$rev^{commit}" > /dev/null || git -C "$dir" fetch --quiet origin

applied() { git -C "$1" apply --reverse --check "$2" 2> /dev/null; }

if applied "$dir" "$ngcd"; then
    echo "neogeorecomp: already patched"
else
    if [ -n "$(git -C "$dir" status --porcelain --untracked-files=no -- . ':!ext')" ]; then
        echo "error: $dir has local changes that are not ours; move them aside first" >&2
        exit 1
    fi
    git -C "$dir" checkout --quiet "$rev"
    git -C "$dir" apply "$ngcd"
    echo "neogeorecomp: $rev + Neo Geo CD patch"
fi

git -C "$dir" submodule update --init --quiet
if applied "$dir/ext/musashi" "$muls"; then
    echo "musashi: already patched"
else
    git -C "$dir/ext/musashi" apply "$muls"
    echo "musashi: MULS timing patch"
fi
