#!/bin/sh
# The frame renderer (src/render.c) against neogeorecomp's scanline renderer,
# headless, over the play script (title, menus, into a game: 5600 frames).
#   tests/render_test.sh BUILD_DIR DISC_IMAGE
# Every visible line must match at 1x; at 3x, the original shrink must be the
# 1x frame in blocks, and so must the true shrink on frames without shrinking.
set -eu
here=$(dirname "$0")
rc=0
out=$("$1/sb2020" --headless --render-check --disc "$2" --input "$here/play.txt" --frames 5600 2>&1) || rc=$?
printf '%s\n' "$out" | grep '^\[render\]' || true
[ "$rc" = 0 ] || { echo "FAIL (exit code $rc)"; exit 1; }
echo "render test passed"
