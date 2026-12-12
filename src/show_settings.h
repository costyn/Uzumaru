// Settings of the networked lamps (the Show edition on Ethernet, home lamps on Wi-Fi), chosen
// on the web page and kept in flash (NVS): how DMX reaches the lamp (protocol, mode, universe,
// start address) and the network (Wi-Fi network, hostname, DHCP or a static address, the
// setup access point).
// The checks are pure functions, so the desktop renderer tests them too.
#ifndef SHOW_SETTINGS_H
#define SHOW_SETTINGS_H

#include <stdint.h>
#include <stddef.h>

enum ShowProtocol : uint8_t
{
    SHOW_PROTOCOL_SACN = 0,   // E1.31, multicast per universe (default)
    SHOW_PROTOCOL_ARTNET = 1, // lamps set up before sACN keep Art-Net
    SHOW_PROTOCOL_OFF = 2,    // no DMX input (the default on home lamps)
};

enum ShowMode : uint8_t
{
    SHOW_MODE_PROFILE1 = 0, // 10 channels: gobos, macros, colour override
    SHOW_MODE_PIXELS = 1,   // master dimmer + 256 RGB pixels over 2 universes
};

struct ShowSettings
{
    uint8_t protocol;
    uint8_t mode;
    uint16_t universe;     // sACN 1-63999, Art-Net port address 0-32767 (net, subnet, universe)
    uint16_t startAddress; // 1-based
};

#define NET_NAME_MAX 32
#define NET_PASSWORD_MAX 63

struct NetSettings
{
    char hostname[NET_NAME_MAX + 1]; // "" = automatic, uzumaru-show-XXXX or uzumaru-XXXX
    bool dhcp;
    // Static address, used when dhcp is false. Host order: 192.168.1.50 = 0xc0a80132.
    uint32_t ip, gateway, subnet, dns1, dns2;
    char apSsid[NET_NAME_MAX + 1];         // "" = the hostname
    char apPassword[NET_PASSWORD_MAX + 1]; // 8-63 characters (WPA2)
    // Home lamps: the Wi-Fi network to join ("" = none yet: the setup access point opens)
    char wifiSsid[NET_NAME_MAX + 1];
    char wifiPassword[NET_PASSWORD_MAX + 1]; // "" = an open network, else 8-63 characters
};

#define DMX_DEFAULT_UNIVERSE_SACN 1
#define DMX_DEFAULT_UNIVERSE_ARTNET 0
#define DMX_DEFAULT_START_ADDRESS 1
#ifdef UZUMARU_SHOW
#define AP_DEFAULT_PASSWORD "uzumaru-show"
#else
#define AP_DEFAULT_PASSWORD "uzumaru-lamp"
#endif

extern ShowSettings g_showSettings;
extern NetSettings g_netSettings;

// Checks; nullptr if fine, else the reason (shown on the web page).
const char *showSettingsProblem(const ShowSettings &s);
const char *netSettingsProblem(const NetSettings &n);
NetSettings netSettingsDefaults();

// "192.168.1.50" <-> host order; parseIp accepts only four numbers 0-255.
bool parseIp(const char *text, uint32_t &ip);
void formatIp(uint32_t ip, char out[16]);

const char *showModeName(uint8_t mode);
const char *showProtocolName(uint8_t protocol);

// Flash. Load at boot (defaults if nothing is saved); save returns nullptr on success.
void settingsLoad();
const char *settingsSave(const ShowSettings &s);
const char *netSettingsSave(const NetSettings &n);
void settingsErase(); // factory reset: both sets back to defaults (after a restart)
// The picture's turn (orientation.h), 0-3 quarter turns clockwise: saved, and applied at once
const char *orientationSave(uint8_t quarterTurns);

#endif
