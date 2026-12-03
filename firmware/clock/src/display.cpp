// The screen: app rotation, transitions, notifications, buttons and brightness.
#include "zp.h"
#include <FastLED.h>
#include <WiFi.h>

static CRGB leds[MW * MH];
uint32_t screenFrame[MW * MH];   // physical, as on the LEDs
uint32_t viewFrame[MW * MH];     // logical, as the apps drew it
int viewW = MW, viewH = MH;
String currentAppName;
bool screenOn = true;

std::vector<PushedApp*> pushed;
static std::vector<Notification*> queue;
static Notification* active = nullptr;
static uint32_t activeSince = 0, activeWant = 0;

// current app in the rotation: "a:<id>" or "p:<name>"
static String current;
static uint32_t shownAt = 0, wantMs = 0;
static Canvas prevFrame;
static bool lastRaw = false;
static uint32_t transitionAt = 0;
static const uint32_t TRANSITION_MS = 350;

static String message; static uint32_t messageColor, messageUntil = 0, messageAt = 0;
static int updatePct = -1;

static inline uint16_t XY(int x, int y) { return (y & 1) ? y * MW + (MW - 1 - x) : y * MW + x; }

void displayBegin() {
  FastLED.addLeds<WS2812B, PIN_MATRIX, GRB>(leds, MW * MH);
  FastLED.setCorrection(TypicalLEDStrip);
  FastLED.setBrightness(settings.brightness);
  FastLED.clear(true);
  pinMode(PIN_BTN_LEFT, INPUT_PULLUP);
  pinMode(PIN_BTN_RIGHT, INPUT_PULLUP);
  pinMode(PIN_BTN_MIDDLE, INPUT_PULLUP);
}

void showMessage(const String& text, uint32_t color, uint32_t ms) { message = text; messageColor = color; messageAt = millis(); messageUntil = millis() + ms; }
void setUpdateProgress(int pct) { updatePct = pct; }

// ---- rotation ----
struct Entry { String key; App* app; PushedApp* p; uint16_t dur; };
static std::vector<Entry> rotation() {
  std::vector<Entry> out;
  for (App* a : apps) if (a->enabled && !a->hidden) out.push_back({"a:" + a->id, a, nullptr, a->duration});
  for (PushedApp* p : pushed) {
    Entry e{"p:" + p->name, nullptr, p, p->duration};
    if (p->pos >= 0 && p->pos < (int)out.size()) out.insert(out.begin() + p->pos, e); else out.push_back(e);
  }
  return out;
}
static void startTransition(const String& key) {
  memcpy(prevFrame.px, viewFrame, sizeof(viewFrame));
  prevFrame.w = viewW; prevFrame.h = viewH; prevFrame.raw = lastRaw;
  transitionAt = settings.transition ? millis() : 0;
  current = key; shownAt = millis(); wantMs = 0;
}
void nextApp(int dir) {
  Lock l;
  auto r = rotation();
  if (r.empty()) return;
  int i = 0;
  for (size_t k = 0; k < r.size(); k++) if (r[k].key == current) i = k;
  i = (i + dir + r.size()) % r.size();
  startTransition(r[i].key);
}
bool switchTo(const String& name) {
  Lock l;
  for (auto& e : rotation()) {
    if (e.key == name || (e.app && (e.app->id == name || e.app->name == name)) || (e.p && e.p->name == name)) { startTransition(e.key); return true; }
  }
  return false;
}

// ---- notifications ----
void notify(Notification* n) {
  Lock l;
  if (queue.size() >= 8) { delete n; return; }
  queue.push_back(n);
}
void dismissNotification() {
  Lock l;
  if (active) { delete active; active = nullptr; }
}

// ---- buttons ----
struct Btn { int pin; bool down = false; uint32_t since = 0; bool longFired = false; uint32_t lastUp = 0; int clicks = 0; explicit Btn(int p) : pin(p) {} };
static Btn bL(PIN_BTN_LEFT), bR(PIN_BTN_RIGHT), bM(PIN_BTN_MIDDLE);
static void click(int which, int count) {
  if (which == 1 && count == 2) { showMessage(WiFi.localIP().toString(), 0x3EE0A1, 6000); return; }
  if (active) { if (which == 1) dismissNotification(); return; }
  if (!screenOn) { screenOn = true; return; }
  if (which == 0) nextApp(-1);
  if (which == 2) nextApp(1);
}
static void pollButton(Btn& b, int which) {
  bool d = digitalRead(b.pin) == LOW;
  uint32_t now = millis();
  if (d && !b.down) { b.down = true; b.since = now; b.longFired = false; }
  else if (!d && b.down) {
    b.down = false;
    if (now - b.since > 30 && !b.longFired) { b.clicks++; b.lastUp = now; }
  }
  if (d && !b.longFired && now - b.since > 1000) {
    b.longFired = true; b.clicks = 0;
    if (which == 1) { screenOn = !screenOn; if (screenOn) showMessage("ON", 0x3EE0A1, 800); }
  }
  // single vs double click (only the middle button waits for a second click)
  if (b.clicks && (which != 1 || b.clicks >= 2 || now - b.lastUp > 300)) { click(which, b.clicks); b.clicks = 0; }
}

// ---- brightness ----
static uint8_t currentBrightness() {
  if (!settings.autoBrightness) return settings.brightness;
  static float smooth = -1;
  ldrRaw = analogRead(PIN_LDR);
  float lvl = ldrRaw / 4095.0f;
  smooth = smooth < 0 ? lvl : smooth * 0.97f + lvl * 0.03f;
  // the slider sets the ceiling; dark rooms go down to a dim minimum
  float b = 4 + (settings.brightness - 4) * powf(smooth, 0.6f);
  return constrain((int)b, 2, 255);
}

// logical (x, y) -> physical position on the 32x8 matrix for the chosen rotation
static void toPhysical(int x, int y, int& px, int& py) {
  switch (settings.rotation) {
    case 1: px = y; py = MH - 1 - x; break;            // vertical, turned left
    case 2: px = MW - 1 - y; py = x; break;            // vertical, turned right
    case 3: px = MW - 1 - x; py = MH - 1 - y; break;   // upside down
    default: px = x; py = y;
  }
}
static void push(const Canvas& c) {
  lastRaw = c.raw;
  memcpy(viewFrame, c.px, sizeof(viewFrame));
  viewW = c.w; viewH = c.h;
  if (c.raw || (c.w == MW && settings.rotation == 0)) memcpy(screenFrame, c.px, sizeof(screenFrame));
  else {
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
      int px, py; toPhysical(x, y, px, py);
      if (px >= 0 && px < MW && py >= 0 && py < MH) screenFrame[py * MW + px] = c.px[y * c.w + x];
    }
  }
  for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
    uint32_t v = screenFrame[y * MW + x];
    leds[XY(x, y)] = CRGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
  }
  FastLED.setBrightness(screenOn ? currentBrightness() : 0);
  FastLED.show();
}

void displayLoop() {
  static uint32_t lastFrame = 0;
  pollButton(bL, 0); pollButton(bM, 1); pollButton(bR, 2);
  if (millis() - lastFrame < 20) return;
  lastFrame = millis();
  Canvas c; c.clear();

  if (updatePct >= 0) {
    Paint p; p.a = 0x3D9BFF;
    if (vertical()) {
      drawTextCenter(c, String(updatePct), 2, p);
      for (int i = 0; i < c.h - 10; i++) if (i < (c.h - 10) * updatePct / 100) c.hline(2, c.h - 1 - i, 4, 0x3D9BFF);
    } else {
      drawTextCenter(c, String(updatePct) + "%", 1, p);
      c.hline(0, 7, MW * updatePct / 100, 0x3D9BFF);
    }
    push(c); return;
  }
  if (messageUntil && (int32_t)(millis() - messageUntil) < 0) {
    Paint p; p.a = messageColor; uint32_t want = 0;
    int tw = textWidth(message);
    if (vertical()) vText(c, nullptr, message, p, millis() - messageAt, want);
    else if (tw <= MW) drawTextCenter(c, message, 1, p);
    else drawText(c, message, MW - (int)((millis() - messageAt) / 55) % (MW + tw + 4), 1, p);
    push(c); return;
  }

  Lock l;
  // notifications go over everything
  if (!active && !queue.empty()) {
    active = queue.front(); queue.erase(queue.begin());
    activeSince = millis(); activeWant = 0;
    if (active->wakeup && !screenOn) screenOn = true;
    if (active->rtttl.length() && settings.sound) playRtttl(active->rtttl);
  }
  if (active) {
    Paint p; p.a = active->color; p.mode = active->rainbow ? 2 : 0; p.shift = (millis() - activeSince) / 60;
    uint32_t shown = millis() - activeSince, want = 0;
    int x0 = active->hasIcon ? 9 : 0, tw = textWidth(active->text);
    if (vertical()) vText(c, active->hasIcon ? active->icon : nullptr, active->text, p, shown, want, active->progress);
    else if (tw <= MW - x0) drawTextCenter(c, active->text, 1, p, 0, x0, MW);
    else {
      int cycle = (MW - x0) + tw + 4;
      drawText(c, active->text, MW - (int)(shown / 55) % cycle, 1, p);
      want = cycle * 55 + 300;
      if (active->hasIcon) c.rect(0, 0, 9, MH, 0);
    }
    if (!vertical() && active->hasIcon) c.icon(active->icon);
    if (!vertical() && active->progress >= 0) { c.hline(x0, 7, MW - x0, 0x222222); c.hline(x0, 7, (MW - x0) * active->progress / 100, 0x2BD96B); }
    push(c);
    if (!active->hold && shown > max(active->durationMs, want)) { delete active; active = nullptr; }
    return;
  }

  // expire pushed apps whose sender stopped updating them
  for (size_t i = 0; i < pushed.size();) {
    if (pushed[i]->expires && (int32_t)(millis() - pushed[i]->expires) > 0) { delete pushed[i]; pushed.erase(pushed.begin() + i); }
    else i++;
  }

  auto r = rotation();
  if (r.empty()) {
    Paint p; p.a = 0x5B6377;
    if (vertical()) { drawTextCenter(c, "NO", 10, p); drawTextCenter(c, "APP", 17, p); }
    else drawTextCenter(c, "NO APPS", 1, p);
    push(c); return;
  }
  int idx = -1;
  for (size_t k = 0; k < r.size(); k++) if (r[k].key == current) idx = k;
  if (idx < 0) { idx = 0; current = r[0].key; shownAt = millis(); wantMs = 0; }
  Entry& e = r[idx];
  uint32_t dur = (e.dur ? e.dur : settings.appSeconds) * 1000UL;
  uint32_t shown = millis() - shownAt;
  if (settings.autoSwitch && r.size() > 1 && shown > max(dur, wantMs) && !transitionAt) {
    startTransition(r[(idx + 1) % r.size()].key);
    e = r[(idx + 1) % r.size()];
    shown = 0;
  }
  uint32_t want = 0;
  if (e.app) renderApp(e.app, c, shown, want); else renderPushed(e.p, c, shown, want);
  wantMs = want;
  currentAppName = e.app ? e.app->name : e.p->name;

  if (transitionAt) {
    uint32_t t = millis() - transitionAt;
    if (t >= TRANSITION_MS) transitionAt = 0;
    else {
      float f = t / (float)TRANSITION_MS;
      f = f * f * (3 - 2 * f);
      Canvas out; out.clear(); out.raw = c.raw;
      bool same = prevFrame.w == c.w && prevFrame.raw == c.raw;
      if (!same) { /* rotation changed or a raw frame: no transition */ }
      else if (settings.transition == 2) {
        for (int i = 0; i < MW * MH; i++) out.px[i] = mixColor(prevFrame.px[i], c.px[i], f);
      } else if (c.w >= c.h || c.raw) {
        int off = (int)(f * c.w);
        for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
          int sx = x + off;
          out.px[y * c.w + x] = sx < c.w ? prevFrame.px[y * c.w + sx] : c.px[y * c.w + sx - c.w];
        }
      } else {  // vertical: slide up
        int off = (int)(f * c.h);
        for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
          int sy = y + off;
          out.px[y * c.w + x] = sy < c.h ? prevFrame.px[sy * c.w + x] : c.px[(sy - c.h) * c.w + x];
        }
      }
      if (same) { push(out); return; }
    }
  }
  push(c);
}
