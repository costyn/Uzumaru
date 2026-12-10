#!/usr/bin/env bash
# Put a release on the web installer: tools/update_web_installer.sh <version> <costyn.github.io checkout>
#   tools/update_web_installer.sh 3.1.1 ../costyn.github.io
# Downloads the release's images into esp-web-tools/firmwares/ (replacing the previous Uzumaru
# ones): -full.bin (bootloader + partitions + app, flashed at 0 over USB) and the app .bin (the
# lamps' own update check), and writes the manifests. Then review, commit and push there.
#   manifest.json       home lamps: Atom Lite (ESP32) and Atom S3 Lite (ESP32-S3), picked by chip
#   manifest-show.json  the Show edition (ESP32-S3), for a first install or a recovery over USB
#   firmware.json       the latest version and app image per edition, for the System tab's update
set -euo pipefail
VERSION="${1:?usage: update_web_installer.sh <version> <costyn.github.io checkout>}"
VERSION="${VERSION#v}"
SITE="${2:?usage: update_web_installer.sh <version> <costyn.github.io checkout>}"
[ -f "$SITE/esp-web-tools/index.html" ] || { echo "no esp-web-tools/index.html in $SITE"; exit 1; }
DIR="$(cd "$SITE/esp-web-tools" && pwd)" # absolute: the script changes directory below
cd "$(dirname "$0")/.."

rm -f "$DIR"/firmwares/uzumaru-*.bin
gh release download "v$VERSION" --dir "$DIR/firmwares" --clobber \
  --pattern "uzumaru-atomlite-$VERSION-full.bin" \
  --pattern "uzumaru-atoms3-$VERSION-full.bin" \
  --pattern "uzumaru-show-$VERSION-full.bin" \
  --pattern "uzumaru-atomlite-$VERSION.bin" \
  --pattern "uzumaru-atoms3-$VERSION.bin" \
  --pattern "uzumaru-show-$VERSION.bin"

manifest() { # name, then chipFamily:board pairs
  local name="$1" sep="" pair
  shift
  printf '{\n  "name": "%s",\n  "version": "%s",\n  "new_install_prompt_erase": false,\n  "builds": [' "$name" "$VERSION"
  for pair in "$@"; do
    printf '%s\n    {"chipFamily": "%s", "parts": [{"path": "firmwares/uzumaru-%s-%s-full.bin", "offset": 0}]}' \
      "$sep" "${pair%%:*}" "${pair##*:}" "$VERSION"
    sep=","
  done
  printf '\n  ]\n}\n'
}
manifest "Uzumaru" "ESP32:atomlite" "ESP32-S3:atoms3" > "$DIR/manifest.json"
manifest "Uzumaru Show" "ESP32-S3:show" > "$DIR/manifest-show.json"
# The lamps' own update check (web/app.js, System tab): the latest version and the app image
# per edition (src/boards/*.h FIRMWARE_EDITION), relative to this file
cat > "$DIR/firmware.json" <<JSON
{
  "version": "$VERSION",
  "files": {
    "atoms3": "firmwares/uzumaru-atoms3-$VERSION.bin",
    "atomlite": "firmwares/uzumaru-atomlite-$VERSION.bin",
    "show": "firmwares/uzumaru-show-$VERSION.bin"
  }
}
JSON
# The version the page shows
sed -i.bak -E "s/(<span class=\"version\">)[^<]*(<\/span>)/\1v$VERSION\2/g" "$DIR/index.html" && rm "$DIR/index.html.bak"
ls -l "$DIR/firmwares"
echo "Now review and commit in $SITE"
