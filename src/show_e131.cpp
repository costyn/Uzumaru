// sACN packet reading and source choice; see show_e131.h. Offsets from ANSI E1.31-2018,
// sections 4 (packet formats), 5-7 (root, framing and DMP layers).
#include <string.h>

#include "show_e131.h"

namespace
{
// Root layer
constexpr size_t PREAMBLE = 0, POSTAMBLE = 2, PACKET_ID = 4, ROOT_FLAGS = 16, ROOT_VECTOR = 18, CID = 22;
// Framing layer, data packets
constexpr size_t FRAMING_FLAGS = 38, FRAMING_VECTOR = 40, SOURCE_NAME = 44, PRIORITY = 108, SYNC_ADDRESS = 109,
                 SEQUENCE = 111, OPTIONS = 112, UNIVERSE = 113;
// DMP layer
constexpr size_t DMP_FLAGS = 115, DMP_VECTOR = 117, ADDRESS_TYPE = 118, FIRST_ADDRESS = 119, ADDRESS_INCREMENT = 121,
                 VALUE_COUNT = 123, START_CODE = 125, SLOTS = 126;
// Framing layer, sync packets
constexpr size_t SYNC_SEQUENCE = 44, SYNC_UNIVERSE = 45, SYNC_LENGTH = 49;

constexpr uint8_t ACN_ID[12] = {'A', 'S', 'C', '-', 'E', '1', '.', '1', '7', 0, 0, 0};
constexpr uint32_t VECTOR_ROOT_DATA = 0x00000004, VECTOR_ROOT_EXTENDED = 0x00000008;
constexpr uint32_t VECTOR_FRAMING_DATA = 0x00000002, VECTOR_EXTENDED_SYNC = 0x00000001;
constexpr uint8_t VECTOR_DMP_SET_PROPERTY = 0x02, DMP_ADDRESS_TYPE = 0xa1;

uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t *p) { return (uint32_t)be16(p) << 16 | be16(p + 2); }
// Flags (high nibble 0x7) and the length of the PDU from here to the end of the packet.
bool pduFits(const uint8_t *packet, size_t at, size_t length)
{
    uint16_t v = be16(packet + at);
    return (v >> 12) == 0x7 && (v & 0x0fff) <= length - at && (v & 0x0fff) >= 2;
}
} // namespace

E131Type e131Parse(const uint8_t *packet, size_t length, E131Packet &out)
{
    if (length < SYNC_LENGTH)
        return E131_NONE;
    if (be16(packet + PREAMBLE) != 0x0010 || be16(packet + POSTAMBLE) != 0 ||
        memcmp(packet + PACKET_ID, ACN_ID, sizeof ACN_ID) != 0 || !pduFits(packet, ROOT_FLAGS, length) ||
        !pduFits(packet, FRAMING_FLAGS, length))
        return E131_NONE;
    memcpy(out.cid, packet + CID, sizeof out.cid);
    const uint32_t rootVector = be32(packet + ROOT_VECTOR), framingVector = be32(packet + FRAMING_VECTOR);

    if (rootVector == VECTOR_ROOT_EXTENDED && framingVector == VECTOR_EXTENDED_SYNC)
    {
        out.sourceName[0] = 0;
        out.priority = 0;
        out.sequence = packet[SYNC_SEQUENCE];
        out.options = 0;
        out.universe = be16(packet + SYNC_UNIVERSE);
        out.syncAddress = 0;
        out.data = nullptr;
        out.slots = 0;
        return out.universe >= 1 && out.universe <= E131_MAX_UNIVERSE ? E131_SYNC : E131_NONE;
    }
    if (rootVector != VECTOR_ROOT_DATA || framingVector != VECTOR_FRAMING_DATA || length < SLOTS ||
        !pduFits(packet, DMP_FLAGS, length))
        return E131_NONE;
    if (packet[DMP_VECTOR] != VECTOR_DMP_SET_PROPERTY || packet[ADDRESS_TYPE] != DMP_ADDRESS_TYPE ||
        be16(packet + FIRST_ADDRESS) != 0 || be16(packet + ADDRESS_INCREMENT) != 1)
        return E131_NONE;
    const uint16_t values = be16(packet + VALUE_COUNT); // start code + slots
    if (values < 1 || values > 513 || START_CODE + values > length)
        return E131_NONE;
    if (packet[START_CODE] != 0)
        return E131_NONE; // alternate start codes (e.g. 0xdd per-address priority): not used
    out.universe = be16(packet + UNIVERSE);
    if (out.universe < 1 || out.universe > E131_MAX_UNIVERSE)
        return E131_NONE;
    memcpy(out.sourceName, packet + SOURCE_NAME, sizeof out.sourceName);
    out.sourceName[sizeof out.sourceName - 1] = 0;
    out.priority = packet[PRIORITY] > 200 ? 200 : packet[PRIORITY];
    out.syncAddress = be16(packet + SYNC_ADDRESS);
    out.sequence = packet[SEQUENCE];
    out.options = packet[OPTIONS];
    out.data = packet + SLOTS;
    out.slots = values - 1;
    return E131_DATA;
}

uint32_t e131MulticastGroup(uint16_t universe)
{
    return (239u << 24) | (255u << 16) | universe;
}

E131Verdict e131Accept(E131Source &src, const E131Packet &p, uint32_t nowMs, bool &newSource)
{
    newSource = false;
    if (p.options & E131_OPT_PREVIEW)
        return E131_IGNORED_PREVIEW;
    if (src.active && nowMs - src.lastMs > E131_SOURCE_LOSS_MS)
        src.active = false; // lost: whoever sends next takes the universe
    const bool same = src.active && memcmp(src.cid, p.cid, sizeof src.cid) == 0;
    if (p.options & E131_OPT_TERMINATED)
    {
        if (!same)
            return E131_IGNORED_SOURCE;
        src.active = false;
        return E131_TERMINATED;
    }
    if (same)
    {
        // E1.31 6.7.2: a packet 1-20 behind the last one is out of order
        int8_t step = (int8_t)(p.sequence - src.sequence);
        if (step <= 0 && step > -20)
            return E131_OUT_OF_ORDER;
    }
    else if (src.active && p.priority <= src.priority)
        return E131_IGNORED_SOURCE;
    else
    {
        memcpy(src.cid, p.cid, sizeof src.cid);
        src.active = true;
        newSource = true;
    }
    src.priority = p.priority;
    src.sequence = p.sequence;
    src.lastMs = nowMs;
    return E131_USE;
}
