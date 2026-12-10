// Networking: Ethernet for the Show edition (show_network.cpp), Wi-Fi for home lamps
// (wifi_network.cpp), both behind this interface.
//
// The Show edition: a W5500 on SPI through the ESP32 core's ETH.h,
// so lwIP does all networking (the W5500's own TCP/IP stack is not used; Ethernet.h
// would use it and fails silently on the ESP32). After
// https://blog.hirnschall.net/esp32-w5500-ethernet/
//
// DHCP or a static address (g_netSettings). When Ethernet has been down for 10 s,
// a Wi-Fi access point starts so the web page can still be reached (to fix the
// network settings); it stops as soon as Ethernet is back. With DHCP and a link but no
// answer for 15 s, the lamp gives itself a link-local address (169.254.x.y), so a laptop
// on the same cable reaches it; the access point stays on meanwhile.
#ifndef SHOW_NETWORK_H
#define SHOW_NETWORK_H

#include <stdint.h>

void networkSetup();
// The lamp's address on its network (host order: Ethernet, or Wi-Fi on home lamps), else 0.
uint32_t networkIp();
const char *networkHostname();
void networkTick(); // task callback, every second: link modes, mDNS, the access point

struct NetStatus
{
    bool wifi;   // home lamps (wifi_network.cpp); else the Show edition's Ethernet (show_network.cpp)
    bool linkUp; // Wi-Fi: joined the saved network
    uint16_t speedMbps;
    bool fullDuplex;
    bool fixedLink; // the fallback link mode (see networkTick)
    bool linkLocal; // a self-assigned 169.254.x.y address: DHCP didn't answer
    uint32_t ip, subnet, gateway, dns1;
    uint8_t mac[6];
    bool apActive;
    uint32_t apIp;
    uint8_t apClients;
    int8_t rssi;  // Wi-Fi signal, dBm
    char ssid[33]; // Wi-Fi: the network joined
};
NetStatus networkStatus();

// Wi-Fi only: scan for networks for the page. Results: the count, or -1 while scanning, -2 if
// no scan ran (start one).
struct NetScanResult
{
    char ssid[33];
    int8_t rssi;
    bool open;
};
void networkScanStart();
// Wi-Fi only: join this network now (in g_netSettings, not saved: save it once joined).
void networkTryWifi(const char *ssid, const char *password);
int networkScanResults(NetScanResult *out, int max);

#endif
