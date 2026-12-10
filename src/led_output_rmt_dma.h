// LED output for the ESP32-S3 (Atom S3 Lite, home and Show): RMT with DMA.
//
// FastLED 3.9.15's own S3 driver (RMT5) hard-codes DMA off: the RMT then sends from a
// 48-symbol buffer that an interrupt routine refills about 150 times per frame, and when
// other interrupts (I2C, USB) delay it the signal breaks up: random LEDs flash, mostly
// green (the first byte of each WS2812 LED), when the knob is turned quickly. With DMA the
// whole frame streams from memory. Confirmed at the lamp, December 2026.
// FastLED's clockless SPI driver (also DMA) corrupts the heap on this core, and its S3
// I2S driver needs PSRAM, which the Atom S3 Lite doesn't have.
//
// This controller uses Espressif's led_strip component as bundled with FastLED, so
// FastLED still applies brightness, colour correction and the power limit. It includes
// FastLED's internal paths (third_party/espressif/led_strip): check them on a FastLED upgrade.
#pragma once
#include <FastLED.h>
#include "third_party/espressif/led_strip/src/led_strip.h"
#include "third_party/espressif/led_strip/src/led_strip_rmt.h"

class RmtDmaController : public CPixelLEDController<RGB>
{
public:
    explicit RmtDmaController(int pin) : mPin(pin) {}
    void init() override {}
    // How the output was set up (the first show() runs before the log is ready)
    const char *status() const { return mStatus; }

protected:
    void showPixels(PixelController<RGB> &pixels) override
    {
        if (!mStrip && !create(pixels.size()))
            return;
        led_strip_refresh_wait_done(mStrip); // the previous frame is still being sent from the buffer
        uint32_t i = 0;
        while (pixels.has(1))
        {
            uint8_t r = pixels.loadAndScale0();
            uint8_t g = pixels.loadAndScale1();
            uint8_t b = pixels.loadAndScale2();
            led_strip_set_pixel(mStrip, i++, r, g, b);
            pixels.advanceData();
            pixels.stepDithering();
        }
        led_strip_refresh_async(mStrip); // the next frame renders while this one goes out
    }

private:
    bool create(int count)
    {
        led_strip_config_t strip = {};
        strip.strip_gpio_num = mPin;
        strip.max_leds = count;
        strip.led_model = LED_MODEL_WS2812;
        strip.color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB;
        // FastLED's WS2812 timings (T1 250, T2 625, T3 375 ns) as high/low times
        strip.timings = {.t0h = 250, .t1h = 875, .t0l = 1000, .t1l = 375, .reset = 280};
        led_strip_rmt_config_t rmt = {};
        rmt.clk_src = RMT_CLK_SRC_DEFAULT;
        rmt.resolution_hz = 10 * 1000 * 1000;
        rmt.mem_block_symbols = 1024; // with DMA: the DMA buffer, in RMT symbols
        rmt.flags.with_dma = 1;
        esp_err_t err = led_strip_new_rmt_device(&strip, &rmt, &mStrip);
        if (err != ESP_OK)
        {
            // Without DMA, as FastLED's own driver does, so the LEDs still work
            mStrip = nullptr;
            rmt.mem_block_symbols = 0;
            rmt.flags.with_dma = 0;
            esp_err_t err2 = led_strip_new_rmt_device(&strip, &rmt, &mStrip);
            snprintf(mStatus, sizeof(mStatus), "RMT with DMA failed (%s); without DMA: %s", esp_err_to_name(err),
                     esp_err_to_name(err2));
            if (err2 != ESP_OK)
                mStrip = nullptr;
        }
        else
        {
            snprintf(mStatus, sizeof(mStatus), "RMT with DMA, %d LEDs", count);
        }
        return mStrip != nullptr;
    }

    int mPin;
    led_strip_handle_t mStrip = nullptr;
    char mStatus[96] = "not started";
};
