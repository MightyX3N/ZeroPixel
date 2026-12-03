// Built-in apps: how each one draws, and the background task that fetches their data.
#include "zp.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <time.h>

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
  String colon = colonOn ? ":" : " ";
  int wd = (t.tm_wday + 6) % 7;
  auto bar = [&]() {
    for (int i = 0; i < 7; i++) c.hline(2 + i * 4, 7, 3, i == wd ? accent : scaleColor(p.a, 0.22f));
  };
  if (style == "classic") {
    drawTextCenter(c, hh + colon + pad2(t.tm_min), weekday ? 1 : 2, p);
    if (weekday) bar();
  } else if (style == "seconds") {
    drawTextCenter(c, hh + colon + pad2(t.tm_min) + colon + pad2(t.tm_sec), 1, p);
    c.hline(0, 7, MW, scaleColor(accent, 0.18f));
    c.hline(0, 7, (MW * (t.tm_sec + 1)) / 60, accent);
  } else if (style == "calendar") {
    c.rect(0, 0, 8, 2, accent);
    c.rect(0, 2, 8, 6, 0xF2F2F2);
    Paint dark; dark.a = 0x000001;
    drawTextCenter(c, pad2(t.tm_mday), 3, dark, 0, 0, 8);
    drawTextCenter(c, hh + colon + pad2(t.tm_min), 2, p, 0, 9, MW);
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

void renderApp(App* a, Canvas& c, uint32_t shownMs, uint32_t& wantMs) {
  JsonObjectConst k = a->cfg.as<JsonObjectConst>();
  const String& t = a->type;
  if (t == "clock") return drawClock(a, c);
  if (t == "date") return drawDate(a, c, shownMs, wantMs);
  if (t == "countdown") return drawCountdown(a, c, shownMs, wantMs);
  if (t == "text") return iconText(c, findIcon(k["icon"] | ""), k["text"] | "", paintFrom(k, shownMs / 60), shownMs, wantMs);
  if (t == "sensor") {
    String w = k["which"] | "temp", s;
    Paint p; p.a = parseColor(k["color"], 0xFFFFFF);
    if (w == "bat") s = String(batteryPercent) + "%";
    else if (!hasSensor) s = "N/A";
    else if (w == "hum") s = String((int)roundf(sensorHum)) + "%";
    else s = String((int)roundf(sensorTemp)) + "°";
    return iconText(c, nullptr, s, p, shownMs, wantMs);
  }
  // fetched apps: weather, http, minecraft, source
  Paint p; p.a = a->color ? a->color : parseColor(k["color"], 0xFFFFFF);
  String iconName = a->iconName.length() ? a->iconName : String(k["icon"] | "");
  if (t == "minecraft") iconName = "block";
  String text = a->fetchedOnce ? a->text : String("...");
  iconText(c, findIcon(iconName), text, p, shownMs, wantMs);
}

void renderPushed(PushedApp* pa, Canvas& c, uint32_t shownMs, uint32_t& wantMs) {
  if (pa->frame) { memcpy(c.px, pa->px, sizeof(c.px)); return; }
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
    if (WiFi.status() == WL_CONNECTED && !updating()) {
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
