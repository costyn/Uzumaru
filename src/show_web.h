// The Show edition's web server: a live log page at / (websocket /debug) and
// ElegantOTA at /update, so the lamp needs no USB once it is on the network.
#ifndef SHOW_WEB_H
#define SHOW_WEB_H

void webLogBegin(); // first thing in setup(): keeps the log from boot on
void webSetup();    // after networkSetup()
void webTick();  // from a task, about once a second

#endif
