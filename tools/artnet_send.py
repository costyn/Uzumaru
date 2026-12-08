#!/usr/bin/env python3
"""Send Art-Net DMX to an Uzumaru Show lamp from a laptop (no lighting desk needed).

  artnet_send.py <ip|broadcast> [--universe 0] [--start 1] [--repeat HZ] ch1 [ch2 ...]

The values go to the lamp's channels from --start (profile 1: dimmer, gobo,
speed, macro, red, green, blue, amount, desaturate, crossfade; see
docs/show/DMX_CHART.md). Like a lighting desk it sends the whole universe (512
channels): channels you leave out are 0, which means "default" on the lamp.
With --short it sends only up to the last value given; the lamp then keeps its
previous values for the channels past the end of the packet. Examples:

  artnet_send.py 192.168.1.50 255                 dimmer full, everything else default
  artnet_send.py 192.168.1.50 255 1               gobo 1 (Uzumaki)
  artnet_send.py broadcast 255 0 0 0 255 0 0 255  red override on the playlist
  artnet_send.py 192.168.1.50 --repeat 30 200 4   keep sending, like a desk does
"""
import argparse
import socket
import struct
import time

ARTNET_PORT = 6454


def art_dmx(universe, data, sequence=0):
    if len(data) % 2:
        data = data + [0]  # Art-Net wants an even length
    data = data or [0, 0]
    return (b"Art-Net\x00"
            + struct.pack("<H", 0x5000)      # OpCode ArtDmx, little-endian
            + struct.pack(">H", 14)          # protocol version
            + bytes([sequence, 0])           # sequence, physical port
            + struct.pack("<H", universe)    # SubUni + Net, little-endian
            + struct.pack(">H", len(data))   # length, big-endian
            + bytes(data))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("target", help="lamp IP address, or 'broadcast'")
    ap.add_argument("--universe", type=int, default=0)
    ap.add_argument("--start", type=int, default=1, help="DMX start address (1-512)")
    ap.add_argument("--repeat", type=float, default=0, help="keep sending at this rate (Hz) until Ctrl-C")
    ap.add_argument("--short", action="store_true", help="send only up to the last value, not all 512 channels")
    ap.add_argument("values", type=int, nargs="+", help="channel values 0-255 from the start address")
    a = ap.parse_args()
    if not all(0 <= v <= 255 for v in a.values):
        ap.error("channel values are 0-255")
    if not 1 <= a.start <= 512 - len(a.values) + 1:
        ap.error("start address out of range")
    data = [0] * (a.start - 1) + a.values
    if not a.short:
        data += [0] * (512 - len(data))
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    target = a.target
    if target == "broadcast":
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        target = "255.255.255.255"
    seq = 1
    while True:
        sock.sendto(art_dmx(a.universe, data, seq), (target, ARTNET_PORT))
        if not a.repeat:
            break
        seq = seq % 255 + 1
        time.sleep(1 / a.repeat)
    rest = "" if a.short else ", the rest of the universe 0"
    print(f"sent {len(a.values)} channel(s) to {a.target}, universe {a.universe}, from address {a.start}{rest}")


if __name__ == "__main__":
    main()
