// Uzumaru - a Fibonacci spiral LED lamp
// Costyn van Dongen 2024-2025
// https://github.com/costyn
//
// Runs on an M5Stack Atom S3 Lite (or the older Atom Lite) driving a Splendida
// 256 PCB (by Uri Shaked / Wokwi) and a DuPPa I2C RGB rotary encoder. Board
// pins are in boards/*.h. Many of the patterns, the lookup
// tables and the palette playlist come from ldirko's Splendida firmware:
// Yaroslaw Turbin 2021, https://github.com/ldirko/New-Colorful-Splendida-256-firmware-
// See CREDITS.md.
//
// Controls (rotary encoder):
//   click        cycle knob mode: brightness (red) -> speed (cyan) -> playlist (yellow)
//   turn         adjust brightness / speed, or next/previous pattern
//   double click in playlist mode: toggle automatic pattern changes

// TODO
// - Use array of time values to vary the duration of the patterns
// - Randomize the patterns.

#include <TaskScheduler.h> // full implementation, included in this file only

#include "globals.h"
#include "palettes.h"
#include "controls.h"
#include "color_override.h"
#include "orientation.h"
#if CONFIG_IDF_TARGET_ESP32S3 // FastLED's own S3 driver glitches; see led_output_rmt_dma.h
#include "led_output_rmt_dma.h"
static RmtDmaController s_ledOutput(DATA_PIN);
#define UZUMARU_OWN_LED_OUTPUT
#elif defined(UZUMARU_LED_RMT) // the Atom Lite on Wi-Fi; see led_output_rmt.h
#include "led_output_rmt.h"
static RmtController s_ledOutput(DATA_PIN);
#define UZUMARU_OWN_LED_OUTPUT
#endif
#if HAS_ENCODER
#include "encoder.h"
#endif
#ifdef UZUMARU_WIFI
#include "improv.h"
#endif
#ifdef UZUMARU_NETWORK
#include "show_network.h"
#include "show_dmx.h"
#include "show_web.h"
#include "web_control.h"
#include "show_settings.h"
#endif
#include "audio.h"
#include "version.h"

void changeToBrightness();
void runPattern();
void autoNextPattern();
#ifdef UZUMARU_FRAME_STATS
static void logFrameStats(uint32_t frameUs, uint32_t renderUs);
#endif
void changePalette();
void blendPalette();
void bufferCrossfade();
void bufferBlendDone();
void printPatternAndPalette();
void initializeSerial();
void initializeLEDs();
const char *resetReasonName();

uint8_t g_targetBrightness = DEFAULT_BRIGHTNESS;
uint8_t g_currentBrightness = 0;
float g_animationSpeed = DEFAULT_ANIMATION_SPEED;
double g_timeAccumulator = 0.0;
uint8_t gBuffer1PatternNumber = 0;
uint8_t gBuffer2PatternNumber = 1;
byte g_buffer1InitNeeded = 1; // Don't set explicity
byte g_buffer2InitNeeded = 1;
CRGB leds[NUM_LEDS];
CRGB buffer1[NUM_LEDS + 1];
CRGB buffer2[NUM_LEDS + 1];
uint16_t g_lastSafeIndex = NUM_LEDS;
CRGBPalette16 gTargetPalette;
RenderBuffer _renderBuffer = BUFFER1;

uint8_t _bufferBlendAmount = 0; // blending between buffers
ColorOverride g_colorOverride = {CRGB::Black, 0, 0};
static uint16_t s_crossfadeMs = CROSSFADE_TIME;
static volatile bool s_ledsFrozen = false; // controlFreezeLeds()
static bool s_pixelMode = false;  // controlPixelFrame() took over the LEDs
static bool s_pixelFrameNew = false;
// A buffer holding a still frame: the frame on the LEDs when a crossfade was interrupted by a new
// pick (startTransitionTo). The render loop doesn't render a pattern into it.
static bool s_buffer1Still = false, s_buffer2Still = false;
// The running crossfade: how far (0-1), how long it takes, and whether it is a quick one
static float s_fadeProgress = 0;
static uint32_t s_fadeLastMs = 0;
static uint16_t s_fadeMs = CROSSFADE_TIME;
static bool s_quickFade = false;

Scheduler _runner;
// This task smoothly changes the brightness to the target brightness
Task _taskChangeToBrightness(10 * TASK_MILLISECOND, TASK_FOREVER, &changeToBrightness);
// Calls the pattern rendering functions
Task _taskRunPattern(1 * TASK_MILLISECOND, TASK_FOREVER, &runPattern);
// Blends the two animation buffers to crossfade between patterns
// by elapsed time (a pass of the task loop takes a frame, ~8 ms, so counting steps can't fade fast)
Task _taskBufferCrossfade(5 * TASK_MILLISECOND, TASK_FOREVER, &bufferCrossfade);
// Changes the palette every SECONDS_PER_PALETTE seconds
Task _taskChangePalette(SECONDS_PER_PALETTE *TASK_SECOND, TASK_FOREVER, &changePalette);
// Smoothly blends during palette changes
Task _taskBlendPalette(BLEND_INTERVAL_MS *TASK_MILLISECOND, TASK_FOREVER, &blendPalette);
// Initiates patttern change every SECONDS_PER_PATTERN seconds
Task _taskChangePattern(SECONDS_PER_PATTERN *TASK_SECOND, TASK_FOREVER, &autoNextPattern);
#if HAS_ENCODER
// Reads the rotary encoder
Task _taskReadEncoder(10 * TASK_MILLISECOND, TASK_FOREVER, &readEncoder);
// Animates the encoder LED, when the encoder is idle (not being turned)
Task _taskEncoderAnimation(25 * TASK_MILLISECOND, TASK_FOREVER, &updateEncoderIdleAnimation);
#endif
#ifdef UZUMARU_NETWORK
// Reads sACN or Art-Net packets (a desk sends ~44 per second per universe)
Task _taskDmx(2 * TASK_MILLISECOND, TASK_FOREVER, &dmxPoll);
// Link modes and logging until there is an address, mDNS, the setup access point
Task _taskNetworkStatus(TASK_SECOND, TASK_FOREVER, &networkTick);
// Firmware updates (restart when done) and closing old log pages
Task _taskWeb(TASK_SECOND, TASK_FOREVER, &webTick);
// Changes from the control page, received on the web server's task
Task _taskWebControl(20 * TASK_MILLISECOND, TASK_FOREVER, &webControlApply);
#endif
#ifdef UZUMARU_WIFI
// Wi-Fi setup from the web installer over USB (Improv)
Task _taskImprov(20 * TASK_MILLISECOND, TASK_FOREVER, &improvPoll);
#endif

void setup()
{
  // Blank the LEDs first: noise on the data line at power-up can latch
  // random colours into all 256 LEDs, drawing amps before we take control.
  initializeLEDs();
  FastLED.show();
  initializeSerial();
#ifdef UZUMARU_NETWORK
  webLogBegin();
#endif
  delay(500); // power-up delay; let the encoder start up and other stuff settle
  logPrintf("%s: setup(): Uzumaru %s, %s, LEDs on GPIO %d, reset reason: %s\n", timeToString().c_str(),
            g_firmwareVersion, BOARD_NAME, DATA_PIN, resetReasonName());
#ifdef UZUMARU_OWN_LED_OUTPUT
  logPrintf("%s: setup(): LED output: %s\n", timeToString().c_str(), s_ledOutput.status());
#endif
#if HAS_ENCODER
  encoderSetup();
  logPrintf("%s: setup(): encoder ready\n", timeToString().c_str());
#endif
#ifdef UZUMARU_NETWORK
  settingsLoad(); // DMX and network settings from the web page
  networkSetup(); // DHCP completes in the background; the lamp runs meanwhile
  dmxSetup();
  webSetup();
#endif

  _runner.init();
  _runner.addTask(_taskChangeToBrightness);
  _runner.addTask(_taskRunPattern);
  _runner.addTask(_taskChangePalette);
  _runner.addTask(_taskChangePattern);
  _runner.addTask(_taskBlendPalette);
#if HAS_ENCODER
  _runner.addTask(_taskReadEncoder);
  _runner.addTask(_taskEncoderAnimation);
#endif
#ifdef UZUMARU_NETWORK
  _runner.addTask(_taskDmx);
  _runner.addTask(_taskNetworkStatus);
  _runner.addTask(_taskWeb);
  _runner.addTask(_taskWebControl);
#endif
#ifdef UZUMARU_WIFI
  _runner.addTask(_taskImprov);
#endif

  _runner.addTask(_taskBufferCrossfade);
  _taskBufferCrossfade.setOnDisable(&bufferBlendDone);
  _taskBufferCrossfade.setOnEnable([]() -> bool
                                   {
                                     s_fadeProgress = 0; // also on restart() (startTransitionTo)
                                     s_fadeLastMs = millis();
                                     return true; });

  _taskChangeToBrightness.enable();
  _taskRunPattern.enable();
  _taskChangePalette.enable();
  _taskChangePattern.enableDelayed(SECONDS_PER_PATTERN * TASK_SECOND); // Don't do this immediately
  _taskBlendPalette.enable();
#if HAS_ENCODER
  _taskReadEncoder.enable();
  _taskEncoderAnimation.enable();
#endif
#ifdef UZUMARU_NETWORK
  _taskDmx.enable();
  _taskNetworkStatus.enable();
  _taskWeb.enable();
  _taskWebControl.enable();
#endif
#ifdef UZUMARU_WIFI
  _taskImprov.enable();
#endif

  // Seed both random generators from the ESP32's hardware RNG
  // (analogRead(32) only worked on the classic ESP32; the S3 has no ADC on GPIO 32)
  randomSeed(esp_random());
  random16_set_seed(random());
  // Pick a random palette on start
  changePalette();
  logPrintf("%s: setup(): done, running\n", timeToString().c_str());
}

// Why the chip last started: a BROWNOUT means the supply sagged (too much LED
// current for the power source), PANIC a crash.
const char *resetReasonName()
{
  switch (esp_reset_reason())
  {
  case ESP_RST_POWERON: return "POWERON";
  case ESP_RST_SW: return "SOFTWARE";
  case ESP_RST_PANIC: return "PANIC (crash)";
  case ESP_RST_INT_WDT:
  case ESP_RST_TASK_WDT:
  case ESP_RST_WDT: return "WATCHDOG";
  case ESP_RST_BROWNOUT: return "BROWNOUT (supply voltage dropped)";
  case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
  case ESP_RST_EXT: return "EXTERNAL";
  default: return "OTHER";
  }
}

void loop()
{
  _runner.execute();
}

void runPattern()
{
  if (s_ledsFrozen)
    return; // the LEDs hold the last frame
  if (s_pixelMode)
  {
    // DMX pixel data: show each new frame once; between frames the LEDs hold it
    if (s_pixelFrameNew)
    {
      s_pixelFrameNew = false;
      FastLED.show();
    }
    return;
  }
  // Frames start every 1/FRAMES_PER_SECOND (this task polls every millisecond)
  static uint32_t s_nextFrameUs = 0;
  uint32_t frameStartUs = micros();
  if ((int32_t)(frameStartUs - s_nextFrameUs) < 0)
    return;
  s_nextFrameUs += 1000000 / FRAMES_PER_SECOND;
  if ((int32_t)(frameStartUs - s_nextFrameUs) >= 0) // a slow frame: carry on from now, don't rush to catch up
    s_nextFrameUs = frameStartUs + 1000000 / FRAMES_PER_SECOND;
  // Update global time accumulator
  // Use g_animationSpeed to control the speed of the patterns
  static unsigned long lastUpdate = 0;
  unsigned long currentMillis = millis();

  if (currentMillis - lastUpdate > 0)
  {
    g_timeAccumulator += (double)(currentMillis - lastUpdate) * g_animationSpeed;
    lastUpdate = currentMillis;
  }
  audioUpdate();
  orientationUpdate(); // a new turn of the picture: turn the patterns' coordinates
  // Both buffers only during a crossfade; otherwise the visible one alone, copied as it is. The buffers
  // take turns being the visible one, so a pattern stays in its buffer (and its state) from start to end.
  bool fading = _taskBufferCrossfade.isEnabled();
  if (!s_buffer1Still && (fading || _renderBuffer == BUFFER1))
    gPatterns[gBuffer1PatternNumber].render(buffer1);
  if (!s_buffer2Still && (fading || _renderBuffer == BUFFER2))
    gPatterns[gBuffer2PatternNumber].render(buffer2);

  if (fading)
    blend(buffer1, buffer2, leds, NUM_LEDS, _bufferBlendAmount);
  else
    memcpy(leds, _renderBuffer == BUFFER1 ? buffer1 : buffer2, sizeof(CRGB) * NUM_LEDS);
  applyColorOverride(leds, NUM_LEDS, g_colorOverride);
#ifdef UZUMARU_FRAME_STATS
  uint32_t renderUs = micros() - frameStartUs;
#endif

  FastLED.show();
#ifdef UZUMARU_FRAME_STATS
  logFrameStats(micros() - frameStartUs, renderUs);
#endif
}

#ifdef UZUMARU_FRAME_STATS
// -D UZUMARU_FRAME_STATS: frames per second, the slowest frame (render + show) and the time spent
// rendering (patterns, blend, colour override), every 10 s
static void logFrameStats(uint32_t frameUs, uint32_t renderUs)
{
  static uint32_t frames = 0, maxUs = 0, sumUs = 0, renderSumUs = 0, startMs = millis();
  frames++;
  sumUs += frameUs;
  renderSumUs += renderUs;
  if (frameUs > maxUs)
    maxUs = frameUs;
  uint32_t elapsed = millis() - startMs;
  if (elapsed < 10000)
    return;
  logPrintf("frames: %.1f/s, render+show avg %.1f ms, max %.1f ms, render alone avg %.2f ms (%s / %s)\n",
            frames * 1000.0f / elapsed, sumUs / 1000.0f / frames, maxUs / 1000.0f, renderSumUs / 1000.0f / frames,
            gPatterns[gBuffer1PatternNumber].name, gPatterns[gBuffer2PatternNumber].name);
  frames = maxUs = sumUs = renderSumUs = 0;
  startMs = millis();
}
#endif

void autoNextPattern()
{
  controlStepPattern(1);
}

static uint8_t activePatternNumber()
{
  return _renderBuffer == BUFFER1 ? gBuffer1PatternNumber : gBuffer2PatternNumber;
}

static uint8_t incomingPatternNumber()
{
  return _renderBuffer == BUFFER1 ? gBuffer2PatternNumber : gBuffer1PatternNumber;
}

// Put `next` in the hidden buffer and crossfade to it, or cut when the crossfade time is 0.
// A pick during a crossfade (someone browsing with the knob, the page or a desk) doesn't wait for it
// and doesn't swap the half-shown pattern (a visible jump): the outgoing buffer takes the frame as it
// is shown now and holds it still, and `next` fades in over it from the start, quickly.
static void startTransitionTo(uint8_t next)
{
  bool interrupting = _taskBufferCrossfade.isEnabled() && s_crossfadeMs > 0;
  CRGB *outgoing = _renderBuffer == BUFFER1 ? buffer1 : buffer2;
  if (interrupting)
  {
    blend(buffer1, buffer2, outgoing, NUM_LEDS, _bufferBlendAmount);
    (_renderBuffer == BUFFER1 ? s_buffer1Still : s_buffer2Still) = true;
  }
  // The incoming buffer gets a new pattern, which may need to reset its state
  if (_renderBuffer == BUFFER1)
  {
    gBuffer2PatternNumber = next;
    g_buffer2InitNeeded = 1;
    s_buffer2Still = false;
  }
  else
  {
    gBuffer1PatternNumber = next;
    g_buffer1InitNeeded = 1;
    s_buffer1Still = false;
  }
  if (s_crossfadeMs == 0)
  {
    // Jump to the end of the fade; bufferBlendDone() swaps the buffers.
    _bufferBlendAmount = _renderBuffer == BUFFER1 ? CROSSFADE_STEPS : 0;
    if (_taskBufferCrossfade.isEnabled())
      _taskBufferCrossfade.disable(); // calls bufferBlendDone()
    else
      bufferBlendDone();
    return;
  }
  if (interrupting)
  {
    _bufferBlendAmount = _renderBuffer == BUFFER1 ? 0 : CROSSFADE_STEPS; // from the still frame
    s_fadeMs = min(s_crossfadeMs, (uint16_t)QUICK_CROSSFADE_MS);
    s_quickFade = true;
    _taskBufferCrossfade.restart(); // from the start, without ending the fade (no bufferBlendDone())
    return;
  }
  if (!_taskBufferCrossfade.isEnabled())
  {
    s_fadeMs = s_crossfadeMs;
    s_quickFade = false;
    _taskBufferCrossfade.enable();
  }
}

// Crossfade to the next (direction 1) or previous (direction -1) pattern.
void controlStepPattern(int8_t direction)
{
  constexpr const char *SGN = "controlStepPattern()";

  bool fading = _taskBufferCrossfade.isEnabled();
  uint8_t activePattern = activePatternNumber();
  uint8_t incomingPattern = incomingPatternNumber();

  // While a crossfade is running, step on from the pattern that is fading in,
  // so quick knob turns walk through the playlist instead of repeating one step.
  uint8_t next = fading ? incomingPattern : activePattern;
  do
  {
    next = (next + gPatternCount + direction) % gPatternCount;
  } while (next == activePattern && !fading); // never render one pattern into both buffers (mid-fade
                                              // the outgoing one holds a still frame)

  // say straight away where we're going, not only once the crossfade is done
  logPrintf("%s: %s: %s -> %u/%u %s (crossfading)\n", timeToString().c_str(), SGN,
            direction > 0 ? "next" : "previous", (unsigned)next + 1, (unsigned)gPatternCount, gPatterns[next].name);
  startTransitionTo(next);
}

void controlSelectPattern(uint8_t index)
{
  if (index >= gPatternCount)
    return;
  if (_taskBufferCrossfade.isEnabled() ? index == incomingPatternNumber() : index == activePatternNumber())
    return; // already showing or fading in
  logPrintf("%s: controlSelectPattern(): -> %u/%u %s\n", timeToString().c_str(),
            (unsigned)index + 1, (unsigned)gPatternCount, gPatterns[index].name);
  startTransitionTo(index);
}

void controlSetAutoplay(bool on, bool nextNow)
{
  if (!on)
  {
    _taskChangePattern.disable();
    return;
  }
  if (nextNow)
    _taskChangePattern.enableIfNot();
  else if (!_taskChangePattern.isEnabled())
    _taskChangePattern.enableDelayed(SECONDS_PER_PATTERN * TASK_SECOND);
}

bool controlAutoplay()
{
  return _taskChangePattern.isEnabled();
}

void controlSetBrightness(uint8_t level, bool immediate)
{
  g_targetBrightness = level;
  if (immediate)
  {
    g_currentBrightness = level;
    FastLED.setBrightness(level);
  }
  else
  {
    _taskChangeToBrightness.enableIfNot();
  }
}

void controlSetSpeed(float speed)
{
  g_animationSpeed = constrain(speed, MIN_ANIMATION_SPEED, MAX_ANIMATION_SPEED);
}

void controlSelectPalette(int16_t index)
{
  if (index < 0)
  {
    _taskChangePalette.enableIfNot();
    return;
  }
  if (index >= gGradientPaletteCount)
    return;
  _taskChangePalette.disable();
  if (gCurrentPaletteNumber == index)
    return;
  gCurrentPaletteNumber = index;
  gTargetPalette = gGradientPalettes[index]; // _taskBlendPalette blends towards it
  printPatternAndPalette();
}

void controlSetCrossfadeMs(uint16_t ms)
{
  if (ms == s_crossfadeMs)
    return;
  s_crossfadeMs = ms;
  if (ms > 0 && !s_quickFade)
    s_fadeMs = ms; // a running fade carries on at the new pace
}

void controlFreezeLeds(bool frozen)
{
  s_ledsFrozen = frozen;
}

void controlPixelFrame(const CRGB *frame)
{
  memcpy(leds, frame, NUM_LEDS * sizeof(CRGB));
  if (!s_pixelMode)
  {
    // The playlist stops for good: no more pattern or palette changes in the background
    _taskChangePattern.disable();
    _taskChangePalette.disable();
    s_pixelMode = true;
  }
  s_pixelFrameNew = true;
}

void controlStopLeds()
{
  _taskRunPattern.disable();
  FastLED.clear(true);
}

void controlSetColorOverride(const ColorOverride &o)
{
  g_colorOverride = o;
}

ControlState controlState()
{
  ControlState s;
  s.brightness = g_targetBrightness;
  s.speed = g_animationSpeed;
  s.pattern = _taskBufferCrossfade.isEnabled() ? incomingPatternNumber() : activePatternNumber();
  s.autoplay = _taskChangePattern.isEnabled();
  s.nextPatternMs = s.autoplay ? _runner.timeUntilNextIteration(_taskChangePattern) : -1;
  s.palette = gCurrentPaletteNumber;
  s.paletteAuto = _taskChangePalette.isEnabled();
  s.crossfadeMs = s_crossfadeMs;
  s.colour = g_colorOverride;
  return s;
}

void bufferCrossfade()
{
  uint32_t now = millis();
  s_fadeProgress += (float)(now - s_fadeLastMs) / max((uint16_t)1, s_fadeMs);
  s_fadeLastMs = now;
  bool done = s_fadeProgress >= 1;
  uint8_t amount = done ? CROSSFADE_STEPS : (uint8_t)(s_fadeProgress * CROSSFADE_STEPS);
  _bufferBlendAmount = _renderBuffer == BUFFER1 ? amount : CROSSFADE_STEPS - amount;
  if (done)
    _taskBufferCrossfade.disable(); // calls bufferBlendDone()
}

void bufferBlendDone()
{
  constexpr const char *SGN = "bufferBlendDone()";
  // Swap the main render buffer
  _renderBuffer = _renderBuffer == BUFFER1 ? BUFFER2 : BUFFER1;
  s_quickFade = false;

  logPrintf("%s: %s: crossfade done, rendering to buffer %s\n", timeToString().c_str(), SGN, _renderBuffer == BUFFER1 ? "1" : "2");
  printPatternAndPalette();
}

void printPatternAndPalette()
{
  constexpr const char *SGN = "printPatternAndPalette()";
  uint8_t pattern = _renderBuffer == BUFFER1 ? gBuffer1PatternNumber : gBuffer2PatternNumber;
  logPrintf("%s: %s: Pattern: %s \tPalette: %s\n", timeToString().c_str(), SGN, gPatterns[pattern].name, paletteNames[gCurrentPaletteNumber]);
}

void initializeSerial()
{
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  // USB serial: give a computer up to 2 s to connect, so the boot messages
  // aren't lost. Without one (lamp on a charger) this just times out.
  uint32_t start = millis();
  while (!Serial && millis() - start < 2000)
    delay(10);
#endif
}

void initializeLEDs()
{
#ifdef UZUMARU_OWN_LED_OUTPUT
  FastLED.addLeds(&s_ledOutput, leds, NUM_LEDS); // GRB order is set in the controller
#else
  FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS);
#endif
  FastLED.setMaxPowerInVoltsAndMilliamps(5, MAX_POWER_MILLIAMPS);
  FastLED.setCorrection(TypicalLEDStrip);
  // No temporal dithering: at low brightness it flickers at dark/light edges of slow patterns
  // (Parastichy), even at the steady ~130 frames/s. Slow fades step a little instead; the
  // owner preferred that at the lamp (December 2026).
  FastLED.setDither(DISABLE_DITHER);
  FastLED.clear();
}

// Change Palette Periodically
void changePalette()
{
  gCurrentPaletteNumber = random8(gGradientPaletteCount);
  gTargetPalette = gGradientPalettes[gCurrentPaletteNumber];
  printPatternAndPalette();
}

// Blend Current Palette to Target Palette
void blendPalette()
{
  nblendPaletteTowardPalette(gCurrentPalette, gTargetPalette, BLEND_SPEED);
}

boolean changeToTarget(uint8_t target, uint8_t &current)
{
  if (target < current)
  {
    current--;
  }
  else if (target > current)
  {
    current++;
  }
  return target == current;
}

void changeToBrightness()
{
  constexpr const char *SGN = "ChangeToBrightness()";
  if (changeToTarget(g_targetBrightness, g_currentBrightness))
  {
    _taskChangeToBrightness.disable();
    logPrintf("%s: %s: Brightness adjusted to %u\n", timeToString().c_str(), SGN, g_currentBrightness);
  }
  FastLED.setBrightness(g_currentBrightness);
}

std::string timeToString()
{
  char myString[20];
  unsigned long nowMillis = millis();
  unsigned int seconds = nowMillis / 1000;
  unsigned int remainder = nowMillis % 1000;
  int days = seconds / 86400;
  seconds %= 86400;
  byte hours = seconds / 3600;
  seconds %= 3600;
  byte minutes = seconds / 60;
  seconds %= 60;
  snprintf(myString, 20, "%02d:%02d:%02d:%02d.%03d", days, hours, minutes, seconds, remainder);
  return std::string(myString);
}

float fmap(float x, float a, float b, float c, float d)
{
  float f = x / (b - a) * (d - c) + c;
  return f;
}
