#!/bin/sh
# The window, menu, input and settings without a display: SDL's offscreen
# video, no sound, a virtual PS5 pad (real pads ignored) and the keyboard.
#   tests/window_test.sh BUILD_DIR DISC_IMAGE
# Starts a game with the pad, takes a screenshot (F12), lowers the music in
# the menu with the keys, binds R1 to A with the pad, and quits from the menu.
set -eu
build=$1
disc=$2
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/user"
printf '# kept as is\nlauncher_key = keep me\n' > "$dir/user/settings.ini"

events="900:pad:start,960:key:F12"
events="$events,1000:key:Escape,1010:key:Down,1015:key:Down,1020:key:Return,1030:key:Left,1040:key:Escape"
events="$events,1050:pad:dpdown,1060:pad:a,1070:pad:dpdown,1075:pad:dpdown,1080:pad:dpdown,1085:pad:dpdown"
events="$events,1100:pad:a,1110:pad:rightshoulder,1130:pad:b,1140:key:Down,1145:key:Down,1150:key:Return"

SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x054c/0x0ce6 \
SB2020_TEST_PAD=ps5 SB2020_TEST_EVENTS=$events \
    "$build/sb2020" --user-dir "$dir/user" --disc "$disc" --frames 3000 >"$dir/out.txt" 2>&1 || {
    cat "$dir/out.txt"; echo "FAIL: exit code"; exit 1; }

fail=0
check() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi; }
ini=$dir/user/settings.ini
check "settings.ini keeps other lines" "grep -q '^# kept as is' '$ini' && grep -q '^launcher_key = keep me' '$ini'"
check "music volume 90" "grep -q '^music_volume = 90' '$ini'"
check "R1 bound to A" "grep -q '^p1_a = key:Z, pad:a, pad:rightshoulder' '$ini'"
check "a screenshot" "ls '$dir/user/screenshots/'*.png >/dev/null 2>&1"
check "the log" "grep -q '^\[window\]' '$dir/user/logs/sb2020.log'"
check "quit from the menu" "grep -q 'quit from the menu' '$dir/out.txt'"
[ $fail = 0 ] || { cat "$dir/out.txt"; exit 1; }
echo "window test passed"
