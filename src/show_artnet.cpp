#ifdef UZUMARU_ARTNET
#include "globals.h" // FastLED before ArtNet, as the library asks
#include <ArtnetETH.h>

#include "show_artnet.h"
#include "controls.h"
#include "show_profile.h"
#include "show_pixels.h"
#include "show_settings.h"

static ArtnetETHReceiver s_artnet;
// Last values of our channels. Channels a short packet doesn't reach keep theirs.
static uint8_t s_channels[PROFILE1_CHANNELS] = {0};
static bool s_inControl = false; // false until the first packet: the lamp runs its own playlist
static Profile1 s_applied;         // what the controls were last set to
static bool s_logPending = false;  // the controls changed since the last log line
static uint32_t s_lastLogMs = 0;
#define ARTNET_LOG_INTERVAL_MS 250 // a fader moving at 44 packets/s logs 4 lines/s at most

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
    logPrintf("%s: artnet: dimmer %u, gobo %s, speed %s, macro %s, colour (%u,%u,%u) amount %u, desaturate %u, "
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
    s_applied = p;
    s_logPending = true;
}

static void onDmx(const uint8_t *data, uint16_t size, const ArtDmxMetadata &, const ArtNetRemoteInfo &remote)
{
    // A desk repeats the same values ~44 times a second: only act on changes.
    if (!artnetMergeDmx(s_channels, data, size, g_showSettings.startAddress) && s_inControl)
        return;
    Profile1 p = decodeProfile1(s_channels);
    if (!s_inControl)
    {
        s_inControl = true;
        logPrintf("%s: artnet: Art-Net from %s: DMX in control\n", timeToString().c_str(),
                  remote.ip.toString().c_str());
        applyProfile1(p, PROFILE1_CHANGED_ALL); // the first packet sets everything, even all zeros
        return;
    }
    applyProfile1(p, profile1Changes(s_applied, p));
}

// --- Pixel mode ---
// A frame arrives as one packet per universe ("part"). Show it when every part is in,
// or on ArtSync if the sender uses it, or after a short wait (a sender that skips a part).
#define PIXEL_PART_WAIT_MS 30
#define PIXEL_SYNC_HOLD_MS 4000 // Art-Net: a receiver keeps waiting for ArtSync this long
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
}

static void onPixels(uint8_t part, const uint8_t *data, uint16_t size, const ArtNetRemoteInfo &remote)
{
    if (!s_inControl)
    {
        s_inControl = true;
        logPrintf("%s: artnet: Art-Net from %s: pixels in control\n", timeToString().c_str(),
                  remote.ip.toString().c_str());
    }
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
            logPrintf("%s: artnet: pixels: %u frames in 5 s%s, dimmer %u\n", timeToString().c_str(),
                      (unsigned)s_framesShown, syncMode() ? " (ArtSync)" : "", s_pixelDimmer);
        s_framesShown = 0;
        s_lastPixelLogMs = millis();
    }
}

void artnetSetup()
{
    const ShowSettings &s = g_showSettings;
    s_artnet.begin();
    s_artnet.setArtPollReplyConfigShortName("Uzumaru Show");
    if (s.mode == SHOW_MODE_PIXELS)
    {
        s_artnet.setArtPollReplyConfigLongName("Uzumaru Show: Fibonacci spiral LED lamp, pixel mode");
        s_partCount = pixelUniverseCount(s.startAddress);
        for (uint8_t part = 0; part < s_partCount; part++)
            s_artnet.subscribeArtDmxUniverse((uint16_t)(s.universe + part),
                                             [part](const uint8_t *data, uint16_t size, const ArtDmxMetadata &,
                                                    const ArtNetRemoteInfo &remote)
                                             { onPixels(part, data, size, remote); });
        s_artnet.subscribeArtSync([](const ArtNetRemoteInfo &)
                                  {
                                      s_lastSyncMs = millis();
                                      if (s_partsIn)
                                          showPixelFrame();
                                  });
        logPrintf("%s: artnet: pixel mode: dimmer at universe %u address %u, 256 pixels (centre outward) "
                  "over universes %u-%u\n",
                  timeToString().c_str(), s.universe, s.startAddress, s.universe, s.universe + s_partCount - 1);
        return;
    }
    s_artnet.setArtPollReplyConfigLongName("Uzumaru Show: Fibonacci spiral LED lamp, profile 1");
    s_artnet.subscribeArtDmxUniverse(s.universe, onDmx);
    logPrintf("%s: artnet: profile 1 on universe %u, start address %u\n", timeToString().c_str(), s.universe,
              s.startAddress);
}

void artnetPoll()
{
    // One datagram per parse(): drain what is waiting (VJ software may broadcast
    // many universes), bounded so rendering never stalls.
    for (uint8_t n = 0; n < 16 && s_artnet.parse() != art_net::OpCode::NoPacket; n++)
    {
    }
    if (g_showSettings.mode == SHOW_MODE_PIXELS)
    {
        pixelsPoll();
        return;
    }
    if (s_logPending && millis() - s_lastLogMs >= ARTNET_LOG_INTERVAL_MS)
    {
        s_logPending = false;
        s_lastLogMs = millis();
        logProfile1(s_applied);
    }
}
#endif
