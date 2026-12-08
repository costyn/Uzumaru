#ifdef UZUMARU_ARTNET
#include <Preferences.h>

#include "show_settings.h"
#include "show_profile.h"
#include "globals.h"

ShowSettings g_showSettings = {SHOW_MODE_PROFILE1, ARTNET_UNIVERSE, DMX_START_ADDRESS};

static const char *NAMESPACE = "show";

const char *showModeName(uint8_t mode)
{
    return mode == SHOW_MODE_PIXELS ? "pixels" : "profile 1";
}

static const char *check(const ShowSettings &s)
{
    if (s.mode > SHOW_MODE_PIXELS)
        return "unknown mode";
    if (s.universe > 32767)
        return "universe must be 0-32767";
    if (s.startAddress < 1)
        return "start address must be 1 or more";
    if (s.mode == SHOW_MODE_PROFILE1 && s.startAddress > 512 - PROFILE1_CHANNELS + 1)
        return "profile 1 needs 10 channels: start address 1-503";
    if (s.startAddress > 512)
        return "start address must be 1-512";
    return nullptr;
}

void settingsLoad()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, true)) // read-only; fails if nothing was ever saved
        return;
    ShowSettings s = {prefs.getUChar("mode", g_showSettings.mode), prefs.getUShort("universe", g_showSettings.universe),
                      prefs.getUShort("address", g_showSettings.startAddress)};
    prefs.end();
    if (check(s) == nullptr)
        g_showSettings = s;
}

const char *settingsSave(const ShowSettings &s)
{
    const char *problem = check(s);
    if (problem)
        return problem;
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return "could not open the settings in flash";
    prefs.putUChar("mode", s.mode);
    prefs.putUShort("universe", s.universe);
    prefs.putUShort("address", s.startAddress);
    prefs.end();
    g_showSettings = s;
    return nullptr;
}
#endif
