#include <stdio.h>
#include <string.h>

#include "show_settings.h"
#include "show_e131.h"
#include "show_profile.h"

#ifdef UZUMARU_WIFI
#define DMX_DEFAULT_PROTOCOL SHOW_PROTOCOL_OFF // home lamps: DMX only when asked for
#else
#define DMX_DEFAULT_PROTOCOL SHOW_PROTOCOL_SACN
#endif
ShowSettings g_showSettings = {DMX_DEFAULT_PROTOCOL, SHOW_MODE_PROFILE1, DMX_DEFAULT_UNIVERSE_SACN,
                               DMX_DEFAULT_START_ADDRESS};
NetSettings g_netSettings = netSettingsDefaults();

const char *showModeName(uint8_t mode)
{
    return mode == SHOW_MODE_PIXELS ? "pixels" : "profile 1";
}

const char *showProtocolName(uint8_t protocol)
{
    return protocol == SHOW_PROTOCOL_ARTNET ? "Art-Net" : protocol == SHOW_PROTOCOL_OFF ? "off" : "sACN";
}

const char *showSettingsProblem(const ShowSettings &s)
{
    if (s.protocol > SHOW_PROTOCOL_OFF)
        return "unknown protocol";
    if (s.mode > SHOW_MODE_PIXELS)
        return "unknown mode";
    // Pixel mode uses the universe after this one too
    const uint16_t extra = s.mode == SHOW_MODE_PIXELS ? 1 : 0;
    if (s.protocol == SHOW_PROTOCOL_SACN && (s.universe < 1 || s.universe > E131_MAX_UNIVERSE - extra))
        return extra ? "sACN pixel mode: universe 1-63998" : "sACN universe must be 1-63999";
    if (s.protocol == SHOW_PROTOCOL_ARTNET && s.universe > 32767 - extra)
        return extra ? "Art-Net pixel mode: universe 0-32766" : "Art-Net universe must be 0-32767";
    if (s.startAddress < 1)
        return "start address must be 1 or more";
    if (s.mode == SHOW_MODE_PROFILE1 && s.startAddress > 512 - PROFILE1_CHANNELS + 1)
        return "profile 1 needs 10 channels: start address 1-503";
    if (s.startAddress > 512)
        return "start address must be 1-512";
    return nullptr;
}

NetSettings netSettingsDefaults()
{
    NetSettings n = {};
    n.dhcp = true;
    n.ip = 0xc0a80132;      // 192.168.1.50: a starting point for the form, used only without DHCP
    n.gateway = 0xc0a80101; // 192.168.1.1
    n.subnet = 0xffffff00;
    n.dns1 = 0xc0a80101;
    strcpy(n.apPassword, AP_DEFAULT_PASSWORD);
    return n;
}

static bool validMask(uint32_t mask)
{
    return mask != 0 && ((~mask + 1) & ~mask) == 0; // ones then zeros
}

static bool printable(const char *s)
{
    for (; *s; s++)
        if (*s < 0x20 || *s > 0x7e)
            return false;
    return true;
}

const char *netSettingsProblem(const NetSettings &n)
{
    size_t len = strnlen(n.hostname, sizeof n.hostname);
    if (len == sizeof n.hostname)
        return "hostname: at most 32 characters";
    for (size_t i = 0; i < len; i++)
    {
        char c = n.hostname[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return "hostname: only a-z, 0-9 and -";
    }
    if (len && (n.hostname[0] == '-' || n.hostname[len - 1] == '-'))
        return "hostname: can't start or end with -";
    if (strnlen(n.apSsid, sizeof n.apSsid) == sizeof n.apSsid || !printable(n.apSsid))
        return "access point name: at most 32 plain characters";
    len = strnlen(n.apPassword, sizeof n.apPassword);
    if (len < 8 || len > NET_PASSWORD_MAX || !printable(n.apPassword))
        return "access point password: 8-63 plain characters";
    if (strnlen(n.wifiSsid, sizeof n.wifiSsid) == sizeof n.wifiSsid || !printable(n.wifiSsid))
        return "Wi-Fi name: at most 32 plain characters";
    len = strnlen(n.wifiPassword, sizeof n.wifiPassword);
    if ((len && len < 8) || len > NET_PASSWORD_MAX || !printable(n.wifiPassword))
        return "Wi-Fi password: 8-63 plain characters (or none for an open network)";
    if (n.dhcp)
        return nullptr;
    if (!validMask(n.subnet) || n.subnet == 0xffffffff)
        return "subnet mask is not valid (e.g. 255.255.255.0)";
    const uint32_t host = n.ip & ~n.subnet;
    if (n.ip == 0 || (n.ip >> 24) == 127 || (n.ip >> 24) >= 224 || host == 0 || host == ~n.subnet)
        return "IP address is not valid for this subnet";
    if (n.gateway && ((n.gateway & n.subnet) != (n.ip & n.subnet) || n.gateway == n.ip))
        return "gateway must be another address in the same subnet (or 0.0.0.0 for none)";
    return nullptr;
}

bool parseIp(const char *text, uint32_t &ip)
{
    uint32_t result = 0;
    for (int part = 0; part < 4; part++)
    {
        if (*text < '0' || *text > '9')
            return false;
        uint32_t value = 0;
        int digits = 0;
        while (*text >= '0' && *text <= '9')
        {
            value = value * 10 + (*text++ - '0');
            if (++digits > 3 || value > 255)
                return false;
        }
        result = result << 8 | value;
        if (part < 3 && *text++ != '.')
            return false;
    }
    if (*text)
        return false;
    ip = result;
    return true;
}

void formatIp(uint32_t ip, char out[16])
{
    snprintf(out, 16, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255),
             (unsigned)(ip & 255));
}

#ifdef UZUMARU_NETWORK
#include <Preferences.h>
#include "orientation.h"

static const char *DMX_NAMESPACE = "show";
static const char *NET_NAMESPACE = "net";
static const char *LAMP_NAMESPACE = "lamp"; // how the lamp is mounted

void settingsLoad()
{
    Preferences prefs;
    // Read-only begin() fails if nothing was ever saved; after a factory reset it is empty
    if (prefs.begin(DMX_NAMESPACE, true) && prefs.isKey("mode"))
    {
        // Saved before sACN existed: those lamps keep Art-Net, as they were set up
        uint8_t protocol = prefs.getUChar("protocol", SHOW_PROTOCOL_ARTNET);
        ShowSettings s = {protocol, prefs.getUChar("mode", g_showSettings.mode),
                          prefs.getUShort("universe", g_showSettings.universe),
                          prefs.getUShort("address", g_showSettings.startAddress)};
        if (showSettingsProblem(s) == nullptr)
            g_showSettings = s;
    }
    prefs.end();
    if (prefs.begin(NET_NAMESPACE, true) && prefs.isKey("dhcp"))
    {
        NetSettings n = netSettingsDefaults();
        prefs.getString("hostname", n.hostname, sizeof n.hostname);
        n.dhcp = prefs.getBool("dhcp", n.dhcp);
        n.ip = prefs.getULong("ip", n.ip);
        n.gateway = prefs.getULong("gateway", n.gateway);
        n.subnet = prefs.getULong("subnet", n.subnet);
        n.dns1 = prefs.getULong("dns1", n.dns1);
        n.dns2 = prefs.getULong("dns2", n.dns2);
        prefs.getString("apSsid", n.apSsid, sizeof n.apSsid);
        prefs.getString("apPassword", n.apPassword, sizeof n.apPassword);
        prefs.getString("wifiSsid", n.wifiSsid, sizeof n.wifiSsid);
        prefs.getString("wifiPass", n.wifiPassword, sizeof n.wifiPassword);
        if (netSettingsProblem(n) == nullptr)
            g_netSettings = n;
    }
    prefs.end();
    if (prefs.begin(LAMP_NAMESPACE, true))
        orientationRequest(prefs.getUChar("rotation", 0));
    prefs.end();
}

const char *orientationSave(uint8_t quarterTurns)
{
    if (quarterTurns > 3)
        return "rotation: 0, 90, 180 or 270 degrees";
    Preferences prefs;
    if (!prefs.begin(LAMP_NAMESPACE, false))
        return "could not open the settings in flash";
    prefs.putUChar("rotation", quarterTurns);
    prefs.end();
    orientationRequest(quarterTurns);
    return nullptr;
}

const char *settingsSave(const ShowSettings &s)
{
    const char *problem = showSettingsProblem(s);
    if (problem)
        return problem;
    Preferences prefs;
    if (!prefs.begin(DMX_NAMESPACE, false))
        return "could not open the settings in flash";
    prefs.putUChar("protocol", s.protocol);
    prefs.putUChar("mode", s.mode);
    prefs.putUShort("universe", s.universe);
    prefs.putUShort("address", s.startAddress);
    prefs.end();
    g_showSettings = s;
    return nullptr;
}

const char *netSettingsSave(const NetSettings &n)
{
    const char *problem = netSettingsProblem(n);
    if (problem)
        return problem;
    Preferences prefs;
    if (!prefs.begin(NET_NAMESPACE, false))
        return "could not open the settings in flash";
    prefs.putString("hostname", n.hostname);
    prefs.putBool("dhcp", n.dhcp);
    prefs.putULong("ip", n.ip);
    prefs.putULong("gateway", n.gateway);
    prefs.putULong("subnet", n.subnet);
    prefs.putULong("dns1", n.dns1);
    prefs.putULong("dns2", n.dns2);
    prefs.putString("apSsid", n.apSsid);
    prefs.putString("apPassword", n.apPassword);
    prefs.putString("wifiSsid", n.wifiSsid);
    prefs.putString("wifiPass", n.wifiPassword);
    prefs.end();
    g_netSettings = n;
    return nullptr;
}

void settingsErase()
{
    Preferences prefs;
    if (prefs.begin(DMX_NAMESPACE, false))
    {
        prefs.clear();
        prefs.end();
    }
    if (prefs.begin(NET_NAMESPACE, false))
    {
        prefs.clear();
        prefs.end();
    }
    if (prefs.begin(LAMP_NAMESPACE, false))
    {
        prefs.clear();
        prefs.end();
    }
}
#endif
