#!/usr/bin/env bash
# Shows that a release's runtime kit and toolchain go together, without any game files: links the
# kit with a stand-in for the generated code (an empty table, which would leave the whole program
# to the interpreter) the way the program builds the game, then (Linux) runs it with --help.
#   packaging/check_kit.sh linux   dist/linux/AppDir/usr/lib/super-baseball-2020-recomp
#   packaging/check_kit.sh windows dist/windows/NAME/bundle    (linked with third_party/llvm-mingw)
set -euo pipefail
REPO=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
system=$1 bundle=$(cd "$2" && pwd)
kit=$bundle/kit
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cat >"$work/recomp_table.c" <<'EOF'
#include <neogeorecomp/neogeo.h>
const ng_func_entry_t ng_recomp_table[1];
const size_t ng_recomp_count = 0;
const uint32_t ng_recomp_program_crc32 = 0, ng_recomp_program_size = 0;
EOF
args() { sed -e "s|@KIT@|$kit|g" -e "s|@GEN@|$work|g" "$kit/share/sb2020/$1.args"; }
mapfile -t compile < <(args compile)
mapfile -t link < <(args link)
case $system in
linux)
    cc=("$bundle/toolchain/bin/clang" --target=x86_64-linux-gnu "--sysroot=$bundle/sysroot")
    export LD_LIBRARY_PATH=$bundle/toolchain/lib
    exe=$work/sb2020
    ;;
windows)
    cc=("$REPO/third_party/llvm-mingw/bin/clang" --target=x86_64-w64-mingw32)
    exe=$work/sb2020.exe
    ;;
*) echo "usage: $0 linux|windows BUNDLE" >&2; exit 2 ;;
esac
"${cc[@]}" "${compile[@]}" -c "$work/recomp_table.c" -o "$work/recomp_table.o"
"${cc[@]}" --driver-mode=g++ -fuse-ld=lld "$work/recomp_table.o" "${link[@]}" -o "$exe"
unset LD_LIBRARY_PATH
echo "[check-kit] $system: the kit links ($(du -h "$exe" | cut -f1))"
if [ "$system" = linux ]; then
    "$exe" --help >"$work/help.txt" 2>&1 || true
    grep -q -- '--user-dir' "$work/help.txt" || { cat "$work/help.txt"; echo "[check-kit] it doesn't run" >&2; exit 1; }
    echo "[check-kit] linux: it runs (needs: $(ldd "$exe" | awk '/=>/ { print $1 }' | tr '\n' ' '))"
fi
