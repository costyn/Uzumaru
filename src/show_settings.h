// Show edition settings, chosen on the web page and kept in flash (NVS):
// which DMX mode the lamp listens in, its universe and start address.
#ifndef SHOW_SETTINGS_H
#define SHOW_SETTINGS_H

#include <stdint.h>

enum ShowMode : uint8_t
{
    SHOW_MODE_PROFILE1 = 0, // 10 channels: gobos, macros, colour override
    SHOW_MODE_PIXELS = 1,   // master dimmer + 256 RGB pixels over 2 universes
};

struct ShowSettings
{
    uint8_t mode;
    uint16_t universe;     // Art-Net port address 0-32767 (net, subnet, universe)
    uint16_t startAddress; // 1-based
};

extern ShowSettings g_showSettings;

void settingsLoad(); // defaults from the board header if nothing is saved
// Checks the values; on success saves them and returns nullptr, else the reason.
const char *settingsSave(const ShowSettings &s);
const char *showModeName(uint8_t mode);

#endif
