// Coordinate mapping helpers shared by all patterns.
#include "patterns.h"
#include "orientation.h"

// The 20x20 grid turned by the lamp's orientation (orientation.h): the grid point (x, y) goes to the
// point a turn further clockwise (y grows downward: (x, y) -> (19 - y, x) per quarter turn).
static void turnGrid(byte &x, byte &y)
{
    for (uint8_t t = 0; t < g_quarterTurns; t++)
    {
        byte keep = x;
        x = (NUM_ROWS_PLANAR - 1) - y;
        y = keep;
    }
}

// 90 degree counter clockwise rotated (the board's table lies on its side)
uint16_t XY_fibon_PLANAR(byte x, byte y)
{
    turnGrid(x, y);
    // newX, newY are the "rotated" coordinates
    byte newY = (NUM_COLS_PLANAR - 1) - x;
    byte newX = y;

    uint16_t ledsindex = pgm_read_word(
        FibonPlanarTable + (newY * NUM_COLS_PLANAR + newX));
    return ledsindex;
}

uint16_t XY_CYLINDER(byte x, byte y)
{ // calculate index in leds from XY coordinates for cylindrical mapping
    // x goes round the disc: the lamp's orientation turns it by a quarter of the columns per quarter turn
    if (g_quarterTurns && x < NUM_COLS_CYLINDER)
        x = (x + (g_quarterTurns * NUM_COLS_CYLINDER + 2) / 4) % NUM_COLS_CYLINDER;
    uint16_t ledsindex = pgm_read_word(FibonCilindrTable + y * NUM_COLS_CYLINDER + x);
    return (ledsindex);
}

void GammaCorrection(CRGB *ledBuffer)
{ // gamma correction function
    byte r, g, b;
    for (uint16_t i = 0; i < NUM_LEDS; i++)
    {
        r = ledBuffer[i].r;
        g = ledBuffer[i].g;
        b = ledBuffer[i].b;
        ledBuffer[i].r = pgm_read_byte(exp_gamma + r);
        ledBuffer[i].g = pgm_read_byte(exp_gamma + g);
        ledBuffer[i].b = pgm_read_byte(exp_gamma + b);
    }
}

bool patternNeedsInit(CRGB *ledBuffer)
{
    if (ledBuffer == buffer1 && g_buffer1InitNeeded)
    {
        g_buffer1InitNeeded = 0;
        return true;
    }
    if (ledBuffer == buffer2 && g_buffer2InitNeeded)
    {
        g_buffer2InitNeeded = 0;
        return true;
    }
    return false;
}
