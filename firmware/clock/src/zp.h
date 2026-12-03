// ZeroPixel clock firmware — shared declarations.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

#ifndef ZP_VERSION
#define ZP_VERSION "dev"
#endif

// ---------- hardware (Ulanzi TC001) ----------
#define PIN_MATRIX 32
#define PIN_BUZZER 15
#define PIN_BTN_LEFT 26
#define PIN_BTN_RIGHT 14
#define PIN_BTN_MIDDLE 27
#define PIN_BATTERY 34
#define PIN_LDR 35
#define PIN_SDA 21
#define PIN_SCL 22
#define MW 32
#define MH 8

// ---------- canvas ----------
// Logical screen size: 32x8 horizontally, 8x32 when the clock stands on its side.
extern int LW, LH;
inline bool vertical() { return LW < LH; }
struct Canvas {
  uint32_t px[MW * MH];
  int w, h;
  bool raw = false;  // already in physical layout (a 32x8 frame sent by the NAS): not rotated
  Canvas() : w(LW), h(LH) {}
  void clear() { memset(px, 0, sizeof(px)); }
  void set(int x, int y, uint32_t c) { if (x >= 0 && x < w && y >= 0 && y < h) px[y * w + x] = c; }
  void rect(int x, int y, int w, int h, uint32_t c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) set(x + i, y + j, c); }
  void hline(int x, int y, int w, uint32_t c) { rect(x, y, w, 1, c); }
  void icon(const int32_t* p, int x = 0, int y = 0) {
    if (!p) return;
    for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) if (p[j * 8 + i] >= 0) set(x + i, y + j, p[j * 8 + i]);
  }
};

// color source for text: solid, gradient, rainbow
struct Paint {
  uint8_t mode = 0;  // 0 solid, 1 gradient, 2 rainbow
  uint32_t a = 0xFFFFFF, b = 0x3D9BFF;
  uint32_t shift = 0;
  uint32_t at(int x) const;
};

// text drawing (font: 0 = small 3x5, 1 = big 5x7 digits)
int textWidth(const String& s, int font = 0);
int drawText(Canvas& c, const String& s, int x, int y, const Paint& p, int font = 0);
void drawTextCenter(Canvas& c, const String& s, int y, const Paint& p, int font = 0, int x0 = 0, int x1 = -1);
// vertical layout: icon on top, text wrapped into short lines, scrolling up when it doesn't fit
void vText(Canvas& c, const int32_t* icon, const String& text, const Paint& p, uint32_t shownMs, uint32_t& wantMs, int progress = -1, uint32_t pc = 0x2BD96B, uint32_t pbg = 0x222222);

uint32_t parseColor(const char* s, uint32_t def = 0xFFFFFF);
uint32_t parseColor(JsonVariantConst v, uint32_t def = 0xFFFFFF);
String colorHex(uint32_t c);
uint32_t scaleColor(uint32_t c, float f);
uint32_t mixColor(uint32_t a, uint32_t b, float t);
uint32_t hsv(float h, float s = 1, float v = 1);

// ---------- icons ----------
const int32_t* findIcon(const String& name);  // builtin or custom, nullptr if unknown
extern std::vector<std::pair<String, std::vector<int32_t>>> customIcons;

// ---------- settings ----------
struct Alarm {
  uint8_t h = 7, m = 0;
  uint8_t days = 0x7F;   // bit 0 = Monday ... bit 6 = Sunday
  bool on = true;
  String sound = "rise";
  String label;
};
struct NightMode {
  bool on = false;
  uint16_t start = 22 * 60, end = 7 * 60;  // minutes after midnight
  uint8_t style = 0;                       // 0 dim clock, 1 red clock, 2 screen off
  uint8_t bri = 6;
};

struct Settings {
  String name = "ZeroPixel";
  String ssid, pass;
  String tz = "CET-1CEST,M3.5.0,M10.5.0/3";
  String tzName = "Europe/Copenhagen";
  uint8_t brightness = 60;
  bool autoBrightness = true;
  uint16_t appSeconds = 8;
  bool autoSwitch = true;   // cycle through apps when nobody has pressed a button for a while
  uint16_t idleSeconds = 30;
  uint8_t transition = 1;  // 0 none, 1 slide, 2 fade
  bool sound = true;
  String nasUrl;
  uint8_t rotation = 0;  // 0 horizontal, 1 vertical (turned left), 2 vertical (turned right), 3 upside down
  float tempOffset = 0;
  bool autoUpdate = true;
  std::vector<Alarm> alarms;
  uint8_t snoozeMin = 9;
  NightMode night;
  bool ble = false;       // iPhone notifications over Bluetooth
  bool bleCalls = true;   // show incoming calls
};
void applyRotation();
extern Settings settings;

// ---------- apps ----------
struct App {
  String id, type, name;
  bool enabled = true;
  bool inRotation = true; // shown when the clock cycles on its own
  String folder;          // folder id, "" = top level
  uint16_t duration = 0;  // 0 = default
  JsonDocument cfg;       // the app's own settings
  // runtime (written by the fetch task, read by the display)
  String text;            // fetched value / text to show
  String iconName;        // icon chosen at fetch time (weather)
  uint32_t color = 0;     // 0 = use cfg color
  bool hidden = false;    // nothing to show
  String error;
  uint32_t lastFetch = 0;
  bool fetchedOnce = false;
  // runtime state of the play-mode apps (scoreboard, sand timer)
  int sel = 0;
  bool running = false;
  uint32_t startMs = 0, elapsedMs = 0, finishedAt = 0;
  uint8_t phase = 0;   // pomodoro: 0 focus, 1 short break, 2 long break
  int count = 0;       // pomodoro sessions done / stopwatch laps
};
extern std::vector<App*> apps;

struct Folder { String id, name, icon; };
extern std::vector<Folder*> folders;

// apps pushed through the API (by the NAS or anything else)
struct PushedApp {
  String name;
  bool frame = false;
  uint32_t px[MW * MH];
  String text;
  int32_t icon[64];
  bool hasIcon = false;
  uint32_t color = 0xFFFFFF;
  bool rainbow = false;
  int progress = -1;
  uint32_t progressColor = 0x2BD96B, progressBg = 0x222222;
  uint16_t duration = 0;
  uint32_t expires = 0;  // millis, 0 = never
  int pos = -1;
};
extern std::vector<PushedApp*> pushed;

struct Notification {
  String text;
  int32_t icon[64];
  bool hasIcon = false;
  uint32_t color = 0xFFFFFF;
  bool rainbow = false;
  uint32_t durationMs = 6000;
  bool hold = false;
  bool wakeup = true;
  int progress = -1;
  String rtttl;
};

// ---------- shared state ----------
extern SemaphoreHandle_t dataLock;   // guards apps / pushed / notifications / settings
struct Lock { Lock() { xSemaphoreTakeRecursive(dataLock, portMAX_DELAY); } ~Lock() { xSemaphoreGiveRecursive(dataLock); } };

extern bool screenOn;
extern float sensorTemp, sensorHum;
extern bool hasSensor;
extern int batteryPercent, batteryRaw, ldrRaw;
extern uint32_t screenFrame[MW * MH];   // last frame shown (for /api/screen)
extern String currentAppName;

// config.cpp
void loadConfig();
void saveConfigSoon();
void saveConfigTick();
void appToJson(App* a, JsonObject o, bool withRuntime);
App* appFromJson(JsonObjectConst o);
String newId();
const char* defaultAppConfig(const String& type);

// apps.cpp
extern String playingAppId;           // app in play mode ("" = none)
bool isPlayApp(App* a);              // scoreboard, timers: OK plays them
bool playRepeats(App* a);            // left/right repeat while held (setting a timer)
void playInput(App* a, int ev);       // 0 left, 1 right, 2 ok
void resetScores(App* a);
void renderApp(App* a, Canvas& c, uint32_t shownMs, uint32_t& wantMs);
void renderPushed(PushedApp* p, Canvas& c, uint32_t shownMs, uint32_t& wantMs);
void fetchTask(void*);
uint32_t fetchIntervalMs(App* a);
bool timeValid();

// display.cpp
void displayBegin();
void displayLoop();
void notify(Notification* n);
void dismissNotification();
void nextApp(int dir);
void buttonEvent(int ev);  // 0 left, 1 right, 2 ok, 3 ok held, 4 ok double
bool switchTo(const String& name);
void showMessage(const String& text, uint32_t color, uint32_t ms = 4000);
void setUpdateProgress(int pct);

// alarm.cpp: alarms, timers ringing, night mode
void alarmTick();
bool ringing();
bool ringButton(int ev);                 // true when the press was for the ringing alarm
void ring(const String& text, const String& sound, bool snoozable);
void drawRinging(Canvas& c);
bool nightActive();                      // inside the night hours and not woken by a button
void nightWake();
void alarmsToJson(JsonArray a);
void alarmsFromJson(JsonArrayConst a);
void nightToJson(JsonObject o);
void nightFromJson(JsonObjectConst o);

// ble.cpp: iPhone notifications
void bleBegin();
String bleStatus();

// pixel art storage (config.cpp)
bool fsReady();
size_t fsFree();

// sound.cpp
bool soundPlaying();
void stopSound();
void soundBegin();
void soundLoop();
void playRtttl(const String& s);
String namedSound(const String& name);

// ota.cpp
extern String updateAvailable, updateStatus;
int compareVersions(const String& a, const String& b);
void updateTask(void*);
void requestUpdateCheck();
void requestUpdateInstall();
bool updateInstalling();

// main.cpp
extern String resetReason;
extern int crashCount;

// web.cpp
void webBegin();
void webLoop();
bool updating();
