// Art-Net receiver for the Show edition (hideakitai/ArtNet): hands each universe's
// data to show_dmx.cpp. Used when the web page's protocol is Art-Net.
#ifndef SHOW_ARTNET_H
#define SHOW_ARTNET_H

#include <stdint.h>

// Listen to `count` universes from `universe` (Art-Net port addresses).
void artnetSetup(uint16_t universe, uint8_t count, bool pixels);
void artnetPoll(); // reads the waiting packets (up to 16)

#endif
