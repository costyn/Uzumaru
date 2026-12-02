// Show edition, DMX profile 1 ("gobo" mode): the channel decoding and the
// stable gobo (pattern) and colour macro (palette) lists. Pure functions, so
// the desktop renderer can test them (`preview --selftest`).
// Channel map: docs/show/DMX_CHART.md (generated with `preview --dmx-chart`).
#ifndef SHOW_PROFILE_H
#define SHOW_PROFILE_H

#include <stdint.h>
#include "controls.h"

#define PROFILE1_CHANNELS 10

// Gobo n is gGoboNames[n]; macro n is gMacroNames[n]. Numbers stay stable for
// saved desk scenes: only ever APPEND to these lists.
extern const char *const gGoboNames[];
extern const uint8_t gGoboCount;
extern const char *const gMacroNames[];
extern const uint8_t gMacroCount;

// Index into gPatterns / gGradientPalettes, or -1 if the name no longer exists.
int16_t goboPatternIndex(uint8_t gobo);
int16_t macroPaletteIndex(uint8_t macro);

struct Profile1
{
    uint8_t brightness;
    int16_t gobo;  // -1 = autoplay, else a gobo number
    float speed;
    int16_t macro; // -1 = automatic palette cycling, else a macro number
    ColorOverride colour;
    uint16_t crossfadeMs; // 0 = hard cut
};

Profile1 decodeProfile1(const uint8_t ch[PROFILE1_CHANNELS]);

// Which parts of the decoded profile differ, so only those controls are touched
// (re-setting an unchanged crossfade time would stall a running crossfade).
#define PROFILE1_CHANGED_BRIGHTNESS 0x01
#define PROFILE1_CHANGED_GOBO 0x02
#define PROFILE1_CHANGED_SPEED 0x04
#define PROFILE1_CHANGED_MACRO 0x08
#define PROFILE1_CHANGED_COLOUR 0x10
#define PROFILE1_CHANGED_CROSSFADE 0x20
#define PROFILE1_CHANGED_ALL 0x3F
uint8_t profile1Changes(const Profile1 &a, const Profile1 &b);

// Copy the profile's channels present in an Art-Net packet (DMX data, `size`
// bytes, our channels starting at 1-based `startAddress`) into dst; channels
// the packet doesn't reach keep their value. True if anything changed.
bool artnetMergeDmx(uint8_t dst[PROFILE1_CHANNELS], const uint8_t *data, uint16_t size, uint16_t startAddress);

#endif
