# History

Finished work, kept for the record. From v3.1.0 on, releases and their notes are in [CHANGELOG.md](../CHANGELOG.md)
and on GitHub. Open work: [TODO.md](TODO.md).

## Patterns (December 2026)

- **12 December, at the lamp:** Ripples with fewer, brighter rings that run backwards at negative speed, and the new
  DarkRipples (the palette still and dim, the rings only brighten it): both approved by the owner.
- **12 December, at the lamp:** the orientation setting (System tab) turning DigitalRain and fire2021 correctly at
  180 degrees, after the first version (turning the finished frame) made the rain jump sideways. Also checked at the
  lamp by then: the DMA LED output, a real desk, the `artnet_demo.py --pixels` effects, the LED pause during a
  firmware update. Dropped as fine or edge cases: smoother slow fades (good as they are), knob and desk together
  (the latest change wins, per channel), recovering from a wrong static address without unplugging.
- **13 December, at the lamp:** quick pattern browsing with the knob (a pick during a crossfade fades in over the
  frame as shown, in 0.6 s): approved.
- **13 December, shelved after the lamp:** Waterbug, a point crossing the disc with a V wake built from the rings it
  drops (they pile up into the two arms), turning back in at the rim. Fine in renders, but at 256 LEDs the wake
  didn't read on the lamp, with a soft or a single-LED bug. Code kept at tag `archive/waterbug` (commit 521e4b9,
  `spiral.cpp`): `git show archive/waterbug:src/patterns/spiral.cpp`.
- **13 December:** the owner's Atom Lite moved to the `min_spiffs` layout over USB (settings kept), then updated
  over the network into the second slot.

## Show edition (December 2026)

- **2 December:** design approved; profile 1 (10 channels), control layer, colour override, generated DMX chart.
- **8 December, at the lamp:** Ethernet link, DHCP, mDNS, link recovery after unplugging, the link-mode fallback,
  Art-Net control from `artnet_send.py`, the web log, the restart button (LEDs dark, reset reason SW), ElegantOTA from
  PlatformIO, the dimmer curve. Pixel mode run with `artnet_demo.py --pixels` (about 26 frames/s, limited by the
  Python sender). QLC+ fixture loads in QLC+; the GDTF accepted by GDTF Share under Lazarus Lightworks (first version).
  The owner chose the W5500 pins.
- **9 December (v3.1.0):** sACN input (default for new lamps), static network settings, the setup access point, the
  tabbed web page, `tools/web_dev.py`. At the lamp: unchanged automatic hostname, a set hostname, sACN from QLC+
  (multicast) and `artnet_demo.py --sacn`, a static address, recovery through the access point.
- **9 December:** releases with semantic-release; the version in the boot log and on the web page.
- **9 December, at the lamp:** flicker at dark/light edges of slow patterns (Parastichy) was FastLED's temporal
  dithering, not an uneven frame rate (a steady ~131 frames/s). Dithering off: no flicker, slightly steppy fades,
  which the owner preferred. Confirmed: the colour override (Show), Bloom's last tuning round, the default
  brightness of 100.
- **9 December (v3.1.1):** dithering off; the release build flashed to the Show lamp over its update page shows
  3.1.1. Web installer updated from Splendida 1.0.0 to Uzumaru.
- **10 December (v3.1.2):** the 3.1.1 full images didn't boot on the S3 (bootloader stamped QIO; `merge-bin.py` now
  keeps the bootloader's settings). Random green LEDs when turning the knob quickly on an S3 home lamp: FastLED's RMT
  driver (no DMA) underran. Its SPI driver crashed (heap corruption) and its I2S driver needs PSRAM; our own RMT
  output with DMA fixed it at the lamp ("buttery smooth"). The Show lamp hadn't shown the glitches.
- **10 December:** the Show edition gives itself a link-local address (169.254.x.y) when DHCP doesn't answer, so a
  laptop on the same cable reaches it (owner's idea, after a switch died). At the lamp: 169.254.104.201 from its
  MAC, the status page shows it, the access point stays on alongside.
- **10 December:** Wi-Fi on the Atom S3 home lamps: Improv setup from the web installer, the setup access point
  (fallback when the network is gone), network scan, firmware update and DMX (off by default) over Wi-Fi. Confirmed
  at the lamp, with no LED glitches from Wi-Fi.
- **10 December:** the desktop renderer links on macOS too (no more GNU ld `--allow-multiple-definition`): with
  FastLED 3.10+ the simulated clock is injected behind `fl::millis()`; it builds with the Atom Lite env's FastLED.
- **10 December:** Wi-Fi on the Atom Lite too, with its own RMT output (all 8 memory blocks, ESP-IDF driver):
  build B of an A/B pair, confirmed at the lamp; FastLED's classic-ESP32 I2S engine tops out at ~130 LEDs.
- **10 December:** one-click firmware update on the System tab (from costyn.github.io through the browser), with an
  edition check on the lamp; ElegantOTA removed (it showed no edition, and the owner mixed up S3 home and Show).

## The 2026 rework (October-November)

Starting from commit `5795e36` (April 2025).

| # | Problem | Effect | Fix |
|---|---------|--------|-----|
| 1 | Dependencies unpinned and 18 months stale | The code **no longer compiled** against today's releases: espressif32 8.0 (Arduino-ESP32 3.x) makes `round(int)` ambiguous, and `merge-bin.py` broke on esptool 5 | Fixed both; builds on the latest espressif32 8.x, TaskScheduler and DuPPa `main`; FastLED latest on the Atom Lite, 3.9.15 on the Atom S3. CI builds weekly |
| 2 | Animation clock was a `float` | Patterns run ~4% fast after ~12 h and **freeze after ~58 h** of uptime | `double` clock; `animTime16()` makes the 16-bit wrap explicit |
| 3 | Encoder counter limited to 0..254 with wrap off | After a net ~104 clicks one way, turning that way **stops doing anything** | Re-centre the counter on every step |
| 4 | Turning the knob back in playlist mode | Also went to the *next* pattern | Counter-clockwise goes to the previous pattern |
| 5 | Pattern change during a crossfade | Fast turns re-picked the same pattern; the new pattern got no state reset | Step from the incoming pattern and set its init flag in `changePattern()` |
| 6 | `rain[]` defined in `patterns.h`, shared by DigitalRain and FireComets | Link failure with a second includer; the two patterns corrupt each other | Separate static buffers in `ldirko.cpp` |
| 7 | `Serial.printf("%s", String)` | Prints garbage | Pass a `const char *` |
| 8 | Encoder INT pin floating without the encoder | Random events without an encoder (or in Wokwi) | `INPUT_PULLUP` (INT is open-drain) |
| 9 | Wokwi diagram wired LEDs to GPIO 26 | The simulator showed nothing | GPIO 22, unused parts removed |
| 10 | `patternNames[]` and `gPatterns[]` kept in sync by hand | Wrong names, or reads past the array | One `Pattern {name, render}` table built with a macro |
| 11 | Patterns compared `ledBuffer == buffer1` to know when to reset | Double-buffer internals everywhere | `patternNeedsInit(ledBuffer)` |
| 12 | `<TaskScheduler.h>` included from `patterns.h` | A second include breaks the link | Included once, in `main.cpp` |
| 13 | Dead code | OneButton handlers, a power helper with a divide by zero, the sprite renderer, abandoned Swirl variants, unused libraries | Removed |

The restructure was behaviour-preserving: all 23 patterns rendered byte-identical frames before and after the file
split. The clock change (#2) altered frames only by rounding (mean difference under 0.07/255). All patterns ran clean
under AddressSanitizer and UndefinedBehaviorSanitizer at normal, reversed and maximum speed and after 60 h of
simulated uptime.

After the rework the owner reviewed every pattern on an Atom Lite at the power-on defaults; the pattern guidelines in
`AGENTS.md` come from that review.

**FastLED 3.10 on the Atom S3 (November):** the S3 sent the LEDs a garbage signal (all full red, the current draw
dropped USB). Bisected on the lamp with A/B builds: FastLED 3.10 fails with its RMT and SPI drivers on Arduino-ESP32
2.0.17 and 3.3 alike; 3.9.15 works. The Atom Lite is fine with 3.10, which changed the look of FireButterfly and
fire2021 (3D `inoise8`) and the `nblend`-based patterns (slightly less saturated) there.

The owner's local PlatformIO had stale global platforms (pioarduino 55.3.34, official 6.9.0); `platformio.ini` names
`platformio/espressif32` so local builds match CI.
