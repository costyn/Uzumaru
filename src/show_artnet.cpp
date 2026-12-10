#ifdef UZUMARU_NETWORK
#include "globals.h" // FastLED before ArtNet, as the library asks
#ifdef UZUMARU_SHOW
#include <ArtnetETH.h>
typedef ArtnetETHReceiver ArtnetReceiver;
#else
#include <ArtnetWiFi.h>
typedef ArtnetWiFiReceiver ArtnetReceiver;
#endif

#include "show_artnet.h"
#include "show_dmx.h"

static ArtnetReceiver s_artnet;

static uint32_t hostOrder(const IPAddress &ip)
{
    return (uint32_t)ip[0] << 24 | (uint32_t)ip[1] << 16 | (uint32_t)ip[2] << 8 | ip[3];
}

void artnetSetup(uint16_t universe, uint8_t count, bool pixels)
{
    s_artnet.begin();
#ifdef UZUMARU_SHOW
    s_artnet.setArtPollReplyConfigShortName("Uzumaru Show");
    s_artnet.setArtPollReplyConfigLongName(pixels ? "Uzumaru Show: Fibonacci spiral LED lamp, pixel mode"
                                                  : "Uzumaru Show: Fibonacci spiral LED lamp, profile 1");
#else
    s_artnet.setArtPollReplyConfigShortName("Uzumaru");
    s_artnet.setArtPollReplyConfigLongName(pixels ? "Uzumaru: Fibonacci spiral LED lamp, pixel mode"
                                                  : "Uzumaru: Fibonacci spiral LED lamp, profile 1");
#endif
    for (uint8_t part = 0; part < count; part++)
        s_artnet.subscribeArtDmxUniverse((uint16_t)(universe + part),
                                         [part](const uint8_t *data, uint16_t size, const ArtDmxMetadata &,
                                                const ArtNetRemoteInfo &remote)
                                         { dmxReceived(part, data, size, hostOrder(remote.ip), ""); });
    s_artnet.subscribeArtSync([](const ArtNetRemoteInfo &) { dmxSync(); });
}

void artnetPoll()
{
    // One datagram per parse(): drain what is waiting (VJ software may broadcast
    // many universes), bounded so rendering never stalls.
    for (uint8_t n = 0; n < 16 && s_artnet.parse() != art_net::OpCode::NoPacket; n++)
    {
    }
}
#endif
