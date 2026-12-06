#!/bin/sh
# The Windows build's CMAKE_CROSSCOMPILING_EMULATOR (packaging/build_windows.sh): a build-time tool
# CMake cross-compiled (Musashi's m68kmake.exe) can't run here, so its build for this machine,
# from the same source, runs in its place.
#   host_tool.sh HOST_DIR TOOL.exe ARGS...
dir=$1 tool=$(basename "$2" .exe)
shift 2
exec "$dir/$tool" "$@"
