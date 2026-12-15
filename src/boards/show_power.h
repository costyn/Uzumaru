// The Show edition's LED power budget, apart from the rest of its board header so the GDTF fixture file
// (tools/preview/selftest.inc, built as a home lamp) can read it too.
// PoE splitter: 5 V 2.4 A. The Atom and the W5500 take about 0.3 A.
#ifndef BOARD_SHOW_POWER_H
#define BOARD_SHOW_POWER_H

#define SHOW_MAX_POWER_MILLIAMPS 2700 // power budget for the LEDs (FastLED's estimate; see ARCHITECTURE.md, Power)

#endif
