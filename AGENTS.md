# Uzumaru: notes for coding agents

Uzumaru is a round LED lamp: 256 WS2812B LEDs on a Fibonacci (Vogel/sunflower) spiral PCB (the Splendida 256), an M5Stack
Atom S3 Lite (ESP32-S3; older lamps: Atom Lite, ESP32-PICO-D4), and one DuPPa I2C RGB rotary encoder as the only control.
PlatformIO, Arduino framework, FastLED, TaskScheduler. Photos, the manual and the live pattern preview are on the owner's
GitHub Pages site, https://costyn.github.io/uzumaru/ (repo costyn/costyn.github.io, folder `uzumaru/`). Read `README.md`
for the user-facing picture, `docs/ARCHITECTURE.md` for how the firmware works, and **`docs/TODO.md` for where things
stand and what is open** (the handover note, by area and priority: keep it current when you change something).
Finished work goes in `docs/HISTORY.md` (one line) or, from v3.1.0 on, the release notes. Don't repeat the same facts
in several documents: link to the one place instead.

## Hardware testing

Only the owner can flash and watch the lamp (a local session on the owner's Mac may flash over USB when a lamp is
connected, but ask first). So:

- Never say something "works" or was "tested" unless it ran. Say what was checked: compiled for the ESP32, rendered on
  the desktop, ran under sanitizers, simulated in Wokwi.
- Don't tell the owner that you haven't flashed it or that it hasn't run on the lamp: they know only they can do that.
  Say what you checked, and point out what to watch for at the lamp when a change is risky. The "untested on hardware"
  note belongs in commit messages and `docs/TODO.md`, not in every reply.
- Prefer changes you can verify with the tools below. Keep risky runtime changes small, separate, and listed in the
  commit message so the owner knows what to try first at the lamp.
- When something only fails on the lamp, give the owner small A/B builds (extra PlatformIO environments) rather than
  guesses: that is how the S3 FastLED problem was found. Boot logs (`pio device monitor`, or the Show edition's web log
  at `http://<lamp>/`) show the reset reason and the setup stages.

## Build and verify

```
pio run -e m5stack_atomlite_s3 -e m5stack_atomlite -e m5stack_atoms3_show   # all firmware (must stay green)
.pio/preview/preview --selftest                                  # desktop tests: colour override, DMX decoding (after build.sh)
.pio/preview/preview --dmx-chart > docs/show/DMX_CHART.md        # regenerate the Show DMX chart; CI checks it is current
.pio/preview/preview --qxf > docs/show/Lazarus_Lightworks-Uzumaru_Show.qxf          # and the QLC+ fixture definition (CI checks it too)
.pio/preview/preview --gdtf > docs/show/gdtf/description.xml && python3 tools/make_gdtf.py   # and the GDTF file (CI too)
PLATFORMIO_BUILD_FLAGS=-DUZUMARU_BEATSENSE pio run -e m5stack_atomlite_s3   # with the beatsense reader
tools/preview/build.sh                                           # desktop renderer -> .pio/preview/preview
python3 tools/preview/make_preview.py png out.png <Pattern> 1 3 6     # stills to look at
python3 tools/preview/make_preview.py html out.html [Pattern ...]     # animated page (publish as an artifact for the owner)
python3 tools/gen_geometry.py > src/geometry.h                   # only if tables.h changes; CI checks it is current
tools/preview/publish.sh ../costyn.github.io                     # refresh the public preview (then commit there)
tools/wokwi/smoke.sh                                             # Wokwi boot test (needs WOKWI_CLI_TOKEN)
python3 tools/web_dev.py [--lamp <host>]                          # Show web page at localhost:8000: mock lamp, or a real one's API
python3 tools/preview/make_preview.py thumbs web/thumbs.json    # the Control tab's pattern frames, after pattern changes
python3 tools/fleet.py [host ...]                                # the meadow: all lamps on the network at localhost:8001 (read-only)
UZUMARU_OTA_HOST=uzumaru-87cc.local pio run -e m5stack_atomlite_s3_ota -t upload   # over the network (also _atomlite_ota, _atoms3_show_ota)
```

- The renderer compiles the real pattern sources against the real FastLED (stub platform) with a simulated clock. Use it
  to look at every pattern you write or change: render PNG stills at a few times and actually view them.
- **Refactors must be behaviour-preserving**: render every pattern before and after (`preview <pattern> 6 7 12 1 > x.bin`)
  and compare the bytes. A pure refactor gives identical output.
- `preview <pattern> <seconds> <palette> <frame-ms> <stride> <speed> <uptime-hours>`: also try negative speed and a long
  uptime (e.g. 60) for anything time-based.
- For memory/overflow bugs, build the renderer with `-fsanitize=address,undefined` (see the g++ line in `build.sh`) and
  run all patterns.
- CI (`.github/workflows/build.yml`) builds the three lamp envs, checks the generated files, runs the
  self-tests and renders every pattern. It runs on `main`, pull requests, weekly and by hand, not on branch pushes (to
  spare GitHub): check a branch with `gh workflow run Build --ref <branch>` when it matters, and don't push just to
  trigger CI. Markdown-only changes don't run it. `.github/workflows/wokwi.yml` (run by hand) boots the Atom Lite build in Wokwi when the `WOKWI_CLI_TOKEN` secret is set (it
  isn't yet: the owner can't set secrets from the iOS app). Wokwi has no part for the encoder.
- When patterns change, refresh the public preview with `publish.sh` and propose the Pages change on a branch of
  costyn/costyn.github.io (it is the owner's live site; don't push its `main` without asking). The Control tab
  plays those clips, and its built-in frames come from `web/thumbs.json`: regenerate that too (`make_preview.py
  thumbs`, above). Keep these chores out of the owner's way: do them, and mention them in one line at most.

## Code layout and conventions

- `src/main.cpp` owns the runtime: TaskScheduler tasks, render loop, the two-buffer crossfade, brightness, palettes.
  `<TaskScheduler.h>` (the implementation) is included **only** there; everything else includes
  `<TaskSchedulerDeclarations.h>` via `globals.h`.
- Boards: `src/boards/atom_s3.h` and `atom.h` hold pins (`DATA_PIN`, I2C) and the LED power budget; the PlatformIO env
  sets `UZUMARU_BOARD_ATOM_S3` or `UZUMARU_BOARD_ATOM` and `config.h` includes the matching header. It must be included
  after `FastLED.h` (FastLED uses `DATA_PIN` as a template parameter name), so never force-include it with `-include`.
  Code must run on both the ESP32 and the ESP32-S3: no hard-coded GPIOs outside `boards/`.
- **Show edition** (`m5stack_atoms3_show`, flag `UZUMARU_SHOW`, `boards/atom_s3_show.h`, `docs/show/`): PoE, W5500
  Ethernet through the core's `ETH.h` (never `Ethernet.h`: it uses the W5500's own TCP/IP stack and fails silently on
  the ESP32), no encoder (`HAS_ENCODER 0`). DMX by sACN (`show_sacn.cpp`, parser `show_e131.cpp`) or Art-Net
  (hideakitai/ArtNet's `ArtnetETH.h`, `show_artnet.cpp`); both hand data to `show_dmx.cpp`. Inputs change the lamp
  only through `controls.h`. The web page is `web/` (index.html, style.css, app.js, control.js: plain JS with `// @ts-check`, no build
  step; gzipped into the firmware by `tools/web_files.py`, JSON API in `show_web.cpp`; the Control tab is
  `control.js` + `web_control.cpp`, its websocket `/ws`); DMX and network
  settings live in `show_settings.cpp` (checks are pure and self-tested); pixel mode
  (`show_pixels.cpp`) numbers the pixels from the centre outward. The gobo and colour-macro lists in `show_profile.cpp` are **append-only** (saved desk scenes use their
  numbers); a new playlist pattern or palette must be appended there too, or `--selftest` fails.
- **Networked builds:** `UZUMARU_NETWORK` (both editions: DMX, settings, the web page, firmware updates) with either
  `UZUMARU_SHOW` (Ethernet, `show_network.cpp`) or `UZUMARU_WIFI` (home lamps, Atom S3 and Atom Lite: `wifi_network.cpp` with the
  setup access point, Improv Wi-Fi setup in `improv.cpp`). Both network layers implement `show_network.h`; the page
  adapts to `network.wifi` in `/api/status`. The `show_` file names stayed to avoid churn (TODO.md, technical debt).
- Log with `logPrintf()` (`lamp_log.h`, via `globals.h`), not `Serial.printf()`: the Show edition also sends every
  line to its web log page (`show_web.cpp`; firmware updates from the System tab, `POST /api/firmware`). On home lamps the serial port also carries Improv
  packets; they don't mind log text in between.
- `src/config.h`: tuning constants. `src/globals.h`: shared state and the `Pattern {name, render}` type.
- Patterns are `void Name(CRGB *ledBuffer)` and must draw into the buffer they are given, never into `leds[]` or a
  specific buffer: two patterns render at once while crossfading. Register them in `src/patterns/playlist.cpp` with
  `PATTERN(Name)` and declare them in `src/patterns/patterns.h`.
  - Buffers have `NUM_LEDS + 1` entries; the lookup tables return `NUM_LEDS` for "no LED here", so that write is harmless.
  - Stateful patterns reset with `if (patternNeedsInit(ledBuffer)) { ... }`.
  - Time: use the speed-scaled clock, never `millis()` (unless the pattern deliberately ignores the speed knob).
    `animTime16(k)` for 16-bit phase math, `phase16(hz)` (shared helpers `phase16`, `forwardMs`, `fadeByTime` are
    declared in `patterns.h`), `fmod(g_timeAccumulator * k, 2 * PI)` for
    `sin()`. The clock can run backwards (negative speed); particles use `forwardMs()`.
  - Prefer elapsed-time fades (`fadeByTime()`) over per-frame `fadeToBlackBy`: the frame rate is not fixed.
- `src/patterns/ldirko.cpp` is ported from ldirko's firmware; `mapped.cpp` is the owner's patterns on ldirko's maps;
  `spiral.cpp` uses the exact geometry; `fibonacci256.cpp` holds ports from Jason Coon's Fibonacci256 firmware (GPL-3.0). New geometry-based patterns go in `spiral.cpp` (or a new file listed in
  `patterns.h`'s header comment).
- `src/geometry.h` (generated): per physical LED `ledX`, `ledY` (0-255, y down, centre 128), `ledAngle` (0 = up, clockwise),
  `ledRadius`, `ledRank` (seed order from the centre). Spiral arms: `rank % F` is the arm of family F (8, 13, 21, 34),
  `rank / F` the position along it, `(rank * q) % F` the arm's order round the disc (q = 3, 5, 8, 13 for F = 8, 13, 21,
  34). The 21 arms wind clockwise outward, the 34 counter-clockwise; the PCB is wired along the 21 arms.
  `ledX`, `ledY`, `ledAngle` are turned by the lamp's orientation setting (`orientation.cpp`, RAM copies of the
  `*Upright` tables); patterns with an up or down must use them or the grid maps (`XY_fibon_PLANAR`, `XY_CYLINDER`),
  which turn too. Render turned with `PREVIEW_TURN=180`.
- `src/audio.h`: `g_audio` is a beatsense frame (tempo, beat phase, levels). Without a board it is a synthetic beat set by
  the speed knob. `-D UZUMARU_BEATSENSE` polls a real board at I2C 0x42 on the encoder's bus (untested on hardware).
  `lib/beatsense_protocol` is copied from github.com/costyn/beatsense; update it by copying, don't edit.
- Match the surrounding style: Allman braces, 4-space indent in pattern files (2 in `main.cpp`), short comments that say
  why. Keep FastLED integer math (`sin8`, `scale8`, `qadd8`) in per-LED loops; avoid `double` there (software-emulated
  on the ESP32).

## Pattern design guidelines (the owner's taste, from watching them on the lamp)

The panel has only 256 LEDs behind a diffuser, and the owner judges patterns at the power-on defaults (brightness 100,
raised from 50 in late October 2026; speed 0.08). What worked and what didn't, October 2026:

- **Less is more.** A few strong elements beat many small ones: 3-4 thin spiral arms rather than 10 overlapping bands
  (Parastichy), runners on half the arms (SeedRunners). Fine detail is lost at this resolution: a pattern that breaks
  into many independent moving bits looks like noise (WLED's DriftRose did; ours stays one coherent figure).
- **Vary brightness, don't shove colours around.** The favourites keep colours roughly in place, or drifting slowly,
  and move *light* through them: pulses, glints, waves of brightness or shadows over a calm palette (Uzumaki, Bloom's glint,
  Octopus, pridePalette). Fast-moving colour fields read as (too) busy. In the owner's words about pridePalette: the
  brighter LEDs look as if they move towards you in space, as if each sat on a little actuator. That depth effect,
  from brightness alone, is the thing to aim for. Various other patterns do this well too, like hypnoticWaves and Bloom. 
- **Bright enough at the default brightness.** Check with `tools/preview/brightness.py` (average LED output, 0-255): full-field
  patterns should land around 30-45; Pacifica (18) and PolarLights (20) were too dark at brightness 50. Sparse patterns can sit lower if
  their features are bright. Don't judge brightness from the web preview: a screen can't match the LEDs (the owner:
  even full brightness on the web doesn't match the lamp at 50), so its slider starts at full; use the numbers.
- **Palettes with dark stretches** (about half the set: Vintage, Semi Blue, Yelblu Hot...) suit patterns where dark is
  the background. A pattern that spreads a whole palette over the disc (Bloom) should skip them.
- **Smooth at the default speed.** Slow gradients on few LEDs step visibly (FastLED's dithering is off: it flickered at
  low brightness). Use 16-bit palette positions (`paletteColor16()`) for slow-moving gradients, and pick rates that look
  smooth at speed 0.08 (ColorWheel needed 1.6x its first rates).
- **Loops stay calm.** Strobing, high-contrast pulses (Heartbeat) are too intense for the playlist; keep them for
  one-shot music reactions.
- Liked on the lamp: Uzumaki, Ripples, Vortex, Emitter, SwirlFibonacci, PolarNoise, Octopus, pridePalette, and after
  tuning ColorWheel and DriftRose. Bloom was tuned several times (palette wipe, white planting flash, deeper glint,
  bright palettes only); the last round is not confirmed yet.

## Dependencies

The owner prefers current versions. `platformio.ini` tracks the latest releases; pin a dependency only when a release
actually breaks the build or behaviour, with a comment saying why and what would unpin it. CI runs weekly to catch
upstream breakage.

**FastLED is pinned to 3.9.15 for the Atom S3** (November 2026): with FastLED 3.10.x (checked up to 3.10.8) the S3
sends the LEDs a garbage signal (all full red; the current draw drops USB), with FastLED's RMT and SPI drivers alike
and on Arduino-ESP32 2.0.17 and 3.3 alike; 3.9.15 works on the latest core. Bisected on the owner's hardware. The
Atom Lite is fine with 3.10. Before unpinning, have the owner flash a newer FastLED on an S3 lamp: the desktop
renderer and CI cannot see LED signal timing.

**The S3 doesn't use FastLED's LED driver** (December 2026): `src/led_output_rmt_dma.h` sends the frames by RMT with
DMA through the `led_strip` component bundled in FastLED (FastLED's own RMT driver has DMA off and glitched when the
knob was turned quickly; its SPI driver corrupted the heap; its S3 I2S driver needs PSRAM, which the Atom S3 Lite
lacks). FastLED still does brightness, colour correction and the power limit. It includes FastLED-internal paths, so
check it on any FastLED upgrade. The Atom Lite (no RMT DMA) uses `src/led_output_rmt.h`: ESP-IDF's RMT driver
with all 8 memory blocks, so Wi-Fi interrupts can't starve it (FastLED's driver there has 2-3).

## Attribution and licenses

GPL-3.0 firmware (inherited from ldirko's). Keep the original author headers in `ldirko.cpp`, `tables.h` and the palette
files, and say what was modified. The PCB design is CC BY-SA 4.0 (Uri Shaked / Wokwi). Update `CREDITS.md` when adding
third-party code, palettes or assets.

## Photos

Photos come from the owner's phone and can carry the GPS location of their home. Strip the EXIF GPS block (losslessly,
e.g. `piexif`, or `exiftool -gps:all=`) before committing any image here or to costyn.github.io. CI fails on GPS data
in this repo.

## Working style

- **Stay inside `~/Developer/platformio`.** Never search, list or read anything on the owner's computer outside it: no
  `find /`, no `find ~`, nothing in `/Volumes` (network drives: macOS asks the owner for permission), home folders or
  system folders. Tools doing their own job are fine (`pio` uses `~/.platformio`, your session's scratch folder). If you
  need something outside, such as a framework header in `~/.platformio/packages`, ask first and give the exact path.
- Use subagents for self-contained work (broad searches, dependency upgrades, research, tool setup), with a cheaper model
  where the task allows, to save tokens. Give them exact paths and tell them which files they may touch.
- Work on a feature branch; don't push to `main` and don't open PRs unless the owner asks (the owner usually says
  "merge to main" once happy). The same goes for costyn.github.io, the live site.
- **Merge to `main` as one squashed commit** (`git merge --squash`), with a message that sums up the whole branch: what
  changed, why, and what was verified. The owner doesn't want the branch's small steps on `main`. After the merge,
  don't reuse the merged branch: start the next piece of work on a new branch from `main` (no force-push), so the next
  squash doesn't carry the old commits again.
- **Squash-merge subjects on `main` are Conventional Commits: they decide the release.** Every push to `main` runs
  semantic-release (`.releaserc.json`, the `release` job in `build.yml`): `feat:` makes a minor release, `fix:`,
  `perf:` and `refactor:` a patch, `feat!:` or a `BREAKING CHANGE:` footer a major one; `docs:`, `chore:`, `ci:`,
  `build:`, `test:` and `style:` make none. A scope is optional (`feat(show): ...`). The release job builds the
  firmware with that version (`tools/release_build.sh`), publishes a GitHub release with the .bin files, commits
  CHANGELOG.md and puts the release on the web installer (costyn.github.io, deploy key `SITE_DEPLOY_KEY`), where the
  lamps' update check finds it. Pick the type for what the owner gets: a new pattern or setting is `feat`, a bug they could see is
  `fix`, docs and tooling only is `docs`/`chore`/`ci`. Branch commits don't need the prefix (they are squashed away).
  The version shows in the boot log and on the Show web page (`g_firmwareVersion`, from `tools/version.py`).
- **Ask before large or hard-to-reverse changes, and confirm what the owner means before merging.** Before squash
  merging a branch with many commits (20+), rewriting history, force-pushing, or any change touching many files, check
  `git log main..<branch>` and `git status`, say what you are about to do ("squash N commits into one on main, then
  push"), and wait for a yes. Ambiguous requests such as "merge the branch" get a question, not a guess.
- **Note technical debt when you create it.** A shortcut you take knowingly (a workaround, a test you couldn't run, a
  name kept to avoid churn, duplicated code) goes in `docs/TODO.md` under "Technical debt", with why, in the same
  commit. Remove the entry when it's paid off.
- Commit messages: a short imperative subject (on `main`: with the Conventional Commits type, see above), then what
  changed and why, and what was verified (and how).
