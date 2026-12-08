// Log output for every lamp: Serial, plus an optional sink that gets each message too
// (the Show edition's web log, see show_web.cpp). Use logPrintf() instead of logPrintf().
#ifndef LAMP_LOG_H
#define LAMP_LOG_H

void logPrintf(const char *format, ...) __attribute__((format(printf, 1, 2)));

// Called with each message, without its trailing newline. May run on any task.
typedef void (*LogSink)(const char *message);
void logSetSink(LogSink sink);

#endif
