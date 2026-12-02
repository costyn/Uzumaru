#include "color_override.h"

void applyColorOverride(CRGB *leds, uint16_t count, const ColorOverride &o)
{
    if (o.amount == 0 && o.desaturate == 0)
        return; // untouched, bit for bit
    for (uint16_t i = 0; i < count; i++)
    {
        CRGB c = leds[i];
        if (o.amount)
        {
            // The pattern's brightness lights the override colour: the shape stays.
            uint8_t v = max(c.r, max(c.g, c.b));
            CRGB tinted = o.colour;
            tinted.nscale8(v);
            c = blend(c, tinted, o.amount);
        }
        if (o.desaturate)
        {
            uint8_t v = max(c.r, max(c.g, c.b));
            c = blend(c, CRGB(v, v, v), o.desaturate);
        }
        leds[i] = c;
    }
}
