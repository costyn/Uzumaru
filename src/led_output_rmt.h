// LED output for the Atom Lite (classic ESP32) on Wi-Fi: ESP-IDF's RMT driver, with as much
// RMT memory as the chip allows. Confirmed at the lamp with Wi-Fi on, December 2026.
//
// The classic ESP32's RMT has no DMA: an interrupt refills the RMT memory while a frame goes
// out. FastLED's driver gives the channel 2 or 3 memory blocks (128-192 symbols), so a refill
// that waits more than ~80 µs behind a Wi-Fi interrupt breaks the signal up. Here the channel
// takes all 8 blocks (512 symbols, half refilled at a time): a refill may wait ~320 µs.
//
// Only public ESP-IDF APIs (driver/rmt_tx.h, its bytes and copy encoders): no FastLED
// internals, so nothing to check on a FastLED upgrade. FastLED still applies brightness,
// colour correction and the power limit.
#pragma once
#include <FastLED.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_encoder.h>

class RmtController : public CPixelLEDController<RGB>
{
public:
    explicit RmtController(int pin) : mPin(pin) {}
    void init() FL_NO_EXCEPT override {}
    // How the output was set up (the first show() runs before the log is ready)
    const char *status() const { return mStatus; }

protected:
    void showPixels(PixelController<RGB> &pixels) FL_NO_EXCEPT override
    {
        if (!mChannel && !create(pixels.size()))
            return;
        // The previous frame (and its reset gap) may still be going out from the buffer
        rmt_tx_wait_all_done(mChannel, 100);
        uint8_t *out = mBuffer;
        size_t n = 0;
        while (pixels.has(1))
        {
            uint8_t r = pixels.loadAndScale0();
            uint8_t g = pixels.loadAndScale1();
            uint8_t b = pixels.loadAndScale2();
            out[n++] = g; // WS2812: GRB
            out[n++] = r;
            out[n++] = b;
            pixels.advanceData();
            pixels.stepDithering();
        }
        rmt_transmit_config_t tx = {};
        rmt_transmit(mChannel, mBytes, out, n, &tx);
        // The reset gap after the frame (WS2812: >280 µs low), so the next frame may follow at once
        rmt_transmit(mChannel, mCopy, &mReset, sizeof mReset, &tx);
    }

private:
    bool create(int count)
    {
        mBuffer = (uint8_t *)malloc(count * 3);
        if (!mBuffer)
        {
            snprintf(mStatus, sizeof mStatus, "RMT: no memory for %d LEDs", count);
            return false;
        }
        rmt_tx_channel_config_t ch = {};
        ch.gpio_num = (gpio_num_t)mPin;
        ch.clk_src = RMT_CLK_SRC_DEFAULT;
        ch.resolution_hz = 40 * 1000 * 1000; // 25 ns ticks
        ch.trans_queue_depth = 4;
        ch.intr_priority = 3; // the highest the driver allows; Wi-Fi's own interrupts still come first
        // All 8 blocks, or as many as are free (another RMT channel may hold some)
        esp_err_t err = ESP_FAIL;
        size_t symbols;
        for (symbols = 8 * SOC_RMT_MEM_WORDS_PER_CHANNEL; symbols >= SOC_RMT_MEM_WORDS_PER_CHANNEL; symbols /= 2)
        {
            ch.mem_block_symbols = symbols;
            err = rmt_new_tx_channel(&ch, &mChannel);
            if (err == ESP_OK)
                break;
            mChannel = nullptr;
        }
        if (err != ESP_OK)
        {
            snprintf(mStatus, sizeof mStatus, "RMT channel FAILED (%s)", esp_err_to_name(err));
            return false;
        }
        // FastLED's WS2812 timings (T1 250, T2 625, T3 375 ns) as high/low times, in 25 ns ticks
        rmt_bytes_encoder_config_t bytes = {};
        bytes.bit0 = {{10, 1, 40, 0}}; // 0: 250 ns high, 1000 ns low
        bytes.bit1 = {{35, 1, 15, 0}}; // 1: 875 ns high, 375 ns low
        bytes.flags.msb_first = 1;
        rmt_copy_encoder_config_t copy = {};
        if (rmt_new_bytes_encoder(&bytes, &mBytes) != ESP_OK || rmt_new_copy_encoder(&copy, &mCopy) != ESP_OK ||
            rmt_enable(mChannel) != ESP_OK)
        {
            snprintf(mStatus, sizeof mStatus, "RMT encoder FAILED");
            rmt_del_channel(mChannel);
            mChannel = nullptr;
            return false;
        }
        snprintf(mStatus, sizeof mStatus, "RMT, %u memory symbols, %d LEDs", (unsigned)symbols, count);
        return true;
    }

    int mPin;
    rmt_channel_handle_t mChannel = nullptr;
    rmt_encoder_handle_t mBytes = nullptr, mCopy = nullptr;
    uint8_t *mBuffer = nullptr;
    rmt_symbol_word_t mReset = {{6000, 0, 6000, 0}}; // 2 x 150 µs low (in RAM: the RMT interrupt reads it)
    char mStatus[64] = "not started";
};
