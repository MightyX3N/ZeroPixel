// Built-in apps: how each one draws, and the background task that fetches their data.
#include "zp.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <time.h>
#include <LittleFS.h>

static const char* DAYS[] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};
static const char* MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
static String pad2(int n) { return n < 10 ? "0" + String(n) : String(n); }

bool timeValid() { return time(nullptr) > 1700000000; }

static Paint paintFrom(JsonObjectConst cfg, uint32_t shift = 0) {
  Paint p;
  String m = cfg["colorMode"] | "solid";
  p.mode = m == "rainbow" ? 2 : m == "gradient" ? 1 : 0;
  p.a = parseColor(cfg["color"], 0xFFFFFF);
  p.b = parseColor(cfg["color2"], 0x3D9BFF);
  p.shift = shift;
  return p;
}

// Icon + text. Static and centred when it fits, scrolling from the right when it doesn't.
static void iconText(Canvas& c, const int32_t* icon, const String& text, const Paint& p, uint32_t shownMs, uint32_t& wantMs,
                     int progress = -1, uint32_t pc = 0x2BD96B, uint32_t pbg = 0x222222) {
  if (vertical()) return vText(c, icon, text, p, shownMs, wantMs, progress, pc, pbg);
  int x0 = icon ? 9 : 0, tw = textWidth(text);
  if (tw <= MW - x0) {
    drawTextCenter(c, text, 1, p, 0, x0, MW);
  } else {
    const int stepMs = 55;
    int cycle = (MW - x0) + tw + 4;
    int off = (shownMs / stepMs) % cycle;
    drawText(c, text, MW - off, 1, p);
    wantMs = max<uint32_t>(wantMs, (uint32_t)cycle * stepMs + 300);
    if (icon) c.rect(0, 0, 9, MH, 0);
  }
  if (icon) c.icon(icon);
  if (progress >= 0) {
    int w = MW - x0;
    c.hline(x0, 7, w, pbg);
    c.hline(x0, 7, w * constrain(progress, 0, 100) / 100, pc);
  }
}

// Draw "12:34" centred; a hidden colon keeps its width so the digits never move.
static void timeText(Canvas& c, const String& str, bool colonOn, int y, const Paint& p, int x0 = 0, int x1 = -1) {
  if (x1 < 0) x1 = c.w;
  int x = x0 + (x1 - x0 - textWidth(str)) / 2;
  for (size_t i = 0; i < str.length(); i++) {
    String ch = String(str[i]);
    if (str[i] == ':' && !colonOn) { x += textWidth(ch) + 1; continue; }
    x += drawText(c, ch, x, y, p) + 1;
  }
}

static void drawClock(App* a, Canvas& c) {
  JsonObjectConst k = a->cfg.as<JsonObjectConst>();
  if (!timeValid()) { drawTextCenter(c, "--:--", 1, Paint{}); return; }
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  struct timeval tv; gettimeofday(&tv, nullptr);
  bool h24 = k["h24"] | true, blink = k["blink"] | true, weekday = k["weekday"] | true;
  String style = k["style"] | "big";
  Paint p = paintFrom(k, t.tm_sec);
  uint32_t accent = parseColor(k["accent"], 0xFF3B30);
  int h = t.tm_hour;
  if (!h24) { h %= 12; if (!h) h = 12; }
  String hh = h24 ? pad2(h) : String(h);
  bool colonOn = !blink || tv.tv_usec < 500000;
  int wd = (t.tm_wday + 6) % 7;
  if (vertical()) {
    // stacked: hours, blinking dot, minutes, seconds bar, day of month, weekday
    drawTextCenter(c, h24 ? pad2(h) : String(h), 1, p);
    if (colonOn) { c.set(3, 7, p.at(3)); c.set(4, 7, p.at(4)); }
    drawTextCenter(c, pad2(t.tm_min), 9, p);
    c.hline(0, 15, 8, scaleColor(accent, 0.18f));
    c.hline(0, 15, (8 * (t.tm_sec + 1)) / 60, accent);
    Paint dim; dim.a = scaleColor(p.a, 0.55f);
    drawTextCenter(c, pad2(t.tm_mday), 18, dim);
    Paint ac; ac.a = accent;
    drawTextCenter(c, String(DAYS[wd]).substring(0, 2), 25, ac);
    return;
  }
  auto bar = [&]() {
    for (int i = 0; i < 7; i++) c.hline(2 + i * 4, 7, 3, i == wd ? accent : scaleColor(p.a, 0.22f));
  };
  if (style == "classic") {
    timeText(c, hh + ":" + pad2(t.tm_min), colonOn, weekday ? 1 : 2, p);
    if (weekday) bar();
  } else if (style == "seconds") {
    timeText(c, hh + ":" + pad2(t.tm_min) + ":" + pad2(t.tm_sec), colonOn, 1, p);
    c.hline(0, 7, MW, scaleColor(accent, 0.18f));
    c.hline(0, 7, (MW * (t.tm_sec + 1)) / 60, accent);
  } else if (style == "calendar") {
    c.rect(0, 0, 8, 2, accent);
    c.rect(0, 2, 8, 6, 0xF2F2F2);
    Paint dark; dark.a = 0x000001;
    drawTextCenter(c, pad2(t.tm_mday), 3, dark, 0, 0, 8);
    timeText(c, hh + ":" + pad2(t.tm_min), colonOn, 2, p, 9, MW);
  } else {
    String str = hh + ":" + pad2(t.tm_min);
    int x = (MW - textWidth(str, 1)) / 2, y = weekday ? 0 : 1;
    for (size_t i = 0; i < str.length(); i++) {
      if (str[i] == ':') { if (colonOn) drawText(c, ":", x, y, p, 1); x += 2; }
      else { drawText(c, String(str[i]), x, y, p, 1); x += 6; }
    }
    if (weekday) bar();
  }
}

static void drawDate(App* a, Canvas& c, uint32_t shownMs, uint32_t& wantMs) {
  JsonObjectConst k = a->cfg.as<JsonObjectConst>();
  if (!timeValid()) { drawTextCenter(c, "--.--", 1, Paint{}); return; }
  time_t now = time(nullptr); struct tm t; localtime_r(&now, &t);
  String f = k["format"] | "dmon", s;
  if (vertical()) {
    Paint p = paintFrom(k), ac; ac.a = 0xFF3B30;
    Paint dim; dim.a = scaleColor(p.at(0), 0.55f);
    drawTextCenter(c, String(DAYS[(t.tm_wday + 6) % 7]).substring(0, 2), 2, ac);
    c.hline(1, 8, 6, scaleColor(0xFF3B30, 0.4f));
    drawTextCenter(c, pad2(t.tm_mday), 11, p);
    drawTextCenter(c, pad2(t.tm_mon + 1), 18, dim);
    drawTextCenter(c, pad2((t.tm_year + 1900) % 100), 25, dim);
    return;
  }
  if (f == "dm") s = pad2(t.tm_mday) + "." + pad2(t.tm_mon + 1);
  else if (f == "md") s = pad2(t.tm_mon + 1) + "/" + pad2(t.tm_mday);
  else if (f == "wd") s = String(DAYS[(t.tm_wday + 6) % 7]) + " " + pad2(t.tm_mday);
  else if (f == "iso") s = pad2((t.tm_year + 1900) % 100) + "-" + pad2(t.tm_mon + 1) + "-" + pad2(t.tm_mday);
  else s = String(t.tm_mday) + " " + MONTHS[t.tm_mon];
  iconText(c, (k["showIcon"] | true) ? findIcon("calendar") : nullptr, s, paintFrom(k), shownMs, wantMs);
}

static time_t parseLocal(const char* s) {
  struct tm t = {};
  int Y, M, D, h = 0, m = 0;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d", &Y, &M, &D, &h, &m) < 3) return 0;
  t.tm_year = Y - 1900; t.tm_mon = M - 1; t.tm_mday = D; t.tm_hour = h; t.tm_min = m; t.tm_isdst = -1;
  return mktime(&t);
}

static void drawCountdown(App* a, Canvas& c, uint32_t shownMs, uint32_t& wantMs) {
  JsonObjectConst k = a->cfg.as<JsonObjectConst>();
  Paint p; p.a = parseColor(k["color"], 0xFF9F1C);
  const int32_t* icon = findIcon(k["icon"] | "hourglass");
  time_t target = parseLocal(k["target"] | "");
  String s;
  if (!target || !timeValid()) s = "SET";
  else {
    long sec = (long)(target - time(nullptr));
    if (sec <= 0) s = k["done"] | "NOW!";
    else {
      long d = sec / 86400, h = (sec / 3600) % 24, m = (sec / 60) % 60;
      s = d > 0 ? String(d) + "D " + String(h) + "H" : pad2(h) + ":" + pad2(m) + ":" + pad2(sec % 60);
    }
  }
  iconText(c, icon, s, p, shownMs, wantMs);
}

// ---- Christmas calendar candle: burns down one mark a day ----
static uint32_t flick(uint32_t seed) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

static void drawCandle(App* a, Canvas& c) {
  JsonObjectConst k = a->cfg.as<JsonObjectConst>();
  int days = constrain(k["days"] | 24, 1, 24);
  uint32_t body = parseColor(k["body"], 0xF2EEE4), mark = parseColor(k["marks"], 0xD01818);
  bool smooth = String(k["mode"] | "step") == "smooth", showNum = k["showNumber"] | true, pine = k["pine"] | true;
  // where we are: before the start, burning (day 1..days), or burnt down
  float remaining = days; int dayNum = 0; bool lit = false;
  if (timeValid()) {
    time_t now = time(nullptr); struct tm t; localtime_r(&now, &t);
    int sm = 12, sd = 1;
    sscanf(k["start"] | "12-01", "%d-%d", &sm, &sd);
    struct tm st = {}; st.tm_year = t.tm_year; st.tm_mon = sm - 1; st.tm_mday = sd; st.tm_isdst = -1;
    time_t start = mktime(&st);
    double el = difftime(now, start) / 86400.0;
    if (el >= 0 && el < days) {
      dayNum = (int)el + 1; lit = true;
      remaining = smooth ? days - el : days - dayNum + 1;
    } else if (el >= days) { remaining = 0; dayNum = days; }
  }
  int whole = (int)ceilf(remaining - 0.001f);
  float frac = remaining - (whole - 1);  // how much of the top mark is left (smooth mode)
  uint32_t seed = flick(millis() / 110 + 7);
  auto stripe = [&](int day, int i) {  // red ribbon zig-zag: one mark per day
    return ((day + i) % 4 == 0) ? mark : body;
  };

  if (vertical()) {
    // holder
    const uint32_t G1 = 0x2FA84A, G2 = 0x1E7A32, G3 = 0x14551F, BERRY = 0xE02020;
    if (pine) {
      // three rows of pine, the same on both sides, with two berries
      for (int x = 1; x < 7; x++) c.set(x, 29, (x == 1 || x == 6) ? G2 : G1);
      for (int x = 0; x < 8; x++) c.set(x, 30, (x == 0 || x == 7) ? G2 : G1);
      for (int x = 0; x < 8; x++) c.set(x, 31, G3);
      c.set(1, 30, BERRY); c.set(6, 30, BERRY);
    } else c.hline(1, 29, 6, 0xB08D57);
    int bottom = 29;
    for (int i = 0; i < whole; i++) {
      int y = bottom - 1 - i, day = days - i;  // bottom row is the last day
      float f = (i == whole - 1 && smooth) ? constrain(frac, 0.3f, 1.0f) : 1.0f;
      for (int x = 2; x < 6; x++) c.set(x, y, scaleColor(stripe(day, x), f));
    }
    int top = bottom - 1 - whole;  // first empty row above the body
    if (whole > 0) c.set(3, top, 0x302018);  // wick
    if (lit && whole > 0) {
      int fy = top - 1;
      c.set(3, fy, 0xFFE070); c.set(4, fy, 0xFFB000);
      c.set(2, fy, 0x401800); c.set(5, fy, 0x401800);
      c.set(3 + (seed & 1), fy - 1, 0xFFC040); c.set(4 - (seed & 1), fy - 1, 0xFF8000);
      c.set(3 + ((seed >> 1) & 1), fy - 2, 0xFF6000);
      if (seed & 4) c.set(3 + ((seed >> 3) & 1), fy - 3, 0x902800);
    }
    if (showNum && dayNum && top - 5 >= 6) {
      Paint p; p.a = mark;
      drawTextCenter(c, String(dayNum), 1, p);
    }
    return;
  }
  // horizontal: candle lying down, flame at the right end
  int x0 = 0;
  if (pine) {
    // the same pine holder as standing up, turned on its side
    const uint32_t G1 = 0x2FA84A, G2 = 0x1E7A32, G3 = 0x14551F, BERRY = 0xE02020;
    for (int y = 0; y < 8; y++) c.set(0, y, G3);
    for (int y = 0; y < 8; y++) c.set(1, y, (y == 0 || y == 7) ? G2 : G1);
    for (int y = 1; y < 7; y++) c.set(2, y, (y == 1 || y == 6) ? G2 : G1);
    c.set(1, 1, BERRY); c.set(1, 6, BERRY);
    x0 = 3;
  }
  for (int i = 0; i < whole; i++) {
    int x = x0 + i, day = days - i;
    float f = (i == whole - 1 && smooth) ? constrain(frac, 0.3f, 1.0f) : 1.0f;
    for (int y = 2; y < 6; y++) c.set(x, y, scaleColor(stripe(day, y), f));
  }
  int wx = x0 + whole;
  if (whole > 0) { c.set(wx, 3, 0x302018); c.set(wx, 4, 0x302018); }
  if (lit && whole > 0) {
    c.set(wx + 1, 3, 0xFFE070); c.set(wx + 1, 4, 0xFFB000);
    c.set(wx + 2, 3 + (seed & 1), 0xFFC040); c.set(wx + 2, 4 - (seed & 1), 0xFF8000);
    c.set(wx + 3, 3 + ((seed >> 1) & 1), 0xFF6000);
    if (seed & 4) c.set(wx + 4, 3 + ((seed >> 3) & 1), 0x902800);
    c.set(wx + 1, 2, 0x401800); c.set(wx + 1, 5, 0x401800);
  }
  if (showNum && dayNum) {
    String n = String(dayNum);
    int nx = MW - textWidth(n);
    if (nx > wx + 5) { Paint p; p.a = mark; drawText(c, n, nx, 1, p); }
  }
}

// ---- scoreboard: 2-4 players, OK picks the player, left/right change the score ----
String playingAppId;
static const uint32_t PCOL[4] = {0xFF3B30, 0x3D9BFF, 0x2BD96B, 0xFFC400};
static int nPlayers(App* a) { return constrain(a->cfg["players"] | 2, 2, 4); }
static uint32_t playerColor(App* a, int i) { return parseColor(JsonVariantConst(a->cfg["colors"][i]), PCOL[i]); }
static int getScore(App* a, int i) { return a->cfg["scores"][i] | 0; }
static void setScore(App* a, int i, int v) {
  if (!a->cfg["scores"].is<JsonArray>()) a->cfg["scores"].to<JsonArray>();
  JsonArray s = a->cfg["scores"];
  while (s.size() < 4) s.add(0);
  s[i] = v;
}
void resetScores(App* a) { for (int i = 0; i < 4; i++) setScore(a, i, 0); a->sel = 0; saveConfigSoon(); }

static void drawScoreboard(App* a, Canvas& c) {
  int n = nPlayers(a);
  bool playing = playingAppId == a->id;
  int sel = playing ? a->sel % n : -1;
  if (vertical()) {
    int bh = c.h / n;
    for (int i = 0; i < n; i++) {
      int y0 = i * bh + (c.h - bh * n) / 2, ty = y0 + (bh - 5) / 2 - (bh > 8 ? 1 : 0);
      uint32_t col = playerColor(a, i);
      Paint p; p.a = col;
      drawTextCenter(c, String(getScore(a, i)), ty, p);
      c.hline(1, ty + 6, 6, i == sel ? col : scaleColor(col, 0.15f));
    }
    return;
  }
  for (int i = 0; i < n; i++) {
    int x0 = i * MW / n, x1 = (i + 1) * MW / n;
    uint32_t col = playerColor(a, i);
    Paint p; p.a = col;
    drawTextCenter(c, String(getScore(a, i)), 1, p, 0, x0, x1);
    c.hline(x0 + 1, 7, x1 - x0 - 2, i == sel ? col : scaleColor(col, 0.15f));
    if (i < n - 1) {  // divider between players
      if (n == 2) { c.set(15, 2, 0x5B6377); c.set(16, 2, 0x5B6377); c.set(15, 4, 0x5B6377); c.set(16, 4, 0x5B6377); }
      else { c.set(x1 - 1 + (n == 4 ? 0 : 0), 2, 0x3A4152); c.set(x1 - 1, 4, 0x3A4152); }
    }
  }
}

// ---- sand timer: an hourglass, no numbers ----
static float sandProgress(App* a) {
  uint32_t total = (uint32_t)(max(0.1f, (float)(a->cfg["minutes"] | 5.0f)) * 60000.0f);
  uint32_t el = a->elapsedMs + (a->running ? millis() - a->startMs : 0);
  if (a->running && el >= total) {
    a->running = false; a->elapsedMs = total; a->finishedAt = millis();
    if (settings.sound && (a->cfg["sound"] | true)) playRtttl("ding:d=8,o=6,b=160:c,e,g,c7,p,c,e,g,4c7");
  }
  return min(1.0f, el / (float)total);
}

static void drawSandTimer(App* a, Canvas& c) {
  // geometry of an upright 8x32 hourglass; horizontally it lies on its side (x/y swapped)
  static const uint8_t W[15] = {6, 6, 6, 6, 6, 6, 6, 6, 6, 4, 4, 4, 2, 2, 2};  // inner width of rows 1..15 (top bulb + neck)
  const int TOPROWS = 12;  // rows 1..12 hold sand; 13..15 and 16..18 are the neck
  bool v = vertical();
  auto put = [&](int x, int y, uint32_t col) { if (v) c.set(x, y, col); else c.set(y, x, col); };
  uint32_t sand = parseColor(JsonVariantConst(a->cfg["sand"]), 0xFFCF6B), glass = 0x1C2A3C, wood = 0x8B5A2B;
  float prog = sandProgress(a);
  bool done = prog >= 1.0f;
  if (done && a->finishedAt && millis() - a->finishedAt < 10000 && (millis() / 300) % 2) glass = 0x3D9BFF;  // flash when it runs out

  int cap = 0; for (int r = 0; r < TOPROWS; r++) cap += W[r];
  int top = (int)roundf(cap * (1 - prog)), bottom = cap - top;
  // frame
  for (int x = 0; x < 8; x++) { put(x, 0, wood); put(x, 31, wood); }
  // glass outline and the top/bottom bulbs (bottom mirrors the top)
  for (int r = 0; r < 15; r++) {
    int w = W[r], xl = (8 - w) / 2, xr = xl + w - 1;
    put(xl - 1, 1 + r, glass); put(xr + 1, 1 + r, glass);
    put(xl - 1, 30 - r, glass); put(xr + 1, 30 - r, glass);
  }
  // column order for filling a row from the middle out
  auto centerOut = [](int w, int k) { int c0 = (w - 1) / 2; if (!k) return c0; int st = (k + 1) / 2; return (k % 2) ? c0 + st : c0 - st; };
  // sand left in the top rests on the neck; a part-filled row drains from the middle first
  int left = top;
  for (int r = TOPROWS - 1; r >= 0 && left > 0; r--) {
    int w = W[r], xl = (8 - w) / 2, take = min(left, w);
    for (int k = 0; k < take; k++) put(xl + centerOut(w, w - 1 - k), 1 + r, sand);
    left -= take;
  }
  // sand in the bottom piles up from the floor, highest in the middle
  left = bottom;
  for (int r = 0; r < TOPROWS && left > 0; r++) {
    int w = W[r], xl = (8 - w) / 2, take = min(left, w);
    for (int k = 0; k < take; k++) put(xl + centerOut(w, k), 30 - r, sand);
    left -= take;
  }
  // falling stream through the neck while running
  if (a->running && top > 0) {
    int phase = (millis() / 90) % 3;
    for (int y = 13 + phase; y < 31 - (bottom / 6) - 1; y += 3) put(3 + (y % 2), y, scaleColor(sand, 0.8f));
  }
}

// ---- pixel art: frames stored in /px_<id>.bin as raw RGB, w*h*3 bytes each ----
static String pxKey;
static uint8_t pxBuf[MW * MH * 3];
static void drawPixelArt(App* a, Canvas& c) {
  int fw = a->cfg["w"] | 32, fh = a->cfg["h"] | 8, frames = a->cfg["frames"] | 0;
  int fps = constrain(a->cfg["fps"] | 4, 1, 30);
  if (frames <= 0 || fw * fh != MW * MH || !fsReady()) {
    Paint p; p.a = 0x5B6377;
    if (c.h > c.w) { drawTextCenter(c, "NO", 10, p); drawTextCenter(c, "ART", 17, p); } else drawTextCenter(c, "NO ART", 1, p);
    return;
  }
  int f = (int)((uint64_t)millis() * fps / 1000 % frames);
  String key = a->id + ":" + String(f) + ":" + String(a->cfg["rev"] | 0);
  if (key != pxKey) {
    File fl = LittleFS.open("/px_" + a->id + ".bin", "r");
    if (fl) { fl.seek((size_t)f * sizeof(pxBuf)); fl.read(pxBuf, sizeof(pxBuf)); fl.close(); }
    pxKey = key;
  }
  bool same = fw == c.w && fh == c.h;
  for (int y = 0; y < fh; y++) for (int x = 0; x < fw; x++) {
    int i = (y * fw + x) * 3;
    uint32_t col = ((uint32_t)pxBuf[i] << 16) | ((uint32_t)pxBuf[i + 1] << 8) | pxBuf[i + 2];
    if (same) c.set(x, y, col);
    else if (fw > fh) c.set(fh - 1 - y, x, col);  // wide picture on a standing clock: turned
    else c.set(y, fw - 1 - x, col);               // tall picture on a lying clock: turned
  }
}

// ---- timer, stopwatch, pomodoro ----
static uint32_t runMs(App* a) { return a->elapsedMs + (a->running ? millis() - a->startMs : 0); }
static String mmss(uint32_t ms, bool tenths = false) {
  uint32_t s = ms / 1000;
  char b[16];
  if (s >= 3600) snprintf(b, sizeof(b), "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
  else if (tenths && s < 600) snprintf(b, sizeof(b), "%u:%02u.%u", (unsigned)(s / 60), (unsigned)(s % 60), (unsigned)(ms / 100 % 10));
  else snprintf(b, sizeof(b), "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  return b;
}
// big readable time: horizontally on one line, standing up as minutes over seconds
static void drawTime(Canvas& c, const String& t, uint32_t col, int barPct, uint32_t barCol, bool paused) {
  Paint p; p.a = paused && (millis() / 500) % 2 ? scaleColor(col, 0.35f) : col;
  if (c.h > c.w) {
    // standing: [hours], minutes, seconds, [tenths] stacked
    int colon = t.lastIndexOf(':');
    String a = t.substring(0, colon), b = t.substring(colon + 1), hrs;
    int hc = a.indexOf(':');
    if (hc >= 0) { hrs = a.substring(0, hc); a = a.substring(hc + 1); }
    int dot = b.indexOf('.');
    Paint d; d.a = scaleColor(col, 0.5f);
    int y = hrs.length() ? 8 : 3;
    if (hrs.length()) drawTextCenter(c, hrs, 1, d);
    drawTextCenter(c, a, y, p);
    drawTextCenter(c, dot >= 0 ? b.substring(0, dot) : b, y + 8, p);
    if (dot >= 0) drawTextCenter(c, b.substring(dot + 1), y + 15, d);
    if (barPct >= 0) for (int i = 0; i < 8; i++) c.hline(2, 31 - i, 4, i < (barPct * 8 + 99) / 100 ? barCol : scaleColor(barCol, 0.12f));
    return;
  }
  drawTextCenter(c, t, barPct >= 0 ? 0 : 1, p);
  if (barPct >= 0) { c.hline(0, 7, MW, scaleColor(barCol, 0.12f)); c.hline(0, 7, MW * barPct / 100, barCol); }
}

static uint32_t timerTotal(App* a) { return (uint32_t)(a->cfg["seconds"] | 300) * 1000UL; }
static void drawTimer(App* a, Canvas& c) {
  uint32_t total = timerTotal(a), el = runMs(a);
  if (a->running && el >= total) {
    a->running = false; a->elapsedMs = 0;
    ring("TIME UP", (a->cfg["sound"] | true) ? "alert" : "-", false);
    el = 0;
  }
  uint32_t left = total > el ? total - el : 0;
  bool idleSet = !a->running && a->elapsedMs == 0;
  drawTime(c, mmss(left + (left % 1000 ? 1000 - left % 1000 : 0)), idleSet ? 0x3EE0A1 : 0xFFFFFF,
           idleSet ? -1 : (int)(100 - 100ULL * el / max<uint32_t>(1, total)), 0xFF9F1C, !a->running && !idleSet);
}

static void drawStopwatch(App* a, Canvas& c) {
  drawTime(c, mmss(runMs(a), true), a->running ? 0xFFFFFF : 0x9AA5B1, -1, 0, !a->running && a->elapsedMs);
}

static uint32_t pomoLen(App* a, int phase) {
  int m = phase == 0 ? (a->cfg["work"] | 25) : phase == 1 ? (a->cfg["short"] | 5) : (a->cfg["long"] | 15);
  return m * 60000UL;
}
static void pomoNext(App* a) {
  if (a->phase == 0) { a->count++; a->phase = (a->count % max(1, (int)(a->cfg["rounds"] | 4)) == 0) ? 2 : 1; }
  else a->phase = 0;
  a->elapsedMs = 0; a->startMs = millis();
}
static void drawPomodoro(App* a, Canvas& c) {
  uint32_t len = pomoLen(a, a->phase), el = runMs(a);
  if (a->running && el >= len) {
    pomoNext(a);
    if (a->cfg["sound"] | true) playRtttl(a->phase == 0 ? "rise" : "chime");
    showMessage(a->phase == 0 ? "FOCUS" : a->phase == 1 ? "BREAK" : "LONG BREAK", a->phase == 0 ? 0xFF3B30 : 0x2BD96B, 2500);
    el = 0;
  }
  uint32_t left = len > el ? len - el : 0;
  uint32_t col = a->phase == 0 ? 0xFF3B30 : 0x2BD96B;
  int rounds = max(1, (int)(a->cfg["rounds"] | 4)), done = a->count % rounds;
  drawTime(c, mmss(left + (left % 1000 ? 1000 - left % 1000 : 0)), col, -1, 0, !a->running && a->elapsedMs);
  // dots for the focus sessions done in this round
  if (c.h > c.w) { for (int i = 0; i < rounds && i < 8; i++) c.set(i % 2 ? 5 : 2, 24 + (i / 2) * 2, i < done ? col : 0x2A2F3A); }
  else for (int i = 0; i < rounds && i < 8; i++) c.set(MW / 2 - rounds + i * 2, 7, i < done ? col : 0x2A2F3A);
}

bool isPlayApp(App* a) {
  const String& t = a->type;
  return t == "scoreboard" || t == "sandtimer" || t == "timer" || t == "stopwatch" || t == "pomodoro";
}
bool playRepeats(App* a) { return a->type == "timer" && !a->running && a->elapsedMs == 0; }

void playInput(App* a, int ev) {
  if (a->type == "scoreboard") {
    int n = nPlayers(a);
    a->sel %= n;
    if (ev == 2) a->sel = (a->sel + 1) % n;
    else { setScore(a, a->sel, constrain(getScore(a, a->sel) + (ev == 1 ? 1 : -1), 0, 99)); saveConfigSoon(); }
  } else if (a->type == "timer") {
    bool setMode = !a->running && a->elapsedMs == 0;
    if (ev == 2) {
      if (a->running) { a->elapsedMs += millis() - a->startMs; a->running = false; }
      else { a->startMs = millis(); a->running = true; }
    } else if (setMode) {  // left/right set the time: 10 s steps under a minute, then minutes
      int sec = a->cfg["seconds"] | 300;
      int step = (sec < 60 || (sec == 60 && ev == 0)) ? 10 : 60;
      a->cfg["seconds"] = constrain(sec + (ev == 1 ? step : -step), 10, 6 * 3600);
      saveConfigSoon();
    } else { a->running = false; a->elapsedMs = 0; }  // left/right while running or paused: reset
  } else if (a->type == "stopwatch") {
    if (ev == 2) {
      if (a->running) { a->elapsedMs += millis() - a->startMs; a->running = false; }
      else { a->startMs = millis(); a->running = true; }
    } else if (ev == 0) { a->running = false; a->elapsedMs = 0; a->count = 0; }
    else if (a->running) { a->count++; showMessage("LAP " + String(a->count) + " " + mmss(runMs(a), true), 0x22D3EE, 2500); }
  } else if (a->type == "pomodoro") {
    if (ev == 2) {
      if (a->running) { a->elapsedMs += millis() - a->startMs; a->running = false; }
      else { a->startMs = millis(); a->running = true; }
    } else if (ev == 0) { a->running = false; a->elapsedMs = 0; a->phase = 0; a->count = 0; }
    else { bool r = a->running; pomoNext(a); a->running = r; }
  } else if (a->type == "sandtimer") {
    if (ev == 2) {  // start / pause (or start again after it ran out)
      if (a->running) { a->elapsedMs += millis() - a->startMs; a->running = false; }
      else { if (sandProgress(a) >= 1.0f) a->elapsedMs = 0; a->startMs = millis(); a->running = true; a->finishedAt = 0; }
    } else {  // left: refill, right: refill and start
      a->elapsedMs = 0; a->finishedAt = 0;
      a->running = ev == 1; a->startMs = millis();
    }
  }
}

void renderApp(App* a, Canvas& c, uint32_t shownMs, uint32_t& wantMs) {
  JsonObjectConst k = a->cfg.as<JsonObjectConst>();
  const String& t = a->type;
  if (t == "clock") return drawClock(a, c);
  if (t == "date") return drawDate(a, c, shownMs, wantMs);
  if (t == "countdown") return drawCountdown(a, c, shownMs, wantMs);
  if (t == "candle") return drawCandle(a, c);
  if (t == "scoreboard") return drawScoreboard(a, c);
  if (t == "sandtimer") return drawSandTimer(a, c);
  if (t == "timer") return drawTimer(a, c);
  if (t == "stopwatch") return drawStopwatch(a, c);
  if (t == "pomodoro") return drawPomodoro(a, c);
  if (t == "pixelart") return drawPixelArt(a, c);
  if (t == "text") return iconText(c, findIcon(k["icon"] | ""), k["text"] | "", paintFrom(k, shownMs / 60), shownMs, wantMs);
  if (t == "sensor") {
    String w = k["which"] | "temp", s;
    Paint p; p.a = parseColor(k["color"], 0xFFFFFF);
    if (w == "bat") s = String(batteryPercent) + "%";
    else if (!hasSensor) s = "N/A";
    else if (w == "hum") s = String((int)roundf(sensorHum)) + "%";
    else s = String((int)roundf(sensorTemp + settings.tempOffset)) + "°";
    return iconText(c, findIcon(w == "bat" ? "battery" : w == "hum" ? "drop" : "thermo"), s, p, shownMs, wantMs);
  }
  // fetched apps: weather, http, minecraft, source
  Paint p; p.a = a->color ? a->color : parseColor(k["color"], 0xFFFFFF);
  String iconName = a->iconName.length() ? a->iconName : String(k["icon"] | "");
  if (t == "minecraft") iconName = "block";
  String text = a->fetchedOnce ? a->text : String("...");
  iconText(c, findIcon(iconName), text, p, shownMs, wantMs);
}

void renderPushed(PushedApp* pa, Canvas& c, uint32_t shownMs, uint32_t& wantMs) {
  if (pa->frame) { memcpy(c.px, pa->px, sizeof(c.px)); c.raw = true; c.w = MW; c.h = MH; return; }
  Paint p; p.a = pa->color; p.mode = pa->rainbow ? 2 : 0; p.shift = shownMs / 60;
  iconText(c, pa->hasIcon ? pa->icon : nullptr, pa->text, p, shownMs, wantMs, pa->progress, pa->progressColor, pa->progressBg);
}

// ------------------------------------------------------------------ fetching

uint32_t fetchIntervalMs(App* a) {
  if (a->type == "weather") return 10 * 60000UL;
  if (a->type == "http") return max<uint32_t>(5, a->cfg["every"] | 60) * 1000UL;
  if (a->type == "minecraft" || a->type == "source") return 30000UL;
  return 0;
}

static bool httpGetJson(const String& url, JsonDocument& doc, String& err, JsonDocument* filter = nullptr) {
  HTTPClient http;
  WiFiClientSecure tls;
  WiFiClient plain;
  bool ok;
  if (url.startsWith("https")) { tls.setInsecure(); ok = http.begin(tls, url); }
  else ok = http.begin(plain, url);
  if (!ok) { err = "Bad URL"; return false; }
  http.setTimeout(7000);
  http.addHeader("User-Agent", "ZeroPixel/" ZP_VERSION);
  int code = http.GET();
  if (code != 200) { err = code < 0 ? http.errorToString(code) : "HTTP " + String(code); http.end(); return false; }
  int len = http.getSize();
  if (len > 24000) { err = "Response too big"; http.end(); return false; }
  DeserializationError e = filter ? deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter))
                                  : deserializeJson(doc, http.getStream());
  http.end();
  if (e) { err = String("Bad JSON: ") + e.c_str(); return false; }
  return true;
}

// Minecraft Java server list ping.
static void writeVarint(WiFiClient& c, uint32_t v) { do { uint8_t b = v & 0x7F; v >>= 7; if (v) b |= 0x80; c.write(b); } while (v); }
static int varintLen(uint32_t v) { int n = 0; do { v >>= 7; n++; } while (v); return n; }
static bool readVarint(WiFiClient& c, int32_t& out) {
  out = 0;
  for (int i = 0; i < 5; i++) {
    uint32_t t0 = millis();
    while (!c.available()) { if (millis() - t0 > 4000 || !c.connected()) return false; delay(5); }
    uint8_t b = c.read();
    out |= (int32_t)(b & 0x7F) << (7 * i);
    if (!(b & 0x80)) return true;
  }
  return false;
}
static bool pingMinecraft(const String& host, uint16_t port, int& online, int& max, String& err) {
  WiFiClient c;
  c.setTimeout(4);
  if (!c.connect(host.c_str(), port, 4000)) { err = "offline"; return false; }
  int body = 1 + varintLen(767) + varintLen(host.length()) + host.length() + 2 + 1;
  writeVarint(c, body); writeVarint(c, 0); writeVarint(c, 767);
  writeVarint(c, host.length()); c.print(host);
  c.write((uint8_t)(port >> 8)); c.write((uint8_t)(port & 255)); writeVarint(c, 1);
  writeVarint(c, 1); writeVarint(c, 0);
  int32_t len, id, slen;
  if (!readVarint(c, len) || !readVarint(c, id) || !readVarint(c, slen)) { err = "no answer"; return false; }
  JsonDocument filter; filter["players"]["online"] = true; filter["players"]["max"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, c, DeserializationOption::Filter(filter))) { err = "bad answer"; return false; }
  online = doc["players"]["online"] | 0; max = doc["players"]["max"] | 0;
  c.stop();
  return true;
}

// Source engine A2S_INFO.
static bool queryA2S(const String& host, uint16_t port, String& map, int& players, int& maxp, int& bots, String& err) {
  WiFiUDP udp;
  IPAddress ip;
  if (!WiFi.hostByName(host.c_str(), ip)) { err = "unknown host"; return false; }
  udp.begin(0);
  uint8_t req[29] = {0xFF, 0xFF, 0xFF, 0xFF, 0x54};
  memcpy(req + 5, "Source Engine Query", 20);
  uint8_t buf[1400];
  for (int attempt = 0; attempt < 2; attempt++) {
    udp.beginPacket(ip, port); udp.write(req, attempt ? 29 : 25); udp.endPacket();
    uint32_t t0 = millis(); int n = 0;
    while (millis() - t0 < 3000) { if (udp.parsePacket()) { n = udp.read(buf, sizeof(buf)); break; } delay(10); }
    if (n < 6) { err = "offline"; udp.stop(); return false; }
    if (buf[4] == 0x41) { memcpy(req + 25, buf + 5, 4); continue; }  // challenge: ask again with it
    if (buf[4] != 0x49) break;
    int o = 6;
    auto cstr = [&]() { String s; while (o < n && buf[o]) s += (char)buf[o++]; o++; return s; };
    cstr(); map = cstr(); cstr(); cstr();
    o += 2;
    if (o + 3 > n) break;
    players = buf[o]; maxp = buf[o + 1]; bots = buf[o + 2];
    udp.stop();
    return true;
  }
  err = "bad answer"; udp.stop();
  return false;
}

static void readSensors() {
  static uint32_t last = 0;
  if (millis() - last < 5000 && last) return;
  last = millis();
  Wire.beginTransmission(0x44);
  Wire.write(0x24); Wire.write(0x00);
  if (Wire.endTransmission() == 0) {
    delay(20);
    if (Wire.requestFrom(0x44, 6) == 6) {
      uint8_t d[6]; for (int i = 0; i < 6; i++) d[i] = Wire.read();
      sensorTemp = -45 + 175.0f * ((d[0] << 8) | d[1]) / 65535.0f;
      sensorHum = 100.0f * ((d[3] << 8) | d[4]) / 65535.0f;
      hasSensor = true;
    }
  }
  long sum = 0; for (int i = 0; i < 8; i++) sum += analogRead(PIN_BATTERY);
  batteryRaw = sum / 8;
  batteryPercent = constrain(map(batteryRaw, 475, 665, 0, 100), 0, 100);
}

struct Job { String id, type; JsonDocument cfg; };

static void runJob(Job& j) {
  String text, icon, err; uint32_t color = 0; bool hidden = false;
  JsonObjectConst k = j.cfg.as<JsonObjectConst>();
  if (j.type == "weather") {
    String unit = k["unit"] | "celsius";
    String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(k["lat"] | 0.0, 4) + "&longitude=" + String(k["lon"] | 0.0, 4) +
                 "&current=temperature_2m,weather_code,is_day&temperature_unit=" + unit;
    JsonDocument d;
    if (httpGetJson(url, d, err)) {
      int code = d["current"]["weather_code"] | 0; bool day = (d["current"]["is_day"] | 1) == 1;
      text = String((int)roundf(d["current"]["temperature_2m"] | 0.0f)) + "°";
      icon = code >= 95 ? "storm" : (code >= 71 && code <= 77) || code == 85 || code == 86 ? "snow" : code >= 51 ? "rain"
           : code >= 45 ? "fog" : code == 3 ? "cloud" : code >= 1 ? (day ? "partly" : "cloud") : (day ? "sun" : "moon");
    }
  } else if (j.type == "http") {
    JsonDocument d;
    if (httpGetJson(k["url"] | "", d, err)) {
      JsonVariantConst v = d.as<JsonVariantConst>();
      String path = k["path"] | "";
      int s = 0;
      while (s < (int)path.length()) {
        int e = path.indexOf('.', s); if (e < 0) e = path.length();
        String key = path.substring(s, e);
        v = (v.is<JsonArrayConst>() && key.length() && isDigit(key[0])) ? v[key.toInt()] : v[key];
        s = e + 1;
      }
      String val = v.isNull() ? "?" : v.as<String>();
      if ((k["round"] | true) && val.length() && (isDigit(val[0]) || val[0] == '-')) val = String((long)lround(val.toFloat()));
      text = String(k["template"] | "{value}");
      text.replace("{value}", val);
    }
  } else if (j.type == "minecraft") {
    int on = 0, mx = 0;
    if (pingMinecraft(k["host"] | "", k["port"] | 25565, on, mx, err)) text = (k["showMax"] | true) ? String(on) + "/" + String(mx) : String(on);
    else if (k["hideOffline"] | false) hidden = true;
    else { text = "OFF"; color = 0xFF3B30; err = ""; }
  } else if (j.type == "source") {
    String map; int pl = 0, mx = 0, bots = 0;
    if (queryA2S(k["host"] | "", k["port"] | 27015, map, pl, mx, bots, err)) {
      int n = (k["countBots"] | false) ? pl : pl - bots;
      text = String(n) + "/" + String(mx) + ((k["showMap"] | false) ? " " + map : "");
    } else if (k["hideOffline"] | false) hidden = true;
    else { text = "OFF"; color = 0xFF3B30; err = ""; }
  }
  Lock l;
  for (App* a : apps) if (a->id == j.id) {
    if (err.length() && text.isEmpty()) { a->error = err; if (!a->fetchedOnce) a->text = "ERR"; a->fetchedOnce = true; }
    else { a->text = text; a->iconName = icon; a->color = color; a->hidden = hidden; a->error = ""; a->fetchedOnce = true; }
  }
}

void fetchTask(void*) {
  Wire.begin(PIN_SDA, PIN_SCL);
  for (;;) {
    readSensors();
    if (WiFi.status() == WL_CONNECTED && !updating() && !updateInstalling()) {
      Job job; bool have = false;
      {
        Lock l;
        for (App* a : apps) {
          uint32_t iv = fetchIntervalMs(a);
          if (!a->enabled || !iv) continue;
          uint32_t wait = a->error.length() ? min<uint32_t>(iv, 30000) : iv;
          if (a->lastFetch && millis() - a->lastFetch < wait) continue;
          a->lastFetch = millis();
          job.id = a->id; job.type = a->type; job.cfg.set(a->cfg); have = true;
          break;
        }
      }
      if (have) runJob(job);
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}
