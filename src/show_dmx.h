// DMX input for the Show edition, whatever carries it: the receivers (show_sacn.cpp,
// show_artnet.cpp) hand each universe's data here, and this applies it through the
// control layer: profile 1 (show_profile.h) or pixel mode (show_pixels.h), as set on
// the web page (show_settings.h).
#ifndef SHOW_DMX_H
#define SHOW_DMX_H

#include <stdint.h>

void dmxSetup(); // starts the receiver for the configured protocol
void dmxPoll();  // task callback, every 2 ms: reads waiting packets, shows pixel frames, logs

// From the receivers. `part` is the universe's place from the configured one (0, or 1 in
// pixel mode). `sourceIp` (host order) and `sourceName` (may be empty) are for the log.
void dmxReceived(uint8_t part, const uint8_t *data, uint16_t size, uint32_t sourceIp, const char *sourceName);
void dmxSync(); // ArtSync, or sACN universe synchronization: show the waiting pixel frame

// For the web page's status tab
struct DmxStatus
{
    bool inControl;     // DMX has arrived since boot (the playlist stopped listening to itself)
    uint32_t sourceIp;  // the last sender (host order)
    char sourceName[64];
    uint32_t lastPacketMs; // millis() of the last packet used, 0 = none
    uint16_t packetsPerSecond10; // tenths: a desk that only sends on changes may send ~1 a second
    uint16_t framesPerSecond;    // pixel mode
    uint32_t ignored;         // sACN: preview data, lower priority sources, out of order
};
DmxStatus dmxStatus();
void dmxCountIgnored();

// Profile 1: what the desk last set the controls to (for the control page, which shows which
// values still come from the desk). False before any DMX, and in pixel mode.
struct Profile1;
bool dmxDeskSettings(Profile1 &out);

#endif
