// Desktop self-tests for the Show edition logic: `preview --selftest`.
// Included from host_main.cpp. Each test returns an empty string on success,
// or what went wrong.
#include <string>
#include <vector>
#include <cstring>
#include "color_override.h"
#include "show_profile.h"
#include "show_pixels.h"
#include "show_e131.h"
#include "show_settings.h"
#include "improv_protocol.h"
#include "firmware_edition.h"
#include "boards/show_power.h" // the GDTF is the Show fixture: its budget, not the home lamp's this is built as
#include "orientation.h"
uint16_t XY_fibon_PLANAR(byte x, byte y); // patterns/common.cpp
uint16_t XY_CYLINDER(byte x, byte y);
#include "geometry.h"
#include "palettes.h"

static std::string fmtRGB(const CRGB &c)
{
    char b[32];
    snprintf(b, sizeof b, "(%u,%u,%u)", c.r, c.g, c.b);
    return b;
}

static bool near(uint8_t a, uint8_t b, int tol) { return abs((int)a - (int)b) <= tol; }

static std::string selftest_overrideIdentity()
{
    CRGB frame[64], copy[64];
    random16_set_seed(42);
    for (int i = 0; i < 64; i++)
        frame[i] = copy[i] = CRGB(random8(), random8(), random8());
    applyColorOverride(frame, 64, {CRGB(255, 0, 0), 0, 0});
    return memcmp(frame, copy, sizeof frame) ? "frame changed" : "";
}

static std::string selftest_overrideFull()
{
    CRGB p(0, 128, 0);
    applyColorOverride(&p, 1, {CRGB(255, 0, 0), 255, 0});
    return p == CRGB(128, 0, 0) ? "" : "got " + fmtRGB(p);
}

static std::string selftest_overrideKeepsBlack()
{
    CRGB p(0, 0, 0);
    applyColorOverride(&p, 1, {CRGB(255, 255, 255), 255, 255});
    return p == CRGB(0, 0, 0) ? "" : "got " + fmtRGB(p);
}

static std::string selftest_desaturateFull()
{
    CRGB p(200, 0, 100);
    applyColorOverride(&p, 1, {CRGB(0, 0, 255), 0, 255});
    return p == CRGB(200, 200, 200) ? "" : "got " + fmtRGB(p);
}

static std::string selftest_overrideHalf()
{
    CRGB p(0, 0, 200);
    applyColorOverride(&p, 1, {CRGB(200, 0, 0), 128, 0});
    // tinted = (156,0,0); half way between (0,0,200) and (156,0,0)
    return near(p.r, 78, 2) && p.g == 0 && near(p.b, 100, 2) ? "" : "got " + fmtRGB(p);
}


static Profile1 decodeWith(int channel, uint8_t value)
{
    uint8_t ch[PROFILE1_CHANNELS] = {0};
    ch[channel - 1] = value;
    return decodeProfile1(ch);
}

static std::string selftest_allZeroIsDefault()
{
    uint8_t ch[PROFILE1_CHANNELS] = {0};
    Profile1 p = decodeProfile1(ch);
    if (p.brightness != 0) return "brightness";
    if (p.gobo != -1) return "gobo";
    if (p.speed != DEFAULT_ANIMATION_SPEED) return "speed";
    if (p.macro != -1) return "macro";
    if (p.colour.amount != 0 || p.colour.desaturate != 0) return "colour";
    if (p.crossfadeMs != CROSSFADE_TIME) return "crossfade";
    return "";
}

static std::string selftest_dimmer()
{
    if (decodeWith(1, 255).brightness != MAX_BRIGHTNESS) return "255";
    // square-law curve: half way up the fader is about a quarter of the light
    if (!near(decodeWith(1, 128).brightness, MAX_BRIGHTNESS * 128 * 128 / 65025, 1)) return "128";
    if (decodeWith(1, 1).brightness != 1) return "1 must stay lit";
    return "";
}

static std::string selftest_goboRanges()
{
    if (decodeWith(2, 1).gobo != 0 || decodeWith(2, 3).gobo != 0) return "1..3";
    if (decodeWith(2, 4).gobo != 1) return "4";
    if (decodeWith(2, 255).gobo != gGoboCount - 1) return "255 should clamp";
    if (decodeWith(4, 4).macro != 1) return "macro 4";
    if (decodeWith(4, 255).macro != min(84, gMacroCount - 1)) return "macro 255";
    return "";
}

static std::string selftest_speed()
{
    if (decodeWith(3, 128).speed != 0 || decodeWith(3, 127).speed != 0 || decodeWith(3, 129).speed != 0) return "stop";
    if (decodeWith(3, 255).speed != MAX_ANIMATION_SPEED) return "255";
    if (decodeWith(3, 1).speed != MIN_ANIMATION_SPEED) return "1";
    if (!(decodeWith(3, 130).speed > 0) || !(decodeWith(3, 200).speed > 0)) return "forward";
    if (!(decodeWith(3, 126).speed < 0) || !(decodeWith(3, 60).speed < 0)) return "reverse";
    return "";
}

static std::string selftest_colourChannels()
{
    uint8_t ch[PROFILE1_CHANNELS] = {0, 0, 0, 0, 10, 20, 30, 40, 50, 0};
    Profile1 p = decodeProfile1(ch);
    if (p.colour.colour != CRGB(10, 20, 30)) return "colour " + fmtRGB(p.colour.colour);
    if (p.colour.amount != 40 || p.colour.desaturate != 50) return "amount/desaturate";
    return "";
}

static std::string selftest_crossfade()
{
    if (decodeWith(10, 1).crossfadeMs != 0) return "1";
    if (decodeWith(10, 255).crossfadeMs != 10000) return "255";
    if (!(decodeWith(10, 2).crossfadeMs > 0)) return "2";
    return "";
}

static std::string selftest_listsResolve()
{
    for (int i = 0; i < gGoboCount; i++)
    {
        if (goboPatternIndex(i) < 0) return std::string("gobo ") + gGoboNames[i];
        for (int j = 0; j < i; j++)
            if (goboPatternIndex(i) == goboPatternIndex(j)) return std::string("duplicate gobo ") + gGoboNames[i];
    }
    for (int i = 0; i < gMacroCount; i++)
    {
        if (macroPaletteIndex(i) < 0) return std::string("macro ") + gMacroNames[i];
        for (int j = 0; j < i; j++)
            if (macroPaletteIndex(i) == macroPaletteIndex(j)) return std::string("duplicate macro ") + gMacroNames[i];
    }
    if (gGoboCount != gPatternCount) return "a playlist pattern is missing from the gobo list";
    if (gMacroCount != gGradientPaletteCount) return "a palette is missing from the macro list";
    return "";
}

static std::string selftest_shortPacket()
{
    uint8_t dst[PROFILE1_CHANNELS] = {0};
    const uint8_t data[2] = {255, 7};
    if (!profileMergeDmx(dst, data, 2, 1)) return "should report a change";
    if (dst[0] != 255 || dst[1] != 7) return "first two channels";
    for (int i = 2; i < PROFILE1_CHANNELS; i++)
        if (dst[i] != 0) return "channels past the packet changed";
    return "";
}

static std::string selftest_startAddress()
{
    uint8_t dst[PROFILE1_CHANNELS] = {0};
    uint8_t data[512] = {0};
    for (int i = 0; i < 10; i++)
        data[4 + i] = i + 1;
    profileMergeDmx(dst, data, 512, 5);
    for (int i = 0; i < 10; i++)
        if (dst[i] != i + 1) return "channel " + std::to_string(i + 1);
    return "";
}

static std::string selftest_packetBeforeStart()
{
    uint8_t dst[PROFILE1_CHANNELS] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    uint8_t data[400] = {0};
    if (profileMergeDmx(dst, data, 400, 500)) return "reported a change";
    for (int i = 0; i < 10; i++)
        if (dst[i] != i + 1) return "changed";
    return "";
}

static std::string selftest_lastChannelsOfUniverse()
{
    // start 507: channels 1-6 in the packet, 7-10 would be past 512
    uint8_t dst[PROFILE1_CHANNELS] = {0};
    uint8_t data[512];
    memset(data, 9, sizeof data);
    profileMergeDmx(dst, data, 512, 507);
    for (int i = 0; i < 6; i++)
        if (dst[i] != 9) return "channel " + std::to_string(i + 1);
    for (int i = 6; i < 10; i++)
        if (dst[i] != 0) return "read past the packet";
    return "";
}

static std::string selftest_idempotentApply()
{
    uint8_t dst[PROFILE1_CHANNELS] = {0};
    const uint8_t data[10] = {200, 10, 0, 0, 1, 2, 3, 4, 5, 6};
    if (!profileMergeDmx(dst, data, 10, 1)) return "first packet";
    if (profileMergeDmx(dst, data, 10, 1)) return "same packet again reported a change";
    return "";
}

// Pixel mode: every LED is some pixel exactly once, pixel 1 at the centre
static std::string selftest_pixelOrder()
{
    bool seen[NUM_LEDS] = {false};
    for (int p = 0; p < PIXEL_COUNT; p++)
    {
        uint8_t led = pixelLed(p);
        if (seen[led]) return "LED " + std::to_string(led) + " twice";
        seen[led] = true;
    }
    uint8_t centre = 0;
    for (int led = 1; led < NUM_LEDS; led++)
        if (ledRadius[led] < ledRadius[centre]) centre = led;
    return pixelLed(0) == centre ? "" : "pixel 1 is not the centre LED";
}

static std::string selftest_pixelAddressing()
{
    // start 1: dimmer + 170 pixels, then 86
    if (pixelUniverseCount(1) != 2) return "start 1: universes";
    if (pixelsInPart(0, 1) != 170 || pixelsInPart(1, 1) != 86) return "start 1: split";
    if (pixelPartFirstChannel(0, 1) != 2 || pixelPartFirst(1, 1) != 170 || pixelPartFirstChannel(1, 1) != 1)
        return "start 1: channels";
    // start 100: 137 pixels fit after the dimmer, 119 follow
    if (pixelsInPart(0, 100) != 137 || pixelsInPart(1, 100) != 119 || pixelUniverseCount(100) != 2)
        return "start 100";
    // start 510: no pixel fits after the dimmer: 170 + 86 in two more universes
    if (pixelsInPart(0, 510) != 0 || pixelsInPart(1, 510) != 170 || pixelsInPart(2, 510) != 86 ||
        pixelUniverseCount(510) != 3)
        return "start 510";
    for (uint16_t start : {1, 2, 100, 300, 509, 510, 512})
    {
        int total = 0;
        for (uint8_t part = 0; part < pixelUniverseCount(start); part++)
        {
            total += pixelsInPart(part, start);
            int last = pixelPartFirstChannel(part, start) + 3 * pixelsInPart(part, start) - 1;
            if (last > 512) return "start " + std::to_string(start) + ": past channel 512";
        }
        if (total != PIXEL_COUNT) return "start " + std::to_string(start) + ": " + std::to_string(total) + " pixels";
    }
    return "";
}

static std::string selftest_pixelMerge()
{
    uint8_t u0[512] = {0}, u1[512] = {0};
    u0[0] = 200; // dimmer
    for (int p = 0; p < PIXEL_COUNT; p++)
    {
        uint8_t *ch = p < 170 ? &u0[1 + 3 * p] : &u1[3 * (p - 170)];
        ch[0] = p; ch[1] = 255 - p; ch[2] = 7;
    }
    CRGB frame[NUM_LEDS];
    uint8_t dimmer = 0;
    pixelsMergeDmx(0, u0, 512, 1, dimmer, frame);
    pixelsMergeDmx(1, u1, 258, 1, dimmer, frame);
    if (dimmer != 200) return "dimmer";
    for (int p = 0; p < PIXEL_COUNT; p++)
        if (frame[pixelLed(p)] != CRGB(p, 255 - p, 7)) return "pixel " + std::to_string(p + 1);
    // A short packet changes only the pixels it reaches
    uint8_t shortPacket[8] = {50, 1, 2, 3, 4, 5, 6, 9};
    pixelsMergeDmx(0, shortPacket, 8, 1, dimmer, frame);
    if (dimmer != 50 || frame[pixelLed(0)] != CRGB(1, 2, 3) || frame[pixelLed(1)] != CRGB(4, 5, 6) ||
        frame[pixelLed(2)] != CRGB(2, 253, 7))
        return "short packet";
    return "";
}

// logPrintf must reach the sink once, without the newline (and must not call itself)
static std::string s_logged;
static int s_logCalls = 0;
static void selftestSink(const char *m) { s_logged = m; s_logCalls++; }
static std::string selftest_logPrintf()
{
    logSetSink(selftestSink);
    logPrintf("%s %d\n", "hello", 42);
    logSetSink(nullptr);
    if (s_logCalls != 1) return "sink called " + std::to_string(s_logCalls) + " times";
    return s_logged == "hello 42" ? "" : "got '" + s_logged + "'";
}

static std::string selftest_changesDimmerOnly()
{
    // A desk fading the dimmer must not touch the crossfade (it would stall a running fade)
    uint8_t ch[PROFILE1_CHANNELS] = {100, 4, 0, 0, 0, 0, 0, 0, 0, 200};
    Profile1 a = decodeProfile1(ch);
    ch[0] = 101;
    Profile1 b = decodeProfile1(ch);
    uint8_t m = profile1Changes(a, b);
    return m == PROFILE1_CHANGED_BRIGHTNESS ? "" : "mask " + std::to_string(m);
}

static std::string selftest_changesEachField()
{
    uint8_t base[PROFILE1_CHANNELS] = {0};
    Profile1 a = decodeProfile1(base);
    const uint8_t expect[PROFILE1_CHANNELS] = {
        PROFILE1_CHANGED_BRIGHTNESS, PROFILE1_CHANGED_GOBO, PROFILE1_CHANGED_SPEED, PROFILE1_CHANGED_MACRO,
        PROFILE1_CHANGED_COLOUR, PROFILE1_CHANGED_COLOUR, PROFILE1_CHANGED_COLOUR, PROFILE1_CHANGED_COLOUR,
        PROFILE1_CHANGED_COLOUR, PROFILE1_CHANGED_CROSSFADE};
    for (int i = 0; i < PROFILE1_CHANNELS; i++)
    {
        uint8_t ch[PROFILE1_CHANNELS] = {0};
        ch[i] = 200;
        uint8_t m = profile1Changes(a, decodeProfile1(ch));
        if (m != expect[i]) return "channel " + std::to_string(i + 1) + " mask " + std::to_string(m);
    }
    if (profile1Changes(a, a) != 0) return "no change should give 0";
    return "";
}


// --- sACN (E1.31) ---
// A data packet built field by field from the standard (E1.31-2018 section 4), independent of the parser.
static std::vector<uint8_t> e131DataPacket(uint16_t universe, uint16_t slots, uint8_t priority = 100, uint8_t seq = 0,
                                           uint8_t options = 0, uint8_t cidByte = 1, uint16_t syncAddress = 0)
{
    std::vector<uint8_t> p(126 + slots, 0);
    auto put16 = [&](size_t at, uint16_t v) { p[at] = v >> 8; p[at + 1] = v & 255; };
    auto put32 = [&](size_t at, uint32_t v) { put16(at, v >> 16); put16(at + 2, v & 0xffff); };
    put16(0, 0x0010);
    memcpy(&p[4], "ASC-E1.17\0\0\0", 12);
    put16(16, 0x7000 | (p.size() - 16));
    put32(18, 4);
    memset(&p[22], cidByte, 16);
    put16(38, 0x7000 | (p.size() - 38));
    put32(40, 2);
    strcpy((char *)&p[44], "Test desk");
    p[108] = priority;
    put16(109, syncAddress);
    p[111] = seq;
    p[112] = options;
    put16(113, universe);
    put16(115, 0x7000 | (p.size() - 115));
    p[117] = 2;
    p[118] = 0xa1;
    put16(119, 0);
    put16(121, 1);
    put16(123, slots + 1);
    p[125] = 0; // start code
    for (uint16_t i = 0; i < slots; i++)
        p[126 + i] = (uint8_t)(i + 1);
    return p;
}

static std::vector<uint8_t> e131SyncPacket(uint16_t syncAddress, uint8_t seq)
{
    std::vector<uint8_t> p(49, 0);
    auto put16 = [&](size_t at, uint16_t v) { p[at] = v >> 8; p[at + 1] = v & 255; };
    put16(0, 0x0010);
    memcpy(&p[4], "ASC-E1.17\0\0\0", 12);
    put16(16, 0x7000 | (49 - 16));
    put16(18, 0); put16(20, 8); // VECTOR_ROOT_E131_EXTENDED
    memset(&p[22], 1, 16);
    put16(38, 0x7000 | (49 - 38));
    put16(40, 0); put16(42, 1); // VECTOR_E131_EXTENDED_SYNCHRONIZATION
    p[44] = seq;
    put16(45, syncAddress);
    return p;
}

static std::string selftest_e131Data()
{
    auto pkt = e131DataPacket(7, 512, 150, 42, 0, 1, 9);
    E131Packet p;
    if (e131Parse(pkt.data(), pkt.size(), p) != E131_DATA) return "a valid packet was not data";
    if (p.universe != 7 || p.slots != 512 || p.priority != 150 || p.sequence != 42 || p.syncAddress != 9)
        return "wrong fields";
    if (p.data[0] != 1 || p.data[511] != 0) return "data should start at slot 1"; // (512 & 255) = 0
    if (strcmp(p.sourceName, "Test desk")) return "source name";
    auto shortPkt = e131DataPacket(1, 10);
    if (e131Parse(shortPkt.data(), shortPkt.size(), p) != E131_DATA || p.slots != 10) return "a short packet";
    return "";
}

static std::string selftest_e131Rejects()
{
    E131Packet p;
    auto pkt = e131DataPacket(1, 10);
    for (size_t cut = 0; cut < pkt.size(); cut++)
        if (e131Parse(pkt.data(), cut, p) != E131_NONE) return "accepted a truncated packet of " + std::to_string(cut);
    auto bad = pkt; bad[9] = 'X';
    if (e131Parse(bad.data(), bad.size(), p) != E131_NONE) return "accepted a wrong packet id";
    bad = pkt; bad[125] = 0xdd;
    if (e131Parse(bad.data(), bad.size(), p) != E131_NONE) return "accepted start code 0xdd";
    bad = pkt; bad[113] = 0; bad[114] = 0;
    if (e131Parse(bad.data(), bad.size(), p) != E131_NONE) return "accepted universe 0";
    bad = pkt; bad[123] = 2; bad[124] = 2; // more values than the packet holds
    if (e131Parse(bad.data(), bad.size(), p) != E131_NONE) return "accepted a value count past the end";
    const uint8_t artnet[] = "Art-Net\0\0\x50\0\x0e\0\0\0\0\0\x02\x01\x02";
    if (e131Parse(artnet, sizeof artnet, p) != E131_NONE) return "accepted Art-Net";
    return "";
}

static std::string selftest_e131Sync()
{
    auto pkt = e131SyncPacket(9, 3);
    E131Packet p;
    if (e131Parse(pkt.data(), pkt.size(), p) != E131_SYNC) return "not a sync packet";
    if (p.universe != 9 || p.sequence != 3) return "wrong fields";
    if (e131MulticastGroup(1) != 0xefff0001 || e131MulticastGroup(63999) != 0xeffff9ff) return "multicast group";
    return "";
}

static std::string selftest_e131Sources()
{
    E131Source src = {};
    E131Packet p;
    bool fresh;
    auto parse = [&](const std::vector<uint8_t> &v) { e131Parse(v.data(), v.size(), p); return p; };
    parse(e131DataPacket(1, 3, 100, 10, 0, 1));
    if (e131Accept(src, p, 1000, fresh) != E131_USE || !fresh) return "first source not taken";
    parse(e131DataPacket(1, 3, 100, 11, 0, 1));
    if (e131Accept(src, p, 1020, fresh) != E131_USE || fresh) return "next packet of the same source";
    parse(e131DataPacket(1, 3, 100, 11, 0, 1));
    if (e131Accept(src, p, 1030, fresh) != E131_OUT_OF_ORDER) return "a repeated sequence number was used";
    parse(e131DataPacket(1, 3, 100, 200, 0, 1));
    if (e131Accept(src, p, 1040, fresh) != E131_USE) return "a big jump forward (lost packets) was refused";
    parse(e131DataPacket(1, 3, 100, 5, 0, 2));
    if (e131Accept(src, p, 1050, fresh) != E131_IGNORED_SOURCE) return "an equal priority source took over";
    parse(e131DataPacket(1, 3, 120, 5, 0, 2));
    if (e131Accept(src, p, 1060, fresh) != E131_USE || !fresh) return "a higher priority source did not take over";
    parse(e131DataPacket(1, 3, 100, 201, 0, 1));
    if (e131Accept(src, p, 1070, fresh) != E131_IGNORED_SOURCE) return "the lower priority source came back";
    if (e131Accept(src, p, 1060 + E131_SOURCE_LOSS_MS + 1, fresh) != E131_USE || !fresh)
        return "the lower source should take over once the higher one is lost";
    parse(e131DataPacket(1, 3, 100, 202, E131_OPT_PREVIEW, 1));
    if (e131Accept(src, p, 5000, fresh) != E131_IGNORED_PREVIEW) return "preview data used";
    parse(e131DataPacket(1, 3, 100, 203, E131_OPT_TERMINATED, 1));
    if (e131Accept(src, p, 5010, fresh) != E131_TERMINATED || src.active) return "termination";
    parse(e131DataPacket(1, 3, 10, 0, 0, 3));
    if (e131Accept(src, p, 5020, fresh) != E131_USE || !fresh) return "after termination anyone may take it";
    return "";
}

static std::string selftest_showSettingsChecks()
{
    ShowSettings s = {SHOW_PROTOCOL_SACN, SHOW_MODE_PROFILE1, 1, 1};
    if (showSettingsProblem(s)) return "sACN universe 1 refused";
    s.universe = 0;
    if (!showSettingsProblem(s)) return "sACN universe 0 accepted";
    s.protocol = SHOW_PROTOCOL_ARTNET;
    if (showSettingsProblem(s)) return "Art-Net universe 0 refused";
    s.universe = 32767; s.mode = SHOW_MODE_PIXELS;
    if (!showSettingsProblem(s)) return "Art-Net pixels at the last universe accepted (needs two)";
    s.protocol = SHOW_PROTOCOL_SACN; s.universe = 63998;
    if (showSettingsProblem(s)) return "sACN pixels at 63998 refused";
    s.mode = SHOW_MODE_PROFILE1; s.startAddress = 504;
    if (!showSettingsProblem(s)) return "profile 1 at 504 accepted";
    return "";
}

static std::string selftest_netSettingsChecks()
{
    uint32_t ip;
    if (!parseIp("192.168.1.50", ip) || ip != 0xc0a80132) return "parseIp";
    for (const char *bad : {"", "1.2.3", "1.2.3.4.5", "256.1.1.1", "1.2.3.4 ", "a.b.c.d", "1..2.3", "0001.1.1.1"})
        if (parseIp(bad, ip)) return std::string("parseIp accepted \"") + bad + "\"";
    char text[16];
    formatIp(0x0a000001, text);
    if (strcmp(text, "10.0.0.1")) return "formatIp";
    NetSettings n = netSettingsDefaults();
    if (netSettingsProblem(n)) return std::string("defaults refused: ") + netSettingsProblem(n);
    n.dhcp = false;
    if (netSettingsProblem(n)) return "the default static address refused";
    NetSettings b = n; b.subnet = 0xffff00ff;
    if (!netSettingsProblem(b)) return "a broken subnet mask accepted";
    b = n; b.ip = 0xc0a801ff;
    if (!netSettingsProblem(b)) return "the broadcast address accepted";
    b = n; b.gateway = 0xc0a80201;
    if (!netSettingsProblem(b)) return "a gateway outside the subnet accepted";
    b = n; b.gateway = 0;
    if (netSettingsProblem(b)) return "no gateway refused";
    b = n; strcpy(b.hostname, "Lamp_1");
    if (!netSettingsProblem(b)) return "an invalid hostname accepted";
    b = n; strcpy(b.hostname, "stage-left-2");
    if (netSettingsProblem(b)) return "a valid hostname refused";
    b = n; strcpy(b.apPassword, "short");
    if (!netSettingsProblem(b)) return "a 5-character password accepted";
    b = n; b.dhcp = true; b.subnet = 0;
    if (netSettingsProblem(b)) return "static fields checked although DHCP is on";
    b = n; strcpy(b.wifiSsid, "Living room"); strcpy(b.wifiPassword, "");
    if (netSettingsProblem(b)) return "an open Wi-Fi network refused";
    strcpy(b.wifiPassword, "1234567");
    if (!netSettingsProblem(b)) return "a 7-character Wi-Fi password accepted";
    strcpy(b.wifiPassword, "correct horse");
    if (netSettingsProblem(b)) return "a good Wi-Fi password refused";
    return "";
}

// Improv Wi-Fi over serial: the installer's packets, between log lines
static std::string selftest_improv()
{
    // The Wi-Fi settings command for "Home" / "secret12", as ESP Web Tools sends it
    const uint8_t rpc[] = {IMPROV_CMD_WIFI_SETTINGS, 14, 4, 'H', 'o', 'm', 'e', 8,
                           's', 'e', 'c', 'r', 'e', 't', '1', '2'};
    uint8_t packet[300];
    size_t n = improvBuild(IMPROV_TYPE_RPC_COMMAND, rpc, sizeof rpc, packet);
    if (n != 10 + sizeof rpc || memcmp(packet, "IMPROV\x01\x03", 8)) return "improvBuild header";
    std::string stream = "0:00:01.000: log line with an I in it\nIMPRO";
    stream.append((const char *)packet, n);
    stream += "more log\n";
    ImprovParser parser;
    ImprovPacket p;
    int got = 0;
    for (unsigned char c : stream)
    {
        int r = improvFeed(parser, c, p);
        if (r < 0) return "a good packet failed its checksum";
        got += r;
    }
    if (got != 1 || p.type != IMPROV_TYPE_RPC_COMMAND || p.length != sizeof rpc) return "packet not found in the log";
    char ssid[33], password[64];
    if (!improvParseWifi(p.data, p.length, ssid, password) || strcmp(ssid, "Home") || strcmp(password, "secret12"))
        return "Wi-Fi settings not parsed";
    if (improvParseWifi(p.data, p.length - 1, ssid, password)) return "a short Wi-Fi command accepted";
    packet[n - 1] ^= 1; // a broken checksum
    ImprovParser parser2;
    int bad = 0;
    for (size_t i = 0; i < n; i++)
        bad += improvFeed(parser2, packet[i], p) < 0;
    if (bad != 1) return "a broken checksum not reported";
    const char *strings[] = {"Uzumaru", "3.3.0"};
    uint8_t data[255];
    uint8_t len = improvRpcResult(IMPROV_CMD_GET_DEVICE_INFO, strings, 2, data);
    const uint8_t expect[] = {3, 14, 7, 'U', 'z', 'u', 'm', 'a', 'r', 'u', 5, '3', '.', '3', '.', '0'};
    if (len != sizeof expect || memcmp(data, expect, len)) return "improvRpcResult";
    return "";
}

// The edition mark in a firmware image: found across chunk borders, the checker's own
// pattern (followed by a zero byte) and other look-alikes skipped
static std::string selftest_firmwareEdition()
{
    auto scan = [](const std::string &image, size_t chunk) {
        EditionScanner s;
        for (size_t i = 0; i < image.size(); i += chunk)
            s.feed((const uint8_t *)image.data() + i, std::min(chunk, image.size() - i));
        return s.found() ? std::string(s.edition()) : std::string("(none)");
    };
    const std::string pattern("UZUMARU-EDITION:\0", 17); // the scanner's own string, as in an image
    const std::string image = "\x01\xe9junk" + pattern + "UZUMARU-EDITIOX:show;" + "UZUMARU-EDITION:Show;" +
                              "UUZUMARU-EDITION:atoms3;more" + "UZUMARU-EDITION:show;";
    for (size_t chunk : {1, 3, 7, 4096})
        if (scan(image, chunk) != "atoms3")
            return "chunks of " + std::to_string(chunk) + ": found " + scan(image, chunk);
    if (scan(pattern + "no mark here", 5) != "(none)")
        return "found a mark in an image without one";
    if (scan("UZUMARU-EDITION:waytoolongeditionname;", 4) != "(none)")
        return "accepted an edition longer than 15 characters";
    if (scan("UZUMARU-EDITION:;UZUMARU-EDITION:atomlite;", 2) != "atomlite")
        return "an empty edition stopped the scan";
    return "";
}


// Turning the picture (orientation.h): the coordinate tables turn exactly, and the grid maps put
// each grid point on an LED near where the turned point is (the grids don't line up with the
// spiral's LEDs, turned or not).
static void turnClockwise(float &x, float &y, uint8_t q)
{
    for (uint8_t t = 0; t < q; t++)
    {
        float dx = x - 128, dy = y - 128;
        x = 128 - dy;
        y = 128 + dx;
    }
}

static std::string selftest_orientation()
{
    std::string problem;
    for (uint8_t q = 0; q < 4 && problem.empty(); q++)
    {
        orientationRequest(q);
        orientationUpdate();
        for (int i = 0; i < NUM_LEDS; i++)
        {
            float x = ledX[i], y = ledY[i];
            turnClockwise(x, y, q); // the picture point LED i shows, turned with the picture
            if (fabsf(x - ledXUpright[i]) > 1 || fabsf(y - ledYUpright[i]) > 1 ||
                (uint8_t)(ledAngle[i] + 64 * q) != ledAngleUpright[i])
                problem = "turn " + std::to_string(q * 90) + ": LED " + std::to_string(i) + " off";
        }
        // the grids: where a grid point's LED lands, against its upright LED turned
        auto gridOffset = [&](bool planar) {
            float sum = 0;
            int n = 0;
            int cols = planar ? NUM_COLS_PLANAR : NUM_COLS_CYLINDER, rows = planar ? NUM_ROWS_PLANAR : NUM_ROWS_CYLINDER;
            for (int gx = 0; gx < cols; gx++)
                for (int gy = 0; gy < rows; gy++)
                {
                    uint8_t keep = g_quarterTurns;
                    g_quarterTurns = 0;
                    uint16_t upright = planar ? XY_fibon_PLANAR(gx, gy) : XY_CYLINDER(gx, gy);
                    g_quarterTurns = keep;
                    uint16_t turned = planar ? XY_fibon_PLANAR(gx, gy) : XY_CYLINDER(gx, gy);
                    if (upright >= NUM_LEDS || turned >= NUM_LEDS)
                        continue;
                    float x = ledXUpright[upright], y = ledYUpright[upright];
                    turnClockwise(x, y, q);
                    sum += hypotf(x - ledXUpright[turned], y - ledYUpright[turned]);
                    n++;
                }
            return n ? sum / n : 0;
        };
        float planar = gridOffset(true), cylinder = gridOffset(false);
        printf("  orientation %d: planar grid off by %.1f on average, cylinder %.1f\n", q * 90, planar, cylinder);
        if (problem.empty() && (planar > 10 || cylinder > 16))
            problem = "turn " + std::to_string(q * 90) + ": grid points land far from their turned spot";
    }
    orientationRequest(0);
    orientationUpdate();
    return problem;
}

#define SELFTEST(fn) {#fn, fn}
static const struct
{
    const char *name;
    std::string (*fn)();
} s_selftests[] = {
    SELFTEST(selftest_overrideIdentity),
    SELFTEST(selftest_orientation),
    SELFTEST(selftest_overrideFull),
    SELFTEST(selftest_overrideKeepsBlack),
    SELFTEST(selftest_desaturateFull),
    SELFTEST(selftest_overrideHalf),
    SELFTEST(selftest_allZeroIsDefault),
    SELFTEST(selftest_dimmer),
    SELFTEST(selftest_goboRanges),
    SELFTEST(selftest_speed),
    SELFTEST(selftest_colourChannels),
    SELFTEST(selftest_crossfade),
    SELFTEST(selftest_listsResolve),
    SELFTEST(selftest_shortPacket),
    SELFTEST(selftest_startAddress),
    SELFTEST(selftest_packetBeforeStart),
    SELFTEST(selftest_lastChannelsOfUniverse),
    SELFTEST(selftest_idempotentApply),
    SELFTEST(selftest_changesDimmerOnly),
    SELFTEST(selftest_logPrintf),
    SELFTEST(selftest_pixelOrder),
    SELFTEST(selftest_pixelAddressing),
    SELFTEST(selftest_pixelMerge),
    SELFTEST(selftest_changesEachField),
    SELFTEST(selftest_e131Data),
    SELFTEST(selftest_e131Rejects),
    SELFTEST(selftest_e131Sync),
    SELFTEST(selftest_e131Sources),
    SELFTEST(selftest_showSettingsChecks),
    SELFTEST(selftest_netSettingsChecks),
    SELFTEST(selftest_improv),
    SELFTEST(selftest_firmwareEdition),
};

static int runSelftests()
{
    int failed = 0;
    for (const auto &t : s_selftests)
    {
        std::string err = t.fn();
        if (err.empty())
            printf("PASS %s\n", t.name);
        else
        {
            printf("FAIL %s: %s\n", t.name, err.c_str());
            failed++;
        }
    }
    printf("%d/%d passed\n", (int)(sizeof s_selftests / sizeof s_selftests[0]) - failed,
           (int)(sizeof s_selftests / sizeof s_selftests[0]));
    return failed ? 1 : 0;
}

// `preview --qxf`: a QLC+ fixture definition for profile 1, from the same lists as the
// chart. QLC+ (or its fixture editor) shows the channels and each gobo/macro by name.
static std::string xmlEscape(const char *s)
{
    std::string out;
    for (; *s; s++)
        switch (*s)
        {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out += *s;
        }
    return out;
}

static void printCapability(int lo, int hi, const std::string &text, const char *preset = nullptr)
{
    printf("  <Capability Min=\"%d\" Max=\"%d\"%s%s%s>%s</Capability>\n", lo, hi, preset ? " Preset=\"" : "",
           preset ? preset : "", preset ? "\"" : "", text.c_str());
}

static void printListCapabilities(const char *const *names, uint8_t count, const char *preset)
{
    for (int i = 0; i < count; i++)
    {
        int lo = 1 + 3 * i, hi = i == count - 1 ? 255 : lo + 2;
        printCapability(lo, hi, xmlEscape(names[i]), preset);
    }
}

static int printQxf()
{
    printf("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE FixtureDefinition>\n"
           "<!-- Generated by .pio/preview/preview (option qxf) from the firmware's lists; do not edit by hand. -->\n"
           "<FixtureDefinition xmlns=\"http://www.qlcplus.org/FixtureDefinition\">\n"
           " <Creator>\n  <Name>Uzumaru firmware</Name>\n  <Version>profile 1</Version>\n  <Author>Uzumaru</Author>\n"
           " </Creator>\n"
           " <Manufacturer>Lazarus Lightworks</Manufacturer>\n <Model>Uzumaru Show</Model>\n <Type>Color Changer</Type>\n");

    printf(" <Channel Name=\"Dimmer\" Preset=\"IntensityMasterDimmer\"/>\n");

    printf(" <Channel Name=\"Gobo (pattern)\">\n  <Group Byte=\"0\">Gobo</Group>\n");
    printCapability(0, 0, "Autoplay");
    printListCapabilities(gGoboNames, gGoboCount, "GoboMacro");
    printf(" </Channel>\n");

    printf(" <Channel Name=\"Speed\">\n  <Group Byte=\"0\">Speed</Group>\n");
    printCapability(0, 0, "Default speed");
    printCapability(1, 126, "Reverse, fast to slow", "FastToSlow");
    printCapability(127, 129, "Stopped");
    printCapability(130, 255, "Forward, slow to fast", "SlowToFast");
    printf(" </Channel>\n");

    printf(" <Channel Name=\"Colour macro (palette)\">\n  <Group Byte=\"0\">Colour</Group>\n");
    printCapability(0, 0, "Automatic");
    printListCapabilities(gMacroNames, gMacroCount, nullptr);
    printf(" </Channel>\n");

    printf(" <Channel Name=\"Override red\" Preset=\"IntensityRed\"/>\n"
           " <Channel Name=\"Override green\" Preset=\"IntensityGreen\"/>\n"
           " <Channel Name=\"Override blue\" Preset=\"IntensityBlue\"/>\n");

    printf(" <Channel Name=\"Override amount\">\n  <Group Byte=\"0\">Effect</Group>\n");
    printCapability(0, 0, "Off: the gobo's own colours");
    printCapability(1, 255, "Towards the override colour");
    printf(" </Channel>\n");

    printf(" <Channel Name=\"Desaturate\">\n  <Group Byte=\"0\">Effect</Group>\n");
    printCapability(0, 0, "Off: full colour");
    printCapability(1, 255, "Towards white");
    printf(" </Channel>\n");

    printf(" <Channel Name=\"Crossfade time\">\n  <Group Byte=\"0\">Speed</Group>\n");
    printCapability(0, 0, "Default (" + std::to_string(CROSSFADE_TIME / 1000) + " s)");
    printCapability(1, 1, "Hard cut");
    printCapability(2, 255, "Short to 10 s");
    printf(" </Channel>\n");

    // Pixel mode: a channel per colour per pixel (QLC+ names channels per fixture)
    static const char *const colour[] = {"Red", "Green", "Blue"};
    static const char *const preset[] = {"IntensityRed", "IntensityGreen", "IntensityBlue"};
    for (int p = 1; p <= PIXEL_COUNT; p++)
        for (int c = 0; c < 3; c++)
            printf(" <Channel Name=\"%s %d\" Preset=\"%s\"/>\n", colour[c], p, preset[c]);

    static const char *const order[] = {"Dimmer", "Gobo (pattern)", "Speed", "Colour macro (palette)",
                                        "Override red", "Override green", "Override blue", "Override amount",
                                        "Desaturate", "Crossfade time"};
    printf(" <Mode Name=\"Profile 1 (10 channels)\">\n");
    for (int i = 0; i < PROFILE1_CHANNELS; i++)
        printf("  <Channel Number=\"%d\">%s</Channel>\n", i, order[i]);
    printf(" </Mode>\n");

    // QLC+ fixtures live in one universe: pixel mode is two modes, patched as two fixtures
    // (part 1 at the start address of universe U, part 2 at address 1 of U+1). Start address 1.
    for (uint8_t part = 0; part < pixelUniverseCount(1); part++)
    {
        uint16_t first = pixelPartFirst(part, 1), count = pixelsInPart(part, 1);
        printf(" <Mode Name=\"Pixels part %d (pixels %u-%u)\">\n", part + 1, first + 1, first + count);
        int n = 0;
        if (part == 0)
            printf("  <Channel Number=\"%d\">Dimmer</Channel>\n", n++);
        int firstChannel = n;
        for (uint16_t i = 0; i < count; i++)
            for (int c = 0; c < 3; c++)
                printf("  <Channel Number=\"%d\">%s %u</Channel>\n", n++, colour[c], first + i + 1);
        for (uint16_t i = 0; i < count; i++)
        {
            int ch = firstChannel + 3 * i;
            printf("  <Head>\n   <Channel>%d</Channel>\n   <Channel>%d</Channel>\n   <Channel>%d</Channel>\n  </Head>\n", ch,
                   ch + 1, ch + 2);
        }
        printf(" </Mode>\n");
    }
    printf("</FixtureDefinition>\n");
    return 0;
}

// `preview --gdtf`: description.xml of a GDTF fixture type (GDTF 1.2) for profile 1, from the
// same lists. tools/make_gdtf.py packs it into docs/show/Lazarus_Lightworks@Uzumaru_Show.gdtf.
// Body: 185 mm across, 55 mm deep, 0.75 kg (the owner's lamp); the face glows (BeamType Glow).
// Distance across the LEDs (geometry.h's 0-255), in metres: 160 mm between the centres of opposite outer-ring LEDs,
// measured on the owner's lamp.
#define GDTF_PIXEL_SPAN_M 0.160f

static std::string gdtfName(const char *s)
{
    // GDTF Name values allow letters, digits, space and "#%'()*+-/:;<=>@_` (Annex C)
    std::string out;
    for (; *s; s++)
    {
        if (*s == '&')
            out += "and";
        else if (isalnum((unsigned char)*s) || strchr(" \"#%'()*+-/:;<=>@_`", *s))
            out += *s;
    }
    return xmlEscape(out.c_str());
}

static void gdtfChannel(int offset, const char *attribute, const char *function, const char *original,
                        const char *highlight, bool snap)
{
    printf("        <DMXChannel DMXBreak=\"1\" Offset=\"%d\" Highlight=\"%s\" Geometry=\"Beam\">\n"
           "          <LogicalChannel Attribute=\"%s\" Snap=\"%s\" Master=\"%s\">\n"
           "            <ChannelFunction Name=\"%s\" Attribute=\"%s\" OriginalAttribute=\"%s\" DMXFrom=\"0/1\" "
           "Default=\"0/1\" PhysicalFrom=\"0\" PhysicalTo=\"1\">\n",
           offset, highlight, attribute, snap ? "Yes" : "No", strcmp(attribute, "Dimmer") ? "None" : "Grand",
           function, attribute, original);
}

static void gdtfChannelEnd()
{
    printf("            </ChannelFunction>\n          </LogicalChannel>\n        </DMXChannel>\n");
}

static void gdtfSet(int from, const std::string &name)
{
    printf("              <ChannelSet Name=\"%s\" DMXFrom=\"%d/1\"/>\n", name.c_str(), from);
}

static void gdtfListSets(const char *first, const char *const *names, uint8_t count)
{
    gdtfSet(0, first);
    for (int i = 0; i < count; i++)
        gdtfSet(1 + 3 * i, gdtfName(names[i]));
}

static int printGdtf()
{
    printf("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\" ?>\n"
           "<!-- Generated by .pio/preview/preview (option gdtf) from the firmware's lists; do not edit by hand. -->\n"
           "<GDTF DataVersion=\"1.2\">\n"
           "  <FixtureType Name=\"Uzumaru Show\" ShortName=\"Uzumaru\" LongName=\"Uzumaru Show\" "
           "Manufacturer=\"Lazarus Lightworks\" Description=\"Round LED lamp: 256 LEDs on a Fibonacci spiral behind a diffuser. "
           "Profile 1: built-in patterns (gobos), palettes (colour macros), colour override.\" "
           "FixtureTypeID=\"C2DFDE4E-9AC8-4077-90FF-1396807B26EB\" Thumbnail=\"thumbnail\" CanHaveChildren=\"No\">\n");

    printf("    <AttributeDefinitions>\n"
           "      <FeatureGroups>\n"
           "        <FeatureGroup Name=\"Dimmer\" Pretty=\"Dimmer\"><Feature Name=\"Dimmer\"/></FeatureGroup>\n"
           "        <FeatureGroup Name=\"Color\" Pretty=\"Color\"><Feature Name=\"RGB\"/></FeatureGroup>\n"
           "        <FeatureGroup Name=\"Beam\" Pretty=\"Beam\"><Feature Name=\"Beam\"/></FeatureGroup>\n"
           "      </FeatureGroups>\n"
           "      <Attributes>\n"
           "        <Attribute Name=\"Dimmer\" Pretty=\"Dim\" Feature=\"Dimmer.Dimmer\" PhysicalUnit=\"None\"/>\n"
           "        <Attribute Name=\"Effects1\" Pretty=\"Gobo (pattern)\" Feature=\"Beam.Beam\" PhysicalUnit=\"None\"/>\n"
           "        <Attribute Name=\"Effects1Rate\" Pretty=\"Speed\" Feature=\"Beam.Beam\" MainAttribute=\"Effects1\" "
           "PhysicalUnit=\"Frequency\"/>\n"
           "        <Attribute Name=\"ColorMacro1\" Pretty=\"Colour macro\" Feature=\"Color.RGB\" PhysicalUnit=\"None\"/>\n"
           "        <Attribute Name=\"ColorAdd_R\" Pretty=\"R\" Feature=\"Color.RGB\" PhysicalUnit=\"ColorComponent\"/>\n"
           "        <Attribute Name=\"ColorAdd_G\" Pretty=\"G\" Feature=\"Color.RGB\" PhysicalUnit=\"ColorComponent\"/>\n"
           "        <Attribute Name=\"ColorAdd_B\" Pretty=\"B\" Feature=\"Color.RGB\" PhysicalUnit=\"ColorComponent\"/>\n"
           "        <Attribute Name=\"Effects1Adjust1\" Pretty=\"Override amount\" Feature=\"Beam.Beam\" "
           "MainAttribute=\"Effects1\" PhysicalUnit=\"None\"/>\n"
           "        <Attribute Name=\"Effects1Adjust2\" Pretty=\"Desaturate\" Feature=\"Beam.Beam\" "
           "MainAttribute=\"Effects1\" PhysicalUnit=\"None\"/>\n"
           "        <Attribute Name=\"Effects1Fade\" Pretty=\"Crossfade time\" Feature=\"Beam.Beam\" "
           "MainAttribute=\"Effects1\" PhysicalUnit=\"None\"/>\n"
           "      </Attributes>\n"
           "    </AttributeDefinitions>\n"
           "    <Wheels/>\n"
           "    <PhysicalDescriptions>\n"
           "      <Properties>\n"
           "        <Weight Value=\"0.75\"/>\n"
           "      </Properties>\n"
           "    </PhysicalDescriptions>\n"
           "    <Models>\n"
           "      <Model Name=\"Body\" Length=\"0.185\" Width=\"0.185\" Height=\"0.053\" PrimitiveType=\"Cylinder\"/>\n"
           "      <Model Name=\"Face\" Length=\"0.185\" Width=\"0.185\" Height=\"0.002\" PrimitiveType=\"Cylinder\"/>\n"
           "      <Model Name=\"Pixel\" Length=\"0.008\" Width=\"0.008\" Height=\"0.001\" PrimitiveType=\"Cylinder\"/>\n"
           "    </Models>\n"
           "    <Geometries>\n"
           "      <Geometry Name=\"Body\" Model=\"Body\" Position=\"{1,0,0,0}{0,1,0,0}{0,0,1,0}{0,0,0,1}\">\n"
           // The face is the light output: below the body, as beams point down (-Z) in GDTF
           "        <Beam Name=\"Beam\" Model=\"Face\" Position=\"{1,0,0,0}{0,1,0,0}{0,0,1,-0.0275}{0,0,0,1}\" "
           "LampType=\"LED\" PowerConsumption=\"%d\" LuminousFlux=\"400\" ColorTemperature=\"6500\" BeamAngle=\"120\" "
           "FieldAngle=\"160\" BeamRadius=\"0.0925\" BeamType=\"Glow\" ColorRenderingIndex=\"80\"/>\n"
           ,
           (int)(SHOW_MAX_POWER_MILLIAMPS * 5 / 1000));
    // Pixel mode: one light per LED at its place on the disc (geometry.h; 0-255 spans PIXEL_SPAN_M)
    for (int p = 0; p < PIXEL_COUNT; p++)
    {
        uint8_t led = pixelLed(p);
        float x = (ledXUpright[led] - 127.5f) / 255.0f * GDTF_PIXEL_SPAN_M;
        float y = (127.5f - ledYUpright[led]) / 255.0f * GDTF_PIXEL_SPAN_M;
        printf("        <Beam Name=\"Pixel %d\" Model=\"Pixel\" Position=\"{1,0,0,%.4f}{0,1,0,%.4f}{0,0,1,-0.0285}{0,0,0,1}\" "
               "LampType=\"LED\" PowerConsumption=\"0.2\" LuminousFlux=\"2\" BeamAngle=\"120\" FieldAngle=\"120\" "
               "BeamRadius=\"0.004\" BeamType=\"Glow\"/>\n",
               p + 1, x, y);
    }
    printf("      </Geometry>\n"
           "    </Geometries>\n");

    printf("    <DMXModes>\n"
           "      <DMXMode Name=\"Profile 1\" Description=\"10 channels; 0 means default on every channel\" "
           "Geometry=\"Body\">\n"
           "        <DMXChannels>\n");
    gdtfChannel(1, "Dimmer", "Dimmer", "Dimmer (square-law curve)", "255/1", false);
    gdtfChannelEnd();
    gdtfChannel(2, "Effects1", "Gobo", "Gobo (pattern)", "None", true);
    gdtfListSets("Autoplay", gGoboNames, gGoboCount);
    gdtfChannelEnd();
    gdtfChannel(3, "Effects1Rate", "Speed", "Speed", "None", false);
    gdtfSet(0, "Default speed");
    gdtfSet(1, "Reverse fast to slow");
    gdtfSet(127, "Stopped");
    gdtfSet(130, "Forward slow to fast");
    gdtfChannelEnd();
    gdtfChannel(4, "ColorMacro1", "Colour macro", "Colour macro (palette)", "None", true);
    gdtfListSets("Automatic", gMacroNames, gMacroCount);
    gdtfChannelEnd();
    gdtfChannel(5, "ColorAdd_R", "Override red", "Override colour: red", "None", false);
    gdtfChannelEnd();
    gdtfChannel(6, "ColorAdd_G", "Override green", "Override colour: green", "None", false);
    gdtfChannelEnd();
    gdtfChannel(7, "ColorAdd_B", "Override blue", "Override colour: blue", "None", false);
    gdtfChannelEnd();
    gdtfChannel(8, "Effects1Adjust1", "Override amount", "Override amount", "None", false);
    gdtfSet(0, "Off: the gobo's own colours");
    gdtfSet(1, "Towards the override colour");
    gdtfChannelEnd();
    gdtfChannel(9, "Effects1Adjust2", "Desaturate", "Desaturate", "None", false);
    gdtfSet(0, "Off: full colour");
    gdtfSet(1, "Towards white");
    gdtfChannelEnd();
    gdtfChannel(10, "Effects1Fade", "Crossfade time", "Crossfade time", "None", true);
    gdtfSet(0, "Default (" + std::to_string(CROSSFADE_TIME / 1000) + " s)");
    gdtfSet(1, "Hard cut");
    gdtfSet(2, "Short to 10 s");
    gdtfChannelEnd();
    printf("        </DMXChannels>\n"
           "        <Relations/>\n"
           "        <FTMacros/>\n"
           "      </DMXMode>\n");

    // Pixel mode, start address 1: break 1 = the dimmer and pixels 1-170, break 2 = pixels 171-256
    printf("      <DMXMode Name=\"Pixels\" Description=\"Master dimmer + 256 RGB pixels from the centre outward; "
           "two universes (DMX breaks), start address 1\" Geometry=\"Body\">\n"
           "        <DMXChannels>\n"
           "        <DMXChannel DMXBreak=\"1\" Offset=\"1\" Highlight=\"255/1\" Geometry=\"Body\">\n"
           "          <LogicalChannel Attribute=\"Dimmer\" Snap=\"No\" Master=\"Grand\">\n"
           "            <ChannelFunction Name=\"Dimmer\" Attribute=\"Dimmer\" OriginalAttribute=\"Master dimmer "
           "(square-law curve)\" DMXFrom=\"0/1\" Default=\"0/1\" PhysicalFrom=\"0\" PhysicalTo=\"1\"/>\n"
           "          </LogicalChannel>\n"
           "        </DMXChannel>\n");
    static const char *const rgb[] = {"ColorAdd_R", "ColorAdd_G", "ColorAdd_B"};
    for (uint8_t part = 0; part < pixelUniverseCount(1); part++)
        for (uint16_t i = 0; i < pixelsInPart(part, 1); i++)
            for (int c = 0; c < 3; c++)
                printf("        <DMXChannel DMXBreak=\"%d\" Offset=\"%d\" Highlight=\"255/1\" Geometry=\"Pixel %d\">\n"
                       "          <LogicalChannel Attribute=\"%s\" Snap=\"No\" Master=\"None\">\n"
                       "            <ChannelFunction Name=\"%s\" Attribute=\"%s\" DMXFrom=\"0/1\" Default=\"0/1\" "
                       "PhysicalFrom=\"0\" PhysicalTo=\"1\"/>\n"
                       "          </LogicalChannel>\n"
                       "        </DMXChannel>\n",
                       part + 1, pixelPartFirstChannel(part, 1) + 3 * i + c, pixelPartFirst(part, 1) + i + 1, rgb[c],
                       rgb[c], rgb[c]);
    printf("        </DMXChannels>\n"
           "        <Relations/>\n"
           "        <FTMacros/>\n"
           "      </DMXMode>\n"
           "    </DMXModes>\n"
           "    <Revisions/>\n"
           "    <FTPresets/>\n"
           "    <Protocols>\n"
           "      <Art-Net/>\n"
           "      <sACN/>\n"
           "    </Protocols>\n"
           "  </FixtureType>\n"
           "</GDTF>\n");
    return 0;
}

// `preview --dmx-chart`: the channel chart for the lighting desk, generated
// from the firmware's own lists (docs/show/DMX_CHART.md).
static void printRanges(const char *const *names, uint8_t count)
{
    printf("| DMX | # | Name |\n|-----|---|------|\n");
    for (int i = 0; i < count; i++)
    {
        int lo = 1 + 3 * i, hi = i == count - 1 ? 255 : lo + 2;
        printf("| %d-%d | %d | %s |\n", lo, hi, i + 1, names[i]);
    }
}

static int printDmxChart()
{
    printf("# Uzumaru Show: DMX chart, profile 1 (\"gobo\" mode)\n\n"
           "Generated by `.pio/preview/preview --dmx-chart` from the firmware's lists; do not edit by hand.\n\n"
           "10 channels from the start address (default: universe 0, address 1). "
           "**0 means default on every channel**: with only the dimmer up the lamp looks like the home lamp.\n\n"
           "| Ch | Function | Values |\n|----|----------|--------|\n"
           "| 1 | Dimmer | 0 = black ... 255 = full (square-law curve: 128 is about a quarter of the light) |\n"
           "| 2 | Gobo (pattern) | 0 = autoplay (a new gobo every %d s); then 3 values per gobo, see below |\n"
           "| 3 | Speed | 0 = default; 1-126 reverse (1 = fastest); 127-129 stopped; 130-255 forward (255 = fastest) |\n"
           "| 4 | Colour macro (palette) | 0 = automatic (a new palette every %d s); then 3 values per macro, see below |\n"
           "| 5 | Override colour: red | 0-255 |\n"
           "| 6 | Override colour: green | 0-255 |\n"
           "| 7 | Override colour: blue | 0-255 |\n"
           "| 8 | Override amount | 0 = the gobo's own colours ... 255 = fully the override colour (the gobo keeps its shape) |\n"
           "| 9 | Desaturate | 0 = normal ... 255 = white |\n"
           "| 10 | Crossfade time | 0 = default (%d s); 1 = hard cut; 2-255 = up to 10 s |\n\n"
           "Over sACN (default, universe 1) or Art-Net (universe 0), chosen on the lamp's web page. "
           "When DMX stops, the lamp holds the last look. After power-on it runs its own playlist until "
           "the first DMX packet arrives.\n\n"
           "## Gobos (channel 2)\n\n",
           SECONDS_PER_PATTERN, SECONDS_PER_PALETTE, CROSSFADE_TIME / 1000);
    printRanges(gGoboNames, gGoboCount);
    printf("\n## Colour macros (channel 4)\n\nFrom bright to dark: the last ones have dark stretches and leave "
           "some gobos mostly dark.\n\n");
    printRanges(gMacroNames, gMacroCount);

    printf("\n## Pixel mode\n\n"
           "Chosen on the lamp's web page (`http://<lamp>/`), with the universe and start address. A master dimmer "
           "(same curve as channel 1 above) and 256 RGB pixels, numbered from the centre outward. Pixels never "
           "straddle two universes. With start address 1 on universe U:\n\n"
           "| Universe | Channels | Function |\n|----------|----------|----------|\n"
           "| U | 1 | Master dimmer |\n");
    for (uint8_t part = 0; part < pixelUniverseCount(1); part++)
    {
        uint16_t first = pixelPartFirst(part, 1), count = pixelsInPart(part, 1);
        uint16_t channel = pixelPartFirstChannel(part, 1);
        printf("| U%s | %u-%u | pixels %u-%u (red, green, blue each) |\n", part ? "+1" : "", channel,
               channel + 3 * count - 1, first + 1, first + count);
    }
    printf("\nThe lamp shows a frame once every universe of it has arrived (or on ArtSync, if the sender uses it) "
           "and holds the last frame when the data stops. Before the first packet it runs its own playlist.\n");
    return 0;
}
