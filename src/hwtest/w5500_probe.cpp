// W5500 probe: a standalone test firmware (env m5stack_atoms3_w5500probe) that
// talks to the W5500 over plain SPI, without the ESP32 Ethernet driver, and
// prints what the chip reports. For telling wiring/hardware problems from
// driver problems. Only compiled with -D UZUMARU_W5500_PROBE.
#ifdef UZUMARU_W5500_PROBE
#include <Arduino.h>
#include <SPI.h>
#include <FastLED.h>
#include "config.h" // after FastLED.h (DATA_PIN)

static SPIClass s_spi(HSPI);
static CRGB s_leds[NUM_LEDS];

// W5500 common registers (datasheet section 3.1)
#define W5500_MR 0x0000      // mode
#define W5500_PHYCFGR 0x002E // PHY configuration and status
#define W5500_VERSIONR 0x0039 // always 0x04

static uint8_t readReg(uint16_t addr)
{
    s_spi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0)); // slow: rule out signal quality
    digitalWrite(W5500_CS, LOW);
    s_spi.transfer(addr >> 8);
    s_spi.transfer(addr & 0xFF);
    s_spi.transfer(0x00); // common register block, read, variable length
    uint8_t v = s_spi.transfer(0x00);
    digitalWrite(W5500_CS, HIGH);
    s_spi.endTransaction();
    return v;
}

static void writeReg(uint16_t addr, uint8_t v)
{
    s_spi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(W5500_CS, LOW);
    s_spi.transfer(addr >> 8);
    s_spi.transfer(addr & 0xFF);
    s_spi.transfer(0x04); // common register block, write, variable length
    s_spi.transfer(v);
    digitalWrite(W5500_CS, HIGH);
    s_spi.endTransaction();
}

static void printPhy(const char *when)
{
    uint8_t version = readReg(W5500_VERSIONR);
    uint8_t phy = readReg(W5500_PHYCFGR);
    static const char *const modes[] = {"10BT half, auto-neg off", "10BT full, auto-neg off", "100BT half, auto-neg off",
                                        "100BT full, auto-neg off", "100BT half, auto-neg on", "not used",
                                        "POWER DOWN", "all capable, auto-neg on"};
    Serial.printf("%8lu ms %-14s VERSIONR 0x%02X (%s)  PHYCFGR 0x%02X: link %s, %s, %s duplex, mode set by %s: %s  INT pin %s\n",
                  millis(), when, version, version == 0x04 ? "ok" : "WRONG: expect 0x04", phy,
                  phy & 0x01 ? "UP" : "down", phy & 0x02 ? "100M" : "10M", phy & 0x04 ? "full" : "half",
                  phy & 0x40 ? "software" : "PMODE pins", modes[(phy >> 3) & 0x07],
                  digitalRead(W5500_INT) ? "high" : "LOW");
}

void setup()
{
    FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(s_leds, NUM_LEDS);
    FastLED.clear(true); // keep the LED board dark
    Serial.begin(115200);
    uint32_t start = millis();
    while (!Serial && millis() - start < 3000)
        delay(10);
    Serial.printf("\nW5500 probe: SCK %d, MOSI %d, MISO %d, CS %d, INT %d, RST %d\n", W5500_SCK, W5500_MOSI,
                  W5500_MISO, W5500_CS, W5500_INT, W5500_RST);
    pinMode(W5500_CS, OUTPUT);
    digitalWrite(W5500_CS, HIGH);
    pinMode(W5500_INT, INPUT_PULLUP);
    s_spi.begin(W5500_SCK, W5500_MISO, W5500_MOSI, W5500_CS);
    delay(100);
    printPhy("at boot");
    // Chip software reset, then PHY reset with "all capable, auto-negotiation"
    writeReg(W5500_MR, 0x80);
    delay(10);
    printPhy("after MR reset");
    writeReg(W5500_PHYCFGR, 0x78); // OPMD=1 (software), all capable, RST=0 (reset)
    delay(10);
    writeReg(W5500_PHYCFGR, 0xF8); // release reset
    printPhy("after PHY reset");
}

// Every 15 s try the next PHY mode: a link at 10 Mbit only points at a marginal
// analog side (socket magnetics, termination), none at all at the receive path.
static const struct
{
    uint8_t phycfgr; // OPMD=1 (software) + mode, with RST=0; RST is then released
    const char *name;
} s_modes[] = {
    {0x78, "all capable, auto-neg"},
    {0x58, "100BT full, fixed"},
    {0x40, "10BT half, fixed"},
    {0x48, "10BT full, fixed"},
};

void loop()
{
    static uint8_t mode = 0;
    static uint32_t modeSince = millis();
    delay(1000);
    if (millis() - modeSince > 15000)
    {
        mode = (mode + 1) % (sizeof s_modes / sizeof s_modes[0]);
        modeSince = millis();
        writeReg(W5500_PHYCFGR, s_modes[mode].phycfgr);
        delay(10);
        writeReg(W5500_PHYCFGR, s_modes[mode].phycfgr | 0x80);
        Serial.printf("--- PHY mode: %s ---\n", s_modes[mode].name);
    }
    printPhy("");
}
#endif
