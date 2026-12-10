// Which edition a firmware image is for (pure: the desktop self-test checks it).
//
// Every image carries the text "UZUMARU-EDITION:<edition>;" (show_web.cpp), where <edition> is the
// board header's FIRMWARE_EDITION (atoms3, atomlite, show: the release file names). The update
// endpoint scans an upload for it as it streams in, so a Show image can't go onto a home lamp:
// both are ESP32-S3 images, which the bootloader's own chip check lets through. Images from
// before this mark (3.4.0 and older) carry none.
#ifndef FIRMWARE_EDITION_H
#define FIRMWARE_EDITION_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

class EditionScanner
{
public:
    static constexpr size_t MAX_EDITION = 15;

    // The next piece of the image; a mark may straddle two pieces.
    void feed(const uint8_t *data, size_t len)
    {
        for (size_t i = 0; i < len && !mFound; i++)
            step(data[i]);
    }
    bool found() const { return mFound; }
    const char *edition() const { return mEdition; } // "" until found

private:
    // A small state machine over the bytes: the prefix, then [a-z0-9]+ and ';'. The prefix also
    // appears in the scanner's own code (this string), followed by a zero byte: that doesn't count.
    void step(uint8_t c)
    {
        static const char PREFIX[] = "UZUMARU-EDITION:";
        const size_t prefixLen = sizeof PREFIX - 1;
        if (mMatched < prefixLen)
        {
            if (c == (uint8_t)PREFIX[mMatched])
                mMatched++;
            else
                mMatched = (c == (uint8_t)PREFIX[0]) ? 1 : 0;
            mLen = 0;
            return;
        }
        if (c == ';' && mLen > 0)
        {
            mEdition[mLen] = 0;
            mFound = true;
            return;
        }
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok && mLen < MAX_EDITION)
        {
            mEdition[mLen++] = (char)c;
            return;
        }
        mMatched = (c == (uint8_t)PREFIX[0]) ? 1 : 0; // not a mark: look for the next one
        mLen = 0;
        mEdition[0] = 0;
    }

    size_t mMatched = 0;
    size_t mLen = 0;
    char mEdition[MAX_EDITION + 1] = "";
    bool mFound = false;
};

#endif
