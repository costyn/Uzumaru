#ifdef UZUMARU_ARTNET
#include <ESPAsyncWebServer.h>
#include <ElegantOTA.h>

#include "show_web.h"
#include "globals.h"
#include "controls.h"
#include "show_settings.h"
#include "show_pixels.h"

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

static void requestRestart(const char *why)
{
    s_restartWhy = why;
    s_restartAt = millis() + 1500;
}

static const char LOG_PAGE[] PROGMEM = R"html(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Uzumaru Show log</title>
<style>
body{margin:0;background:#111;color:#ddd;font:13px ui-monospace,Menlo,monospace}
header{position:sticky;top:0;background:#222;padding:6px 10px;display:flex;gap:16px;align-items:center}
a{color:#8cf}#s{color:#fa6}pre{margin:0;padding:8px 10px;white-space:pre-wrap}
form{background:#1a1a1a;padding:6px 10px;display:flex;gap:14px;align-items:center;flex-wrap:wrap}
input{width:5em}#m{color:#aaa}
</style></head><body>
<header><b>Uzumaru Show</b><span id="s">connecting...</span>
<label><input type="checkbox" id="f" checked> follow</label>
<button onclick="l.textContent=''">clear</button>
<button onclick="confirm('Restart the lamp?')&&fetch('/restart',{method:'POST'})">restart</button>
<a href="/update">firmware update</a></header>
<form id="cfg" onsubmit="save(event)">
<label>DMX mode <select name="mode"><option value="0">Profile 1 (10 channels)</option>
<option value="1">Pixels (dimmer + 256 RGB)</option></select></label>
<label>universe <input name="universe" type="number" min="0" max="32767"></label>
<label>start address <input name="address" type="number" min="1" max="512"></label>
<button>save and restart</button><span id="m"></span></form>
<pre id="l"></pre>
<script>
const l=document.getElementById('l'),s=document.getElementById('s'),f=document.getElementById('f');
function go(){const w=new WebSocket('ws://'+location.host+'/debug');
w.onclose=()=>{s.textContent='disconnected, retrying...';setTimeout(go,2000)};
let live=false;
// Each live line gets this computer's clock, to line up with tools on the same computer
function stamp(){const d=new Date();return d.toTimeString().slice(0,8)+'.'+String(d.getMilliseconds()).padStart(3,'0')}
let t0=0;
w.onopen=()=>{s.textContent='live';live=false;t0=Date.now()};
w.onmessage=e=>{live=live||Date.now()-t0>1000;if(e.data==='--- live ---'){live=true;l.append('------------ live from here ------------\n');return}
l.append((live?stamp():'(earlier)   ')+'  '+e.data+'\n');if(l.childNodes.length>3000)l.firstChild.remove();
if(f.checked)window.scrollTo(0,document.body.scrollHeight)}}
go();
const c=document.getElementById('cfg'),m=document.getElementById('m');
fetch('/settings').then(r=>r.json()).then(j=>{c.mode.value=j.mode;c.universe.value=j.universe;
c.address.value=j.address;m.textContent='now: '+j.summary});
function save(e){e.preventDefault();
fetch('/settings',{method:'POST',body:new URLSearchParams(new FormData(c))})
.then(r=>r.text().then(t=>m.textContent=t))}
</script></body></html>)html";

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

void webLogBegin()
{
    s_historyLock = xSemaphoreCreateMutex();
    logSetSink(logToWeb);
}

void webSetup()
{

    s_logSocket.onEvent(onLogSocket);
    s_server.addHandler(&s_logSocket);
    s_server.on("/", HTTP_GET, [](AsyncWebServerRequest *request)
                { request->send(200, "text/html", LOG_PAGE); });
    s_server.on("/settings", HTTP_GET, [](AsyncWebServerRequest *request)
                {
                    const ShowSettings &s = g_showSettings;
                    char summary[96], json[192];
                    if (s.mode == SHOW_MODE_PIXELS)
                        snprintf(summary, sizeof summary, "pixels, dimmer at universe %u address %u, universes %u-%u",
                                 s.universe, s.startAddress, s.universe,
                                 s.universe + pixelUniverseCount(s.startAddress) - 1);
                    else
                        snprintf(summary, sizeof summary, "profile 1, universe %u, channels %u-%u", s.universe,
                                 s.startAddress, s.startAddress + 9);
                    snprintf(json, sizeof json, "{\"mode\":%u,\"universe\":%u,\"address\":%u,\"summary\":\"%s\"}",
                             s.mode, s.universe, s.startAddress, summary);
                    request->send(200, "application/json", json);
                });
    s_server.on("/settings", HTTP_POST, [](AsyncWebServerRequest *request)
                {
                    if (!request->hasParam("mode", true) || !request->hasParam("universe", true) ||
                        !request->hasParam("address", true))
                    {
                        request->send(400, "text/plain", "missing mode, universe or address");
                        return;
                    }
                    ShowSettings s;
                    s.mode = request->getParam("mode", true)->value().toInt();
                    long universe = request->getParam("universe", true)->value().toInt();
                    long address = request->getParam("address", true)->value().toInt();
                    s.universe = universe < 0 || universe > 32767 ? 65535 : universe; // out of range: refused below
                    s.startAddress = address < 0 || address > 512 ? 0 : address;
                    const char *problem = settingsSave(s);
                    if (problem)
                    {
                        request->send(400, "text/plain", problem);
                        return;
                    }
                    logPrintf("%s: web: settings saved: %s, universe %u, start address %u\n", timeToString().c_str(),
                              showModeName(s.mode), s.universe, s.startAddress);
                    requestRestart("settings changed");
                    request->send(200, "text/plain", "saved, restarting...");
                });
    s_server.on("/restart", HTTP_POST, [](AsyncWebServerRequest *request)
                {
                    requestRestart("restart button");
                    request->send(200, "text/plain", "restarting");
                });

    ElegantOTA.begin(&s_server); // no password: the owner's choice
    ElegantOTA.setAutoReboot(false); // webTick() restarts, after blanking the LEDs
    ElegantOTA.onStart([]()
                       {
                           s_lastUpdateProgress = millis();
                           controlFreezeLeds(true); // hold the frame: flash writes make the animation stutter
                           logPrintf("%s: web: firmware update started, LEDs paused\n", timeToString().c_str());
                       });
    ElegantOTA.onProgress([](size_t, size_t)
                          { s_lastUpdateProgress = millis(); });
    ElegantOTA.onEnd([](bool success)
                     {
                         logPrintf("%s: web: firmware update %s\n", timeToString().c_str(),
                                   success ? "done" : "FAILED");
                         if (success)
                             requestRestart("firmware update");
                         else
                             controlFreezeLeds(false);
                         s_lastUpdateProgress = 0;
                     });
    s_server.begin();
    logPrintf("%s: web: log at http://<lamp>/, firmware update at /update\n", timeToString().c_str());
}

void webTick()
{
    ElegantOTA.loop();
    s_logSocket.cleanupClients();
    // An upload that stops halfway (the computer went away) never calls onEnd
    if (s_lastUpdateProgress && !s_restartAt && millis() - s_lastUpdateProgress > 15000)
    {
        s_lastUpdateProgress = 0;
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
