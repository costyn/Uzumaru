# Uzumaru 渦丸

<p align="center"><img src="docs/images/uzumaru-copper-black.jpg" alt="Uzumaru, copper and black, lit" width="420"></p>

Uzumaru combines the Japanese words "uzumaki" (spiral) and "maru" (circle) into a light sculpture: 256 LEDs arranged on a
Fibonacci spiral like the seeds of a sunflower, in a 3D-printed flower, with a single colour-lit knob to control it. It runs
on an ESP32 and plays 38 animated patterns, seven of them written specifically for the spiral's geometry.

| | | | |
|---|---|---|---|
| ![Short white & brown](docs/images/uzumaru-white-brown.jpg) | ![Desktop model](docs/images/uzumaru-desktop.jpg) | ![Diffusion](docs/images/uzumaru-diffusion.jpg) | ![Profile](docs/images/uzumaru-profile.jpg) |

- **[Watch every pattern in your browser](https://costyn.github.io/uzumaru/preview/)**, rendered by this firmware's own code
  on the real LED positions.
- **[Photo gallery](https://costyn.github.io/uzumaru/)** of the black/copper, white/brown and desktop models.
- **[User manual (PDF)](extras/Manual.pdf)**.

It builds on other people's work, see [CREDITS.md](CREDITS.md): the [Splendida 256](https://github.com/wokwi/splendida) PCB
by Uri Shaked (Wokwi) and the patterns and lookup tables of
[ldirko's Splendida firmware](https://github.com/ldirko/New-Colorful-Splendida-256-firmware-).

## Hardware

- **LEDs**: a Splendida 256 PCB (256 WS2812B on a Fermat spiral).
- **Controller**: M5Stack Atom S3 Lite (ESP32-S3), powered over USB-C. The first lamps used an M5Stack Atom Lite
  (ESP32-PICO-D4), which is still supported.
- **Knob**: [DuPPa I2C Encoder V2](https://www.duppa.net/) with an RGB rotary encoder, I2C address 0x28.
- **Enclosure**: 3D printed, in black or white, as a tall flower or a compact desktop model. Earlier diffuser designs
  (paper, PLA, ldirko's shell) are in [extras](extras/README.md).
- **Music (planned)**: a [beatsense](https://github.com/costyn/beatsense) board on the same I2C bus (address 0x42).

| Board                     | Environment           | LED data | I2C SDA / SCL / INT | LED power budget |
| ------------------------- | --------------------- | -------- | ------------------- | ---------------- |
| Atom S3 Lite (default)    | `m5stack_atomlite_s3` | GPIO 8   | 5 / 6 / 7           | 1500 mA          |
| Atom Lite                 | `m5stack_atomlite`    | GPIO 22  | 33 / 23 / 19        | 800 mA           |

Board pins are in [`src/boards/`](src/boards), tuning constants in [`src/config.h`](src/config.h).

## Controls

One knob. Its LED shows the mode; when you leave it alone it mirrors the lamp's colour.

| Action                       | Result                                                        |
| ---------------------------- | ------------------------------------------------------------- |
| Click                        | Next mode: brightness (red) → speed (cyan) → playlist (yellow) |
| Turn, brightness mode        | Brighter / dimmer (finer steps when dim)                      |
| Turn, speed mode             | Faster / slower; past zero the patterns run backwards         |
| Turn, playlist mode          | Next / previous pattern                                       |
| Double click, playlist mode  | Automatic pattern changes on (white) / off (blue)             |

Patterns crossfade over about 4 seconds and change automatically every ~2 minutes; the palette changes every 19 seconds.

## Wi-Fi

The lamp joins your Wi-Fi for firmware updates, its web page (control it from a phone; status, log, settings) and, if you want, DMX control by
sACN or Art-Net (off by default; a knob turn still works, and DMX takes over again with its next change).

- **Setting it up:** after the [web installer](https://costyn.github.io/esp-web-tools/) flashes the lamp, it offers to
  connect it to Wi-Fi: pick your network and type the password.
- **Skipped that, or somewhere new?** When the lamp can't join its network for 15 seconds (or none is saved), it opens
  its own Wi-Fi network, `uzumaru-XXXX` (password `uzumaru-lamp`). Join it and open `http://192.168.4.1/`: the
  Network tab scans for networks. The lamp keeps trying its own network meanwhile and closes the access point once it
  is back on it.
- **On your network** the page is at `http://uzumaru-XXXX.local/` (the name is on the status page and in the log).
![Control states](extras/control-state.png)

## Patterns

**New for Uzumaru** ([`src/patterns/spiral.cpp`](src/patterns/spiral.cpp)). These use [`src/geometry.h`](src/geometry.h),
which gives every LED its exact position, angle, radius and seed rank on the spiral, so they can address the board's visible
spiral arms directly (21 winding clockwise, 34 counter-clockwise):

| Pattern     | What it does                                                                                  |
| ----------- | --------------------------------------------------------------------------------------------- |
| Uzumaki     | A two-armed spiral that turns and draws you towards the centre                                 |
| Parastichy  | Light runs round the 21 clockwise and the 34 counter-clockwise arms in turn                    |
| Bloom       | A sunflower grows seed by seed over the last one, wiping one palette into the next             |
| SeedRunners | Comets race outward along one family of arms and inward along the other                        |
| Ripples     | Drops on a pond, with rings at true distances (on the beat with beatsense)                     |
| Vortex      | Sparks orbit and spiral down the drain                                                         |
| Heartbeat   | A ring of light per beat (not in the playlist: kept for future music reactions)                |
| ColorWheel  | The palette round the disc, squeezed and stretched as it swirls (replaces testCylinderMapping2) |

**From Jason Coon's [Fibonacci256](https://www.evilgeniuslabs.org/fibonacci256)** ([`src/patterns/fibonacci256.cpp`](src/patterns/fibonacci256.cpp)),
made for the same board layout: Emitter, SwirlFibonacci, Pacifica and PolarNoise.

**From [WLED](https://github.com/wled/WLED)'s 2D effects** ([`src/patterns/wled.cpp`](src/patterns/wled.cpp)), rewritten for
the disc: Octopus, PolarLights, SunRadiation and DriftRose.

**From the Splendida firmware** ([`src/patterns/ldirko.cpp`](src/patterns/ldirko.cpp)): ldirko's planar and cylindrical
patterns and Mark Kriegsman's pride and colorwaves, adapted for crossfading and the speed knob. My own patterns on ldirko's
lookup maps are in [`src/patterns/mapped.cpp`](src/patterns/mapped.cpp). The playlist order is in
[`src/patterns/playlist.cpp`](src/patterns/playlist.cpp).

## Updating a lamp

Atom Lite lamps get a larger app slot from 3.8.0 on: install 3.8.0 once over USB from the web installer (the settings
are kept); network updates work as before after that.

No tools needed: the [web installer](https://costyn.github.io/esp-web-tools/) flashes the latest release over USB from
Chrome or Edge. Lamps on the network (Show edition, home lamps on Wi-Fi) update from their own web page: System,
"Check for updates" (the phone or computer needs internet, the lamp doesn't). Every release's files are on the
[Releases](https://github.com/costyn/Uzumaru/releases) page; the release job also puts each release on the web installer
(costyn.github.io, `tools/update_web_installer.sh`).

Which lamp runs what? `python3 tools/fleet.py` finds the lamps on the network (mDNS) and shows them at
http://localhost:8001/: firmware version against the latest release, network, DMX input and uptime, with a link to
each lamp's page, above a meadow with a flower for each lamp. Read-only; lamps on another subnet can be named: `python3 tools/fleet.py 10.0.0.42`.

## Building

```
pio run                                     # build for the Atom S3 Lite (default)
pio run -t upload                           # flash it
pio run -e m5stack_atomlite -t upload       # the older Atom Lite
pio device monitor                         # serial log: pattern and palette changes
pio run -e m5stack_atoms3_show -t upload    # the Show edition (PoE, Ethernet, Art-Net)
```

The **Show edition** is the stage version: PoE power, W5500 Ethernet and Art-Net control instead of the knob. See
[docs/show](docs/show/README.md) and its [DMX chart](docs/show/DMX_CHART.md).

Dependencies track the latest releases (see [`platformio.ini`](platformio.ini)), except FastLED on the Atom S3, pinned to
3.9.15 because 3.10.x sends the S3's LEDs a garbage signal. CI builds every push, and weekly to catch upstream breakage.
At boot the serial log shows the board, the reset reason and the setup stages.

## Previewing patterns without the lamp

[`tools/preview`](tools/preview/README.md) compiles the pattern code for your computer with the real FastLED and renders it
onto the true LED positions, as PNG stills or an HTML page with every pattern animated.

```
pio run                                     # once, downloads FastLED
tools/preview/build.sh
python3 tools/preview/make_preview.py html preview.html
```

The published version is at <https://costyn.github.io/uzumaru/preview/>; `tools/preview/publish.sh` refreshes it.

The firmware also runs in [Wokwi](https://wokwi.com) (Atom Lite build, without the knob); see
[tools/wokwi](tools/wokwi/README.md).

## Source layout

```
src/main.cpp            tasks, render loop, crossfade between two pattern buffers, brightness, palettes
src/config.h            tuning constants; src/boards/*.h: pins per controller board
src/encoder.cpp         the knob
src/controls.h          the control layer the knob and DMX share (implemented in main.cpp)
src/show_*.cpp, web/    networked lamps: sACN / Art-Net, settings, web page (UZUMARU_NETWORK); show_network.cpp:
                        the Show edition's W5500 Ethernet (UZUMARU_SHOW)
src/wifi_network.cpp    home lamps on Wi-Fi with the setup access point (UZUMARU_WIFI); improv.cpp: Wi-Fi setup
                        from the web installer
src/show_profile.cpp    Show edition: DMX profile 1 decoding, gobo and colour macro lists
src/color_override.cpp  colour override / desaturate pass on the final frame
src/audio.cpp           music hook: beatsense frame, or a synthetic beat
src/palettes.cpp        palette playlist (cpt-city / WLED palettes)
src/tables.h            ldirko's planar (20x20) and cylindrical (45x11) lookup tables
src/geometry.h          exact per-LED geometry (generated by tools/gen_geometry.py)
src/patterns/           the patterns, see above
tools/                  geometry generator, desktop preview renderer, Wokwi simulation
docs/                   ARCHITECTURE.md, TODO.md (open items, tech debt), HISTORY.md, show/ (Show edition), photos
extras/                 manual, diffusers, stands, PCB drawings, layout images
attic/                  old sketches, kept for reference
```

## License

The firmware is GPL-3.0 ([LICENSE](LICENSE)), as is ldirko's firmware it is based on. The Splendida PCB design is CC BY-SA 4.0
by Uri Shaked. See [CREDITS.md](CREDITS.md) for every third-party part and its license.

## Hardware roadmap

- APA102 / APA107 / HD107s / HD108 LEDs
- DuraClik connectors
- SN74AHCT125N level shifter on a breakout
- M5Stack Stamp instead of the Atom
