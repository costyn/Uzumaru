#ifdef UZUMARU_SHOW
#include <ETH.h>
#include <SPI.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_eth_driver.h>
#include <esp_mac.h>

#include "show_network.h"
#include "show_settings.h"
#include "globals.h"
#include "version.h"

#define AP_AFTER_DOWN_MS 10000 // Ethernet down this long: start the setup access point
#define LINK_MODE_SWITCH_S 5   // no link this long: try the other link mode
#define LINK_LOCAL_AFTER_S 15  // DHCP, link up, no answer this long: a link-local address
#define DHCP_RETRY_S 300       // on a link-local address: ask DHCP again this often

static SPIClass s_ethSPI(HSPI); // a dedicated SPI bus for the W5500
static volatile bool s_linkUp = false;
static bool s_mdnsStarted = false;
static bool s_waitingLogged = false;
static char s_hostname[NET_NAME_MAX + 1];
static bool s_fixedLink = false; // false: auto-negotiate; true: fixed 100 Mbit half duplex
static uint8_t s_noLinkSeconds = 0;
static uint32_t s_downSinceMs = 0; // when Ethernet (link + address) was last lost, 0 = up
static bool s_apActive = false;
// A self-assigned 169.254.x.y address (RFC 3927, without its conflict check: one lamp per
// cable is the use case), so a laptop on the same cable reaches the lamp. lwIP's AutoIP
// would do this, but Arduino-ESP32's prebuilt IDF has it compiled out.
static bool s_linkLocal = false;
static uint16_t s_noAddressSeconds = 0;
static uint16_t s_linkLocalSeconds = 0;

static uint32_t hostOrder(const IPAddress &ip)
{
    return (uint32_t)ip[0] << 24 | (uint32_t)ip[1] << 16 | (uint32_t)ip[2] << 8 | ip[3];
}

static IPAddress toIp(uint32_t ip)
{
    return IPAddress(ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
}

static void onNetworkEvent(arduino_event_id_t event, arduino_event_info_t)
{
    const char *SGN = "network";
    switch (event)
    {
    case ARDUINO_EVENT_ETH_START:
        ETH.setHostname(s_hostname);
        logPrintf("%s: %s: Ethernet started as %s\n", timeToString().c_str(), SGN, s_hostname);
        break;
    case ARDUINO_EVENT_ETH_CONNECTED:
        s_linkUp = true;
        logPrintf("%s: %s: link up\n", timeToString().c_str(), SGN);
        break;
    case ARDUINO_EVENT_ETH_GOT_IP:
        logPrintf("%s: %s: %s IP %s\n", timeToString().c_str(), SGN,
                  s_linkLocal ? "link-local" : g_netSettings.dhcp ? "got" : "static",
                  ETH.localIP().toString().c_str());
        break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
        s_linkUp = false;
        logPrintf("%s: %s: link down\n", timeToString().c_str(), SGN);
        break;
    case ARDUINO_EVENT_ETH_STOP:
        s_linkUp = false;
        logPrintf("%s: %s: Ethernet stopped\n", timeToString().c_str(), SGN);
        break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
        logPrintf("%s: %s: a device joined the setup access point\n", timeToString().c_str(), SGN);
        break;
    default:
        break;
    }
}

void networkSetup()
{
    const NetSettings &n = g_netSettings;
    // Ethernet only, until the setup access point is needed
    WiFi.mode(WIFI_OFF);
    btStop();
    if (n.hostname[0])
        strlcpy(s_hostname, n.hostname, sizeof s_hostname);
    else
    {
        // uzumaru-show-XXXX, from the last two MAC bytes (the same for Ethernet), so two lamps differ
        uint8_t mac[6];
        esp_read_mac(mac, ESP_MAC_ETH);
        snprintf(s_hostname, sizeof s_hostname, "uzumaru-show-%02x%02x", mac[4], mac[5]);
    }
    logPrintf("%s: network: W5500 on SCK %d, MOSI %d, MISO %d, CS %d, INT %d, RST %d\n", timeToString().c_str(),
              W5500_SCK, W5500_MOSI, W5500_MISO, W5500_CS, W5500_INT, W5500_RST);
    s_ethSPI.begin(W5500_SCK, W5500_MISO, W5500_MOSI, W5500_CS);
    Network.onEvent(onNetworkEvent);
    // The INT pin matters: without it the driver misses incoming packets (DHCP replies).
    if (!ETH.begin(ETH_PHY_W5500, 0, W5500_CS, W5500_INT, W5500_RST, s_ethSPI))
    {
        logPrintf("%s: network: W5500 not found (check the wiring)\n", timeToString().c_str());
        return;
    }
    if (!n.dhcp)
    {
        char ip[16], subnet[16], gateway[16];
        formatIp(n.ip, ip);
        formatIp(n.subnet, subnet);
        formatIp(n.gateway, gateway);
        bool ok = ETH.config(toIp(n.ip), toIp(n.gateway), toIp(n.subnet), toIp(n.dns1), toIp(n.dns2));
        logPrintf("%s: network: static address %s, subnet %s, gateway %s%s\n", timeToString().c_str(), ip, subnet,
                  gateway, ok ? "" : " (could NOT be set)");
    }
    s_downSinceMs = millis();
}

uint32_t networkIp()
{
    if (!s_linkUp)
        return 0;
    return hostOrder(ETH.localIP());
}

const char *networkHostname()
{
    return s_hostname;
}

// The driver takes link settings only while stopped: stop, configure, start.
// The network interface (and so the sockets) stays as it is.
static void setLinkMode(bool fixed)
{
    esp_eth_handle_t eth = ETH.handle();
    if (!eth || esp_eth_stop(eth) != ESP_OK)
        return;
    bool autoNegotiate = !fixed;
    esp_eth_ioctl(eth, ETH_CMD_S_AUTONEGO, &autoNegotiate);
    if (fixed)
    {
        eth_speed_t speed = ETH_SPEED_100M;
        eth_duplex_t duplex = ETH_DUPLEX_HALF;
        esp_eth_ioctl(eth, ETH_CMD_S_SPEED, &speed);
        esp_eth_ioctl(eth, ETH_CMD_S_DUPLEX_MODE, &duplex);
    }
    esp_err_t err = esp_eth_start(eth);
    s_fixedLink = fixed;
    logPrintf("%s: network: no Ethernet link, now trying %s%s\n", timeToString().c_str(),
              fixed ? "fixed 100 Mbit/s half duplex" : "auto-negotiation", err == ESP_OK ? "" : " (start FAILED)");
}

static void startMdns()
{
    // From the task, not the network event handler: <hostname>.local, on Ethernet and the access point
    if (s_mdnsStarted)
        return;
    s_mdnsStarted = MDNS.begin(s_hostname);
    if (s_mdnsStarted)
    {
        MDNS.addService("http", "tcp", 80); // the web page and firmware update
        // "This is an Uzumaru", whatever its name: tools/fleet.py finds the lamps by this
        MDNS.addService("uzumaru", "tcp", 80);
        MDNS.addServiceTxt("uzumaru", "tcp", "version", g_firmwareVersion);
        MDNS.addServiceTxt("uzumaru", "tcp", "board", BOARD_NAME);
    }
    logPrintf("%s: network: mDNS %s.local %s\n", timeToString().c_str(), s_hostname,
              s_mdnsStarted ? "started" : "FAILED");
}

static void startAccessPoint()
{
    const NetSettings &n = g_netSettings;
    const char *ssid = n.apSsid[0] ? n.apSsid : s_hostname;
    WiFi.mode(WIFI_AP);
    s_apActive = WiFi.softAP(ssid, n.apPassword);
    logPrintf("%s: network: no Ethernet for %u s: setup access point \"%s\" %s, web page at http://%s/\n",
              timeToString().c_str(), AP_AFTER_DOWN_MS / 1000, ssid, s_apActive ? "started" : "FAILED to start",
              WiFi.softAPIP().toString().c_str());
    if (!s_apActive)
        WiFi.mode(WIFI_OFF);
    else
        startMdns();
}

static void stopAccessPoint()
{
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    s_apActive = false;
    logPrintf("%s: network: Ethernet is back, setup access point stopped\n", timeToString().c_str());
}

// 169.254.1.0 - 169.254.254.255, from the MAC, so a lamp keeps its address from boot to boot
static void startLinkLocal()
{
    uint8_t mac[6];
    ETH.macAddress(mac);
    IPAddress ip(169, 254, 1 + mac[4] % 254, mac[5]);
    s_linkLocal = ETH.config(ip, IPAddress(0, 0, 0, 0), IPAddress(255, 255, 0, 0));
    s_linkLocalSeconds = 0;
    logPrintf("%s: network: no DHCP answer for %u s: link-local address %s%s (http://%s.local/ from a computer on "
              "the same cable)\n",
              timeToString().c_str(), LINK_LOCAL_AFTER_S, ip.toString().c_str(), s_linkLocal ? "" : " FAILED",
              s_hostname);
}

static void backToDhcp(const char *why)
{
    s_linkLocal = false;
    s_noAddressSeconds = 0;
    ETH.config(IPAddress(0, 0, 0, 0)); // 0.0.0.0: DHCP again
    logPrintf("%s: network: %s, asking DHCP again\n", timeToString().c_str(), why);
}

void networkTick()
{
    if (s_linkLocal)
    {
        // Plugged into another network (the link went down), or the DHCP server may be back
        if (!s_linkUp)
            backToDhcp("link down");
        else if (++s_linkLocalSeconds >= DHCP_RETRY_S)
            backToDhcp("link-local for a while");
    }
    const bool up = networkIp() != 0;
    if (up && !s_linkLocal)
    {
        s_downSinceMs = 0;
        s_noLinkSeconds = 0;
        s_noAddressSeconds = 0;
        s_waitingLogged = false;
        if (s_apActive)
            stopAccessPoint();
        startMdns();
        return;
    }
    if (up) // link-local: reachable over the cable; the access point stays for everyone else
    {
        startMdns();
        return;
    }
    if (!s_downSinceMs)
        s_downSinceMs = millis();
    if (!s_apActive && millis() - s_downSinceMs >= AP_AFTER_DOWN_MS)
        startAccessPoint();

    if (s_linkUp || ETH.linkUp())
    {
        s_noLinkSeconds = 0;
        if (g_netSettings.dhcp && ++s_noAddressSeconds >= LINK_LOCAL_AFTER_S)
        {
            startLinkLocal();
            return;
        }
        if (!s_waitingLogged)
            logPrintf("%s: network: link up (%u Mbit/s, %s duplex, %s), waiting for %s\n", timeToString().c_str(),
                      ETH.linkSpeed(), ETH.fullDuplex() ? "full" : "half", s_fixedLink ? "fixed" : "auto-negotiated",
                      g_netSettings.dhcp ? "DHCP" : "the address");
        s_waitingLogged = true;
        return; // no IP: the DHCP server, or the INT pin (incoming packets are signalled on it)
    }
    s_noAddressSeconds = 0;
    // No link for LINK_MODE_SWITCH_S: try the other link mode. Some ports never
    // finish auto-negotiation with the W5500 (a FRITZ!Box 7590 here) but link at
    // a fixed speed; half duplex, because a port that auto-negotiates and sees a
    // fixed partner assumes half duplex. Auto-negotiation is tried first, and
    // again whenever the link is lost, so it is used wherever it works.
    if (++s_noLinkSeconds < LINK_MODE_SWITCH_S)
        return;
    s_noLinkSeconds = 0;
    s_waitingLogged = false;
    setLinkMode(!s_fixedLink);
}

// The Show edition's Wi-Fi is only the setup access point: nothing to join, so no scan
void networkScanStart() {}
int networkScanResults(NetScanResult *, int) { return -2; }

NetStatus networkStatus()
{
    NetStatus s = {};
    s.linkUp = s_linkUp;
    if (s.linkUp)
    {
        s.speedMbps = ETH.linkSpeed();
        s.fullDuplex = ETH.fullDuplex();
    }
    s.fixedLink = s_fixedLink;
    s.linkLocal = s_linkLocal;
    s.ip = networkIp();
    if (s.ip)
    {
        s.subnet = hostOrder(ETH.subnetMask());
        s.gateway = hostOrder(ETH.gatewayIP());
        s.dns1 = hostOrder(ETH.dnsIP());
    }
    ETH.macAddress(s.mac);
    s.apActive = s_apActive;
    if (s.apActive)
    {
        s.apIp = hostOrder(WiFi.softAPIP());
        s.apClients = WiFi.softAPgetStationNum();
    }
    return s;
}
#endif
