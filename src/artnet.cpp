#ifdef UZUMARU_ARTNET
#include "globals.h" // FastLED before ArtNet, as the library asks
#include <ArtnetETH.h>

#include "artnet.h"
#include "controls.h"
#include "show_profile.h"

static ArtnetETHReceiver s_artnet;
// Last values of our channels. Channels a short packet doesn't reach keep theirs.
static uint8_t s_channels[PROFILE1_CHANNELS] = {0};
static bool s_inControl = false; // false until the first packet: the lamp runs its own playlist

static void applyProfile1(const Profile1 &p)
{
    controlSetBrightness(p.brightness, true);
    controlSetCrossfadeMs(p.crossfadeMs); // before the gobo, so a cut is a cut
    controlSetAutoplay(p.gobo < 0);
    if (p.gobo >= 0)
    {
        int16_t pattern = goboPatternIndex(p.gobo);
        if (pattern >= 0)
            controlSelectPattern(pattern);
    }
    controlSetSpeed(p.speed);
    controlSelectPalette(p.macro < 0 ? -1 : macroPaletteIndex(p.macro));
    controlSetColorOverride(p.colour);
}

static void onDmx(const uint8_t *data, uint16_t size, const ArtDmxMetadata &, const ArtNetRemoteInfo &remote)
{
    bool changed = artnetMergeDmx(s_channels, data, size, DMX_START_ADDRESS);
    if (!s_inControl)
    {
        s_inControl = true;
        changed = true; // the first packet always applies, even if it is all zeros
        Serial.printf("%s: artnet: Art-Net from %s: DMX in control\n", timeToString().c_str(),
                      remote.ip.toString().c_str());
    }
    // A desk repeats the same values ~44 times a second: only act on changes.
    if (changed)
        applyProfile1(decodeProfile1(s_channels));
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
    s_artnet.parse();
}
#endif
