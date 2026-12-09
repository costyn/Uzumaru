# To do

Where things stand and what is open: the handover note. Keep it current: add items as you find them, remove them when
done (one line in [HISTORY.md](HISTORY.md) if it's worth remembering; releases go in CHANGELOG.md by themselves).
How things work: [ARCHITECTURE.md](ARCHITECTURE.md).

Priorities: **P1** next up · **P2** soon · **P3** some day. 🔦 = needs the owner at the lamp.

## Now

All lamps run `main` as of December 2026. Home lamps: owner-reviewed patterns (guidelines in `AGENTS.md`). Show
edition: confirmed at the lamp up to sACN, static IP and the access point (see HISTORY.md). The first automatic
release (v3.1.0) happens when the releases branch merges.

## Hardware

- **P1 🔦 Measure the power budget.** `FastLED.setMaxPowerInVoltsAndMilliamps()` scales brightness down from its own LED
  model, which looks very conservative: at 2000 mA (Show) busy full-colour patterns (Flower, Spiral, ColorWheel, Bloom,
  PolarNoise...) are held near brightness 150, so the top of the dimmer does nothing for them. Measure the real
  current (white and a few busy patterns at full brightness, per board), then raise `MAX_POWER_MILLIAMPS` in
  `boards/*.h` to what the supply allows, or scale FastLED's estimate by a measured factor.
- **P3 🔦 FastLED 3.10+ on the Atom S3.** Pinned to 3.9.15 (AGENTS.md, Dependencies). Try each new FastLED release on an
  S3 lamp before unpinning. Plan B: hpwit's I2SClocklessLedDriver for the output only (S3 via the LCD peripheral).
- **P3 🔦 beatsense board:** `-D UZUMARU_BEATSENSE` compiles but has never talked to a real board.

## Firmware: runtime and patterns

- **P1 🔦 Flicker on slow patterns** at dark/light edges (e.g. Parastichy): FastLED's temporal dithering at low
  brightness, with an uneven frame rate. Lumifera fixed the same thing (its commits 95d4f68, 1e1d191, 7ba84c9) with a
  16-bit colour pipeline and its own dithering, updated once per transmitted frame by I2SClocklessLedDriver. Uzumaru
  uses FastLED on RMT (256 LEDs = 7.7 ms per frame, at most ~130 updates/s), so it doesn't carry over as is. First
  step: A/B builds (dither off; dither on with a steady `show()` rate) for the owner to compare. Related: the next item.
- **P2 Cap the frame rate.** `runPattern` runs every 1 ms, so the frame rate is whatever the pattern pair allows (an
  estimated 60-90 fps; worth logging). Feedback patterns (`nblend(..., 16)`, `fadeToBlackBy`, SoftTwinkles, FireComets,
  PlasmaBall) and `EVERY_N_MILLISECONDS` ones then run at a speed that depends on the other pattern in the frame. A
  fixed rate makes them consistent but slows some down; the alternative is elapsed-time fades (`fadeByTime()`).
- **P2 Render only the visible buffer outside a crossfade:** halves the CPU per frame (room for beatsense polling).
  Needs `patternNeedsInit` on the incoming buffer, which `changePattern()` already sets.
- **P3 Patterns that ignore the speed knob:** fire2021 (on purpose), DigitalRain and F_lying (fixed
  `EVERY_N_MILLISECONDS`), SoftTwinkles (per frame), PlasmaBall and FireComets (speed only shifts a `beatsin8` BPM, so
  they never run backwards). Could be marked per pattern, so the knob LED shows "speed not supported".
- **P3 hypnoticWaves scales by `g_currentBrightness`** while FastLED also applies brightness, so it is squared: at
  brightness 100 it peaks at about 15% output. If not intended, use 127.5 like hypnoticWings.
- **P3 Music reactivity:** decide which patterns react (a per-pattern flag); use `energy`/`groove` to pick calmer or
  busier patterns; poll every second frame if polling costs too much.
- **🔦 Unconfirmed tuning:** Bloom's last round (deeper glint, bright palettes only), the default brightness of 100.

## Show edition: DMX and network

- **P2 🔦 Untested at the lamp:** the colour override, a real lighting desk, crossfades under fader moves, the fixed
  walk/arm effects in `artnet_demo.py --pixels`, the LED pause during a firmware update.
- **P2 Upload the current GDTF to GDTF Share** (owner): Share has the first version; the repo's lists sACN too.
- **P2 Combined mode:** profile 1 + pixels (+ a pixel-mix channel); decide how modes switch.
- **P3 Recovery from a wrong static address without unplugging:** the access point only starts when Ethernet is down,
  and on PoE that means a PoE injector with its LAN side unplugged, or USB power. Idea: also open the access point for
  the first minutes after boot when a static address is set.
- **P3 DMX on the home lamp over Wi-Fi** (sACN/Art-Net): the control layer keeps it a small step.
- **P3 sACN universe discovery** (E1.31 section 8) so desks list the lamp, as Art-Net's ArtPoll does.

## Web page

- **P3 Screenshot test in CI:** render the page with `tools/web_dev.py` (mock) and headless Chrome, to catch layout
  breaks like the log tab's duplicate id.

## Tooling, CI, releases

- **P1 Watch the first release run** after the releases branch merges: tag v3.1.0, the six .bin files and checksums
  on the GitHub release, the `chore(release)` commit with CHANGELOG.md. Flash `uzumaru-show-3.1.0.bin` through the web
  page once to check the version shows.
- **P3 Wokwi CI** needs a `WOKWI_CLI_TOKEN` secret (the owner couldn't set it from the iOS app).
- **P3 Old branches** the cloud sessions couldn't delete: `claude/uzumaru-restructure-review-eumy7o` here (identical to
  `main`), `claude/uzumaru-preview`, `-39`, `-update`, `-tuning` in costyn/costyn.github.io (all merged or superseded).

## Technical debt

Shortcuts taken knowingly, to fix later. Add one when you create it (AGENTS.md asks for this); say why it was taken.

- **The desktop renderer only links on Linux:** `build.sh` links with GNU ld's `--allow-multiple-definition` (our clock
  and FastLED's stub both define the time functions). On the owner's Mac the self-tests can only run in a hand-made
  harness. Fix: leave FastLED's stub clock out of the link instead of overriding it.
- **`conventional-changelog-conventionalcommits` pinned to ^9** (package.json): 10.x needs
  conventional-changelog-writer 9, but `@semantic-release/release-notes-generator` 14.1.1 brings writer 8, and the
  first release run failed on it ("Missing helper"). Unpin when release-notes-generator moves to writer 9 (check with
  a dry run: `npx semantic-release --dry-run --no-ci` on a checkout of `main`, Node >= 26.13).
- **`artnet_send.py` and `artnet_demo.py` also send sACN** (`--sacn`) but keep their names, to avoid churn in the
  docs. Rename to `dmx_send.py` / `dmx_demo.py` some time.
- **`selftest.inc` is ~900 lines** mixing tests with the chart, QLC+ and GDTF generators. Split the generators out.
- **Reserved names:** globals with a leading underscore (`_runner`, `_taskX`, `_renderBuffer`) are reserved in C++.
  Harmless in practice; rename to `g_` when touching them.
- **Lookup tables defined in headers** (`tables.h`, `wled_palettes.h`, `geometry.h`): `const`, so each includer gets
  a copy the linker drops if unused. Move to `.cpp` files if more files include them.
