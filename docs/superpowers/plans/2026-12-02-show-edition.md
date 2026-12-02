# Uzumaru Show Edition (profile 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A third firmware build, `m5stack_atoms3_show`, for the PoE/W5500 Show edition, controlled over Art-Net with the 10-channel profile 1, while the two home-lamp builds keep working exactly as before.

**Architecture:** A small control layer in `main.cpp` (declared in `controls.h`) becomes the one way to change brightness, pattern, speed, palette, crossfade time and colour override; the encoder and Art-Net both call it. The profile 1 decoding, the stable gobo/macro lists and the colour-override pass are pure functions in their own files, tested on the desktop through the existing preview renderer (`preview --selftest`). Ethernet (`network.cpp`) and Art-Net (`artnet.cpp`) compile only with `UZUMARU_ARTNET`.

**Tech Stack:** PlatformIO, Arduino-ESP32 3.x (espressif32 ^8.0.0), FastLED 3.9.15 (S3), TaskScheduler, core `ETH.h` (`ETH_PHY_W5500`), hideakitai/ArtNet 0.9.x (`ArtnetETH.h`).

**Spec:** `docs/superpowers/specs/2026-12-02-show-edition-design.md`

## Global Constraints

- `pio run -e m5stack_atomlite_s3 -e m5stack_atomlite` stays green; the home builds behave exactly as before.
- Show env: Atom S3, `DATA_PIN 8`, `MAX_POWER_MILLIAMPS 2000`, no DuPPa library, flags `UZUMARU_BOARD_ATOM_S3_SHOW` and `UZUMARU_ARTNET`.
- Ethernet only through the core's `ETH.h` with `ETH_PHY_W5500` on a dedicated `SPIClass`; never `Ethernet.h` or `ArtnetEther.h`.
- `WiFi.mode(WIFI_OFF)` and `btStop()` before `ETH.begin()`. DHCP. Hostname `uzumaru-show-XXXX` (last two MAC bytes, hex).
- Art-Net: `ArtnetETHReceiver`, universe 0, start address 1, short name "Uzumaru Show". Packets handled in a TaskScheduler task.
- Before the first Art-Net packet: home-lamp behaviour. After it: DMX owns the controls; if Art-Net stops, hold the last look.
- 0 means default on every channel (spec table "Profile 1 channel map" is the source of truth for values).
- Gobo and macro numbering stable: append only; values past the end clamp to the last entry.
- Per-LED code: 8-bit FastLED math, no `double`/`float`.
- Style: Allman braces, 2-space indent in `main.cpp`, 4 elsewhere; short "why" comments. Hardware-only behaviour is reported as "untested on hardware".

## Review Focus

1. **Short Art-Net packets** (desk sends fewer than 10 channels past the start address): missing channels keep their last value (initially 0 = default), never read past `size`. Test: `selftest_shortPacket` in Task 4.
2. **The same DMX values arriving 44 times a second**: must not restart the crossfade, reset the autoplay timer, re-pick the palette or reset pattern state. Test: `selftest_idempotentApply` in Task 4 (apply twice, the second apply changes nothing).
3. **Gobo chosen that is already on screen or already fading in**: no new crossfade, no state reset. Covered by `selectPattern` rules in Task 1.
4. **Desk with every channel at 0 except the dimmer**: home-lamp look (default speed, autoplay, auto palette, normal colours, 4 s crossfade). Test: `selftest_allZeroIsDefault` in Task 3.
5. **Colour override at amount 0 / desaturate 0**: frame bit-for-bit unchanged. Test: `selftest_overrideIdentity` in Task 2.

---

## File structure

| File | Responsibility |
|------|----------------|
| `src/controls.h` (new) | Declarations of the control layer and `ColorOverride` |
| `src/main.cpp` | Implements the control layer; calls the override pass; encoder/Art-Net setup by build flag |
| `src/encoder.cpp` | Uses the control layer instead of globals/tasks |
| `src/color_override.h/.cpp` (new) | `applyColorOverride()` pure pass |
| `src/show_profile.h/.cpp` (new) | Gobo/macro name lists, their resolution to indices, `decodeProfile1()` |
| `src/network.h/.cpp` (new, `UZUMARU_ARTNET` only) | W5500 bring-up via `ETH.h`, event logging |
| `src/artnet.h/.cpp` (new, `UZUMARU_ARTNET` only) | Receiver, DMX buffer, applying profile 1 via the control layer |
| `src/boards/atom_s3_show.h` (new) | Pins, power budget, universe, start address |
| `src/config.h`, `platformio.ini`, `.github/workflows/build.yml` | New board/env, CI |
| `tools/preview/host_main.cpp`, `host_globals.inc` | `--selftest` and `--dmx-chart` modes |
| `tools/artnet_send.py` (new) | Laptop test sender for the owner |
| `docs/show/DMX_CHART.md` (new, generated) | Channel chart for the friend |

---

### Task 1: Control layer

**Files:**
- Create: `src/controls.h`
- Modify: `src/main.cpp` (`changePattern`, crossfade task, setup), `src/encoder.cpp:63-185`, `src/globals.h:50-52`, `tools/preview/host_globals.inc`

**Interfaces:**
- Produces (declared in `controls.h`, defined in `main.cpp`; host stubs in `host_globals.inc`):
  - `void controlSetBrightness(uint8_t level, bool immediate)`: sets `g_targetBrightness`; `immediate` also sets `g_currentBrightness` and `FastLED.setBrightness` (Art-Net), else enables `_taskChangeToBrightness` (encoder).
  - `void controlSetSpeed(float speed)`: clamps to `MIN/MAX_ANIMATION_SPEED`.
  - `void controlStepPattern(int8_t direction)`: today's `changePattern()` (renamed; keep the old name as an inline wrapper only if something else calls it).
  - `void controlSelectPattern(uint8_t index)`: crossfade to `gPatterns[index]`. No-op when `index` is the active pattern and no crossfade runs, or when it is already the incoming pattern of a running crossfade. If a crossfade runs towards another pattern, replace the incoming pattern (set its init flag).
  - `void controlSetAutoplay(bool on)`: `enableIfNot()` / `disable()` on `_taskChangePattern` (never restarts a running timer).
  - `bool controlAutoplay()`.
  - `void controlSelectPalette(int16_t index)`: `-1` = automatic cycling (`_taskChangePalette.enableIfNot()`); else disable cycling and set `gCurrentPaletteNumber`/`gTargetPalette` (blends via the existing task). No-op if already that palette.
  - `void controlSetCrossfadeMs(uint16_t ms)`: `0` = hard cut (next crossfade swaps buffers immediately); else task interval `max(1, ms / CROSSFADE_STEPS)` ms.
  - `struct ColorOverride { CRGB colour; uint8_t amount; uint8_t desaturate; };` and `void controlSetColorOverride(const ColorOverride &o)`; global `extern ColorOverride g_colorOverride` (default all zero).
- Encoder keeps its exact behaviour (steps, guards, LED colours); only the writes go through the layer.

- [ ] **Step 1: Record the reference renders**

Run: `tools/preview/build.sh && for p in $(.pio/preview/preview --list | grep -v '#'); do .pio/preview/preview $p 6 7 12 1 > /tmp/ref_$p.bin; done`
Expected: one `.bin` per pattern (42).

- [ ] **Step 2: Add `controls.h`, implement it in `main.cpp`, switch `encoder.cpp` over**

Hard cut: in `controlStepPattern`/`controlSelectPattern`, when the crossfade time is 0, set `_bufferBlendAmount` to the target end value and call `bufferBlendDone()` directly instead of enabling the task.

- [ ] **Step 3: Build both home envs**

Run: `pio run -e m5stack_atomlite_s3 -e m5stack_atomlite`
Expected: both SUCCESS.

- [ ] **Step 4: Renders unchanged**

Run: rebuild the preview, render the same 42 files to `/tmp/new_$p.bin`, `cmp` each pair.
Expected: no differences.

- [ ] **Step 5: Commit** ("Add a control layer shared by the encoder and future inputs"; list in the message that encoder behaviour is meant to be unchanged and is untested on hardware.)

---

### Task 2: Colour override pass + desktop self-test harness

**Files:**
- Create: `src/color_override.h`, `src/color_override.cpp`
- Modify: `src/main.cpp` (`runPattern`: after `blend(...)`, before `FastLED.show()`), `tools/preview/host_main.cpp` (add `--selftest`)

**Interfaces:**
- Consumes: `ColorOverride` from Task 1.
- Produces: `void applyColorOverride(CRGB *leds, uint16_t count, const ColorOverride &o)` (returns immediately when `amount == 0 && desaturate == 0`). `preview --selftest` runs every `selftest_*` function, prints `PASS name`/`FAIL name: detail`, exits non-zero on any failure. Later tasks add tests to the same list in `host_main.cpp`.

Per LED (spec "Colour override"): `v = max(r,g,b)`; `tinted = o.colour` scaled by `v` (`nscale8_video`-style, `scale8`); `out = blend(orig, tinted, amount)`; `out = blend(out, CRGB(v', v', v'), desaturate)` where `v' = max` of `out`.

- [ ] **Step 1: Write the failing tests** in `host_main.cpp`:

```cpp
// selftest_overrideIdentity: random frame, {CRGB(255,0,0), 0, 0} -> memcmp equal
// selftest_overrideFull: pixel (0,128,0), {CRGB(255,0,0), 255, 0} -> (128,0,0)
// selftest_overrideKeepsBlack: pixel (0,0,0), any override -> (0,0,0)
// selftest_desaturateFull: pixel (200,0,100), {any, 0, 255} -> (200,200,200)
// selftest_overrideHalf: pixel (0,0,200), {CRGB(200,0,0), 128, 0} -> r and b each within 2 of 100
```

- [ ] **Step 2: Run** `tools/preview/build.sh && .pio/preview/preview --selftest`. Expected: link error / FAIL (no `applyColorOverride`).
- [ ] **Step 3: Implement `applyColorOverride` and call it in `runPattern()` with `g_colorOverride`.**
- [ ] **Step 4: Run** `--selftest` (all PASS), the 42-pattern `cmp` from Task 1 (unchanged), and `pio run -e m5stack_atomlite_s3 -e m5stack_atomlite`.
- [ ] **Step 5: Look at it**: add a hidden env override for the preview (`PREVIEW_OVERRIDE=r,g,b,amount,desat` read in `host_main.cpp`, applied to `buffer1` after render) and render `python3 tools/preview/make_preview.py png` stills of Uzumaki and Octopus at `255,0,0,255,0`, `255,0,0,128,0`, `0,0,0,0,200`. View them: the shape stays, the colour follows.
- [ ] **Step 6: Commit.**

---

### Task 3: Profile 1 decoding, stable lists, DMX chart

**Files:**
- Create: `src/show_profile.h`, `src/show_profile.cpp`, `docs/show/DMX_CHART.md` (generated)
- Modify: `tools/preview/host_main.cpp` (tests, `--dmx-chart`)

**Interfaces:**
- Consumes: `gPatterns`, `paletteNames`, `ColorOverride`.
- Produces:
  - `extern const char *const gGoboNames[]; extern const uint8_t gGoboCount;` (the 42 current playlist names, in playlist order)
  - `extern const char *const gMacroNames[]; extern const uint8_t gMacroCount;` (all 64 palette names: bright first, dark-stretch last)
  - `int16_t goboPatternIndex(uint8_t gobo)` / `int16_t macroPaletteIndex(uint8_t macro)`: index into `gPatterns`/`gGradientPalettes`, `-1` if the name no longer exists.
  - `struct Profile1 { uint8_t brightness; int16_t gobo; float speed; int16_t macro; ColorOverride colour; uint16_t crossfadeMs; };` (`gobo`/`macro` `-1` = autoplay/auto)
  - `#define PROFILE1_CHANNELS 10`
  - `Profile1 decodeProfile1(const uint8_t ch[PROFILE1_CHANNELS])`

Decoding (spec table): brightness `= ch1 * MAX_BRIGHTNESS / 255` (rounded); gobo `ch2 == 0 ? -1 : min((ch2-1)/3, gGoboCount-1)`; speed `ch3 == 0` → `DEFAULT_ANIMATION_SPEED`, `127..129` → 0, `130..255` → linear `>0 .. MAX_ANIMATION_SPEED` (255 = max), `1..126` → linear `MIN_ANIMATION_SPEED` (1) `.. <0`; macro as gobo with `gMacroCount`; colour `ch5..7`, amount `ch8`, desaturate `ch9`; crossfade `ch10 == 0` → `CROSSFADE_TIME`, `1` → 0, `2..255` → linear up to 10000 ms.

Macro order: compute once with a throwaway host snippet the fraction of each palette's 256 entries whose max channel < 40; order ascending (ties: current `paletteNames` order), freeze the result as the literal list. The DMX chart lists the order, so it is visible.

- [ ] **Step 1: Write the failing tests**:

```cpp
// selftest_allZeroIsDefault: all 0 -> brightness 0, gobo -1, speed DEFAULT_ANIMATION_SPEED, macro -1,
//   amount 0, desaturate 0, crossfadeMs CROSSFADE_TIME
// selftest_dimmer: ch1 255 -> MAX_BRIGHTNESS; ch1 128 -> MAX_BRIGHTNESS*128/255 (+-1)
// selftest_goboRanges: ch2 1,3 -> 0; 4 -> 1; 255 -> gGoboCount-1
// selftest_speed: 128 -> 0; 255 -> MAX_ANIMATION_SPEED; 1 -> MIN_ANIMATION_SPEED; 200 > 0; 60 < 0
// selftest_crossfade: 1 -> 0; 255 -> 10000
// selftest_listsResolve: every goboPatternIndex(i) and macroPaletteIndex(i) >= 0; no duplicates
```

- [ ] **Step 2: Run** `--selftest`. Expected: FAIL / link error.
- [ ] **Step 3: Implement `show_profile.cpp`; add `preview --dmx-chart` printing Markdown (channel table from the spec + gobo and macro value ranges with names).**
- [ ] **Step 4: Run** `--selftest` (all PASS); `.pio/preview/preview --dmx-chart > docs/show/DMX_CHART.md`; read the chart.
- [ ] **Step 5: Commit.**

---

### Task 4: Show build, Ethernet, Art-Net

**Files:**
- Create: `src/boards/atom_s3_show.h`, `src/network.h/.cpp`, `src/artnet.h/.cpp`, `tools/artnet_send.py`
- Modify: `src/config.h:9-15`, `platformio.ini`, `src/main.cpp` (setup/tasks by flag), `.github/workflows/build.yml`, `tools/preview/host_main.cpp` (tests)

**Interfaces:**
- Consumes: Tasks 1-3.
- Produces:
  - `atom_s3_show.h`: `BOARD_NAME "M5Stack Atom S3 Lite (Show)"`, `DATA_PIN 8`, `MAX_POWER_MILLIAMPS 2000`, `ETH_SPI_SCK 5`, `ETH_SPI_MOSI 6`, `ETH_SPI_MISO 7`, `ETH_PHY_CS 38`, `ETH_PHY_IRQ 39`, `ETH_PHY_RST -1` (comment: placeholders until the owner picks), `ARTNET_UNIVERSE 0`, `DMX_START_ADDRESS 1`, `HAS_ENCODER 0`. Add `#define HAS_ENCODER 1` to `atom.h` and `atom_s3.h`.
  - `void networkSetup()`, `bool networkConnected()` (`network.cpp`, whole file in `#ifdef UZUMARU_ARTNET`).
  - `void artnetSetup()` (`artnet.begin()`, `setArtPollReplyConfigShortName("Uzumaru Show")`, `subscribeArtDmxUniverse(ARTNET_UNIVERSE, ...)` with the `(const uint8_t *data, uint16_t size, const ArtDmxMetadata &, const ArtNetRemoteInfo &)` callback), `void artnetPoll()` (task callback every 2 ms, calls `artnet.parse()`).
  - Pure helper in `show_profile.cpp` (host-testable): `bool artnetMergeDmx(uint8_t dst[PROFILE1_CHANNELS], const uint8_t *data, uint16_t size, uint16_t startAddress)`: copies the channels present in the packet, leaves the rest; returns true if anything changed.
  - `void applyProfile1(const Profile1 &p)` in `artnet.cpp`: calls the control layer (`controlSetBrightness(p.brightness, true)`, `controlSetAutoplay(p.gobo < 0)`, `controlSelectPattern(goboPatternIndex(p.gobo))` when `>= 0`, `controlSetSpeed`, `controlSelectPalette`, `controlSetColorOverride`, `controlSetCrossfadeMs`). Called only when `artnetMergeDmx` returns true (first packet always applies).

`platformio.ini` env `m5stack_atoms3_show`: `board = m5stack-atoms3`, `lib_deps = fastled/FastLED@3.9.15, arkhipenko/TaskScheduler, hideakitai/ArtNet`, `build_src_filter = +<*> -<encoder.cpp>`, flags `-D UZUMARU_BOARD_ATOM_S3_SHOW -D UZUMARU_ARTNET -D ARDUINO_USB_CDC_ON_BOOT=1`. Same FastLED pin comment as the S3 env.

`network.cpp` follows the guide's full example: `SPIClass ethSPI(HSPI)`, `ethSPI.begin(SCK, MISO, MOSI, CS)`, `Network.onEvent(...)` logging START (set hostname) / CONNECTED / GOT_IP (print IP) / DISCONNECTED / STOP with `timeToString()`, then `ETH.begin(ETH_PHY_W5500, 0, CS, IRQ, RST, ethSPI)`. No mDNS, no web server.

- [ ] **Step 1: Write the failing tests**:

```cpp
// selftest_shortPacket: dst all 0; data {255,7} size 2 start 1 -> dst[0]=255, dst[1]=7, rest 0, returns true
// selftest_startAddress: start 5, data[4..13]=1..10 (size 512) -> dst = 1..10
// selftest_packetBeforeStart: start 500, size 400 -> dst unchanged, returns false
// selftest_idempotentApply: same packet twice -> second call returns false
```

- [ ] **Step 2: Run** `--selftest`: FAIL. **Step 3:** implement `artnetMergeDmx`; `--selftest` PASS.
- [ ] **Step 4: Board header, config, env, `network.cpp`, `artnet.cpp`, `main.cpp` wiring** (`#if HAS_ENCODER` around the encoder include, tasks and setup lines; `#ifdef UZUMARU_ARTNET` for `networkSetup()`, `artnetSetup()` and the Art-Net task). Log the first Art-Net packet once ("Art-Net from <ip>: DMX in control").
- [ ] **Step 5: Build all**: `pio run -e m5stack_atomlite_s3 -e m5stack_atomlite -e m5stack_atoms3_show` and `PLATFORMIO_BUILD_FLAGS=-DUZUMARU_BEATSENSE pio run -e m5stack_atomlite_s3`. Expected: all SUCCESS; record the show env's flash use. Then the Task 1 `cmp` check again.
- [ ] **Step 6: `tools/artnet_send.py`** (stdlib only): `artnet_send.py <ip|broadcast> [--universe 0] [--start 1] ch1 ch2 ...` sends one ArtDMX packet (`Art-Net\0`, OpCode 0x5000 little-endian, ProtVer 14, sequence 0, physical 0, universe little-endian, length big-endian even ≥2); `--repeat HZ` keeps sending. Check the packet bytes with a local UDP listener (`python3 -c` socket on 6454) and compare with the Art-Net 4 ArtDmx layout.
- [ ] **Step 7: CI**: add `m5stack_atoms3_show` to the firmware build line and `.pio/preview/preview --selftest` after the preview build.
- [ ] **Step 8: Commit** (message lists: untested on hardware: Ethernet link/DHCP, Art-Net reception, LED output, 2000 mA budget; what the owner should try first: boot log shows GOT_IP, then `artnet_send.py <ip> 255` lights the lamp).

---

### Task 5: Docs and handover

**Files:** `README.md`, `AGENTS.md` (build commands, Show env, `--selftest`), `docs/ARCHITECTURE_REVIEW.md` ("Status and open items"), `docs/superpowers/specs/2026-12-02-show-edition-design.md` (checklist), `docs/show/README.md` (wiring table, first test at the lamp, `artnet_send.py` usage, link to `DMX_CHART.md`), `CREDITS.md` (hideakitai/ArtNet, MIT).

- [ ] **Step 1: Write the docs; update the spec checklist with exactly what was verified and how.**
- [ ] **Step 2: Final check**: all builds, `--selftest`, 42-pattern `cmp`.
- [ ] **Step 3: Commit and push to `claude/funny-brown-h8fn7t`.**
