// Show edition, pixel mode: a master dimmer and 256 RGB pixels, numbered from the
// centre outward (seed order, ledRank), over as many universes as they need.
// Pure functions, so the desktop renderer can test them (`preview --selftest`).
//
// The dimmer sits at the start address of the first universe; pixels follow and
// never straddle two universes: with start address 1, universe U holds the dimmer and
// pixels 1-170 (channels 2-511), universe U+1 holds pixels 171-256 (channels 1-258).
#ifndef SHOW_PIXELS_H
#define SHOW_PIXELS_H

#include <stdint.h>
#include <FastLED.h>

#define PIXEL_COUNT 256
#define PIXELS_PER_FULL_UNIVERSE 170 // 510 of 512 channels

// Pixels that fit in universe `part` (0 = the first) for this start address.
uint16_t pixelsInPart(uint8_t part, uint16_t startAddress);
// The pixel numbered first in universe `part` (0-based), and its first channel (1-based).
uint16_t pixelPartFirst(uint8_t part, uint16_t startAddress);
uint16_t pixelPartFirstChannel(uint8_t part, uint16_t startAddress);
// How many universes the dimmer and all pixels need (2 for start address 1).
uint8_t pixelUniverseCount(uint16_t startAddress);

// Physical LED for pixel n (centre outward).
uint8_t pixelLed(uint16_t pixel);

// Copy what a DMX packet (sACN or Art-Net) for universe `part` carries into the frame (physical LED
// order) and, for part 0, the dimmer. Channels the packet doesn't reach keep their value.
void pixelsMergeDmx(uint8_t part, const uint8_t *data, uint16_t size, uint16_t startAddress, uint8_t &dimmer,
                    CRGB *frame);

// Square-law dimmer curve shared with profile 1: DMX 0-255 -> brightness 0-MAX_BRIGHTNESS.
uint8_t dimmerCurve(uint8_t dmx);

#endif
