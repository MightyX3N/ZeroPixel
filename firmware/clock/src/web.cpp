// The clock's web page and HTTP API.
// Endpoint names follow AWTRIX where they overlap, so tools written for AWTRIX mostly work too.
#include "zp.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <algorithm>
#include "ui.h"
#include <LittleFS.h>

static WebServer server(80);
static bool otaRunning = false;
bool updating() { return otaRunning; }

static void cors() { server.sendHeader("Access-Control-Allow-Origin", "*"); }
static void sendJson(JsonDocument& d, int code = 200) {
  String s; serializeJson(d, s);
  cors(); server.send(code, "application/json", s);
}
static void ok() { cors(); server.send(200, "application/json", "{\"ok\":true}"); }
static void fail(int code, const String& msg) {
  JsonDocument d; d["error"] = msg; sendJson(d, code);
}
static bool body(JsonDocument& d) {
  String b = server.arg("plain");
  if (!b.length()) return true;
  return !deserializeJson(d, b);
}

static void statsTo(JsonObject o) {
  o["zeropixel"] = true; o["version"] = ZP_VERSION; o["name"] = settings.name;
  o["bat"] = batteryPercent; o["bat_raw"] = batteryRaw;
  o["wifi_signal"] = WiFi.RSSI(); o["ip_address"] = WiFi.localIP().toString();
  o["rotation"] = settings.rotation;
  if (hasSensor) { o["temp"] = roundf((sensorTemp + settings.tempOffset) * 10) / 10; o["hum"] = (int)roundf(sensorHum); }
  o["lux"] = ldrRaw; o["uptime"] = millis() / 1000; o["matrix"] = screenOn; o["app"] = currentAppName;
  o["bri"] = settings.brightness; o["ram"] = ESP.getFreeHeap(); o["ramMin"] = ESP.getMinFreeHeap();
  o["resetReason"] = resetReason; o["crashes"] = crashCount; o["timeSynced"] = timeValid(); o["time"] = (long)time(nullptr);
}

static void settingsTo(JsonObject s) {
  s["name"] = settings.name; s["ssid"] = settings.ssid.length() ? settings.ssid : WiFi.SSID();
  s["tz"] = settings.tz; s["tzName"] = settings.tzName; s["brightness"] = settings.brightness;
  s["autoBrightness"] = settings.autoBrightness; s["appSeconds"] = settings.appSeconds; s["autoSwitch"] = settings.autoSwitch;
  s["transition"] = settings.transition; s["sound"] = settings.sound; s["nasUrl"] = settings.nasUrl;
  s["rotation"] = settings.rotation; s["tempOffset"] = settings.tempOffset; s["idleSeconds"] = settings.idleSeconds;
  s["autoUpdate"] = settings.autoUpdate;
  alarmsToJson(s["alarms"].to<JsonArray>());
  s["snooze"] = settings.snoozeMin;
  nightToJson(s["night"].to<JsonObject>());
  s["ble"] = settings.ble; s["bleCalls"] = settings.bleCalls; s["bleStatus"] = bleStatus();
  // AWTRIX names, for the NAS app's brightness controls
  s["BRI"] = settings.brightness; s["ABRI"] = settings.autoBrightness; s["ATIME"] = settings.appSeconds; s["ATRANS"] = settings.autoSwitch;
}

static bool bleRestart = false;  // Bluetooth is set up at boot: switching it restarts the clock
static void applySettings(JsonObjectConst s) {
  Lock l;
  bool tzChanged = false;
  if (s["name"].is<const char*>()) settings.name = s["name"].as<const char*>();
  if (s["tz"].is<const char*>()) { settings.tz = s["tz"].as<const char*>(); tzChanged = true; }
  if (s["tzName"].is<const char*>()) settings.tzName = s["tzName"].as<const char*>();
  if (!s["brightness"].isNull()) settings.brightness = constrain(s["brightness"].as<int>(), 1, 255);
  if (!s["BRI"].isNull()) settings.brightness = constrain(s["BRI"].as<int>(), 1, 255);
  if (!s["autoBrightness"].isNull()) settings.autoBrightness = s["autoBrightness"];
  if (!s["ABRI"].isNull()) settings.autoBrightness = s["ABRI"];
  if (!s["appSeconds"].isNull()) settings.appSeconds = max(1, s["appSeconds"].as<int>());
  if (!s["ATIME"].isNull()) settings.appSeconds = max(1, s["ATIME"].as<int>());
  if (!s["autoSwitch"].isNull()) settings.autoSwitch = s["autoSwitch"];
  if (!s["ATRANS"].isNull()) settings.autoSwitch = s["ATRANS"];
  if (!s["transition"].isNull()) settings.transition = s["transition"].as<int>();
  if (!s["sound"].isNull()) settings.sound = s["sound"];
  if (s["nasUrl"].is<const char*>()) settings.nasUrl = s["nasUrl"].as<const char*>();
  if (!s["rotation"].isNull()) { settings.rotation = constrain(s["rotation"].as<int>(), 0, 3); applyRotation(); }
  if (!s["tempOffset"].isNull()) settings.tempOffset = s["tempOffset"].as<float>();
  if (!s["autoUpdate"].isNull()) settings.autoUpdate = s["autoUpdate"];
  if (s["alarms"].is<JsonArrayConst>()) alarmsFromJson(s["alarms"]);
  if (!s["snooze"].isNull()) settings.snoozeMin = constrain(s["snooze"].as<int>(), 1, 30);
  if (s["night"].is<JsonObjectConst>()) nightFromJson(s["night"]);
  if (!s["bleCalls"].isNull()) settings.bleCalls = s["bleCalls"];
  if (!s["ble"].isNull() && (bool)s["ble"] != settings.ble) { settings.ble = s["ble"]; bleRestart = true; }
  if (!s["idleSeconds"].isNull()) settings.idleSeconds = constrain(s["idleSeconds"].as<int>(), 5, 3600);
  if (tzChanged) configTzTime(settings.tz.c_str(), "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  saveConfigSoon();
}

static bool readIcon(JsonVariantConst v, int32_t* out) {
  if (v.is<JsonArrayConst>() && v.size() == 64) { int i = 0; for (JsonVariantConst p : v.as<JsonArrayConst>()) out[i++] = p.as<int32_t>(); return true; }
  if (v.is<const char*>()) { const int32_t* p = findIcon(v.as<const char*>()); if (p) { memcpy(out, p, 64 * sizeof(int32_t)); return true; } }
  return false;
}

static Notification* notificationFrom(JsonObjectConst o) {
  Notification* n = new Notification();
  n->text = o["text"] | "";
  n->hasIcon = readIcon(o["icon"], n->icon);
  n->color = parseColor(o["color"], 0xFFFFFF);
  n->rainbow = o["rainbow"] | false;
  n->durationMs = (uint32_t)((o["duration"] | 6.0f) * 1000);
  n->hold = o["hold"] | false;
  n->wakeup = o["wakeup"] | true;
  n->progress = o["progress"] | -1;
  n->rtttl = o["rtttl"] | (o["sound"] | "");
  return n;
}

static void handleCustom() {
  String name = server.arg("name");
  if (!name.length()) return fail(400, "name is required");
  JsonDocument d;
  if (!body(d)) return fail(400, "Invalid JSON");
  Lock l;
  if (d.isNull() || (d.is<JsonObject>() && d.as<JsonObject>().size() == 0)) {
    for (size_t i = 0; i < pushed.size();) {
      if (pushed[i]->name.startsWith(name)) { delete pushed[i]; pushed.erase(pushed.begin() + i); } else i++;
    }
    return ok();
  }
  PushedApp* p = nullptr;
  for (PushedApp* x : pushed) if (x->name == name) p = x;
  bool fresh = !p;
  if (fresh) { if (pushed.size() >= 16) return fail(507, "Too many pushed apps (16)"); p = new PushedApp(); p->name = name; }
  JsonObjectConst o = d.as<JsonObjectConst>();
  if (o["pixels"].is<JsonArrayConst>()) {
    p->frame = true; int i = 0;
    for (JsonVariantConst v : o["pixels"].as<JsonArrayConst>()) { if (i >= MW * MH) break; p->px[i++] = v.as<uint32_t>() & 0xFFFFFF; }
    while (i < MW * MH) p->px[i++] = 0;
  } else {
    p->frame = false;
    p->text = o["text"] | "";
    p->hasIcon = readIcon(o["icon"], p->icon);
    p->color = parseColor(o["color"], 0xFFFFFF);
    p->rainbow = o["rainbow"] | false;
    p->progress = o["progress"] | -1;
    p->progressColor = parseColor(o["progressC"], 0x2BD96B);
    p->progressBg = parseColor(o["progressBC"], 0x222222);
  }
  p->duration = o["duration"] | 0;
  int life = o["lifetime"] | 0;
  p->expires = life > 0 ? millis() + life * 1000UL : 0;
  if (fresh) { p->pos = o["pos"] | -1; pushed.push_back(p); }
  ok();
}

// ---- pixel art frames: raw RGB, w*h*3 bytes per frame ----
static File pxFile;
static bool pxOk = false;
static void pxChunk() {
  HTTPUpload& u = server.upload();
  String id = server.arg("id");
  if (u.status == UPLOAD_FILE_START) {
    pxOk = fsReady() && id.length() && server.header("Content-Length").toInt() < (int)fsFree() + 8192;
    if (pxOk) pxFile = LittleFS.open("/px_" + id + ".tmp", "w");
    pxOk = pxOk && pxFile;
  } else if (u.status == UPLOAD_FILE_WRITE && pxOk) {
    if (pxFile.write(u.buf, u.currentSize) != u.currentSize) pxOk = false;
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    if (pxFile) pxFile.close();
    if (u.status == UPLOAD_FILE_ABORTED) pxOk = false;
  }
}
static void pxDone() {
  String id = server.arg("id");
  int w = server.arg("w").toInt(), h = server.arg("h").toInt(), fps = server.arg("fps").toInt();
  String tmp = "/px_" + id + ".tmp", fin = "/px_" + id + ".bin";
  if (!pxOk) { LittleFS.remove(tmp); return fail(507, fsReady() ? "Not enough space on the clock" : "This clock has no storage for pictures"); }
  File f = LittleFS.open(tmp, "r"); size_t size = f ? f.size() : 0; if (f) f.close();
  if (w * h != MW * MH || !size || size % (w * h * 3)) { LittleFS.remove(tmp); return fail(400, "Frames must be 32x8 or 8x32"); }
  LittleFS.remove(fin);
  LittleFS.rename(tmp, fin);
  Lock l;
  for (App* a : apps) if (a->id == id) {
    a->cfg["w"] = w; a->cfg["h"] = h; a->cfg["frames"] = (int)(size / (w * h * 3));
    if (fps > 0) a->cfg["fps"] = fps;
    a->cfg["rev"] = (a->cfg["rev"] | 0) + 1;
  }
  saveConfigSoon();
  ok();
}

static void handleUploadChunk() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    otaRunning = true;
    setUpdateProgress(0);
    Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (u.status == UPLOAD_FILE_WRITE) {
    Update.write(u.buf, u.currentSize);
    int total = server.header("Content-Length").toInt();
    if (total > 0) setUpdateProgress(min(99, (int)(100LL * u.totalSize / total)));
  } else if (u.status == UPLOAD_FILE_END) {
    Update.end(true);
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
  }
}
static void handleUploadDone() {
  bool good = !Update.hasError() && Update.isFinished();
  cors();
  server.send(good ? 200 : 500, "text/plain", good ? "OK" : String("Update failed: ") + Update.errorString());
  otaRunning = false;
  setUpdateProgress(-1);
  if (good) { delay(400); ESP.restart(); }
  else showMessage("UPDATE FAILED", 0xFF3B30, 5000);
}

void webBegin() {
  const char* keep[] = {"Content-Length"};
  server.collectHeaders(keep, 1);

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", UI_HTML); });

  server.on("/api/stats", HTTP_GET, [] { JsonDocument d; statsTo(d.to<JsonObject>()); sendJson(d); });
  server.on("/api/state", HTTP_GET, [] {
    JsonDocument d;
    Lock l;
    statsTo(d["stats"].to<JsonObject>());
    settingsTo(d["settings"].to<JsonObject>());
    JsonArray a = d["apps"].to<JsonArray>();
    for (App* x : apps) appToJson(x, a.add<JsonObject>(), true);
    JsonArray fo = d["folders"].to<JsonArray>();
    for (Folder* f : folders) { JsonObject o = fo.add<JsonObject>(); o["id"] = f->id; o["name"] = f->name; o["icon"] = f->icon; }
    JsonArray p = d["pushed"].to<JsonArray>();
    for (PushedApp* x : pushed) { JsonObject o = p.add<JsonObject>(); o["name"] = x->name; o["frame"] = x->frame; o["text"] = x->text; }
    sendJson(d);
  });
  server.on("/api/screen", HTTP_GET, [] {
    String s; s.reserve(2400); s = "[";
    for (int i = 0; i < MW * MH; i++) { if (i) s += ','; s += String(screenFrame[i]); }
    s += "]";
    cors(); server.send(200, "application/json", s);
  });
  server.on("/api/view", HTTP_GET, [] {  // the screen as the apps drew it (upright, also in vertical mode)
    extern uint32_t viewFrame[]; extern int viewW, viewH;
    String s; s.reserve(2400);
    s = "{\"w\":" + String(viewW) + ",\"h\":" + String(viewH) + ",\"px\":[";
    for (int i = 0; i < viewW * viewH; i++) { if (i) s += ','; s += String(viewFrame[i]); }
    s += "]}";
    cors(); server.send(200, "application/json", s);
  });
  server.on("/api/loop", HTTP_GET, [] {
    JsonDocument d; Lock l; int i = 0;
    for (App* a : apps) if (a->enabled) d[a->name] = i++;
    for (PushedApp* p : pushed) d[p->name] = i++;
    sendJson(d);
  });

  server.on("/api/settings", HTTP_GET, [] { JsonDocument d; settingsTo(d.to<JsonObject>()); sendJson(d); });
  server.on("/api/settings", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    applySettings(d.as<JsonObjectConst>()); ok();
    if (bleRestart) { bleRestart = false; saveConfigTick(); delay(1600); saveConfigTick(); ESP.restart(); }
  });
  server.on("/api/wifi", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    { Lock l; settings.ssid = d["ssid"] | ""; settings.pass = d["pass"] | ""; saveConfigSoon(); }
    ok();
    saveConfigTick();
    delay(1800);
    ESP.restart();
  });

  // apps
  server.on("/api/apps/save", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    Lock l;
    String id = d["id"] | "";
    App* a = nullptr;
    for (App* x : apps) if (x->id == id) a = x;
    if (!a) {
      a = appFromJson(d.as<JsonObjectConst>());
      if (!id.length()) a->id = newId();
      apps.push_back(a);
    } else {
      if (d["name"].is<const char*>()) a->name = d["name"].as<const char*>();
      if (!d["enabled"].isNull()) a->enabled = d["enabled"];
      if (!d["duration"].isNull()) a->duration = d["duration"].as<int>();
      if (!d["inRotation"].isNull()) a->inRotation = d["inRotation"];
      if (d["folder"].is<const char*>()) a->folder = d["folder"].as<const char*>();
      for (JsonPairConst kv : d["cfg"].as<JsonObjectConst>()) a->cfg[kv.key()] = kv.value();
    }
    a->lastFetch = 0; a->fetchedOnce = false; a->hidden = false; a->error = ""; a->iconName = ""; a->color = 0;
    saveConfigSoon();
    JsonDocument r; r["id"] = a->id; sendJson(r);
  });
  server.on("/api/apps/delete", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    Lock l;
    if (fsReady()) LittleFS.remove("/px_" + String(d["id"] | "") + ".bin");
    for (size_t i = 0; i < apps.size(); i++) if (apps[i]->id == (d["id"] | "")) { delete apps[i]; apps.erase(apps.begin() + i); break; }
    saveConfigSoon(); ok();
  });
  server.on("/api/apps/order", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    Lock l;
    std::vector<App*> sorted;
    for (JsonVariantConst id : d["ids"].as<JsonArrayConst>())
      for (App* a : apps) if (a->id == id.as<String>()) sorted.push_back(a);
    for (App* a : apps) if (std::find(sorted.begin(), sorted.end(), a) == sorted.end()) sorted.push_back(a);
    apps = sorted;
    saveConfigSoon(); ok();
  });

  // pixel art
  server.on("/api/pixelart", HTTP_POST, pxDone, pxChunk);
  server.on("/api/pixelart", HTTP_GET, [] {
    String fn = "/px_" + server.arg("id") + ".bin";
    if (!fsReady() || !LittleFS.exists(fn)) { cors(); server.send(200, "application/octet-stream", ""); return; }
    File f = LittleFS.open(fn, "r");
    cors(); server.streamFile(f, "application/octet-stream");
    f.close();
  });
  server.on("/api/storage", HTTP_GET, [] { JsonDocument d; d["ready"] = fsReady(); d["free"] = fsFree(); sendJson(d); });

  // folders
  server.on("/api/folders/save", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    Lock l;
    String id = d["id"] | "";
    Folder* f = nullptr;
    for (Folder* x : folders) if (x->id == id) f = x;
    if (!f) { f = new Folder{newId(), "Folder", "folder"}; folders.push_back(f); }
    if (d["name"].is<const char*>()) f->name = d["name"].as<const char*>();
    if (d["icon"].is<const char*>()) f->icon = d["icon"].as<const char*>();
    saveConfigSoon();
    JsonDocument r; r["id"] = f->id; sendJson(r);
  });
  server.on("/api/folders/delete", HTTP_POST, [] {
    JsonDocument d; body(d);
    Lock l;
    String id = d["id"] | "";
    for (App* a : apps) if (a->folder == id) a->folder = "";  // its apps move back to the top level
    for (size_t i = 0; i < folders.size(); i++) if (folders[i]->id == id) { delete folders[i]; folders.erase(folders.begin() + i); break; }
    saveConfigSoon(); ok();
  });

  // pushed apps (AWTRIX: /api/custom?name=...)
  server.on("/api/custom", HTTP_POST, handleCustom);

  // notifications
  server.on("/api/notify", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    notify(notificationFrom(d.as<JsonObjectConst>())); ok();
  });
  server.on("/api/notify", HTTP_GET, [] {
    JsonDocument d;
    for (int i = 0; i < server.args(); i++) {
      String k = server.argName(i), v = server.arg(i);
      if (v == "true" || v == "false") d[k] = v == "true";
      else if (k == "duration" || k == "progress") d[k] = v.toFloat();
      else d[k] = v;
    }
    notify(notificationFrom(d.as<JsonObjectConst>())); ok();
  });
  server.on("/api/notify/dismiss", HTTP_POST, [] { dismissNotification(); ok(); });

  // control
  server.on("/api/power", HTTP_POST, [] { JsonDocument d; body(d); screenOn = d["power"] | !screenOn; ok(); });
  server.on("/api/nextapp", HTTP_POST, [] { nextApp(1); ok(); });
  server.on("/api/previousapp", HTTP_POST, [] { nextApp(-1); ok(); });
  server.on("/api/switch", HTTP_POST, [] {
    JsonDocument d; body(d);
    String n = d["name"] | "";
    if (!switchTo(n) && !switchTo("p:" + n)) return fail(404, "No app called " + n);
    ok();
  });
  server.on("/api/sound", HTTP_POST, [] { JsonDocument d; body(d); playRtttl(d["sound"] | (d["rtttl"] | "beep")); ok(); });
  server.on("/api/rtttl", HTTP_POST, [] { playRtttl(server.arg("plain")); ok(); });
  server.on("/api/reboot", HTTP_POST, [] { ok(); delay(300); ESP.restart(); });

  // icons
  server.on("/api/icons", HTTP_GET, [] {
    JsonDocument d;
    extern const char* builtinIconName(int); extern int builtinIconCount();
    for (int i = 0; i < builtinIconCount(); i++) {
      JsonArray a = d[builtinIconName(i)].to<JsonArray>();
      const int32_t* p = findIcon(builtinIconName(i));
      for (int k = 0; k < 64; k++) a.add(p[k]);
    }
    Lock l;
    for (auto& c : customIcons) { JsonArray a = d[c.first].to<JsonArray>(); for (int32_t v : c.second) a.add(v); }
    sendJson(d);
  });
  server.on("/api/icons", HTTP_POST, [] {
    JsonDocument d; if (!body(d)) return fail(400, "Invalid JSON");
    String name = d["name"] | "";
    JsonArrayConst px = d["pixels"];
    if (!name.length() || px.size() != 64) return fail(400, "Send { name, pixels: [64 colours, -1 = transparent] }");
    std::vector<int32_t> v; for (JsonVariantConst p : px) v.push_back(p.as<int32_t>());
    Lock l;
    for (auto& c : customIcons) if (c.first == name) { c.second = v; saveConfigSoon(); return ok(); }
    if (customIcons.size() >= 40) return fail(507, "Icon storage is full (40)");
    customIcons.push_back({name, v});
    saveConfigSoon(); ok();
  });
  server.on("/api/icons/delete", HTTP_POST, [] {
    JsonDocument d; body(d);
    Lock l;
    for (size_t i = 0; i < customIcons.size(); i++) if (customIcons[i].first == (d["name"] | "")) { customIcons.erase(customIcons.begin() + i); break; }
    saveConfigSoon(); ok();
  });

  // firmware update: upload a file, or get it from GitHub
  server.on("/update", HTTP_POST, handleUploadDone, handleUploadChunk);
  server.on("/api/update", HTTP_GET, [] {
    JsonDocument d; d["current"] = ZP_VERSION; d["available"] = updateAvailable; d["status"] = updateStatus;
    d["auto"] = settings.autoUpdate; d["installing"] = updateInstalling(); sendJson(d);
  });
  server.on("/api/update/check", HTTP_POST, [] { requestUpdateCheck(); ok(); });
  server.on("/api/update/install", HTTP_POST, [] { requestUpdateInstall(); ok(); });

  server.onNotFound([] {
    if (server.method() == HTTP_OPTIONS) {
      cors(); server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
      server.sendHeader("Access-Control-Allow-Methods", "GET,POST,OPTIONS");
      server.send(204); return;
    }
    fail(404, "Not found");
  });
  server.begin();
}

void webLoop() { server.handleClient(); }
