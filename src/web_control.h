// The control page's API (networked lamps): the page sets brightness, speed, pattern, palette,
// autoplay, colour override and crossfade time through controls.h, like the knob and DMX do
// (the latest change wins). Endpoints, all JSON:
//   GET  /api/state     what the controls are set to now (for scripts; the pages use /ws)
//   POST /api/state     change some of them: {"bri": 120, "pat": 3, "autoplay": false, ...}
//   GET  /api/patterns  the pattern names, in playlist order (the "pat" numbers)
//   GET  /api/palettes  [{"name", "stops": [[position, r, g, b], ...]}] (the "pal" numbers)
//   websocket /ws       the pages' connection: changes in, {"type": "state", ...} out to every page
// The fields are described at fillState() in web_control.cpp.
#ifndef WEB_CONTROL_H
#define WEB_CONTROL_H

class AsyncWebServer;

void webControlSetup(AsyncWebServer &server);
// From a task on the main loop: carries out the changes the web server's task received.
void webControlApply();
void webControlTick(); // about once a second: closes dead websocket connections

#endif
