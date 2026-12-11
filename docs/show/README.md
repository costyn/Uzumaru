# Uzumaru Show edition

The stage version of Uzumaru for DJs and VJs: one network cable brings power (PoE) and control (sACN or Art-Net), and there is
no knob. Same LED board and patterns as the home lamp. How it works: [ARCHITECTURE.md](../ARCHITECTURE.md#show-edition);
open items: [TODO.md](../TODO.md).

- **Controller:** M5Stack Atom S3 Lite on the usual breakout board, LED data on G8.
- **Power:** PoE splitter, 5 V 2.4 A. The firmware limits the LEDs to 2000 mA.
- **Network:** W5500 Ethernet module, DHCP or a static address. Hostname `uzumaru-show-XXXX` (last MAC bytes) unless
  you set one.
- **Control:** sACN (E1.31) universe 1, or Art-Net, start address 1, 10 channels: see the [DMX chart](DMX_CHART.md).
  Lamps set up before sACN existed keep Art-Net until you change it on the web page.

## Wiring the W5500 module

The blue W5500 module has its own 3.3 V regulator: power it from the 5 V.

| Module pin | Connect to |
|------------|-----------|
| 5V | PoE splitter 5 V |
| 3.3V | nothing (it is the module's regulator output) |
| GND | common ground |
| SCLK | G5 * |
| MOSI | G6 * |
| MISO | G7 * |
| SCS | G38 * |
| INT | G39 * (needed: without it DHCP replies get lost) |
| RST | nothing (or a free GPIO, then set `W5500_RST`) |
| NC | nothing |

\* **Placeholder pins.** Choose the real ones for the breakout and change them in
[`src/boards/atom_s3_show.h`](../../src/boards/atom_s3_show.h); any free GPIO works (G1, G2, G5, G6, G7, G38, G39). The
signals are 3.3 V: no level shifting.

## Build and flash

```bash
pio run -e m5stack_atoms3_show -t upload
```

```bash
pio device monitor
```

**Over the network (no USB):** once the lamp is on the network, open `http://uzumaru-show-XXXX.local/` (or its IP) for
the live log; it starts with the last 60 lines, so the boot messages are there too. Live lines are stamped with your
computer's clock (the lamp has none). From a terminal, `python3 tools/lamp_log.py uzumaru-show-XXXX.local [--out
lamp.log]` follows the same log, stamped the same way as `artnet_demo.py`'s output, and reconnects after a restart.
New firmware goes over the network as well, either from PlatformIO:

```bash
UZUMARU_OTA_HOST=uzumaru-show-XXXX.local pio run -e m5stack_atoms3_show_ota -t upload
```

(Without `UZUMARU_OTA_HOST` it goes to `custom_ota_host` in `platformio.ini`.) The log page's "restart" button restarts
the lamp; before any restart the lamp stops rendering and blanks the LEDs.

or by uploading `.pio/build/m5stack_atoms3_show/firmware.bin` on the lamp's page (System, Upload a file). The System
tab also updates to the latest release in one click. Neither needs a password, so
anyone on the same network can do it. USB and PoE together feed two 5 V supplies into one circuit: use the network log,
or a USB "power blocker" adapter (passes data, not power), rather than plugging both in.

## First test at the lamp

1. Power it from PoE and open its log page (see above), or use USB for power and log instead (not both). Without
   Art-Net it runs the normal playlist.
2. The log should show `Ethernet started as uzumaru-show-XXXX`, `link up`, then `got IP 192.168.x.y`. If it says
   `W5500 not found`, check the wiring and pins; if `link up` never comes, the cable/switch; if no IP, the DHCP server
   or the INT pin.
3. From a laptop on the same network, set the dimmer (sACN, the default for a new lamp; leave out `--sacn` for a lamp
   set to Art-Net):

   ```bash
   python3 tools/artnet_send.py --sacn 192.168.x.y 255        # unicast; or 'multicast' instead of the address
   ```

   The log shows `sACN from ...: DMX in control`, then `dmx: dimmer 250, gobo autoplay, ...`, and the lamp goes
   to full brightness on its normal playlist. The lamp also answers to `uzumaru-show-XXXX.local` instead of the IP.
4. Try a gobo and a colour: `python3 tools/artnet_send.py --sacn 192.168.x.y 255 1 0 0 255 0 0 255` (Uzumaki, red
   override).
5. In Art-Net mode, a lighting desk or Resolume should list the lamp as "Uzumaru Show" when it polls the network
   (sACN has no such discovery in this firmware).

6. While a crossfade runs, move the dimmer up and down (e.g. with `--repeat 44`): the fade should carry on at its
   normal pace. Set gobo 5, then send gobo 0: the lamp should stay on gobo 5 and continue the playlist from there.

Note: like a lighting desk, `artnet_send.py` sends the whole universe, so channels you leave out are 0 (default).
With `--short` it sends only up to the last value you give, and the lamp keeps its earlier values for the rest. Every
change shows in the log as one `dmx: dimmer ..., gobo ..., speed ...` line (at most 4 a second).

**GDTF fixture:** `docs/show/Lazarus_Lightworks@Uzumaru_Show.gdtf` is the standard fixture file for consoles (grandMA3, and
others that import GDTF) and previsualisation: the same 10 channels with every gobo and macro by name, plus a simple 3D
body (185 mm disc, 55 mm deep, 0.75 kg) whose face glows. Generated like the chart: `preview --gdtf` writes
`docs/show/gdtf/description.xml`, `tools/make_gdtf.py` packs it with `thumbnail.png`. It validates against the GDTF 1.2
schema (`gdtf.xsd` from mvrdevelopment/tools). Light output (400 lm) is an estimate. Previz shows the override colour
channels as the lamp's colour; it cannot show the patterns themselves.

**QLC+ fixture:** `docs/show/Lazarus_Lightworks-Uzumaru_Show.qxf` tells QLC+ the lamp's channels, with every gobo and colour macro by
name. Copy it to `~/Library/Application Support/QLC+/Fixtures/` (macOS; create the folder if needed) and restart QLC+;
then in the Fixtures tab add "Lazarus Lightworks > Uzumaru Show" at address 1. If it doesn't appear, open it in the Fixture
Definition Editor and use "Save definition as...", which offers the user fixture folder. Regenerated with the DMX
chart (`preview --qxf`), so it always matches the firmware.

**Demo reel:** `python3 tools/artnet_demo.py [--sacn] uzumaru-show-XXXX.local` (or the IP) runs through every channel in about
three minutes and prints each step. No desk needed. For sliders, the free QLC+ (qlcplus.org) works: in Inputs/Outputs,
enable E1.31 (sACN) output on Universe 1, or Art-Net (QLC+ counts from 1: Art-Net universe 0), then use the Simple Desk tab; sliders 1-10 are the channels.

## The web page

`http://uzumaru-show-XXXX.local/` (or the IP) has five tabs:

- **Control:** brightness and speed (drag the arcs round the lamp; tap its centre for off/on), the pattern (or
  autoplay) and the palette. A change here holds until the desk changes that setting.
- **Status:** what DMX is doing (source, packets per second, last packet), the Ethernet link and address, uptime.
- **DMX:** protocol (sACN or Art-Net), mode, universe and start address.
- **Network:** hostname, DHCP or a static address (IP, subnet, gateway, DNS), the setup access point's name and password.
- **Log:** the live log (also `tools/lamp_log.py`).
- **System:** firmware update, restart, factory reset (erases the DMX and network settings).

Working on the page: `python3 tools/web_dev.py` serves `web/` at `http://localhost:8000/` with a mock lamp; with
`--lamp uzumaru-show-XXXX.local` the page talks to a real lamp (its API and live log), with `--desk` the mock has a
lighting desk in control. Edits show on reload.

"Save & restart" stores settings on the lamp (they survive power-off and firmware updates) and restarts it.

**sACN or Art-Net.** sACN sends each universe to its own multicast group (239.255.x.y). The lamp joins only the groups
of its universes, and a switch with IGMP snooping then sends it only those. Many Art-Net senders broadcast every
universe to every device on the network. On a network shared with other DMX gear, use sACN. Unicast sACN to the
lamp's address works too. sACN universes start at 1; Art-Net universe 0 is "universe 1" in QLC+. With several sACN
sources on one universe, the highest priority wins; at equal priority the first one keeps it, until it stops for 2.5 s.

**Setup access point.** When Ethernet has been down for 10 seconds the lamp opens a Wi-Fi network (name: the hostname,
password `uzumaru-show` until changed), with the web page at `http://192.168.4.1/`. It closes as soon as Ethernet is
back. A wrong static address leaves the link up, so the access point won't start on its own: power the lamp without
network data (a PoE injector with its LAN side unplugged, or USB power) and wait 10 seconds.

**Straight to a laptop.** With DHCP on and no DHCP server answering for 15 seconds (a cable straight to a laptop, or
a network without one), the lamp gives itself a link-local address, 169.254.x.y, as computers do. A laptop on the same
cable does the same, so the web page opens at `http://uzumaru-show-XXXX.local/`, and sACN works over it too. The setup
access point stays on meanwhile. The lamp asks DHCP again when the cable is plugged into another network, and every
5 minutes.

## Settings and pixel mode

- **Profile 1** (default): the 10 channels in `DMX_CHART.md`.
- **Pixels**: a master dimmer and 256 RGB pixels, numbered from the centre outward, over two universes: with start
  address 1, universe U carries the dimmer (channel 1) and pixels 1-170, universe U+1 pixels 171-256. The lamp shows a
  frame once both universes have arrived (or on ArtSync / sACN universe sync) and holds the last frame when the data stops. The fixture
  files describe pixel mode at start address 1: the GDTF has a "Pixels" mode (two DMX breaks, every pixel at its place
  on the disc for previz), the QLC+ file two modes, "Pixels part 1" (patch at universe U, address 1) and "Pixels part
  2" (universe U+1, address 1); in QLC+, group them for RGB Matrix effects.
- Try it without a desk: `python3 tools/artnet_demo.py uzumaru-show-XXXX.local --pixels` (lamp in pixel mode).

## Link modes

The lamp tries auto-negotiation first. If there is no link after 5 s it switches to a fixed 100 Mbit/s half duplex
link, then back again, every 5 s until a link comes up (and again whenever the link is lost). Some ports never finish
auto-negotiation with the W5500, e.g. a FRITZ!Box 7590 LAN port (a Netgear GS108 switch and a laptop were fine); a fixed
link works with them. Half duplex, because a port that auto-negotiates and finds a fixed partner assumes half duplex;
for Art-Net that costs nothing. The log says which mode linked: `link up (100 Mbit/s, half duplex, fixed)`.

## No link or no IP: the W5500 probe

The log says `no Ethernet link (W5500 reports link down)` every 5 s while the chip sees no link. To check the
W5500 without the ESP32 Ethernet driver, flash the probe firmware (it keeps the LEDs dark):

```bash
pio run -e m5stack_atoms3_w5500probe -t upload && pio device monitor
```

Every second it prints the chip version (must be `0x04`) and the PHY register: link, speed, duplex, and the PHY mode.
`VERSIONR` wrong: SPI wiring. Mode `POWER DOWN`: the module's PMODE pins. Link down with a good cable: the module's
power (5 V present?), its 25 MHz crystal or its socket. Flash the Show build again afterwards.

Once there is an IP, the lamp also answers to `uzumaru-show-XXXX.local` (mDNS).

When DMX stops, the lamp keeps its last look; after a power cycle it runs its own playlist until DMX returns.
