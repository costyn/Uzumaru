#ifdef UZUMARU_NETWORK
#include <ESPAsyncWebServer.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <ArduinoJson.h>

#include "show_web.h"
#include "web_control.h"
#include "web_files.h"
#include "globals.h"
#include "controls.h"
#include "show_settings.h"
#include "orientation.h"
#include "show_pixels.h"
#include "show_network.h"
#include "show_dmx.h"
#include "version.h"
#include "firmware_edition.h"

static AsyncWebServer s_server(80);
static AsyncWebSocket s_logSocket("/debug");

// The last log lines, sent to a page when it connects, so the boot log is not lost.
static constexpr uint8_t HISTORY_LINES = 60;
static String s_history[HISTORY_LINES];
static uint8_t s_historyNext = 0;
static bool s_historyFull = false;
static SemaphoreHandle_t s_historyLock;
static const char HISTORY_END[] = "--- live ---";

// When to restart (millis), 0 = no restart pending. Set from the web server's task,
// carried out by webTick() on the main loop, after the HTTP reply has gone out.
static volatile uint32_t s_restartAt = 0;
static const char *s_restartWhy = "";

// While an update runs (0 = none): when data last arrived, to resume the LEDs if it stalls.
static volatile uint32_t s_lastUpdateProgress = 0;

// The mark the update check looks for in an uploaded image (firmware_edition.h). Not const and
// read by sendStatus(), so neither the compiler nor the linker drops it from the image.
char g_editionMark[] = "UZUMARU-EDITION:" FIRMWARE_EDITION ";";
static const size_t EDITION_AT = sizeof "UZUMARU-EDITION:" - 1;

static void requestRestart(const char *why)
{
    s_restartWhy = why;
    s_restartAt = millis() + 1500;
}

// The page (tabs: control, status, DMX, network, log, system): web/, gzipped into the firmware by
// tools/web_files.py. Browsers unpack it themselves.
static void serveWebFiles()
{
    for (uint8_t i = 0; i < g_webFileCount; i++)
    {
        const WebFile *f = &g_webFiles[i];
        s_server.on(f->path, HTTP_GET, [f](AsyncWebServerRequest *request)
                    {
                        AsyncWebServerResponse *response = request->beginResponse(200, f->type, f->data, f->size);
                        response->addHeader("Content-Encoding", "gzip");
                        request->send(response);
                    });
    }
}

static void addToHistory(const char *message)
{
    if (xSemaphoreTake(s_historyLock, pdMS_TO_TICKS(20)) != pdTRUE)
        return;
    s_history[s_historyNext] = message;
    s_historyNext = (s_historyNext + 1) % HISTORY_LINES;
    s_historyFull = s_historyFull || s_historyNext == 0;
    xSemaphoreGive(s_historyLock);
}

static void sendHistory(AsyncWebSocketClient *client)
{
    if (xSemaphoreTake(s_historyLock, pdMS_TO_TICKS(100)) != pdTRUE)
        return;
    uint8_t start = s_historyFull ? s_historyNext : 0;
    uint8_t count = s_historyFull ? HISTORY_LINES : s_historyNext;
    for (uint8_t i = 0; i < count; i++)
        client->text(s_history[(start + i) % HISTORY_LINES]);
    xSemaphoreGive(s_historyLock);
    client->text(HISTORY_END); // the lines after this are live
}

// Every log message: keep it, and send it to the open log pages.
static void logToWeb(const char *message)
{
    addToHistory(message);
    if (s_logSocket.count() > 0 && s_logSocket.availableForWriteAll())
        s_logSocket.textAll(message);
}

static void onLogSocket(AsyncWebSocket *, AsyncWebSocketClient *client, AwsEventType type, void *, uint8_t *, size_t)
{
    if (type == WS_EVT_CONNECT)
    {
        sendHistory(client);
        logPrintf("%s: web: log page opened from %s\n", timeToString().c_str(), client->remoteIP().toString().c_str());
    }
}

// --- JSON API for the page ---

static void sendJson(AsyncWebServerRequest *request, const JsonDocument &doc)
{
    String body;
    serializeJson(doc, body);
    request->send(200, "application/json", body);
}

static String ipText(uint32_t ip)
{
    char text[16];
    formatIp(ip, text);
    return text;
}

static void sendStatus(AsyncWebServerRequest *request)
{
    JsonDocument doc;
    JsonObject lamp = doc["lamp"].to<JsonObject>();
    lamp["board"] = BOARD_NAME;
    lamp["version"] = g_firmwareVersion;
    lamp["edition"] = String(g_editionMark + EDITION_AT, strlen(g_editionMark) - EDITION_AT - 1); // = FIRMWARE_EDITION
    lamp["built"] = __DATE__ " " __TIME__;
    lamp["uptimeS"] = millis() / 1000;
    lamp["freeHeap"] = ESP.getFreeHeap();
    lamp["brightness"] = g_currentBrightness;

    const NetStatus n = networkStatus();
    JsonObject net = doc["network"].to<JsonObject>();
    net["hostname"] = networkHostname();
    net["wifi"] = n.wifi;
    if (n.wifi)
    {
        net["ssid"] = n.ssid;
        net["rssi"] = n.rssi;
        net["wifiSaved"] = g_netSettings.wifiSsid;
    }
    net["linkUp"] = n.linkUp;
    net["speedMbps"] = n.speedMbps;
    net["fullDuplex"] = n.fullDuplex;
    net["fixedLink"] = n.fixedLink;
    net["dhcp"] = g_netSettings.dhcp;
    net["linkLocal"] = n.linkLocal;
    net["ip"] = n.ip ? ipText(n.ip) : "";
    net["subnet"] = n.ip ? ipText(n.subnet) : "";
    net["gateway"] = n.ip ? ipText(n.gateway) : "";
    net["dns"] = n.ip ? ipText(n.dns1) : "";
    char mac[18];
    snprintf(mac, sizeof mac, "%02X:%02X:%02X:%02X:%02X:%02X", n.mac[0], n.mac[1], n.mac[2], n.mac[3], n.mac[4],
             n.mac[5]);
    net["mac"] = mac;
    net["apActive"] = n.apActive;
    net["apIp"] = n.apActive ? ipText(n.apIp) : "";
    net["apClients"] = n.apClients;

    const ShowSettings &s = g_showSettings;
    const DmxStatus d = dmxStatus();
    JsonObject dmx = doc["dmx"].to<JsonObject>();
    dmx["protocol"] = showProtocolName(s.protocol);
    dmx["mode"] = showModeName(s.mode);
    dmx["universe"] = s.universe;
    dmx["universes"] = s.mode == SHOW_MODE_PIXELS ? pixelUniverseCount(s.startAddress) : 1;
    dmx["address"] = s.startAddress;
    dmx["inControl"] = d.inControl;
    dmx["source"] = d.sourceIp ? ipText(d.sourceIp) : "";
    dmx["sourceName"] = d.sourceName;
    if (d.lastPacketMs)
        dmx["lastPacketAgoMs"] = millis() - d.lastPacketMs;
    else
        dmx["lastPacketAgoMs"] = nullptr;
    dmx["packetsPerSecond"] = d.packetsPerSecond10 / 10.0f;
    dmx["framesPerSecond"] = d.framesPerSecond;
    dmx["ignored"] = d.ignored;
    sendJson(request, doc);
}

static void sendSettings(AsyncWebServerRequest *request)
{
    JsonDocument doc;
    const ShowSettings &s = g_showSettings;
    JsonObject dmx = doc["dmx"].to<JsonObject>();
    dmx["protocol"] = s.protocol;
    dmx["mode"] = s.mode;
    dmx["universe"] = s.universe;
    dmx["address"] = s.startAddress;

    const NetSettings &n = g_netSettings;
    JsonObject net = doc["network"].to<JsonObject>();
    net["hostname"] = n.hostname;
    net["hostnameNow"] = networkHostname();
    net["dhcp"] = n.dhcp;
    net["ip"] = ipText(n.ip);
    net["gateway"] = n.gateway ? ipText(n.gateway) : "";
    net["subnet"] = ipText(n.subnet);
    net["dns1"] = n.dns1 ? ipText(n.dns1) : "";
    net["dns2"] = n.dns2 ? ipText(n.dns2) : "";
    net["apSsid"] = n.apSsid;
    net["apPasswordIsDefault"] = strcmp(n.apPassword, AP_DEFAULT_PASSWORD) == 0;
    net["apPasswordDefault"] = AP_DEFAULT_PASSWORD; // printed in the manual anyway
#ifdef UZUMARU_WIFI
    net["wifiSsid"] = n.wifiSsid;
    net["wifiPasswordSet"] = n.wifiPassword[0] != 0;
#endif
    doc["lamp"]["rotation"] = orientationQuarterTurns() * 90;
    sendJson(request, doc);
}

// A form field's text; false if it is missing.
static bool field(AsyncWebServerRequest *request, const char *name, String &value)
{
    if (!request->hasParam(name, true))
        return false;
    value = request->getParam(name, true)->value();
    value.trim();
    return true;
}

// A form field as a number in [lo, hi]; false if missing, not a number or out of range.
static bool numberField(AsyncWebServerRequest *request, const char *name, long lo, long hi, long &out)
{
    String text;
    if (!field(request, name, text) || text.isEmpty())
        return false;
    for (size_t i = 0; i < text.length(); i++)
        if (!isdigit((unsigned char)text[i]))
            return false;
    out = text.toInt();
    return out >= lo && out <= hi && text.length() <= 6;
}

// How the lamp is mounted: rotation=0|90|180|270 (clockwise). Applied at once, no restart.
static void saveLampSettings(AsyncWebServerRequest *request)
{
    long degrees;
    if (!numberField(request, "rotation", 0, 270, degrees) || degrees % 90)
    {
        request->send(400, "text/plain", "rotation: 0, 90, 180 or 270 degrees");
        return;
    }
    const char *problem = orientationSave(degrees / 90);
    if (problem)
    {
        request->send(400, "text/plain", problem);
        return;
    }
    logPrintf("%s: web: picture turned %ld degrees\n", timeToString().c_str(), degrees);
    request->send(200, "text/plain", "saved");
}

static void saveDmxSettings(AsyncWebServerRequest *request)
{
    long protocol, mode, universe, address;
    if (!numberField(request, "protocol", 0, 2, protocol) || !numberField(request, "mode", 0, 1, mode) ||
        !numberField(request, "universe", 0, 65535, universe) || !numberField(request, "address", 0, 65535, address))
    {
        request->send(400, "text/plain", "protocol, mode, universe and start address must be numbers");
        return;
    }
    ShowSettings s = {(uint8_t)protocol, (uint8_t)mode, (uint16_t)universe, (uint16_t)address};
    const char *problem = settingsSave(s);
    if (problem)
    {
        request->send(400, "text/plain", problem);
        return;
    }
    logPrintf("%s: web: DMX settings saved: %s, %s, universe %u, start address %u\n", timeToString().c_str(),
              showProtocolName(s.protocol), showModeName(s.mode), s.universe, s.startAddress);
    requestRestart("DMX settings changed");
    request->send(200, "text/plain", "saved, restarting...");
}

static void saveNetworkSettings(AsyncWebServerRequest *request)
{
    NetSettings n = g_netSettings;
    String text;
    if (field(request, "hostname", text))
    {
        text.toLowerCase();
        if (text.length() > NET_NAME_MAX)
        {
            request->send(400, "text/plain", "hostname: at most 32 characters");
            return;
        }
        strlcpy(n.hostname, text.c_str(), sizeof n.hostname);
    }
    if (field(request, "dhcp", text))
        n.dhcp = text == "1" || text == "on" || text == "true";
    // Addresses: empty = none (0.0.0.0)
    struct
    {
        const char *name;
        uint32_t *value;
        const char *label;
    } addresses[] = {{"ip", &n.ip, "IP address"},
                     {"gateway", &n.gateway, "gateway"},
                     {"subnet", &n.subnet, "subnet mask"},
                     {"dns1", &n.dns1, "DNS 1"},
                     {"dns2", &n.dns2, "DNS 2"}};
    for (auto &a : addresses)
    {
        if (!field(request, a.name, text))
            continue;
        if (text.isEmpty())
            *a.value = 0;
        else if (!parseIp(text.c_str(), *a.value))
        {
            String message = String(a.label) + " must look like 192.168.1.50";
            request->send(400, "text/plain", message);
            return;
        }
    }
    if (field(request, "apSsid", text))
    {
        if (text.length() > NET_NAME_MAX)
        {
            request->send(400, "text/plain", "access point name: at most 32 characters");
            return;
        }
        strlcpy(n.apSsid, text.c_str(), sizeof n.apSsid);
    }
    if (field(request, "apPassword", text) && !text.isEmpty()) // empty: keep the current one
    {
        if (text.length() > NET_PASSWORD_MAX)
        {
            request->send(400, "text/plain", "access point password: 8-63 characters");
            return;
        }
        strlcpy(n.apPassword, text.c_str(), sizeof n.apPassword);
    }
    if (field(request, "wifiSsid", text))
    {
        if (text.length() > NET_NAME_MAX)
        {
            request->send(400, "text/plain", "Wi-Fi name: at most 32 characters");
            return;
        }
        if (text != n.wifiSsid)
            n.wifiPassword[0] = 0; // another network: its password, or none (open)
        strlcpy(n.wifiSsid, text.c_str(), sizeof n.wifiSsid);
    }
    if (field(request, "wifiPassword", text) && !text.isEmpty()) // empty: keep (or none, for a new network)
    {
        if (text.length() > NET_PASSWORD_MAX)
        {
            request->send(400, "text/plain", "Wi-Fi password: 8-63 characters");
            return;
        }
        strlcpy(n.wifiPassword, text.c_str(), sizeof n.wifiPassword);
    }
    const char *problem = netSettingsSave(n);
    if (problem)
    {
        request->send(400, "text/plain", problem);
        return;
    }
    char ip[16];
    formatIp(n.ip, ip);
    logPrintf("%s: web: network settings saved: hostname %s, %s%s\n", timeToString().c_str(),
              n.hostname[0] ? n.hostname : "(automatic)", n.dhcp ? "DHCP" : "static ", n.dhcp ? "" : ip);
    requestRestart("network settings changed");
    request->send(200, "text/plain", "saved, restarting...");
}

void webLogBegin()
{
    s_historyLock = xSemaphoreCreateMutex();
    logSetSink(logToWeb);
}

// --- firmware update ---------------------------------------------------------------------
// One upload at a time, on the web server's task. The image streams into the other app
// partition; the edition mark (firmware_edition.h) must match this lamp's, or it is refused.
static EditionScanner s_scanner;
static String s_updateError; // empty = fine so far
static bool s_updateWritten = false;

static void updateFailed(const String &why)
{
    if (s_updateError.isEmpty())
        s_updateError = why;
    if (Update.isRunning())
        Update.abort();
}

static void receiveFirmware(AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data,
                            size_t len, bool final)
{
    if (index == 0)
    {
        s_scanner = EditionScanner();
        s_updateError = "";
        s_updateWritten = false;
        if (Update.isRunning())
            Update.abort(); // a stalled earlier upload
        s_lastUpdateProgress = millis();
        controlFreezeLeds(true); // hold the frame: flash writes make the animation stutter
        logPrintf("%s: web: firmware update started (%s), LEDs paused\n", timeToString().c_str(), filename.c_str());
        // A lamp still on an older flash layout (the Atom Lite before 3.8.0: 1.25 MB app slots) can't take a
        // bigger firmware over the network: say what to do instead of failing halfway
        const esp_partition_t *slot = esp_ota_get_next_update_partition(nullptr);
        if (slot && request->contentLength() > slot->size + 1024) // + the form's own bytes
        {
            updateFailed(String("this firmware (") + request->contentLength() / 1024 + " KB) doesn't fit this lamp's " +
                         slot->size / 1024 + " KB app slot: install it once over USB from the web installer " +
                         "(costyn.github.io/esp-web-tools), which also enlarges the slot; the settings are kept");
            return;
        }
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH))
        {
            updateFailed(String("can't start the update: ") + Update.errorString());
            return;
        }
        if (request->hasParam("md5") && !Update.setMD5(request->getParam("md5")->value().c_str()))
        {
            updateFailed("that MD5 digest is not valid");
            return;
        }
    }
    if (!s_updateError.isEmpty())
        return; // refused: let the rest of the upload go by
    s_lastUpdateProgress = millis();
    s_scanner.feed(data, len);
    if (s_scanner.found() && strcmp(s_scanner.edition(), FIRMWARE_EDITION) != 0)
    {
        updateFailed(String("that is the firmware for ") + s_scanner.edition() + " lamps; this lamp needs " +
                     FIRMWARE_EDITION + " (uzumaru-" FIRMWARE_EDITION "-<version>.bin)");
        return;
    }
    if (len && Update.write(data, len) != len)
    {
        updateFailed(String("writing failed: ") + Update.errorString());
        return;
    }
    if (final)
    {
        if (Update.end(true))
            s_updateWritten = true;
        else
            updateFailed(String("not a valid firmware image for this lamp: ") + Update.errorString());
    }
}

static void firmwareDone(AsyncWebServerRequest *request)
{
    s_lastUpdateProgress = 0;
    if (!s_updateWritten)
    {
        const String why = s_updateError.isEmpty() ? String("no firmware file received") : s_updateError;
        controlFreezeLeds(false);
        logPrintf("%s: web: firmware update FAILED: %s\n", timeToString().c_str(), why.c_str());
        request->send(400, "text/plain", why);
        return;
    }
    s_updateWritten = false;
    const bool marked = s_scanner.found();
    logPrintf("%s: web: firmware update done%s\n", timeToString().c_str(),
              marked ? "" : " (an image without an edition mark, 3.4.0 or older: edition not checked)");
    requestRestart("firmware update");
    request->send(200, "text/plain", "updated, restarting...");
}

void webSetup()
{

    s_logSocket.onEvent(onLogSocket);
    s_server.addHandler(&s_logSocket);
    serveWebFiles();
    s_server.on("/api/status", HTTP_GET, sendStatus);
    s_server.on("/api/settings", HTTP_GET, sendSettings);
    webControlSetup(s_server); // /api/state, /api/patterns, /api/palettes
    s_server.on("/api/settings/dmx", HTTP_POST, saveDmxSettings);
    s_server.on("/api/settings/network", HTTP_POST, saveNetworkSettings);
    s_server.on("/api/settings/lamp", HTTP_POST, saveLampSettings);
    // Wi-Fi networks nearby, for the page's list. Scanning takes a few seconds: the page asks
    // again until the results are in.
    s_server.on("/api/wifi/scan", HTTP_GET, [](AsyncWebServerRequest *request)
                {
                    static NetScanResult found[20];
                    int count = networkScanResults(found, 20);
                    JsonDocument doc;
                    if (count < 0 || request->hasParam("again"))
                    {
                        if (count != -1)
                            networkScanStart();
                        doc["scanning"] = true;
                    }
                    else
                    {
                        JsonArray list = doc["networks"].to<JsonArray>();
                        for (int i = 0; i < count; i++)
                        {
                            JsonObject o = list.add<JsonObject>();
                            o["ssid"] = found[i].ssid;
                            o["rssi"] = found[i].rssi;
                            o["open"] = found[i].open;
                        }
                    }
                    sendJson(request, doc);
                });
    s_server.on("/api/restart", HTTP_POST, [](AsyncWebServerRequest *request)
                {
                    requestRestart("restart button");
                    request->send(200, "text/plain", "restarting...");
                });
    s_server.on("/api/factory-reset", HTTP_POST, [](AsyncWebServerRequest *request)
                {
                    settingsErase();
                    logPrintf("%s: web: factory reset: DMX and network settings erased\n", timeToString().c_str());
                    requestRestart("factory reset");
                    request->send(200, "text/plain", "settings erased, restarting...");
                });

    // Firmware update: the System tab uploads the image here (from the latest release, or a file)
    s_server.on("/api/firmware", HTTP_POST, firmwareDone, receiveFirmware);
    s_server.on("/update", HTTP_GET, [](AsyncWebServerRequest *request)
                { request->redirect("/#system"); }); // the old ElegantOTA page, for old links and bookmarks
    s_server.begin();
    logPrintf("%s: web: settings, log and firmware update at http://%s.local/\n",
              timeToString().c_str(), networkHostname());
}

void webTick()
{
    s_logSocket.cleanupClients();
    webControlTick();
    // An upload that stops halfway (the computer went away) never calls onEnd
    if (s_lastUpdateProgress && !s_restartAt && millis() - s_lastUpdateProgress > 15000)
    {
        s_lastUpdateProgress = 0;
        if (Update.isRunning())
            Update.abort();
        controlFreezeLeds(false);
        logPrintf("%s: web: firmware update stalled, LEDs running again\n", timeToString().c_str());
    }
    if (s_restartAt && (int32_t)(millis() - s_restartAt) >= 0)
    {
        logPrintf("%s: web: restarting now (%s): LEDs off first\n", timeToString().c_str(), s_restartWhy);
        controlStopLeds();
        delay(300); // let the log line reach the open log pages
        ESP.restart();
    }
}
#endif
