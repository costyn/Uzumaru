#ifdef UZUMARU_NETWORK
#include "globals.h"

#include "show_dmx.h"
#include "controls.h"
#include "show_artnet.h"
#include "show_sacn.h"
#include "show_profile.h"
#include "show_pixels.h"
#include "show_settings.h"

// Last values of our channels. Channels a short packet doesn't reach keep theirs.
static uint8_t s_channels[PROFILE1_CHANNELS] = {0};
static bool s_inControl = false; // false until the first packet: the lamp runs its own playlist
static Profile1 s_applied;         // what the controls were last set to
static bool s_logPending = false;  // the controls changed since the last log line
static uint32_t s_lastLogMs = 0;
#define DMX_LOG_INTERVAL_MS 250 // a fader moving at 44 packets/s logs 4 lines/s at most

// Status for the web page, read from the web server's task
static portMUX_TYPE s_statusLock = portMUX_INITIALIZER_UNLOCKED;
static DmxStatus s_status = {};
static uint32_t s_packets = 0, s_frames = 0, s_lastRateMs = 0;

static const char *protocolName()
{
    return showProtocolName(g_showSettings.protocol);
}

// One line with every control as DMX last set it.
static void logProfile1(const Profile1 &p)
{
    char gobo[40], macro[40], speed[24], crossfade[16];
    if (p.gobo < 0)
        snprintf(gobo, sizeof gobo, "autoplay");
    else
        snprintf(gobo, sizeof gobo, "%d %s", p.gobo + 1, gGoboNames[p.gobo]);
    if (p.macro < 0)
        snprintf(macro, sizeof macro, "auto");
    else
        snprintf(macro, sizeof macro, "%d %s", p.macro + 1, gMacroNames[p.macro]);
    snprintf(speed, sizeof speed, p.speed == 0 ? "stopped" : "%.3f", p.speed);
    if (p.crossfadeMs == 0)
        snprintf(crossfade, sizeof crossfade, "cut");
    else
        snprintf(crossfade, sizeof crossfade, "%.1f s", p.crossfadeMs / 1000.0f);
    logPrintf("%s: dmx: dimmer %u, gobo %s, speed %s, macro %s, colour (%u,%u,%u) amount %u, desaturate %u, "
              "crossfade %s\n",
              timeToString().c_str(), p.brightness, gobo, speed, macro, p.colour.colour.r, p.colour.colour.g,
              p.colour.colour.b, p.colour.amount, p.colour.desaturate, crossfade);
}

// Touch only the controls whose values changed: re-setting the others would
// restart timers (e.g. an unchanged crossfade time would stall a running fade).
static void applyProfile1(const Profile1 &p, uint8_t changed)
{
    if (changed & PROFILE1_CHANGED_BRIGHTNESS)
        controlSetBrightness(p.brightness, true);
    if (changed & PROFILE1_CHANGED_CROSSFADE)
        controlSetCrossfadeMs(p.crossfadeMs); // before the gobo, so a cut is a cut
    if (changed & PROFILE1_CHANGED_GOBO)
    {
        // Back to autoplay: carry on from the current gobo, don't jump to the next one now
        controlSetAutoplay(p.gobo < 0, false);
        int16_t pattern = p.gobo < 0 ? -1 : goboPatternIndex(p.gobo);
        if (pattern >= 0)
            controlSelectPattern(pattern);
    }
    if (changed & PROFILE1_CHANGED_SPEED)
        controlSetSpeed(p.speed);
    if (changed & PROFILE1_CHANGED_MACRO)
        controlSelectPalette(p.macro < 0 ? -1 : macroPaletteIndex(p.macro));
    if (changed & PROFILE1_CHANGED_COLOUR)
        controlSetColorOverride(p.colour);
    portENTER_CRITICAL(&s_statusLock); // dmxDeskSettings() reads it from the web server's task
    s_applied = p;
    portEXIT_CRITICAL(&s_statusLock);
    s_logPending = true;
}

static void profileReceived(const uint8_t *data, uint16_t size)
{
    // A desk repeats the same values ~44 times a second: only act on changes.
    if (!profileMergeDmx(s_channels, data, size, g_showSettings.startAddress) && s_inControl)
        return;
    Profile1 p = decodeProfile1(s_channels);
    if (!s_inControl)
    {
        s_inControl = true;
        applyProfile1(p, PROFILE1_CHANGED_ALL); // the first packet sets everything, even all zeros
        return;
    }
    applyProfile1(p, profile1Changes(s_applied, p));
}

// --- Pixel mode ---
// A frame arrives as one packet per universe ("part"). Show it when every part is in,
// on a sync packet if the sender uses them, or after a short wait (a sender that skips a part).
#define PIXEL_PART_WAIT_MS 30
#define PIXEL_SYNC_HOLD_MS 4000 // a receiver keeps waiting for sync packets this long
static CRGB s_pixelFrame[NUM_LEDS];
static uint8_t s_pixelDimmer = 0;
static int16_t s_shownDimmer = -1;
static uint8_t s_partCount = 0;
static uint8_t s_partsIn = 0; // bit per part received since the last frame was shown
static uint32_t s_firstPartMs = 0;
static uint32_t s_lastSyncMs = 0;
static uint32_t s_framesShown = 0, s_lastPixelLogMs = 0;

static bool syncMode()
{
    return s_lastSyncMs && millis() - s_lastSyncMs < PIXEL_SYNC_HOLD_MS;
}

static void showPixelFrame()
{
    if (s_pixelDimmer != s_shownDimmer)
    {
        controlSetBrightness(dimmerCurve(s_pixelDimmer), true);
        s_shownDimmer = s_pixelDimmer;
    }
    controlPixelFrame(s_pixelFrame);
    s_partsIn = 0;
    s_framesShown++;
    s_frames++;
}

static void pixelsReceived(uint8_t part, const uint8_t *data, uint16_t size)
{
    s_inControl = true;
    pixelsMergeDmx(part, data, size, g_showSettings.startAddress, s_pixelDimmer, s_pixelFrame);
    if (s_partsIn == 0)
        s_firstPartMs = millis();
    s_partsIn |= 1 << part;
    if (!syncMode() && s_partsIn == (1 << s_partCount) - 1)
        showPixelFrame();
}

static void pixelsPoll()
{
    if (s_partsIn && !syncMode() && millis() - s_firstPartMs > PIXEL_PART_WAIT_MS)
        showPixelFrame(); // not every part came: show what we have
    if (millis() - s_lastPixelLogMs >= 5000)
    {
        if (s_framesShown)
            logPrintf("%s: dmx: pixels: %u frames in 5 s%s, dimmer %u\n", timeToString().c_str(),
                      (unsigned)s_framesShown, syncMode() ? " (synchronized)" : "", s_pixelDimmer);
        s_framesShown = 0;
        s_lastPixelLogMs = millis();
    }
}

void dmxReceived(uint8_t part, const uint8_t *data, uint16_t size, uint32_t sourceIp, const char *sourceName)
{
    const bool pixels = g_showSettings.mode == SHOW_MODE_PIXELS;
    if (part >= (pixels ? s_partCount : 1))
        return;
    s_packets++;
    // A new sender (at most once a second: two Art-Net senders would alternate)
    static uint32_t lastSourceLogMs = 0;
    if (!s_inControl || (sourceIp != s_status.sourceIp && millis() - lastSourceLogMs >= 1000))
    {
        lastSourceLogMs = millis();
        char ip[16];
        formatIp(sourceIp, ip);
        logPrintf("%s: dmx: %s from %s%s%s%s: %s in control\n", timeToString().c_str(), protocolName(), ip,
                  sourceName[0] ? " (" : "", sourceName, sourceName[0] ? ")" : "", pixels ? "pixels" : "DMX");
    }
    portENTER_CRITICAL(&s_statusLock);
    if (sourceIp != s_status.sourceIp || strncmp(sourceName, s_status.sourceName, sizeof s_status.sourceName))
    {
        strlcpy(s_status.sourceName, sourceName, sizeof s_status.sourceName);
        s_status.sourceIp = sourceIp;
    }
    s_status.lastPacketMs = millis();
    portEXIT_CRITICAL(&s_statusLock);
    if (pixels)
        pixelsReceived(part, data, size);
    else
        profileReceived(data, size);
}

void dmxSync()
{
    if (g_showSettings.mode != SHOW_MODE_PIXELS)
        return;
    s_lastSyncMs = millis();
    if (s_partsIn)
        showPixelFrame();
}

void dmxCountIgnored()
{
    portENTER_CRITICAL(&s_statusLock);
    s_status.ignored++;
    portEXIT_CRITICAL(&s_statusLock);
}

DmxStatus dmxStatus()
{
    portENTER_CRITICAL(&s_statusLock);
    DmxStatus s = s_status;
    portEXIT_CRITICAL(&s_statusLock);
    s.inControl = s_inControl;
    return s;
}

bool dmxDeskSettings(Profile1 &out)
{
    if (!s_inControl || g_showSettings.mode == SHOW_MODE_PIXELS)
        return false;
    portENTER_CRITICAL(&s_statusLock);
    out = s_applied;
    portEXIT_CRITICAL(&s_statusLock);
    return true;
}

void dmxSetup()
{
    const ShowSettings &s = g_showSettings;
    if (s.protocol == SHOW_PROTOCOL_OFF)
    {
        logPrintf("%s: dmx: off (turn it on in the DMX tab of the web page)\n", timeToString().c_str());
        return;
    }
    const bool pixels = s.mode == SHOW_MODE_PIXELS;
    s_partCount = pixels ? pixelUniverseCount(s.startAddress) : 1;
    if (pixels)
        logPrintf("%s: dmx: %s pixel mode: dimmer at universe %u address %u, 256 pixels (centre outward) "
                  "over universes %u-%u\n",
                  timeToString().c_str(), protocolName(), s.universe, s.startAddress, s.universe,
                  s.universe + s_partCount - 1);
    else
        logPrintf("%s: dmx: %s profile 1 on universe %u, start address %u\n", timeToString().c_str(), protocolName(),
                  s.universe, s.startAddress);
    if (s.protocol == SHOW_PROTOCOL_ARTNET)
        artnetSetup(s.universe, s_partCount, pixels);
    else
        sacnSetup(s.universe, s_partCount);
}

void dmxPoll()
{
    if (g_showSettings.protocol == SHOW_PROTOCOL_OFF)
        return;
    if (g_showSettings.protocol == SHOW_PROTOCOL_ARTNET)
        artnetPoll();
    else
        sacnPoll();
    uint32_t now = millis();
    if (now - s_lastRateMs >= 1000)
    {
        uint32_t elapsed = now - s_lastRateMs;
        portENTER_CRITICAL(&s_statusLock);
        s_status.packetsPerSecond10 = s_packets * 10000 / elapsed;
        s_status.framesPerSecond = s_frames * 1000 / elapsed;
        portEXIT_CRITICAL(&s_statusLock);
        s_packets = s_frames = 0;
        s_lastRateMs = now;
    }
    if (g_showSettings.mode == SHOW_MODE_PIXELS)
    {
        pixelsPoll();
        return;
    }
    if (s_logPending && now - s_lastLogMs >= DMX_LOG_INTERVAL_MS)
    {
        s_logPending = false;
        s_lastLogMs = now;
        logProfile1(s_applied);
    }
}
#endif
