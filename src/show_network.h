// Networking for the Show edition: a W5500 on SPI through the ESP32 core's ETH.h,
// so lwIP does all networking (the W5500's own TCP/IP stack is not used; Ethernet.h
// would use it and fails silently on the ESP32). After
// https://blog.hirnschall.net/esp32-w5500-ethernet/
//
// DHCP or a static address (g_netSettings). When Ethernet has been down for 10 s,
// a Wi-Fi access point starts so the web page can still be reached (to fix the
// network settings); it stops as soon as Ethernet is back.
#ifndef SHOW_NETWORK_H
#define SHOW_NETWORK_H

#include <stdint.h>

void networkSetup();
// The Ethernet address (host order) while the link is up and there is one, else 0.
uint32_t networkEthernetIp();
const char *networkHostname();
void networkTick(); // task callback, every second: link modes, mDNS, the access point

struct NetStatus
{
    bool linkUp;
    uint16_t speedMbps;
    bool fullDuplex;
    bool fixedLink; // the fallback link mode (see networkTick)
    uint32_t ip, subnet, gateway, dns1;
    uint8_t mac[6];
    bool apActive;
    uint32_t apIp;
    uint8_t apClients;
};
NetStatus networkStatus();

#endif
