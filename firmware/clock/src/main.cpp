// ZeroPixel firmware for the Ulanzi TC001 — https://github.com/MightyX3N/ZeroPixel
#include "zp.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_bt.h>

String resetReason;
int crashCount = 0;   // crashes in a row since the last clean start

SemaphoreHandle_t dataLock;
float sensorTemp = 0, sensorHum = 0;
bool hasSensor = false;
int batteryPercent = 0, batteryRaw = 0, ldrRaw = 0;
static bool apMode = false;

static void startWifi() {
  WiFi.mode(WIFI_STA);
  // Keep Wi-Fi fully awake. With power saving on, the clock draws so little current that the
  // TC001's battery chip thinks nothing is connected and switches the power off.
  WiFi.setSleep(false);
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
    WiFi.setSleep(false);
    showMessage(WiFi.localIP().toString(), 0x3EE0A1, 7000);
  } else {
    apMode = true;
    WiFi.mode(WIFI_AP);
    WiFi.setSleep(false);
    WiFi.softAP("ZeroPixel-Setup");
  }
}

void setup() {
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);  // the buzzer beeps when this pin floats
  Serial.begin(115200);
  dataLock = xSemaphoreCreateRecursiveMutex();
  // why did we start? (shown on the web page; repeated crashes switch off the risky parts)
  esp_reset_reason_t rr = esp_reset_reason();
  const char* names[] = {"unknown", "power on", "external", "software restart", "crash", "watchdog", "watchdog", "watchdog", "deep sleep", "low power", "SDIO"};
  resetReason = (int)rr < 11 ? names[(int)rr] : "unknown";
  bool crashed = rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT || rr == ESP_RST_BROWNOUT;
  if (rr == ESP_RST_BROWNOUT) resetReason = "low power (brownout)";
  { Preferences p; p.begin("zpboot", false); crashCount = crashed ? p.getInt("crashes", 0) + 1 : 0; p.putInt("crashes", crashCount); p.end(); }
  loadConfig();
  if (crashCount >= 3 && settings.ble) { settings.ble = false; saveConfigSoon(); }  // Bluetooth is the heaviest part: turn it off
  // Bluetooth off: give its memory back to the rest of the clock (it is only reserved when needed)
  if (!settings.ble) esp_bt_controller_mem_release(ESP_BT_MODE_BTDM);
  displayBegin();
  soundBegin();
  showMessage(crashCount ? "RESTARTED: " + resetReason : String("ZEROPIXEL"), crashCount ? 0xFF9F1C : 0x3EE0A1, crashCount ? 4000 : 1500);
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
  // running fine for 2 minutes: the crash streak is over
  static bool cleared = false;
  if (!cleared && crashCount && millis() > 120000) { cleared = true; Preferences p; p.begin("zpboot", false); p.putInt("crashes", 0); p.end(); }
  webLoop();
  displayLoop();
  soundLoop();
  alarmTick();
  saveConfigTick();
  static uint32_t lastHint = 0;
  if (apMode && millis() - lastHint > 15000) { lastHint = millis(); showMessage("SETUP: WIFI ZEROPIXEL-SETUP  192.168.4.1", 0xFFA000, 14000); }
  delay(2);
}
