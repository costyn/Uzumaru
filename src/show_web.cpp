#ifdef UZUMARU_ARTNET
#include <ESPAsyncWebServer.h>
#include <ElegantOTA.h>

#include "show_web.h"
#include "globals.h"
#include "controls.h"

static AsyncWebServer s_server(80);
static AsyncWebSocket s_logSocket("/debug");

// The last log lines, sent to a page when it connects, so the boot log is not lost.
static constexpr uint8_t HISTORY_LINES = 60;
static String s_history[HISTORY_LINES];
static uint8_t s_historyNext = 0;
static bool s_historyFull = false;
static SemaphoreHandle_t s_historyLock;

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
</style></head><body>
<header><b>Uzumaru Show</b><span id="s">connecting...</span>
<label><input type="checkbox" id="f" checked> follow</label>
<button onclick="l.textContent=''">clear</button>
<button onclick="confirm('Restart the lamp?')&&fetch('/restart',{method:'POST'})">restart</button>
<a href="/update">firmware update</a></header>
<pre id="l"></pre>
<script>
const l=document.getElementById('l'),s=document.getElementById('s'),f=document.getElementById('f');
function go(){const w=new WebSocket('ws://'+location.host+'/debug');
w.onopen=()=>s.textContent='live';
w.onclose=()=>{s.textContent='disconnected, retrying...';setTimeout(go,2000)};
w.onmessage=e=>{l.append(e.data+'\n');if(l.childNodes.length>3000)l.firstChild.remove();
if(f.checked)window.scrollTo(0,document.body.scrollHeight)}}
go();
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
