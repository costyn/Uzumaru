// The control layer: the one way inputs (the encoder, Art-Net) change what the
// lamp shows. Implemented in main.cpp, which owns the tasks and buffers.
#ifndef CONTROLS_H
#define CONTROLS_H

#include <FastLED.h>

// Colour override applied to the mixed frame (see color_override.h).
// amount 0 and desaturate 0 leave the frame untouched.
struct ColorOverride
{
    CRGB colour;
    uint8_t amount;     // 0 = the pattern's own colours ... 255 = fully `colour`
    uint8_t desaturate; // 0 = normal ... 255 = white
};

extern ColorOverride g_colorOverride;

// immediate: jump there (a desk does its own fades); otherwise ease towards it.
void controlSetBrightness(uint8_t level, bool immediate);
void controlSetSpeed(float speed); // clamped to MIN/MAX_ANIMATION_SPEED
// Crossfade to the next (1) or previous (-1) pattern in the playlist.
void controlStepPattern(int8_t direction);
// Crossfade to gPatterns[index]. Does nothing if it is already showing or fading in.
void controlSelectPattern(uint8_t index);
void controlSetAutoplay(bool on); // never restarts a running timer
bool controlAutoplay();
// -1 = automatic palette cycling, else gGradientPalettes[index] (blended in).
void controlSelectPalette(int16_t index);
// 0 = hard cut between patterns.
void controlSetCrossfadeMs(uint16_t ms);
void controlSetColorOverride(const ColorOverride &o);

#endif
