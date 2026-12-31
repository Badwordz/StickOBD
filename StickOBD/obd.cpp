// StickOBD - link to the ELM327 adapter (BLE or Wi-Fi) and all OBD-II requests. Runs as its own task on core 0.
// The connection code comes from HondaOBD Dash (Hosyond ESP32-S3 version): the ESP32-S3 has no classic Bluetooth.
#include "common.h"
#include <WiFi.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEClient.h>
#include <BLEAdvertisedDevice.h>
#include <Preferences.h>
#include <stdarg.h>

Obd obd;
SemaphoreHandle_t obdMtx;
volatile bool rqDtc, rqClear, rqFreeze, rqReady, rqVin, rqScan, rqReconnect;
volatile uint8_t cfgMode = 0;
volatile bool obdQuiet = false;
const char* const MODE_TXT[3] = {"Auto", "BLE", "Wi-Fi"};
volatile uint16_t wantPids[WANT_MAX];
volatile int wantN = 0;
static Preferences op;

static constexpr uint16_t C_GREY = 0x94B2, C_GREEN = 0x3EAC, C_ORANGE = 0xFD20;

bool fresh(uint16_t pid, uint32_t ms) { uint32_t t = obd.valT[pid]; return t && millis() - t < ms; }
bool engineRunning() { return fresh(0x0C, 3000) && obd.val[0x0C] > 400; }

void obdLog(const char* fmt, ...) {
  char b[48]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a);
  Serial.printf("[obd] %s\n", b);
  LOCK();
  if (obd.logN == 5) { for (int i = 0; i < 4; i++) memcpy(obd.log[i], obd.log[i + 1], 48); obd.logN = 4; }
  strlcpy(obd.log[obd.logN++], b, 48);
  UNLOCK();
}
static void setStatus(const char* s, uint16_t col) {
  LOCK(); strlcpy(obd.status, s, sizeof(obd.status)); obd.statusCol = col; UNLOCK();
}

// ---------------------------------------------------------------- receive buffer
#define RBSZ 2048
static char rb[RBSZ];
static volatile uint16_t rbHead = 0, rbTail = 0;
static portMUX_TYPE rbMux = portMUX_INITIALIZER_UNLOCKED;
static void rbPush(char c) {
  portENTER_CRITICAL(&rbMux);
  uint16_t n = (rbHead + 1) % RBSZ; if (n != rbTail) { rb[rbHead] = c; rbHead = n; }
  portEXIT_CRITICAL(&rbMux);
}
static bool rbPop(char& c) {
  bool ok = false;
  portENTER_CRITICAL(&rbMux);
  if (rbTail != rbHead) { c = rb[rbTail]; rbTail = (rbTail + 1) % RBSZ; ok = true; }
  portEXIT_CRITICAL(&rbMux);
  return ok;
}
static void rbClear() { portENTER_CRITICAL(&rbMux); rbTail = rbHead; portEXIT_CRITICAL(&rbMux); }

// ---------------------------------------------------------------- BLE
static const char* BLE_NAMES[] = {"CHX", "CBT", "OBD", "ELM", "V-LINK", "VLINK", "IOS", "VEEPEAK", "KONNWEI"};
static bool bleInited = false;
static BLEClient* bleClient = nullptr;
static BLERemoteCharacteristic* bleRx = nullptr;
static BLERemoteCharacteristic* bleTx = nullptr;
static bool bleTxResp = false;
static BLEAdvertisedDevice* bleTarget = nullptr;
static volatile int activeLink = 0;      // 0 = none, 2 = BLE, 3 = Wi-Fi
static uint8_t deadKind = 0;             // kind that connected but did not answer
static bool elmOne = false;              // adapter understands "010C1": returns after the first answer (faster)

static void bleNotify(BLERemoteCharacteristic*, uint8_t* data, size_t len, bool) { for (size_t i = 0; i < len; i++) rbPush((char)data[i]); }
static void bleInit() { if (!bleInited) { BLEDevice::init("StickOBD"); bleInited = true; } }
static bool nameMatches(String n) { n.toUpperCase(); for (auto* x : BLE_NAMES) if (n.indexOf(x) >= 0) return true; return false; }
static bool knownSvc(BLEAdvertisedDevice& d) {
  return d.haveServiceUUID() && (d.isAdvertisingService(BLEUUID((uint16_t)0xFFF0)) || d.isAdvertisingService(BLEUUID((uint16_t)0xFFE0)) ||
                                 d.isAdvertisingService(BLEUUID((uint16_t)0x18F0)));
}
static int bleScan(int seconds, bool pick, bool& found) {
  bleInit();
  found = false;
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true); scan->setInterval(100); scan->setWindow(99);
  BLEScanResults* res = scan->start(seconds, false);
  int cnt = res ? res->getCount() : 0;
  int best = -999;
  for (int i = 0; i < cnt; i++) {
    BLEAdvertisedDevice d = res->getDevice(i);
    bool ob = nameMatches(d.getName().c_str()) || knownSvc(d);
    if (!ob) continue;
    Serial.printf("  BLE %s '%s' %d dBm\n", d.getAddress().toString().c_str(), d.getName().c_str(), d.getRSSI());
    if (d.getRSSI() > best) {
      best = d.getRSSI(); found = true;
      if (pick) { if (bleTarget) delete bleTarget; bleTarget = new BLEAdvertisedDevice(d); }
    }
  }
  scan->clearResults();
  return cnt;
}
static bool blePickPair(BLERemoteService* sv, uint16_t rxU, uint16_t txU) {
  BLERemoteCharacteristic* r = sv->getCharacteristic(BLEUUID(rxU));
  BLERemoteCharacteristic* t = sv->getCharacteristic(BLEUUID(txU));
  if (r && t && (r->canNotify() || r->canIndicate()) && (t->canWrite() || t->canWriteNoResponse())) { bleRx = r; bleTx = t; return true; }
  return false;
}
static bool blePickGeneric(BLERemoteService* sv) {
  auto* chars = sv->getCharacteristics();
  if (!chars) return false;
  BLERemoteCharacteristic *r = nullptr, *t = nullptr;
  for (auto& kv : *chars) {
    BLERemoteCharacteristic* c = kv.second;
    if (!r && (c->canNotify() || c->canIndicate())) r = c;
    if (!t && (c->canWrite() || c->canWriteNoResponse())) t = c;
  }
  if (r && t) { bleRx = r; bleTx = t; return true; }
  return false;
}
static bool bleConnect() {
  setStatus("Searching BLE...", C_GREY);
  bool found;
  bleScan(5, true, found);
  if (!found) { obdLog("BLE: no OBD adapter seen"); return false; }
  setStatus("Connecting BLE...", C_GREY);
  if (!bleClient) bleClient = BLEDevice::createClient();
  if (!bleClient->connect(bleTarget)) { obdLog("BLE: connection failed"); return false; }
  bleRx = bleTx = nullptr;
  struct { uint16_t svc, rx, tx; } known[] = {{0xFFF0, 0xFFF1, 0xFFF2}, {0xFFE0, 0xFFE1, 0xFFE1}, {0x18F0, 0x2AF0, 0x2AF1}};
  for (auto& k : known) {
    BLERemoteService* sv = bleClient->getService(BLEUUID(k.svc));
    if (sv && blePickPair(sv, k.rx, k.tx)) break;
    if (sv && blePickGeneric(sv)) break;
  }
  if (!bleRx) {
    auto* svcs = bleClient->getServices();
    if (svcs) for (auto& kv : *svcs) {
      String u = kv.second->getUUID().toString().c_str();
      if (u.indexOf("1800") >= 0 || u.indexOf("1801") >= 0) continue;
      if (blePickGeneric(kv.second)) break;
    }
  }
  if (!bleRx || !bleTx) { obdLog("BLE: no ELM service"); bleClient->disconnect(); return false; }
  bleTxResp = !bleTx->canWriteNoResponse();
  String n = bleTarget->getName().c_str(); if (!n.length()) n = bleTarget->getAddress().toString().c_str();
  LOCK(); strlcpy(obd.adapter, n.c_str(), sizeof(obd.adapter)); UNLOCK();
  bleRx->registerForNotify(bleNotify);
  bleClient->updateConnParams(8, 12, 0, 400);
  obdLog("BLE: %s", n.c_str());
  return true;
}
static void bleStop() {
  if (!bleInited) return;
  if (bleClient && bleClient->isConnected()) bleClient->disconnect();
  if (bleTarget) { delete bleTarget; bleTarget = nullptr; }
  bleRx = bleTx = nullptr;
  bleClient = nullptr;                             // deinit cleans up the client
  BLEDevice::deinit(false);
  bleInited = false;
}

// ---------------------------------------------------------------- Wi-Fi adapters
// Looks for an open network with an OBD name. BLE and Wi-Fi are never on at the same time.
#define OBD_IP IPAddress(192, 168, 0, 10)
static const char* WIFI_NAMES[] = {"OBD", "ELM327", "V-LINK", "VLINK", "VGATE", "VEEPEAK", "KONNWEI"};
static WiFiClient wobd;
static volatile bool wifiUp = false;
static void wifiStop() {
  wifiUp = false; wobd.stop();
  if (WiFi.getMode() != WIFI_OFF) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }
}
static bool wifiNameMatches(String n) { n.toUpperCase(); for (auto* x : WIFI_NAMES) if (n.indexOf(x) >= 0) return true; return false; }
static bool wifiFind(String& ssid) {
  bleStop();
  WiFi.persistent(false); WiFi.setAutoReconnect(false); WiFi.mode(WIFI_STA); WiFi.setSleep(false);
  int n = WiFi.scanNetworks(false, false, false, 150), best = -1000;
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (!wifiNameMatches(s)) continue;
    bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    Serial.printf("  WiFi '%s' %d dBm%s\n", s.c_str(), (int)WiFi.RSSI(i), open ? "" : " (password)");
    if (open && WiFi.RSSI(i) > best) { best = WiFi.RSSI(i); ssid = s; }
  }
  WiFi.scanDelete();
  return best > -1000;
}
static bool wifiConnect() {
  setStatus("Searching Wi-Fi...", C_GREY);
  String ssid;
  if (!wifiFind(ssid)) { obdLog("Wi-Fi: no OBD adapter seen"); wifiStop(); return false; }
  setStatus("Connecting Wi-Fi...", C_GREY);
  WiFi.begin(ssid.c_str());
  for (int i = 0; i < 100 && WiFi.status() != WL_CONNECTED && !rqReconnect && !rqScan; i++) vTaskDelay(pdMS_TO_TICKS(100));
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress gw = WiFi.gatewayIP();
    for (uint16_t port : {35000, 23})
      for (int k = 0; k < 2; k++) {
        IPAddress ip = k ? OBD_IP : gw;
        if ((k && ip == gw) || (!k && ip == IPAddress(0, 0, 0, 0))) continue;
        if (!wobd.connect(ip, port, 1500)) continue;
        wobd.setNoDelay(true);
        LOCK(); strlcpy(obd.adapter, ssid.c_str(), sizeof(obd.adapter)); UNLOCK();
        obdLog("Wi-Fi: %s:%u", ip.toString().c_str(), (unsigned)port);
        wifiUp = true;
        return true;
      }
  }
  obdLog("Wi-Fi: '%s' no link", ssid.c_str());
  wifiStop();
  return false;
}

// ---------------------------------------------------------------- link
static bool linkUp() {
  if (activeLink == 3) return wifiUp;
  if (activeLink == 2) return bleClient && bleClient->isConnected() && bleTx;
  return false;
}
static void linkDisconnect() {
  if (activeLink == 3) wifiStop();
  if (activeLink == 2 && bleClient) bleClient->disconnect();
  activeLink = 0; obd.link = 0;
}
static bool linkConnect() {
  activeLink = 0;
  static uint8_t lastKind = op.getUChar("lnk", 2);             // 2 = BLE, 3 = Wi-Fi
  uint8_t first = cfgMode == 1 ? 2 : (cfgMode == 2 ? 3 : deadKind ? 5 - deadKind : lastKind);
  deadKind = 0;
  for (int k = 0; k < (cfgMode ? 1 : 2) && !rqReconnect && !rqScan; k++) {
    uint8_t kind = k ? 5 - first : first;
    bool ok;
    if (kind == 2) { wifiStop(); ok = bleConnect(); } else ok = wifiConnect();
    if (!ok) continue;
    activeLink = kind; obd.link = kind;
    if (kind != lastKind) { lastKind = kind; op.putUChar("lnk", kind); }
    return true;
  }
  setStatus("Adapter not found", C_ORANGE);
  return false;
}
static void linkWrite(const char* s, size_t n) {
  if (activeLink == 3) wobd.write((const uint8_t*)s, n);
  if (activeLink == 2 && bleTx) bleTx->writeValue((uint8_t*)s, n, bleTxResp);
}
static void linkPump() {
  if (activeLink == 3) {
    while (wobd.available()) rbPush((char)wobd.read());
    static uint32_t chk = 0;
    if (millis() - chk > 500) { chk = millis(); if (WiFi.status() != WL_CONNECTED || !wobd.connected()) wifiUp = false; }
  }
}
static void doScan() {
  linkDisconnect();
  setStatus("Scanning...", C_GREY);
  int seen = 0;
  if (cfgMode != 2) { bool f; wifiStop(); int n = bleScan(6, false, f); obdLog("BLE: %d dev, adapter %s", n, f ? "SEEN" : "not seen"); seen += f; }
  if (cfgMode != 1) { String id; bool f = wifiFind(id); obdLog("Wi-Fi: adapter %s", f ? "SEEN" : "not seen"); wifiStop(); seen += f; }
  setStatus(seen ? "Adapter seen, connecting" : "No adapter seen", seen ? C_GREY : C_ORANGE);
}

// ---------------------------------------------------------------- ELM327
static String elmCmd(const char* cmd, uint32_t timeoutMs = 2000) {
  if (!linkUp()) return "";
  static bool late = false;                    // previous answer was late: wait for it, or every answer shifts by one
  if (late) {
    uint32_t w = millis(); char c = 0;
    while (c != '>' && millis() - w < 2500 && linkUp()) { linkPump(); if (!rbPop(c)) { c = 0; delay(2); } }
    late = false;
  }
  linkPump(); rbClear();
  char b[24]; int n = snprintf(b, sizeof(b), "%s\r", cmd);
  linkWrite(b, n);
  String out;
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    linkPump();
    char c;
    while (rbPop(c)) {
      if (c == '>') { out.trim(); if (out.startsWith(cmd)) { out = out.substring(strlen(cmd)); out.trim(); } return out; }   // echo still on after ATZ
      if (c == '\n') c = '\r';
      if (c) out += c;
    }
    delay(2);
    if (!linkUp()) { out.trim(); return out; }
  }
  late = true;
  out.trim();
  return out;
}
static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
static String cleanLine(String l) {
  l.replace(" ", ""); l.toUpperCase();
  int colon = l.indexOf(':');
  if (colon >= 0 && colon <= 2) l = l.substring(colon + 1);
  return l;
}
static bool parseResp(const String& resp, const String& prefix, uint8_t* out, int maxB, int& n) {
  int start = 0;
  while (start < (int)resp.length()) {
    int end = resp.indexOf('\r', start); if (end < 0) end = resp.length();
    String line = cleanLine(resp.substring(start, end));
    start = end + 1;
    if (!line.startsWith(prefix)) continue;
    n = 0;
    for (int i = prefix.length(); i + 1 < (int)line.length() && n < maxB; i += 2) {
      int h = hexVal(line[i]), l = hexVal(line[i + 1]);
      if (h < 0 || l < 0) break;
      out[n++] = h * 16 + l;
    }
    return true;
  }
  return false;
}
static int hexByte(const String& s, int i) { int h = hexVal(s[i]), l = hexVal(s[i + 1]); return h < 0 || l < 0 ? -1 : h * 16 + l; }

static void readSupported() {
  bool sup[0x101]; memset(sup, 0, sizeof(sup));
  sup[PSEUDO_VBAT] = true;
  for (int base = 0x00; base <= 0xA0; base += 0x20) {
    if (base > 0 && !sup[base]) break;
    char cmd[8], pre[8]; sprintf(cmd, "01%02X", base); sprintf(pre, "41%02X", base);
    uint8_t d[4]; int n = 0;
    String r = elmCmd(cmd, base == 0 ? 10000 : 3000);
    if (!parseResp(r, pre, d, 4, n) || n < 4) break;
    for (int i = 0; i < 32; i++) if (d[i / 8] & (0x80 >> (i % 8))) sup[base + 1 + i] = true;
  }
  LOCK(); memcpy(obd.supported, sup, sizeof(sup)); UNLOCK();
}

static bool elmInit() {
  obd.ready = false;
  setStatus("Starting ELM327...", C_GREY);
  elmCmd("ATZ", 3000);
  delay(300);
  String v = elmCmd("ATI", 1500);
  if (!v.length()) { obdLog("Adapter does not answer"); deadKind = activeLink; linkDisconnect(); return false; }
  LOCK(); strlcpy(obd.elm, v.c_str(), sizeof(obd.elm)); UNLOCK();
  elmCmd("ATE0"); elmCmd("ATL0"); elmCmd("ATS0"); elmCmd("ATH0"); elmCmd("ATAT1");
  obdLog("ELM: %s", v.c_str());
  uint8_t sp = op.getUChar("proto", 0);
  char spc[8]; if (sp) snprintf(spc, sizeof(spc), "ATSPA%X", sp); else strcpy(spc, "ATSP0");
  elmCmd(spc);
  setStatus(sp ? "Connecting to ECU..." : "Searching protocol...", C_GREY);
  String r = elmCmd("0100", sp ? 8000 : 15000);
  uint8_t d0[4]; int n0;
  bool ok = parseResp(r, "4100", d0, 4, n0) && n0 == 4;
  if (!ok) {
    // Cheap adapters often miss the K-line of older cars with auto search. Then try each protocol:
    // 3 = ISO 9141-2, 4/5 = KWP2000, 6-9 = CAN, 1/2 = J1850.
    static uint8_t miss = 0;
    if (!sp || ++miss % 3 == 0) {
      for (char p : {'0', '3', '5', '4', '6', '8', '7', '9', '1', '2'}) {
        if ((p == '0' && !sp) || p - '0' == sp) continue;
        if (!linkUp() || rqReconnect || rqScan) break;
        char c[8]; snprintf(c, sizeof(c), "ATSP%c", p);
        char st[32]; snprintf(st, sizeof(st), "Trying protocol %c...", p); setStatus(st, C_GREY);
        elmCmd(c);
        r = elmCmd("0100", 12000);
        if (parseResp(r, "4100", d0, 4, n0) && n0 == 4) { ok = true; miss = 0; break; }
      }
    }
  }
  if (!ok) {
    obdLog("ECU: %s", r.length() ? r.c_str() : "no answer");
    setStatus("No ECU answer (ignition on?)", C_ORANGE);
    return false;
  }
  String dp = elmCmd("ATDPN"); dp.trim();
  char pc = dp.length() ? dp[dp.length() - 1] : '0';
  obd.isCan = (pc >= '6' && pc <= '9') || (pc >= 'A' && pc <= 'C');
  int pv = hexVal(pc);
  if (pv > 0 && pv != sp) op.putUChar("proto", pv);
  String pn = elmCmd("ATDP");
  if (pn.startsWith("AUTO, ")) pn = pn.substring(6);
  LOCK(); strlcpy(obd.proto, pn.c_str(), sizeof(obd.proto)); UNLOCK();
  obdLog("Protocol: %s", pn.c_str());
  { uint8_t d1[4]; int n1 = 0;
    String r1 = elmCmd("010C1", 1500);
    elmOne = parseResp(r1, "410C", d1, 4, n1) && n1 >= 2;
    obdLog("Fast reads: %s", elmOne ? "yes" : "no"); }
  setStatus("Reading PIDs...", C_GREY);
  readSupported();
  for (int i = 0; i <= 0x100; i++) obd.valT[i] = 0;
  obd.ready = true;
  setStatus("Connected", C_GREEN);
  return true;
}

static void goOffline() {
  obd.ready = false;
  obd.dtcState = 0; obd.rdyState = 0; obd.frzState = 0; obd.vinState = 0;
  LOCK(); obd.dtcN = 0; obd.milOn = false; obd.proto[0] = obd.elm[0] = 0; memset(obd.supported, 0, sizeof(obd.supported)); UNLOCK();
  for (int i = 0; i <= 0x100; i++) obd.valT[i] = 0;
}

static void readPid(uint16_t pid) {
  if (pid == PSEUDO_VBAT) {
    String r = elmCmd("ATRV", 1000);
    float v = r.toFloat();
    if (v > 1) { obd.val[pid] = v; obd.valT[pid] = millis(); }
    return;
  }
  const PidDef* p = findPid(pid);
  if (!p || !obd.supported[pid]) return;
  char cmd[8], pre[8]; sprintf(cmd, elmOne ? "01%02X1" : "01%02X", pid); sprintf(pre, "41%02X", pid);
  uint8_t d[8]; int n = 0;
  String r = elmCmd(cmd, 1500);
  if (parseResp(r, pre, d, 8, n) && n >= p->bytes) { obd.val[pid] = p->fn(d); obd.valT[pid] = millis(); }
}

// ---------------------------------------------------------------- fault codes
static void dtcStr(uint8_t a, uint8_t b, char* s) { const char t[] = "PCBU"; sprintf(s, "%c%X%X%02X", t[a >> 6], (a >> 4) & 3, a & 0xF, b); }
static void addDtc(Dtc* list, int& n, uint8_t a, uint8_t b, uint8_t kind) {
  if ((a == 0 && b == 0) || n >= MAX_DTC) return;
  char s[6]; dtcStr(a, b, s);
  for (int i = 0; i < n; i++) if (!strcmp(list[i].code, s)) return;   // a stored code is not listed again as pending
  strcpy(list[n].code, s); list[n].kind = kind; n++;
}
static bool addHex(Dtc* list, int& n, const String& s, int i, uint8_t kind) {
  int a = hexByte(s, i), b = hexByte(s, i + 2);
  if (a < 0 || b < 0) return false;
  addDtc(list, n, a, b, kind); return true;
}
// mode 03 / 07 / 0A; answer prefix 43 / 47 / 4A
static bool readCodes(const char* cmd, const char* pre, uint8_t kind, Dtc* list, int& n) {
  String r = elmCmd(cmd, 5000);
  String up = r; up.replace(" ", ""); up.toUpperCase();
  if (up.indexOf("NODATA") >= 0) return true;
  bool valid = false;
  if (obd.isCan && r.indexOf(':') >= 0) {                // CAN multi-frame
    String all; int start = 0;
    while (start < (int)r.length()) {
      int end = r.indexOf('\r', start); if (end < 0) end = r.length();
      String l = r.substring(start, end); start = end + 1;
      if (l.indexOf(':') < 0) continue;
      all += cleanLine(l);
    }
    int p = all.indexOf(pre);
    if (p >= 0 && p + 3 < (int)all.length()) {
      int i = p + 2, cnt = hexByte(all, i); i += 2;
      for (int k = 0; k < cnt && i + 3 < (int)all.length(); k++, i += 4) if (!addHex(list, n, all, i, kind)) break;
      valid = true;
    }
  } else {                                              // K-line: 3 codes per line; CAN single frame: count byte first
    int start = 0;
    while (start < (int)r.length()) {
      int end = r.indexOf('\r', start); if (end < 0) end = r.length();
      String l = cleanLine(r.substring(start, end)); start = end + 1;
      if (!l.startsWith(pre)) continue;
      valid = true;
      int i = 2; if (obd.isCan) i += 2;
      for (; i + 3 < (int)l.length(); i += 4) if (!addHex(list, n, l, i, kind)) break;
    }
  }
  return valid;
}
static void readAllDtc() {
  obd.dtcState = 1;
  String r1 = elmCmd("0101", 2000);
  uint8_t d[8]; int k;
  bool mil = false; int cnt = -1;
  if (parseResp(r1, "4101", d, 8, k) && k >= 1) { mil = d[0] & 0x80; cnt = d[0] & 0x7F; }
  Dtc list[MAX_DTC]; int n = 0;
  bool ok = readCodes("03", "43", DK_STORED, list, n);
  readCodes("07", "47", DK_PENDING, list, n);
  if (obd.isCan) readCodes("0A", "4A", DK_PERM, list, n);
  LOCK();
  memcpy(obd.dtc, list, sizeof(Dtc) * n); obd.dtcN = n;
  if (cnt >= 0) { obd.milOn = mil; obd.milCount = cnt; }
  UNLOCK();
  obd.dtcState = ok ? 2 : 3;
  if (ok) obd.dtcSeq = obd.dtcSeq + 1;
  obdLog("Codes: %d (MIL %s)", n, mil ? "on" : "off");
}

static void readReadiness() {
  obd.rdyState = 1;
  String r = elmCmd("0101", 2000);
  uint8_t d[8]; int n = 0;
  bool ok = parseResp(r, "4101", d, 8, n) && n >= 4;
  if (ok) { LOCK(); memcpy(obd.rdy, d, 4); obd.milOn = d[0] & 0x80; obd.milCount = d[0] & 0x7F; UNLOCK(); }
  for (uint16_t p : {0x31, 0x30, 0x21}) readPid(p);
  obd.rdyState = ok ? 2 : 3;
}

static void readFreeze() {
  obd.frzState = 1;
  uint8_t d[8]; int n = 0;
  String r = elmCmd("020200", 3000);
  if (!parseResp(r, "420200", d, 8, n) || n < 2 || (d[0] == 0 && d[1] == 0)) { obd.frzState = 3; return; }
  char code[6]; dtcStr(d[0], d[1], code);
  float v[FRZ_N]; bool h[FRZ_N];
  for (int i = 0; i < FRZ_N; i++) {
    char cmd[8], pre[8]; sprintf(cmd, "02%02X00", FRZ_PIDS[i]); sprintf(pre, "42%02X00", FRZ_PIDS[i]);
    const PidDef* p = findPid(FRZ_PIDS[i]);
    r = elmCmd(cmd, 2000);
    h[i] = p && parseResp(r, pre, d, 8, n) && n >= p->bytes;
    v[i] = h[i] ? p->fn(d) : 0;
  }
  LOCK(); strcpy(obd.frzCode, code); memcpy(obd.frz, v, sizeof(v)); memcpy(obd.frzHave, h, sizeof(h)); UNLOCK();
  obd.frzState = 2;
}

static void readVehicle() {
  obd.vinState = 1;
  // OBD standard (PID 1C)
  static const char* STD[] = {"", "OBD-II (CARB)", "OBD (EPA)", "OBD and OBD-II", "OBD-I", "Not OBD", "EOBD (Europe)", "EOBD and OBD-II",
                              "EOBD and OBD", "EOBD, OBD, OBD-II", "JOBD (Japan)", "JOBD and OBD-II", "JOBD and EOBD", "JOBD, EOBD, OBD-II"};
  if (obd.supported[0x1C]) {
    uint8_t d[4]; int n = 0;
    String r = elmCmd("011C", 2000);
    if (parseResp(r, "411C", d, 4, n) && n >= 1) {
      char s[28]; if (d[0] && d[0] < 14) strlcpy(s, STD[d[0]], sizeof(s)); else snprintf(s, sizeof(s), "type %u", d[0]);
      LOCK(); strlcpy(obd.obdStd, s, sizeof(obd.obdStd)); UNLOCK();
    }
  }
  // VIN (mode 09 PID 02); most cars before about 2005 do not have it
  String r = elmCmd("0902", 5000);
  String hex; int start = 0;
  while (start < (int)r.length()) {
    int end = r.indexOf('\r', start); if (end < 0) end = r.length();
    String l = cleanLine(r.substring(start, end)); start = end + 1;
    if (l.length() <= 3) continue;                     // CAN byte count line
    bool isHex = true; for (char ch : l) if (hexVal(ch) < 0) { isHex = false; break; }
    if (!isHex) continue;
    if (l.startsWith("4902")) hex += l.substring(6); else if (obd.isCan) hex += l;
  }
  char vin[20] = ""; int vn = 0;
  for (int i = 0; i + 1 < (int)hex.length(); i += 2) {
    int b = hexByte(hex, i);
    if (b >= '0' && b <= 'Z' && vn < 19) vin[vn++] = b;
  }
  vin[vn] = 0;
  const char* v17 = vn > 17 ? vin + vn - 17 : vin;
  LOCK(); strlcpy(obd.vin, v17, sizeof(obd.vin)); UNLOCK();
  obd.vinState = strlen(v17) >= 11 ? 2 : 3;
}

static void clearDtc() {
  obd.clrState = 1;
  String r = elmCmd("04", 5000);
  String up = r; up.replace(" ", ""); up.toUpperCase();
  bool ok = up.indexOf("44") >= 0;
  obdLog("Clear: %s", ok ? "OK" : r.c_str());
  delay(800);
  readAllDtc();
  readReadiness();
  obd.frzState = 0;
  obd.clrState = ok ? 2 : 3;
}

// ---------------------------------------------------------------- task
static void obdTask(void*) {
  uint32_t lastTry = 0, lastV = 0, lastRpm = 0, lastDtc = 0;
  int rr = 0;
  for (;;) {
    if (rqScan) { rqScan = false; goOffline(); doScan(); lastTry = 0; }
    if (rqReconnect) { rqReconnect = false; goOffline(); linkDisconnect(); lastTry = 0; }
    if (!linkUp()) {
      if (obd.ready || activeLink) { goOffline(); linkDisconnect(); obdLog("Link lost"); }
      if (!lastTry || millis() - lastTry > 3000) {
        lastTry = millis();
        if (linkConnect() && elmInit()) { readAllDtc(); readReadiness(); lastDtc = millis(); }
        lastTry = millis();
      }
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (!obd.ready) {                                   // adapter there, ECU not (ignition off?)
      if (millis() - lastTry > 5000) { lastTry = millis(); if (elmInit()) { readAllDtc(); readReadiness(); lastDtc = millis(); } lastTry = millis(); }
      else { readPid(PSEUDO_VBAT); vTaskDelay(pdMS_TO_TICKS(500)); }
      continue;
    }
    if (rqClear)  { rqClear = false; clearDtc(); lastDtc = millis(); continue; }
    if (rqDtc)    { rqDtc = false; readAllDtc(); lastDtc = millis(); continue; }
    if (rqReady)  { rqReady = false; readReadiness(); continue; }
    if (rqFreeze) { rqFreeze = false; readFreeze(); continue; }
    if (rqVin)    { rqVin = false; readVehicle(); continue; }
    uint32_t now = millis();
    if (now - lastDtc > 60000 && !obdQuiet) { lastDtc = now; readAllDtc(); continue; }   // notices new codes while driving
    if (now - lastV > 4000) { lastV = now; readPid(PSEUDO_VBAT); continue; }
    if (now - lastRpm > 1500 && obd.supported[0x0C]) { lastRpm = now; readPid(0x0C); continue; }
    int n = wantN;
    if (n > 0) {
      uint16_t p = wantPids[rr++ % n];
      readPid(p);
      if (p == 0x0C) lastRpm = millis();
      if (p == PSEUDO_VBAT) lastV = millis();
    } else vTaskDelay(pdMS_TO_TICKS(100));
    if (obd.ready && obd.statusCol != C_GREEN) setStatus("Connected", C_GREEN);
  }
}

void obdStart() {
  obdMtx = xSemaphoreCreateMutex();
  strcpy(obd.status, "Searching..."); obd.statusCol = C_GREY;
  op.begin("stickobd", false);
  cfgMode = op.getUChar("mode", 0) % 3;
  xTaskCreatePinnedToCore(obdTask, "obd", 12288, nullptr, 2, nullptr, 0);
}
