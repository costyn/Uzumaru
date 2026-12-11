// The web page's files (web/), gzipped into the firmware by tools/web_files.py (src/web_files.cpp, generated
// on every build). show_web.cpp serves them with "Content-Encoding: gzip".
#ifndef WEB_FILES_H
#define WEB_FILES_H

#include <stddef.h>
#include <stdint.h>

struct WebFile
{
    const char *path; // as served: "/", "/app.js"...
    const char *type;
    const uint8_t *data;
    size_t size;
};

extern const WebFile g_webFiles[];
extern const uint8_t g_webFileCount;

#endif
