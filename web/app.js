// @ts-check
// Uzumaru web page, for the Show edition (Ethernet) and home lamps (Wi-Fi): tabs, status
// polling, settings forms, live log.
// Served by the lamp at /app.js (src/show_web.cpp); tools/web_dev.py serves it locally,
// with mock data or passing the API through to a real lamp.
'use strict';

/** @param {string} id @returns {any} */
const $ = (id) => document.getElementById(id);

/** @param {unknown} s */
const esc = (s) =>
  String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c] || c);

// The live log's websocket. tools/web_dev.py sets window.LAMP_WS to reach a lamp from a local page.
const LOG_SOCKET = /** @type {any} */ (window).LAMP_WS || `ws://${location.host}/debug`;

// ---------------------------------------------------------------- logo
// A small sunflower spiral, like the LED board: seed n at radius sqrt(n), 137.5 degrees on.
(() => {
  let seeds = '';
  for (let i = 1; i < 40; i++) {
    const r = 1.9 * Math.sqrt(i);
    const a = i * 2.39996;
    seeds += `<circle cx="${(13 + r * Math.cos(a)).toFixed(2)}" cy="${(13 + r * Math.sin(a)).toFixed(2)}"
      r="${(0.55 + i / 90).toFixed(2)}"/>`;
  }
  $('seeds').innerHTML = seeds;
})();

// ---------------------------------------------------------------- tabs
function showTab() {
  const tab = (location.hash || '#status').slice(1);
  document.querySelectorAll('section').forEach((s) => s.classList.toggle('on', s.id === tab));
  document.querySelectorAll('nav a').forEach((a) =>
    a.classList.toggle('on', /** @type {HTMLAnchorElement} */ (a).hash === '#' + tab));
  if (tab === 'log') logConnect();
}
addEventListener('hashchange', showTab);

// ---------------------------------------------------------------- helpers
/** A definition list from [label, html] rows; false rows are left out.
 *  @param {HTMLElement} el @param {Array<[string, unknown] | false | '' | undefined>} rows */
function dl(el, rows) {
  el.innerHTML = rows
    .filter((r) => r)
    .map((r) => `<dt>${/** @type {[string, unknown]} */ (r)[0]}</dt><dd>${/** @type {[string, unknown]} */ (r)[1]}</dd>`)
    .join('');
}

/** @param {number | null} ms */
function ago(ms) {
  if (ms == null) return 'never';
  if (ms < 1500) return 'now';
  const s = ms / 1000;
  return s < 120 ? Math.round(s) + ' s ago' : Math.round(s / 60) + ' min ago';
}

/** @param {number} s */
function uptime(s) {
  const d = Math.floor(s / 86400), h = Math.floor(s / 3600) % 24, m = Math.floor(s / 60) % 60;
  return (d ? d + 'd ' : '') + (d || h ? h + 'h ' : '') + m + 'm';
}

/** @param {HTMLElement} msg @param {string} text @param {'' | 'ok' | 'bad'} [kind] */
function say(msg, text, kind = '') {
  msg.textContent = text;
  msg.className = 'msg ' + kind;
}

/** POST a form (or nothing); shows the lamp's answer in `msg`. True if the lamp accepted it.
 *  @param {string} url @param {URLSearchParams | null} body @param {HTMLElement} msg */
async function post(url, body, msg) {
  say(msg, 'saving…');
  try {
    const r = await fetch(url, { method: 'POST', body: body || undefined });
    say(msg, await r.text(), r.ok ? 'ok' : 'bad');
    return r.ok;
  } catch (e) {
    say(msg, 'no answer from the lamp', 'bad');
    return false;
  }
}

/** After a restart: wait until the lamp answers again, then reload the page. @param {HTMLElement} msg */
function waitForLamp(msg) {
  let tries = 0;
  setTimeout(function poll() {
    tries++;
    fetch('api/status', { cache: 'no-store' })
      .then((r) => {
        if (!r.ok) throw new Error();
        location.reload();
      })
      .catch(() => {
        say(msg, `restarting… (${tries})`);
        setTimeout(poll, 1500);
      });
  }, 3000);
}

// ---------------------------------------------------------------- status
/** The last /api/status answer. @type {any} */
let lastStatus = null;

async function refresh() {
  let s;
  try {
    s = lastStatus = await (await fetch('api/status', { cache: 'no-store' })).json();
    $('alive').className = 'dot ok';
  } catch (e) {
    $('alive').className = 'dot bad';
    return;
  }
  const d = s.dmx, n = s.network, l = s.lamp;
  $('host').textContent = n.hostname;
  setEdition(n.wifi);

  const universes = d.universes > 1 ? `universes ${d.universe}-${d.universe + d.universes - 1}` : `universe ${d.universe}`;
  const source = d.source ? esc(d.source) + (d.sourceName ? ` (${esc(d.sourceName)})` : '') : 'none yet';
  /** @type {Array<[string, unknown] | false>} */
  const dmxRows = d.protocol === 'off' ? [['Input', 'off (turn it on in the DMX tab)']] : [
    ['Input', `${d.protocol}, ${d.mode}, ${universes}, start address ${d.address}`],
    ['In control', d.inControl ? 'DMX' : 'no: the lamp runs its own playlist until DMX arrives'],
    ['Source', source],
    ['Last packet', ago(d.lastPacketAgoMs)],
    ['Packets/s', +d.packetsPerSecond.toFixed(1)],
    d.mode === 'pixels' && ['Frames/s', d.framesPerSecond],
    d.protocol === 'sACN' &&
      ['Ignored', `${d.ignored} <span class="msg">(preview data, lower priority sources, late packets)</span>`],
  ];
  dl($('stDmx'), dmxRows);
  dl($('dmxLive'), d.protocol === 'off' ? dmxRows : dmxRows.slice(1));

  const link = n.linkUp
    ? `up, ${n.speedMbps} Mbit/s ${n.fullDuplex ? 'full' : 'half'} duplex${n.fixedLink ? ' (fixed)' : ''}`
    : '<span style="color:var(--bad)">down</span>';
  const how = n.linkLocal ? 'link-local: no DHCP answer' : n.dhcp ? 'DHCP' : 'static';
  const address = n.ip ? `${n.ip} (${how})` : n.linkUp && !n.wifi ? `waiting for ${n.dhcp ? 'DHCP' : 'the address'}` : 'none';
  const wifi = n.linkUp
    ? `"${esc(n.ssid)}", ${n.rssi} dBm (${n.rssi >= -60 ? 'good' : n.rssi >= -72 ? 'fair' : 'weak'})`
    : n.wifiSaved ? `<span style="color:var(--bad)">not joined</span> (saved: "${esc(n.wifiSaved)}")`
    : '<span style="color:var(--bad)">no network saved</span>: choose one in the Network tab';
  dl($('stNet'), [
    n.wifi ? ['Wi-Fi', wifi] : ['Link', link],
    ['Address', address],
    n.ip && ['Subnet / gateway', `${n.subnet} / ${n.gateway}`],
    ['Hostname', esc(n.hostname) + '.local'],
    ['MAC', n.mac],
    ['Setup access point', n.apActive ? `on, ${n.apIp}, ${n.apClients} connected` : 'off'],
  ]);

  /** @type {Array<[string, unknown]>} */
  const lampRows = [
    ['Version', esc(l.version)],
    ['Board', esc(l.board)],
    ['Built', l.built],
    ['Uptime', uptime(l.uptimeS)],
    ['Free memory', Math.round(l.freeHeap / 1024) + ' kB'],
    ['Brightness', l.brightness],
  ];
  dl($('stLamp'), lampRows);
  dl($('sysInfo'), lampRows.slice(0, 4));
}
setInterval(() => {
  if (!document.hidden) refresh();
}, 1000);

// ---------------------------------------------------------------- edition
// The Show edition (Ethernet, PoE) or a home lamp (Wi-Fi): the same page, a few different parts.
/** @type {boolean | null} */
let isWifi = null;
/** @param {boolean} wifi */
function setEdition(wifi) {
  wifi = !!wifi;
  if (isWifi === wifi) return;
  isWifi = wifi;
  const name = wifi ? 'Uzumaru' : 'Uzumaru Show';
  $('title').textContent = document.title = name;
  $('wifiSection').hidden = !wifi;
  $('ethHeading').hidden = wifi;
  $('factoryWifi').hidden = !wifi;
  $('fwName').textContent = wifi ? 'uzumaru-atoms3' : 'uzumaru-show';
  if (wifi)
    $('apNote').innerHTML = 'When the lamp can\'t join its Wi-Fi network for 15 seconds (or none is saved), it opens ' +
      'this one; this page is then at <b>http://192.168.4.1/</b>. It keeps trying its own network and closes this ' +
      'one when it is back on it (once nobody is connected).';
}

// ---------------------------------------------------------------- Wi-Fi networks
async function wifiScan(again = true) {
  const msg = $('wifiScanMsg'), list = $('wifiNetworks');
  say(msg, 'scanning…');
  for (let i = 0; i < 20; i++) {
    let j;
    try {
      j = await (await fetch('api/wifi/scan' + (again && i === 0 ? '?again=1' : ''), { cache: 'no-store' })).json();
    } catch (e) {
      say(msg, 'no answer from the lamp', 'bad');
      return;
    }
    if (!j.scanning) {
      /** @type {Array<{ssid: string, rssi: number, open: boolean}>} */
      const nets = j.networks;
      say(msg, nets.length ? `${nets.length} found` : 'none found');
      list.innerHTML = nets
        .map((w) => `<button type="button" data-ssid="${esc(w.ssid)}">${esc(w.ssid)}<span class="sig">` +
          `${w.rssi} dBm${w.open ? ', open' : ''}</span></button>`)
        .join('');
      return;
    }
    await new Promise((r) => setTimeout(r, 700));
  }
  say(msg, 'no results (try again)', 'bad');
}
$('wifiScan').onclick = () => wifiScan();
$('wifiNetworks').addEventListener('click', (/** @type {MouseEvent} */ e) => {
  const b = /** @type {HTMLElement} */ (e.target).closest('button');
  if (!b) return;
  netForm.wifiSsid.value = b.dataset.ssid;
  netForm.wifiPassword.focus();
});

// ---------------------------------------------------------------- DMX settings
const dmxForm = $('dmxForm');

function dmxHint() {
  const off = dmxForm.protocol.value === '2';
  dmxForm.querySelectorAll('[name=mode],[name=universe],[name=address]').forEach(
    (/** @type {HTMLInputElement} */ i) => (i.disabled = off));
  if (off) {
    $('dmxHint').textContent = 'No DMX input: the lamp runs its own playlist and listens to its knob only.' +
      (isWifi ? ' With DMX on, a knob turn still works; DMX takes over again with its next change.' : '');
    return;
  }
  const sacn = dmxForm.protocol.value === '0';
  const pixels = dmxForm.mode.value === '1';
  const u = +dmxForm.universe.value, a = +dmxForm.address.value;
  dmxForm.universe.min = sacn ? 1 : 0;
  dmxForm.universe.max = (sacn ? 63999 : 32767) - (pixels ? 1 : 0);
  dmxForm.address.max = pixels ? 512 : 503;
  let hint = sacn
    ? 'sACN universes start at 1. The lamp joins the multicast group of each universe it uses, so a switch with ' +
      'IGMP snooping sends it only those; unicast to the lamp works too.'
    : 'Art-Net universe 0 is "universe 1" in QLC+ and many desks. Art-Net senders often broadcast to every device ' +
      'on the network: sACN is lighter on a shared network.';
  if (isWifi) hint += ' A knob turn still works; DMX takes over again with its next change.';
  hint += pixels
    ? ` Pixel mode: universe ${u} carries the dimmer (address ${a}) and the first pixels, universe ${u + 1} the rest.`
    : ` Profile 1 uses channels ${a}-${a + 9}.`;
  $('dmxHint').textContent = hint;
}
dmxForm.addEventListener('input', dmxHint);
dmxForm.addEventListener('submit', async (/** @type {Event} */ e) => {
  e.preventDefault();
  const body = new URLSearchParams(/** @type {any} */ (new FormData(dmxForm)));
  if (await post('api/settings/dmx', body, $('dmxMsg'))) waitForLamp($('dmxMsg'));
});

// ---------------------------------------------------------------- network settings
const netForm = $('netForm');
const STATIC_FIELDS = ['ip', 'subnet', 'gateway', 'dns1', 'dns2'];

function staticFieldsEnabled() {
  netForm.querySelectorAll('#staticFields input').forEach((/** @type {HTMLInputElement} */ i) => {
    i.disabled = netForm.dhcp.checked;
  });
}
netForm.dhcp.addEventListener('change', staticFieldsEnabled);

netForm.addEventListener('submit', async (/** @type {Event} */ e) => {
  e.preventDefault();
  const dhcp = netForm.dhcp.checked;
  if (!dhcp) {
    const problem = staticAddressWarning(netForm.ip.value, netForm.subnet.value, netForm.gateway.value);
    if (problem && !confirm(problem + '\n\nSave anyway?')) return;
  }
  const body = new URLSearchParams(/** @type {any} */ (new FormData(netForm))); // disabled fields aren't in it
  body.set('dhcp', dhcp ? '1' : '0');
  const msg = $('netMsg');
  if (!(await post('api/settings/network', body, msg))) return;

  // The lamp may come back at another address
  const name = (netForm.hostname.value || $('autoName').textContent) + '.local';
  const where = dhcp ? name : netForm.ip.value;
  const link = (/** @type {string} */ host) =>
    `<a href="http://${esc(host)}/#network" style="color:var(--accent)">http://${esc(host)}/</a>`;
  msg.innerHTML = `saved, restarting… then at ${link(where)}` + (dhcp ? '' : ` or ${link(name)}`);
  if (location.hostname === where || location.hostname === name) waitForLamp(msg);
});

/** "192.168.1.50" -> number, or null. @param {string} text */
function ipNumber(text) {
  const parts = text.trim().split('.');
  if (parts.length !== 4 || parts.some((p) => !/^\d{1,3}$/.test(p) || +p > 255)) return null;
  return parts.reduce((n, p) => n * 256 + +p, 0);
}

/** A warning if the static address would take the lamp off the network it is on now, else ''.
 *  Only then: a warning on every save gets clicked away without reading.
 *  @param {string} ip @param {string} subnet @param {string} gateway */
function staticAddressWarning(ip, subnet, gateway) {
  const net = lastStatus && lastStatus.network;
  const newIp = ipNumber(ip), newMask = ipNumber(subnet);
  const nowIp = net && net.ip ? ipNumber(net.ip) : null, nowMask = net && net.subnet ? ipNumber(net.subnet) : null;
  if (newIp === null || newMask === null || nowIp === null || nowMask === null) return ''; // the lamp checks the format
  const block = (/** @type {number} */ a, /** @type {number} */ m) => a - (a % (2 ** 32 - m));
  if (block(newIp, nowMask) !== block(nowIp, nowMask) || block(nowIp, newMask) !== block(newIp, newMask))
    return `${ip} / ${subnet} is not on the network the lamp is on now (${net.ip} / ${net.subnet}).\n\n` +
      'After the restart this computer can\'t reach the lamp until it is on the new network, or through the ' +
      (isWifi ? 'setup access point.' : 'setup access point (lamp powered, network data unplugged, 10 seconds).');
  const gw = ipNumber(gateway);
  if (gw !== null && gw !== 0 && block(gw, newMask) !== block(newIp, newMask))
    return `The gateway ${gateway} is outside ${ip} / ${subnet}.`;
  return '';
}

async function loadSettings() {
  const j = await (await fetch('api/settings', { cache: 'no-store' })).json();
  const d = j.dmx, n = j.network;
  const wifi = 'wifiSsid' in n;
  setEdition(wifi);
  dmxForm.protocol.value = d.protocol;
  dmxForm.mode.value = d.mode;
  dmxForm.universe.value = d.universe;
  dmxForm.address.value = d.address;
  dmxHint();

  if (wifi) {
    netForm.wifiSsid.value = n.wifiSsid;
    netForm.wifiPassword.placeholder = n.wifiPasswordSet ? 'unchanged' : 'none';
    if (!n.wifiSsid) wifiScan(false); // no network yet (on the setup access point): show the choice
  }
  netForm.hostname.value = n.hostname;
  netForm.hostname.placeholder = n.hostname ? '' : n.hostnameNow;
  $('autoName').textContent = n.hostname ? (wifi ? 'uzumaru-XXXX' : 'uzumaru-show-XXXX') : n.hostnameNow;
  netForm.dhcp.checked = n.dhcp;
  for (const k of STATIC_FIELDS) netForm[k].value = n[k];
  staticFieldsEnabled();
  netForm.apSsid.value = n.apSsid;
  netForm.apSsid.placeholder = n.hostnameNow;
  $('apDefault').textContent = n.apPasswordIsDefault ? `The password is still the default, ${n.apPasswordDefault}.` : '';
}

// ---------------------------------------------------------------- log
/** @type {WebSocket | null} */
let logSocket = null;

function clockStamp() {
  const d = new Date();
  return d.toTimeString().slice(0, 8) + '.' + String(d.getMilliseconds()).padStart(3, '0');
}

// The lamp first sends its last 60 lines, then "--- live ---"; live lines get this computer's clock.
function logConnect() {
  if (logSocket) return;
  const log = $('logLines'), state = $('logState');
  const ws = (logSocket = new WebSocket(LOG_SOCKET));
  let live = false, openedAt = Date.now();
  ws.onopen = () => {
    state.textContent = 'live';
    live = false;
    openedAt = Date.now();
  };
  ws.onclose = () => {
    state.textContent = 'disconnected, retrying…';
    logSocket = null;
    setTimeout(logConnect, 2000);
  };
  ws.onmessage = (e) => {
    live = live || Date.now() - openedAt > 1000;
    if (e.data === '--- live ---') {
      live = true;
      log.append('------------ live from here ------------\n');
      return;
    }
    log.append((live ? clockStamp() : '(earlier)   ') + '  ' + e.data + '\n');
    if (log.childNodes.length > 3000) log.firstChild.remove();
    if ($('follow').checked) log.scrollTop = log.scrollHeight;
  };
}
$('logClear').onclick = () => ($('logLines').textContent = '');

// ---------------------------------------------------------------- system
$('restart').onclick = async () => {
  if (confirm('Restart the lamp?') && (await post('api/restart', null, $('sysMsg')))) waitForLamp($('sysMsg'));
};
$('factory').onclick = async () => {
  if (!confirm('Erase the DMX and network settings and restart? The lamp comes back with DHCP and its automatic name.'))
    return;
  if (await post('api/factory-reset', null, $('sysMsg')))
    say($('sysMsg'), 'erased, restarting… then at its automatic name, by DHCP', 'ok');
};

showTab();
refresh();
loadSettings().catch(() => {});
