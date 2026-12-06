#!/usr/bin/env bash
# The release's third-party-sources.tar.xz: the source of the Linux release's LGPL part that no
# distribution keeps, attached to each release beside the AppImage (the name says "source", so a
# launcher never takes it for the game):
#   libfuse/     fuse-3.15.0.tar.xz and mount.c.diff, which AppImage's type2 runtime (the start of
#                the AppImage file) is built with (LGPL-2.1)
#   README.txt   the same, for whoever opens it
# glibc, libstdc++ and libgcc come from Ubuntu's source packages, which Launchpad keeps (NOTICES.txt
# links each at its version), and the Linux headers are source already. The rest of the release is
# under licences that ask for no source (NOTICES.txt), or is this project's own: the repository.
# The Windows zip has no part that asks for its source.
#
#   packaging/sources.sh [OUT.tar.xz]      (default dist/third-party-sources.tar.xz)
#
# Needs curl, tar, xz and sha256sum.
set -euo pipefail
REPO=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$REPO"
OUT=${1:-dist/third-party-sources.tar.xz}
# The AppImage runtime this was checked against (packaging/Containerfile), and the libfuse its
# scripts/common/install-dependencies.sh builds, with the checksums that script and its tag give
RUNTIME_TAG=20251108
FUSE=fuse-3.15.0
FUSE_SHA256=70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0
MOUNT_DIFF_SHA256=1c7fd9e26717545a476b226b083a9f9d05676c180edbd71a04bbd8a73599dc44

say() { printf '[sources] %s\n' "$*"; }
die() { printf '[sources] ERROR: %s\n' "$*" >&2; exit 1; }
for tool in curl tar xz sha256sum; do command -v "$tool" >/dev/null 2>&1 || die "$tool is not installed"; done
runtime_tag=$(sed -n 's/^ARG APPIMAGE_RUNTIME_TAG=//p' packaging/Containerfile)
[ "$runtime_tag" = "$RUNTIME_TAG" ] ||
    die "the AppImage runtime is $runtime_tag now: set FUSE and the checksums here from its scripts/common/install-dependencies.sh, and packaging/licenses/appimage-runtime.txt"

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/sources/libfuse"

say "libfuse ($FUSE) and the AppImage runtime's patch to it"
curl -sSfL -o "$stage/sources/libfuse/$FUSE.tar.xz" \
    "https://github.com/libfuse/libfuse/releases/download/$FUSE/$FUSE.tar.xz"
curl -sSfL -o "$stage/sources/libfuse/mount.c.diff" \
    "https://raw.githubusercontent.com/AppImage/type2-runtime/$RUNTIME_TAG/patches/libfuse/mount.c.diff"
(cd "$stage/sources/libfuse" && sha256sum -c --quiet - <<EOF2
$FUSE_SHA256  $FUSE.tar.xz
$MOUNT_DIFF_SHA256  mount.c.diff
EOF2
) || die "libfuse's download doesn't match its checksum"

cat >"$stage/sources/README.txt" <<EOF2
2020 Super Baseball, recompiled: the source of the Linux release's LGPL part that no distribution keeps

- libfuse/: libfuse $FUSE (its library is LGPL-2.1), https://github.com/libfuse/libfuse, and
  mount.c.diff from AppImage's type2-runtime at $RUNTIME_TAG
  (https://github.com/AppImage/type2-runtime), which builds the runtime at the start of the AppImage
  file with this libfuse, the patch applied (scripts/common/install-dependencies.sh there).

glibc, libstdc++ and libgcc are Ubuntu 22.04's packages: NOTICES.txt links each one's source
package at its version on Launchpad. The Linux headers in the sysroot are source themselves.
Everything else is listed in NOTICES.txt with its licence and source; this project's own code is
in its repository (LICENSE.txt: GPL-3.0-or-later).
EOF2

say "packing $OUT"
mkdir -p "$(dirname "$OUT")"
# The same inputs make the same archive: names sorted, no owners, one date (the commit's)
tar -C "$stage" --sort=name --owner=0 --group=0 --numeric-owner \
    --mtime="@$(git log -1 --format=%ct 2>/dev/null || echo 0)" -cf - sources | xz -T0 -6 >"$OUT.tmp"
mv "$OUT.tmp" "$OUT"
say "done: $OUT ($(du -h "$OUT" | cut -f1))"
