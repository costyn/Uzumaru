// Turning the picture for a lamp mounted sideways or upside down: 0, 90, 180 or 270 degrees
// clockwise. The patterns' coordinates turn, not the finished frame, so nothing is rounded twice:
// ledX, ledY and ledAngle (geometry.h) are turned copies of the upright tables, and the grid maps
// (XY_fibon_PLANAR, XY_CYLINDER in patterns/common.cpp) turn their grid. Patterns that only use the
// spiral's order (ledRank, physical order) don't turn; they have no up or down.
// Saved on the networked lamps (show_settings.cpp, System tab of the web page).
#ifndef ORIENTATION_H
#define ORIENTATION_H

#include <stdint.h>

// Any task: asks for a turn (0-3 quarter turns clockwise); the render loop takes it up.
void orientationRequest(uint8_t quarterTurns);
uint8_t orientationQuarterTurns(); // as asked for

// Render loop, before rendering: turns the tables when a new turn was asked for.
void orientationUpdate();

// The turn the tables and grid maps are at now (render loop and patterns)
extern uint8_t g_quarterTurns;

#endif
