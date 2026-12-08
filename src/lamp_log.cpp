#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

#include "lamp_log.h"

static LogSink s_sink = nullptr;

void logSetSink(LogSink sink)
{
    s_sink = sink;
}

void logPrintf(const char *format, ...)
{
    char message[320];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);
    Serial.printf("%s", message); // the one place that writes to Serial directly

    LogSink sink = s_sink;
    if (!sink)
        return;
    size_t n = strlen(message);
    if (n > 0 && message[n - 1] == '\n')
        message[n - 1] = '\0';
    sink(message);
}
