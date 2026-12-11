// The control layer: the one way inputs (the encoder, sACN or Art-Net) change what the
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
// Never restarts a running timer. on + nextNow: change pattern straight away
// (the knob); otherwise the current pattern gets a full SECONDS_PER_PATTERN.
void controlSetAutoplay(bool on, bool nextNow = true);
bool controlAutoplay();
// -1 = automatic palette cycling, else gGradientPalettes[index] (blended in).
void controlSelectPalette(int16_t index);
// 0 = hard cut between patterns.
void controlSetCrossfadeMs(uint16_t ms);
void controlSetColorOverride(const ColorOverride &o);
// Hold the current frame (true) or carry on (false). Safe from any task: during a
// firmware update, flash writes make the animation stutter.
void controlFreezeLeds(bool frozen);
// Pixel mode: show this frame (physical LED order) instead of the patterns, from now on.
void controlPixelFrame(const CRGB *frame);
// Stop rendering and send the LEDs black (before a restart, so none is mid-frame).
void controlStopLeds();

// What the controls are set to now, for the web page. Safe to call from the web server's
// task (plain reads; a value may be a frame old).
struct ControlState
{
    uint8_t brightness;  // where it is going (0 = off)
    float speed;
    uint8_t pattern;     // the one chosen: showing, fading in, or waiting for the fade to end
    bool autoplay;
    int32_t nextPatternMs; // autoplay: until the next change, else -1
    uint8_t palette;     // gGradientPalettes index
    bool paletteAuto;    // palettes change by themselves
    uint16_t crossfadeMs;
    ColorOverride colour;
};
ControlState controlState();

#endif
