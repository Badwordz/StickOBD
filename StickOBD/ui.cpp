// StickOBD - buttons, page logic and settings. Drawing is in screens.cpp.
// KEY1 (A, front) = open / action    KEY2 (B, side) = next / scroll    hold B = back to the menu
#include "screens.h"
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_sleep.h>

static M5Canvas cv(&M5.Display);
static Ui u;
static Preferences up;
static const uint8_t BRIGHT[4] = {50, 100, 160, 255};
static uint32_t lastInput = 0, lastSeen = 0, lastDraw = 0, lastBatt = 0;
static uint32_t aDown = 0;
static bool aFired = false;
static uint32_t seenSeq = 0;
static int lastStored = -1;

// ---------------------------------------------------------------- stick battery (M5PM1 power chip, as in StickWatch)
static uint16_t pm1Read16(uint8_t r) {
  uint8_t b[2] = {0, 0};
  if (!M5.In_I2C.readRegister(0x6E, r, b, 2, 100000)) { delay(3); M5.In_I2C.readRegister(0x6E, r, b, 2, 100000); }
  return b[0] | (b[1] & 0x3F) << 8;
}
static uint8_t battPct(uint16_t mv) {
  static const uint16_t v[] = {3300, 3500, 3600, 3680, 3740, 3770, 3800, 3850, 3920, 4000, 4080, 4150};
  static const uint8_t p[] = {0, 4, 8, 15, 25, 35, 45, 57, 70, 82, 93, 100};
  if (mv <= v[0]) return 0;
  for (int i = 1; i < 12; i++) if (mv < v[i]) return p[i - 1] + (p[i] - p[i - 1]) * (mv - v[i - 1]) / (v[i] - v[i - 1]);
  return 100;
}
static void battUpdate() {
  uint16_t mv = pm1Read16(0x22);
  u.charging = pm1Read16(0x24) > 4000;                  // USB power present
  u.battPct = mv > 2500 ? battPct(mv) : 100;
}

// ---------------------------------------------------------------- sound (the StickS3 speaker has to be started first)
static void beep(uint16_t hz, uint16_t ms) {
  if (!M5.Speaker.isRunning()) { M5.Mic.end(); M5.Speaker.begin(); M5.Speaker.setVolume(140); }
  M5.Speaker.tone(hz, ms);
}

// ---------------------------------------------------------------- smooth rev bar
// OBD gives only a few readings per second (K-line even fewer). Every frame a damped spring pulls the shown value
// towards the last reading plus a short prediction of where it is heading, so the bar moves all the time
// instead of jumping. Same tuning as the needles of HondaOBD Dash.
#define SM_SETTLE  3.2f
#define SM_DAMP    0.88f
#define SM_PREDICT 0.8f
struct Smooth { float last = 0, prev = 0, slope = 0, interval = 250, shown = 0, vel = 0; uint32_t lastT = 0, prevT = 0; bool init = false; };
static Smooth smRpm, smSpd;
static void smSample(Smooth& s, float v, uint32_t t) {
  if (s.lastT && t > s.lastT) {
    float iv = (float)(t - s.lastT);
    if (iv > 30 && iv < 1500) { s.interval = s.interval * 0.7f + iv * 0.3f; s.slope = s.slope * 0.5f + (v - s.last) / iv * 0.5f; }
    else s.slope = 0;
  }
  s.prev = s.last; s.prevT = s.lastT; s.last = v; s.lastT = t;
}
static void smStep(Smooth& s, float dt, float vmax, uint32_t now) {
  if (!s.lastT) return;
  if (!s.init) { s.shown = s.last; s.vel = 0; s.init = true; }
  float target = s.last;
  if (s.prevT && s.lastT > s.prevT && s.lastT - s.prevT < 1500 && now > s.lastT)
    target += s.slope * fminf((float)(now - s.lastT), s.interval) * SM_PREDICT;
  target = constrain(target, 0.0f, vmax);
  float w = constrain(SM_SETTLE * 1000.0f / fmaxf(s.interval, 60.0f), 6.0f, 45.0f);
  for (float left = dt; left > 0; left -= 8) {
    float h = fminf(left, 8.0f) / 1000.0f;
    float acc = w * w * (target - s.shown) - 2 * SM_DAMP * w * s.vel;
    s.vel += acc * h; s.shown += s.vel * h;
  }
  if (s.shown < 0) { s.shown = 0; if (s.vel < 0) s.vel = 0; }
  if (s.shown > vmax) { s.shown = vmax; if (s.vel > 0) s.vel = 0; }
}
static void smoothTick(uint32_t now) {
  static uint32_t seenR = 0, seenS = 0, last = 0;
  uint32_t tr = obd.valT[0x0C], ts = obd.valT[0x0D];
  if (tr && tr != seenR) { seenR = tr; smSample(smRpm, obd.val[0x0C], tr); }
  if (ts && ts != seenS) { seenS = ts; smSample(smSpd, obd.val[0x0D], ts); }
  float dt = last ? fminf((float)(now - last), 200.0f) : 0;
  last = now;
  smStep(smRpm, dt, 12000, now); smStep(smSpd, dt, 300, now);
  bool r = obd.ready && fresh(0x0C, 3000), sp = obd.ready && fresh(0x0D, 4000);
  u.rpmShown = r ? smRpm.shown : 0; u.spdShown = sp ? smSpd.shown : 0;
  if (!r) smRpm.init = false;
  if (!sp) smSpd.init = false;
}

// ---------------------------------------------------------------- settings
static void applyDisplay() { M5.Display.setBrightness(BRIGHT[u.bright & 3]); M5.Display.setRotation(u.flip ? 3 : 1); }
static void saveSettings() {
  up.putUChar("br", u.bright); up.putUChar("flip", u.flip); up.putUChar("beep", u.beep);
  up.putUShort("red", u.redline); up.putUChar("off", u.autoOff); up.putUChar("mph", u.mph); up.putUChar("mode", cfgMode);
}
static void loadSettings() {
  u.bright = up.getUChar("br", 2) & 3; u.flip = up.getUChar("flip", 0) & 1; u.beep = up.getUChar("beep", 1) & 1;
  u.redline = up.getUShort("red", 7000); if (u.redline < 3000 || u.redline > 9500) u.redline = 7000;
  u.autoOff = up.getUChar("off", 1) % 3;
  u.mph = up.getUChar("mph", 0) & 1;
}

// ---------------------------------------------------------------- what each page asks the OBD task for
static void setWantArr(const uint16_t* l, int n) {     // only touches the list when it changes, so the OBD task never sees it empty
  if (n == wantN) { bool same = true; for (int i = 0; i < n; i++) if (wantPids[i] != l[i]) { same = false; break; } if (same) return; }
  wantN = 0;
  for (int i = 0; i < n; i++) wantPids[i] = l[i];
  wantN = n;
}
static void setWant(std::initializer_list<uint16_t> l) {
  uint16_t tmp[WANT_MAX]; int n = 0;
  for (uint16_t p : l) if (n < WANT_MAX && (p == PSEUDO_VBAT || obd.supported[p])) tmp[n++] = p;
  setWantArr(tmp, n);
}
static void updateWant() {
  switch (u.page) {
    case P_STATUS: setWant({0x05, 0x0C}); break;
    case P_LIVE: {
      int top = u.sel; if (top > u.liveN - 4) top = u.liveN - 4; if (top < 0) top = 0;
      uint16_t tmp[WANT_MAX]; int n = 0;
      for (int i = top; i < u.liveN && i < top + 4; i++) tmp[n++] = u.live[i];
      setWantArr(tmp, n);
      break;
    }
    case P_MIX:   setWant({0x14, 0x14, 0x06, 0x14, 0x14, 0x07, 0x14, 0x0C}); break;
    case P_BATT:  setWant({PSEUDO_VBAT, PSEUDO_VBAT, PSEUDO_VBAT, 0x0C}); break;
    case P_DASH:
      if (u.dashStyle == 0) setWant({0x0C, 0x0C, 0x0D, 0x0C, 0x0C, 0x11, 0x0C, 0x0C, 0x05, PSEUDO_VBAT});
      else setWant({0x05, obd.supported[0x5C] ? (uint16_t)0x5C : (uint16_t)0x0F, 0x04, obd.supported[0x0B] ? (uint16_t)0x0B : (uint16_t)0x11, 0x0C});
      break;
    case P_CLEAR: setWant({0x0C}); break;
    default: setWantArr(nullptr, 0);
  }
}

static void buildLive() {
  static const uint16_t ORDER[] = {0x0C, 0x0D, 0x05, 0x0F, 0x5C, 0x04, 0x43, 0x11, 0x45, 0x0B, 0x10, 0x0E, 0x06, 0x07, 0x08, 0x09,
                                   0x14, 0x15, 0x18, 0x19, 0x44, 0x0A, 0x2F, 0x5E, 0x33, 0x46, 0x3C, 0x42, 0x1F, 0x21, 0x31, 0x30, 0x4D, 0x4E, PSEUDO_VBAT};
  u.liveN = 0;
  for (uint16_t p : ORDER) if ((p == PSEUDO_VBAT || obd.supported[p]) && u.liveN < 48) u.live[u.liveN++] = p;
}

static void enterPage(uint8_t p) {
  u.page = p; u.sel = 0; u.holdPct = -1; aDown = 0; aFired = true;   // A that opened the page does not count
  switch (p) {
    case P_DTC:    if (obd.ready && obd.dtcState != 1) rqDtc = true; break;
    case P_FREEZE: if (obd.ready) { obd.frzState = 1; rqFreeze = true; } break;
    case P_READY:  if (obd.ready) { obd.rdyState = 1; rqReady = true; } break;
    case P_LIVE:   buildLive(); break;
    case P_MIX:    u.o2N = 0; u.o2Sw = 0; break;
    case P_BATT:   u.vMin = u.vMax = u.startDip = 0; break;
    case P_CLEAR:  if (obd.clrState != 1) obd.clrState = 0; break;
    case P_CONN:   if (obd.ready && obd.vinState == 0) rqVin = true; break;
  }
  updateWant();
}

// rows that can scroll on a page
static int scrollCount() {
  switch (u.page) {
    case P_FREEZE: { int m = 0; for (int i = 0; i < FRZ_N; i++) m += obd.frzHave[i]; return m; }
    case P_READY: { uint16_t ids[20]; bool ok[20]; return readyRows(ids, ok, 20) + fresh(0x31, 60000) + fresh(0x30, 60000); }
    case P_LIVE: return u.liveN;
  }
  return 0;
}

// ---------------------------------------------------------------- samples for the mixture and battery pages
static uint32_t o2LastT = 0, o2Time[O2_N];
static void mixSample() {
  uint32_t t = obd.valT[0x14];
  if (!t || t == o2LastT) return;
  o2LastT = t;
  if (u.o2N == O2_N) { memmove(u.o2, u.o2 + 1, sizeof(float) * (O2_N - 1)); memmove(o2Time, o2Time + 1, 4 * (O2_N - 1)); u.o2N--; }
  u.o2[u.o2N] = obd.val[0x14]; o2Time[u.o2N] = t; u.o2N++;
  int sw = 0;
  for (int i = 1; i < u.o2N; i++) if (t - o2Time[i] < 10000 && (u.o2[i] > 0.45f) != (u.o2[i - 1] > 0.45f)) sw++;
  u.o2Sw = sw;
}
static uint32_t vLastT = 0;
static float crankMin = 99;
static bool wasRunning = false;
static void battSample() {
  uint32_t t = obd.valT[PSEUDO_VBAT];
  if (!t || t == vLastT) return;
  vLastT = t;
  float v = obd.val[PSEUDO_VBAT];
  if (!u.vMin || v < u.vMin) u.vMin = v;
  if (v > u.vMax) u.vMax = v;
  bool run = engineRunning();
  if (!run) { if (v < crankMin) crankMin = v; }
  else if (!wasRunning && crankMin < 11.8f) { u.startDip = crankMin; crankMin = 99; }
  if (run) crankMin = 99;
  wasRunning = run;
}

// ---------------------------------------------------------------- buttons
static void settingChange() {
  switch (u.sel) {
    case 0: u.bright = (u.bright + 1) & 3; break;
    case 1: u.flip ^= 1; break;
    case 2: u.beep ^= 1; if (u.beep) beep(2200, 80); break;
    case 3: u.redline = u.redline >= 9000 ? 3000 : u.redline + 250; break;
    case 4: u.autoOff = (u.autoOff + 1) % 3; break;
    case 5: u.mph ^= 1; break;
    default: return;
  }
  applyDisplay(); saveSettings();
}
static void scrollNext() { int n = scrollCount(); u.sel = (u.sel + 1 > n - 4) ? 0 : u.sel + 1; }

static void handleButtons() {
  bool aClick = M5.BtnA.wasClicked(), aHold = M5.BtnA.wasHold();
  bool bClick = M5.BtnB.wasClicked(), bHold = M5.BtnB.wasHold();
  if (M5.BtnA.isPressed() || M5.BtnB.isPressed()) lastInput = millis();
  if (!M5.BtnA.isPressed()) aFired = false;

  if (bHold && u.page != P_MENU) { enterPage(P_MENU); return; }
  switch (u.page) {
    case P_MENU:
      if (bClick) u.menuSel = (u.menuSel + 1) % MENU_N;
      if (bHold) u.menuSel = (u.menuSel + MENU_N - 1) % MENU_N;
      if (aClick) enterPage(MENU_PAGE[u.menuSel]);
      break;
    case P_STATUS:
      if (aClick && obd.ready) { rqDtc = true; rqReady = true; }
      if (bClick) enterPage(P_DTC);
      break;
    case P_DTC:
      if (aClick && obd.ready) rqDtc = true;
      if (bClick && obd.dtcN) u.sel = (u.sel + 1) % obd.dtcN;
      break;
    case P_FREEZE:
      if (aClick && obd.ready) { obd.frzState = 1; rqFreeze = true; }
      if (bClick) scrollNext();
      break;
    case P_READY:
      if (aClick && obd.ready) { obd.rdyState = 1; rqReady = true; }
      if (bClick) scrollNext();
      break;
    case P_LIVE: {
      int mx = u.liveN - 4; if (mx < 0) mx = 0;
      if (aClick) u.sel = u.sel > 0 ? u.sel - 1 : mx;
      if (bClick) u.sel = u.sel < mx ? u.sel + 1 : 0;
      break;
    }
    case P_MIX:  if (aClick) { u.o2N = 0; u.o2Sw = 0; } break;
    case P_BATT: if (aClick) { u.vMin = u.vMax = u.startDip = 0; crankMin = 99; } break;
    case P_DASH: if (aClick || bClick) u.dashStyle = (u.dashStyle + 1) % DASH_N; break;
    case P_CLEAR: {
      uint8_t st = obd.clrState;
      if (st == 2 && aClick) { obd.clrState = 0; break; }
      bool allowed = obd.ready && st != 1 && st != 2;
      if (allowed && M5.BtnA.isPressed() && !aFired) {
        if (!aDown) aDown = millis();
        u.holdPct = (millis() - aDown) / 3000.0f;
        if (u.holdPct >= 1) { rqClear = true; obd.clrState = 1; aFired = true; aDown = 0; u.holdPct = -1; }
      } else { aDown = 0; u.holdPct = -1; }
      break;
    }
    case P_CONN:
      if (aClick) { cfgMode = (cfgMode + 1) % 3; saveSettings(); rqReconnect = true; }
      if (aHold) rqScan = true;
      break;
    case P_SET:
      if (bClick) u.sel = (u.sel + 1) % SET_N;
      if (aClick) settingChange();
      break;
  }
  updateWant();
}

// ---------------------------------------------------------------- power
static void powerOff() {
  u.page = P_OFF; drawPage(cv, u); cv.pushSprite(0, 0); delay(1500);
  M5.Display.setBrightness(0); M5.Display.sleep();
  while (!digitalRead(11)) delay(10);                  // wait until KEY1 is released
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_11, 0);         // KEY1 wakes it up again
  esp_deep_sleep_start();
}

// ---------------------------------------------------------------- public
void uiSetup() {
  up.begin("stickobd", false);
  loadSettings();
  M5.BtnA.setHoldThresh(600); M5.BtnB.setHoldThresh(600);
  applyDisplay();
  cv.setColorDepth(16);
  cv.createSprite(SCR_W, SCR_H);
  battUpdate();
  u.page = P_MENU;
  lastInput = lastSeen = millis();
}

void uiLoop() {
  M5.update();
  uint32_t now = millis();
  handleButtons();
  smoothTick(now);
  obdQuiet = u.page == P_DASH;                         // no slow fault-code reads while the dashboard runs
  if (u.page == P_MIX) mixSample();
  if (u.page == P_BATT) battSample();
  if (u.page == P_LIVE && u.liveN <= 1 && obd.ready) buildLive();   // the list fills once the PIDs are known
  if (obd.ready) lastSeen = now;
  if (now - lastBatt > 5000) { lastBatt = now; battUpdate(); }

  // beep once for every new stored code
  if (obd.dtcSeq != seenSeq) {
    seenSeq = obd.dtcSeq;
    int stored = 0; LOCK(); for (int i = 0; i < obd.dtcN; i++) stored += obd.dtc[i].kind == DK_STORED; UNLOCK();
    if (u.beep && lastStored >= 0 && stored > lastStored) { beep(2400, 120); delay(180); beep(2400, 120); }
    lastStored = stored;
  }
  // shift / limiter beep: short beeps while the revs are at or above the redline (uses the real reading, not the prediction)
  static uint32_t lastShiftBeep = 0;
  static bool overRed = false;
  float rpmNow = (obd.ready && fresh(0x0C, 1500)) ? obd.val[0x0C] : 0;
  if (rpmNow >= u.redline) overRed = true;
  else if (rpmNow < u.redline - 200) overRed = false;   // a little hysteresis, so it does not chatter around the limit
  if (u.beep && overRed && now - lastShiftBeep > 260) { lastShiftBeep = now; beep(2600, 70); }

  // auto off: no car and no button for 10 or 30 minutes
  static const uint32_t OFF_MS[3] = {0, 10 * 60000UL, 30 * 60000UL};
  uint32_t lastAct = lastSeen > lastInput ? lastSeen : lastInput;
  if (u.autoOff && millis() > lastAct && millis() - lastAct > OFF_MS[u.autoOff]) powerOff();   // millis(): a button can be newer than 'now'

  if (now - lastDraw >= (u.page == P_DASH ? 25u : 40u)) {
    lastDraw = now;
    u.ms = now;
    drawPage(cv, u);
    cv.pushSprite(0, 0);
  }
  delay(5);
}
