// Improv Wi-Fi serial packets (pure: no Arduino), see improv.cpp.
#ifndef IMPROV_PROTOCOL_H
#define IMPROV_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define IMPROV_VERSION 1

enum : uint8_t
{
    IMPROV_TYPE_CURRENT_STATE = 0x01,
    IMPROV_TYPE_ERROR_STATE = 0x02,
    IMPROV_TYPE_RPC_COMMAND = 0x03,
    IMPROV_TYPE_RPC_RESULT = 0x04,

    IMPROV_STATE_AUTHORIZED = 0x02, // ready for Wi-Fi settings
    IMPROV_STATE_PROVISIONING = 0x03,
    IMPROV_STATE_PROVISIONED = 0x04,

    IMPROV_ERROR_NONE = 0x00,
    IMPROV_ERROR_INVALID_RPC = 0x01,
    IMPROV_ERROR_UNKNOWN_RPC = 0x02,
    IMPROV_ERROR_UNABLE_TO_CONNECT = 0x03,

    IMPROV_CMD_WIFI_SETTINGS = 0x01,
    IMPROV_CMD_GET_CURRENT_STATE = 0x02,
    IMPROV_CMD_GET_DEVICE_INFO = 0x03,
    IMPROV_CMD_GET_WIFI_NETWORKS = 0x04,
};

struct ImprovParser
{
    uint8_t buf[10 + 255];
    uint16_t len = 0;
};

struct ImprovPacket
{
    uint8_t type;
    uint8_t length;
    uint8_t data[255];
};

// One byte from the serial port: 1 = a packet is in `out`, -1 = a packet with a bad checksum
// or version, 0 = nothing yet. Other text (the log) between packets is skipped.
int improvFeed(ImprovParser &p, uint8_t byte, ImprovPacket &out);
// A whole packet into `out` (10 + length bytes); returns its size.
size_t improvBuild(uint8_t type, const uint8_t *data, uint8_t length, uint8_t *out);
// The Wi-Fi settings RPC command (its data); false if malformed.
bool improvParseWifi(const uint8_t *data, uint8_t length, char ssid[33], char password[64]);
// An RPC result's data from strings; returns its length (0 if they don't fit in 255 bytes).
uint8_t improvRpcResult(uint8_t command, const char *const *strings, int count, uint8_t *data);

#endif
