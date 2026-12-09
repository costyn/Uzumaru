// sACN (ANSI E1.31-2018) for the Show edition: reading packets and choosing
// between sources. Pure functions, so the desktop renderer can test them
// (`preview --selftest`); the network side is in show_sacn.cpp.
#ifndef SHOW_E131_H
#define SHOW_E131_H

#include <stdint.h>
#include <stddef.h>

#define E131_PORT 5568
#define E131_MAX_UNIVERSE 63999
#define E131_SOURCE_LOSS_MS 2500 // E1.31 6.7.1: network data loss after 2.5 s without packets

enum E131Type : uint8_t
{
    E131_NONE = 0, // not sACN, or a kind we don't use (discovery, other start codes)
    E131_DATA = 1,
    E131_SYNC = 2,
};

#define E131_OPT_PREVIEW 0x80    // for visualisers only: a fixture ignores it
#define E131_OPT_TERMINATED 0x40 // the source stops sending this universe
#define E131_OPT_FORCE_SYNC 0x20

struct E131Packet
{
    uint8_t cid[16];        // the source's unique id
    char sourceName[64];    // UTF-8, always terminated
    uint8_t priority;       // 0-200, data only
    uint8_t sequence;
    uint8_t options;        // E131_OPT_*, data only
    uint16_t universe;      // data: its universe; sync: the synchronization address
    uint16_t syncAddress;   // data: universe whose sync packets release it (0 = none)
    const uint8_t *data;    // data: DMX slots 1.. (start code 0 only), into the packet
    uint16_t slots;         // data: how many (0-512)
};

// What the packet is, with its fields filled in. Checks every fixed field of the
// layers we read; anything malformed is E131_NONE.
E131Type e131Parse(const uint8_t *packet, size_t length, E131Packet &out);

// The multicast group for a universe: 239.255.hi.lo, as a host-order uint32.
uint32_t e131MulticastGroup(uint16_t universe);

// One universe's source: who we take data from (E1.31 6.2.3 priority, 6.7.2
// sequence). The highest priority wins; at equal priority the source we have
// keeps it. A source is dropped when it terminates or after E131_SOURCE_LOSS_MS.
struct E131Source
{
    uint8_t cid[16];
    uint8_t priority;
    uint8_t sequence;
    uint32_t lastMs;
    bool active;
};

enum E131Verdict : uint8_t
{
    E131_USE = 0,
    E131_IGNORED_PREVIEW,
    E131_IGNORED_SOURCE,  // another source has this universe at a higher or equal priority
    E131_OUT_OF_ORDER,    // sequence went back (a late duplicate)
    E131_TERMINATED,      // our source stopped; the universe is free again
};

// Whether to use a data packet for `src`'s universe, updating the record.
// Sets newSource when this packet takes the universe over (for the log).
E131Verdict e131Accept(E131Source &src, const E131Packet &p, uint32_t nowMs, bool &newSource);

#endif
