#!/usr/bin/env python3
"""Demo reel of the Show edition's DMX channels, sent over Art-Net (or sACN with --sacn).

Plays through every channel of profile 1 (dimmer, gobo, speed, macro, colour
override, desaturate, crossfade) and prints what it is doing. Sends a full
universe about 30 times a second, like a lighting desk.

    python3 tools/artnet_demo.py uzumaru-show-67c9.local
    python3 tools/artnet_demo.py 192.168.178.162 --universe 0 --start 1
    python3 tools/artnet_demo.py broadcast
    python3 tools/artnet_demo.py --sacn uzumaru-show-67c9.local     (unicast; or 'multicast')

With --pixels it plays pixel-mode effects instead (set the lamp to pixel mode,
start address 1, on its web page first): the dimmer in universe U channel 1,
pixels 1-170 after it, pixels 171-256 in universe U+1, numbered from the centre.

    python3 tools/artnet_demo.py uzumaru-show-67c9.local --pixels

Ctrl-C stops it; the lamp then holds the last look (power-cycle it, or send
all zeros, to get the normal home lamp back).
"""
import argparse
import colorsys
import math
import os
import re
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from artnet_send import Sender, resolve  # noqa: E402

CHART = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "show", "DMX_CHART.md")
GEOMETRY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "geometry.h")
FPS = 30
# Dimmer the demos work at (0-255; square law, so 100 is about 15% of full power). Raise it to see more.
LEVEL = 100

# Profile 1 channel numbers (1-based, relative to the start address)
DIMMER, GOBO, SPEED, MACRO, RED, GREEN, BLUE, AMOUNT, DESAT, XFADE = range(1, 11)


def chart_names(section):
    """{number: name} from a table in DMX_CHART.md, e.g. section "Gobos"."""
    names, inside = {}, False
    try:
        with open(CHART) as f:
            for line in f:
                if line.startswith("## "):
                    inside = line.startswith("## " + section)
                elif inside:
                    m = re.match(r"\|\s*\d+-\d+\s*\|\s*(\d+)\s*\|\s*(.+?)\s*\|", line)
                    if m:
                        names[int(m.group(1))] = m.group(2)
    except OSError:
        pass
    return names


GOBOS = chart_names("Gobos")
MACROS = chart_names("Colour macros")


def slot(n):
    """DMX value that selects gobo or macro n (each has 3 values; 1 = first)."""
    return 1 + 3 * (n - 1)


class Desk:
    """Keeps sending the current channel values, like a desk does."""

    def __init__(self, sender, universe, start):
        self.sender = sender
        self.universe = universe
        self.start = start
        self.ch = [0] * 10
        self.lock = threading.Lock()
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        seq = 1
        while True:
            with self.lock:
                data = [0] * 512
                data[self.start - 1:self.start - 1 + 10] = self.ch
            self.sender.send(self.universe, data, seq)
            seq = seq % 255 + 1  # Art-Net: 0 means "no sequencing"
            time.sleep(1 / FPS)

    def set(self, **channels):
        with self.lock:
            for name, value in channels.items():
                self.ch[globals()[name.upper()] - 1] = max(0, min(255, int(value)))

    def get(self, name):
        return self.ch[globals()[name.upper()] - 1]

    def fade(self, name, to, seconds):
        start = self.get(name)
        steps = max(1, int(seconds * FPS))
        for i in range(1, steps + 1):
            self.set(**{name: start + (to - start) * i / steps})
            time.sleep(seconds / steps)


def say(text, wait=0):
    # Same clock format as tools/lamp_log.py, to line the two up
    now = time.time()
    print(time.strftime("%H:%M:%S", time.localtime(now)) + f".{int(now * 1000) % 1000:03d}", text, flush=True)
    time.sleep(wait)


def demo(d):
    gobo = lambda n: f"gobo {n} {GOBOS.get(n, '')}".rstrip()
    macro = lambda n: f"macro {n} {MACROS.get(n, '')}".rstrip()

    say("== Dimmer (ch1) ==")
    say("All channels 0: the lamp's own look, but dark (dimmer 0)", 2)
    say(f"Fade the dimmer up to {LEVEL} over 3 s")
    d.fade("dimmer", LEVEL, 3)
    d.set(dimmer=255)
    say("Dimmer full (255)", 3)
    d.set(dimmer=LEVEL)
    say(f"Back to {LEVEL}", 2)

    say("== Gobos = patterns (ch2) ==")
    d.set(xfade=1)  # hard cuts so each step is quick to see
    say("Crossfade (ch10) = 1: hard cuts between patterns for now")
    for n in (1, 3, 5, 12, 17, 33):
        d.set(gobo=slot(n))
        say(f"ch2 = {slot(n)}: {gobo(n)}", 5)
    say("Holding the last one", 3)

    say("== Speed (ch3) ==")
    d.set(gobo=slot(1))
    say(f"Back to {gobo(1)}; speed 0 = default", 3)
    for value, text in ((128, "stopped"), (255, "fastest forward"), (160, "slow forward"),
                        (100, "slow backwards"), (1, "fastest backwards"), (0, "default speed again")):
        d.set(speed=value)
        say(f"ch3 = {value}: {text}", 4)

    say("== Colour macros = palettes (ch4) ==")
    d.set(gobo=slot(17))
    say(f"Pattern: {gobo(17)}", 2)
    for n in (1, 5, 9, 37, 51):
        d.set(macro=slot(n))
        say(f"ch4 = {slot(n)}: {macro(n)}", 5)
    d.set(macro=0)
    say("ch4 = 0: automatic palette changes again", 3)

    say("== Colour override (ch5-8) ==")
    d.set(red=255, green=0, blue=0)
    say("Colour = red (ch5-7 = 255,0,0); amount (ch8) still 0, so no change yet", 3)
    say("Fade the amount up to full: the pattern turns red, keeping its light and shade")
    d.fade("amount", 255, 4)
    time.sleep(2)
    d.set(red=0, green=0, blue=255)
    say("Colour = blue", 4)
    d.set(red=0, green=255, blue=0, amount=128)
    say("Colour = green, amount half (128): mix of pattern colours and green", 5)
    say("Fade the amount back to 0")
    d.fade("amount", 0, 3)

    say("== Desaturate (ch9) ==")
    say("Fade ch9 up: colours wash out towards white")
    d.fade("desat", 255, 4)
    time.sleep(2)
    say("And back to full colour")
    d.fade("desat", 0, 3)

    say("== Crossfade time (ch10) ==")
    d.set(xfade=1)
    say("ch10 = 1: hard cut")
    for n in (5, 1):
        d.set(gobo=slot(n))
        say(f"  -> {gobo(n)}", 4)
    d.set(xfade=255)
    say("ch10 = 255: 10 s crossfade")
    for n in (3, 1):
        d.set(gobo=slot(n))
        say(f"  -> {gobo(n)} (watch it blend)", 12)

    say("== Back home ==")
    d.set(gobo=0, speed=0, macro=0, red=0, green=0, blue=0, amount=0, desat=0, xfade=0, dimmer=161)
    say("ch2-10 = 0: autoplay, default speed, automatic palettes, normal 4 s crossfades")
    say("ch1 = 161: about the lamp's normal brightness", 3)
    say("Demo done. The lamp keeps this look until something else is sent.")


# --- Pixel mode ---

def pixel_geometry():
    """Radius and angle (0-255) of pixel n, pixels numbered from the centre (seed order)."""
    src = open(GEOMETRY).read()

    def table(name):
        body = re.search(r"\b" + name + r"\[NUM_LEDS\][^{]*\{(.*?)\};", src, re.S).group(1)
        return [int(v) for v in body.replace("\n", "").split(",") if v.strip()]

    rank, radius, angle = table("ledRank"), table("ledRadius"), table("ledAngleUpright")
    led_for_pixel = sorted(range(256), key=lambda led: rank[led])
    return [radius[led] for led in led_for_pixel], [angle[led] for led in led_for_pixel]


class PixelDesk:
    """Sends the dimmer and 256 pixels (start address 1): universe U and U+1."""

    def __init__(self, sender, universe):
        self.sender = sender
        self.universe = universe
        self.seq = 1
        self.dimmer = 0

    def send(self, frame):
        flat = [c for rgb in frame for c in rgb]
        parts = ([self.dimmer] + flat[:510], flat[510:])
        for i, data in enumerate(parts):
            self.sender.send(self.universe + i, data, self.seq)
        self.seq = self.seq % 255 + 1

    def play(self, effect, seconds, dimmer_to=None):
        """Send effect(n, t) -> (r, g, b) for every pixel for `seconds`, fading the dimmer if asked."""
        start, dimmer_from = time.time(), self.dimmer
        while (t := time.time() - start) < seconds:
            if dimmer_to is not None:
                self.dimmer = round(dimmer_from + (dimmer_to - dimmer_from) * min(1, t / seconds))
            self.send([effect(n, t) for n in range(256)])
            time.sleep(1 / FPS)


def hsv(h, s=1.0, v=1.0):
    return tuple(round(c * 255) for c in colorsys.hsv_to_rgb(h % 1.0, s, v))


def pixel_demo(d):
    radius, angle = pixel_geometry()
    rings = lambda n, t: hsv(radius[n] / 255 - t * 0.25)

    say("== Pixel mode ==")
    say(f"Dimmer (U ch1) fades up to {LEVEL} on warm white")
    d.play(lambda n, t: (255, 120, 40), 3, dimmer_to=LEVEL)
    # Seed order: each next pixel sits 137.5 degrees further round, so pixels 1, 2, 3 are not
    # neighbours; a moving window of pixel numbers shows the numbering as a ring growing outward.
    say("Pixel numbers: a ring of pixels moves from 1 (centre) to 256 (edge), fading behind")
    walk = lambda n, t: (0, 0, 8) if n > t * 32 else (round(255 * max(0.0, 1 - (t * 32 - n) / 24)),) * 3
    d.play(walk, 9)
    say("Rainbow rings moving outward (hue by distance from the centre)")
    d.play(rings, 10)
    say("Colour wheel turning (hue by angle)")
    d.play(lambda n, t: hsv(angle[n] / 255 + t * 0.15), 10)
    # Pixel n is on arm n % 21; (n * 8) % 21 is that arm's place round the disc
    say("Spiral arms: the 21 arms the PCB is wired along, lit in turn round the disc")
    d.play(lambda n, t: (255, 200, 120) if (n * 8) % 21 == int(t * 6) % 21 else (0, 0, 30), 10)
    say("Breathing: brightness waves outward over a calm blue")
    d.play(lambda n, t: hsv(0.6, 0.8, 0.15 + 0.85 * (0.5 + 0.5 * math.sin(radius[n] / 20 - t * 3))), 10)
    say("Dimmer down and back up (the pixels keep their colours)")
    d.play(rings, 3, dimmer_to=0)
    d.play(rings, 3, dimmer_to=LEVEL)
    say("Fade out, then all black")
    d.play(rings, 2, dimmer_to=0)
    d.play(lambda n, t: (0, 0, 0), 0.5)
    say("Demo done: all black. The lamp holds that until something else is sent.")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("target", help="lamp IP, hostname (e.g. uzumaru-show-67c9.local), "
                                  "'broadcast' (Art-Net) or 'multicast' (sACN)")
    p.add_argument("--sacn", action="store_true", help="send sACN (E1.31) instead of Art-Net")
    p.add_argument("--universe", type=int, default=None, help="default 0 for Art-Net, 1 for sACN")
    p.add_argument("--start", type=int, default=1, help="DMX start address (1-503)")
    p.add_argument("--pixels", action="store_true", help="pixel-mode demo (lamp in pixel mode, start address 1)")
    a = p.parse_args()
    if not 1 <= a.start <= 503:
        p.error("--start must be 1-503")

    if a.universe is None:
        a.universe = 1 if a.sacn else 0
    if (a.target == "multicast" and not a.sacn) or (a.target == "broadcast" and a.sacn):
        p.error("use 'broadcast' with Art-Net, 'multicast' with --sacn")
    ip = resolve(a.target)
    sender = Sender(ip, a.sacn)
    protocol = "sACN" if a.sacn else "Art-Net"
    if a.pixels:
        print(f"Sending {protocol} pixels to {ip}, universes {a.universe}-{a.universe + 1}")
        try:
            pixel_demo(PixelDesk(sender, a.universe))
        except KeyboardInterrupt:
            print("\nStopped. The lamp holds its last frame.")
        return
    print(f"Sending {protocol} to {ip}, universe {a.universe}, channels {a.start}-{a.start + 9}")
    if not GOBOS:
        print("(could not read docs/show/DMX_CHART.md: printing numbers only)")
    try:
        demo(Desk(sender, a.universe, a.start))
    except KeyboardInterrupt:
        print("\nStopped. The lamp holds its last look.")


if __name__ == "__main__":
    main()
