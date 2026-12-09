#!/usr/bin/env python3
"""Send DMX (Art-Net, or sACN with --sacn) to an Uzumaru Show lamp from a laptop.

  artnet_send.py <ip|broadcast> [--universe 0] [--start 1] [--repeat HZ] ch1 [ch2 ...]
  artnet_send.py --sacn <ip|multicast> [--universe 1] ... ch1 [ch2 ...]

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
  artnet_send.py --sacn multicast 255             sACN universe 1, to its multicast group
"""
import argparse
import socket
import struct
import time
import uuid

ARTNET_PORT = 6454
SACN_PORT = 5568
SACN_CID = uuid.uuid5(uuid.NAMESPACE_DNS, "uzumaru-tools." + socket.gethostname()).bytes  # stable per computer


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


def sacn_dmx(universe, data, sequence=0, priority=100, source="Uzumaru tools"):
    """An E1.31 data packet (ANSI E1.31-2018, section 4) with start code 0."""
    data = bytes(data)
    dmp = (struct.pack(">HBBHHH", 0x7000 | (10 + 1 + len(data)), 0x02, 0xA1, 0, 1, 1 + len(data))
           + b"\x00" + data)
    framing_len = 77 + len(dmp)
    framing = (struct.pack(">HI", 0x7000 | framing_len, 0x00000002)
               + source.encode()[:63].ljust(64, b"\x00")
               + struct.pack(">BHBBH", priority, 0, sequence, 0, universe) + dmp)
    root = struct.pack(">HI", 0x7000 | (22 + len(framing)), 0x00000004) + SACN_CID + framing
    return struct.pack(">HH", 0x0010, 0) + b"ASC-E1.17\x00\x00\x00" + root


def sacn_group(universe):
    return f"239.255.{universe >> 8}.{universe & 255}"


class Sender:
    """Sends DMX universes over Art-Net or sACN. target: an IP, 'broadcast' (Art-Net) or 'multicast' (sACN)."""

    def __init__(self, target, sacn=False):
        self.sacn = sacn
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        self.target = target

    def send(self, universe, data, sequence):
        if self.sacn:
            host = sacn_group(universe) if self.target == "multicast" else self.target
            self.sock.sendto(sacn_dmx(universe, data, sequence), (host, SACN_PORT))
        else:
            host = "255.255.255.255" if self.target == "broadcast" else self.target
            self.sock.sendto(art_dmx(universe, data, sequence), (host, ARTNET_PORT))


def resolve(target):
    """An IP for a hostname (e.g. uzumaru-show-67c9.local); 'broadcast' and 'multicast' as they are."""
    return target if target in ("broadcast", "multicast") else socket.gethostbyname(target)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("target", help="lamp IP address or hostname, 'broadcast' (Art-Net) or 'multicast' (sACN)")
    ap.add_argument("--sacn", action="store_true", help="send sACN (E1.31) instead of Art-Net")
    ap.add_argument("--universe", type=int, default=None, help="default 0 for Art-Net, 1 for sACN")
    ap.add_argument("--start", type=int, default=1, help="DMX start address (1-512)")
    ap.add_argument("--repeat", type=float, default=0, help="keep sending at this rate (Hz) until Ctrl-C")
    ap.add_argument("--short", action="store_true", help="send only up to the last value, not all 512 channels")
    ap.add_argument("values", type=int, nargs="+", help="channel values 0-255 from the start address")
    a = ap.parse_args()
    if not all(0 <= v <= 255 for v in a.values):
        ap.error("channel values are 0-255")
    if not 1 <= a.start <= 512 - len(a.values) + 1:
        ap.error("start address out of range")
    if a.universe is None:
        a.universe = 1 if a.sacn else 0
    if (a.target == "multicast" and not a.sacn) or (a.target == "broadcast" and a.sacn):
        ap.error("use 'broadcast' with Art-Net, 'multicast' with --sacn")
    data = [0] * (a.start - 1) + a.values
    if not a.short:
        data += [0] * (512 - len(data))
    sender = Sender(resolve(a.target), a.sacn)
    seq = 1
    while True:
        sender.send(a.universe, data, seq)
        if not a.repeat:
            break
        seq = seq % 255 + 1
        time.sleep(1 / a.repeat)
    rest = "" if a.short else ", the rest of the universe 0"
    protocol = "sACN" if a.sacn else "Art-Net"
    print(f"sent {len(a.values)} channel(s) by {protocol} to {a.target}, universe {a.universe}, "
          f"from address {a.start}{rest}")


if __name__ == "__main__":
    main()
