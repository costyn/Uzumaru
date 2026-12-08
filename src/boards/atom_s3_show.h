// M5Stack Atom S3 Lite in the Show edition: PoE power, W5500 Ethernet, Art-Net
// control, no encoder. Selected with -D UZUMARU_BOARD_ATOM_S3_SHOW
// (env m5stack_atoms3_show), included from config.h.
#ifndef BOARD_ATOM_S3_SHOW_H
#define BOARD_ATOM_S3_SHOW_H

#define BOARD_NAME "M5Stack Atom S3 Lite (Show)"
#define HAS_ENCODER 0
#define DATA_PIN 8 // LED data out: same pin as the home lamp, so the breakout board fits
// PoE splitter: 5 V 2.4 A. The Atom and the W5500 take about 0.3 A.
#define MAX_POWER_MILLIAMPS 2000 // power budget for the LEDs

// W5500 module (powered from the 5 V; its own regulator makes 3.3 V).
// PLACEHOLDERS until the owner picks the pins on the breakout board.
#define W5500_SCK 5
#define W5500_MOSI 6
#define W5500_MISO 7
#define W5500_CS 38
#define W5500_INT 39
#define W5500_RST -1 // not connected

// Art-Net: until the addressing dashboard sets these
#define ARTNET_UNIVERSE 0 // net 0, subnet 0, universe 0
#define DMX_START_ADDRESS 1

#endif

// Costyn's prototype recycled breakoutboard notes (please ignore):
// G8 - breakout LV1/HV3 -> LED data
// G7 - breakout LV2 - MISO
// G6 - breakout LV4 - MOSI
// G5 - breakout LV3 - SCK
// G38 - breakout INT - INT
// G39 - breakout SCL - CS