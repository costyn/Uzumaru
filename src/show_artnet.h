// Art-Net control for the Show edition: DMX profile 1 (show_profile.h) on
// ARTNET_UNIVERSE from DMX_START_ADDRESS, applied through the control layer.
#ifndef SHOW_ARTNET_H
#define SHOW_ARTNET_H

void artnetSetup();
void artnetPoll(); // task callback: reads the waiting packets (up to 16)

#endif
