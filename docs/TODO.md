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

- **P3 Smoother slow fades without dithering.** Dithering is off (it flickered at dark/light edges), so slow fades
  at low brightness step visibly. Lumifera's fix (its commits 95d4f68, 1e1d191, 7ba84c9): a 16-bit colour pipeline
  with its own dithering, synced to the transmitted frames. Big change; only if the steps bother.
- **P2 Cap the frame rate.** `runPattern` runs every 1 ms, so the frame rate is whatever the pattern pair allows:
  measured ~131/s on the Show lamp (Uzumaki/Parastichy), almost all of it `show()` (7.5 ms; build with
  `-D UZUMARU_FRAME_STATS` to log it). Feedback patterns (`nblend(..., 16)`, `fadeToBlackBy`, SoftTwinkles,
  FireComets, PlasmaBall) and `EVERY_N_MILLISECONDS` ones then run at a speed that depends on the other pattern in
  the frame. A fixed rate makes them consistent but slows some down; the alternative is elapsed-time fades
  (`fadeByTime()`).
- **P2 Render only the visible buffer outside a crossfade:** halves the CPU per frame (room for beatsense polling).
  Needs `patternNeedsInit` on the incoming buffer, which `changePattern()` already sets.
- **P3 Patterns that ignore the speed knob:** fire2021 (on purpose), DigitalRain and F_lying (fixed
  `EVERY_N_MILLISECONDS`), SoftTwinkles (per frame), PlasmaBall and FireComets (speed only shifts a `beatsin8` BPM, so
  they never run backwards). Could be marked per pattern, so the knob LED shows "speed not supported".
- **P3 hypnoticWaves scales by `g_currentBrightness`** while FastLED also applies brightness, so it is squared: at
  brightness 100 it peaks at about 15% output. If not intended, use 127.5 like hypnoticWings.
- **P3 Music reactivity:** decide which patterns react (a per-pattern flag); use `energy`/`groove` to pick calmer or
  busier patterns; poll every second frame if polling costs too much.

## Firmware: misc features / ideas
- new pattern ideas: 
  - waterbug; like the ripples water effect, it would be cool if a single point ran across the disc, causing a slowly fading V wake, then bouncing off the side and going in another random direction 
  - wavepool: instead of random ripples, have slow waves eminating from one point on the disc. change wave generator spot every 20 seconds or so.
- **P2 🔦 Home lamps on Wi-Fi, still to try:** sACN/Art-Net over Wi-Fi together with the knob (pickup).
- **P2 Atom Lite flash is ~92% full** with Wi-Fi (1.25 MB app slot). The control page may need a bigger slot
  (`min_spiffs` partitions), which takes one full USB install from the web installer.
- **P1 🔦 Web page: control the lamp** (branch `control-page`). The design is in `docs/design/control-page/` (read
  its README first). Built on the branch: the firmware API (`web_control.cpp`: the websocket `/ws`, `GET/POST
  /api/state`, `/api/patterns`, `/api/palettes`, through `controls.h`); the Control tab (`web/control.js`, from
  `prototype.html`; built in, gzipped with the rest of the page), previews from real renders; the mock in
  `tools/web_dev.py` (`--desk`). To do:
  - **At the lamp:** polling was replaced by the websocket `/ws` (owner, 11 December: requests piled up, lag, the
    full app couldn't pick patterns). On the Show lamp: smooth (owner); two sockets see a change in 30-45 ms.
    Still to see: knob changes on a home lamp. Drag brightness and speed, tap for off/on, patterns, palettes, autoplay, tint, towards white, crossfade
    time; with a desk sending, that a change holds until the desk moves that channel. "Off" is brightness 0: a knob
    turn then starts from the bottom, not from the level before (fine? or should the knob go back to that level).
  - **Previews follow the renders:** after adding or changing patterns, regenerate `web/thumbs.json` and run
    `publish.sh` (AGENTS.md), or the tab shows older renders or the approximate look.
  - **Autoplay/Paused for palettes** too, like the pattern one (owner): the palette row has "Auto" as a swatch now.
  - patterns without palettes should have the palettes grayed out/disabled so it's clear tapping a palette doesn't do anything
  Later: favourites or a personal playlist; a page for all lamps at once.
- **P3 Multi-lamp light show** over sACN on the home lamps.

## Firmware: bugs and fixes
- existing pattern fixes:
  - ripples has too many ripples. less ripples would be better; they need to be slightly brighter. Also reversing the animation has no effect... might be cool if they go backwards? 
  - or we could try, a static gradient palette as background, and the ripples only brightnen the leds; instead of different color ripples 
- scrolling through patterns quickly feels janky. sometimes it jumps quickly between patterns, and sometimes its stuck on crossfading. the "do not crossfade" threshold needs to be longer.


## Show edition: DMX and network

- **P2 🔦 Untested at the lamp:** the DMA LED output (3.1.2: check the boot log says `LED output: RMT with DMA`), a
  real lighting desk, crossfades under fader moves, the fixed
  walk/arm effects in `artnet_demo.py --pixels`, the LED pause during a firmware update.
- **P2 Upload the current GDTF to GDTF Share** (owner): Share has the first version; the repo's lists sACN too.
- **P2 Combined mode:** profile 1 + pixels (+ a pixel-mix channel); decide how modes switch.
- **P3 Recovery from a wrong static address without unplugging:** the access point only starts when Ethernet is down,
  and on PoE that means a PoE injector with its LAN side unplugged, or USB power. Idea: also open the access point for the first minutes after boot when a static address is set.
- **P3 sACN universe discovery** (E1.31 section 8) so desks list the lamp, as Art-Net's ArtPoll does.


## Show edition: misc features
- a config option to configure the animation orientation, in case it's mounted upside down or sideways: rotate 0, 90, 180, 270. Some patterns (digital rain, fire) are "gravity" oriented.

## Web page

- **P3 Screenshot test in CI:** render the page with `tools/web_dev.py` (mock) and headless Chrome, to catch layout
  breaks like the log tab's duplicate id.

## Tooling, CI, releases

- **P2 🔦 Releases to the web installer by themselves:** the release job now runs `tools/update_web_installer.sh`
  for each new release and pushes it to costyn.github.io with the deploy key in the secret `SITE_DEPLOY_KEY` (write
  access to that repo only; set up 12 December). Not run yet: watch the next release's `release` job, then check
  https://costyn.github.io/esp-web-tools/firmware.json shows the new version. By hand if it fails:
  `tools/update_web_installer.sh <version> ../costyn.github.io`, then commit and push there.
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
