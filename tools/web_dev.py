#!/usr/bin/env python3
"""Serve the lamps' web page (web/) from this computer, to work on it without flashing.

    python3 tools/web_dev.py                                  mock lamp: made-up status, settings kept in memory
    python3 tools/web_dev.py --wifi                           a mock home lamp (Wi-Fi) instead of the Show edition
    python3 tools/web_dev.py --lamp uzumaru-show-67c9.local   a real lamp: the API goes to it
    python3 tools/web_dev.py --desk                           mock a lighting desk in control (Control tab banner)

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
import socket
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

WEB = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "web")
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
TYPES = {".html": "text/html", ".css": "text/css", ".js": "text/javascript", ".json": "application/json"}
STARTED = time.time()

# What the lamp's /api/settings and /api/status return (see src/show_web.cpp)
MOCK = {
    "dmx": {"protocol": 0, "mode": 0, "universe": 1, "address": 1},
    "network": {"hostname": "", "hostnameNow": "uzumaru-show-67c9", "dhcp": True, "ip": "192.168.1.50",
                "gateway": "192.168.1.1", "subnet": "255.255.255.0", "dns1": "192.168.1.1", "dns2": "",
                "apSsid": "", "apPasswordIsDefault": True, "apPasswordDefault": "uzumaru-show"},
    "lamp": {"rotation": 0},
}

# A fake log for the log tab: replaces the browser's WebSocket in mock mode
# Fake websockets for mock mode: the log (/debug) gets made-up lines; the control socket (/ws)
# goes through the mock's GET/POST /api/state, and sends the state as the lamp would.
FAKE_SOCKETS = """<script>
window.WebSocket = class {
  constructor(url) {
    this.readyState = 0;
    if (url.endsWith('/ws')) return this.control();
    const lines = ['0:00:00.512: setup(): M5Stack Atom S3 Lite (Show), LEDs on GPIO 8, reset reason: POWERON',
                   '0:00:01.020: network: Ethernet started as uzumaru-show-67c9', '0:00:02.300: network: link up',
                   '0:00:03.100: network: got IP 192.168.1.50', '0:00:03.200: sacn: listening on UDP 5568'];
    setTimeout(() => { this.readyState = 1; this.onopen && this.onopen(); lines.forEach(l => this.onmessage({data: l}));
      this.onmessage({data: '--- live ---'}); }, 200);
    this.timer = setInterval(() => this.onmessage({data: 'mock: dmx: dimmer ' + Math.floor(Math.random() * 256)
      + ', gobo autoplay, speed 0.080, macro auto'}), 2000);
  }
  control() {
    let last = '';
    this.push = (always) => fetch('/api/state').then(r => r.text()).then(t => {
      const strip = (x) => x.replace(/"next": \\d+/, '');
      if (always || strip(t) !== strip(last)) this.onmessage && this.onmessage({data: '{"type": "state", ' + t.slice(1)});
      last = t;
    });
    setTimeout(() => { this.readyState = 1; this.onopen && this.onopen(); this.push(true); }, 100);
    this.timer = setInterval(() => this.push(false), 300);
  }
  send(text) {
    fetch('/api/state', {method: 'POST', headers: {'Content-Type': 'application/json'}, body: text})
      .then(() => this.push(true));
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


def control_lists():
    """The pattern and palette lists as the lamp sends them (src/web_control.cpp), read from the sources."""
    with open(os.path.join(SRC, "patterns", "playlist.cpp")) as f:
        patterns = re.findall(r"^\s*PATTERN\((\w+)\)", f.read(), re.M)
    text = ""
    for name in ("palettes.cpp", "wled_palettes.h"):
        with open(os.path.join(SRC, name)) as f:
            text += f.read()
    bodies = {}
    for m in re.finditer(r"(?:DEFINE_GRADIENT_PALETTE\((\w+)\)|const uint8_t (\w+)\[\] PROGMEM =)\s*\{([^}]*)\}", text):
        numbers = [int(n) for n in re.findall(r"\d+", re.sub(r"//[^\n]*", "", m.group(3)))]
        bodies[m.group(1) or m.group(2)] = [numbers[i:i + 4] for i in range(0, len(numbers), 4)]
    order = re.search(r"gGradientPalettes\[\] = \{([^}]*)\}", text).group(1)
    order = re.findall(r"^\s*(\w+)\s*,", re.sub(r"//[^\n]*", "", order) + ",", re.M)
    names = re.findall(r'"([^"]*)"', re.search(r"paletteNames\[\] = \{([^}]*)\}", text).group(1))
    return patterns, [{"name": n, "stops": bodies[g]} for g, n in zip(order, names)]


# The controls (GET/POST /api/state), changing by themselves as on the lamp
STATE = {"power": True, "bri": 100, "spd": 0.08, "pat": 0, "autoplay": True, "next": 123, "pal": 3,
         "palAuto": True, "tint": 0, "hue": 30, "desat": 0, "xfade": 4, "dmx": None}
STATE_TICK = [time.time()]
DESK = False  # --desk


def mock_state():
    now = time.time()
    while now - STATE_TICK[0] >= 1:
        STATE_TICK[0] += 1
        if STATE["autoplay"]:
            STATE["next"] -= 1
            if STATE["next"] <= 0:
                STATE["next"] = 123
                STATE["pat"] = (STATE["pat"] + 1) % len(PATTERNS)
        if STATE["palAuto"] and int(STATE_TICK[0]) % 19 == 0:
            STATE["pal"] = random.randrange(len(PALETTES))
    return STATE


def mock_set_state(patch):
    """POST /api/state: the checks the lamp makes, then the change. Returns an error text or None."""
    ranges = {"bri": (1, 250), "spd": (-0.4, 0.4), "pat": (0, len(PATTERNS) - 1), "pal": (0, len(PALETTES) - 1),
              "tint": (0, 100), "hue": (0, 359), "desat": (0, 100), "xfade": (0, 20)}
    if not isinstance(patch, dict):
        return 'send a JSON object, such as {"bri": 120}'
    for k, v in patch.items():
        if k in ranges and (isinstance(v, bool) or not isinstance(v, (int, float)) or not ranges[k][0] <= v <= ranges[k][1]):
            return f"{k}: out of range or the wrong type"
        if k in ("power", "autoplay", "palAuto") and not isinstance(v, bool):
            return f"{k}: out of range or the wrong type"
    for k, v in patch.items():
        if k in STATE and k not in ("next", "dmx"):
            STATE[k] = v
        if STATE["dmx"] and k in ("bri", "spd", "pat", "power", "autoplay"):
            STATE["dmx"]["bri" if k == "power" else "pat" if k == "autoplay" else k] = False
    if "autoplay" in patch:
        STATE["next"] = 123
    return None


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
            if path == "/api/state":
                return self.send(200, json.dumps(mock_state()), "application/json")
            if path == "/api/patterns":
                return self.send(200, json.dumps(PATTERNS), "application/json")
            if path == "/api/palettes":
                return self.send(200, json.dumps(PALETTES), "application/json")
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
            # Before control.js and app.js: where the sockets go
            host = self.lamp.replace("http", "ws", 1) if self.lamp else ""
            ws = f'<script>window.LAMP_WS = "{host}/debug"; window.LAMP_CONTROL_WS = "{host}/ws";</script>' \
                if self.lamp else FAKE_SOCKETS
            if SITE:  # the Control tab's animated previews from the local site
                ws += '<script>window.UZUMARU_PREVIEW_BASE = "/site/uzumaru/preview/";</script>'
            data = data.replace(b'<script src="control.js">', ws.encode() + b'\n<script src="control.js">')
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
        if self.path == "/api/state":
            try:
                problem = mock_set_state(json.loads(body or b"null"))
            except ValueError:
                problem = "not JSON"
            return self.send(400, problem) if problem else self.send(200, "{}", "application/json")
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
        elif self.path == "/api/settings/lamp":
            if form.get("rotation") not in ("0", "90", "180", "270"):
                return self.send(400, "rotation: 0, 90, 180 or 270 degrees")
            MOCK["lamp"]["rotation"] = int(form["rotation"])
            return self.send(200, "saved")
        elif self.path == "/api/factory-reset":
            MOCK["lamp"]["rotation"] = 0
            MOCK["dmx"].update({"protocol": 0, "mode": 0, "universe": 1, "address": 1})
            MOCK["network"].update({"hostname": "", "dhcp": True, "apSsid": "", "apPasswordIsDefault": True})
        elif self.path != "/api/restart":
            return self.send(404, "not found")
        self.send(200, "saved, restarting... (mock)")

    def log_message(self, fmt, *args):
        if "/api/status" not in self.path and "/api/state" not in self.path:  # polled every second
            super().log_message(fmt, *args)


PATTERNS, PALETTES = control_lists()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--lamp", help="the lamp's address or hostname; without it, a mock lamp")
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--wifi", action="store_true", help="mock a home lamp (Wi-Fi) instead of the Show edition")
    ap.add_argument("--desk", action="store_true", help="mock a lighting desk sending DMX (Control tab)")
    ap.add_argument("--site", help="a costyn.github.io checkout: the update check reads its esp-web-tools/firmware.json, "
                                   "the Control tab its uzumaru/preview/ clips")
    a = ap.parse_args()
    global WIFI, SITE
    if a.wifi:
        WIFI = True
        wifi_mock()
    SITE = a.site
    if SITE and not os.path.isdir(os.path.join(SITE, "uzumaru", "preview", "clips")):
        print(f"note: no uzumaru/preview/clips in {SITE}: the Control tab's previews stand still")
    if a.desk:
        STATE.update({"bri": 200, "spd": 0.12, "pat": 9, "autoplay": False,
                      "dmx": {"source": "sACN from QLC+ (192.168.1.20)", "pixels": False, "bri": True, "spd": True,
                              "pat": True}})
    if a.lamp:
        host = a.lamp.removeprefix("http://").rstrip("/")
        try:  # once: on macOS a .local name can take 5 s to resolve, for every request
            host = socket.gethostbyname(host)
        except OSError:
            pass
        Handler.lamp = "http://" + host
    server = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    print(f"http://localhost:{a.port}/  ({'API from ' + Handler.lamp if a.lamp else 'mock lamp'}); Ctrl-C stops")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
