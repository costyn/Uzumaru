#ifdef UZUMARU_SHOW
#include "globals.h"
#include <lwip/sockets.h>

#include "show_sacn.h"
#include "show_dmx.h"
#include "show_e131.h"
#include "show_network.h"
#include "show_settings.h"

#define SACN_MAX_PARTS 2
#define SACN_PACKET_MAX 638 // root + framing + DMP layers with 512 slots

static uint16_t s_universe = 1;
static uint8_t s_count = 1;
static int s_socket = -1;
static uint32_t s_socketIp = 0; // the Ethernet address the groups were joined on
static uint16_t s_syncUniverse = 0; // joined for the senders' sync packets, 0 = none
static E131Source s_sources[SACN_MAX_PARTS] = {};
static uint8_t s_packet[SACN_PACKET_MAX];
static uint32_t s_nextTryMs = 0; // after a failed open: try again in a while, not every poll

static bool joinGroup(uint16_t universe)
{
    ip_mreq m = {};
    m.imr_multiaddr.s_addr = htonl(e131MulticastGroup(universe));
    m.imr_interface.s_addr = htonl(s_socketIp); // Ethernet, not the setup access point
    if (setsockopt(s_socket, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) == 0)
        return true;
    logPrintf("%s: sacn: could not join the multicast group of universe %u (errno %d): send it unicast\n",
              timeToString().c_str(), universe, errno);
    return false;
}

static void closeSocket()
{
    if (s_socket < 0)
        return;
    close(s_socket); // leaves the groups too
    s_socket = -1;
    s_syncUniverse = 0;
    logPrintf("%s: sacn: Ethernet address gone or changed, stopped listening\n", timeToString().c_str());
}

static void openSocket(uint32_t ip)
{
    s_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(E131_PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY); // multicast and unicast alike
    if (s_socket < 0 || bind(s_socket, (sockaddr *)&a, sizeof a) < 0)
    {
        logPrintf("%s: sacn: could not open UDP port %u (errno %d)\n", timeToString().c_str(), E131_PORT, errno);
        if (s_socket >= 0)
            close(s_socket);
        s_socket = -1;
        return;
    }
    s_socketIp = ip;
    uint8_t joined = 0;
    for (uint8_t part = 0; part < s_count; part++)
        joined += joinGroup(s_universe + part);
    char groups[40], first[16];
    formatIp(e131MulticastGroup(s_universe), first);
    snprintf(groups, sizeof groups, s_count > 1 ? "%s and the next" : "%s", first);
    logPrintf("%s: sacn: listening on UDP %u, joined %u of %u multicast group(s) (%s)\n", timeToString().c_str(),
              E131_PORT, joined, s_count, groups);
}

static void handleData(const E131Packet &p, uint32_t sourceIp)
{
    if (p.universe < s_universe || p.universe >= s_universe + s_count)
        return; // unicast or a group we didn't ask for
    const uint8_t part = p.universe - s_universe;
    bool newSource;
    E131Verdict verdict = e131Accept(s_sources[part], p, millis(), newSource);
    if (verdict == E131_TERMINATED)
    {
        logPrintf("%s: sacn: universe %u: the source stopped sending (stream terminated)\n", timeToString().c_str(),
                  p.universe);
        return;
    }
    if (verdict != E131_USE)
    {
        dmxCountIgnored();
        return;
    }
    if (newSource)
        logPrintf("%s: sacn: universe %u: source \"%s\", priority %u%s\n", timeToString().c_str(), p.universe,
                  p.sourceName, p.priority, p.syncAddress ? ", synchronized" : "");
    // A sender that synchronizes its universes sends sync packets to the sync address's group
    if (p.syncAddress && p.syncAddress != s_syncUniverse && !(p.syncAddress >= s_universe &&
                                                             p.syncAddress < s_universe + s_count))
    {
        if (joinGroup(p.syncAddress))
            s_syncUniverse = p.syncAddress;
    }
    else if (p.syncAddress && !s_syncUniverse)
        s_syncUniverse = p.syncAddress; // one of our own universes: already joined
    dmxReceived(part, p.data, p.slots, sourceIp, p.sourceName);
}

void sacnSetup(uint16_t universe, uint8_t count)
{
    s_universe = universe;
    s_count = count > SACN_MAX_PARTS ? SACN_MAX_PARTS : count;
}

void sacnPoll()
{
    const uint32_t ip = networkEthernetIp();
    if (ip != s_socketIp || !ip)
        closeSocket(); // address gone or changed: join again on the new one
    if (s_socket < 0)
    {
        if (!ip || (int32_t)(millis() - s_nextTryMs) < 0)
            return;
        openSocket(ip);
        if (s_socket < 0)
        {
            s_socketIp = 0;
            s_nextTryMs = millis() + 5000;
            return;
        }
    }
    for (uint8_t n = 0; n < 16; n++)
    {
        sockaddr_in from;
        socklen_t fromLen = sizeof from;
        int length = recvfrom(s_socket, s_packet, sizeof s_packet, MSG_DONTWAIT, (sockaddr *)&from, &fromLen);
        if (length <= 0)
            return; // nothing waiting
        E131Packet p;
        E131Type type = e131Parse(s_packet, length, p);
        if (type == E131_DATA)
            handleData(p, ntohl(from.sin_addr.s_addr));
        else if (type == E131_SYNC && s_syncUniverse && p.universe == s_syncUniverse)
            dmxSync();
    }
}
#endif
