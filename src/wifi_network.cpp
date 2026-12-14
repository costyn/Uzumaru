// Networking for home lamps: Wi-Fi, with the setup access point as the way in (as WLED does it).
//
// - A saved network: join it (DHCP or the static address from the settings). Not joined after
//   AP_AFTER_MS (wrong password, out of range, at a party): the setup access point opens, and
//   the lamp keeps trying the saved network every RETRY_MS. While someone is on the access
//   point it stops trying, because each attempt scans other channels and drops them.
// - No saved network (a fresh install that skipped the installer's Wi-Fi step): the access
//   point opens right away.
// - Joined: the access point closes, once nobody is on it.
// The page on either network (web/, show_web.cpp) scans for networks and saves the choice.
#if defined(UZUMARU_NETWORK) && !defined(UZUMARU_SHOW)
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_mac.h>

#include "show_network.h"
#include "show_settings.h"
#include "globals.h"
#include "version.h"

#define AP_AFTER_MS 15000 // not on the saved network this long: open the setup access point
#define RETRY_MS 20000    // meanwhile, try the saved network again this often

static char s_hostname[NET_NAME_MAX + 1];
static bool s_apActive = false;
static bool s_mdnsStarted = false;
static bool s_wasConnected = false;
static uint32_t s_downSinceMs = 0; // when the saved network was last lost (or boot), 0 = joined
static uint32_t s_lastAttemptMs = 0;

static uint32_t hostOrder(const IPAddress &ip)
{
    return (uint32_t)ip[0] << 24 | (uint32_t)ip[1] << 16 | (uint32_t)ip[2] << 8 | ip[3];
}

static IPAddress toIp(uint32_t ip)
{
    return IPAddress(ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
}

static bool haveNetwork()
{
    return g_netSettings.wifiSsid[0] != 0;
}

static bool connected()
{
    return WiFi.status() == WL_CONNECTED && (uint32_t)WiFi.localIP() != 0;
}

static void join()
{
    const NetSettings &n = g_netSettings;
    s_lastAttemptMs = millis();
    WiFi.begin(n.wifiSsid, n.wifiPassword[0] ? n.wifiPassword : nullptr);
}

void networkSetup()
{
    const NetSettings &n = g_netSettings;
    if (n.hostname[0])
        strlcpy(s_hostname, n.hostname, sizeof s_hostname);
    else
    {
        // uzumaru-XXXX, from the last two MAC bytes, so two lamps differ
        uint8_t mac[6];
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(s_hostname, sizeof s_hostname, "uzumaru-%02x%02x", mac[4], mac[5]);
    }
    WiFi.persistent(false); // the settings live in our own NVS namespace
    WiFi.setHostname(s_hostname);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // modem sleep drops multicast (sACN) and makes the page slow
    WiFi.setAutoReconnect(false); // networkTick() retries, and holds off while the access point is in use
    if (!n.dhcp)
        WiFi.config(toIp(n.ip), toIp(n.gateway), toIp(n.subnet), toIp(n.dns1), toIp(n.dns2));
    s_downSinceMs = millis();
    if (haveNetwork())
    {
        logPrintf("%s: network: joining Wi-Fi \"%s\" as %s\n", timeToString().c_str(), n.wifiSsid, s_hostname);
        join();
    }
    else
        logPrintf("%s: network: no Wi-Fi network saved yet\n", timeToString().c_str());
}

uint32_t networkIp()
{
    return connected() ? hostOrder(WiFi.localIP()) : 0;
}

const char *networkHostname()
{
    return s_hostname;
}

static void startMdns()
{
    if (s_mdnsStarted)
        return;
    s_mdnsStarted = MDNS.begin(s_hostname);
    if (s_mdnsStarted)
    {
        MDNS.addService("http", "tcp", 80);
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
    WiFi.mode(WIFI_AP_STA);
    s_apActive = WiFi.softAP(ssid, n.apPassword);
    if (haveNetwork())
        logPrintf("%s: network: not on Wi-Fi \"%s\" after %u s: ", timeToString().c_str(), n.wifiSsid,
                  AP_AFTER_MS / 1000);
    else
        logPrintf("%s: network: ", timeToString().c_str());
    logPrintf("setup access point \"%s\" %s, web page at http://%s/\n", ssid,
              s_apActive ? "started" : "FAILED to start", WiFi.softAPIP().toString().c_str());
    if (!s_apActive)
        WiFi.mode(WIFI_STA);
    else
        startMdns();
}

static void stopAccessPoint()
{
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    s_apActive = false;
    logPrintf("%s: network: on Wi-Fi, setup access point stopped\n", timeToString().c_str());
}

void networkTick()
{
    const bool up = connected();
    if (up != s_wasConnected)
    {
        s_wasConnected = up;
        if (up)
            logPrintf("%s: network: on Wi-Fi \"%s\" (%d dBm), IP %s\n", timeToString().c_str(),
                      WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str());
        else
            logPrintf("%s: network: Wi-Fi lost\n", timeToString().c_str());
    }
    const uint8_t apClients = s_apActive ? WiFi.softAPgetStationNum() : 0;
    if (up)
    {
        s_downSinceMs = 0;
        startMdns();
        if (s_apActive && apClients == 0)
            stopAccessPoint(); // not while someone is setting things up on it
        return;
    }
    if (!s_downSinceMs)
        s_downSinceMs = millis();
    if (!s_apActive && (!haveNetwork() || millis() - s_downSinceMs >= AP_AFTER_MS))
        startAccessPoint();
    if (haveNetwork() && apClients == 0 && millis() - s_lastAttemptMs >= RETRY_MS)
    {
        WiFi.disconnect(false);
        join();
    }
}

void networkTryWifi(const char *ssid, const char *password)
{
    strlcpy(g_netSettings.wifiSsid, ssid, sizeof g_netSettings.wifiSsid);
    strlcpy(g_netSettings.wifiPassword, password, sizeof g_netSettings.wifiPassword);
    logPrintf("%s: network: trying Wi-Fi \"%s\"\n", timeToString().c_str(), ssid);
    if (s_apActive && WiFi.getMode() == WIFI_AP)
        WiFi.mode(WIFI_AP_STA);
    WiFi.disconnect(false);
    s_downSinceMs = millis();
    join();
}

void networkScanStart()
{
    if (WiFi.scanComplete() != WIFI_SCAN_RUNNING)
        WiFi.scanNetworks(true); // async: the page asks again for the results
}

int networkScanResults(NetScanResult *out, int max)
{
    int found = WiFi.scanComplete();
    if (found < 0)
        return found; // WIFI_SCAN_RUNNING (-1) or WIFI_SCAN_FAILED (-2, or none started)
    int count = 0;
    for (int i = 0; i < found && count < max; i++)
    {
        String ssid = WiFi.SSID(i);
        if (ssid.isEmpty())
            continue; // hidden networks
        bool seen = false; // one entry per name: the strongest (the list comes sorted by signal)
        for (int j = 0; j < count && !seen; j++)
            seen = strcmp(out[j].ssid, ssid.c_str()) == 0;
        if (seen)
            continue;
        strlcpy(out[count].ssid, ssid.c_str(), sizeof out[count].ssid);
        out[count].rssi = WiFi.RSSI(i);
        out[count].open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        count++;
    }
    return count;
}

NetStatus networkStatus()
{
    NetStatus s = {};
    s.wifi = true;
    s.linkUp = connected();
    s.ip = networkIp();
    if (s.ip)
    {
        s.subnet = hostOrder(WiFi.subnetMask());
        s.gateway = hostOrder(WiFi.gatewayIP());
        s.dns1 = hostOrder(WiFi.dnsIP());
        s.rssi = WiFi.RSSI();
        strlcpy(s.ssid, WiFi.SSID().c_str(), sizeof s.ssid);
    }
    WiFi.macAddress(s.mac);
    s.apActive = s_apActive;
    if (s.apActive)
    {
        s.apIp = hostOrder(WiFi.softAPIP());
        s.apClients = WiFi.softAPgetStationNum();
    }
    return s;
}
#endif
