# Control page: the design (Claude Design, December 2026)

The owner's chosen design for the lamp's Control tab, made with Claude Design from the brief (see the Claude Doc
"Uzumaru control page: design brief" and the update pasted after it). Mocked data, no API calls yet; the plan for
building it is in [docs/TODO.md](../../TODO.md) ("Web page: control the lamp"). Built as `web/control.js` from
`prototype.html`, in the firmware (the separate fallback and hosting the app turned out not to be needed: gzipped, it
is 13 KB); the API is `src/web_control.cpp`.

| File | What it is |
|------|------------|
| `prototype.html` | The full app: the chosen direction as a clickable prototype (one file, no external assets) |
| `fallback.html` | The lean version, to build into the firmware for when the browser has no internet |
| `directions.dc.html` + `support.js` | Claude Design's canvas with the directions side by side (open in a browser; for reference) |

What the owner settled on along the way:

- **Two versions.** The full app is hosted on costyn.github.io; the lamp's own page (plain HTTP) loads it when the
  browser is online, so it runs in the lamp's origin and calls its API directly (an HTTPS page could not call the lamp:
  mixed content). Without internet (the lamp's own Wi-Fi), the built-in fallback.
- **Previews are approximate.** No live mirror of the lamp is needed. Animated pattern previews in the picker are a
  nice to have, in the full app only, and needn't follow the selected palette. Palette swatches can be exact (the
  lamp can send each palette's colour stops).
- Not cards of sliders; calm, dark, related to the existing settings page.
