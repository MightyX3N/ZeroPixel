// Settings, apps and custom icons, kept in flash.
// Uses the data partition the clock already has (LittleFS); falls back to NVS if there is none.
#include "zp.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_partition.h>

Settings settings;
int LW = MW, LH = MH;
void applyRotation() {
  bool v = settings.rotation == 1 || settings.rotation == 2;
  LW = v ? MH : MW; LH = v ? MW : MH;
}
std::vector<App*> apps;
std::vector<Folder*> folders;
static int seedVer = 0;  // which batch of built-in apps has been added

static bool useFs = false;
static uint32_t saveAt = 0;

String newId() {
  const char* a = "abcdefghijklmnopqrstuvwxyz0123456789";
  String s;
  for (int i = 0; i < 6; i++) s += a[esp_random() % 36];
  return s;
}

const char* defaultAppConfig(const String& t) {
  if (t == "clock") return R"({"style":"big","h24":true,"blink":true,"weekday":true,"colorMode":"solid","color":"#ffffff","color2":"#3d9bff","accent":"#ff3b30"})";
  if (t == "date") return R"({"format":"dmon","showIcon":true,"colorMode":"solid","color":"#ffffff","color2":"#3d9bff"})";
  if (t == "text") return R"({"text":"Hello!","icon":"heart","colorMode":"solid","color":"#ffffff","color2":"#3d9bff"})";
  if (t == "weather") return R"({"lat":55.68,"lon":12.57,"unit":"celsius","color":"#ffffff"})";
  if (t == "countdown") return R"({"target":"","done":"NOW!","icon":"hourglass","color":"#ff9f1c"})";
  if (t == "http") return R"({"url":"","path":"","template":"{value}","round":true,"every":60,"icon":"globe","color":"#ffffff"})";
  if (t == "minecraft") return R"({"host":"","port":25565,"showMax":true,"hideOffline":false,"color":"#5cff7a"})";
  if (t == "source") return R"({"host":"","port":27015,"showMap":false,"countBots":false,"hideOffline":false,"icon":"gamepad","color":"#ffffff"})";
  if (t == "candle") return R"({"start":"12-01","days":24,"mode":"step","showNumber":true,"pine":true,"body":"#f2eee4","marks":"#d01818"})";
  if (t == "scoreboard") return R"({"players":2,"scores":[0,0,0,0],"colors":["#ff3b30","#3d9bff","#2bd96b","#ffc400"],"names":["P1","P2","P3","P4"]})";
  if (t == "sandtimer") return R"({"minutes":5,"sound":true,"sand":"#ffcf6b"})";
  if (t == "timer") return R"({"seconds":300,"sound":true})";
  if (t == "stopwatch") return "{}";
  if (t == "pomodoro") return R"({"work":25,"short":5,"long":15,"rounds":4,"sound":true})";
  if (t == "pixelart") return R"({"w":32,"h":8,"fps":4,"frames":0,"rev":0})";
  if (t == "sensor") return R"({"which":"temp","color":"#ffffff"})";
  return "{}";
}

void appToJson(App* a, JsonObject o, bool runtime) {
  o["id"] = a->id; o["type"] = a->type; o["name"] = a->name; o["enabled"] = a->enabled; o["duration"] = a->duration;
  o["inRotation"] = a->inRotation; o["folder"] = a->folder;
  o["cfg"] = a->cfg.as<JsonObjectConst>();
  if (runtime) {
    o["text"] = a->text; o["hidden"] = a->hidden;
    if (a->error.length()) o["error"] = a->error;
  }
}

App* appFromJson(JsonObjectConst o) {
  App* a = new App();
  a->id = o["id"] | newId().c_str();
  a->type = o["type"] | "text";
  a->name = o["name"] | a->type.c_str();
  a->enabled = o["enabled"] | true;
  a->duration = o["duration"] | 0;
  a->inRotation = o["inRotation"] | true;
  a->folder = o["folder"] | "";
  deserializeJson(a->cfg, defaultAppConfig(a->type));
  for (JsonPairConst kv : o["cfg"].as<JsonObjectConst>()) a->cfg[kv.key()] = kv.value();
  return a;
}

static void toJson(JsonDocument& d) {
  JsonObject s = d["settings"].to<JsonObject>();
  s["name"] = settings.name; s["ssid"] = settings.ssid; s["pass"] = settings.pass;
  s["tz"] = settings.tz; s["tzName"] = settings.tzName; s["brightness"] = settings.brightness;
  s["autoBrightness"] = settings.autoBrightness; s["appSeconds"] = settings.appSeconds;
  s["autoSwitch"] = settings.autoSwitch; s["transition"] = settings.transition;
  s["sound"] = settings.sound; s["nasUrl"] = settings.nasUrl;
  s["rotation"] = settings.rotation; s["tempOffset"] = settings.tempOffset; s["idleSeconds"] = settings.idleSeconds;
  s["autoUpdate"] = settings.autoUpdate;
  alarmsToJson(s["alarms"].to<JsonArray>());
  s["snooze"] = settings.snoozeMin;
  nightToJson(s["night"].to<JsonObject>());
  s["ble"] = settings.ble; s["bleCalls"] = settings.bleCalls;
  d["seedVer"] = seedVer;
  JsonArray fa = d["folders"].to<JsonArray>();
  for (Folder* f : folders) { JsonObject o = fa.add<JsonObject>(); o["id"] = f->id; o["name"] = f->name; o["icon"] = f->icon; }
  JsonArray arr = d["apps"].to<JsonArray>();
  for (App* a : apps) appToJson(a, arr.add<JsonObject>(), false);
  JsonObject ic = d["icons"].to<JsonObject>();
  for (auto& c : customIcons) { JsonArray px = ic[c.first].to<JsonArray>(); for (int32_t v : c.second) px.add(v); }
}

static void fromJson(JsonDocument& d) {
  JsonObjectConst s = d["settings"];
  settings.name = s["name"] | settings.name.c_str();
  settings.ssid = s["ssid"] | ""; settings.pass = s["pass"] | "";
  settings.tz = s["tz"] | settings.tz.c_str(); settings.tzName = s["tzName"] | settings.tzName.c_str();
  settings.brightness = s["brightness"] | settings.brightness;
  settings.autoBrightness = s["autoBrightness"] | settings.autoBrightness;
  settings.appSeconds = s["appSeconds"] | settings.appSeconds;
  settings.autoSwitch = s["autoSwitch"] | settings.autoSwitch;
  settings.transition = s["transition"] | settings.transition;
  settings.sound = s["sound"] | settings.sound;
  settings.nasUrl = s["nasUrl"] | "";
  settings.rotation = s["rotation"] | 0;
  settings.tempOffset = s["tempOffset"] | 0.0f;
  settings.idleSeconds = s["idleSeconds"] | 30;
  settings.autoUpdate = s["autoUpdate"] | true;
  alarmsFromJson(s["alarms"]);
  settings.snoozeMin = s["snooze"] | 9;
  nightFromJson(s["night"]);
  settings.ble = s["ble"] | false;
  settings.bleCalls = s["bleCalls"] | true;
  seedVer = d["seedVer"] | ((d["seeded"] | false) ? 1 : 0);
  for (Folder* f : folders) delete f;
  folders.clear();
  for (JsonObjectConst o : d["folders"].as<JsonArrayConst>()) folders.push_back(new Folder{o["id"] | "", o["name"] | "Folder", o["icon"] | "folder"});
  for (App* a : apps) delete a;
  apps.clear();
  for (JsonObjectConst o : d["apps"].as<JsonArrayConst>()) apps.push_back(appFromJson(o));
  customIcons.clear();
  for (JsonPairConst kv : d["icons"].as<JsonObjectConst>()) {
    std::vector<int32_t> px;
    for (JsonVariantConst v : kv.value().as<JsonArrayConst>()) px.push_back(v.as<int32_t>());
    if (px.size() == 64) customIcons.push_back({kv.key().c_str(), px});
  }
}

static App* addApp(const char* type, const char* name, bool enabled, const char* which = nullptr) {
  App* a = new App();
  a->id = newId(); a->type = type; a->name = name; a->enabled = enabled;
  deserializeJson(a->cfg, defaultAppConfig(type));
  if (which) a->cfg["which"] = which;
  apps.push_back(a);
  return a;
}
static void defaults() {
  addApp("clock", "Clock", true);
  addApp("date", "Date", true);
}
// apps that come with the clock, switched off until turned on in Settings > Apps
static void seed() {
  auto has = [](const char* type, const char* which) {
    for (App* a : apps) if (a->type == type && (!which || String(a->cfg["which"] | "") == which)) return true;
    return false;
  };
  if (seedVer < 1) {
    if (!has("sensor", "bat")) addApp("sensor", "Battery", false, "bat");
    if (!has("sensor", "temp")) addApp("sensor", "Temperature", false, "temp");
    if (!has("sensor", "hum")) addApp("sensor", "Humidity", false, "hum");
    if (!has("candle", nullptr)) addApp("candle", "Christmas candle", false);
  }
  if (seedVer < 2) {
    if (!has("scoreboard", nullptr)) addApp("scoreboard", "Scoreboard", false)->inRotation = false;
    if (!has("sandtimer", nullptr)) addApp("sandtimer", "Sand timer", false)->inRotation = false;
  }
  if (seedVer < 3) {
    if (!has("timer", nullptr)) addApp("timer", "Timer", false)->inRotation = false;
    if (!has("stopwatch", nullptr)) addApp("stopwatch", "Stopwatch", false)->inRotation = false;
    if (!has("pomodoro", nullptr)) addApp("pomodoro", "Pomodoro", false)->inRotation = false;
  }
  seedVer = 3;
  saveConfigSoon();
}

void loadConfig() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (p) useFs = LittleFS.begin(true, "/littlefs", 5, p->label);
  JsonDocument d;
  bool ok = false;
  if (useFs && LittleFS.exists("/zeropixel.json")) {
    File f = LittleFS.open("/zeropixel.json", "r");
    ok = !deserializeJson(d, f);
    f.close();
  } else if (!useFs) {
    Preferences pr; pr.begin("zpcfg", true);
    String s = pr.getString("cfg", "");
    pr.end();
    ok = s.length() && !deserializeJson(d, s);
  }
  if (ok) fromJson(d);
  if (apps.empty()) defaults();
  if (seedVer < 3) seed();
  applyRotation();
}

static void saveNow() {
  JsonDocument d;
  { Lock l; toJson(d); }
  if (useFs) {
    File f = LittleFS.open("/zeropixel.json.tmp", "w");
    serializeJson(d, f);
    f.close();
    LittleFS.remove("/zeropixel.json");
    LittleFS.rename("/zeropixel.json.tmp", "/zeropixel.json");
  } else {
    String s; serializeJson(d, s);
    Preferences pr; pr.begin("zpcfg", false); pr.putString("cfg", s); pr.end();
  }
}

bool fsReady() { return useFs; }
size_t fsFree() { return useFs ? LittleFS.totalBytes() - LittleFS.usedBytes() : 0; }

void saveConfigSoon() { saveAt = millis() + 1500; if (!saveAt) saveAt = 1; }
void saveConfigTick() {
  if (saveAt && (int32_t)(millis() - saveAt) >= 0) { saveAt = 0; saveNow(); }
}
