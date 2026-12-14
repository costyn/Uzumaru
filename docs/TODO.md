# To do

Where things stand and what is open: the handover note. Keep it current: add items as you find them, remove them when
done (one line in [HISTORY.md](HISTORY.md) if it's worth remembering; releases go in CHANGELOG.md by themselves).
How things work: [ARCHITECTURE.md](ARCHITECTURE.md).

Priorities: **P1** next up · **P2** soon · **P3** some day. 🔦 = needs the owner at the lamp.

## Now

All lamps run `main` as of December 2026. Home lamps: owner-reviewed patterns (guidelines in `AGENTS.md`). Show
edition: confirmed at the lamp up to sACN, static IP and the access point (see HISTORY.md). Releases are
automatic; v3.1.0 was the first (9 December).

## Hardware

- **P1 🔦 Measure the power budget.** `FastLED.setMaxPowerInVoltsAndMilliamps()` scales brightness down from its own LED
  model, which looks very conservative: at 2000 mA (Show) busy full-colour patterns (Flower, Spiral, ColorWheel, Bloom,
  PolarNoise...) are held near brightness 150, so the top of the dimmer does nothing for them. Measure the real
  current (white and a few busy patterns at full brightness, per board), then raise `MAX_POWER_MILLIAMPS` in
  `boards/*.h` to what the supply allows, or scale FastLED's estimate by a measured factor.
- **P3 🔦 FastLED 3.10+ on the Atom S3.** Pinned to 3.9.15 (AGENTS.md, Dependencies). Try each new FastLED release on an
  S3 lamp before unpinning. Worth a try now: the S3 sends through our own output (`led_output_rmt_dma.h`), so
  3.10's broken S3 drivers may no longer matter, if its bundled `led_strip` still works.
- **P3 🔦 beatsense board:** `-D UZUMARU_BEATSENSE` compiles but has never talked to a real board.

## Firmware: runtime and patterns

- **P3 Patterns that ignore the speed knob:** fire2021 (on purpose), DigitalRain and F_lying (fixed
  `EVERY_N_MILLISECONDS`), SoftTwinkles (per frame), FireComets (fixed rates now), PlasmaBall (speed only shifts a `beatsin8` BPM, so it never
  runs backwards). The Control tab greys out the speed arc for these (`fixedSpeed` in thumbs.json); the knob LED could
  show "speed not supported" too.
- **P3 FastLED 3.10's `blend8` rounds to nearest** (3.9.15 truncates): `nblend` with a small amount stalls up to 7
  short of its target, so feedback patterns can look different on the Atom Lite than on the S3 (FireComets' leftover
  glow was one; it now steps towards its colours itself). Others that `nblend` small amounts may differ the same way.
- **P3 Music reactivity:** decide which patterns react (a per-pattern flag); use `energy`/`groove` to pick calmer or
  busier patterns; poll every second frame if polling costs too much.

## Firmware: misc features / ideas
- **🔦 Wavepool, to judge at the lamp** (new, December 2026; the owner liked it on the Show lamp): even waves from one
  point over the still palette, the source moving every 20-28 s with 4 s of crossing waves (average output 29).
- **🔦 Atom Lite on the new flash layout** (`min_spiffs`, from 3.8.0): the other Atom Lite owner installs 3.8.0
  over USB from the web installer (his lamp is still on 2.x). Lamps on the old layout keep updating over the
  network until the app outgrows 1.25 MB; then the System tab says to install over USB once.
- **P3 Control tab, later:** favourites or a personal playlist; a page for all lamps at once.
- **P3 Multi-lamp light show** over sACN on the home lamps.

## Firmware: bugs and fixes


## Show edition: DMX and network

- **P3 🔦 Crossfades under fader moves:** a desk moving the gobo or crossfade-time channel while a pattern crossfade
  is running (the code re-applies only changed channels so a running fade doesn't stall; not seen with a desk).
- **P2 Combined mode:** profile 1 + pixels (+ a pixel-mix channel); decide how modes switch.
- **P3 sACN: no way for desks to list the lamp.** E1.31 universe discovery (section 8) is sent by *sources* (the
  universes they transmit, on universe 64214), so a receiver can't announce itself with it; receiver discovery in the
  ANSI world is RDMnet (E1.33), far too heavy here. What the lamp could do: listen to universe discovery and show on
  its DMX tab which universes the sources on the network send, to help pick its universe. Art-Net already lists the
  lamp (ArtPollReply).


## Web page

- **P3 Screenshot test in CI:** render the page with `tools/web_dev.py` (mock) and headless Chrome, to catch layout
  breaks like the log tab's duplicate id.

## Tooling, CI, releases

- **P3 Wokwi CI** needs a `WOKWI_CLI_TOKEN` secret (the owner couldn't set it from the iOS app).
- **P3 Old branches** the cloud sessions couldn't delete: `claude/uzumaru-restructure-review-eumy7o` here (identical to
  `main`), `claude/uzumaru-preview`, `-39`, `-update`, `-tuning` in costyn/costyn.github.io (all merged or superseded).

- **P3 🔦 Web installer on the other lamps:** https://costyn.github.io/esp-web-tools/ installed 3.1.1 on an Atom
  Lite (owner, 9 December). Still to try: an Atom S3 home lamp, and a Show lamp (are its settings kept). New
  releases go there by themselves (above).
- **`conventional-changelog-conventionalcommits` pinned to ^9** (package.json): 10.x needs
  conventional-changelog-writer 9, but `@semantic-release/release-notes-generator` 14.1.1 brings writer 8, and the
  first release run failed on it ("Missing helper"). Unpin when release-notes-generator moves to writer 9 (check with
  a dry run: `npx semantic-release --dry-run --no-ci` on a checkout of `main`, Node >= 26.13).
- **`artnet_send.py` and `artnet_demo.py` also send sACN** (`--sacn`) but keep their names, to avoid churn in the
  docs. Rename to `dmx_send.py` / `dmx_demo.py` some time.
- **Seven palettes keep their cpt-city source names** (`Coral_reef_gp`...; `paletteNames` in `palettes.cpp`): the
  DMX macro list (`gMacroNames`, `show_profile.cpp`) finds palettes by these names, so the Control tab tidies them
  for display (`paletteName()` in `web/control.js`). Rename them in both lists at once some time (macro numbers stay).
- **`show_*` names for code both editions use** (`show_web.cpp`, `show_settings.cpp`, `show_dmx.cpp`...), kept
  when home lamps got Wi-Fi to avoid churn. Rename to `net_*` some time.
- **`selftest.inc` is ~900 lines** mixing tests with the chart, QLC+ and GDTF generators. Split the generators out.
- **Reserved names:** globals with a leading underscore (`_runner`, `_taskX`, `_renderBuffer`) are reserved in C++.
  Harmless in practice; rename to `g_` when touching them.
- **Lookup tables defined in headers** (`tables.h`, `wled_palettes.h`, `geometry.h`): `const`, so each includer gets
  a copy the linker drops if unused. Move to `.cpp` files if more files include them.
