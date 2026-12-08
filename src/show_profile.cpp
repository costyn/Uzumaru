#include <string.h>

#include "show_profile.h"
#include "globals.h"
#include "palettes.h"

// The playlist order of December 2026. APPEND ONLY: saved desk scenes refer
// to these numbers.
const char *const gGoboNames[] = {
    "Uzumaki", "Parastichy", "Bloom", "SeedRunners", "Ripples", "Vortex", "ColorWheel", "Emitter",
    "SwirlFibonacci", "Pacifica", "PolarNoise", "Octopus", "PolarLights", "SunRadiation", "DriftRose",
    "hypnoticWings", "hypnoticWaves", "DigitalRain", "SoftTwinkles", "cylindrical_Pattern", "FireComets",
    "Swirl", "DiagonalPattern", "spiralCylinderWave", "RGBTunnel", "Flower", "Distortion_Waves_cylinder",
    "colorwaves", "Distortion_Waves_planar", "FireButterfly", "Spiral2", "pride", "pridePalette",
    "RGB_Caleidoscope2", "RGB_Caleidoscope1", "RGB_hiphotic", "Spiral", "fire2021",
};
const uint8_t gGoboCount = sizeof(gGoboNames) / sizeof(gGoboNames[0]);

// Palettes ordered from bright to dark (share of the gradient darker than 40/255),
// so the palettes with dark stretches, which leave some gobos mostly dark, come
// last. APPEND ONLY, like the gobos.
const char *const gMacroNames[] = {
    "Coral_reef_gp", "es_pinksplash_07_gp", "Fuschia_7_gp", "Magenta_Evening_gp", "Sunset", "Yellowout",
    "Analogous", "Splash", "Pastel", "Beech", "Sherbet", "Hult", "Hult64", "Rewhi", "Tertiary", "Cyane",
    "Yelblu", "Orange & Teal", "Orangery", "C9", "Sakura", "Atlantica", "C9 2", "C9 New", "Temperature",
    "Aurora 2", "Retro Clown", "Candy", "Toxy Reaf", "Fairy Reaf", "Pink Candy", "Red Tide", "Red & Blue",
    "Drywet", "Red Reaf", "Light Pink", "Aurora", "Lite Light", "es_ocean_breeze_068_gp", "Sunset2", "Jul",
    "Aqua Flash", "Breeze", "Red Flash", "Magenta", "Tiamat", "Yelmag", "Landscape", "Departure", "Autumn",
    "Icefire", "Magred", "Fire", "Red Shift", "es_emerald_dragon_08_gp", "Beach", "Grintage", "fire_gp",
    "Blink Red", "Yelblu Hot", "Candy2", "Rivendell", "Semi Blue", "Vintage",
};
const uint8_t gMacroCount = sizeof(gMacroNames) / sizeof(gMacroNames[0]);

int16_t goboPatternIndex(uint8_t gobo)
{
    if (gobo >= gGoboCount)
        return -1;
    for (uint8_t i = 0; i < gPatternCount; i++)
        if (!strcmp(gPatterns[i].name, gGoboNames[gobo]))
            return i;
    return -1;
}

int16_t macroPaletteIndex(uint8_t macro)
{
    if (macro >= gMacroCount)
        return -1;
    for (uint8_t i = 0; i < gGradientPaletteCount; i++)
        if (!strcmp(paletteNames[i], gMacroNames[macro]))
            return i;
    return -1;
}

// 0 = default (-1); then 3 DMX values per entry; past the end: the last entry.
static int16_t listEntry(uint8_t value, uint8_t count)
{
    if (value == 0)
        return -1;
    return min((value - 1) / 3, count - 1);
}

Profile1 decodeProfile1(const uint8_t ch[PROFILE1_CHANNELS])
{
    Profile1 p;
    // Square-law dimmer curve: the eye sees light roughly logarithmically, so a linear
    // fader puts all the visible change in its bottom half. Any value above 0 stays lit.
    uint32_t d = ch[0];
    uint32_t curved = (d * d * MAX_BRIGHTNESS + 65025 / 2) / 65025;
    p.brightness = d > 0 && curved == 0 ? 1 : curved;
    p.gobo = listEntry(ch[1], gGoboCount);

    // 0 = default; 1-126 reverse (1 fastest); 127-129 stopped; 130-255 forward
    uint8_t s = ch[2];
    if (s == 0)
        p.speed = DEFAULT_ANIMATION_SPEED;
    else if (s <= 126)
        p.speed = MIN_ANIMATION_SPEED * (127 - s) / 126.0f;
    else if (s <= 129)
        p.speed = 0;
    else
        p.speed = MAX_ANIMATION_SPEED * (s - 129) / 126.0f;

    p.macro = listEntry(ch[3], gMacroCount);
    p.colour = {CRGB(ch[4], ch[5], ch[6]), ch[7], ch[8]};

    // 0 = default; 1 = hard cut; 2-255 up to 10 s
    uint8_t x = ch[9];
    p.crossfadeMs = x == 0 ? CROSSFADE_TIME : x == 1 ? 0 : (uint16_t)((uint32_t)(x - 1) * 10000 / 254);
    return p;
}

bool artnetMergeDmx(uint8_t dst[PROFILE1_CHANNELS], const uint8_t *data, uint16_t size, uint16_t startAddress)
{
    bool changed = false;
    for (uint16_t i = 0; i < PROFILE1_CHANNELS; i++)
    {
        uint32_t at = (uint32_t)startAddress - 1 + i; // 0-based slot in the packet
        if (startAddress == 0 || at >= size)
            break; // desks may send short packets: the rest keep their value
        if (dst[i] != data[at])
        {
            dst[i] = data[at];
            changed = true;
        }
    }
    return changed;
}

uint8_t profile1Changes(const Profile1 &a, const Profile1 &b)
{
    uint8_t m = 0;
    if (a.brightness != b.brightness)
        m |= PROFILE1_CHANGED_BRIGHTNESS;
    if (a.gobo != b.gobo)
        m |= PROFILE1_CHANGED_GOBO;
    if (a.speed != b.speed)
        m |= PROFILE1_CHANGED_SPEED;
    if (a.macro != b.macro)
        m |= PROFILE1_CHANGED_MACRO;
    if (a.colour.colour != b.colour.colour || a.colour.amount != b.colour.amount ||
        a.colour.desaturate != b.colour.desaturate)
        m |= PROFILE1_CHANGED_COLOUR;
    if (a.crossfadeMs != b.crossfadeMs)
        m |= PROFILE1_CHANGED_CROSSFADE;
    return m;
}
