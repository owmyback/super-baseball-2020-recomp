#!/usr/bin/env bash
# Fetches what the build needs into third_party/: neogeorecomp at the
# revision this port is built on, with our patches (patches/: the Neo Geo CD
# board, the high-level CD BIOS and CD audio, a Musashi MULS timing fix), and
# libchdr (reads CHD disc images). Safe to run again: done steps are skipped.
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

chdr=$root/third_party/libchdr
chdr_url=https://github.com/rtissera/libchdr.git
chdr_rev=72db197125ab29f1ef3bec4066884ec0e10851c8
if [ ! -d "$chdr/.git" ]; then
    git clone --quiet "$chdr_url" "$chdr"
fi
if [ "$(git -C "$chdr" rev-parse HEAD)" != "$chdr_rev" ]; then
    git -C "$chdr" rev-parse --quiet --verify "$chdr_rev^{commit}" > /dev/null || git -C "$chdr" fetch --quiet origin
    git -C "$chdr" checkout --quiet "$chdr_rev"
fi
echo "libchdr: $chdr_rev"
