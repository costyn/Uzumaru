// sACN (E1.31) receiver for the Show edition: a UDP socket on port 5568 that joins
// the multicast group of each universe (IGMP, so a snooping switch sends the lamp
// only those) and also takes unicast. Hands data to show_dmx.cpp. Packet reading
// and source choice are in show_e131.cpp.
#ifndef SHOW_SACN_H
#define SHOW_SACN_H

#include <stdint.h>

void sacnSetup(uint16_t universe, uint8_t count);
void sacnPoll(); // opens the socket once Ethernet has an address; reads the waiting packets

#endif
