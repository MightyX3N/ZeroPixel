// The screen and the buttons: home, browsing apps and folders, on-clock menus,
// the idle cycle, notifications, transitions and brightness.
#include "zp.h"
#include <FastLED.h>
#include <WiFi.h>
#include <functional>

static CRGB leds[MW * MH];
uint32_t screenFrame[MW * MH];   // physical, as on the LEDs
uint32_t viewFrame[MW * MH];     // logical, as the apps drew it
int viewW = MW, viewH = MH;
String currentAppName;
bool screenOn = true;

std::vector<PushedApp*> pushed;
static std::vector<Notification*> queue;
static Notification* active = nullptr;
static uint32_t activeSince = 0;

static Canvas prevFrame;
static bool lastRaw = false;
static uint32_t transitionAt = 0;
static int transitionDir = 1;
static const uint32_t TRANSITION_MS = 320;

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

// ================================================================== navigation model
enum Kind { K_APP, K_PUSHED, K_FOLDER, K_SETTINGS, K_UPDATE };
struct Item { Kind kind; App* app; PushedApp* p; Folder* f; String key; };

static String openFolder;          // "" = top level
static String selKey;              // what is on screen while browsing
static bool idle = false;          // cycling on its own
static String idleKey;
static uint32_t lastInput = 0, shownAt = 0, wantMs = 0;

static std::vector<Item> listItems(const String& folder) {
  std::vector<Item> out;
  for (App* a : apps) if (a->enabled && !a->hidden && a->folder == folder) out.push_back({K_APP, a, nullptr, nullptr, "a:" + a->id});
  if (folder.length()) return out;
  for (PushedApp* p : pushed) {
    Item it{K_PUSHED, nullptr, p, nullptr, "p:" + p->name};
    if (p->pos >= 0 && p->pos < (int)out.size()) out.insert(out.begin() + p->pos, it); else out.push_back(it);
  }
  for (Folder* f : folders) out.push_back({K_FOLDER, nullptr, nullptr, f, "f:" + f->id});
  if (updateAvailable.length() && !settings.autoUpdate) out.push_back({K_UPDATE, nullptr, nullptr, nullptr, "u:"});
  out.push_back({K_SETTINGS, nullptr, nullptr, nullptr, "s:"});
  return out;
}
static std::vector<Item> cycleItems() {
  std::vector<Item> out;
  for (App* a : apps) if (a->enabled && !a->hidden && a->inRotation) out.push_back({K_APP, a, nullptr, nullptr, "a:" + a->id});
  for (PushedApp* p : pushed) {
    Item it{K_PUSHED, nullptr, p, nullptr, "p:" + p->name};
    if (p->pos >= 0 && p->pos < (int)out.size()) out.insert(out.begin() + p->pos, it); else out.push_back(it);
  }
  if (updateAvailable.length() && !settings.autoUpdate) out.push_back({K_UPDATE, nullptr, nullptr, nullptr, "u:"});
  return out;
}
static int indexOf(const std::vector<Item>& l, const String& key) {
  for (size_t i = 0; i < l.size(); i++) if (l[i].key == key) return i;
  return -1;
}

static void beginTransition(int dir) {
  memcpy(prevFrame.px, viewFrame, sizeof(viewFrame));
  prevFrame.w = viewW; prevFrame.h = viewH; prevFrame.raw = lastRaw;
  transitionAt = settings.transition ? millis() : 0;
  transitionDir = dir;
  shownAt = millis(); wantMs = 0;
}
static void goHome() {
  openFolder = "";
  auto l = listItems("");
  selKey = l.empty() ? "" : l[0].key;
}

// ================================================================== menus
struct MItem {
  String label;
  String icon;
  std::function<String()> value;      // shown next to the label (empty = none)
  std::function<void(int)> change;    // left/right while editing (nullptr = not editable)
  std::function<void()> ok;           // OK action (submenus, back, info)
  bool toggle = false;                // OK flips it at once, no edit mode
  std::function<int()> bar;           // 0..100 bar while editing (optional)
};
struct Menu { std::function<std::vector<MItem>()> build; int sel; };
static std::vector<Menu> menus;
static uint32_t restartSoon = 0;
static bool editing = false;

static MItem backItem() { MItem m; m.label = "BACK"; m.icon = "back"; m.ok = [] { if (!menus.empty()) menus.pop_back(); }; return m; }

static MItem boolItem(const char* label, const char* icon, std::function<bool&()> ref) {
  MItem m; m.label = label; m.icon = icon; m.toggle = true;
  m.value = [ref] { return ref() ? String("ON") : String("OFF"); };
  m.change = [ref](int) { ref() = !ref(); saveConfigSoon(); };
  return m;
}
static MItem choiceItem(const char* label, const char* icon, std::vector<String> names, std::function<int()> get, std::function<void(int)> set) {
  MItem m; m.label = label; m.icon = icon;
  m.value = [names, get] { int i = get(); return i >= 0 && i < (int)names.size() ? names[i] : String("?"); };
  m.change = [names, get, set](int d) { int n = names.size(); set(((get() + d) % n + n) % n); saveConfigSoon(); };
  return m;
}
static MItem numberItem(const char* label, const char* icon, int lo, int hi, int step, const char* unit, std::function<int()> get, std::function<void(int)> set) {
  MItem m; m.label = label; m.icon = icon;
  m.value = [get, unit] { return String(get()) + unit; };
  m.change = [lo, hi, step, get, set](int d) { set(constrain(get() + d * step, lo, hi)); saveConfigSoon(); };
  m.bar = [lo, hi, get] { return (get() - lo) * 100 / max(1, hi - lo); };
  return m;
}
// settings stored in an app's own JSON config
static MItem cfgBool(App* a, const char* label, const char* icon, const char* key, bool def) {
  MItem m; m.label = label; m.icon = icon; m.toggle = true;
  m.value = [a, key, def] { return (a->cfg[key] | def) ? String("ON") : String("OFF"); };
  m.change = [a, key, def](int) { a->cfg[key] = !(a->cfg[key] | def); a->lastFetch = 0; saveConfigSoon(); };
  return m;
}
static MItem cfgChoice(App* a, const char* label, const char* icon, const char* key, std::vector<std::pair<String, String>> opts) {
  MItem m; m.label = label; m.icon = icon;
  auto idx = [a, key, opts] { String v = a->cfg[key] | ""; for (size_t i = 0; i < opts.size(); i++) if (opts[i].first == v) return (int)i; return 0; };
  m.value = [opts, idx] { return opts[idx()].second; };
  m.change = [a, key, opts, idx](int d) { int n = opts.size(); a->cfg[key] = opts[((idx() + d) % n + n) % n].first; a->lastFetch = 0; saveConfigSoon(); };
  return m;
}

static const char* typeIcon(App* a) {
  const String& t = a->type;
  if (t == "clock") return "clock";
  if (t == "date") return "calendar";
  if (t == "weather") return "partly";
  if (t == "countdown") return "hourglass";
  if (t == "http") return "globe";
  if (t == "minecraft") return "block";
  if (t == "source") return "gamepad";
  if (t == "candle") return "candle";
  if (t == "scoreboard") return "score";
  if (t == "sandtimer") return "hourglass";
  if (t == "timer") return "hourglass";
  if (t == "stopwatch") return "clock";
  if (t == "pomodoro") return "clock";
  if (t == "pixelart") return "heart";
  if (t == "text") return "bell";
  if (t == "sensor") { String w = a->cfg["which"] | "temp"; return w == "bat" ? "battery" : w == "hum" ? "drop" : "thermo"; }
  return "gear";
}
static String upper(String s) { s.toUpperCase(); return s; }

static std::vector<MItem> appMenu(App* a) {
  std::vector<MItem> v;
  const String& t = a->type;
  if (t == "clock") {
    v.push_back(cfgChoice(a, "STYLE", "clock", "style", {{"big", "BIG"}, {"classic", "CLASSIC"}, {"seconds", "SEC"}, {"calendar", "CAL"}}));
    v.push_back(cfgBool(a, "24H", "clock", "h24", true));
    v.push_back(cfgBool(a, "BLINK", "clock", "blink", true));
    v.push_back(cfgBool(a, "WEEK", "calendar", "weekday", true));
  } else if (t == "date") {
    v.push_back(cfgChoice(a, "FORMAT", "calendar", "format", {{"dmon", "3 DEC"}, {"dm", "03.12"}, {"md", "12/03"}, {"wd", "THU 03"}, {"iso", "ISO"}}));
    v.push_back(cfgBool(a, "ICON", "calendar", "showIcon", true));
  } else if (t == "weather") {
    v.push_back(cfgChoice(a, "UNIT", "thermo", "unit", {{"celsius", "°C"}, {"fahrenheit", "°F"}}));
  } else if (t == "candle") {
    v.push_back(cfgChoice(a, "BURN", "candle", "mode", {{"step", "DAILY"}, {"smooth", "SLOW"}}));
    v.push_back(cfgBool(a, "NUMBER", "candle", "showNumber", true));
    v.push_back(cfgBool(a, "PINE", "candle", "pine", true));
  } else if (t == "sensor") {
    v.push_back(cfgChoice(a, "SHOW", "thermo", "which", {{"temp", "TEMP"}, {"hum", "HUM"}, {"bat", "BATT"}}));
  } else if (t == "minecraft") {
    v.push_back(cfgBool(a, "MAX", "block", "showMax", true));
    v.push_back(cfgBool(a, "HIDE OFF", "block", "hideOffline", false));
  } else if (t == "source") {
    v.push_back(cfgBool(a, "MAP", "gamepad", "showMap", false));
    v.push_back(cfgBool(a, "BOTS", "gamepad", "countBots", false));
    v.push_back(cfgBool(a, "HIDE OFF", "gamepad", "hideOffline", false));
  } else if (t == "http") {
    v.push_back(cfgBool(a, "ROUND", "globe", "round", true));
  }
  String id = a->id;
  MItem cyc; cyc.label = "CYCLE"; cyc.icon = "rotate"; cyc.toggle = true;
  cyc.value = [id] { for (App* x : apps) if (x->id == id) return x->inRotation ? String("ON") : String("OFF"); return String(""); };
  cyc.change = [id](int) { for (App* x : apps) if (x->id == id) x->inRotation = !x->inRotation; saveConfigSoon(); };
  v.push_back(cyc);
  v.push_back(backItem());
  return v;
}

static std::vector<MItem> appsMenu() {
  std::vector<MItem> v;
  for (App* a : apps) {
    String id = a->id;
    MItem m; m.label = upper(a->name); m.icon = typeIcon(a); m.toggle = true;
    m.value = [id] { for (App* x : apps) if (x->id == id) return x->enabled ? String("ON") : String("OFF"); return String(""); };
    m.change = [id](int) { for (App* x : apps) if (x->id == id) { x->enabled = !x->enabled; x->lastFetch = 0; } saveConfigSoon(); };
    v.push_back(m);
  }
  v.push_back(backItem());
  return v;
}

static String hhmm(int h, int m) { char b[6]; snprintf(b, sizeof(b), "%02d:%02d", h, m); return b; }

static std::vector<MItem> alarmMenu(int i) {
  std::vector<MItem> v;
  if (i >= (int)settings.alarms.size()) { v.push_back(backItem()); return v; }
  v.push_back(boolItem("ON", "bell", [i]() -> bool& { return settings.alarms[i].on; }));
  v.push_back(numberItem("HOUR", "clock", 0, 23, 1, "", [i] { return (int)settings.alarms[i].h; }, [i](int x) { settings.alarms[i].h = x; }));
  v.push_back(numberItem("MIN", "clock", 0, 55, 5, "", [i] { return (int)settings.alarms[i].m; }, [i](int x) { settings.alarms[i].m = x; }));
  v.push_back(choiceItem("SOUND", "music", {"RISE", "CHIME", "BEEP", "ALERT"},
    [i] { String s = settings.alarms[i].sound; return s == "chime" ? 1 : s == "beep" ? 2 : s == "alert" ? 3 : 0; },
    [i](int x) { const char* n[] = {"rise", "chime", "beep", "alert"}; settings.alarms[i].sound = n[x]; playRtttl(n[x]); }));
  v.push_back(choiceItem("DAYS", "calendar", {"EVERY DAY", "MON-FRI", "WEEKEND", "CUSTOM"},
    [i] { uint8_t d = settings.alarms[i].days; return d == 0x7F ? 0 : d == 0x1F ? 1 : d == 0x60 ? 2 : 3; },
    [i](int x) { if (x == 0) settings.alarms[i].days = 0x7F; else if (x == 1) settings.alarms[i].days = 0x1F; else if (x == 2) settings.alarms[i].days = 0x60; }));
  MItem del; del.label = "DELETE"; del.icon = "cross";
  del.ok = [i] { if (i < (int)settings.alarms.size()) settings.alarms.erase(settings.alarms.begin() + i); saveConfigSoon(); if (!menus.empty()) menus.pop_back(); };
  v.push_back(del);
  v.push_back(backItem());
  return v;
}

static std::vector<MItem> alarmsMenu() {
  std::vector<MItem> v;
  for (size_t i = 0; i < settings.alarms.size(); i++) {
    MItem m; m.label = hhmm(settings.alarms[i].h, settings.alarms[i].m); m.icon = "bell";
    m.value = [i] { return i < settings.alarms.size() && settings.alarms[i].on ? String("ON") : String("OFF"); };
    m.ok = [i] { menus.push_back({[i] { return alarmMenu(i); }, 0}); };
    v.push_back(m);
  }
  if (settings.alarms.size() < 8) {
    MItem add; add.label = "ADD"; add.icon = "bell";
    add.ok = [] { settings.alarms.push_back(Alarm()); saveConfigSoon(); int i = settings.alarms.size() - 1; menus.push_back({[i] { return alarmMenu(i); }, 0}); };
    v.push_back(add);
  }
  v.push_back(numberItem("SNOOZE", "hourglass", 1, 30, 1, "M", [] { return (int)settings.snoozeMin; }, [](int x) { settings.snoozeMin = x; }));
  v.push_back(backItem());
  return v;
}

static std::vector<MItem> nightMenu() {
  std::vector<MItem> v;
  v.push_back(boolItem("ON", "moon", []() -> bool& { return settings.night.on; }));
  MItem from = numberItem("FROM", "moon", 0, 1410, 30, "", [] { return (int)settings.night.start; }, [](int x) { settings.night.start = x; });
  from.value = [] { return hhmm(settings.night.start / 60, settings.night.start % 60); };
  v.push_back(from);
  MItem to = numberItem("TO", "sun", 0, 1410, 30, "", [] { return (int)settings.night.end; }, [](int x) { settings.night.end = x; });
  to.value = [] { return hhmm(settings.night.end / 60, settings.night.end % 60); };
  v.push_back(to);
  v.push_back(choiceItem("STYLE", "moon", {"DIM", "RED", "OFF"}, [] { return (int)settings.night.style; }, [](int x) { settings.night.style = x; }));
  v.push_back(numberItem("BRIGHT", "sun", 1, 80, 1, "", [] { return (int)settings.night.bri; }, [](int x) { settings.night.bri = x; }));
  v.push_back(backItem());
  return v;
}

static std::vector<MItem> settingsMenu() {
  std::vector<MItem> v;
  MItem bri = numberItem("BRIGHT", "sun", 2, 255, 13, "", [] { return (int)settings.brightness; }, [](int x) { settings.brightness = x; });
  bri.value = [] { return String(settings.brightness * 100 / 255) + "%"; };
  v.push_back(bri);
  v.push_back(boolItem("AUTO", "partly", []() -> bool& { return settings.autoBrightness; }));
  v.push_back(choiceItem("TURN", "rotate", {"HORIZ", "VERT L", "VERT R", "FLIP"}, [] { return (int)settings.rotation; },
                         [](int x) { settings.rotation = x; applyRotation(); }));
  v.push_back(choiceItem("EFFECT", "play", {"NONE", "SLIDE", "FADE"}, [] { return (int)settings.transition; }, [](int x) { settings.transition = x; }));
  v.push_back(boolItem("SOUND", "music", []() -> bool& { return settings.sound; }));
  v.push_back(boolItem("CYCLE", "rotate", []() -> bool& { return settings.autoSwitch; }));
  v.push_back(numberItem("IDLE", "hourglass", 10, 600, 10, "S", [] { return (int)settings.idleSeconds; }, [](int x) { settings.idleSeconds = x; }));
  v.push_back(numberItem("EACH", "hourglass", 3, 60, 1, "S", [] { return (int)settings.appSeconds; }, [](int x) { settings.appSeconds = x; }));
  MItem am; am.label = "APPS"; am.icon = "folder"; am.ok = [] { menus.push_back({appsMenu, 0}); };
  v.push_back(am);
  MItem al; al.label = "ALARMS"; al.icon = "bell"; al.ok = [] { menus.push_back({alarmsMenu, 0}); };
  al.value = [] { int n = 0; for (auto& a : settings.alarms) n += a.on; return n ? String(n) : String(""); };
  v.push_back(al);
  MItem nm; nm.label = "NIGHT"; nm.icon = "moon"; nm.ok = [] { menus.push_back({nightMenu, 0}); };
  nm.value = [] { return settings.night.on ? String("ON") : String("OFF"); };
  v.push_back(nm);
  MItem bt; bt.label = "IPHONE"; bt.icon = "bell"; bt.toggle = true;
  bt.value = [] { return settings.ble ? String("ON") : String("OFF"); };
  bt.change = [](int) { settings.ble = !settings.ble; saveConfigSoon(); showMessage("RESTARTING", 0x3D9BFF, 3000); restartSoon = millis() + 2500; };
  v.push_back(bt);
  v.push_back(boolItem("AUTO UPD", "update", []() -> bool& { return settings.autoUpdate; }));
  MItem upd; upd.label = "UPDATE"; upd.icon = "update";
  upd.value = [] { return updateAvailable.length() ? updateAvailable : String("CHECK"); };
  upd.ok = [] {
    if (updateAvailable.length()) { requestUpdateInstall(); showMessage("UPDATING", 0x3D9BFF, 4000); }
    else { requestUpdateCheck(); showMessage("CHECKING", 0x8790A3, 3000); }
  };
  v.push_back(upd);
  MItem info; info.label = "INFO"; info.icon = "globe";
  info.ok = [] { showMessage(WiFi.localIP().toString() + "  V" ZP_VERSION, 0x3EE0A1, 9000); };
  v.push_back(info);
  v.push_back(backItem());
  return v;
}

static App* findApp(const String& id) { for (App* a : apps) if (a->id == id) return a; return nullptr; }

// Hold OK while playing a scoreboard / sand timer
static std::vector<MItem> playMenu(App* a) {
  std::vector<MItem> v;
  MItem res; res.label = "RESUME"; res.icon = "play"; res.ok = [] { if (!menus.empty()) menus.pop_back(); };
  v.push_back(res);
  if (a->type == "scoreboard") {
    v.push_back(numberItem("PLAYERS", "score", 2, 4, 1, "", [a] { return constrain(a->cfg["players"] | 2, 2, 4); },
                           [a](int x) { a->cfg["players"] = x; a->sel = 0; }));
    MItem rs; rs.label = "RESET"; rs.icon = "back"; rs.ok = [a] { resetScores(a); menus.clear(); showMessage("0 : 0", 0x3EE0A1, 1000); };
    v.push_back(rs);
  } else if (a->type == "sandtimer") {
    v.push_back(numberItem("TIME", "hourglass", 1, 90, 1, "M", [a] { return (int)(a->cfg["minutes"] | 5.0f); },
                           [a](int x) { a->cfg["minutes"] = x; a->elapsedMs = 0; a->running = false; a->finishedAt = 0; }));
    v.push_back(cfgBool(a, "SOUND", "music", "sound", true));
  } else if (a->type == "timer") {
    v.push_back(numberItem("MINUTES", "hourglass", 1, 360, 1, "M", [a] { return max(1, (int)(a->cfg["seconds"] | 300) / 60); },
                           [a](int x) { a->cfg["seconds"] = x * 60; a->running = false; a->elapsedMs = 0; }));
    v.push_back(cfgBool(a, "SOUND", "music", "sound", true));
  } else if (a->type == "pomodoro") {
    v.push_back(numberItem("FOCUS", "clock", 5, 90, 5, "M", [a] { return (int)(a->cfg["work"] | 25); }, [a](int x) { a->cfg["work"] = x; }));
    v.push_back(numberItem("BREAK", "clock", 1, 30, 1, "M", [a] { return (int)(a->cfg["short"] | 5); }, [a](int x) { a->cfg["short"] = x; }));
    v.push_back(numberItem("LONG", "clock", 5, 45, 5, "M", [a] { return (int)(a->cfg["long"] | 15); }, [a](int x) { a->cfg["long"] = x; }));
    v.push_back(numberItem("ROUNDS", "rotate", 2, 8, 1, "", [a] { return (int)(a->cfg["rounds"] | 4); }, [a](int x) { a->cfg["rounds"] = x; }));
    v.push_back(cfgBool(a, "SOUND", "music", "sound", true));
  }
  String id = a->id;
  MItem cyc; cyc.label = "CYCLE"; cyc.icon = "rotate"; cyc.toggle = true;
  cyc.value = [id] { App* x = findApp(id); return x && x->inRotation ? String("ON") : String("OFF"); };
  cyc.change = [id](int) { App* x = findApp(id); if (x) x->inRotation = !x->inRotation; saveConfigSoon(); };
  v.push_back(cyc);
  MItem ex; ex.label = "EXIT"; ex.icon = "back"; ex.ok = [] { menus.clear(); playingAppId = ""; };
  v.push_back(ex);
  return v;
}

static void openItem(const Item& it) {
  if (it.kind == K_APP && isPlayApp(it.app)) { playingAppId = it.app->id; editing = false; beginTransition(1); return; }
  if (it.kind == K_FOLDER) { openFolder = it.f->id; auto l = listItems(openFolder); selKey = l.empty() ? "" : l[0].key; beginTransition(1); return; }
  if (it.kind == K_SETTINGS) { menus.push_back({settingsMenu, 0}); editing = false; beginTransition(1); return; }
  if (it.kind == K_APP) { App* a = it.app; menus.push_back({[a] { return appMenu(a); }, 0}); editing = false; beginTransition(1); return; }
  if (it.kind == K_UPDATE) {
    menus.push_back({[] {
      std::vector<MItem> v;
      MItem go; go.label = "INSTALL"; go.icon = "update"; go.value = [] { return updateAvailable; };
      go.ok = [] { menus.clear(); requestUpdateInstall(); showMessage("UPDATING", 0x3D9BFF, 4000); };
      v.push_back(go);
      v.push_back(backItem());
      return v;
    }, 0});
    editing = false; beginTransition(1); return;
  }
  showMessage("NO SETTINGS", 0x8790A3, 1500);
}

// ================================================================== input
// ev: 0 left, 1 right, 2 ok, 3 ok held, 4 ok double press
void buttonEvent(int ev) {
  Lock l;
  lastInput = millis();
  if (ringButton(ev)) return;
  if (nightActive()) { nightWake(); return; }
  if (ev == 4) { showMessage(WiFi.localIP().toString(), 0x3EE0A1, 6000); return; }
  if (messageUntil && (int32_t)(millis() - messageUntil) < 0) { messageUntil = 0; return; }
  if (!screenOn) { screenOn = true; return; }
  if (active) { if (ev >= 2) { delete active; active = nullptr; } return; }
  if (idle) { idle = false; goHome(); beginTransition(1); return; }

  if (playingAppId.length() && menus.empty()) {
    App* a = findApp(playingAppId);
    if (!a || !a->enabled) playingAppId = "";
    else {
      if (ev <= 2) playInput(a, ev);
      else if (ev == 3) { String id = a->id; menus.push_back({[id] { App* x = findApp(id); return x ? playMenu(x) : std::vector<MItem>{}; }, 0}); editing = false; }
      return;
    }
  }

  if (!menus.empty()) {
    Menu& m = menus.back();
    auto items = m.build();
    if (items.empty()) { menus.pop_back(); return; }
    m.sel = constrain(m.sel, 0, (int)items.size() - 1);
    MItem& it = items[m.sel];
    if (editing) {
      if (ev == 0 && it.change) it.change(-1);
      else if (ev == 1 && it.change) it.change(1);
      else if (ev >= 2) editing = false;
      return;
    }
    if (ev == 0 || ev == 1) { m.sel = (m.sel + (ev ? 1 : -1) + items.size()) % items.size(); beginTransition(ev ? 1 : -1); return; }
    if (ev == 3) { menus.pop_back(); beginTransition(-1); return; }
    if (ev == 2) {
      if (it.ok) { size_t depth = menus.size(); it.ok(); if (menus.size() != depth) beginTransition(menus.size() > depth ? 1 : -1); }
      else if (it.toggle && it.change) it.change(1);
      else if (it.change) editing = true;
    }
    return;
  }

  auto list = listItems(openFolder);
  if (list.empty()) { if (openFolder.length()) goHome(); return; }
  int i = indexOf(list, selKey); if (i < 0) i = 0;
  if (ev == 0 || ev == 1) { i = (i + (ev ? 1 : -1) + list.size()) % list.size(); selKey = list[i].key; beginTransition(ev ? 1 : -1); return; }
  if (ev == 2) { openItem(list[i]); return; }
  if (ev == 3) {
    if (openFolder.length()) { String f = "f:" + openFolder; openFolder = ""; selKey = f; beginTransition(-1); }
    else screenOn = false;
  }
}

void nextApp(int dir) { buttonEvent(dir > 0 ? 1 : 0); }

bool switchTo(const String& name) {
  Lock l;
  std::vector<String> where{""};
  for (Folder* f : folders) where.push_back(f->id);
  for (const String& f : where) {
    for (auto& it : listItems(f)) {
      if (it.key == name || (it.app && (it.app->id == name || it.app->name == name)) || (it.p && it.p->name == name)) {
        menus.clear(); editing = false; idle = false; playingAppId = ""; openFolder = f; selKey = it.key; lastInput = millis(); beginTransition(1);
        return true;
      }
    }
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

static bool repeatPlay() {
  if (!playingAppId.length() || !menus.empty()) return false;
  App* a = findApp(playingAppId);
  return a && playRepeats(a);
}
// ---- buttons: debounce, hold, double press, auto-repeat for left/right while editing ----
struct Btn { int pin; bool down = false; uint32_t since = 0, lastRepeat = 0, lastUp = 0; bool held = false; int clicks = 0; explicit Btn(int p) : pin(p) {} };
static Btn bL(PIN_BTN_LEFT), bR(PIN_BTN_RIGHT), bM(PIN_BTN_MIDDLE);
static void pollSide(Btn& b, int ev) {
  bool d = digitalRead(b.pin) == LOW;
  uint32_t now = millis();
  if (d && !b.down) { b.down = true; b.since = now; b.lastRepeat = now; if (settings.sound) playRtttl("click"); buttonEvent(ev); }
  else if (!d && b.down) b.down = false;
  else if (d && (editing || repeatPlay()) && now - b.since > 450 && now - b.lastRepeat > 110) { b.lastRepeat = now; buttonEvent(ev); }
}
static void pollMiddle(Btn& b) {
  bool d = digitalRead(b.pin) == LOW;
  uint32_t now = millis();
  if (d && !b.down) { b.down = true; b.since = now; b.held = false; }
  else if (!d && b.down) {
    b.down = false;
    if (!b.held && now - b.since > 25) { b.clicks++; b.lastUp = now; }
  }
  if (d && !b.held && now - b.since > 700) { b.held = true; b.clicks = 0; buttonEvent(3); }
  if (b.clicks >= 2) { b.clicks = 0; buttonEvent(4); }
  else if (b.clicks == 1 && !b.down && now - b.lastUp > 260) { b.clicks = 0; if (settings.sound) playRtttl("click"); buttonEvent(2); }
}

// ---- brightness ----
static int briOverride = -1;
static uint8_t currentBrightness() {
  if (briOverride >= 0) return briOverride;
  if (!settings.autoBrightness) return settings.brightness;
  static float smooth = -1;
  ldrRaw = analogRead(PIN_LDR);
  float lvl = ldrRaw / 4095.0f;
  smooth = smooth < 0 ? lvl : smooth * 0.97f + lvl * 0.03f;
  float b = 4 + (settings.brightness - 4) * powf(smooth, 0.6f);  // the brightness setting is the ceiling
  return constrain((int)b, 2, 255);
}

// ---- output ----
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

// ---- tiles and menu items ----
static void tile(Canvas& c, const char* icon, const String& text, uint32_t color, uint32_t shown, uint32_t& want) {
  Paint p; p.a = color;
  if (vertical()) { vText(c, findIcon(icon), text, p, shown, want); return; }
  int tw = textWidth(text);
  if (tw <= MW - 9) drawTextCenter(c, text, 1, p, 0, 9, MW);
  else { int cycle = (MW - 9) + tw + 4; drawText(c, text, MW - (int)(shown / 55) % cycle, 1, p); want = cycle * 55 + 300; c.rect(0, 0, 9, MH, 0); }
  c.icon(findIcon(icon));
}

// Settings pages are always laid out horizontally (along the long side), also when the clock stands up.
static void horizontalCanvas(Canvas& c) {
  c.w = MW; c.h = MH;
  c.raw = settings.rotation == 1 || settings.rotation == 2;  // standing: draw along the LEDs as they are
}

static void drawMenuItem(Canvas& c, MItem& it, uint32_t shown, uint32_t& want) {
  const uint32_t ACCENT = 0x3EE0A1;
  String val = it.value ? it.value() : "";
  bool tall = c.h > c.w;
  if (editing) {  // the value, with blinking markers and a bar for numbers
    Paint p; p.a = ACCENT;
    bool blinkOn = (millis() / 400) % 2;
    if (tall) {
      c.icon(findIcon(it.icon), 0, 0);
      drawTextCenter(c, val, 12, p);
      if (blinkOn) { c.set(3, 10, ACCENT); c.set(4, 10, ACCENT); c.set(3, 18, ACCENT); c.set(4, 18, ACCENT); }
      if (it.bar) { int b = it.bar(); for (int i = 0; i < 10; i++) c.hline(2, 30 - i, 4, i < b / 10 ? ACCENT : 0x1A2A24); }
      return;
    }
    c.icon(findIcon(it.icon));
    drawTextCenter(c, val, it.bar ? 0 : 1, p, 0, 9, MW);
    if (blinkOn) { c.set(9, 3, ACCENT); c.set(31, 3, ACCENT); }
    if (it.bar) { c.hline(10, 7, 21, 0x1A2A24); c.hline(10, 7, 21 * it.bar() / 100, ACCENT); }
    return;
  }
  Paint pl; pl.a = 0xFFFFFF;
  Paint pv; pv.a = val == "OFF" ? 0xFF4D5E : ACCENT;
  if (tall) {
    vText(c, findIcon(it.icon), it.label, pl, shown, want);
    if (val.length()) { c.rect(0, 25, 8, 7, 0); drawTextCenter(c, val, 26, pv); }
    return;
  }
  String all = val.length() ? it.label + " " + val : it.label;
  int tw = textWidth(all);
  int x;
  if (tw <= MW - 9) x = 9 + (MW - 9 - tw) / 2;
  else { int cycle = (MW - 9) + tw + 4; x = MW - (int)(shown / 55) % cycle; want = cycle * 55 + 300; }
  int lw = drawText(c, it.label, x, 1, pl);
  if (val.length()) drawText(c, val, x + lw + 4, 1, pv);
  c.rect(0, 0, 9, MH, 0);
  c.icon(findIcon(it.icon));
}

static void renderItem(const Item& it, Canvas& c, uint32_t shown, uint32_t& want) {
  switch (it.kind) {
    case K_APP: renderApp(it.app, c, shown, want); currentAppName = it.app->name; break;
    case K_PUSHED: renderPushed(it.p, c, shown, want); currentAppName = it.p->name; break;
    case K_FOLDER: tile(c, it.f->icon.length() ? it.f->icon.c_str() : "folder", upper(it.f->name), 0xFFC400, shown, want); currentAppName = it.f->name; break;
    case K_SETTINGS: tile(c, "gear", "SETTINGS", 0xC9D3DE, shown, want); currentAppName = "Settings"; break;
    case K_UPDATE: tile(c, "update", "UPDATE " + updateAvailable, 0x2BD96B, shown, want); currentAppName = "Update"; break;
  }
}

// ================================================================== frame
void displayLoop() {
  static uint32_t lastFrame = 0;
  if (restartSoon && (int32_t)(millis() - restartSoon) > 0) { saveConfigTick(); delay(1700); saveConfigTick(); ESP.restart(); }
  pollSide(bL, 0); pollSide(bR, 1); pollMiddle(bM);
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
  briOverride = -1;
  if (ringing()) { Lock l; drawRinging(c); push(c); return; }
  if (messageUntil && (int32_t)(millis() - messageUntil) < 0) {
    Paint p; p.a = messageColor;
    horizontalCanvas(c);
    int tw = textWidth(message);
    if (tw <= MW) drawTextCenter(c, message, 1, p);
    else drawText(c, message, MW - (int)((millis() - messageAt) / 55) % (MW + tw + 4), 1, p);
    push(c); return;
  }

  Lock l;
  // notifications go over everything
  if (!active && !queue.empty()) {
    active = queue.front(); queue.erase(queue.begin());
    activeSince = millis();
    if (active->wakeup && !screenOn) screenOn = true;
    if (active->rtttl.length() && settings.sound) playRtttl(active->rtttl);
  }
  if (active) {
    Paint p; p.a = active->color; p.mode = active->rainbow ? 2 : 0; p.shift = (millis() - activeSince) / 60;
    uint32_t shown = millis() - activeSince, want = 0;
    int x0 = active->hasIcon ? 9 : 0, tw = textWidth(active->text);
    if (vertical()) vText(c, active->hasIcon ? active->icon : nullptr, active->text, p, shown, want, active->progress);
    else {
      if (tw <= MW - x0) drawTextCenter(c, active->text, 1, p, 0, x0, MW);
      else {
        int cycle = (MW - x0) + tw + 4;
        drawText(c, active->text, MW - (int)(shown / 55) % cycle, 1, p);
        want = cycle * 55 + 300;
        if (active->hasIcon) c.rect(0, 0, 9, MH, 0);
      }
      if (active->hasIcon) c.icon(active->icon);
      if (active->progress >= 0) { c.hline(x0, 7, MW - x0, 0x222222); c.hline(x0, 7, (MW - x0) * active->progress / 100, 0x2BD96B); }
    }
    push(c);
    if (!active->hold && shown > max(active->durationMs, want)) { delete active; active = nullptr; }
    return;
  }

  // night mode: only the clock, dimmed (or red), or nothing at all
  if (nightActive()) {
    if (settings.night.style == 2) { briOverride = 0; push(c); return; }
    App* clk = nullptr;
    for (App* a : apps) if (a->type == "clock") { clk = a; break; }
    if (!clk && !apps.empty()) clk = apps[0];
    uint32_t w = 0;
    if (clk) renderApp(clk, c, 0, w);
    if (settings.night.style == 1)
      for (int i = 0; i < MW * MH; i++) { uint32_t v = c.px[i]; if (v) { uint8_t m = max((v >> 16) & 255, max((v >> 8) & 255, v & 255)); c.px[i] = (uint32_t)m << 16; } }
    briOverride = settings.night.bri;
    push(c); return;
  }

  // pushed apps expire when their sender stops updating them
  for (size_t i = 0; i < pushed.size();) {
    if (pushed[i]->expires && (int32_t)(millis() - pushed[i]->expires) > 0) { delete pushed[i]; pushed.erase(pushed.begin() + i); }
    else i++;
  }

  uint32_t now = millis();
  // nobody touched it: close menus/folders after a while, then start cycling after the idle delay
  bool playing = playingAppId.length() > 0;
  if (!idle && !playing && (menus.size() || openFolder.length()) && now - lastInput > max<uint32_t>(60000, settings.idleSeconds * 1000UL)) {
    menus.clear(); editing = false; goHome(); beginTransition(-1);
  }
  if (!idle && !playing && settings.autoSwitch && menus.empty() && !openFolder.length() && now - lastInput > settings.idleSeconds * 1000UL) {
    if (cycleItems().size() > 1) { idle = true; idleKey = selKey; }
  }

  uint32_t shown = now - shownAt, want = 0;
  if (!menus.empty()) {
    Menu& m = menus.back();
    auto items = m.build();
    if (items.empty()) menus.pop_back();
    else {
      m.sel = constrain(m.sel, 0, (int)items.size() - 1);
      horizontalCanvas(c);
      drawMenuItem(c, items[m.sel], shown, want);
      currentAppName = "Menu";
    }
  } else if (playing) {
    App* a = findApp(playingAppId);
    if (a) { renderApp(a, c, shown, want); currentAppName = a->name; } else playingAppId = "";
  } else if (idle) {
    auto cyc = cycleItems();
    if (cyc.empty()) { idle = false; goHome(); }
    else {
      int i = indexOf(cyc, idleKey);
      if (i < 0) { i = 0; idleKey = cyc[0].key; shownAt = now; shown = 0; }
      uint16_t d = cyc[i].app ? cyc[i].app->duration : cyc[i].p ? cyc[i].p->duration : 0;
      uint32_t dur = (d ? d : settings.appSeconds) * 1000UL;
      if (shown > max(dur, wantMs) && !transitionAt) {
        i = (i + 1) % cyc.size(); idleKey = cyc[i].key; beginTransition(1); shown = 0;
      }
      renderItem(cyc[i], c, shown, want);
    }
  }
  if (menus.empty() && !idle && !playingAppId.length()) {
    auto list = listItems(openFolder);
    if (list.empty()) {
      if (openFolder.length()) goHome();
      Paint p; p.a = 0x5B6377;
      if (vertical()) { drawTextCenter(c, "NO", 10, p); drawTextCenter(c, "APP", 17, p); } else drawTextCenter(c, "NO APPS", 1, p);
    } else {
      int i = indexOf(list, selKey);
      if (i < 0) { i = 0; selKey = list[0].key; }
      renderItem(list[i], c, shown, want);
      if (openFolder.length()) { if (vertical()) c.hline(0, c.h - 1, 2, 0xFFC400); else c.set(MW - 1, 0, 0xFFC400); }  // inside a folder
    }
  }
  wantMs = want;

  if (transitionAt) {
    uint32_t t = millis() - transitionAt;
    if (t >= TRANSITION_MS) transitionAt = 0;
    else if (prevFrame.w == c.w && prevFrame.raw == c.raw) {
      float f = t / (float)TRANSITION_MS;
      f = f * f * (3 - 2 * f);
      Canvas out; out.clear(); out.raw = c.raw; out.w = c.w; out.h = c.h;
      if (settings.transition == 2) {
        for (int i = 0; i < MW * MH; i++) out.px[i] = mixColor(prevFrame.px[i], c.px[i], f);
      } else if (c.w >= c.h) {
        int off = (int)(f * c.w);
        for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
          if (transitionDir > 0) { int sx = x + off; out.px[y * c.w + x] = sx < c.w ? prevFrame.px[y * c.w + sx] : c.px[y * c.w + sx - c.w]; }
          else { int sx = x - off; out.px[y * c.w + x] = sx >= 0 ? prevFrame.px[y * c.w + sx] : c.px[y * c.w + sx + c.w]; }
        }
      } else {  // vertical: slide up / down
        int off = (int)(f * c.h);
        for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
          if (transitionDir > 0) { int sy = y + off; out.px[y * c.w + x] = sy < c.h ? prevFrame.px[sy * c.w + x] : c.px[(sy - c.h) * c.w + x]; }
          else { int sy = y - off; out.px[y * c.w + x] = sy >= 0 ? prevFrame.px[sy * c.w + x] : c.px[(sy + c.h) * c.w + x]; }
        }
      }
      push(out); return;
    }
  }
  push(c);
}
