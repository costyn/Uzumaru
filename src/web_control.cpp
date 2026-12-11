#ifdef UZUMARU_NETWORK
#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>
#include <ArduinoJson.h>

#include "web_control.h"
#include "globals.h"
#include "controls.h"
#include "palettes.h"
#include "show_dmx.h"
#include "show_profile.h"
#include "show_settings.h"
#include "show_network.h"

// A change from the page: the fields it sets (PATCH_* bits) and their values. Received on the
// web server's task, carried out by webControlApply() on the main loop, where the knob and
// DMX change the controls too (controls.h is not thread-safe).
enum : uint16_t
{
    PATCH_POWER = 1 << 0,
    PATCH_BRIGHTNESS = 1 << 1,
    PATCH_SPEED = 1 << 2,
    PATCH_PATTERN = 1 << 3,
    PATCH_AUTOPLAY = 1 << 4,
    PATCH_PALETTE = 1 << 5,
    PATCH_PALETTE_AUTO = 1 << 6,
    PATCH_TINT = 1 << 7,
    PATCH_HUE = 1 << 8,
    PATCH_DESATURATE = 1 << 9,
    PATCH_CROSSFADE = 1 << 10,
};

struct Patch
{
    uint16_t has;
    bool power;
    uint8_t brightness;
    float speed;
    uint8_t pattern;
    bool autoplay;
    uint8_t palette;
    bool paletteAuto;
    uint8_t tint;       // 0-100 %
    uint16_t hue;       // 0-359 degrees
    uint8_t desaturate; // 0-100 %
    uint16_t crossfadeMs;
};

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static Patch s_pending = {};       // under s_lock
static volatile bool s_hasPending = false;

static uint8_t s_onBrightness = DEFAULT_BRIGHTNESS; // where "on" goes back to after "off"
static uint16_t s_hue = 30;                         // the tint colour as the page last chose it
static uint16_t s_logMask = 0;                      // changed since the last log line
static uint32_t s_lastChangeMs = 0;

// A DMX desk counts as present for this long after its last packet (Art-Net desks that only
// send changes repeat every few seconds).
#define DESK_PRESENT_MS 10000

static CRGB hueColour(uint16_t degrees)
{
    return CHSV((uint32_t)degrees * 256 / 360, 255, 255);
}

static uint8_t percentTo255(uint8_t percent) { return (percent * 255 + 50) / 100; }
static uint8_t percentFrom255(uint8_t value) { return (value * 100 + 127) / 255; }

// --- the state (GET /api/state, and the websocket) ---------------------------------------------------------------------------
// power      the LEDs are on (brightness above 0)
// bri        1-250; while off, the level "on" goes back to
// spd        -0.4 ... 0.4 (negative runs the patterns backwards)
// pat        the chosen pattern (gPatterns index; it may still be fading in)
// autoplay   the playlist changes pattern by itself; next: seconds until it does
// pal        the palette (gGradientPalettes index); palAuto: palettes change by themselves
// tint, hue  the colour override: 0-100 %, 0-359 degrees
// desat      towards white, 0-100 %
// xfade      crossfade between patterns, seconds (0 = cut)
// dmx        null, or the desk that is sending: {source, pixels, bri, spd, pat}, each true
//            while that value is still the desk's (a change here holds until the desk moves it)
// withNext false: without "next" (it changes every second), to see whether anything else changed.
static void fillState(JsonDocument &doc, bool withNext)
{
    const ControlState c = controlState();
    doc["power"] = c.brightness > 0;
    doc["bri"] = c.brightness > 0 ? c.brightness : s_onBrightness;
    doc["spd"] = roundf(c.speed * 1000) / 1000;
    doc["pat"] = c.pattern;
    doc["autoplay"] = c.autoplay;
    if (withNext)
        doc["next"] = c.nextPatternMs >= 0 ? (c.nextPatternMs + 999) / 1000 : 0;
    doc["pal"] = c.palette;
    doc["palAuto"] = c.paletteAuto;
    doc["tint"] = percentFrom255(c.colour.amount);
    uint16_t hue = s_hue;
    if (c.colour.colour != hueColour(s_hue) && c.colour.colour) // set by DMX: its nearest hue
        hue = rgb2hsv_approximate(c.colour.colour).hue * 360 / 256;
    doc["hue"] = hue;
    doc["desat"] = percentFrom255(c.colour.desaturate);
    doc["xfade"] = c.crossfadeMs / 1000.0f;

    const DmxStatus d = dmxStatus();
    if (g_showSettings.protocol != SHOW_PROTOCOL_OFF && d.inControl && d.lastPacketMs &&
        millis() - d.lastPacketMs < DESK_PRESENT_MS)
    {
        JsonObject desk = doc["dmx"].to<JsonObject>();
        char ip[16];
        formatIp(d.sourceIp, ip);
        String source = String(showProtocolName(g_showSettings.protocol)) + " from ";
        source += d.sourceName[0] ? String(d.sourceName) + " (" + ip + ")" : String(ip);
        desk["source"] = source;
        Profile1 p;
        const bool profile = dmxDeskSettings(p);
        desk["pixels"] = !profile;
        if (profile)
        {
            desk["bri"] = c.brightness == p.brightness;
            desk["spd"] = fabsf(c.speed - p.speed) < 0.0005f;
            desk["pat"] = p.gobo < 0 ? c.autoplay : !c.autoplay && c.pattern == goboPatternIndex(p.gobo);
        }
        else
        {
            desk["bri"] = true; // the pixel dimmer
            desk["spd"] = false;
            desk["pat"] = true; // the desk sends the pixels
        }
    }
    else
        doc["dmx"] = nullptr;
}

static void sendState(AsyncWebServerRequest *request)
{
    JsonDocument doc;
    fillState(doc, true);
    String body;
    serializeJson(doc, body);
    request->send(200, "application/json", body);
}

// --- POST /api/state --------------------------------------------------------------------------
// A number field in [lo, hi]; false if absent. Sets `problem` if it is there but wrong.
static bool number(JsonObject o, const char *key, float lo, float hi, float &out, const char *&problem)
{
    JsonVariant v = o[key];
    if (v.isNull())
        return false;
    if (!v.is<float>() || v.as<float>() < lo || v.as<float>() > hi || isnan(v.as<float>()))
    {
        problem = key;
        return false;
    }
    out = v.as<float>();
    return true;
}

static bool flag(JsonObject o, const char *key, bool &out, const char *&problem)
{
    JsonVariant v = o[key];
    if (v.isNull())
        return false;
    if (!v.is<bool>())
    {
        problem = key;
        return false;
    }
    out = v.as<bool>();
    return true;
}

// A change as JSON ({"bri": 120, "pat": 3, ...}): checked, then queued for the main loop.
// Returns what was wrong (nothing is changed then), or nullptr.
static const char *receivePatch(JsonVariant json)
{
    if (!json.is<JsonObject>())
        return "send a JSON object, such as {\"bri\": 120}";
    JsonObject o = json.as<JsonObject>();
    Patch p = {};
    const char *problem = nullptr;
    float f;
    if (flag(o, "power", p.power, problem))
        p.has |= PATCH_POWER;
    if (number(o, "bri", MIN_BRIGHTNESS, MAX_BRIGHTNESS, f, problem))
        p.has |= PATCH_BRIGHTNESS, p.brightness = lroundf(f);
    if (number(o, "spd", MIN_ANIMATION_SPEED, MAX_ANIMATION_SPEED, f, problem))
        p.has |= PATCH_SPEED, p.speed = f;
    if (number(o, "pat", 0, gPatternCount - 1, f, problem))
        p.has |= PATCH_PATTERN, p.pattern = f;
    if (flag(o, "autoplay", p.autoplay, problem))
        p.has |= PATCH_AUTOPLAY;
    if (number(o, "pal", 0, gGradientPaletteCount - 1, f, problem))
        p.has |= PATCH_PALETTE, p.palette = f;
    if (flag(o, "palAuto", p.paletteAuto, problem))
        p.has |= PATCH_PALETTE_AUTO;
    if (number(o, "tint", 0, 100, f, problem))
        p.has |= PATCH_TINT, p.tint = lroundf(f);
    if (number(o, "hue", 0, 359, f, problem))
        p.has |= PATCH_HUE, p.hue = lroundf(f);
    if (number(o, "desat", 0, 100, f, problem))
        p.has |= PATCH_DESATURATE, p.desaturate = lroundf(f);
    if (number(o, "xfade", 0, 20, f, problem))
        p.has |= PATCH_CROSSFADE, p.crossfadeMs = lroundf(f * 1000);
    if (problem)
    {
        static char text[48]; // one web server task: no two at once
        snprintf(text, sizeof text, "%s: out of range or the wrong type", problem);
        return text;
    }
    // Merge with a change not yet carried out (two requests within one main-loop pass)
    portENTER_CRITICAL(&s_lock);
    Patch &q = s_pending;
    const uint16_t h = p.has;
    if (h & PATCH_POWER) q.power = p.power;
    if (h & PATCH_BRIGHTNESS) q.brightness = p.brightness;
    if (h & PATCH_SPEED) q.speed = p.speed;
    if (h & PATCH_PATTERN) q.pattern = p.pattern;
    if (h & PATCH_AUTOPLAY) q.autoplay = p.autoplay;
    if (h & PATCH_PALETTE) q.palette = p.palette;
    if (h & PATCH_PALETTE_AUTO) q.paletteAuto = p.paletteAuto;
    if (h & PATCH_TINT) q.tint = p.tint;
    if (h & PATCH_HUE) q.hue = p.hue;
    if (h & PATCH_DESATURATE) q.desaturate = p.desaturate;
    if (h & PATCH_CROSSFADE) q.crossfadeMs = p.crossfadeMs;
    q.has |= h;
    s_hasPending = true;
    portEXIT_CRITICAL(&s_lock);
    return nullptr;
}

static void receiveState(AsyncWebServerRequest *request, JsonVariant &json)
{
    const char *problem = receivePatch(json);
    if (problem)
        request->send(400, "text/plain", problem);
    else
        request->send(200, "application/json", "{}");
}

// --- the websocket /ws --------------------------------------------------------------------------
// Pages send changes as JSON (as for POST /api/state); the lamp sends {"type": "state", ...} (the
// fields of GET /api/state) to every open page when it connects and whenever something changes,
// by the page, the knob, DMX or the playlist, and every few seconds anyway (pages count "next"
// down themselves). One connection per page instead of polling: no requests piling up.
static AsyncWebSocket s_socket("/ws");
static volatile bool s_broadcastNow = false;

static String stateMessage(bool withNext)
{
    JsonDocument doc;
    doc["type"] = "state";
    fillState(doc, withNext);
    String text;
    serializeJson(doc, text);
    return text;
}

static void onSocket(AsyncWebSocket *, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data,
                     size_t len)
{
    if (type == WS_EVT_CONNECT)
    {
        client->text(stateMessage(true));
        logPrintf("%s: web: control page connected from %s (%u open)\n", timeToString().c_str(),
                  client->remoteIP().toString().c_str(), (unsigned)s_socket.count());
        return;
    }
    if (type != WS_EVT_DATA)
        return;
    const AwsFrameInfo *info = (const AwsFrameInfo *)arg;
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT)
        return; // our messages are small: one frame
    JsonDocument doc;
    const char *problem = deserializeJson(doc, data, len) ? "not JSON" : receivePatch(doc.as<JsonVariant>());
    if (problem)
    {
        JsonDocument answer;
        answer["type"] = "error";
        answer["message"] = problem;
        String text;
        serializeJson(answer, text);
        client->text(text);
    }
}

// From the main loop: send the state to the open pages when it changed (and every 5 s).
static void broadcastState()
{
    static uint32_t lastCheckMs = 0, lastSentMs = 0;
    static String lastSent;
    const uint32_t now = millis();
    if (!s_broadcastNow && now - lastCheckMs < 100)
        return;
    lastCheckMs = now;
    if (!s_socket.count())
        return;
    const String compare = stateMessage(false);
    if (!s_broadcastNow && compare == lastSent && now - lastSentMs < 5000)
        return;
    s_broadcastNow = false;
    lastSent = compare;
    lastSentMs = now;
    if (s_socket.availableForWriteAll())
        s_socket.textAll(stateMessage(true));
}

// --- carried out on the main loop ---------------------------------------------------------------
static void logChanges()
{
    const ControlState c = controlState();
    char line[200];
    int n = snprintf(line, sizeof line, "%s: web:", timeToString().c_str());
    auto add = [&](const char *fmt, auto... args)
    {
        if (n < (int)sizeof line)
            n += snprintf(line + n, sizeof line - n, fmt, args...);
    };
    const uint16_t m = s_logMask;
    if (m & (PATCH_POWER | PATCH_BRIGHTNESS))
        add(c.brightness ? " brightness %u," : " off,", c.brightness);
    if (m & PATCH_SPEED)
        add(" speed %.2f,", c.speed);
    if (m & (PATCH_PATTERN | PATCH_AUTOPLAY))
        add(" pattern %u %s%s,", c.pattern + 1, gPatterns[c.pattern].name, c.autoplay ? " (autoplay)" : "");
    if (m & (PATCH_PALETTE | PATCH_PALETTE_AUTO))
        add(" palette %s%s,", paletteNames[c.palette], c.paletteAuto ? " (automatic)" : "");
    if (m & (PATCH_TINT | PATCH_HUE | PATCH_DESATURATE))
        add(" colour (%u,%u,%u) amount %u, desaturate %u,", c.colour.colour.r, c.colour.colour.g, c.colour.colour.b,
            c.colour.amount, c.colour.desaturate);
    if (m & PATCH_CROSSFADE)
        add(" crossfade %.1f s,", c.crossfadeMs / 1000.0f);
    if (n > 0 && n < (int)sizeof line && line[n - 1] == ',')
        line[n - 1] = 0;
    logPrintf("%s\n", line);
    s_logMask = 0;
}

void webControlApply()
{
    // One log line once a drag has paused, not one per step
    if (s_logMask && millis() - s_lastChangeMs > 400)
        logChanges();
    broadcastState();
    if (!s_hasPending)
        return;
    portENTER_CRITICAL(&s_lock);
    const Patch p = s_pending;
    s_pending = {};
    s_hasPending = false;
    portEXIT_CRITICAL(&s_lock);
    const uint16_t h = p.has;
    s_logMask |= h;
    s_lastChangeMs = millis();

    // In the order DMX uses: the crossfade time before the pattern, so a cut is a cut
    if (h & PATCH_CROSSFADE)
        controlSetCrossfadeMs(p.crossfadeMs);

    const uint8_t brightness = controlState().brightness;
    if (h & PATCH_BRIGHTNESS)
        s_onBrightness = p.brightness;
    else if (brightness > 0)
        s_onBrightness = brightness; // the knob or DMX may have moved it
    const bool on = (h & PATCH_POWER) ? p.power : brightness > 0 || (h & PATCH_BRIGHTNESS);
    if (h & (PATCH_POWER | PATCH_BRIGHTNESS))
        controlSetBrightness(on ? s_onBrightness : 0, false);

    if (h & PATCH_AUTOPLAY)
        controlSetAutoplay(p.autoplay, false); // the current pattern gets its full time
    if (h & PATCH_PATTERN)
        controlSelectPattern(p.pattern);
    if (h & PATCH_SPEED)
        controlSetSpeed(p.speed);

    if ((h & PATCH_PALETTE_AUTO) && p.paletteAuto)
        controlSelectPalette(-1);
    else if (h & PATCH_PALETTE)
        controlSelectPalette(p.palette);
    else if (h & PATCH_PALETTE_AUTO)
        controlSelectPalette(controlState().palette); // stop cycling, keep this one

    if (h & (PATCH_TINT | PATCH_HUE | PATCH_DESATURATE))
    {
        ColorOverride o = controlState().colour;
        if (h & PATCH_HUE)
        {
            s_hue = p.hue;
            o.colour = hueColour(p.hue);
        }
        else if (!o.colour)
            o.colour = hueColour(s_hue); // nothing chosen yet
        if (h & PATCH_TINT)
            o.amount = percentTo255(p.tint);
        if (h & PATCH_DESATURATE)
            o.desaturate = percentTo255(p.desaturate);
        controlSetColorOverride(o);
    }
    s_broadcastNow = true; // every page sees the change at once, the sender included
}

// --- the lists ------------------------------------------------------------------------------
static void sendPatterns(AsyncWebServerRequest *request)
{
    JsonDocument doc;
    JsonArray list = doc.to<JsonArray>();
    for (uint8_t i = 0; i < gPatternCount; i++)
        list.add(gPatterns[i].name);
    String body;
    serializeJson(doc, body);
    request->send(200, "application/json", body);
}

// Each palette's gradient as defined (DEFINE_GRADIENT_PALETTE: position, r, g, b, ... up to
// position 255), so the page's swatches show the real colours.
static void sendPalettes(AsyncWebServerRequest *request)
{
    JsonDocument doc;
    JsonArray list = doc.to<JsonArray>();
    for (uint8_t i = 0; i < gGradientPaletteCount; i++)
    {
        JsonObject o = list.add<JsonObject>();
        o["name"] = paletteNames[i];
        JsonArray stops = o["stops"].to<JsonArray>();
        const uint8_t *g = (const uint8_t *)gGradientPalettes[i];
        for (uint8_t s = 0; s < 32; s++, g += 4)
        {
            JsonArray stop = stops.add<JsonArray>();
            for (uint8_t k = 0; k < 4; k++)
                stop.add(g[k]);
            if (g[0] == 255)
                break;
        }
    }
    String body;
    serializeJson(doc, body);
    request->send(200, "application/json", body);
}

void webControlSetup(AsyncWebServer &server)
{
    server.on("/api/state", HTTP_GET, sendState);
    server.on("/api/patterns", HTTP_GET, sendPatterns);
    server.on("/api/palettes", HTTP_GET, sendPalettes);
    auto *post = new AsyncCallbackJsonWebHandler("/api/state", receiveState);
    post->setMethod(HTTP_POST);
    post->setMaxContentLength(1024);
    server.addHandler(post);
    s_socket.onEvent(onSocket);
    server.addHandler(&s_socket);
}

void webControlTick()
{
    s_socket.cleanupClients();
}
#endif
