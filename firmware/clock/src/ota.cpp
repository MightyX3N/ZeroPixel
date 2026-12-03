// Updates from GitHub: checks the firmware-latest release and installs newer builds,
// either by itself (default) or when asked from Settings / the web page.
#include "zp.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <HTTPUpdate.h>
#include <Preferences.h>

// The version we last tried to install. If the clock still runs an older one afterwards,
// that install failed: don't keep retrying it automatically.
static String triedVersion() { Preferences p; p.begin("zpota", true); String v = p.getString("tried", ""); p.end(); return v; }
static void setTried(const String& v) { Preferences p; p.begin("zpota", false); p.putString("tried", v); p.end(); }

#define RELEASE_URL "https://github.com/MightyX3N/ZeroPixel/releases/download/firmware-latest/"

String updateAvailable;   // newer version on GitHub, "" when up to date
String updateStatus = "Not checked yet";
static volatile bool wantCheck = false, wantInstall = false;
static bool installing = false;

// "1.3.12" > "1.3.9"; anything that isn't a number (like "dev") counts as 0
int compareVersions(const String& a, const String& b) {
  int ai = 0, bi = 0;
  for (int part = 0; part < 4; part++) {
    long x = 0, y = 0;
    while (ai < (int)a.length() && a[ai] != '.') { if (isDigit(a[ai])) x = x * 10 + (a[ai] - '0'); ai++; }
    while (bi < (int)b.length() && b[bi] != '.') { if (isDigit(b[bi])) y = y * 10 + (b[bi] - '0'); bi++; }
    ai++; bi++;
    if (x != y) return x < y ? -1 : 1;
  }
  return 0;
}

static bool check() {
  WiFiClientSecure tls; tls.setInsecure();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(10000);
  if (!http.begin(tls, RELEASE_URL "zeropixel-clock.json")) { updateStatus = "Could not reach GitHub"; return false; }
  int code = http.GET();
  if (code != 200) { updateStatus = "GitHub answered " + String(code); http.end(); return false; }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, http.getString());
  http.end();
  if (e) { updateStatus = "Bad answer from GitHub"; return false; }
  String v = d["version"] | "";
  if (v.length() && compareVersions(v, ZP_VERSION) > 0) { updateAvailable = v; updateStatus = "Version " + v + " is available"; }
  else { updateAvailable = ""; updateStatus = "Up to date"; }
  return true;
}

static void install() {
  installing = true;
  updateStatus = "Installing " + updateAvailable;
  setUpdateProgress(0);
  setTried(updateAvailable);
  WiFiClientSecure tls; tls.setInsecure();
  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(true);
  httpUpdate.onProgress([](int cur, int total) { if (total > 0) setUpdateProgress(min(99, cur * 100 / total)); });
  t_httpUpdate_return r = httpUpdate.update(tls, RELEASE_URL "zeropixel-clock.bin");
  // only gets here when it failed (a good update restarts the clock)
  setUpdateProgress(-1);
  installing = false;
  updateStatus = r == HTTP_UPDATE_NO_UPDATES ? "No update" : "Update failed: " + httpUpdate.getLastErrorString();
  showMessage("UPDATE FAILED", 0xFF3B30, 5000);
}

bool updateInstalling() { return installing; }
void requestUpdateCheck() { wantCheck = true; }
void requestUpdateInstall() { wantInstall = true; }

void updateTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(60000));  // let the clock settle after boot
  uint32_t lastCheck = 0;
  bool first = true;
  for (;;) {
    if (WiFi.status() == WL_CONNECTED && !updating()) {
      if (wantCheck || first || millis() - lastCheck > 6UL * 3600 * 1000) {
        wantCheck = false; first = false; lastCheck = millis();
        updateStatus = "Checking...";
        check();
        if (updateAvailable.length() && settings.autoUpdate) {
          if (triedVersion() == updateAvailable) updateStatus = "Version " + updateAvailable + " didn't install last time - install it by hand";
          else wantInstall = true;
        }
      }
      if (wantInstall) {
        wantInstall = false;
        if (!updateAvailable.length()) check();
        if (updateAvailable.length()) install();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
