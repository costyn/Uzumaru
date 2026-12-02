// Desktop self-tests for the Show edition logic: `preview --selftest`.
// Included from host_main.cpp. Each test returns an empty string on success,
// or what went wrong.
#include <string>
#include "color_override.h"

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

#define SELFTEST(fn) {#fn, fn}
static const struct
{
    const char *name;
    std::string (*fn)();
} s_selftests[] = {
    SELFTEST(selftest_overrideIdentity),
    SELFTEST(selftest_overrideFull),
    SELFTEST(selftest_overrideKeepsBlack),
    SELFTEST(selftest_desaturateFull),
    SELFTEST(selftest_overrideHalf),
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
