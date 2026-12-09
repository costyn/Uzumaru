#!/usr/bin/env bash
# Build the release firmware: tools/release_build.sh <version>
# Called by semantic-release (.releaserc.json) once it knows the next version, so the
# binaries report that version. Writes release-assets/ with, per board:
#   uzumaru-<board>-<version>.bin          the app, for a firmware update (the Show edition's /update page)
#   uzumaru-<board>-<version>-full.bin     bootloader + partitions + app, flashed over USB at address 0
set -euo pipefail
VERSION="${1:?usage: release_build.sh <version>}"
cd "$(dirname "$0")/.."
OUT=release-assets
rm -rf "$OUT" && mkdir -p "$OUT"
export UZUMARU_VERSION="$VERSION"
# env:board name in the file names
for pair in m5stack_atoms3_show:show m5stack_atomlite_s3:atoms3 m5stack_atomlite:atomlite; do
  env="${pair%%:*}" board="${pair##*:}"
  pio run -e "$env" -t mergebin
  cp ".pio/build/$env/firmware.bin" "$OUT/uzumaru-$board-$VERSION.bin"
  cp ".pio/build/$env/firmware-merged.bin" "$OUT/uzumaru-$board-$VERSION-full.bin"
done
(cd "$OUT" && sha256sum ./*.bin > checksums.txt)
ls -l "$OUT"
