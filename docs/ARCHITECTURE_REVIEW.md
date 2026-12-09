# Architecture and status

How the Uzumaru firmware works, what the October-November 2026 rework fixed (starting from commit `5795e36`, April 2025),
where things stand and what is still open. Start with **Status and open items** if you are picking up the work.

## How it works

```
TaskScheduler loop
 ├─ runPattern (every 1 ms, i.e. as fast as it can)
 │    audioUpdate()                      beat clock (synthetic or beatsense)
 │    gPatterns[n1].render(buffer1)       both buffers render every frame
 │    gPatterns[n2].render(buffer2)
 │    blend(buffer1, buffer2 -> leds)     _bufferBlendAmount: 0 = buffer1, 255 = buffer2
 │    FastLED.show()                      ~7.7 ms for 256 WS2812B
 ├─ bufferCrossfade (255 steps x 15 ms)   ramps the blend, then swaps roles
 ├─ changePattern (every 123 s, or knob)  puts the next pattern in the hidden buffer
 ├─ changePalette / blendPalette          random palette every 19 s, blended smoothly
 ├─ changeToBrightness                    eases brightness to the target
 └─ readEncoder / encoder idle animation
```

The design is sound and suits the lamp:

- **Two persistent buffers with a crossfade** make every transition smooth, and they let "feedback" patterns (those that
  `nblend` or fade the previous frame) keep their own history.
- **A scaled animation clock** (`g_timeAccumulator`) gives one speed knob for every pattern, including running backwards.
- **Cooperative tasks** keep the knob, the palette blend and the brightness ramp independent of the render loop.

## Fixed in the 2026 rework

| # | Problem | Effect | Fix |
|---|---------|--------|-----|
| 1 | Dependencies unpinned and 18 months stale | The code **no longer compiled** against today's releases: espressif32 8.0 (Arduino-ESP32 3.x) makes `round(int)` ambiguous, and `merge-bin.py` broke on esptool 5 | Fixed both; the project builds on the latest espressif32 (8.0.0: Arduino-ESP32 3.3.12 / IDF 5.5), TaskScheduler and DuPPa `main`; FastLED is latest on the Atom Lite and pinned to 3.9.15 on the Atom S3 (see Status). CI builds weekly to catch the next upstream break |
| 2 | Animation clock was a `float` | Increments get rounded: patterns run ~4% fast after ~12 h and **freeze after ~58 h** of uptime (measured) | `double` clock; `animTime16()` makes the 16-bit wrap explicit (a direct float to `uint16_t` cast is undefined once out of range) |
| 3 | Encoder counter limited to 0..254 with wrap off | After a net ~104 clicks one way, turning that way **stops doing anything** (the chip only reports min/max, which nothing listens to) | Re-centre the counter on every step |
| 4 | Turning the knob back in playlist mode | Also went to the *next* pattern | Counter-clockwise goes to the previous pattern |
| 5 | Pattern change during a crossfade | Fast turns re-picked the same pattern; the new pattern got no state reset | Step from the incoming pattern and set its init flag in `changePattern()` |
| 6 | `rain[]` defined in `patterns.h`, shared by DigitalRain and FireComets | Any second file including the header fails to link; the two patterns corrupt each other if both are on screen | Separate static buffers in `ldirko.cpp` |
| 7 | `Serial.printf("%s", String)` | Prints garbage (passes the object, not its text) | Pass a `const char *` |
| 8 | Encoder INT pin floating without the encoder | A missing or loose encoder (or Wokwi) reads INT as low and fires random events | `INPUT_PULLUP` (INT is open-drain) |
| 9 | Wokwi diagram wired LEDs to GPIO 26 | The simulator showed nothing | GPIO 22, unused parts removed |
| 10 | `patternNames[]` and `gPatterns[]` kept in sync by hand | An off-by-one reorder prints the wrong name, or reads past the array | One `Pattern {name, render}` table built with a macro |
| 11 | Patterns compared `ledBuffer == buffer1` to know when to reset | Every stateful pattern repeated the double-buffer internals | `patternNeedsInit(ledBuffer)` |
| 12 | `<TaskScheduler.h>` (which contains the implementation) included from `patterns.h` | Worked only because one file included it; a second include breaks the link | Included once, in `main.cpp`; others use the declarations header |
| 13 | Dead code | OneButton handlers, an unused power helper with a divide by zero, the sprite renderer, abandoned Swirl variants, unused libraries | Removed |

The restructure is behaviour-preserving: all 23 existing patterns render byte-identical frames before and after the file
split (checked with the desktop renderer). The clock change (#2) alters frames only by rounding (mean difference under
0.07/255). All patterns run clean under AddressSanitizer and UndefinedBehaviorSanitizer at normal, reversed and maximum
speed and after 60 h of simulated uptime.

## Status and open items (December 2026)

**On the lamp:** both boards run the current `main`. The owner reviewed every pattern on an Atom Lite at the power-on
defaults and the pattern guidelines in `AGENTS.md` come from that review. Since then, Bloom's glint (deeper) and palette
choice (bright palettes only) and the default brightness (100) changed; the owner has not commented on those yet.

**Atom S3: FastLED pinned to 3.9.15.** With FastLED 3.10.x (up to 3.10.8, the newest) the S3 sends the LEDs a garbage
signal: every LED full red, the current draw drops the USB connection, the firmware itself runs fine. Bisected on the
lamp: FastLED 3.10 fails with its RMT and SPI drivers and on Arduino-ESP32 2.0.17 and 3.3 alike; Arduino-ESP32 3.3 with
FastLED 3.9.15 works. The Atom Lite works with FastLED 3.10. To unpin, flash a newer FastLED release on an S3 lamp first.
Plan B if FastLED stays broken on the S3: hpwit's I2SClocklessLedDriver for the output only (S3 support via the LCD
peripheral; the owner uses it in Lumifera on a classic ESP32 and Arduino 2.x). The owner does not want a FastLED issue
filed yet.

**Visible differences after the FastLED 3.10 upgrade (Atom Lite):** FireButterfly and fire2021 (FastLED 3.10.2 changed 3D
`inoise8`) and the `nblend`-based patterns (Spiral, Swirl, Flower, cylindrical_Pattern, FireComets, Spiral2, RGBTunnel,
colorwaves, pride: slightly less saturated, `nblend` rounds differently). The S3 on FastLED 3.9.15 shows the old look.

**Boot diagnostics:** `setup()` blanks the LEDs first, then prints the board, LED pin, reset reason (BROWNOUT, PANIC,
WATCHDOG...) and each setup stage; with USB serial it waits up to 2 s for a computer.

**Show edition (December 2026):** a third build, `m5stack_atoms3_show`: PoE, W5500 Ethernet and Art-Net DMX profile 1
(dimmer, gobo, speed, colour macro, override colour/amount, desaturate, crossfade) instead of the encoder. Compiles and
its logic passes the desktop self-tests. **At the lamp (8 December):** Ethernet link, DHCP, mDNS and Art-Net control
from `tools/artnet_send.py` work; still unconfirmed: a real desk, the colour override, the 2000 mA budget. The W5500
link auto-negotiates and falls back to fixed 100 Mbit half duplex (a FRITZ!Box 7590 port never finished
auto-negotiation with the module); `m5stack_atoms3_w5500probe` is a standalone W5500 test firmware.
The owner wired the W5500 to the pins in `boards/atom_s3_show.h`. The DMX dimmer has a square-law curve. All logging
goes through `logPrintf()` (`lamp_log.h`, every lamp); the Show edition also serves it live at `http://<lamp>/`
(websocket `/debug`, last 60 lines kept) and takes firmware over the network with ElegantOTA at `/update` (no password,
the owner's choice; `UZUMARU_OTA_HOST=<lamp> pio run -e m5stack_atoms3_show_ota -t upload`). Fixture files for desks, generated from the
firmware's lists and checked by CI: `docs/show/DMX_CHART.md`, the QLC+ definition `Lazarus_Lightworks-Uzumaru_Show.qxf` (loads in QLC+,
confirmed) and the GDTF `Lazarus_Lightworks@Uzumaru_Show.gdtf` (validates against GDTF 1.2's schema; accepted by GDTF Share under
Lazarus Lightworks, the friend's company, 8 December). A control layer (`controls.h`)
now sits between the inputs and the runtime; the encoder uses it, meant to behave exactly as before (untested on
hardware). Design, status checklist and later steps (pixel mode, static IP via the friend's dashboard, Art-Net on the
home lamp over WiFi): `docs/superpowers/specs/2026-12-02-show-edition-design.md`. espressif32 is pinned to 8.x: 9.0
(Arduino-ESP32 4.0) breaks the S3 build through FastLED 3.9.15.

**Show edition, sACN and the settings page (9 December, branch `show-sacn-web`, untested on hardware):** DMX now
arrives by sACN (E1.31, the default) or Art-Net, chosen on the web page. The DMX logic (profile 1, pixel mode, logging)
moved to `show_dmx.cpp`; the receivers are `show_sacn.cpp` (lwIP socket on 5568, joins 239.255.hi.lo per universe, so
IGMP snooping keeps other universes off the lamp's cable; unicast works too) and `show_artnet.cpp`. Packet reading
and source choice (priority, sequence, 2.5 s source loss, stream termination, preview ignored, universe sync) are pure
functions in `show_e131.cpp` with self-tests. The W5500 cannot filter multicast groups itself (the IDF driver opens
it to all IPv4 multicast once a group is joined), so without a snooping switch the lamp still receives every
multicast universe; lwIP drops the unjoined ones. Lamps with DMX settings saved before this keep Art-Net. Network
settings (`g_netSettings`, NVS namespace `net`): hostname, DHCP or static address, and a Wi-Fi setup access point that
starts after 10 s without Ethernet and stops when it returns (the idea from the friend's DLPxC; no code copied). The
page is `web/` (index.html, style.css, app.js; tabs: status, DMX, network, log, system; `tools/web_dev.py` serves it
locally against a mock or a real lamp), embedded with `board_build.embed_txtfiles`, with
a JSON API (`/api/status`, `/api/settings`, `/api/settings/dmx|network`, `/api/restart`, `/api/factory-reset`); the
old `/settings` endpoint is gone. `tools/artnet_send.py` and `artnet_demo.py` take `--sacn`. Checked: all firmware
builds, the new self-tests under ASan/UBSan (in a standalone harness on macOS: the renderer links only on Linux), and
the parser against packets from the Python sender. **Confirmed on the lamp (9 December):** the automatic hostname is
unchanged (`uzumaru-show-67c9`), a set hostname works, sACN from QLC+ (multicast, "joined 1 of 1") and from
`artnet_demo.py --sacn`, a static address (a wrong subnet made the lamp unreachable as expected), and recovery through
the setup access point. The page warns before saving a static address only when it is off the lamp's current network
(a warning on every save gets clicked away). The GDTF lists sACN as well as Art-Net (validates against gdtf.xsd);
GDTF Share still has the first upload.

**Open:**
- **Releases (to do):** GitHub Actions + semantic-release as in the owner's lilygo-motion-controller
  (`.releaserc.json`, release job attaching the firmware .bin files, CHANGELOG.md, VERSION.txt shown on the web page).
  Needs conventional commit subjects on `main` (`feat:`, `fix:`...): the squash-merge messages and AGENTS.md's commit
  rules change with it. Releases would attach `m5stack_atoms3_show` (for ElegantOTA) and the two home lamp builds.
- **Flicker on slow patterns (to do):** at dark/light edges (e.g. Parastichy) LEDs flicker. FastLED's temporal
  dithering at low brightness, with a frame rate that isn't steady. Lumifera fixed the same thing (its commits
  95d4f68, 1e1d191, 7ba84c9): a 16-bit colour pipeline and its own dithering, updated once per transmitted frame by
  I2SClocklessLedDriver. Uzumaru uses FastLED on RMT (256 LEDs = 7.7 ms per frame, so at most ~130 updates/s), so it
  doesn't carry over as is. First step: A/B builds (dither off; dither on with a steady show() rate) for the owner to
  compare at the lamp.
- Show edition pixel mode (`show_pixels.cpp`; master dimmer + 256 pixels centre outward over two universes) and the
  settings form (`show_settings.cpp`, NVS; mode, universe, start address): the owner ran `artnet_demo.py --pixels` on
  the lamp (8 December, about 26 frames/s, limited by the Python sender). The demo's walk and arm effects were wrong
  (seed order is not spatial order) and are fixed in the script; the fix is unconfirmed. The 160 mm LED span in the
  GDTF (`GDTF_PIXEL_SPAN_M`) is measured. Combined mode (profile 1 + pixels) is a later step. Web log: live lines get
  the browser's clock (no NTP: show networks often have no internet); `tools/lamp_log.py` does the same in a terminal.
- Show edition: the colour override and a real desk are untested on the lamp. Confirmed on the lamp (8 December): web
  log, the restart button (LEDs dark, reset reason SW), ElegantOTA from PlatformIO, the dimmer curve. The LED pause
  during an update is new.
- **Power budget: measure it.** `FastLED.setMaxPowerInVoltsAndMilliamps()` (main.cpp) scales brightness down from its
  own LED model, which the owner found very conservative. At 2000 mA (Show) busy full-colour patterns (Flower, Spiral,
  ColorWheel, Bloom, PolarNoise...) are held near brightness 150, so the top of the dimmer does nothing for them.
  Measure the real current with a multimeter (white and a few busy patterns at full brightness, per board), then raise
  `MAX_POWER_MILLIAMPS` in `boards/*.h` to what the supply really allows, or scale FastLED's estimate by a measured
  factor.
- beatsense reading (`-D UZUMARU_BEATSENSE`) compiles but has never talked to a real board.
- Wokwi CI needs a `WOKWI_CLI_TOKEN` secret, which the owner could not set from the iOS app.
- The owner's local PlatformIO had stale global platforms (pioarduino 55.3.34 reinstalling `mklittlefs` on every run,
  official 6.9.0); `platformio.ini` now names `platformio/espressif32` so builds match CI regardless.
- Old branches the session could not delete (proxy policy): `claude/uzumaru-restructure-review-eumy7o` here (identical
  to `main`), and `claude/uzumaru-preview`, `-39`, `-update`, `-tuning` in costyn/costyn.github.io (all merged or superseded).
- The recommendations below.

## Recommendations (not changed)

These change how patterns look or need a test on the lamp, so they are left for you to decide.

1. **Cap the frame rate.** `runPattern` runs every 1 ms, so the frame rate is whatever the current pattern pair allows
   (an estimated 60-90 fps; worth logging on the lamp). Feedback patterns (`nblend(..., 16)`, `fadeToBlackBy`, SoftTwinkles, FireComets, PlasmaBall) and the
   `EVERY_N_MILLISECONDS` ones then run at a speed that depends on which other pattern shares the frame. A fixed 60 fps
   (16 ms task) would make them consistent, but would slow some down from what you're used to. The new Vortex shows the
   alternative: fade by elapsed time (`fadeByTime()`, declared in `patterns.h`).
2. **Render only the visible buffer outside a crossfade.** It halves the CPU per frame (and with item 1 frees time for
   beatsense polling). Needs a `patternNeedsInit` on the incoming buffer, which `changePattern()` now sets.
3. **Some patterns ignore the speed knob**: fire2021 (on purpose), DigitalRain and F_lying (fixed `EVERY_N_MILLISECONDS`),
   SoftTwinkles (per frame), PlasmaBall and FireComets (the speed only shifts a `beatsin8` BPM, so they never run backwards). Worth
   marking per pattern, so the knob LED could show "speed not supported".
4. **hypnoticWaves scales by `g_currentBrightness`** while FastLED also applies the brightness, so it is squared: at
   brightness 100 the pattern peaks at about 15% output. If that's not intended, use 127.5 like hypnoticWings.
5. **Names with a leading underscore at global scope** (`_runner`, `_taskX`, `_renderBuffer`) are reserved identifiers in
   C++. Harmless in practice; rename to `g_` when convenient.
6. **Lookup tables are defined in headers** (`tables.h`, `wled_palettes.h`, `geometry.h`). They are `const`, so each file
   gets its own copy and unused copies are dropped by the linker. Fine at this size; move to `.cpp` files if more files
   start including them.

## Music reactivity (beatsense)

`src/audio.h` is shaped like a beatsense frame (tempo, beat phase, beat-in-bar, levels, onsets, energy, groove):

- **Wiring**: beatsense is an I2C slave at 0x42, so it shares the encoder's bus (pins in `src/boards/`) with no new pins. The
  pull-ups live on the beatsense board. beatsense runs at 400 kHz; if the encoder is happy at that speed too,
  `Wire.setClock(400000)` would make the 18-byte read four times shorter.
- **Code**: `-D UZUMARU_BEATSENSE` makes `audioUpdate()` read and CRC-check a frame each render frame, falling back to the
  synthetic beat when there is no board or no signal. This compiles but has not run against a real board.
- **Patterns**: Heartbeat follows `beatPhase` and `beatInBar` and scales with the bass level; Ripples drops on each beat
  when live. The beat phase is state, so a pattern can draw "where in the beat we are" without missing beats.
- **Next steps**: decide which patterns react (a per-pattern flag), and use `energy`/`groove` to pick calmer or busier
  patterns. If polling costs too much frame time, poll every second frame; the phase is extrapolated on the board.

## Testing without the lamp

- `tools/preview` renders any pattern from the real code (and publishes the web preview); `tools/preview/brightness.py`
  measures average LED output. `.github/workflows/build.yml` builds both boards and the beatsense variant, checks
  `geometry.h`, fails on GPS data in photos and renders every pattern, on each push and weekly.
- None of these can see LED signal timing: the S3 FastLED problem only showed on the lamp.
- **Wokwi**: `wokwi.toml` and `diagram.json` (Wokwi's own Splendida part) simulate the Atom Lite build; see
  `tools/wokwi/README.md`. It needs a `WOKWI_CLI_TOKEN` (wokwi.com, CI tokens). No encoder part, so only the auto playlist.
