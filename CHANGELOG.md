## [3.9.0](https://github.com/costyn/Uzumaru/compare/v3.8.0...v3.9.0) (2026-12-15)

### Features

* lamp name in the browser tab, _uzumaru._tcp over mDNS; the meadow follows renamed lamps ([928a664](https://github.com/costyn/Uzumaru/commit/928a66407c71015d0287c76255c00673c9003f63))

### Bug Fixes

* power levels ([c4f8f59](https://github.com/costyn/Uzumaru/commit/c4f8f590cc56a0111557502ad7b4f835f1565729))
* **show:** GDTF power from the Show's own budget; Show budget 2700 mA ([00bee9a](https://github.com/costyn/Uzumaru/commit/00bee9afcb93487f239458f4cdbc0bc981d44eeb))
## Installing

- **Show edition:** upload `uzumaru-show-3.9.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.9.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.9.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.9.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.8.0](https://github.com/costyn/Uzumaru/compare/v3.7.0...v3.8.0) (2026-12-13)

### Features

* Atom Lite gets two 1.875 MB app slots (install 3.8.0 over USB once) ([66775f3](https://github.com/costyn/Uzumaru/commit/66775f3783bd492180408e2ab682c650bd9cb7df))
* Wavepool, slow waves from a point that moves; hypnoticWaves at full brightness ([2d67608](https://github.com/costyn/Uzumaru/commit/2d6760839c716a649c1a9a46b0d253ee29c428cd))

### Bug Fixes

* browsing patterns quickly no longer jumps or stalls ([afe9963](https://github.com/costyn/Uzumaru/commit/afe99634c8042f464c2bda10f4733e1a5b89abb2))
* FireComets keeps its purple glow on every lamp, at a fixed speed ([cbf4d13](https://github.com/costyn/Uzumaru/commit/cbf4d13db5a5becf455e0e2ae01bada970513416))

### Performance

* render only the visible pattern outside a crossfade ([64c915f](https://github.com/costyn/Uzumaru/commit/64c915f750057232b44c72c13155761121ac400d))
* steady 100 frames per second ([f7993c4](https://github.com/costyn/Uzumaru/commit/f7993c45412fa4ec153c36af983e465a2e5899eb))
## Installing

- **Show edition:** upload `uzumaru-show-3.8.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.8.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.8.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.8.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.7.0](https://github.com/costyn/Uzumaru/compare/v3.6.0...v3.7.0) (2026-12-12)

### Features

* orientation setting to turn the patterns for a lamp mounted sideways or upside down ([2155ae6](https://github.com/costyn/Uzumaru/commit/2155ae66932d71b835b5c4b364dfa4ccc26c4fc5))
* palette autoplay, DarkRipples, brighter reversible Ripples, a clearer Control tab ([bc071b7](https://github.com/costyn/Uzumaru/commit/bc071b74bd22ae7302f5d31b2cf9289ff84ccbc7))
## Installing

- **Show edition:** upload `uzumaru-show-3.7.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.7.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.7.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.7.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.6.0](https://github.com/costyn/Uzumaru/compare/v3.5.0...v3.6.0) (2026-12-11)

### Features

* Control tab, the lamp's own control page over a websocket ([af108cf](https://github.com/costyn/Uzumaru/commit/af108cf2b2a2c55d0f0e37886c17c775e3f987e0))
## Installing

- **Show edition:** upload `uzumaru-show-3.6.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.6.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.6.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.6.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.5.0](https://github.com/costyn/Uzumaru/compare/v3.4.0...v3.5.0) (2026-12-10)

### Features

* one-click firmware update from the lamp's page ([0c068ef](https://github.com/costyn/Uzumaru/commit/0c068ef5cd862d4708707faf816eef7fa1bcd60a))
## Installing

- **Show edition:** upload `uzumaru-show-3.5.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.5.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.5.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.5.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.4.0](https://github.com/costyn/Uzumaru/compare/v3.3.0...v3.4.0) (2026-12-10)

### Features

* Wi-Fi on the Atom Lite ([8d51d36](https://github.com/costyn/Uzumaru/commit/8d51d36ac7dc91bea0feac9939ccc6eb7f10f3d7))
## Installing

- **Show edition:** upload `uzumaru-show-3.4.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.4.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.4.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.4.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.3.0](https://github.com/costyn/Uzumaru/compare/v3.2.0...v3.3.0) (2026-12-10)

### Features

* Wi-Fi on home lamps (Atom S3) ([24b7d15](https://github.com/costyn/Uzumaru/commit/24b7d15f54286b1b87608c1f5afa831fe0d087aa))
## Installing

- **Show edition:** upload `uzumaru-show-3.3.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.3.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.3.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.3.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.2.0](https://github.com/costyn/Uzumaru/compare/v3.1.2...v3.2.0) (2026-12-10)

### Features

* **show:** link-local address when DHCP doesn't answer ([03edf2a](https://github.com/costyn/Uzumaru/commit/03edf2a48f932c2c524a8540a1f5d9ea0eed4cf4))
## Installing

- **Show edition:** upload `uzumaru-show-3.2.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.2.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.2.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.2.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.1.2](https://github.com/costyn/Uzumaru/compare/v3.1.1...v3.1.2) (2026-12-10)

### Bug Fixes

* glitch-free LED output on the Atom S3, bootable full images ([1ef949b](https://github.com/costyn/Uzumaru/commit/1ef949b573576dd32accf48b020c6cbd136937c4))
## Installing

- **Show edition:** upload `uzumaru-show-3.1.2.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.1.2-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.1.2-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.1.2-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.1.1](https://github.com/costyn/Uzumaru/compare/v3.1.0...v3.1.1) (2026-12-09)

### Bug Fixes

* turn off LED dithering to stop flicker on slow patterns ([cd634a0](https://github.com/costyn/Uzumaru/commit/cd634a0f4e3443d6db1ff1fa9d5201b338a76247))
## Installing

- **Show edition:** upload `uzumaru-show-3.1.1.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.1.1-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.1.1-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.1.1-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.

## [3.1.0](https://github.com/costyn/Uzumaru/compare/v3.0.0...v3.1.0) (2026-12-09)

### Features

* automatic releases, firmware version, reorganised docs ([84c0f4f](https://github.com/costyn/Uzumaru/commit/84c0f4f47d937361aa27db3ae73012163aedf740))
* Show edition sACN input, network settings and tabbed web page ([bdcfd0e](https://github.com/costyn/Uzumaru/commit/bdcfd0ea4668b703c159c8ba9b3df373c68c77ae))
## Installing

- **Show edition:** upload `uzumaru-show-3.1.0.bin` on the lamp's web page (System tab, Firmware update, or `http://<lamp>/update`).
- **Home lamps** (no network updates): flash `uzumaru-atoms3-3.1.0-full.bin` (Atom S3 Lite) or `uzumaru-atomlite-3.1.0-full.bin` (Atom Lite) over USB at address 0, e.g. `esptool.py write_flash 0x0 uzumaru-atoms3-3.1.0-full.bin`, or build from source with PlatformIO.
- `checksums.txt`: SHA-256 of every file.
