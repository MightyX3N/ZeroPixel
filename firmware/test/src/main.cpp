// ZeroPixel test firmware for the Ulanzi TC001.
// Shows that it runs, joins Wi-Fi (reusing the clock's saved network when it can),
// and has its own Wi-Fi updater at http://<clock-ip>/update for the next firmware.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <FastLED.h>

#define MATRIX_PIN 32
#define BUZZER_PIN 15
#define MW 32
#define MH 8

CRGB leds[MW * MH];
WebServer server(80);
Preferences prefs;
String scrollText;
CRGB scrollColor = CRGB::White;
int scrollX = MW;
uint32_t lastStep = 0;
bool updating = false;

// TC001 wiring: rows, zigzag, starting top-left.
static inline uint16_t XY(int x, int y) { return (y & 1) ? y * MW + (MW - 1 - x) : y * MW + x; }
void px(int x, int y, CRGB c) { if (x >= 0 && x < MW && y >= 0 && y < MH) leds[XY(x, y)] = c; }

// 3x5 font: 5 rows, 3 bits each (bit 2 = left column).
struct Glyph { char c; uint8_t r[5]; };
const Glyph FONT[] = {
  {'0',{7,5,5,5,7}},{'1',{2,6,2,2,7}},{'2',{7,1,7,4,7}},{'3',{7,1,3,1,7}},{'4',{5,5,7,1,1}},
  {'5',{7,4,7,1,7}},{'6',{7,4,7,5,7}},{'7',{7,1,1,2,2}},{'8',{7,5,7,5,7}},{'9',{7,5,7,1,7}},
  {'A',{2,5,7,5,5}},{'B',{6,5,6,5,6}},{'C',{3,4,4,4,3}},{'D',{6,5,5,5,6}},{'E',{7,4,6,4,7}},
  {'F',{7,4,6,4,4}},{'G',{3,4,5,5,3}},{'H',{5,5,7,5,5}},{'I',{7,2,2,2,7}},{'K',{5,5,6,5,5}},
  {'L',{4,4,4,4,7}},{'N',{6,5,5,5,5}},{'O',{2,5,5,5,2}},{'P',{6,5,6,4,4}},{'R',{6,5,6,5,5}},
  {'S',{3,4,2,1,6}},{'T',{7,2,2,2,2}},{'U',{5,5,5,5,7}},{'X',{5,5,2,5,5}},{'Z',{7,1,2,4,7}},
  {'.',{0,0,0,0,2}},{':',{0,2,0,2,0}},{'-',{0,0,7,0,0}},{'%',{5,1,2,4,5}},{' ',{0,0,0,0,0}},
};
const Glyph* glyph(char c) {
  if (c >= 'a' && c <= 'z') c -= 32;
  for (auto& g : FONT) if (g.c == c) return &g;
  return &FONT[sizeof(FONT) / sizeof(Glyph) - 1];
}
int drawText(const String& s, int x, int y, CRGB col) {
  for (char c : s) {
    const Glyph* g = glyph(c);
    for (int r = 0; r < 5; r++) for (int b = 0; b < 3; b++) if (g->r[r] & (4 >> b)) px(x + b, y + r, col);
    x += 4;
  }
  return x;
}
int textWidth(const String& s) { return s.length() * 4 - 1; }

void showStatic(const String& s, CRGB col) {
  scrollText = "";
  FastLED.clear();
  drawText(s, (MW - textWidth(s)) / 2, 1, col);
  FastLED.show();
}
void showScroll(const String& s, CRGB col) { scrollText = s; scrollColor = col; scrollX = MW; }

const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta name=viewport content="width=device-width,initial-scale=1">
<title>ZeroPixel test</title><style>body{font-family:system-ui,sans-serif;background:#0a0c10;color:#e7eaf0;max-width:460px;margin:30px auto;padding:0 16px}
.c{background:#11141b;border:1px solid #222837;border-radius:14px;padding:18px;margin:14px 0}input{width:100%;box-sizing:border-box;padding:9px;margin:5px 0 10px;
border-radius:8px;border:1px solid #2c3445;background:#0c0f15;color:#e7eaf0}button{background:#3ee0a1;border:0;border-radius:8px;padding:10px 16px;font-weight:600;cursor:pointer}
progress{width:100%}.m{color:#8790a3;font-size:13px}</style></head><body><h2>ZeroPixel test firmware</h2>
<div class=c><b>Status</b><p class=m id=st>%STATUS%</p></div>
<div class=c><b>Wi-Fi</b><form method=post action=/wifi><input name=ssid placeholder="Network name"><input name=pass type=password placeholder=Password><button>Save and restart</button></form></div>
<div class=c><b>Update firmware</b><p class=m>Upload the next ZeroPixel firmware (.bin).</p><input type=file id=f accept=".bin"><button onclick=up()>Upload</button><progress id=p max=100 value=0></progress><p class=m id=r></p></div>
<script>function up(){const f=document.getElementById('f').files[0];if(!f)return;const x=new XMLHttpRequest(),d=new FormData();d.append('firmware',f);
x.upload.onprogress=e=>document.getElementById('p').value=e.loaded/e.total*100;x.onload=()=>document.getElementById('r').textContent=x.responseText;
x.onerror=()=>document.getElementById('r').textContent='Upload failed';x.open('POST','/update');x.send(d)}</script></body></html>)HTML";

void handleRoot() {
  String s = FPSTR(PAGE);
  String st = WiFi.status() == WL_CONNECTED ? "Connected to " + WiFi.SSID() + " as " + WiFi.localIP().toString() : "Setup mode (no Wi-Fi yet)";
  st += " &middot; free program space for updates: " + String(ESP.getFreeSketchSpace() / 1024) + " KB";
  s.replace("%STATUS%", st);
  server.send(200, "text/html", s);
}

void handleWifi() {
  prefs.begin("zp", false);
  prefs.putString("ssid", server.arg("ssid"));
  prefs.putString("pass", server.arg("pass"));
  prefs.end();
  server.send(200, "text/plain", "Saved. The clock restarts and joins the network; its address scrolls on the screen.");
  delay(500);
  ESP.restart();
}

void handleUpload() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    updating = true;
    showStatic("UPD", CRGB(0, 120, 255));
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (Update.write(u.buf, u.currentSize) != u.currentSize) Update.printError(Serial);
    static uint32_t last = 0;
    if (millis() - last > 300) { last = millis(); showStatic(String(Update.progress() * 100 / max<size_t>(1, Update.size() ? Update.size() : 1500000)) + "%", CRGB(0, 120, 255)); }
  } else if (u.status == UPLOAD_FILE_END) {
    Update.end(true);
  }
}
void handleUpdateDone() {
  bool ok = !Update.hasError();
  server.send(ok ? 200 : 500, "text/plain", ok ? "Done. The clock restarts with the new firmware." : String("Update failed: ") + Update.errorString());
  if (ok) { showStatic("OK", CRGB::Green); delay(800); ESP.restart(); }
  updating = false;
  showScroll("UPDATE FAILED", CRGB::Red);
}

void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);  // the buzzer beeps if this pin floats
  Serial.begin(115200);
  FastLED.addLeds<WS2812B, MATRIX_PIN, GRB>(leds, MW * MH);
  FastLED.setBrightness(40);
  showStatic("ZP", CRGB(62, 224, 161));

  prefs.begin("zp", true);
  String ssid = prefs.getString("ssid", ""), pass = prefs.getString("pass", "");
  prefs.end();
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("zeropixel");
  if (ssid.length()) WiFi.begin(ssid.c_str(), pass.c_str());
  else WiFi.begin();  // the network the original firmware saved, if any
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(200);

  if (WiFi.status() == WL_CONNECTED) {
    showScroll("OK " + WiFi.localIP().toString(), CRGB::Green);
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("ZeroPixel-Setup");
    showScroll("SETUP 192.168.4.1", CRGB(255, 160, 0));
  }
  server.on("/", handleRoot);
  server.on("/wifi", HTTP_POST, handleWifi);
  server.on("/update", HTTP_GET, handleRoot);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpload);
  server.begin();
}

void loop() {
  server.handleClient();
  if (updating || !scrollText.length() || millis() - lastStep < 70) return;
  lastStep = millis();
  FastLED.clear();
  drawText(scrollText, scrollX, 1, scrollColor);
  FastLED.show();
  if (--scrollX < -textWidth(scrollText)) scrollX = MW;
}
