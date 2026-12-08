# Uzumaru Show edition: design and status

Status: **approved 2 December 2026; profile 1 implemented, untested on hardware.**
This file is also the tracking list: the checklist at the bottom is kept current as work lands.

## Why

A friend/customer (DJ/VJ) wants Uzumaru as a stage fixture. In a venue nobody reaches for a knob on the lamp: it has to
be driven from the lighting desk or VJ software over the network, powered by one cable. So the Show edition swaps the
USB-C power and the DuPPa encoder for PoE and Ethernet, and is controlled with Art-Net (DMX over the network).

## Goals

- Same lamp (Splendida 256 LED board, same patterns), new form factor: PoE in, W5500 Ethernet, no encoder.
- Controlled over Art-Net with a small, fixed DMX channel set ("profile 1", below).
- Without Art-Net it behaves like the home lamp: playlist, palette cycling, default brightness and speed.
- One repository, one shared runtime and pattern set; the Show edition is another build environment.

## Non-goals (for now)

- Pixel mode ("profile 2": 256 RGB pixels over 2 universes): stretch goal, after profile 1 works at the lamp.
- Combined mode (profile 1 + pixels + a "pixel mix" channel) and switching profiles: decided when pixel mode is done.
- Static IP and setting universe/address remotely: the friend has a dashboard for assigning addresses; integrated later.
  For now DHCP only, universe and start address fixed in the firmware.
- Art-Net on the Flower (home) edition over WiFi: later. The structure below keeps it a small step.
- Web UI, OTA updates, RDM.

## Anti-goals

- A fixture that does something on stage nobody asked for: once a desk has sent Art-Net, the lamp follows the desk and
  never falls back to its own playlist mid-show.
- Breaking the home lamp: the two existing environments must keep building and behave exactly as before.

## Hardware

- **Controller:** M5Stack Atom S3 Lite (ESP32-S3), on the owner's existing breakout board. LED data stays on **G8** so
  the breakout fits the connector.
- **Ethernet:** blue W5500 module with its own 5 V -> 3.3 V regulator. 10-pin header: 5V, 3.3V, GND, MISO, RST, MOSI,
  INT, SCS, NC, SCLK.

  | Module | Connect to |
  |--------|-----------|
  | 5V | PoE splitter 5 V (the module's regulator makes its 3.3 V; the Atom's regulator does not supply it) |
  | 3.3V | nothing (it is the regulator's output; never tie it to the Atom's 3.3 V) |
  | GND | common ground |
  | SCLK, MOSI, MISO, SCS, INT | 5 free GPIOs: choose from G5, G6, G7, G38, G39, Grove G1/G2 (S3 routes SPI to any) |
  | RST | a 6th GPIO if one is free, else unconnected (`-1` in firmware) |
  | NC | nothing |

  Signals are 3.3 V: no level shifting. **The pin choice is the owner's todo.** Until then the firmware uses
  placeholder pins in the board header (G5 SCLK, G6 MOSI, G7 MISO, G38 CS, G39 INT, RST -1), clearly marked.
- **Power:** PoE splitter, 5 V 2.4 A. Atom + W5500 take about 0.3 A, so the LED budget is **2000 mA** (home lamp 1500 mA),
  for brighter output in larger spaces. Raise only after measuring.

## Network stack (follow the hirnschall.net W5500 guide)

- The ESP32 Arduino core's own `ETH.h` with `ETH_PHY_W5500` on a dedicated `SPIClass`, so lwIP does all TCP/IP and
  the W5500's internal stack is unused. **Never** `Ethernet.h` (or anything built on it, e.g. hideakitai's
  `ArtnetEther.h`): it uses the W5500's own stack and fails silently on the ESP32.
- INT pin connected (DHCP replies get lost without it).
- `WiFi.mode(WIFI_OFF)` and `btStop()` first in `setup()`.
- Network events (`ARDUINO_EVENT_ETH_*`) logged to Serial: started, link up, got IP (print the IP), link down.
- DHCP. Hostname `uzumaru-show` (+ last MAC bytes so two lamps differ).
- Needs Arduino-ESP32 3.x: fine on the pinned espressif32 8.x.

## Art-Net

- Library: **hideakitai/ArtNet**, its `ArtnetETH.h` (`ArtnetETHReceiver`) variant: the one that runs on the core's
  `ETH`/lwIP. The owner already uses this library in Lumifera. It answers ArtPoll, so the lamp shows up in desks and
  VJ software. Short name "Uzumaru Show".
- Universe 0 (Art-Net net 0, subnet 0, universe 0), start address 1: constants in the board header until the dashboard.
- Packets are read in a TaskScheduler task, not in an interrupt or another core, so all control changes happen on the
  same thread as rendering.
- **Before the first Art-Net packet** for our universe: normal home-lamp behaviour.
  **After it:** the DMX values own the controls. If Art-Net stops, the lamp **holds the last look** (desk convention;
  my call, see "Calls made"). A reboot returns to home-lamp behaviour until Art-Net arrives again.

## Profile 1 channel map ("gobo" mode)

Ten channels from the start address. "Gobo" = one of the built-in patterns.

| Ch | Function | Values |
|----|----------|--------|
| 1 | Dimmer | 0 = black ... 255 = full (`MAX_BRIGHTNESS`, power-limited to 2000 mA). Applied directly, no easing: desks do their own fades |
| 2 | Gobo (pattern) | 0 = autoplay (the playlist, 123 s per pattern); then 3 values per gobo: 1-3 = gobo 1, 4-6 = gobo 2, ... (room for 85) |
| 3 | Speed | 0 = default speed (0.08, as the home lamp); 1-126 reverse (1 = fastest, `MIN_ANIMATION_SPEED`); 127-129 = stopped; 130-255 forward (255 = fastest, `MAX_ANIMATION_SPEED`) |
| 4 | Colour macro (palette) | 0 = automatic palette cycling (19 s); then 3 values per palette, as ch 2 |
| 5 | Override colour red | 0-255 |
| 6 | Override colour green | 0-255 |
| 7 | Override colour blue | 0-255 |
| 8 | Override amount | 0 = the gobo's own colours ... 255 = fully the override colour |
| 9 | Desaturate | 0 = normal colours ... 255 = white |
| 10 | Crossfade time | 0 = default (4 s, as the home lamp); 1 = hard cut; 2-255 = up to 10 s between gobos |

- **0 means default on every channel** (lighting-fixture convention): a desk with every channel at 0 except the
  dimmer gets the home-lamp look, not a white, reversed or hard-cutting one. (Changed during planning, 2 December:
  the first map had speed 128 = stop and saturation 255 = normal, so an all-zero desk ran full reverse and white.)
- **Stable numbering:** gobo and macro numbers must not shift when patterns or palettes are added, or saved desk
  scenes break. The Show edition keeps its own ordered gobo list and macro list; new entries are appended, never
  inserted. Values past the end of a list clamp to the last entry.
- **Macro list:** the bright palettes first; palettes with dark stretches (Vintage, Semi Blue, Yelblu Hot...) last,
  because they make some gobos mostly dark.
- A **DMX chart** for the friend (channel table + gobo and macro names per value range) is generated from those lists,
  so it can't drift from the firmware.

## Colour override and saturation (approach A)

Applied once per frame to the mixed frame (`leds[]`, after the crossfade blend, before `FastLED.show()`), so it works
for every pattern, including those that don't use palettes (fire, rainbows), and through crossfades.

Per LED, with `v = max(r, g, b)` (the pattern's brightness at that LED):
1. tinted = override colour scaled by `v` (the gobo becomes a shape lit in the desk's colour);
2. out = blend(original, tinted, amount);
3. out = blend(out, grey of level `v`, desaturate).

At amount 0 and desaturate 0 the frame is untouched, bit for bit (skip the pass entirely). 8-bit FastLED math
(`scale8`, `blend`), no floats. Lives in its own small file as a pure function so the desktop renderer can test it.

## Code structure

- New PlatformIO env **`m5stack_atoms3_show`**: Atom S3, FastLED 3.9.15 (same pin as the S3), TaskScheduler,
  hideakitai/ArtNet; **no** DuPPa library. Flags `UZUMARU_BOARD_ATOM_S3_SHOW` and `UZUMARU_ARTNET`.
- New board header `src/boards/atom_s3_show.h`: `DATA_PIN 8`, the W5500 pins, `MAX_POWER_MILLIAMPS 2000`, universe and
  start address. Selected in `config.h` like the others.
- **Shared controls:** a small control layer (functions such as set brightness, select pattern n / autoplay, set speed,
  select palette n / auto, set crossfade time) that both the encoder and Art-Net call, instead of each poking
  `main.cpp`'s globals and tasks. Needed new ability: jump to pattern *n* (today only next/previous exists).
  The encoder builds keep their current behaviour.
- Encoder code and tasks are compiled only when the board has an encoder; Art-Net and Ethernet only with
  `UZUMARU_ARTNET`. Network setup in its own file (`show_network.cpp`), Art-Net in `show_artnet.cpp`, so WiFi for the Flower can
  later reuse `show_artnet.cpp`.
- CI: build the new env too.

## Verification

Only the owner can see the lamp; status words below mean exactly what ran.

- Compiles: all three envs (and the beatsense variant), flash usage recorded.
- Home lamp unchanged: render every pattern with the desktop renderer before and after the control-layer refactor and
  compare bytes (must be identical).
- Colour override: render gobos with several override/saturation settings on the desktop and look at the stills; check
  amount 0 / desaturate 0 is identical to no override.
- DMX mapping: a desktop test that feeds channel values through the mapping and checks the resulting controls.
- Art-Net end to end without the lamp: not possible here (no W5500). A small script that sends Art-Net packets
  (Python) is included so the owner can test from a laptop.
- Untested on hardware until the owner confirms: Ethernet link and DHCP, Art-Net reception, LED output on the Show
  board, power at 2000 mA.

## Calls made (correct me)

- LED budget 2000 mA of the 2.4 A.
- Hold last look when Art-Net stops; home-lamp behaviour only until the first packet.
- 10 channels including speed and crossfade time (the friend's list had neither; VJs usually want speed).
- 3 DMX values per gobo/macro (room for 85 each; 38 patterns and 64 palettes today).
- Dimmer without easing.
- Placeholder W5500 pins until the owner picks.
- Hostname `uzumaru-show-XXXX`, universe 0, start address 1.

## Open items / later

- [ ] Owner: choose the W5500 pins on the breakout (then update `atom_s3_show.h`).
- [x] Pixel mode: mode, universe and start address on the web page (saved in NVS, restart to apply); master dimmer +
  256 pixels centre outward, two universes, frame on all parts / ArtSync / 30 ms. Untested on the lamp. Combined mode later.
- [ ] Static IP / addressing via the friend's dashboard; settings stored in flash.
- [ ] Art-Net on the Flower edition over WiFi.
- [ ] Fixture profile for desks (e.g. a QLC+/GDTF file) if the friend wants one.

## Checklist (status)

Legend: ☐ to do · ◐ in progress · ✔ done (with how it was checked) · 🔦 needs the owner at the lamp

- ✔ Merge `build-package-upgrades` (Atom Lite build fix) to main.
- ✔ Pin espressif32 to 8.x (9.0 breaks the S3 build). Both envs compile.
- ✔ Control layer (`controls.h`) shared by encoder and Art-Net; jump-to-pattern (a gobo picked mid-crossfade starts when
  that fade ends). Both home envs compile; 38 patterns render byte-identical before/after. Encoder: untested on hardware.
- ✔ `m5stack_atoms3_show` env + `atom_s3_show.h`; encoder compiled out (`HAS_ENCODER 0`). Compiles: 1.03 MB flash of
  3.3 MB, 53 KB RAM. W5500 pins are placeholders.
- ✔ Ethernet bring-up (`show_network.cpp`) per the guide. **Confirmed at the lamp (8 Dec):** link, DHCP, mDNS
  `uzumaru-show-XXXX.local`, link recovery after unplugging. Auto-negotiation with fallback to fixed 100 Mbit half
  duplex (a FRITZ!Box 7590 port never finished auto-negotiation with the W5500 module; a GS108 and a laptop did).
- ✔ Art-Net receiver (`show_artnet.cpp`), profile 1, only-on-change, hold-last-look. Desktop tests of decoding and packet
  merging (short packets, start address, end of universe, repeats). **Confirmed at the lamp:** Art-Net from
  `artnet_send.py` takes control and selects a gobo. 🔦 a real desk, colour override, crossfades under fader moves.
- ✔ Stable gobo (38) and macro (64, bright to dark) lists + generated `docs/show/DMX_CHART.md` (CI checks it is current).
- ✔ Colour override + desaturate pass. Desktop self-tests; stills of Uzumaki and Octopus viewed. 🔦 on the lamp.
- ✔ `tools/artnet_send.py`; its packet checked against the ArtDmx layout with a local listener.
- ✔ CI builds the new env, runs `preview --selftest`, checks the chart; docs: README, AGENTS.md, ARCHITECTURE_REVIEW,
  `docs/show/README.md`, CREDITS.
- 🔦 Owner: pick the W5500 pins, flash, follow `docs/show/README.md` "First test at the lamp"; then "merge to main".
