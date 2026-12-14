# Architecture

How the Uzumaru firmware works. What is open: [TODO.md](TODO.md). What was done and when: [HISTORY.md](HISTORY.md) and
[CHANGELOG.md](../CHANGELOG.md). User guides: [README.md](../README.md) (home lamp), [show/README.md](show/README.md)
(Show edition).

## Runtime

```
TaskScheduler loop
 ├─ runPattern (polled every 1 ms; a frame every 10 ms, FRAMES_PER_SECOND 100)
 │    audioUpdate()                      beat clock (synthetic or beatsense)
 │    orientationUpdate()                 a lamp mounted turned (System tab): turns ledX/ledY/ledAngle
 │                                        and the grid maps (orientation.cpp), not the finished frame
 │    gPatterns[n].render(visible buffer) the buffers take turns being the visible one; the other renders
 │    gPatterns[m].render(other buffer)   only during a crossfade (or holds a still frame, when a pick
 │                                        interrupted one: a quick fade from the frame as shown)
 │    blend(buffer1, buffer2 -> leds)     during a crossfade (0 = buffer1, 255 = buffer2), else a copy
 │    colour override pass                Show edition (color_override.cpp)
 │    FastLED.show()                      ~7.7 ms for 256 WS2812B; on the S3 sent by
 │                                        RMT with DMA in the background (led_output_rmt_dma.h)
 ├─ bufferCrossfade (255 steps x 15 ms)   ramps the blend, then swaps roles
 ├─ changePattern (every 123 s, or input) puts the next pattern in the hidden buffer
 ├─ changePalette / blendPalette          random palette every 19 s, blended smoothly
 ├─ changeToBrightness                    eases brightness to the target
 ├─ home lamp: readEncoder / encoder idle animation
 └─ Show edition: dmxPoll (2 ms), networkTick (1 s), webTick (1 s)
```

- **Two persistent buffers with a crossfade** make every transition smooth, and they let "feedback" patterns (those that
  `nblend` or fade the previous frame) keep their own history.
- **A scaled animation clock** (`g_timeAccumulator`, a `double`) gives one speed knob for every pattern, including
  running backwards. `animTime16()` makes the 16-bit wrap explicit.
- **Cooperative tasks** keep the inputs, the palette blend and the brightness ramp independent of the render loop.
  Everything runs on one thread, so inputs never race the renderer.
- **The control layer** (`controls.h`, implemented in `main.cpp`) is the only way inputs change the lamp: brightness,
  speed, pattern, autoplay, palette, crossfade time, colour override, pixel frames, freeze/stop. The encoder, DMX
  and the control page all go through it; the latest change wins. `controlState()` reads it back for the page.
- **Logging**: `logPrintf()` (`lamp_log.h`) to Serial, plus an optional sink (the Show edition's web log).
- **Version**: `g_firmwareVersion` (`version.h`), written by `tools/version.py` before each build: the release number
  for release builds, `git describe` otherwise. In the boot log and on the Show web page.

Boot: `setup()` blanks the LEDs first, then logs the version, board, LED pin, reset reason (BROWNOUT, PANIC,
WATCHDOG...) and each setup stage; with USB serial it waits up to 2 s for a computer.

## Boards and builds

| Env | Board | Notes |
|-----|-------|-------|
| `m5stack_atomlite_s3` | Atom S3 Lite (ESP32-S3) | current home lamps; FastLED pinned to 3.9.15 (see AGENTS.md, Dependencies) |
| `m5stack_atomlite` | Atom Lite (ESP32-PICO-D4) | older home lamps; latest FastLED |
| `m5stack_atoms3_show` | Atom S3 Lite + W5500 | Show edition; `_ota` variant uploads over the network |
| `m5stack_atoms3_w5500probe` | Atom S3 Lite + W5500 | test firmware: W5500 over plain SPI, prints the PHY status (not built by CI) |

Pins and the LED power budget are in `src/boards/*.h`. espressif32 is pinned to 8.x (9.0's IDF 6 breaks FastLED
3.9.15 on the S3).

**Power.** The Atom S3 home lamps take power through a USB-C PD trigger module (PD 3.0, DIP switches set to 5 V),
wired to the LED breakout board with heavy enough wire, so the LEDs can have the 5 V supply's full 3 A, the most USB-C
gives at 5 V. `MAX_POWER_MILLIAMPS` is FastLED's estimate, not the real current: its LED model is generous and it
counts the colours before colour correction, so the real draw is lower (about two-thirds of the budget at full white,
measured December 2026 with an inline USB-C meter). Set the budget from measurements at the input, not from FastLED's
numbers. Signs of asking too much: white turning yellow or pink (the 5 V sags and blue, then green, drop out first),
flicker or random colours (the LEDs' supply too low for their data), resets with the reset reason BROWNOUT in the boot
log (the Atom's 3.3 V regulator dropping out), or the charger cutting out (a power-on reset, or the lamp going dark
for a moment).

## Show edition

PoE, Ethernet, DMX over the network, no knob. Files: `src/show_*.cpp`, `web/`.

```
W5500 (SPI) ── ETH.h / lwIP ──┬─ show_sacn.cpp   UDP 5568, joins 239.255.hi.lo per universe ─┐
                              ├─ show_artnet.cpp hideakitai/ArtNet (ArtnetETH.h)             ├─ show_dmx.cpp ─ controls.h
                              │                                                               │   profile 1 or pixels
                              ├─ show_web.cpp    web page, JSON API, log websocket, firmware update
                              └─ (Wi-Fi AP)      setup access point after 10 s without Ethernet
```

- **Network** (`show_network.cpp`): the core's `ETH.h` with `ETH_PHY_W5500`, so lwIP does the TCP/IP (never
  `Ethernet.h`: it uses the W5500's own stack and fails silently on the ESP32). The INT pin is needed (DHCP replies
  get lost without it). DHCP or a static address, and a link-local 169.254.x.y address when
  DHCP doesn't answer for 15 s (by hand: lwIP's AutoIP is compiled out of the core); hostname `uzumaru-show-XXXX` (last MAC bytes) unless set. The link
  auto-negotiates and falls back to fixed 100 Mbit half duplex after 5 s without a link (a FRITZ!Box 7590 port never
  finished auto-negotiation with the module). The Wi-Fi radio is off except for the setup access point, which starts
  after 10 s without Ethernet and stops when it returns.
- **DMX** (`show_dmx.cpp`): protocol-independent. Profile 1 (10 channels, `show_profile.cpp`, chart in
  `docs/show/DMX_CHART.md`) applies only the channels that changed, so an unchanged crossfade time doesn't restart a
  fade. Pixel mode (`show_pixels.cpp`): a master dimmer and 256 pixels numbered from the centre outward, over two
  universes; a frame shows when both arrive, on a sync packet, or after 30 ms. Before the first packet the lamp runs
  its playlist; after it, DMX owns the controls; when DMX stops the lamp holds its last look (desk convention).
- **sACN** (`show_sacn.cpp`, parser and source choice in `show_e131.cpp`): highest priority wins, at equal priority
  the current source keeps the universe; sources time out after 2.5 s or on stream termination; preview data is
  ignored. The W5500 can't filter multicast groups itself (the IDF driver opens it to all IPv4 multicast once a
  group is joined): without an IGMP-snooping switch the lamp receives every multicast universe and lwIP drops the
  ones it didn't join.
- **Settings** (`show_settings.cpp`, NVS namespaces `show` and `net`): DMX protocol, mode, universe, start address;
  hostname, DHCP/static, access point. The checks are pure functions with self-tests. Lamps whose DMX settings were
  saved before sACN existed keep Art-Net.
- **Web** (`show_web.cpp`, `web/`): index.html, style.css, app.js, control.js and thumbs.json, gzipped into the firmware by
  `tools/web_files.py` (a pre-script writing `src/web_files.cpp`, not committed) and served as gzip.
  JSON API: `GET /api/status`, `GET /api/settings`, `POST /api/settings/dmx`, `POST /api/settings/network`,
  `POST /api/restart`, `POST /api/factory-reset`, `POST /api/firmware`; websocket `/debug` (the log, last 60 lines
  kept). The Control tab (`control.js`, `web_control.cpp`) talks over the websocket `/ws`: changes go in as
  JSON (`{"bri": 120}`), and the lamp sends `{"type": "state", ...}` to every open page whenever anything changes
  (the page, another page, the knob, DMX, the playlist; checked every 100 ms) and every 5 s: polling once a second
  piled up requests on a busy lamp. `GET/POST /api/state` do the same for scripts (fields at `fillState()`);
  `GET /api/patterns` and `GET /api/palettes` (names and colour stops) are read once. `/api/status` is polled only
  while a tab that shows it is open. Changes arrive on the web
  server's task and are carried out on the main loop (`webControlApply()`, every 20 ms). "Off" is brightness 0; the
  page remembers the level to go back to. While a desk sends DMX, `/api/state` says which values are still the
  desk's. The tab (`web/control.js`, from the design's `prototype.html`) shows each pattern as a real
  render: a frame per pattern from `web/thumbs.json` (built in; `make_preview.py thumbs`), and, when the browser
  is online, the public preview's clips (`costyn.github.io/uzumaru/preview/clips/<pattern>.dat`, from
  `tools/preview/publish.sh`; keep their format), in the Sunset palette, with brightness and the colour override
  applied as the firmware does. Offline the frame stands still.
  No password anywhere (the owner's choice). `tools/web_dev.py` serves the page locally with a mock lamp or a
  real lamp's API (`--site <costyn.github.io checkout>`: the update check reads a local `firmware.json`).
- **Firmware update** (System tab): the page reads `firmware.json` from costyn.github.io (written by
  `update_web_installer.sh`; GitHub Pages allows the cross-site request), downloads this lamp's app image into the
  browser and uploads it to `POST /api/firmware`, so the lamp needs no internet or HTTPS. A file can be uploaded there
  too. The lamp streams the image into the other app partition and refuses one built for another edition: every
  image carries `UZUMARU-EDITION:<edition>;` (`firmware_edition.h`, `FIRMWARE_EDITION` in the board header), which
  matters because home and Show images are both ESP32-S3 and pass the bootloader's chip check. Images from 3.4.0
  and before carry no mark and are not checked. Replaced ElegantOTA (December 2026), which showed no edition.
- **Fixture files**, generated from the firmware's lists by `preview` and checked by CI: `DMX_CHART.md`, the QLC+
  `.qxf` and the GDTF (validates against gdtf.xsd).

## Home lamps on Wi-Fi

The Atom S3 home build (`UZUMARU_WIFI`) shares the Show edition's DMX input, settings, web page and firmware updates
(`UZUMARU_NETWORK`); `wifi_network.cpp` replaces the Ethernet layer behind the same `show_network.h`.

- **Joining:** the saved network (DHCP or a static address), with modem sleep off (it drops sACN multicast). Not joined
  after 15 s, or none saved: the setup access point (`uzumaru-XXXX`, AP+STA), and the saved network is tried every
  20 s, except while someone is on the access point (each attempt scans other channels and drops them). Joined and
  nobody on the access point: it closes.
- **Setup:** the web installer's Improv step (`improv.cpp`, over the USB serial port: device info, a network scan,
  the network to join; saved only once joined, else the old one comes back), or the page's Network tab (scan, pick,
  password).
- **DMX** is off by default. With it on, the knob still works: profile 1 applies only channels that changed, so DMX
  takes over again with its next change.
- The Atom Lite (classic ESP32) has no RMT DMA: `led_output_rmt.h` gives its RMT channel all 8 memory blocks, so a
  refill may wait ~320 µs behind Wi-Fi interrupts instead of ~80 µs with FastLED's driver. Its firmware fills about
  92% of the 1.25 MB app slot: a bigger slot (`min_spiffs`) would need a full USB install from the web installer.

## Music reactivity (beatsense)

`src/audio.h` is shaped like a beatsense frame (tempo, beat phase, beat-in-bar, levels, onsets, energy, groove).
Without a board it is a synthetic beat set by the speed knob. `-D UZUMARU_BEATSENSE` makes `audioUpdate()` read and
CRC-check a frame each render frame from I2C 0x42 on the encoder's bus (pull-ups on the beatsense board), falling back
to the synthetic beat. Heartbeat follows `beatPhase`/`beatInBar` and the bass level; Ripples drops on each beat when
live. The beat phase is state, so a pattern can draw "where in the beat we are" without missing beats.

## Testing without the lamp

- `tools/preview` compiles the real pattern sources against the real FastLED (stub platform) with a simulated clock:
  stills, animated pages, `--selftest` (colour override, DMX decoding, sACN, settings checks), fixture file
  generation. `tools/preview/brightness.py` measures average LED output. The renderer links only on Linux (see
  TODO.md, technical debt).
- CI (`.github/workflows/build.yml`) builds the three lamp envs, checks the generated files, fails on
  GPS data in photos, renders every pattern, and on `main` releases from the same job.
- Wokwi (`wokwi.toml`, `diagram.json`, `tools/wokwi/`) simulates the Atom Lite build; no encoder part.
- None of these can see LED signal timing: the S3 FastLED problem only showed on the lamp.
