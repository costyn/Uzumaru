// Improv Wi-Fi over the USB serial port (https://www.improv-wifi.com/serial/): after the web
// installer (ESP Web Tools) flashes a home lamp, it asks for the Wi-Fi network and sends it here.
// Home lamps only (UZUMARU_WIFI).
#ifndef IMPROV_H
#define IMPROV_H

void improvPoll(); // task callback: reads the serial port, answers, follows a Wi-Fi attempt

#endif
