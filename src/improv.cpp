// Improv Wi-Fi over serial, version 1 (https://www.improv-wifi.com/serial/).
// A packet: "IMPROV", version 1, type, length, data, checksum (the sum of all bytes before it).
// The packet code at the top is pure (the desktop self-test checks it); the serial and Wi-Fi
// part below is for home lamps only.
#include <stdint.h>
#include <string.h>

#include "improv_protocol.h"

int improvFeed(ImprovParser &p, uint8_t byte, ImprovPacket &out)
{
    static const char HEADER[] = "IMPROV";
    if (p.len < 6)
    {
        if (byte == (uint8_t)HEADER[p.len])
            p.buf[p.len++] = byte;
        else
        {
            p.len = 0; // log text in between: look for the next header
            if (byte == 'I')
                p.buf[p.len++] = byte;
        }
        return 0;
    }
    p.buf[p.len++] = byte;
    if (p.len < 9)
        return 0;
    const uint8_t length = p.buf[8];
    if (p.len < 9u + length + 1u)
        return 0;
    uint8_t sum = 0;
    for (uint16_t i = 0; i < p.len - 1; i++)
        sum += p.buf[i];
    const bool ok = sum == p.buf[p.len - 1] && p.buf[6] == IMPROV_VERSION;
    if (ok)
    {
        out.type = p.buf[7];
        out.length = length;
        memcpy(out.data, p.buf + 9, length);
    }
    p.len = 0;
    return ok ? 1 : -1;
}

size_t improvBuild(uint8_t type, const uint8_t *data, uint8_t length, uint8_t *out)
{
    memcpy(out, "IMPROV", 6);
    out[6] = IMPROV_VERSION;
    out[7] = type;
    out[8] = length;
    memcpy(out + 9, data, length);
    uint8_t sum = 0;
    for (size_t i = 0; i < 9u + length; i++)
        sum += out[i];
    out[9 + length] = sum;
    return 10u + length;
}

// RPC command data: command, length, then (for Wi-Fi settings) two length-prefixed strings.
bool improvParseWifi(const uint8_t *data, uint8_t length, char ssid[33], char password[64])
{
    if (length < 4 || data[0] != IMPROV_CMD_WIFI_SETTINGS || data[1] != length - 2)
        return false;
    const uint8_t ssidLength = data[2];
    if (ssidLength == 0 || ssidLength > 32 || 3u + ssidLength >= length)
        return false;
    const uint8_t passwordLength = data[3 + ssidLength];
    if (passwordLength > 63 || 4u + ssidLength + passwordLength != length)
        return false;
    memcpy(ssid, data + 3, ssidLength);
    ssid[ssidLength] = 0;
    memcpy(password, data + 4 + ssidLength, passwordLength);
    password[passwordLength] = 0;
    return true;
}

// RPC result data: command, length, then the strings, each length-prefixed. 0 if they don't fit.
uint8_t improvRpcResult(uint8_t command, const char *const *strings, int count, uint8_t *data)
{
    size_t n = 2;
    for (int i = 0; i < count; i++)
    {
        size_t len = strlen(strings[i]);
        if (n + 1 + len > 255)
            return 0;
        data[n++] = (uint8_t)len;
        memcpy(data + n, strings[i], len);
        n += len;
    }
    data[0] = command;
    data[1] = (uint8_t)(n - 2);
    return (uint8_t)n;
}

#if defined(UZUMARU_WIFI)
#include <Arduino.h>
#include <WiFi.h>

#include "improv.h"
#include "globals.h"
#include "show_network.h"
#include "show_settings.h"
#include "version.h"

#define IMPROV_CONNECT_MS 20000 // how long a Wi-Fi attempt may take

static ImprovParser s_parser;
static uint8_t s_state = IMPROV_STATE_AUTHORIZED;
static uint32_t s_attemptStartMs = 0; // a Wi-Fi attempt from the installer, 0 = none
static NetSettings s_before;          // the settings before the attempt, back if it fails

static void send(uint8_t type, const uint8_t *data, uint8_t length)
{
    uint8_t packet[10 + 255];
    size_t n = improvBuild(type, data, length, packet);
    Serial.write(packet, n);
    Serial.write('\n'); // between packets, as other Improv devices do
}

static void sendState(uint8_t state)
{
    s_state = state;
    send(IMPROV_TYPE_CURRENT_STATE, &state, 1);
}

static void sendError(uint8_t error)
{
    send(IMPROV_TYPE_ERROR_STATE, &error, 1);
}

static void sendResult(uint8_t command, const char *const *strings, int count)
{
    uint8_t data[255];
    uint8_t n = improvRpcResult(command, strings, count, data);
    send(IMPROV_TYPE_RPC_RESULT, data, n);
}

// Where the page is now: the installer shows it as a link
static void sendUrl(uint8_t command)
{
    char url[40];
    uint32_t ip = networkIp();
    snprintf(url, sizeof url, "http://%u.%u.%u.%u/", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255),
             (unsigned)(ip >> 8 & 255), (unsigned)(ip & 255));
    const char *strings[] = {url};
    sendResult(command, strings, 1);
}

static void sendNetworks()
{
    // The installer waits for the list: a blocking scan (a few seconds) is fine here
    int found = WiFi.scanNetworks(false);
    for (int i = 0; i < found; i++)
    {
        String ssid = WiFi.SSID(i);
        if (ssid.isEmpty())
            continue;
        char rssi[8];
        snprintf(rssi, sizeof rssi, "%d", (int)WiFi.RSSI(i));
        const char *strings[] = {ssid.c_str(), rssi, WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "NO" : "YES"};
        sendResult(IMPROV_CMD_GET_WIFI_NETWORKS, strings, 3);
    }
    WiFi.scanDelete();
    sendResult(IMPROV_CMD_GET_WIFI_NETWORKS, nullptr, 0); // the end of the list
}

static void handleRpc(const ImprovPacket &p)
{
    if (p.length < 2 || p.data[1] != p.length - 2)
    {
        sendError(IMPROV_ERROR_INVALID_RPC);
        return;
    }
    switch (p.data[0])
    {
    case IMPROV_CMD_WIFI_SETTINGS:
    {
        char ssid[33], password[64];
        if (!improvParseWifi(p.data, p.length, ssid, password))
        {
            sendError(IMPROV_ERROR_INVALID_RPC);
            return;
        }
        s_before = g_netSettings;
        networkTryWifi(ssid, password);
        s_attemptStartMs = millis();
        sendState(IMPROV_STATE_PROVISIONING);
        break;
    }
    case IMPROV_CMD_GET_CURRENT_STATE:
        sendState(networkIp() && g_netSettings.wifiSsid[0] ? (uint8_t)IMPROV_STATE_PROVISIONED : s_state);
        if (s_state == IMPROV_STATE_PROVISIONED)
            sendUrl(IMPROV_CMD_GET_CURRENT_STATE);
        break;
    case IMPROV_CMD_GET_DEVICE_INFO:
    {
#if CONFIG_IDF_TARGET_ESP32S3
        const char *chip = "ESP32-S3";
#else
        const char *chip = "ESP32";
#endif
        const char *strings[] = {"Uzumaru", g_firmwareVersion, chip, networkHostname()};
        sendResult(IMPROV_CMD_GET_DEVICE_INFO, strings, 4);
        break;
    }
    case IMPROV_CMD_GET_WIFI_NETWORKS:
        sendNetworks();
        break;
    default:
        sendError(IMPROV_ERROR_UNKNOWN_RPC);
    }
}

void improvPoll()
{
    ImprovPacket p;
    for (int n = 0; n < 64 && Serial.available(); n++)
    {
        int r = improvFeed(s_parser, (uint8_t)Serial.read(), p);
        if (r < 0)
            sendError(IMPROV_ERROR_INVALID_RPC);
        else if (r > 0 && p.type == IMPROV_TYPE_RPC_COMMAND)
            handleRpc(p);
    }
    if (!s_attemptStartMs)
        return;
    if (networkIp())
    {
        s_attemptStartMs = 0;
        const char *problem = netSettingsSave(g_netSettings);
        logPrintf("%s: improv: on Wi-Fi \"%s\"%s\n", timeToString().c_str(), g_netSettings.wifiSsid,
                  problem ? ", but it could NOT be saved" : ", saved");
        sendState(IMPROV_STATE_PROVISIONED);
        sendUrl(IMPROV_CMD_WIFI_SETTINGS);
    }
    else if (millis() - s_attemptStartMs > IMPROV_CONNECT_MS)
    {
        s_attemptStartMs = 0;
        logPrintf("%s: improv: could not join Wi-Fi \"%s\"\n", timeToString().c_str(), g_netSettings.wifiSsid);
        g_netSettings = s_before;
        if (g_netSettings.wifiSsid[0])
            networkTryWifi(g_netSettings.wifiSsid, g_netSettings.wifiPassword); // back to the saved network
        sendError(IMPROV_ERROR_UNABLE_TO_CONNECT);
        sendState(IMPROV_STATE_AUTHORIZED);
    }
}
#endif
