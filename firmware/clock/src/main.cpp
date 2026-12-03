// ZeroPixel firmware for the Ulanzi TC001 — https://github.com/MightyX3N/ZeroPixel
#include "zp.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>

SemaphoreHandle_t dataLock;
float sensorTemp = 0, sensorHum = 0;
bool hasSensor = false;
int batteryPercent = 0, batteryRaw = 0, ldrRaw = 0;
static bool apMode = false;

static void startWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("zeropixel");
  WiFi.setAutoReconnect(true);
  String ssid = settings.ssid, pass = settings.pass;
  if (!ssid.length()) {  // network entered on the test firmware
    Preferences p; p.begin("zp", true); ssid = p.getString("ssid", ""); pass = p.getString("pass", ""); p.end();
  }
  if (ssid.length()) WiFi.begin(ssid.c_str(), pass.c_str());
  else WiFi.begin();  // the network saved by the previous firmware
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { displayLoop(); delay(20); }
  if (WiFi.status() == WL_CONNECTED) {
    showMessage(WiFi.localIP().toString(), 0x3EE0A1, 7000);
  } else {
    apMode = true;
    WiFi.mode(WIFI_AP);
    WiFi.softAP("ZeroPixel-Setup");
  }
}

void setup() {
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);  // the buzzer beeps when this pin floats
  Serial.begin(115200);
  dataLock = xSemaphoreCreateRecursiveMutex();
  loadConfig();
  displayBegin();
  soundBegin();
  showMessage("ZEROPIXEL", 0x3EE0A1, 1500);
  startWifi();
  configTzTime(settings.tz.c_str(), "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  MDNS.begin("zeropixel");
  MDNS.addService("http", "tcp", 80);
  webBegin();
  if (settings.ble) bleBegin();
  xTaskCreatePinnedToCore(fetchTask, "fetch", 12288, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(updateTask, "update", 12288, nullptr, 1, nullptr, 0);
}

void loop() {
  webLoop();
  displayLoop();
  soundLoop();
  alarmTick();
  saveConfigTick();
  static uint32_t lastHint = 0;
  if (apMode && millis() - lastHint > 15000) { lastHint = millis(); showMessage("SETUP: WIFI ZEROPIXEL-SETUP  192.168.4.1", 0xFFA000, 14000); }
  delay(2);
}
