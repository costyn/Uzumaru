#include "show_pixels.h"
#include "globals.h"
#include "geometry.h"

uint16_t pixelsInPart(uint8_t part, uint16_t startAddress)
{
    uint16_t before = pixelPartFirst(part, startAddress);
    if (before >= PIXEL_COUNT)
        return 0;
    // Part 0: the dimmer at startAddress, pixels from the next channel; later parts from channel 1
    uint16_t room = part == 0 ? (512 - startAddress) / 3 : PIXELS_PER_FULL_UNIVERSE;
    uint16_t left = PIXEL_COUNT - before;
    return room < left ? room : left;
}

uint16_t pixelPartFirst(uint8_t part, uint16_t startAddress)
{
    if (part == 0)
        return 0;
    uint16_t first = (512 - startAddress) / 3 + (part - 1) * PIXELS_PER_FULL_UNIVERSE;
    return first > PIXEL_COUNT ? PIXEL_COUNT : first;
}

uint16_t pixelPartFirstChannel(uint8_t part, uint16_t startAddress)
{
    return part == 0 ? startAddress + 1 : 1;
}

uint8_t pixelUniverseCount(uint16_t startAddress)
{
    uint8_t parts = 1;
    while (pixelPartFirst(parts, startAddress) < PIXEL_COUNT)
        parts++;
    return parts;
}

uint8_t pixelLed(uint16_t pixel)
{
    // ledRank maps LED -> seed number; invert it once
    static uint8_t ledForRank[NUM_LEDS];
    static bool ready = false;
    if (!ready)
    {
        for (uint16_t led = 0; led < NUM_LEDS; led++)
            ledForRank[pgm_read_byte(&ledRank[led])] = led;
        ready = true;
    }
    return ledForRank[pixel];
}

void pixelsMergeDmx(uint8_t part, const uint8_t *data, uint16_t size, uint16_t startAddress, uint8_t &dimmer,
                    CRGB *frame)
{
    if (part == 0 && size >= startAddress)
        dimmer = data[startAddress - 1];
    uint16_t first = pixelPartFirst(part, startAddress);
    uint16_t count = pixelsInPart(part, startAddress);
    uint16_t channel = pixelPartFirstChannel(part, startAddress) - 1; // 0-based index into data
    for (uint16_t i = 0; i < count; i++, channel += 3)
    {
        if (channel + 3 > size)
            break; // a short packet: the rest keep their colour
        frame[pixelLed(first + i)] = CRGB(data[channel], data[channel + 1], data[channel + 2]);
    }
}

// Square-law: the eye sees light roughly logarithmically, so a linear fader puts all the
// visible change in its bottom half. Any value above 0 stays lit.
uint8_t dimmerCurve(uint8_t dmx)
{
    uint32_t d = dmx;
    uint32_t curved = (d * d * MAX_BRIGHTNESS + 65025 / 2) / 65025;
    return d > 0 && curved == 0 ? 1 : curved;
}
