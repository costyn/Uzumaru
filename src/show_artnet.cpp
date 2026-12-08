#ifdef UZUMARU_ARTNET
#include "globals.h" // FastLED before ArtNet, as the library asks
#include <ArtnetETH.h>

#include "show_artnet.h"
#include "controls.h"
#include "show_profile.h"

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
    Serial.printf("%s: artnet: dimmer %u, gobo %s, speed %s, macro %s, colour (%u,%u,%u) amount %u, desaturate %u, "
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
    if (!artnetMergeDmx(s_channels, data, size, DMX_START_ADDRESS) && s_inControl)
        return;
    Profile1 p = decodeProfile1(s_channels);
    if (!s_inControl)
    {
        s_inControl = true;
        Serial.printf("%s: artnet: Art-Net from %s: DMX in control\n", timeToString().c_str(),
                      remote.ip.toString().c_str());
        applyProfile1(p, PROFILE1_CHANGED_ALL); // the first packet sets everything, even all zeros
        return;
    }
    applyProfile1(p, profile1Changes(s_applied, p));
}

void artnetSetup()
{
    s_artnet.begin();
    s_artnet.setArtPollReplyConfigShortName("Uzumaru Show");
    s_artnet.setArtPollReplyConfigLongName("Uzumaru Show: Fibonacci spiral LED lamp, profile 1");
    s_artnet.subscribeArtDmxUniverse((uint16_t)ARTNET_UNIVERSE, onDmx);
    Serial.printf("%s: artnet: listening on universe %d, start address %d\n", timeToString().c_str(),
                  ARTNET_UNIVERSE, DMX_START_ADDRESS);
}

void artnetPoll()
{
    // One datagram per parse(): drain what is waiting (VJ software may broadcast
    // many universes), bounded so rendering never stalls.
    for (uint8_t n = 0; n < 16 && s_artnet.parse() != art_net::OpCode::NoPacket; n++)
    {
    }
    if (s_logPending && millis() - s_lastLogMs >= ARTNET_LOG_INTERVAL_MS)
    {
        s_logPending = false;
        s_lastLogMs = millis();
        logProfile1(s_applied);
    }
}
#endif
