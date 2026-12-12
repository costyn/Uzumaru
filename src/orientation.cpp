#include <FastLED.h>
#include "config.h"
#include "orientation.h"
#include "geometry.h"

uint8_t ledX[NUM_LEDS], ledY[NUM_LEDS], ledAngle[NUM_LEDS];
uint8_t g_quarterTurns = 0;
static volatile uint8_t s_requested = 0;

static uint8_t clampByte(int16_t v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// LED i shows the picture's point a turn back (anticlockwise) from where the LED is.
// y grows downward, so anticlockwise is (dx, dy) -> (dy, -dx).
static void turnTables(uint8_t quarterTurns)
{
    for (uint16_t i = 0; i < NUM_LEDS; i++)
    {
        int16_t dx = (int16_t)ledXUpright[i] - 128, dy = (int16_t)ledYUpright[i] - 128;
        for (uint8_t t = 0; t < quarterTurns; t++)
        {
            int16_t keep = dx;
            dx = dy;
            dy = -keep;
        }
        ledX[i] = clampByte(128 + dx);
        ledY[i] = clampByte(128 + dy);
        ledAngle[i] = ledAngleUpright[i] - 64 * quarterTurns; // 0 = up, clockwise
    }
    g_quarterTurns = quarterTurns;
}

static struct Upright
{
    Upright() { turnTables(0); } // before any pattern runs
} s_upright;

void orientationRequest(uint8_t quarterTurns) { s_requested = quarterTurns & 3; }
uint8_t orientationQuarterTurns() { return s_requested; }

void orientationUpdate()
{
    uint8_t want = s_requested;
    if (want != g_quarterTurns)
        turnTables(want);
}
