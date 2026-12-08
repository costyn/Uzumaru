#!/usr/bin/env python3
"""Demo reel of the Show edition's DMX channels, sent over Art-Net.

Plays through every channel of profile 1 (dimmer, gobo, speed, macro, colour
override, desaturate, crossfade) and prints what it is doing. Sends a full
universe about 30 times a second, like a lighting desk.

    python3 tools/artnet_demo.py uzumaru-show-67c9.local
    python3 tools/artnet_demo.py 192.168.178.162 --universe 0 --start 1
    python3 tools/artnet_demo.py broadcast

Ctrl-C stops it; the lamp then holds the last look (power-cycle it, or send
all zeros, to get the normal home lamp back).
"""
import argparse
import os
import re
import socket
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from artnet_send import art_dmx  # noqa: E402

CHART = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "show", "DMX_CHART.md")
FPS = 30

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

    def __init__(self, ip, universe, start):
        self.addr = (ip, 6454)
        self.universe = universe
        self.start = start
        self.ch = [0] * 10
        self.lock = threading.Lock()
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        seq = 1
        while True:
            with self.lock:
                data = [0] * 512
                data[self.start - 1:self.start - 1 + 10] = self.ch
            self.sock.sendto(art_dmx(self.universe, data, seq), self.addr)
            seq = seq % 255 + 1  # 0 means "no sequencing"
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
    print(time.strftime("%H:%M:%S"), text, flush=True)
    time.sleep(wait)


def demo(d):
    gobo = lambda n: f"gobo {n} {GOBOS.get(n, '')}".rstrip()
    macro = lambda n: f"macro {n} {MACROS.get(n, '')}".rstrip()

    say("== Dimmer (ch1) ==")
    say("All channels 0: the lamp's own look, but dark (dimmer 0)", 2)
    say("Fade the dimmer up to 100 over 3 s")
    d.fade("dimmer", 100, 3)
    d.set(dimmer=255)
    say("Dimmer full (255)", 3)
    d.set(dimmer=100)
    say("Back to 100", 2)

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
    d.set(gobo=0, speed=0, macro=0, red=0, green=0, blue=0, amount=0, desat=0, xfade=0, dimmer=102)
    say("ch2-10 = 0: autoplay, default speed, automatic palettes, normal 4 s crossfades")
    say("ch1 = 102: about the lamp's normal brightness", 3)
    say("Demo done. The lamp keeps this look until something else is sent.")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("target", help="lamp IP, hostname (e.g. uzumaru-show-67c9.local) or 'broadcast'")
    p.add_argument("--universe", type=int, default=0)
    p.add_argument("--start", type=int, default=1, help="DMX start address (1-503)")
    a = p.parse_args()
    if not 1 <= a.start <= 503:
        p.error("--start must be 1-503")

    ip = "255.255.255.255" if a.target == "broadcast" else socket.gethostbyname(a.target)
    print(f"Sending Art-Net to {ip}, universe {a.universe}, channels {a.start}-{a.start + 9}")
    if not GOBOS:
        print("(could not read docs/show/DMX_CHART.md: printing numbers only)")
    try:
        demo(Desk(ip, a.universe, a.start))
    except KeyboardInterrupt:
        print("\nStopped. The lamp holds its last look.")


if __name__ == "__main__":
    main()
