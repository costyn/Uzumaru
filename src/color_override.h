// Colour override and desaturation, applied to the mixed frame before it goes
// to the LEDs, so it works for every pattern and through crossfades.
#ifndef COLOR_OVERRIDE_H
#define COLOR_OVERRIDE_H

#include <FastLED.h>
#include "controls.h"

// Each LED keeps its brightness (max of r, g, b) and takes o.colour, mixed in by
// o.amount; then o.desaturate pulls it towards white of the same brightness.
// amount 0 and desaturate 0 leave the frame untouched.
void applyColorOverride(CRGB *leds, uint16_t count, const ColorOverride &o);

#endif
