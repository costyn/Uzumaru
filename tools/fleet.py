#!/usr/bin/env python3
"""Uzumaru meadow: a read-only overview of the lamps on this network, in the browser.

    python3 tools/fleet.py [--port 8001] [extra-host ...]

Finds the lamps by mDNS (the _uzumaru._tcp service, and older firmware's uzumaru-*.local web
pages; with macOS's dns-sd or Linux's avahi-browse),
reads each one's /api/status every few seconds and shows them in one table: version
(against the latest release on GitHub), board, network, DMX, uptime, with a link to each
lamp's own page, and a meadow with a flower for each lamp. It never writes to a lamp. Lamps mDNS can't see (another subnet) can be
given by name or IP. Python standard library only.
"""
import argparse
import concurrent.futures
import html
import json
import platform
import re
import shutil
import socket
import subprocess
import threading
import time
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

POLL_S = 5        # read every lamp's status this often
DISCOVER_S = 60   # look for new lamps this often
TIMEOUT_S = 3
RELEASES = "https://api.github.com/repos/costyn/Uzumaru/releases/latest"

lock = threading.Lock()
lamps = {}        # name -> {"ip", "status", "error", "seen"}
latest = {"version": None}


def browse(service, seconds):
    """Instance names advertising an mDNS service, e.g. "_http._tcp"."""
    if platform.system() == "Darwin" and shutil.which("dns-sd"):
        # dns-sd -B never exits by itself: read what it found in a few seconds
        p = subprocess.Popen(["dns-sd", "-B", service, "local."], stdout=subprocess.PIPE, text=True)
        time.sleep(seconds)
        p.terminate()
        out = p.communicate()[0]
        return {line.split()[-1] for line in out.splitlines() if " Add " in line}
    if shutil.which("avahi-browse"):
        out = subprocess.run(["avahi-browse", "-tp", service], capture_output=True, text=True,
                             timeout=seconds + 5).stdout
        return {f.split(";")[3] for f in out.splitlines() if f.count(";") >= 3}
    return set()


def discover_names(seconds=3):
    """The lamps on the network: _uzumaru._tcp (any name; newer firmware), and older firmware's
    uzumaru-* names advertising a web page."""
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        lamps_ = pool.submit(browse, "_uzumaru._tcp", seconds)
        web = pool.submit(browse, "_http._tcp", seconds)
        return lamps_.result() | {n for n in web.result() if "uzumaru" in n}


def resolve(name):
    host = name if "." in name or re.match(r"^\d+\.\d+\.\d+\.\d+$", name) else name + ".local"
    try:
        return socket.gethostbyname(host)
    except OSError:
        return None


def read_status(ip):
    with urllib.request.urlopen(f"http://{ip}/api/status", timeout=TIMEOUT_S) as r:
        return json.load(r)


def discover(extra):
    names = discover_names() | set(extra)
    for name in names:
        with lock:
            known = name in lamps and lamps[name].get("ip")
        if not known:
            ip = resolve(name)
            with lock:
                # A lamp already listed under another name (renamed, or given by address): not a new lamp
                if ip and any(l.get("ip") == ip for n, l in lamps.items() if n != name):
                    continue
                lamps.setdefault(name, {"status": None, "error": None, "seen": None})["ip"] = ip


def poll():
    with lock:
        targets = [(n, l["ip"]) for n, l in lamps.items() if l.get("ip")]

    def one(target):
        name, ip = target
        try:
            return name, read_status(ip), None
        except Exception as e:  # an unreachable lamp is a row, not a crash
            return name, None, str(getattr(e, "reason", e))

    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for name, status, error in pool.map(one, targets):
            with lock:
                lamp = lamps[name]
                lamp["error"] = error
                if status:
                    lamp["status"] = status
                    lamp["seen"] = time.time()
                    # List the lamp under the name it gives itself: it changes when renamed on its Network tab
                    hostname = status.get("network", {}).get("hostname")
                    if hostname and hostname != name:
                        lamps[hostname] = lamps.pop(name)


def fetch_latest():
    try:
        req = urllib.request.Request(RELEASES, headers={"Accept": "application/vnd.github+json"})
        with urllib.request.urlopen(req, timeout=10) as r:
            latest["version"] = json.load(r)["tag_name"]
    except Exception:
        latest["version"] = None  # offline: no comparison


def loop(extra):
    fetch_latest()
    last_discover = 0
    while True:
        if time.time() - last_discover > DISCOVER_S:
            discover(extra)
            last_discover = time.time()
        poll()
        time.sleep(POLL_S)


def snapshot():
    with lock:
        rows = [dict(name=n, **l) for n, l in sorted(lamps.items())]
    return {"latest": latest["version"], "now": time.time(), "lamps": rows}


PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Uzumaru meadow</title>
<link rel="icon" href="data:,">
<style>
:root{--bg:#0b0c0f;--panel:#121419;--line:#2a2a2e;--text:#d8d6d1;--dim:#a39c91;--accent:#e6a761;--ok:#6fc28f;--bad:#df716d;--warn:#e0b357}
body{margin:0;background:var(--bg);color:var(--text);font:14px/1.45 system-ui,-apple-system,sans-serif;min-height:100vh;display:flex;flex-direction:column}
header{display:flex;gap:12px;align-items:center;padding:12px 20px;border-bottom:1px solid var(--line)}
h1{margin:0;font-size:18px;font-weight:600;letter-spacing:.02em}header .dim{margin-left:auto;font-size:13px}
.dim{color:var(--dim)}.ok{color:var(--ok)}.bad{color:var(--bad)}.warn{color:var(--warn)}
main{padding:16px 24px;overflow-x:auto;flex:1}
#meadow{display:block;width:100%;height:220px;margin-top:24px;overflow:visible}
#meadow .sway{transform-box:view-box;animation:sway 7s ease-in-out infinite alternate}
@keyframes sway{from{transform:rotate(-2.2deg)}to{transform:rotate(2.2deg)}}
#meadow a:hover .head{filter:drop-shadow(0 0 6px var(--accent))}
@media (prefers-reduced-motion:reduce){#meadow .sway{animation:none}}
table{border-collapse:collapse;width:100%;min-width:900px}
th{text-align:left;font-size:11px;letter-spacing:.1em;text-transform:uppercase;color:var(--dim);font-weight:600;padding:8px 12px;border-bottom:1px solid var(--line)}
td{padding:10px 12px;border-bottom:1px solid var(--line);vertical-align:top}
td small{display:block;color:var(--dim);font-size:12px}
a{color:var(--accent);text-decoration:none}a:hover{text-decoration:underline}
.dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:8px;background:var(--bad)}.dot.up{background:var(--ok)}
</style></head><body>
<header><svg width="26" height="26" viewBox="0 0 26 26" aria-hidden="true"><g fill="var(--accent)" id="logo"></g></svg><h1>Uzumaru meadow</h1><span class="dim" id="summary"></span></header>
<main><table><thead><tr><th>Lamp</th><th>Firmware</th><th>Network</th><th>DMX</th><th>Lamp</th></tr></thead>
<tbody id="rows"><tr><td colspan="5" class="dim">Looking for lamps…</td></tr></tbody></table></main>
<svg id="meadow" viewBox="0 0 1000 220" preserveAspectRatio="xMidYMax slice" aria-hidden="true"></svg>
<script>
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const base = v => (v || '').replace(/^v/, '').split('-')[0];
function newer(a, b) { // is version a older than release b?
  const x = base(a).split('.').map(Number), y = base(b).split('.').map(Number);
  for (let i = 0; i < 3; i++) if ((x[i]||0) !== (y[i]||0)) return (x[i]||0) < (y[i]||0);
  return false;
}
// A sunflower spiral, like the LED board (and the lamp page's logo): seed n at radius sqrt(n), 137.5 degrees on
function seeds(cx, cy, scale, n) {
  let out = '';
  for (let i = 1; i < n; i++) {
    const r = scale * Math.sqrt(i), a = i * 2.39996;
    out += `<circle cx="${(cx + r * Math.cos(a)).toFixed(1)}" cy="${(cy + r * Math.sin(a)).toFixed(1)}" r="${((0.55 + i / 90) * scale / 1.9).toFixed(2)}"/>`;
  }
  return out;
}
document.getElementById('logo').innerHTML = seeds(13, 13, 1.9, 40);
document.querySelector('link[rel=icon]').href = 'data:image/svg+xml,' + encodeURIComponent(
  `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 26 26"><g fill="#e6a761">${seeds(13, 13, 1.9, 40)}</g></svg>`);

// The meadow: grass, and a flower for each lamp (wilted while it doesn't answer); click one to open its page.
function rnd(seed) { let h = 2166136261; for (const c of seed) h = Math.imul(h ^ c.charCodeAt(0), 16777619); return () => ((h = Math.imul(h ^ (h >>> 15), 2246822507) >>> 0) % 10000) / 10000; }
const GRASS = (() => {
  const r = rnd('grass'); let g = '';
  for (let i = 0; i < 140; i++) {
    const x = r() * 1000, h = 25 + r() * 70, lean = (r() - 0.5) * 50;
    g += `<path d="M${x.toFixed(1)} 220 Q${(x + lean * 0.3).toFixed(1)} ${(220 - h * 0.6).toFixed(1)} ${(x + lean).toFixed(1)} ${(220 - h).toFixed(1)}"
      stroke="hsl(${70 + r() * 50} ${20 + r() * 20}% ${16 + r() * 14}%)" stroke-width="${(0.8 + r() * 1.3).toFixed(1)}" stroke-opacity=".8" fill="none" stroke-linecap="round"/>`;
  }
  return g;
})();
let meadowKey = null;
function meadow(lamps) {
  const key = lamps.map(l => l.name + (l.status && !l.error ? '+' : '-')).join(',');
  if (key === meadowKey) return; // redrawing would restart the swaying
  meadowKey = key;
  const n = lamps.length, w = Math.min(160, 700 / Math.max(n, 1));
  let f = '';
  lamps.forEach((l, i) => {
    const r = rnd(l.name), up = l.status && !l.error;
    const x = 500 + (i - (n - 1) / 2) * w + (r() - 0.5) * w * 0.3, h = 110 + r() * 60;
    const droop = up ? 0 : 38, hx = x + (r() - 0.5) * 30 + (up ? 0 : 26), hy = 220 - h + droop;
    const size = 2.3 + r() * 0.6, colour = up ? 'var(--accent)' : '#5a544b';
    const host = (l.status && l.status.network.hostname) || l.name;
    f += `<a href="http://${esc(host)}.local/" target="_blank"><title>${esc(l.name)}${up ? '' : ' (not answering)'}</title>
      <g class="${up ? 'sway' : ''}" style="transform-origin:${x.toFixed(1)}px 220px;animation-delay:${(-r() * 7).toFixed(2)}s">
      <path d="M${x.toFixed(1)} 220 C${x.toFixed(1)} ${(220 - h * 0.5).toFixed(1)} ${hx.toFixed(1)} ${(hy + 40 - droop * 0.6).toFixed(1)} ${hx.toFixed(1)} ${hy.toFixed(1)}"
        stroke="${up ? '#4f6b3a' : '#3d4233'}" stroke-width="3" fill="none" stroke-linecap="round"/>
      <path d="M${(x + 1).toFixed(1)} ${(220 - h * 0.3).toFixed(1)} q${r() < 0.5 ? 22 : -22} -16 ${r() < 0.5 ? 30 : -30} -6 q-14 10 -30 6z" fill="${up ? '#4f6b3a' : '#3d4233'}"/>
      ${up ? `<circle cx="${hx.toFixed(1)}" cy="${hy.toFixed(1)}" r="${(size * 22).toFixed(1)}" fill="url(#glow)"/>` : ''}
      <g class="head" fill="${colour}" transform="rotate(${up ? 0 : 50} ${hx.toFixed(1)} ${hy.toFixed(1)})">${seeds(hx, hy, size, 70)}</g></g></a>`;
  });
  document.getElementById('meadow').innerHTML = '<defs><radialGradient id="glow"><stop offset="0" stop-color="#e6a761" stop-opacity=".35"/>'
    + '<stop offset=".45" stop-color="#e6a761" stop-opacity=".12"/><stop offset="1" stop-color="#e6a761" stop-opacity="0"/></radialGradient></defs>'
    + GRASS + f;
}
function uptime(s){const d=Math.floor(s/86400),h=Math.floor(s/3600)%24,m=Math.floor(s/60)%60;return(d?d+'d ':'')+(d||h?h+'h ':'')+m+'m'}
function row(l, latest, now) {
  const s = l.status, up = s && !l.error;
  const ip = (s && s.network.ip) || l.ip || '';
  // The lamp's .local name (stays right when DHCP gives it another address); the address if it has none
  const name = (s && s.network.hostname) || (/^[A-Za-z0-9-]+$/.test(l.name) ? l.name : '');
  const host = name ? name + '.local' : ip;
  const lampCell = `<span class="dot ${up?'up':''}"></span><a href="http://${esc(host)}/" title="${esc(ip)}" target="_blank">${esc(l.name)}</a>
    <small>${esc(ip)}${up ? '' : ' · ' + (l.error ? esc(l.error) : 'no answer') + (l.seen ? ' · last seen ' + Math.round((now-l.seen)/60) + ' min ago' : '')}</small>`;
  if (!s) return `<tr><td>${lampCell}</td><td colspan="4" class="dim">–</td></tr>`;
  const v = s.lamp.version, dev = /-g[0-9a-f]+/.test(v);
  const verCls = latest && newer(v, latest) ? 'warn' : 'ok';
  const fw = `<span class="${verCls}">${esc(v)}</span><small>${dev ? 'development build · ' : ''}${verCls==='warn' ? 'update: ' + esc(latest) : 'up to date'}</small>`;
  const n = s.network;
  const net = n.wifi
    ? `Wi-Fi ${esc(n.ssid || '–')}<small>${n.rssi ? n.rssi + ' dBm' : ''}${n.apActive ? ' · setup AP on' : ''}</small>`
    : `Ethernet ${n.speedMbps ? n.speedMbps + ' Mbit/s' : ''}<small>${n.dhcp ? (n.linkLocal ? 'link-local' : 'DHCP') : 'static'}${n.apActive ? ' · setup AP on' : ''}</small>`;
  const d = s.dmx;
  let dmx = '<span class="dim">off</span>';
  if (d && d.protocol && d.protocol !== 'off') {
    const live = d.lastPacketAgoMs != null && d.lastPacketAgoMs < 3000;
    dmx = `${esc(d.protocol)} · ${esc(d.mode)}<small>universe ${d.universe}, address ${d.address}</small>
      <small>${live ? `<span class="ok">${d.packetsPerSecond} packets/s</span> from ${esc(d.sourceName || d.source)}${d.inControl ? '' : ' · not in control'}` : 'no data'}</small>`;
  }
  const lamp = `${esc(s.lamp.board)}<small>up ${uptime(s.lamp.uptimeS)} · brightness ${s.lamp.brightness} · ${Math.round(s.lamp.freeHeap/1024)} KB free</small>`;
  return `<tr><td>${lampCell}</td><td>${fw}</td><td>${net}</td><td>${dmx}</td><td>${lamp}</td></tr>`;
}
async function refresh() {
  try {
    const f = await (await fetch('api/fleet', {cache: 'no-store'})).json();
    const up = f.lamps.filter(l => l.status && !l.error).length;
    document.getElementById('summary').textContent =
      `${up} of ${f.lamps.length} answering · latest release ${f.latest || 'unknown (offline?)'}`;
    if (f.lamps.length) document.getElementById('rows').innerHTML = f.lamps.map(l => row(l, f.latest, f.now)).join('');
    meadow(f.lamps);
  } catch (e) { document.getElementById('summary').textContent = 'fleet.py is not running'; }
}
refresh(); setInterval(refresh, 3000);
</script></body></html>
"""


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith("/api/fleet"):
            body, kind = json.dumps(snapshot()).encode(), "application/json"
        elif self.path in ("/", "/index.html"):
            body, kind = PAGE.encode(), "text/html; charset=utf-8"
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass  # quiet


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--port", type=int, default=8001)
    ap.add_argument("hosts", nargs="*", help="lamps mDNS can't find: names or IP addresses")
    args = ap.parse_args()
    threading.Thread(target=loop, args=(args.hosts,), daemon=True).start()
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print(f"Uzumaru meadow at http://localhost:{args.port}/ (Ctrl-C to stop)")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
