// Alarms, the ringing screen (also used by timers), and night mode.
#include "zp.h"
#include <time.h>

static bool isRinging = false, ringSnoozable = false;
static String ringText, ringSound;
static uint32_t ringStart = 0, ringGap = 0;
static time_t snoozeUntil = 0;
static String snoozeText, snoozeSound;
static long lastMinuteKey = -1;
static uint32_t wokenUntil = 0;

void alarmsToJson(JsonArray arr) {
  for (auto& a : settings.alarms) {
    JsonObject o = arr.add<JsonObject>();
    o["h"] = a.h; o["m"] = a.m; o["days"] = a.days; o["on"] = a.on; o["sound"] = a.sound; o["label"] = a.label;
  }
}
void alarmsFromJson(JsonArrayConst arr) {
  settings.alarms.clear();
  for (JsonObjectConst o : arr) {
    if (settings.alarms.size() >= 8) break;
    Alarm a;
    a.h = constrain(o["h"] | 7, 0, 23); a.m = constrain(o["m"] | 0, 0, 59);
    a.days = o["days"] | 0x7F; a.on = o["on"] | true;
    a.sound = o["sound"] | "rise"; a.label = o["label"] | "";
    settings.alarms.push_back(a);
  }
}
void nightToJson(JsonObject o) {
  o["on"] = settings.night.on; o["start"] = settings.night.start; o["end"] = settings.night.end;
  o["style"] = settings.night.style; o["bri"] = settings.night.bri;
}
void nightFromJson(JsonObjectConst o) {
  if (o.isNull()) return;
  settings.night.on = o["on"] | false;
  settings.night.start = constrain(o["start"] | 1320, 0, 1439);
  settings.night.end = constrain(o["end"] | 420, 0, 1439);
  settings.night.style = constrain(o["style"] | 0, 0, 2);
  settings.night.bri = constrain(o["bri"] | 6, 1, 80);
}

void ring(const String& text, const String& sound, bool snoozable) {
  isRinging = true; ringText = text; ringSound = sound; ringSnoozable = snoozable;
  ringStart = millis(); ringGap = 0;
  screenOn = true;
  nightWake();
  playRtttl(sound.length() ? sound : "alert");
}
bool ringing() { return isRinging; }

static void stopRing() { isRinging = false; stopSound(); }

bool ringButton(int ev) {
  if (!isRinging) return false;
  if (ev == 2 && ringSnoozable) {  // OK = snooze
    snoozeUntil = time(nullptr) + settings.snoozeMin * 60;
    snoozeText = ringText; snoozeSound = ringSound;
    stopRing();
    showMessage("SNOOZE " + String(settings.snoozeMin) + "M", 0xFFC400, 2500);
  } else {
    stopRing();
    snoozeUntil = 0;
  }
  return true;
}

void alarmTick() {
  // keep the melody going while it rings (with a short pause), give up after 10 minutes
  if (isRinging) {
    if (millis() - ringStart > 10 * 60000UL) { stopRing(); return; }
    if (!soundPlaying()) {
      if (!ringGap) ringGap = millis();
      else if (millis() - ringGap > 900) { ringGap = 0; playRtttl(ringSound.length() ? ringSound : "alert"); }
    }
  }
  if (!timeValid()) return;
  time_t now = time(nullptr);
  if (snoozeUntil && now >= snoozeUntil && !isRinging) { snoozeUntil = 0; ring(snoozeText, snoozeSound, true); }
  struct tm t; localtime_r(&now, &t);
  long key = (long)t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  if (key == lastMinuteKey) return;
  bool first = lastMinuteKey < 0;
  lastMinuteKey = key;
  if (first) return;  // don't ring for the minute the clock just started in
  int wd = (t.tm_wday + 6) % 7;  // Monday = 0
  for (auto& a : settings.alarms) {
    if (a.on && (a.days & (1 << wd)) && a.h == t.tm_hour && a.m == t.tm_min) {
      char buf[6]; snprintf(buf, sizeof(buf), "%02d:%02d", a.h, a.m);
      ring(a.label.length() ? a.label : String(buf), a.sound, true);
      break;
    }
  }
}

void drawRinging(Canvas& c) {
  bool on = (millis() / 350) % 2;
  uint32_t col = on ? 0xFFC400 : 0xFF6A00;
  Paint p; p.a = col;
  const int32_t* bell = findIcon("bell");
  if (c.h > c.w) {  // standing
    if (on) c.icon(bell, 0, 1);
    uint32_t w = 0;
    vText(c, nullptr, ringText, p, millis() - ringStart, w);
    c.rect(0, 0, 8, 10, 0);
    if (on) c.icon(bell, 0, 1);
    return;
  }
  if (on) c.icon(bell);
  int tw = textWidth(ringText);
  if (tw <= MW - 9) drawTextCenter(c, ringText, 1, p, 0, 9, MW);
  else { int cycle = (MW - 9) + tw + 4; drawText(c, ringText, MW - (int)((millis() - ringStart) / 55) % cycle, 1, p); c.rect(0, 0, 9, MH, 0); if (on) c.icon(bell); }
}

void nightWake() { wokenUntil = millis() + 30000; }

bool nightActive() {
  if (!settings.night.on || !timeValid() || isRinging) return false;
  if (wokenUntil && (int32_t)(millis() - wokenUntil) < 0) return false;
  time_t now = time(nullptr); struct tm t; localtime_r(&now, &t);
  int m = t.tm_hour * 60 + t.tm_min, a = settings.night.start, b = settings.night.end;
  return a <= b ? (m >= a && m < b) : (m >= a || m < b);  // the night usually crosses midnight
}
