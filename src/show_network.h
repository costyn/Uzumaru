// Wired Ethernet for the Show edition: a W5500 on SPI, through the ESP32
// core's ETH.h, so lwIP does all networking (the W5500's own TCP/IP stack is
// not used; Ethernet.h would use it and fails silently on the ESP32).
// After https://blog.hirnschall.net/esp32-w5500-ethernet/
#ifndef SHOW_NETWORK_H
#define SHOW_NETWORK_H

void networkSetup();
bool networkConnected(); // link up and an IP address from DHCP
void networkLogStatus(); // task callback: until there is an IP, say what the W5500 reports

#endif
