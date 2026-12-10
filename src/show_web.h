// The web server of networked lamps (Show edition and home lamps on Wi-Fi): the page at /
// (status, settings, live log over the websocket /debug) and firmware updates (POST
// /api/firmware), so the lamp needs no USB once it is on the network.
#ifndef SHOW_WEB_H
#define SHOW_WEB_H

void webLogBegin(); // first thing in setup(): keeps the log from boot on
void webSetup();    // after networkSetup()
void webTick();  // from a task, about once a second

#endif
