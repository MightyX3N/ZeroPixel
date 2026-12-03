// iPhone notifications over Bluetooth (Apple Notification Center Service).
// The clock advertises that it wants the iPhone's notifications; after pairing in the
// iPhone's Bluetooth settings, new notifications show up on the clock.
#include "zp.h"
#include <NimBLEDevice.h>
#include <map>

static const NimBLEUUID ANCS_SVC("7905F431-B5CE-4E99-A40F-4B1E122D00D0");
static const NimBLEUUID NS_UUID("9FBF120D-6301-42D9-8C58-25E699A21DBD");  // notification source
static const NimBLEUUID CP_UUID("69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9");  // control point
static const NimBLEUUID DS_UUID("22EAC6E9-24D6-4BB7-BE44-B36ACE7C7BFB");  // data source

static String status = "Off";
static volatile bool setupPending = false;
static volatile uint16_t connHandle = 0xFFFF;
static NimBLERemoteCharacteristic* controlPoint = nullptr;
static QueueHandle_t uidQueue;
static std::map<uint32_t, uint8_t> categories;  // uid -> category, for the data that follows
static std::vector<uint8_t> dataBuf;

String bleStatus() { return settings.ble ? status : String("Off"); }

static const char* iconFor(uint8_t cat, const String& app) {
  if (app == "com.apple.mobilephone" || cat == 1 || cat == 2) return "phone";
  if (app == "com.apple.MobileSMS" || app.indexOf("whatsapp") >= 0 || app.indexOf("messenger") >= 0 || cat == 4) return "chat";
  if (app == "com.apple.mobilemail" || cat == 6) return "mail";
  if (cat == 5) return "calendar";
  return "bell";
}

// Notification Source: [event, flags, category, count, uid x4]
static void onSource(NimBLERemoteCharacteristic*, uint8_t* d, size_t len, bool) {
  if (len < 8) return;
  uint8_t event = d[0], flags = d[1], cat = d[2];
  uint32_t uid = d[4] | (d[5] << 8) | (d[6] << 16) | ((uint32_t)d[7] << 24);
  if (event == 2) {  // removed: stop showing an incoming call that was answered/declined
    if (categories.count(uid) && categories[uid] == 1) dismissNotification();
    categories.erase(uid);
    return;
  }
  if (event != 0 || (flags & 0x04)) return;       // only new ones, not the backlog from before connecting
  if (cat == 1 && !settings.bleCalls) return;
  if (categories.size() > 24) categories.clear();
  categories[uid] = cat;
  xQueueSend(uidQueue, &uid, 0);
}

// Data Source: [0, uid x4, then (attr id, len lo, len hi, bytes)...] possibly split over packets
static void onData(NimBLERemoteCharacteristic*, uint8_t* d, size_t len, bool) {
  dataBuf.insert(dataBuf.end(), d, d + len);
  if (dataBuf.size() > 700) { dataBuf.clear(); return; }
  if (dataBuf.size() < 5) return;
  size_t o = 5;
  String vals[3];
  for (int a = 0; a < 3; a++) {
    if (o + 3 > dataBuf.size()) return;                 // wait for more
    uint16_t l = dataBuf[o + 1] | (dataBuf[o + 2] << 8);
    if (o + 3 + l > dataBuf.size()) return;
    vals[a] = "";
    for (uint16_t i = 0; i < l; i++) vals[a] += (char)dataBuf[o + 3 + i];
    o += 3 + l;
  }
  uint32_t uid = dataBuf[1] | (dataBuf[2] << 8) | (dataBuf[3] << 16) | ((uint32_t)dataBuf[4] << 24);
  dataBuf.clear();
  uint8_t cat = categories.count(uid) ? categories[uid] : 0;
  String app = vals[0], title = vals[1], msg = vals[2];
  String text = title.length() && msg.length() ? title + ": " + msg : title + msg;
  if (text.length() > 160) text = text.substring(0, 157) + "...";
  if (!text.length()) return;
  Notification* n = new Notification();
  n->text = cat == 1 ? "CALL " + title : text;
  const int32_t* ic = findIcon(iconFor(cat, app));
  if (ic) { memcpy(n->icon, ic, sizeof(n->icon)); n->hasIcon = true; }
  n->durationMs = cat == 1 ? 20000 : 6000;
  n->rtttl = settings.sound ? (cat == 1 ? "rise" : "click") : "";
  notify(n);
}

class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
    connHandle = info.getConnHandle();
    status = "Pairing...";
    NimBLEDevice::startSecurity(connHandle);
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    connHandle = 0xFFFF; controlPoint = nullptr;
    status = "Waiting for the iPhone";
    NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(NimBLEConnInfo& info) override {
    if (info.isEncrypted()) { setupPending = true; status = "Paired"; }
    else status = "Pairing failed";
  }
};

static void bleTask(void*) {
  for (;;) {
    if (setupPending && connHandle != 0xFFFF) {
      setupPending = false;
      NimBLEServer* srv = NimBLEDevice::getServer();
      NimBLEClient* cl = srv->getClient(srv->getPeerInfoByHandle(connHandle));
      NimBLERemoteService* svc = cl ? cl->getService(ANCS_SVC) : nullptr;
      NimBLERemoteCharacteristic *ns = nullptr, *ds = nullptr;
      if (svc) { ns = svc->getCharacteristic(NS_UUID); ds = svc->getCharacteristic(DS_UUID); controlPoint = svc->getCharacteristic(CP_UUID); }
      if (ns && ds && controlPoint && ds->subscribe(true, onData) && ns->subscribe(true, onSource)) status = "Connected to the iPhone";
      else { status = "Connected, but notifications are not shared (allow it on the iPhone)"; controlPoint = nullptr; }
    }
    uint32_t uid;
    if (controlPoint && xQueueReceive(uidQueue, &uid, pdMS_TO_TICKS(200)) == pdTRUE) {
      // Get Notification Attributes: app id, title (64), message (140)
      uint8_t cmd[] = {0, (uint8_t)uid, (uint8_t)(uid >> 8), (uint8_t)(uid >> 16), (uint8_t)(uid >> 24), 0, 1, 64, 0, 3, 140, 0};
      dataBuf.clear();
      controlPoint->writeValue(cmd, sizeof(cmd), true);
      vTaskDelay(pdMS_TO_TICKS(150));
    } else vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void bleBegin() {
  uidQueue = xQueueCreate(12, sizeof(uint32_t));
  NimBLEDevice::init(settings.name.length() ? settings.name.c_str() : "ZeroPixel");
  NimBLEDevice::setSecurityAuth(true, false, true);  // bond, no PIN, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new ServerCB());
  srv->advertiseOnDisconnect(false);
  // advertise "I'd like the iPhone's notifications" (service solicitation, AD type 0x15)
  NimBLEAdvertisementData ad;
  ad.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  uint8_t sol[18] = {17, 0x15};
  const uint8_t* u = ANCS_SVC.getValue();
  memcpy(sol + 2, u, 16);
  ad.addData(sol, sizeof(sol));
  NimBLEAdvertisementData scan;
  scan.setName(settings.name.length() ? settings.name.c_str() : "ZeroPixel");
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setAdvertisementData(ad);
  adv->setScanResponseData(scan);
  adv->start();
  status = "Waiting for the iPhone";
  xTaskCreatePinnedToCore(bleTask, "ble", 6144, nullptr, 1, nullptr, 0);
}
