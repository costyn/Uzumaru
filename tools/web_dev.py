#!/usr/bin/env python3
"""Serve the lamps' web page (web/) from this computer, to work on it without flashing.

    python3 tools/web_dev.py                                  mock lamp: made-up status, settings kept in memory
    python3 tools/web_dev.py --wifi                           a mock home lamp (Wi-Fi) instead of the Show edition
    python3 tools/web_dev.py --lamp uzumaru-show-67c9.local   a real lamp: the API goes to it

Then open http://localhost:8000/. The page files are read from web/ on every request, so an
edit shows on reload. With --lamp, /api/* is passed through to the lamp (settings changes and
restarts are real), and the log tab connects to the lamp's websocket directly. Without it,
saving "restarts" the mock at once and the log tab shows made-up lines.
"""
import argparse
import json
import os
import random
import re
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

WEB = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "web")
TYPES = {".html": "text/html", ".css": "text/css", ".js": "text/javascript"}
STARTED = time.time()

# What the lamp's /api/settings and /api/status return (see src/show_web.cpp)
MOCK = {
    "dmx": {"protocol": 0, "mode": 0, "universe": 1, "address": 1},
    "network": {"hostname": "", "hostnameNow": "uzumaru-show-67c9", "dhcp": True, "ip": "192.168.1.50",
                "gateway": "192.168.1.1", "subnet": "255.255.255.0", "dns1": "192.168.1.1", "dns2": "",
                "apSsid": "", "apPasswordIsDefault": True, "apPasswordDefault": "uzumaru-show"},
}

# A fake log for the log tab: replaces the browser's WebSocket in mock mode
FAKE_LOG = """<script>
window.WebSocket = class {
  constructor() {
    const lines = ['0:00:00.512: setup(): M5Stack Atom S3 Lite (Show), LEDs on GPIO 8, reset reason: POWERON',
                   '0:00:01.020: network: Ethernet started as uzumaru-show-67c9', '0:00:02.300: network: link up',
                   '0:00:03.100: network: got IP 192.168.1.50', '0:00:03.200: sacn: listening on UDP 5568'];
    setTimeout(() => { this.onopen && this.onopen(); lines.forEach(l => this.onmessage({data: l}));
      this.onmessage({data: '--- live ---'}); }, 200);
    this.timer = setInterval(() => this.onmessage({data: 'mock: dmx: dimmer ' + Math.floor(Math.random() * 256)
      + ', gobo autoplay, speed 0.080, macro auto'}), 2000);
  }
  close() { clearInterval(this.timer); }
};
</script>"""


WIFI = False  # --wifi: a home lamp
SITE = None   # --site: a local costyn.github.io checkout, for the System tab's update check
NETWORKS = [{"ssid": "Living room", "rssi": -48, "open": False}, {"ssid": "Neighbours 5G", "rssi": -77, "open": False},
            {"ssid": "Cafe guest", "rssi": -83, "open": True}]


def wifi_mock():
    """Turn the mock into a home lamp: Wi-Fi settings, DMX off."""
    MOCK["dmx"]["protocol"] = 2
    MOCK["network"].update({"hostnameNow": "uzumaru-1a2b", "wifiSsid": "", "wifiPasswordSet": False,
                            "apPasswordDefault": "uzumaru-lamp"})


def mock_status():
    d, n = MOCK["dmx"], MOCK["network"]
    pixels = d["mode"] == 1
    sacn = d["protocol"] == 0
    if WIFI:
        joined = bool(n.get("wifiSsid"))
        return {
            "lamp": {"version": "v1.0.0-mock", "board": "M5Stack Atom S3 Lite [mock]", "edition": "atoms3", "built": "mock",
                     "uptimeS": int(time.time() - STARTED), "freeHeap": 180000, "brightness": 100},
            "network": {"hostname": n["hostname"] or n["hostnameNow"], "wifi": True, "ssid": n["wifiSsid"],
                        "rssi": -52, "wifiSaved": n["wifiSsid"], "linkUp": joined, "dhcp": n["dhcp"],
                        "linkLocal": False, "ip": ("192.168.1.74" if n["dhcp"] else n["ip"]) if joined else "",
                        "subnet": "255.255.255.0" if joined else "", "gateway": "192.168.1.1" if joined else "",
                        "dns": "", "mac": "A8:03:2A:6E:1A:2B", "apActive": not joined,
                        "apIp": "" if joined else "192.168.4.1", "apClients": 0 if joined else 1},
            "dmx": {"protocol": ["sACN", "Art-Net", "off"][d["protocol"]], "mode": "pixels" if pixels else "profile 1",
                    "universe": d["universe"], "universes": 2 if pixels else 1, "address": d["address"],
                    "inControl": False, "source": "", "sourceName": "", "lastPacketAgoMs": None,
                    "packetsPerSecond": 0, "framesPerSecond": 0, "ignored": 0},
        }
    return {
        "lamp": {"version": "v1.0.0-mock", "board": "M5Stack Atom S3 Lite (Show) [mock]", "edition": "show", "built": "mock", "uptimeS": int(time.time() - STARTED),
                 "freeHeap": 201000 + random.randint(-2000, 2000), "brightness": 100},
        "network": {"hostname": n["hostname"] or n["hostnameNow"], "linkUp": True, "speedMbps": 100,
                    "fullDuplex": True, "fixedLink": False, "linkLocal": False, "dhcp": n["dhcp"],
                    "ip": "192.168.1.73" if n["dhcp"] else n["ip"], "subnet": "255.255.255.0",
                    "gateway": "192.168.1.1", "dns": "192.168.1.1", "mac": "A8:03:2A:6E:67:C9",
                    "apActive": False, "apIp": "", "apClients": 0},
        "dmx": {"protocol": "sACN" if sacn else "Art-Net", "mode": "pixels" if pixels else "profile 1",
                "universe": d["universe"], "universes": 2 if pixels else 1, "address": d["address"],
                "inControl": True, "source": "192.168.1.20", "sourceName": "QLC+" if sacn else "",
                "lastPacketAgoMs": random.randint(0, 40), "packetsPerSecond": 88 if pixels else 44,
                "framesPerSecond": 44 if pixels else 0, "ignored": 0},
    }


class Handler(BaseHTTPRequestHandler):
    lamp = None  # "http://host" with --lamp

    def send(self, code, body, ctype="text/plain"):
        data = body if isinstance(body, bytes) else body.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def proxy(self, body=None):
        req = urllib.request.Request(self.lamp + self.path, data=body, method=self.command)
        if body is not None:
            req.add_header("Content-Type", self.headers.get("Content-Type", "application/x-www-form-urlencoded"))
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                self.send(r.status, r.read(), r.headers.get("Content-Type", "text/plain"))
        except urllib.error.HTTPError as e:
            self.send(e.code, e.read(), e.headers.get("Content-Type", "text/plain"))
        except OSError as e:
            self.send(502, f"no answer from the lamp: {e}")

    def do_GET(self):
        path = urllib.parse.urlparse(self.path).path
        if path.startswith("/api/"):
            if self.lamp:
                return self.proxy()
            if path == "/api/status":
                return self.send(200, json.dumps(mock_status()), "application/json")
            if path == "/api/wifi/scan":
                return self.send(200, json.dumps({"networks": NETWORKS}), "application/json")
            if path == "/api/settings":
                return self.send(200, json.dumps(MOCK), "application/json")
            return self.send(404, "not found")
        if SITE and path.startswith("/site/"):
            file = os.path.realpath(os.path.join(SITE, path[len("/site/"):]))
            if not file.startswith(os.path.realpath(SITE)) or not os.path.isfile(file):
                return self.send(404, "not found")
            with open(file, "rb") as f:
                return self.send(200, f.read(), "application/json" if file.endswith(".json") else "application/octet-stream")
        name = "index.html" if path == "/" else path.lstrip("/")
        file = os.path.join(WEB, name)
        if "/" in name or not os.path.isfile(file):
            return self.send(404, "not found")
        with open(file, "rb") as f:
            data = f.read()
        if name == "index.html":
            # Before app.js: where the log comes from
            ws = f'<script>window.LAMP_WS = "{self.lamp.replace("http", "ws", 1)}/debug";</script>' if self.lamp \
                else FAKE_LOG
            data = data.replace(b'<script src="app.js">', ws.encode() + b'\n<script src="app.js">')
        if name == "app.js" and SITE:  # the update check reads the local site instead of GitHub Pages
            data = data.replace(b"https://costyn.github.io/esp-web-tools/firmware.json", b"/site/esp-web-tools/firmware.json")
        self.send(200, data, TYPES.get(os.path.splitext(name)[1], "application/octet-stream"))

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if self.lamp:
            return self.proxy(body)
        if self.path.startswith("/api/firmware"):  # checks the edition mark as the lamp does
            mine = "atoms3" if WIFI else "show"
            mark = re.search(rb"UZUMARU-EDITION:([a-z0-9]{1,15});", body)
            if mark and mark.group(1).decode() != mine:
                return self.send(400, f"that is the firmware for {mark.group(1).decode()} lamps; this lamp needs {mine}"
                                      f" (uzumaru-{mine}-<version>.bin)")
            return self.send(200, "updated, restarting... (mock)")
        form = {k: v[0] for k, v in urllib.parse.parse_qs(body.decode(), keep_blank_values=True).items()}
        if self.path == "/api/settings/dmx":
            try:
                MOCK["dmx"].update({k: int(form[k]) for k in ("protocol", "mode", "universe", "address")})
            except (KeyError, ValueError):
                return self.send(400, "protocol, mode, universe and start address must be numbers")
        elif self.path == "/api/settings/network":
            n = MOCK["network"]
            n["dhcp"] = form.get("dhcp") == "1"
            if WIFI and "wifiSsid" in form:
                n["wifiPasswordSet"] = bool(form.get("wifiPassword")) or (form["wifiSsid"] == n["wifiSsid"]
                                                                           and n["wifiPasswordSet"])
            for k in ("hostname", "ip", "gateway", "subnet", "dns1", "dns2", "apSsid", "wifiSsid"):
                if k in form:
                    n[k] = form[k]
            if form.get("apPassword"):
                n["apPasswordIsDefault"] = form["apPassword"] == "uzumaru-show"
        elif self.path == "/api/factory-reset":
            MOCK["dmx"].update({"protocol": 0, "mode": 0, "universe": 1, "address": 1})
            MOCK["network"].update({"hostname": "", "dhcp": True, "apSsid": "", "apPasswordIsDefault": True})
        elif self.path != "/api/restart":
            return self.send(404, "not found")
        self.send(200, "saved, restarting... (mock)")

    def log_message(self, fmt, *args):
        if "/api/status" not in self.path:  # polled every second
            super().log_message(fmt, *args)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--lamp", help="the lamp's address or hostname; without it, a mock lamp")
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--wifi", action="store_true", help="mock a home lamp (Wi-Fi) instead of the Show edition")
    ap.add_argument("--site", help="a costyn.github.io checkout: the update check reads its esp-web-tools/firmware.json")
    a = ap.parse_args()
    global WIFI, SITE
    if a.wifi:
        WIFI = True
        wifi_mock()
    SITE = a.site
    if a.lamp:
        Handler.lamp = "http://" + a.lamp.removeprefix("http://").rstrip("/")
    server = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    print(f"http://localhost:{a.port}/  ({'API from ' + Handler.lamp if a.lamp else 'mock lamp'}); Ctrl-C stops")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
