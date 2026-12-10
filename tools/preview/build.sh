#!/usr/bin/env bash
# Build the desktop preview renderer.  Usage: tools/preview/build.sh [out-dir]
# Uses the FastLED copy PlatformIO already downloaded (run `pio run` once): the Atom Lite
# env's, which tracks the latest release (the S3 envs pin an older one), or $FASTLED.
# Clones the latest release tag if there is none. Links on Linux (GNU ld) and macOS (ld64).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="${1:-$ROOT/.pio/preview}"
FASTLED="${FASTLED:-}"
[ -n "$FASTLED" ] || [ ! -d "$ROOT/.pio/libdeps/m5stack_atomlite/FastLED" ] || FASTLED="$ROOT/.pio/libdeps/m5stack_atomlite/FastLED"
[ -n "$FASTLED" ] || FASTLED="$(LC_ALL=C ls -d "$ROOT"/.pio/libdeps/*/FastLED 2>/dev/null | head -1 || true)"
if [ -z "$FASTLED" ]; then
  FASTLED="$OUT/FastLED"
  if [ ! -d "$FASTLED" ]; then
    TAG="$(git ls-remote --tags --refs https://github.com/FastLED/FastLED.git | sed 's|.*refs/tags/||' | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)"
    git clone -q --depth 1 --branch "$TAG" https://github.com/FastLED/FastLED.git "$FASTLED"
  fi
fi
INC="${PREVIEW_GLOBALS:-host_globals.inc}"
CXX="${CXX:-g++}"
FLAGS=(-std=c++17 -O2 -DFASTLED_STUB_IMPL -DUZUMARU_BOARD_ATOM_S3 -w)
# The simulated clock (host_main.cpp). FastLED 3.10+ builds its stub millis(), micros(),
# yield() and pinMode() into one object with much else, so they can't be left out of the
# link: FASTLED_TESTING lets host_main inject the simulated clock behind fl::millis(),
# which FastLED's millis() and micros() call. Older FastLED: led_sysdefs_stub.cpp holds
# them; it is left out below and host_main defines them.
if grep -q inject_time_provider "$FASTLED/src/fl/stl/chrono.h" 2>/dev/null; then
  FLAGS+=(-DFASTLED_TESTING -DHOST_INJECT_TIME)
fi
# FastLED 3.10.x: its ESP32 RMT mock calls the non-existent stub::fl::micros()
# when built for the host.  Compile a patched copy of that one header instead.
PATCH="$OUT/fastled-patch"
MOCK=platforms/shared/mock/esp/32/drivers/rmt5_peripheral_mock.cpp.hpp
PATCH_INC=()
if grep -q 'stub::fl::micros' "$FASTLED/src/$MOCK" 2>/dev/null; then
  mkdir -p "$PATCH/$(dirname "$MOCK")"
  sed 's/stub::fl::micros/::micros/' "$FASTLED/src/$MOCK" > "$PATCH/$MOCK"
  PATCH_INC=(-I"$PATCH")
fi
# FastLED itself (cached between runs; CI caches the folder too), one compiler per core;
# rebuilt when the FastLED copy or the flags change.
STAMP="$FASTLED $(grep -m1 '"version"' "$FASTLED/library.json" 2>/dev/null) $CXX ${FLAGS[*]}"
if [ "$(cat "$OUT/fastled-obj/.stamp" 2>/dev/null)" != "$STAMP" ]; then
  rm -rf "$OUT/fastled-obj"
  mkdir -p "$OUT/fastled-obj"
  echo "$STAMP" > "$OUT/fastled-obj/.stamp"
fi
# our own clock replaces the stub one. ${arr[@]+...}: an empty array under `set -u` in bash 3.2 (macOS).
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}"
(cd "$FASTLED" && find src -name '*.cpp' ! -name led_sysdefs_stub.cpp) |
  xargs -P "$JOBS" -I{} bash -c 'o="$1/$(echo "$2" | tr / _).o" src="$3/$2"; shift 3
    [ -f "$o" ] || "$@" -c "$src" -o "$o"' _ "$OUT/fastled-obj" {} "$FASTLED" \
    "$CXX" "${FLAGS[@]}" ${PATCH_INC[@]+"${PATCH_INC[@]}"} -I"$FASTLED/src"
# Everything except the firmware entry point and the encoder driver.
SOURCES=$(find "$ROOT/src" -name '*.cpp' ! -name 'main.cpp' ! -name 'splendidanew.cpp' ! -name 'encoder*.cpp' | sort)
"$CXX" "${FLAGS[@]}" -DHOST_GLOBALS="\"$INC\"" -DHOST_PREVIEW -include "$HERE/stubs/Arduino.h" \
  -I"$HERE/stubs" -I"$HERE" -I"$FASTLED/src" -I"$ROOT/src" -I"$ROOT/lib/beatsense_protocol" \
  "$HERE/host_main.cpp" $SOURCES "$OUT"/fastled-obj/*.o -o "$OUT/preview" -lpthread
echo "$OUT/preview"
