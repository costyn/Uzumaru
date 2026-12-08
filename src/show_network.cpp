#ifdef UZUMARU_ARTNET
#include <ETH.h>
#include <SPI.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_eth_driver.h>

#include "show_network.h"
#include "globals.h"

static SPIClass s_ethSPI(HSPI); // a dedicated SPI bus for the W5500
static bool s_connected = false;
static bool s_mdnsStarted = false;
static char s_hostname[24];
static bool s_fixedLink = false; // false: auto-negotiate; true: fixed 100 Mbit half duplex

static void onNetworkEvent(arduino_event_id_t event, arduino_event_info_t)
{
    const char *SGN = "network";
    switch (event)
    {
    case ARDUINO_EVENT_ETH_START:
    {
        // uzumaru-show-XXXX, from the last two MAC bytes, so two lamps differ
        uint8_t mac[6];
        ETH.macAddress(mac);
        snprintf(s_hostname, sizeof s_hostname, "uzumaru-show-%02x%02x", mac[4], mac[5]);
        ETH.setHostname(s_hostname);
        logPrintf("%s: %s: Ethernet started as %s\n", timeToString().c_str(), SGN, s_hostname);
        break;
    }
    case ARDUINO_EVENT_ETH_CONNECTED:
        logPrintf("%s: %s: link up\n", timeToString().c_str(), SGN);
        break;
    case ARDUINO_EVENT_ETH_GOT_IP:
        s_connected = true;
        logPrintf("%s: %s: got IP %s\n", timeToString().c_str(), SGN, ETH.localIP().toString().c_str());
        break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
        s_connected = false;
        logPrintf("%s: %s: link down\n", timeToString().c_str(), SGN);
        break;
    case ARDUINO_EVENT_ETH_STOP:
        s_connected = false;
        logPrintf("%s: %s: Ethernet stopped\n", timeToString().c_str(), SGN);
        break;
    default:
        break;
    }
}

void networkSetup()
{
    // Ethernet only: the radios stay off
    WiFi.mode(WIFI_OFF);
    btStop();
    logPrintf("%s: network: W5500 on SCK %d, MOSI %d, MISO %d, CS %d, INT %d, RST %d\n", timeToString().c_str(),
              W5500_SCK, W5500_MOSI, W5500_MISO, W5500_CS, W5500_INT, W5500_RST);
    s_ethSPI.begin(W5500_SCK, W5500_MISO, W5500_MOSI, W5500_CS);
    Network.onEvent(onNetworkEvent);
    // The INT pin matters: without it the driver misses incoming packets (DHCP replies).
    if (!ETH.begin(ETH_PHY_W5500, 0, W5500_CS, W5500_INT, W5500_RST, s_ethSPI))
        logPrintf("%s: network: W5500 not found (check the wiring)\n", timeToString().c_str());
}

bool networkConnected()
{
    return s_connected;
}

// The driver takes link settings only while stopped: stop, configure, start.
// The network interface (and so the Art-Net socket) stays as it is.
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

void networkTick()
{
    if (s_connected)
    {
        // mDNS from the task, not the network event handler: <hostname>.local
        if (!s_mdnsStarted && s_hostname[0])
        {
            s_mdnsStarted = MDNS.begin(s_hostname);
            if (s_mdnsStarted)
                MDNS.addService("http", "tcp", 80); // the log page and firmware update
            logPrintf("%s: network: mDNS %s.local %s\n", timeToString().c_str(), s_hostname,
                      s_mdnsStarted ? "started" : "FAILED");
        }
        return;
    }
    if (ETH.linkUp())
    {
        logPrintf("%s: network: link up (%u Mbit/s, %s duplex, %s), waiting for DHCP\n", timeToString().c_str(),
                  ETH.linkSpeed(), ETH.fullDuplex() ? "full" : "half",
                  s_fixedLink ? "fixed" : "auto-negotiated");
        return; // no IP: the DHCP server, or the INT pin (incoming packets are signalled on it)
    }
    // No link for a whole tick (5 s): try the other link mode. Some ports never
    // finish auto-negotiation with the W5500 (a FRITZ!Box 7590 here) but link at
    // a fixed speed; half duplex, because a port that auto-negotiates and sees a
    // fixed partner assumes half duplex. Auto-negotiation is tried first, and
    // again whenever the link is lost, so it is used wherever it works.
    setLinkMode(!s_fixedLink);
}
#endif
