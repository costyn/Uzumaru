#!/usr/bin/env python3
"""Follow the Show edition's log from a terminal (its websocket, ws://<lamp>/debug).

    python3 tools/lamp_log.py uzumaru-show-67c9.local
    python3 tools/lamp_log.py uzumaru-show-67c9.local --out lamp.log   # also append to a file

Each live line is stamped with this computer's clock, so it lines up with other tools
here (artnet_demo.py prints the same clock). The lamp first sends its last lines,
marked "(earlier)". Reconnects when the lamp restarts. Standard library only.
"""
import argparse
import base64
import os
import socket
import struct
import sys
import time

HISTORY_END = "--- live ---"


def stamp():
    now = time.time()
    return time.strftime("%H:%M:%S", time.localtime(now)) + f".{int(now * 1000) % 1000:03d}"


def recv_exact(sock, n):
    data = b""
    while len(data) < n:
        chunk = sock.recv(n - len(data))
        if not chunk:
            raise ConnectionError("closed")
        data += chunk
    return data


def send_frame(sock, opcode, payload=b""):
    # Client frames must be masked (RFC 6455)
    mask = os.urandom(4)
    header = bytes([0x80 | opcode, 0x80 | len(payload)])  # control frames: payload < 126
    sock.sendall(header + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))


def messages(host, port=80):
    """Yield the text messages of one websocket connection."""
    sock = socket.create_connection((host, port), timeout=10)
    key = base64.b64encode(os.urandom(16)).decode()
    sock.sendall((f"GET /debug HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
    response = b""
    while b"\r\n\r\n" not in response:
        response += recv_exact(sock, 1)
    if b" 101 " not in response.split(b"\r\n")[0]:
        raise ConnectionError(response.split(b"\r\n")[0].decode(errors="replace"))
    sock.settimeout(None)
    while True:
        b0, b1 = recv_exact(sock, 2)
        opcode, length = b0 & 0x0F, b1 & 0x7F
        if length == 126:
            length = struct.unpack(">H", recv_exact(sock, 2))[0]
        elif length == 127:
            length = struct.unpack(">Q", recv_exact(sock, 8))[0]
        payload = recv_exact(sock, length)  # server frames are not masked
        if opcode == 0x1:
            yield payload.decode(errors="replace")
        elif opcode == 0x9:
            send_frame(sock, 0xA, payload)  # ping -> pong
        elif opcode == 0x8:
            raise ConnectionError("closed by the lamp")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("lamp", help="lamp name or IP, e.g. uzumaru-show-67c9.local")
    p.add_argument("--out", help="also append the lines to this file")
    a = p.parse_args()
    out = open(a.out, "a", buffering=1) if a.out else None
    host = socket.gethostbyname(a.lamp)  # resolve .local once
    while True:
        live, first = False, None
        try:
            for line in messages(host):
                # The history comes in one burst on connect; firmware before the marker never sends it
                first = first or time.time()
                live = live or time.time() - first > 1.0
                if line == HISTORY_END:
                    live = True
                    text = "------------ live from here ------------"
                else:
                    text = f"{stamp() if live else '(earlier)   '}  {line}"
                print(text, flush=True)
                if out:
                    out.write(text + "\n")
        except KeyboardInterrupt:
            return
        except (OSError, ConnectionError) as e:
            print(f"{stamp()}  [lamp_log: {e}; reconnecting in 2 s]", file=sys.stderr, flush=True)
            try:
                time.sleep(2)
            except KeyboardInterrupt:
                return


if __name__ == "__main__":
    main()
