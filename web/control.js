// @ts-check
// The Control tab (from docs/design/control-page/prototype.html): the lamp with its brightness and speed arcs
// (tap the centre for off/on), the pattern list with previews, palettes, colour tint, towards white and the
// crossfade time. Served by the lamp at /control.js (gzipped, like the rest of the page: tools/web_files.py).
//
// It talks to the lamp over the websocket /ws (src/web_control.cpp) and reads /api/patterns, /api/palettes and
// /thumbs.json (one rendered frame per pattern, from the lamp). The animated previews are the public pattern
// preview's clips on costyn.github.io, when the browser is online; otherwise each pattern's frame stands still.
'use strict';

// ---------------------------------------------------------------- the connection to the lamp
// One websocket per page (/ws, src/web_control.cpp), shared by the built-in tab and the full app:
// changes go out as JSON ({"bri": 120}), the lamp sends {"type": "state", ...} whenever anything
// changes (here, on another page, the knob, DMX, the playlist) and every 5 s. Reconnects by itself.
// tools/web_dev.py sets window.LAMP_CONTROL_WS to reach a lamp from a local page.
const uzumaruLink = (() => {
  const url = /** @type {any} */ (window).LAMP_CONTROL_WS || `ws://${location.host}/ws`;
  /** The lamp's state, with this page's latest changes. @type {any} */
  const state = {};
  /** When each field was last changed here: the lamp's echoes of older values don't undo a drag. @type {Record<string, number>} */
  const held = {};
  /** @type {Array<() => void>} */ const listeners = [];
  /** @type {WebSocket | null} */ let ws = null;
  /** @type {Record<string, unknown>} */ let pending = {};
  let open = false, started = false, timer = 0, downSince = Date.now(), lastHeard = 0, nextAt = 0;
  /** @type {(v?: unknown) => void} */ let gotFirst = () => {};
  const first = new Promise((r) => (gotFirst = r));
  const emit = () => listeners.forEach((f) => f());

  function connect() {
    const socket = (ws = new WebSocket(url));
    socket.onopen = () => {
      open = true;
      flush();
    };
    socket.onclose = () => {
      if (open) downSince = Date.now();
      open = false;
      ws = null;
      emit();
      setTimeout(connect, 1500);
    };
    socket.onmessage = (e) => {
      let m;
      try {
        m = JSON.parse(e.data);
      } catch (err) {
        return;
      }
      if (m.type !== 'state') return;
      const now = Date.now();
      lastHeard = now;
      for (const k in m) if (k !== 'type' && !(held[k] && now - held[k] < 800)) state[k] = m[k];
      if ('next' in m) nextAt = now + m.next * 1000;
      gotFirst();
      emit();
    };
  }
  // At most one message per 50 ms: a drag changes a value many times a second
  function flush() {
    timer = 0;
    if (!open || !ws || !Object.keys(pending).length) return;
    ws.send(JSON.stringify(pending));
    pending = {};
  }
  setInterval(emit, 1000); // the countdown, and noticing a lamp that went away

  return {
    state,
    /** Connect (once); resolves with the first state. */
    start() {
      if (!started) {
        started = true;
        connect();
      }
      return first;
    },
    /** Change some fields: here at once, on the lamp a moment later. @param {Record<string, unknown>} patch */
    send(patch) {
      const now = Date.now();
      for (const k in patch) {
        state[k] = patch[k];
        held[k] = now;
        pending[k] = patch[k];
      }
      if ('autoplay' in patch) nextAt = now + 123000;
      if (!timer) timer = setTimeout(flush, 50);
      emit();
    },
    /** Called after every state message, local change, and once a second. @param {() => void} f */
    on(f) {
      listeners.push(f);
    },
    /** The lamp has not been reachable for a while. */
    gone: () => !open && Date.now() - downSince > 2500,
    lastHeard: () => lastHeard,
    /** Seconds until autoplay changes the pattern. */
    next: () => Math.max(0, Math.ceil((nextAt - Date.now()) / 1000)),
  };
})();
/** @type {any} */ (window).uzumaruLink = uzumaruLink;

(() => {
  const GA = 2.39996323, TAU = Math.PI * 2;

  const CSS = `
.uzc{--bg:#0b0c0f;--card:#121419;--line:#1d1f24;--line2:#2a2721;--ink:#d8d6d1;--mute:#a39c91;--faint:#6d675e;
  --amber:#e6a761;--cyan:#7fcbd3;--ok:#6fc28f;--bad:#df716d;--dmx:#b7a6e0;container-type:inline-size;
  color:var(--ink);-webkit-tap-highlight-color:transparent;margin:-8px -8px 0}
.uzc button{font:inherit;color:inherit;background:none;border:0;cursor:pointer;padding:0;border-radius:0;display:inline-block}
.uzc .banner{display:flex;gap:12px;align-items:flex-start;margin:0 8px 8px;padding:12px 14px;border-radius:16px;background:var(--card);border:1px solid #3a3731}
.uzc .banner[hidden]{display:none}
.uzc .banner i{flex:none;width:10px;height:10px;border-radius:50%;margin-top:5px;background:var(--dmx);box-shadow:0 0 10px var(--dmx)}
.uzc .banner.bad{border-color:#5a3633}.uzc .banner.bad i{background:var(--bad);box-shadow:none}
.uzc .banner b{display:block;font-weight:400;font-size:14px}.uzc .banner span{display:block;font-size:12px;color:var(--mute);text-wrap:pretty}
.uzc .layout{display:grid;grid-template-columns:minmax(0,1fr)}
.uzc .stage{display:flex;justify-content:center;padding:6px 10px 0}
.uzc .petals{position:relative;width:100%;max-width:340px;aspect-ratio:340/300}
.uzc .petals canvas{position:absolute;inset:0;width:100%;height:100%;touch-action:none;cursor:grab}
.uzc .lab{position:absolute;top:8px;display:flex;flex-direction:column;pointer-events:none}
.uzc .lab.l{left:4px}.uzc .lab.r{right:4px;align-items:flex-end}
.uzc .k{font-size:10px;letter-spacing:.14em;text-transform:uppercase;color:var(--mute)}
.uzc .lab b{font-size:20px;font-weight:300;font-variant-numeric:tabular-nums}
.uzc .lab.l b{color:var(--amber)}.uzc .lab.r b{color:var(--cyan)}
.uzc .lab em{font-style:normal;font-size:11px;color:var(--dmx);margin-top:-2px}
.uzc .lab b.off{color:var(--faint)}.uzc .lab em.off{color:var(--mute)}
.uzc .hint{position:absolute;bottom:6px;font-size:11px;color:var(--faint);pointer-events:none}
.uzc .hint.l{left:4px}.uzc .hint.r{right:4px}
.uzc .offhint{position:absolute;left:0;right:0;top:46%;text-align:center;font-size:12px;letter-spacing:.14em;text-transform:uppercase;color:var(--mute);pointer-events:none}
.uzc .offhint[hidden]{display:none}
.uzc .now{display:flex;align-items:center;gap:12px;padding:12px 8px 6px;border-top:1px solid var(--line);margin-top:8px}
.uzc .now>div{flex:1;min-width:0;display:flex;flex-direction:column}
.uzc .now b{font-weight:400;font-size:18px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.uzc .now b s{text-decoration:none;color:var(--faint)}
.uzc .now span{font-size:12px;color:var(--mute);font-variant-numeric:tabular-nums}
.uzc .now span.desk{color:var(--dmx)}
.uzc .chip{flex:none;display:flex;align-items:center;gap:8px;min-height:40px;padding:0 14px;border-radius:20px;border:1px solid var(--line2);color:var(--mute);font-size:13px}
.uzc .chip:before{content:"";width:8px;height:8px;border-radius:50%;background:currentColor}
.uzc .chip.on{border-color:var(--amber);color:var(--amber)}
.uzc .pats{display:flex;gap:10px;overflow-x:auto;padding:8px;scrollbar-width:none}
.uzc .pat{flex:none;display:flex;flex-direction:column;align-items:center;gap:5px;width:70px;color:var(--mute);font-size:11px}
.uzc .pat canvas{width:64px;height:64px;border-radius:50%;box-shadow:0 0 0 2px var(--bg),0 0 0 3.5px transparent;transition:box-shadow .2s}
.uzc .pat span{max-width:70px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.uzc .pat.on{color:var(--ink)}.uzc .pat.on canvas{box-shadow:0 0 0 2px var(--bg),0 0 0 3.5px var(--amber)}
.uzc .row{display:flex;align-items:center;gap:12px;padding:12px 8px 6px}
.uzc .row>div{flex:1;min-width:0;display:flex;align-items:baseline;gap:10px;flex-wrap:wrap}
.uzc .row b{font-weight:400;font-size:14px}
.uzc .row span:not(.k){font-size:12px;color:var(--mute)}
.uzc .pals.own{opacity:.3;filter:grayscale(1);pointer-events:none;transition:opacity .3s,filter .3s}
.uzc .pals{display:flex;gap:8px;overflow-x:auto;padding:4px 8px 10px;scrollbar-width:none}
.uzc .pal{flex:none;width:58px;height:44px;border-radius:10px;border:1.5px solid #23252b;background:var(--card);display:flex;flex-direction:column;justify-content:center;align-items:center;gap:5px;color:var(--mute);font-size:10px;overflow:hidden;white-space:nowrap}
.uzc .pal i{width:44px;height:10px;border-radius:5px}
.uzc .pal.on{border-color:var(--amber)}
.uzc details.more{margin:8px 8px 0;border-top:1px solid var(--line)}
.uzc details.more summary{list-style:none;display:flex;align-items:center;padding:14px 0;cursor:pointer;color:inherit}
.uzc details.more summary::-webkit-details-marker{display:none}
.uzc details.more summary:after{content:"show";margin-left:auto;font-size:12px;color:var(--mute)}
.uzc details.more[open] summary:after{content:"hide"}
.uzc .mbody{display:flex;flex-direction:column;gap:6px;padding-bottom:12px}
.uzc .lr{display:flex;justify-content:space-between;font-size:13px}.uzc .lr span{color:var(--mute);font-variant-numeric:tabular-nums}
.uzc .hues{display:flex;justify-content:space-between;gap:4px}
.uzc .hue{width:26px;height:26px;border-radius:50%;box-shadow:0 0 0 2px var(--bg),0 0 0 3.5px transparent}
.uzc .hue.on{box-shadow:0 0 0 2px var(--bg),0 0 0 3.5px var(--ink)}
.uzc .sl{width:100%;height:40px;touch-action:none;cursor:ew-resize;display:block}
.uzc .xf{display:flex;gap:6px}.uzc .xf button{flex:1;min-height:36px;border-radius:18px;border:1px solid var(--line2);color:var(--mute);font-size:12px}
.uzc .xf button.on{border-color:var(--amber);color:var(--amber);background:var(--card)}
.uzc.gone .petals canvas,.uzc.gone .side{pointer-events:none}.uzc.gone .side{opacity:.35}.uzc.gone .lab b{color:#5e5c59}
@container (min-width:680px){
 .uzc .layout{grid-template-columns:minmax(0,1.05fr) minmax(0,1fr);gap:28px;padding:8px 8px 0}
 .uzc .stage{position:sticky;top:12px;align-self:start;padding-top:24px}
 .uzc .petals{max-width:500px}
 .uzc .lab b{font-size:24px}
 .uzc .now{border-top:0;margin-top:0;padding-top:20px}
 .uzc .pats{display:grid;grid-template-columns:repeat(auto-fill,minmax(78px,1fr));max-height:360px;overflow-y:auto;scrollbar-width:thin;scrollbar-color:#2a2721 transparent}
 .uzc .pat{width:auto}
 .uzc .pals{flex-wrap:wrap}
}`;

  const HTML = `
<div class="banner" id="uz-banner" hidden><i></i><div><b id="uz-bTitle"></b><span id="uz-bText"></span></div></div>
<div class="layout">
  <div class="stage">
    <div class="petals">
      <canvas id="uz-petals" aria-label="Lamp. Drag the left arc for brightness, the right arc for speed, tap the centre to switch on or off."></canvas>
      <div class="lab l"><span class="k">Light</span><b id="uz-vBri">–</b><em id="uz-dBri"></em></div>
      <div class="lab r"><span class="k">Speed</span><b id="uz-vSpd">–</b><em id="uz-dSpd"></em></div>
      <div class="hint l">dim ↓</div><div class="hint r">↓ reverse</div>
      <div class="offhint" id="uz-offHint" hidden>off · tap to light</div>
    </div>
  </div>
  <div class="side">
    <div class="now"><div><b id="uz-patName">–</b><span id="uz-patStatus"></span></div><button type="button" class="chip" id="uz-auto">Autoplay</button></div>
    <div class="pats" id="uz-pats"></div>
    <div class="row"><div><span class="k">Palette</span><b id="uz-palName"></b><span id="uz-palStatus"></span></div><button type="button" class="chip" id="uz-palAuto">Autoplay</button></div>
    <div class="pals" id="uz-pals"></div>
    <details class="more">
      <summary><span class="k">Colour &amp; fade</span></summary>
      <div class="mbody">
        <div class="lr">Tint<span id="uz-vTint"></span></div>
        <div class="hues" id="uz-hues"></div>
        <canvas class="sl" id="uz-slTint"></canvas>
        <div class="lr" style="margin-top:4px">Towards white<span id="uz-vDesat"></span></div>
        <canvas class="sl" id="uz-slDesat"></canvas>
        <div class="lr" style="margin-top:6px">Pattern change takes</div>
        <div class="xf" id="uz-xf"></div>
      </div>
    </details>
  </div>
</div>`;

  /** @param {HTMLElement} root the element to fill (in the lamp page's Control tab) */
  async function mount(root) {
    /** @param {string} id @returns {any} */
    const $ = (id) => document.getElementById('uz-' + id);

    // ---------------------------------------------------------------- the lamp
    /** The page's connection to the lamp (web/control.js). @type {any} */
    const link = /** @type {any} */ (window).uzumaruLink;
    /** @param {string} what */
    const get = (what) =>
      fetch('api/' + what, { cache: 'no-store' }).then((r) => {
        if (!r.ok) throw new Error(String(r.status));
        return r.json();
      });
    // Load first: if the lamp doesn't answer, mount() fails and the page keeps its built-in tab
    const timeout = new Promise((_, no) => setTimeout(() => no(new Error('timeout')), 6000));
    /** @type {[string[], Array<{name: string, stops: number[][]}>]} */
    const [P, L] = await Promise.all([get('patterns'), get('palettes'), Promise.race([link.start(), timeout])]);
    /** @type {any} */ const S = link.state;

    const style = document.createElement('style');
    style.textContent = CSS;
    document.head.append(style);
    root.classList.add('uzc');
    root.innerHTML = HTML;

    // ---------------------------------------------------------------- drawing helpers
    /** @param {number[][]} stops @param {number} x */
    function pc(stops, x) {
      x = (((x % 1) + 1) % 1) * 255;
      let i = 0;
      while (i < stops.length - 2 && x > stops[i + 1][0]) i++;
      const a = stops[i], b = stops[i + 1] || a, f = Math.min(1, Math.max(0, (x - a[0]) / (b[0] - a[0] || 1)));
      return [a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f, a[3] + (b[3] - a[3]) * f];
    }
    /** @param {number[][]} stops */
    const gradCss = (stops) =>
      'linear-gradient(90deg,' + stops.map((q) => `rgb(${q[1]},${q[2]},${q[3]}) ${(q[0] / 2.55).toFixed(0)}%`).join(',') + ')';
    /** A few palettes keep their source names in the firmware: "es_ocean_breeze_068_gp" -> "Ocean breeze".
     *  @param {string} name */
    const paletteName = (name) => {
      if (!/_gp$/.test(name)) return name;
      const w = name.replace(/_gp$/, '').replace(/^es_/, '').replace(/_\d+$/, '').replace(/_/g, ' ').toLowerCase();
      return w.charAt(0).toUpperCase() + w.slice(1);
    };
    /** @param {number} n */
    const hash = (n) => {
      const s = Math.sin(n * 127.1) * 43758.5;
      return s - Math.floor(s);
    };
    /** @param {number} h */
    const hueRgb = (h) => {
      const f = (/** @type {number} */ n) => {
        const k = (n + h / 30) % 12;
        return 255 * (0.62 - 0.38 * Math.max(-1, Math.min(k - 3, 9 - k, 1)));
      };
      return [f(0), f(8), f(4)];
    };

    /** Approximate looks for previews; not the lamp's real output. (seed, angle, radius, time) -> [brightness, palette position]
     *  @type {Record<string, (n: number, a: number, r: number, t: number) => number[]>} */
    const LOOK = {
      uzu: (n, a, r, t) => { const v = 0.5 + 0.5 * Math.sin(2 * a - r * 16 + t * 3); return [v * v, r * 0.5 + t * 0.04]; },
      para: (n, a, r, t) => [Math.pow(0.5 + 0.5 * Math.cos(TAU * ((n % 21) / 21 - t * 0.25)), 6) * 0.9 + 0.1, ((n % 34) / 34) * 0.3 + t * 0.02],
      bloom: (n, a, r, t) => { const c = t * 0.12, fr = c % 1.15, g = Math.floor(c); return [r < fr ? 1 - Math.min(0.6, (fr - r) * 1.2) : 0.07, r * 0.25 + (r < fr ? g : g - 1) * 0.37]; },
      run: (n, a, r, t) => [Math.pow(0.5 + 0.5 * Math.cos(TAU * (r * 3 - t * 0.5 + (n % 13) / 13)), 8) * 0.9 + 0.08, (n % 13) / 13],
      rip: (n, a, r, t) => [Math.pow(0.5 + 0.5 * Math.sin(r * 22 - t * 4), 3) * 0.9 + 0.06, r * 0.4 + t * 0.03],
      vor: (n, a, r, t) => [0.5 + 0.5 * Math.sin(a * 3 + r * 10 - t * 2), r * 0.7 - t * 0.05],
      wheel: (n, a, r, t) => [0.85, a / TAU + t * 0.05],
      paci: (n, a, r, t) => { const v = 0.45 + 0.3 * Math.sin(r * 9 + t * 1.3 + Math.cos(a)) + 0.25 * Math.sin(Math.sin(a) * 3 - t * 0.7); return [Math.max(0.05, Math.min(1, v)), 0.3 + 0.2 * Math.sin(r * 4 - t * 0.4)]; },
      twk: (n, a, r, t) => { const h = hash(n); return [Math.pow(Math.max(0, Math.sin(t * (0.5 + h) + h * 40)), 14) * 0.95 + 0.06, h * 0.5 + 0.2]; },
    };
    const LOOKS = Object.keys(LOOK);
    /** @type {Record<string, string>} */
    const LOOK_OF = { Uzumaki: 'uzu', Parastichy: 'para', Bloom: 'bloom', SeedRunners: 'run', Ripples: 'rip', Vortex: 'vor',
      ColorWheel: 'wheel', Pacifica: 'paci', SoftTwinkles: 'twk' };
    /** @param {number} k */
    const lookFor = (k) => LOOK[LOOK_OF[P[k]] || LOOKS[k % LOOKS.length]];
    const SEEDS = Array.from({ length: 256 }, (_, n) => {
      const a = n * GA, r = Math.sqrt(n + 0.5) / 16;
      return { n, a: Math.atan2(Math.sin(a), Math.cos(a)), r, c: Math.cos(a) * r, s: Math.sin(a) * r };
    });
    /** @param {CanvasRenderingContext2D} ctx @param {number} x @param {number} y @param {number} r @param {string} c */
    const dot = (ctx, x, y, r, c) => { ctx.fillStyle = c; ctx.beginPath(); ctx.arc(x, y, r, 0, TAU); ctx.fill(); };
    /** @param {CanvasRenderingContext2D} ctx @param {number} x @param {number} y @param {number} r @param {string} c */
    /** How bright the preview draws the lamp at brightness 1-250. The eye sees LED light on a curve (the lamp
     *  at 30 % already looks bright, it drops off below 10 %; DMX dims with the inverse, dimmerCurve()), so a
     *  linear scale made the preview far too dark. @param {any} o state */
    const shown = (o) => (o.power === false ? 0.035 : Math.max(0.08, Math.pow(o.bri / 250, 0.45)));
    /** A soft glow: a radial gradient from `alpha` at the centre to nothing at radius r.
     *  @param {CanvasRenderingContext2D} ctx @param {number} x @param {number} y @param {number} r @param {string} rgb "r,g,b" @param {number} alpha */
    const glow = (ctx, x, y, r, rgb, alpha) => {
      const g = ctx.createRadialGradient(x, y, 0, x, y, r);
      g.addColorStop(0, `rgba(${rgb},${alpha})`);
      g.addColorStop(0.45, `rgba(${rgb},${alpha * 0.45})`);
      g.addColorStop(1, `rgba(${rgb},0)`);
      ctx.fillStyle = g;
      ctx.beginPath(); ctx.arc(x, y, r, 0, TAU); ctx.fill();
    };
    const ring = (ctx, x, y, r, c, w = 1.5) => { ctx.strokeStyle = c; ctx.lineWidth = w; ctx.beginPath(); ctx.arc(x, y, r, 0, TAU); ctx.stroke(); };

    /** @param {CanvasRenderingContext2D} ctx @param {number} cx @param {number} cy @param {number} R @param {any} o @param {number} t @param {boolean} glow */
    function lamp(ctx, cx, cy, R, o, t, glow) {
      const f = lookFor(o.pat);
      const bf = shown(o), ta = (o.tint || 0) / 100, de = (o.desat || 0) / 100;
      const tc = ta ? hueRgb(o.hue) : null;
      ctx.globalCompositeOperation = 'lighter';
      for (const q of SEEDS) {
        let [v, pos] = f(q.n, q.a, q.r, t), c = pc(o.stops, pos);
        if (tc) { const l = Math.max(c[0], c[1], c[2]) / 255; c = c.map((x, j) => x + (tc[j] * l - x) * ta); }
        if (de) c = c.map((x) => x + (255 - x) * de * 0.85);
        const k = (0.06 + 0.94 * v) * bf, x = cx + q.c * R, y = cy + q.s * R, rad = R * (0.028 + 0.018 * q.r);
        if (glow) {
          ctx.fillStyle = `rgba(${c[0] | 0},${c[1] | 0},${c[2] | 0},${(0.16 * k).toFixed(3)})`;
          ctx.beginPath(); ctx.arc(x, y, rad * 2.6, 0, TAU); ctx.fill();
        }
        ctx.fillStyle = `rgb(${(c[0] * k + 18 * (1 - k)) | 0},${(c[1] * k + 16 * (1 - k)) | 0},${(c[2] * k + 14 * (1 - k)) | 0})`;
        ctx.beginPath(); ctx.arc(x, y, rad, 0, TAU); ctx.fill();
      }
      ctx.globalCompositeOperation = 'source-over';
    }
    /** The two arcs: brightness left, speed right. @param {CanvasRenderingContext2D} ctx @param {number} bri @param {number} spd @param {string} look */
    function petalSeeds(ctx, bri, spd, look, spdOff = false) {
      const N = 31, R = 128, bf = (bri - 1) / 249, sv = spd / 0.4, dim = look !== 'live';
      const cA = look === 'gone' ? '#3a3731' : '#e6a761', cS = look === 'gone' ? '#3a3731' : '#7fcbd3';
      for (let i = 0; i < N; i++) {
        const u = i / (N - 1), sz = 1.4 + 4.6 * Math.sin(Math.PI * u);
        let a = ((110 + 140 * u) * Math.PI) / 180, x = 170 + R * Math.cos(a), y = 150 + R * Math.sin(a), lit = u <= bf && look !== 'off';
        if (lit && !dim) glow(ctx, x, y, sz * 3.2, '230,167,97', 0.5);
        dot(ctx, x, y, sz, lit || (look === 'off' && u <= bf) ? (look === 'off' ? '#5a4632' : cA) : '#24221d');
      }
      // Speed: from both ends towards the middle, so the 0.00 seed is drawn last, on top of its neighbours.
      for (let k = 0; k < N; k++) {
        const i = k & 1 ? N - 1 - (k >> 1) : k >> 1, u = i / (N - 1), sz = 1.4 + 4.6 * Math.sin(Math.PI * u);
        const s = -70 + 140 * u, a = (s * Math.PI) / 180, x = 170 + R * Math.cos(a), y = 150 + R * Math.sin(a);
        const pv = -s / 70;
        const lit = !spdOff && (sv >= 0 ? pv >= 0 && pv <= sv + 0.001 : pv <= 0 && pv >= sv - 0.001);
        if (lit && !dim) glow(ctx, x, y, sz * 3.2, '127,203,211', 0.5);
        dot(ctx, x, y, sz, lit ? cS : '#24221d');
      }
      if (look === 'gone') return;
      let a = ((110 + 140 * bf) * Math.PI) / 180;
      ring(ctx, 170 + R * Math.cos(a), 150 + R * Math.sin(a), 11, look === 'off' ? '#7a6248' : cA, 2);
      if (spdOff) return;
      a = (-sv * 70 * Math.PI) / 180;
      ring(ctx, 170 + R * Math.cos(a), 150 + R * Math.sin(a), 11, cS, 2);
    }

    // ---------------------------------------------------------------- real renders
    // Every pattern rendered by the desktop renderer from the firmware's own code, in the Sunset palette (so not
    // this lamp's colours): thumbs.json from the lamp (one frame per pattern, the LED positions, the clips' frame
    // rate and speed; tools/preview/make_preview.py thumbs), and the animations from the public pattern preview
    // (clips/<name>.dat: gzip, frames of 256 RGB triplets in physical LED order; tools/preview/publish.sh). Without
    // internet or a clip, the pattern's frame stands still; without a frame, the approximate look above.
    const PREVIEW = /** @type {any} */ (window).UZUMARU_PREVIEW_BASE || 'https://costyn.github.io/uzumaru/preview/';
    /** @type {{fps: number, speed: number, seeds: Array<{c: number, s: number, r: number}>} | null} */
    let real = null;
    /** @type {Record<string, Uint8Array>} */ const thumbs = {};
    /** The patterns that ignore the palette (thumbs.json): the palettes are greyed out while one plays */
    let ownColours = new Set();
    /** The patterns that ignore the speed (thumbs.json): the speed arc is greyed out while one plays */
    let fixedSpeed = new Set();
    /** name -> the clip's frames, null while loading or if there is none. @type {Map<string, Uint8Array | null>} */
    const clips = new Map();
    /** LED light to screen brightness, as the preview page does */
    const LUT = Array.from({ length: 256 }, (_, v) => 255 * Math.pow(v / 255, 1 / 2.2));
    /** @param {string} name */
    function clipFor(name) {
      if (!clips.has(name)) {
        clips.set(name, null);
        fetch(PREVIEW + 'clips/' + encodeURIComponent(name) + '.dat')
          .then((r) => {
            if (!r.ok || !r.body) throw new Error(String(r.status));
            return new Response(r.body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
          })
          .then((b) => clips.set(name, new Uint8Array(b)))
          .catch(() => {});
      }
      return clips.get(name) || null;
    }
    fetch('thumbs.json')
      .then((r) => r.json())
      .then((t) => {
        const far = Math.max(...t.x.map((/** @type {number} */ x, /** @type {number} */ i) => Math.hypot(x - 128, t.y[i] - 128)));
        real = {
          fps: t.fps,
          speed: t.speed,
          seeds: t.x.map((/** @type {number} */ x, /** @type {number} */ i) => {
            const dx = (x - 128) / far, dy = (t.y[i] - 128) / far;
            return { c: dx, s: dy, r: Math.hypot(dx, dy) };
          }),
        };
        ownColours = new Set(t.ownColours || []);
        fixedSpeed = new Set(t.fixedSpeed || []);
        for (const name in t.frames) thumbs[name] = Uint8Array.from(atob(t.frames[name]), (ch) => ch.charCodeAt(0));
        drawThumbs();
      })
      .catch(() => {});

    /** One frame of LED values as the lamp would show it: brightness, then the colour override as the firmware
     *  applies it (color_override.cpp).
     *  @param {CanvasRenderingContext2D} ctx @param {number} cx @param {number} cy @param {number} R
     *  @param {Uint8Array} frame @param {number} at frame index @param {any} o state @param {boolean} glow */
    function drawReal(ctx, cx, cy, R, frame, at, o, glow) {
      if (!real) return;
      const bf = shown(o);
      const amount = (o.tint || 0) / 100, de = (o.desat || 0) / 100, tc = amount ? hueRgb(o.hue) : null;
      const base = at * 768;
      ctx.globalCompositeOperation = 'lighter';
      real.seeds.forEach((q, i) => {
        let c = [frame[base + i * 3], frame[base + i * 3 + 1], frame[base + i * 3 + 2]];
        if (tc) { const m = Math.max(c[0], c[1], c[2]) / 255; c = c.map((v, j) => v + (tc[j] * m - v) * amount); }
        if (de) { const m = Math.max(c[0], c[1], c[2]); c = c.map((v) => v + (m - v) * de); }
        const d = c.map((v) => LUT[Math.min(255, Math.round(v))] * bf), x = cx + q.c * R, y = cy + q.s * R;
        const rad = R * (0.028 + 0.018 * q.r), lit = Math.max(d[0], d[1], d[2]) / 255;
        if (glow && lit > 0.02) {
          ctx.fillStyle = `rgba(${d[0] | 0},${d[1] | 0},${d[2] | 0},${(0.18 * lit).toFixed(3)})`;
          ctx.beginPath(); ctx.arc(x, y, rad * 2.6, 0, TAU); ctx.fill();
        }
        ctx.fillStyle = `rgb(${(18 + d[0] * 0.93) | 0},${(16 + d[1] * 0.93) | 0},${(14 + d[2] * 0.93) | 0})`;
        ctx.beginPath(); ctx.arc(x, y, rad, 0, TAU); ctx.fill();
      });
      ctx.globalCompositeOperation = 'source-over';
    }

    // ---------------------------------------------------------------- state
    let T = 0;
    /** A pattern change in progress, for the status line. @type {{from: number, start: number} | null} */
    let xf = null;
    const HUES = [0, 25, 45, 60, 100, 150, 185, 210, 250, 300], XF = [0, 1, 2, 4, 7, 10];
    const gone = () => link.gone();
    /** @param {Record<string, unknown>} patch */
    const local = (patch) => link.send(patch);
    /** @param {number} from */
    function startXf(from) { if (S.xfade > 0 && from !== S.pat) xf = { from, start: performance.now() }; }
    const visible = () => !document.hidden && root.offsetParent !== null;
    // Every change, from here or from the lamp: show the crossfade when the pattern changes
    let shownPat = S.pat;
    link.on(() => {
      if (S.pat !== shownPat) {
        startXf(shownPat);
        shownPat = S.pat;
      }
      if (visible()) render();
    });
    /** @param {number} k */
    function pickPattern(k) {
      if (k !== S.pat) local({ pat: k, autoplay: false, power: true });
    }

    // ---------------------------------------------------------------- the lists
    function buildPatterns() {
      const box = $('pats'), d = Math.min(2, devicePixelRatio || 1);
      P.forEach((name, k) => {
        const b = document.createElement('button');
        b.type = 'button';
        b.className = 'pat';
        b.onclick = () => pickPattern(k);
        const c = document.createElement('canvas');
        c.width = c.height = 64 * d;
        const s = document.createElement('span');
        s.textContent = name;
        b.title = name;
        b.append(c, s);
        box.append(b);
      });
      drawThumbs();
    }
    // A real frame when thumbs.json has one, else the approximate look
    function drawThumbs() {
      const d = Math.min(2, devicePixelRatio || 1);
      [...$('pats').children].forEach((b, k) => {
        const c = /** @type {HTMLCanvasElement} */ (b.querySelector('canvas'));
        const ctx = /** @type {CanvasRenderingContext2D} */ (c.getContext('2d'));
        ctx.setTransform(d, 0, 0, d, 0, 0);
        ctx.clearRect(0, 0, 64, 64);
        dot(ctx, 32, 32, 32, '#121419');
        const t = thumbs[P[k]];
        if (t) drawReal(ctx, 32, 32, 28, t, 0, { bri: 250 }, false);
        else lamp(ctx, 32, 32, 28, { pat: k, stops: L[(k * 3) % L.length].stops, bri: 230 }, 3 + k * 0.7, false);
      });
    }
    function buildPalettes() {
      const box = $('pals');
      /** @param {string} label @param {string} grad @param {string} title @param {() => void} fn */
      const add = (label, grad, title, fn) => {
        const b = document.createElement('button');
        b.type = 'button';
        b.className = 'pal';
        b.title = title;
        b.innerHTML = `<i style="background:${grad}"></i>`;
        b.append(label);
        b.onclick = fn;
        box.append(b);
      };
      L.forEach((p, k) => {
        const name = paletteName(p.name);
        add(name.split(' ')[0], gradCss(p.stops), name, () => local({ pal: k, palAuto: false }));
      });
    }
    function buildMore() {
      HUES.forEach((h) => {
        const b = document.createElement('button');
        b.type = 'button';
        b.className = 'hue';
        b.style.background = `hsl(${h} 75% 58%)`;
        b.onclick = () => local({ hue: h, tint: S.tint || 60 });
        $('hues').append(b);
      });
      XF.forEach((v) => {
        const b = document.createElement('button');
        b.type = 'button';
        b.textContent = v ? v + ' s' : 'cut';
        b.onclick = () => local({ xfade: v });
        $('xf').append(b);
      });
    }

    // ---------------------------------------------------------------- canvases and dragging
    /** @param {HTMLCanvasElement} cv @param {number} w @param {number} h */
    function hiDpi(cv, w, h) {
      const r = cv.getBoundingClientRect(), d = devicePixelRatio || 1;
      if (!r.width) return null; // not shown (another tab, or "Colour & fade" closed)
      cv.width = Math.round(r.width * d);
      cv.height = Math.round(r.height * d);
      const ctx = /** @type {CanvasRenderingContext2D} */ (cv.getContext('2d'));
      ctx.setTransform((d * r.width) / w, 0, 0, (d * r.height) / h, 0, 0);
      return ctx;
    }
    /** @param {HTMLCanvasElement} cv @param {number} w @param {number} h
     *  @param {(p: {x: number, y: number}) => any} onDown @param {(p: {x: number, y: number}, st: any) => void} onMove
     *  @param {(st: any) => void} [onUp] */
    function draggable(cv, w, h, onDown, onMove, onUp) {
      const pos = (/** @type {PointerEvent} */ e) => {
        const b = cv.getBoundingClientRect();
        return { x: ((e.clientX - b.left) * w) / b.width, y: ((e.clientY - b.top) * h) / b.height };
      };
      /** @type {any} */ let st = null;
      cv.addEventListener('pointerdown', (e) => { cv.setPointerCapture(e.pointerId); st = onDown(pos(e)) || {}; });
      cv.addEventListener('pointermove', (e) => { if (st) onMove(pos(e), st); });
      const up = () => { if (st && onUp) onUp(st); st = null; };
      cv.addEventListener('pointerup', up);
      cv.addEventListener('pointercancel', up);
    }
    const clamp = (/** @type {number} */ v) => Math.max(0, Math.min(1, v));
    /** @type {CanvasRenderingContext2D | null} */ let pctx = null, tctx = null, dctx = null;
    function setupCanvases() {
      const petals = $('petals');
      /** @param {{x: number, y: number}} p @param {any} st */
      const move = (p, st) => {
        if (st.tap) { if (Math.hypot(p.x - st.x, p.y - st.y) > 12) st.tap = false; return; }
        const deg = ((Math.atan2(p.y - 150, p.x - 170) * 180) / Math.PI + 360) % 360;
        if (st.side === 'L') local({ bri: Math.round(1 + 249 * clamp((deg - 110) / 140)), power: true });
        else if (st.side === 'R' && !fixedSpeed.has(P[S.pat])) {
          const s = deg >= 180 ? deg - 360 : deg;
          local({ spd: Math.round(Math.max(-1, Math.min(1, -s / 70)) * 40) / 100 });
        }
      };
      draggable(petals, 340, 300,
        (p) => {
          const dx = p.x - 170, dy = p.y - 150;
          if (Math.hypot(dx, dy) < 80) return { tap: true, x: p.x, y: p.y };
          const st = { side: dx < 0 ? 'L' : 'R' };
          move(p, st);
          return st;
        },
        move,
        (st) => { if (st.tap) local({ power: !S.power }); });
      /** @param {HTMLCanvasElement} cv @param {string} key */
      const slider = (cv, key) => {
        const set = (/** @type {{x: number}} */ p) => local({ [key]: Math.round(clamp((p.x - 12) / 296) * 100) });
        draggable(cv, 320, 40, set, set);
      };
      slider($('slTint'), 'tint');
      slider($('slDesat'), 'desat');
      const size = () => { pctx = hiDpi(petals, 340, 300); tctx = hiDpi($('slTint'), 320, 40); dctx = hiDpi($('slDesat'), 320, 40); };
      size();
      new ResizeObserver(size).observe(petals);
      new ResizeObserver(size).observe(/** @type {Element} */ (root.querySelector('.mbody')));
      /** @type {Element} */ (root.querySelector('details.more')).addEventListener('toggle', size);
    }
    /** @param {CanvasRenderingContext2D | null} ctx @param {number} f @param {string} col */
    /** "hsl(...)" or "#rrggbb" -> "r,g,b" (the canvas normalises colours to #rrggbb).
     *  @param {CanvasRenderingContext2D} ctx @param {string} css */
    function rgbOf(ctx, css) {
      ctx.fillStyle = css;
      const h = String(ctx.fillStyle);
      return [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16)).join(',');
    }
    function drawSlider(ctx, f, col) {
      if (!ctx) return;
      ctx.clearRect(0, 0, 320, 40);
      const N = 25, vi = Math.round(f * (N - 1));
      for (let i = 0; i < N; i++) {
        const u = i / (N - 1), x = 12 + 296 * u, sz = 1.6 + 3.4 * u, lit = i <= vi && f > 0;
        if (lit) glow(ctx, x, 20, sz * 3.2, rgbOf(ctx, col), 0.5);
        dot(ctx, x, 20, sz, lit ? col : '#24221d');
      }
      ring(ctx, 12 + (296 * vi) / (N - 1), 20, 10, col, 2);
    }

    // ---------------------------------------------------------------- text
    const pct = (/** @type {number} */ b) => Math.round((b / 250) * 100) + '%';
    const sp = (/** @type {number} */ v) => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v).toFixed(2);
    const mmss = (/** @type {number} */ s) => Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
    function render() {
      const g = gone(), desk = S.dmx || {};
      root.classList.toggle('gone', g);
      const bn = $('banner');
      if (g) {
        bn.hidden = false;
        bn.className = 'banner bad';
        $('bTitle').textContent = "The lamp isn't answering";
        $('bText').textContent = `Last heard ${Math.round((Date.now() - link.lastHeard()) / 1000)} s ago, still trying. Is it switched on, and is this device on the same network?`;
      } else if (S.dmx) {
        bn.hidden = false;
        bn.className = 'banner';
        $('bTitle').textContent = 'A lighting desk is in control';
        $('bText').textContent = `${S.dmx.source}. A change here holds until the desk changes that setting.`;
      } else bn.hidden = true;
      $('vBri').textContent = S.power ? pct(S.bri) : 'off';
      $('vSpd').textContent = sp(S.spd);
      $('dBri').textContent = desk.bri && !g ? 'from desk' : '';
      const spdOff = fixedSpeed.has(P[S.pat]);
      $('vSpd').classList.toggle('off', spdOff);
      $('dSpd').classList.toggle('off', spdOff);
      $('dSpd').textContent = spdOff ? 'not used here' : desk.spd && !g ? 'from desk' : '';
      $('offHint').hidden = S.power || g;
      const changing = xf && !g;
      $('patName').innerHTML = '';
      if (changing && xf) {
        const s = document.createElement('s');
        s.textContent = P[xf.from] + ' → ';
        $('patName').append(s);
      }
      $('patName').append(P[S.pat] || '');
      const st = $('patStatus');
      st.className = '';
      if (g) st.textContent = 'last known';
      else if (changing && xf) st.textContent = `changing · ${Math.max(1, Math.ceil(S.xfade - (performance.now() - xf.start) / 1000))} s`;
      else if (desk.pat) { st.textContent = 'pattern set by the desk'; st.className = 'desk'; }
      else st.textContent = S.autoplay ? 'next pattern in ' + mmss(link.next()) : 'stays until you change it';
      const ab = $('auto');
      ab.classList.toggle('on', S.autoplay);
      ab.textContent = S.autoplay ? 'Autoplay' : 'Paused';
      [...$('pats').children].forEach((b, k) => {
        const on = k === S.pat;
        if (b.classList.contains('on') !== on) {
          b.classList.toggle('on', on);
          if (on) scrollPat(b);
        }
      });
      const pal = L[S.pal] ? paletteName(L[S.pal].name) : '';
      $('palName').textContent = pal;
      const own = ownColours.has(P[S.pat]);
      $('pals').classList.toggle('own', own);
      $('palStatus').textContent = own ? 'not used: this pattern has its own colours'
        : S.palAuto ? 'changes by itself' : 'stays until you change it';
      const pb = $('palAuto');
      pb.classList.toggle('on', S.palAuto);
      pb.textContent = S.palAuto ? 'Autoplay' : 'Paused';
      [...$('pals').children].forEach((b, k) => b.classList.toggle('on', k === S.pal));
      $('vTint').textContent = S.tint ? S.tint + '%' : 'off';
      $('vDesat').textContent = S.desat ? S.desat + '%' : 'off';
      [...$('hues').children].forEach((b, k) => b.classList.toggle('on', S.tint > 0 && HUES[k] === S.hue));
      [...$('xf').children].forEach((b, k) => b.classList.toggle('on', XF[k] === S.xfade));
    }
    /** @param {Element} b */
    function scrollPat(b) {
      const box = $('pats'), el = /** @type {HTMLElement} */ (b);
      if (box.scrollWidth > box.clientWidth) box.scrollTo({ left: el.offsetLeft - box.offsetLeft - 20, behavior: 'smooth' });
      else box.scrollTo({ top: el.offsetTop - box.offsetTop - 8, behavior: 'smooth' });
    }

    let last = performance.now(), clipPos = 0;
    /** @param {number} now */
    function frame(now) {
      const dt = Math.min(0.1, (now - last) / 1000);
      last = now;
      if (pctx && visible()) {
        const g = gone();
        T += dt * S.spd * 10;
        if (xf && now - xf.start >= S.xfade * 1000) { xf = null; render(); }
        pctx.clearRect(0, 0, 340, 300);
        if (g) SEEDS.forEach((q) => ring(/** @type {CanvasRenderingContext2D} */ (pctx), 170 + q.c * 92, 150 + q.s * 92, 92 * (0.028 + 0.018 * q.r), '#2e2b26', 1));
        else {
          // The real clip, played at the lamp's speed (backwards below 0); else its thumbnail, else the look
          // A pattern change shows the new pattern at once (the status line counts the crossfade down)
          const clip = clipFor(P[S.pat]);
          if (real && clip) {
            clipPos += dt * real.fps * (S.spd / real.speed);
            const at = (/** @type {number} */ n) => ((Math.floor(clipPos) % n) + n) % n;
            drawReal(pctx, 170, 150, 92, clip, at(clip.length / 768), S, true);
          } else if (real && thumbs[P[S.pat]]) drawReal(pctx, 170, 150, 92, thumbs[P[S.pat]], 0, S, true);
          else if (L[S.pal]) lamp(pctx, 170, 150, 92, { ...S, stops: L[S.pal].stops }, T, true);
        }
        petalSeeds(pctx, S.bri, S.spd, g ? 'gone' : S.power ? 'live' : 'off', fixedSpeed.has(P[S.pat]));
        drawSlider(tctx, S.tint / 100, S.tint ? `hsl(${S.hue} 75% 62%)` : '#a39c91');
        drawSlider(dctx, S.desat / 100, '#efe9de');
      }
      requestAnimationFrame(frame);
    }

    /** Fade a scroller's ends where there is more to scroll to. @param {HTMLElement} el */
    function edgeFade(el) {
      const set = () => {
        const across = el.scrollWidth > el.clientWidth + 1, down = el.scrollHeight > el.clientHeight + 1;
        if (!across && !down) { el.style.maskImage = el.style.webkitMaskImage = ''; return; }
        const at = across ? el.scrollLeft : el.scrollTop, room = across ? el.scrollWidth - el.clientWidth : el.scrollHeight - el.clientHeight;
        const a = at > 2 ? 'transparent' : '#000', b = at < room - 2 ? 'transparent' : '#000';
        el.style.maskImage = el.style.webkitMaskImage =
          `linear-gradient(${across ? '90deg' : '180deg'}, ${a}, #000 36px, #000 calc(100% - 36px), ${b})`;
      };
      el.addEventListener('scroll', set, { passive: true });
      new ResizeObserver(set).observe(el);
      set();
    }

    buildPatterns();
    buildPalettes();
    edgeFade($('pats'));
    edgeFade($('pals'));
    buildMore();
    setupCanvases();
    $('auto').onclick = () => local({ autoplay: !S.autoplay });
    $('palAuto').onclick = () => local({ palAuto: !S.palAuto });
    render();
    requestAnimationFrame(frame);
  }

  // The Control tab: started when it is first shown (app.js)
  let started = false;
  /** @type {any} */ (window).controlTabShown = () => {
    if (started) return;
    started = true;
    const box = /** @type {HTMLElement} */ (document.getElementById('ctlApp'));
    mount(box).catch(() => {
      started = false; // again next time the tab opens
      box.innerHTML = '<p class="note">Couldn\'t reach the lamp. Reload to try again.</p>';
    });
  };
})();
