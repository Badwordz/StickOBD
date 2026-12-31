// StickOBD - all pages, 240 x 135 landscape
#include "screens.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

using lgfx::IFont;

// ---------------------------------------------------------------- colours
static constexpr uint16_t RGB(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
static constexpr uint16_t K_BG    = RGB(0, 0, 0);
static constexpr uint16_t K_PANEL = RGB(24, 24, 28);
static constexpr uint16_t K_LINE  = RGB(44, 44, 50);
static constexpr uint16_t K_TXT   = RGB(230, 230, 232);
static constexpr uint16_t K_MUT   = RGB(140, 140, 148);
static constexpr uint16_t K_HINT  = RGB(100, 100, 108);
static constexpr uint16_t K_RED   = RGB(208, 0, 0);       // Honda red
static constexpr uint16_t K_REDL  = RGB(255, 40, 32);
static constexpr uint16_t K_GRN   = RGB(60, 210, 100);
static constexpr uint16_t K_AMB   = RGB(255, 170, 0);
static constexpr uint16_t K_MAG   = RGB(230, 80, 220);
static constexpr uint16_t K_BLU   = RGB(70, 150, 255);
static constexpr uint16_t K_SEGOFF = RGB(34, 12, 12);

typedef const IFont* Font;
#define F_D9   (&lgfx::fonts::DejaVu9)
#define F_D12  (&lgfx::fonts::DejaVu12)
#define F_D18  (&lgfx::fonts::DejaVu18)
#define F_D24  (&lgfx::fonts::DejaVu24)
#define F_D40  (&lgfx::fonts::DejaVu40)
#define F_9    (&lgfx::fonts::FreeSans9pt7b)
#define F_B9   (&lgfx::fonts::FreeSansBold9pt7b)
#define F_B12  (&lgfx::fonts::FreeSansBold12pt7b)
#define F_B18  (&lgfx::fonts::FreeSansBold18pt7b)
#define F_B24  (&lgfx::fonts::FreeSansBold24pt7b)
#define F_SEG  (&lgfx::fonts::Font7)

const uint8_t MENU_PAGE[MENU_N] = {P_DASH, P_STATUS, P_DTC, P_FREEZE, P_READY, P_LIVE, P_MIX, P_BATT, P_CLEAR, P_CONN, P_SET};
const char* const MENU_TXT[MENU_N] = {"Dashboards", "Overview", "Fault codes", "Freeze frame", "Readiness", "Live data",
                                      "Mixture & O2", "Battery", "Clear codes", "Connection", "Settings"};
static const char* const SET_TXT[SET_N] = {"Brightness", "Screen", "Beeps", "Redline", "Auto off", "Speed unit", "Version"};
const char* const* setNames() { return SET_TXT; }

// ---------------------------------------------------------------- helpers
static void T(Cv& c, int x, int y, const char* s, Font f, uint16_t col, uint8_t d = TL_DATUM) {
  c.setFont(f); c.setTextColor(col); c.setTextDatum(d); c.drawString(s, x, y);
}
static int TW(Cv& c, const char* s, Font f) { c.setFont(f); return c.textWidth(s); }

// value with unit; "*C" and "*" draw a real degree sign. Right-aligned at xr, baseline-ish at top y.
static void valUnit(Cv& c, int xr, int y, const char* v, Font fv, const char* unit, Font fu, uint16_t col, uint16_t ucol = K_MUT) {
  bool deg = unit[0] == '*';
  const char* u = deg ? unit + 1 : unit;
  c.setFont(fu); int uw = *u ? c.textWidth(u) : 0; int uh = c.fontHeight();
  c.setFont(fv); int vh = c.fontHeight();
  int dw = deg ? 6 : 0, gap = (*u || deg) ? 3 : 0;
  T(c, xr - uw - dw - gap, y, v, fv, col, TR_DATUM);
  int uy = y + vh - uh - 3;                             // unit sits on the bottom of the value
  if (deg) c.drawCircle(xr - uw - 4, uy + 2, 2, ucol);
  if (*u) T(c, xr, uy, u, fu, ucol, TR_DATUM);
}

static uint16_t mix565(uint16_t a, uint16_t b, float f) {   // f = 1: a, f = 0: b
  int r = ((a >> 11) * f + (b >> 11) * (1 - f)), g = (((a >> 5) & 63) * f + ((b >> 5) & 63) * (1 - f)), bl = ((a & 31) * f + (b & 31) * (1 - f));
  return (r << 11) | (g << 5) | bl;
}
static void fmtv(char* b, int n, float v, int dec) {
  if (dec == 0) snprintf(b, n, "%d", (int)lroundf(v));
  else snprintf(b, n, "%.*f", dec, v);
}

// km/h and km shown as mph and miles when that is chosen
static float conv(const Ui& u, const char*& unit, float v) {
  if (!u.mph) return v;
  if (!strcmp(unit, "km/h")) { unit = "mph"; return v * 0.621371f; }
  if (!strcmp(unit, "km"))   { unit = "mi";  return v * 0.621371f; }
  return v;
}
static bool have(uint16_t pid, uint32_t ms = 4000) { return fresh(pid, ms); }

static void header(Cv& c, const Ui& u, const char* title) {
  c.fillRect(0, 0, SCR_W, 19, K_BG);
  T(c, 5, 2, title, F_B9, K_TXT);
  c.fillRect(0, 19, SCR_W, 2, K_RED);
  // stick battery
  int bx = 214, by = 5;
  c.drawRoundRect(bx, by, 20, 10, 2, K_MUT); c.fillRect(bx + 20, by + 3, 2, 4, K_MUT);
  int w = u.battPct * 16 / 100; uint16_t bc = u.battPct < 15 ? K_REDL : (u.charging ? K_GRN : K_TXT);
  if (w > 0) c.fillRect(bx + 2, by + 2, w, 6, bc);
  // link
  const char* lk; uint16_t lc;
  if (obd.ready) { lk = obd.link == 3 ? "WiFi" : "BLE"; lc = K_GRN; }
  else if (obd.link) { lk = obd.link == 3 ? "WiFi" : "BLE"; lc = K_AMB; }
  else { lk = "---"; lc = K_HINT; }
  int lw = TW(c, lk, F_D9);
  c.fillCircle(bx - lw - 12, by + 5, 3, lc);
  T(c, bx - 5, by + 1, lk, F_D9, lc, TR_DATUM);
}

static void chip(Cv& c, int x, int y, char k) {
  c.fillSmoothRoundRect(x, y, 11, 11, 3, K_LINE);
  char s[2] = {k, 0}; T(c, x + 6, y + 2, s, F_D9, K_TXT, TC_DATUM);
}
static void hints(Cv& c, const char* a, const char* b) {
  int y = 123;
  if (a) { chip(c, 3, y, 'A'); T(c, 17, y + 2, a, F_D9, K_MUT); }
  if (b) { int w = TW(c, b, F_D9); chip(c, SCR_W - w - 18, y, 'B'); T(c, SCR_W - 3, y + 2, b, F_D9, K_MUT, TR_DATUM); }
}

static void scrollbar(Cv& c, int top, int visible, int total, int y0, int h) {
  if (total <= visible) return;
  c.fillRect(SCR_W - 3, y0, 2, h, K_LINE);
  int bh = h * visible / total; if (bh < 6) bh = 6;
  int by = y0 + (h - bh) * top / (total - visible);
  c.fillRect(SCR_W - 3, by, 2, bh, K_MUT);
}

// word wrap, max 'lines' lines
static void wrap(Cv& c, int x, int y, int w, const char* s, Font f, uint16_t col, int lineH, int lines) {
  c.setFont(f);
  char buf[128]; strncpy(buf, s, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
  char line[128] = ""; int n = 0;
  char* save = nullptr;
  for (char* wd = strtok_r(buf, " ", &save); wd; wd = strtok_r(nullptr, " ", &save)) {
    char test[128];
    snprintf(test, sizeof(test), "%s%s%s", line, line[0] ? " " : "", wd);
    if (c.textWidth(test) > w && line[0]) {
      T(c, x, y + n * lineH, line, f, col);
      if (++n >= lines) return;
      strcpy(line, wd);
    } else strcpy(line, test);
  }
  if (line[0]) T(c, x, y + n * lineH, line, f, col);
}

static void spinner(Cv& c, int cx, int cy, uint32_t ms, uint16_t col) {
  for (int i = 0; i < 8; i++) {
    float a = i * 0.785f + (ms / 120) * 0.785f;
    int k = (i * 32);
    c.fillCircle(cx + cosf(a) * 9, cy + sinf(a) * 9, 2, i == 7 ? col : RGB(k / 2 + 20, k / 2 + 20, k / 2 + 24));
  }
}

static void centerMsg(Cv& c, const Ui& u, const char* big, const char* small, uint16_t col, bool spin) {
  int y = spin ? 48 : 52;
  if (spin) spinner(c, SCR_W / 2, 40, u.ms, col), y = 60;
  T(c, SCR_W / 2, y, big, F_B12, col, TC_DATUM);
  if (small) T(c, SCR_W / 2, y + 26, small, F_D12, K_MUT, TC_DATUM);
}

// when there is no ECU: show why on every data page
static bool offline(Cv& c, const Ui& u) {
  if (obd.ready) return false;
  char st[44]; LOCK(); strlcpy(st, obd.status, sizeof(st)); UNLOCK();
  centerMsg(c, u, obd.link ? "No answer from ECU" : "No adapter", st[0] ? st : "Searching...", obd.link ? K_AMB : K_MUT, true);
  return true;
}

// check-engine lamp
static void engineIcon(Cv& c, int x, int y, uint16_t col) {
  c.fillRect(x + 10, y, 18, 4, col);                    // cap
  c.fillRect(x + 16, y + 4, 6, 4, col);
  c.fillRoundRect(x + 6, y + 8, 30, 20, 3, col);        // block
  c.fillRect(x, y + 12, 6, 3, col); c.fillRect(x, y + 12, 3, 12, col);     // left
  c.fillRect(x + 36, y + 14, 5, 8, col); c.fillRect(x + 41, y + 10, 3, 16, col);  // right
  c.fillRect(x + 12, y + 28, 18, 3, col);
  c.fillRect(x + 12, y + 12, 18, 12, K_BG);
  c.fillRect(x + 14, y + 14, 14, 8, col);
}

// ---------------------------------------------------------------- menu
static void pgMenu(Cv& c, const Ui& u) {
  header(c, u, FW_NAME);
  const int y0 = 24, rh = 24, vis = 4;
  int top = u.menuSel - 1; if (top < 0) top = 0; if (top > MENU_N - vis) top = MENU_N - vis;
  for (int i = 0; i < vis; i++) {
    int k = top + i, y = y0 + i * rh;
    bool s = k == u.menuSel;
    if (s) c.fillSmoothRoundRect(3, y, 230, rh - 2, 5, K_RED);
    T(c, 12, y + 3, MENU_TXT[k], s ? F_B9 : F_9, s ? RGB(255, 255, 255) : K_TXT);
    // badge on the right
    char b[16] = ""; uint16_t bc = K_MUT;
    uint8_t p = MENU_PAGE[k];
    if (p == P_DTC && obd.dtcState == 2) { snprintf(b, sizeof(b), "%d", obd.dtcN); bc = obd.dtcN ? K_AMB : K_GRN; }
    if (p == P_STATUS) { if (obd.ready) { strcpy(b, obd.milOn ? "MIL ON" : "OK"); bc = obd.milOn ? K_AMB : K_GRN; } else { strcpy(b, "offline"); bc = K_HINT; } }
    if (p == P_CONN) { strcpy(b, MODE_TXT[cfgMode]); }
    if (b[0]) {
      if (s && bc != K_GRN && bc != K_AMB) bc = RGB(255, 200, 200);
      int w = TW(c, b, F_D9) + 10;
      c.fillSmoothRoundRect(226 - w, y + 5, w, 13, 6, s ? RGB(150, 0, 0) : K_PANEL);
      T(c, 226 - w / 2, y + 7, b, F_D9, bc, TC_DATUM);
    }
  }
  scrollbar(c, top, vis, MENU_N, y0, vis * rh - 2);
  hints(c, "open", "next");
}

// ---------------------------------------------------------------- overview
static int readyCount(int& total);
static void pgStatus(Cv& c, const Ui& u) {
  header(c, u, "Overview");
  if (offline(c, u)) { hints(c, nullptr, "codes"); return; }
  bool mil = obd.milOn;
  uint16_t mc = mil ? K_AMB : RGB(40, 90, 50);
  c.fillSmoothRoundRect(4, 26, 84, 92, 8, K_PANEL);
  engineIcon(c, 24, 38, mc);
  T(c, 46, 80, mil ? "MIL ON" : "MIL off", F_B9, mil ? K_AMB : K_GRN, TC_DATUM);
  T(c, 46, 100, mil ? "check engine" : "no warning", F_D9, K_MUT, TC_DATUM);

  char b[24]; int x0 = 96, y = 27, rh = 23;
  auto row = [&](const char* name, const char* v, uint16_t col) {
    T(c, x0, y + 4, name, F_D12, K_MUT);
    T(c, 235, y, v, F_B12, col, TR_DATUM);
    y += rh;
  };
  if (obd.dtcState == 2) { snprintf(b, sizeof(b), "%d", obd.dtcN); row("Fault codes", b, obd.dtcN ? K_AMB : K_GRN); }
  else row("Fault codes", obd.dtcState == 1 ? "..." : "-", K_MUT);
  int tot = 0, ok = readyCount(tot);
  if (obd.rdyState == 2 && tot) { snprintf(b, sizeof(b), "%d/%d", ok, tot); row("Readiness", b, ok == tot ? K_GRN : K_AMB); }
  else row("Readiness", "-", K_MUT);
  if (have(PSEUDO_VBAT, 8000)) { snprintf(b, sizeof(b), "%.1f V", obd.val[PSEUDO_VBAT]); row("Battery", b, K_TXT); }
  else row("Battery", "-", K_MUT);
  if (have(0x05, 8000)) {
    T(c, x0, y + 4, "Coolant", F_D12, K_MUT);
    snprintf(b, sizeof(b), "%d", (int)obd.val[0x05]);
    valUnit(c, 235, y, b, F_B12, "*C", F_D9, obd.val[0x05] > 105 ? K_REDL : K_TXT);
  } else row("Coolant", "-", K_MUT);
  hints(c, "refresh", "codes");
}

// ---------------------------------------------------------------- fault codes
static void pgDtc(Cv& c, const Ui& u) {
  header(c, u, "Fault codes");
  if (offline(c, u)) { hints(c, nullptr, nullptr); return; }
  Dtc d; int n; uint8_t st = obd.dtcState;
  LOCK(); n = obd.dtcN; if (n) d = obd.dtc[u.sel < n ? u.sel : 0]; UNLOCK();
  if (st == 1 && !n) { centerMsg(c, u, "Reading codes", "asking the ECU", K_MUT, true); return; }
  if (st == 3 && !n) { centerMsg(c, u, "No valid answer", "A: try again", K_AMB, false); hints(c, "read", nullptr); return; }
  if (!n) {
    c.fillSmoothCircle(SCR_W / 2, 50, 18, RGB(20, 70, 35));
    c.drawWideLine(SCR_W / 2 - 8, 50, SCR_W / 2 - 2, 57, 3, K_GRN); c.drawWideLine(SCR_W / 2 - 2, 57, SCR_W / 2 + 9, 43, 3, K_GRN);
    T(c, SCR_W / 2, 76, "No fault codes", F_B12, K_GRN, TC_DATUM);
    T(c, SCR_W / 2, 101, obd.milOn ? "but the MIL is on" : "stored or pending", F_D12, K_MUT, TC_DATUM);
    hints(c, "read", nullptr);
    return;
  }
  static const char* KIND[3] = {"STORED", "PENDING", "PERMANENT"};
  static const uint16_t KC[3] = {K_REDL, K_AMB, K_MAG};
  T(c, 6, 26, d.code, F_B18, KC[d.kind]);
  char b[12]; snprintf(b, sizeof(b), "%d/%d", (u.sel < n ? u.sel : 0) + 1, n);
  T(c, 235, 27, b, F_D12, K_MUT, TR_DATUM);
  int px = 6 + TW(c, d.code, F_B18) + 10;
  int w = TW(c, KIND[d.kind], F_D9) + 10;
  c.fillSmoothRoundRect(px, 31, w, 14, 7, KC[d.kind]);
  T(c, px + w / 2, 33, KIND[d.kind], F_D9, K_BG, TC_DATUM);
  const char* t = dtcText(d.code);
  bool honda = t && !strncmp(t, "Honda: ", 7);
  if (honda) { T(c, 6, 56, "Honda specific code", F_D9, K_REDL); t += 7; }
  else if (dtcIsMaker(d.code)) T(c, 6, 56, "Manufacturer specific code", F_D9, K_AMB);
  else T(c, 6, 56, dtcArea(d.code), F_D9, K_MUT);
  c.drawFastHLine(6, 69, 228, K_LINE);
  if (t) wrap(c, 6, 76, 228, t, F_D12, K_TXT, 15, 3);
  else wrap(c, 6, 76, 228, dtcIsMaker(d.code) ? "No description stored. Look it up in the workshop manual." : "No description stored for this code.", F_D12, K_MUT, 15, 3);
  hints(c, "read again", n > 1 ? "next code" : nullptr);
}

// ---------------------------------------------------------------- freeze frame
static void pgFreeze(Cv& c, const Ui& u) {
  header(c, u, "Freeze frame");
  if (offline(c, u)) return;
  if (obd.frzState <= 1) { centerMsg(c, u, "Reading", "freeze frame", K_MUT, true); return; }
  if (obd.frzState == 3) { centerMsg(c, u, "No freeze frame", "the ECU has none stored", K_MUT, false); hints(c, "read", nullptr); return; }
  char b[24]; snprintf(b, sizeof(b), "Stored with %s", obd.frzCode);
  T(c, 6, 25, b, F_D12, K_AMB);
  int idx[FRZ_N], m = 0;
  for (int i = 0; i < FRZ_N; i++) if (obd.frzHave[i]) idx[m++] = i;
  const int vis = 4, rh = 21, y0 = 41;
  int top = u.sel; if (top > m - vis) top = m - vis; if (top < 0) top = 0;
  for (int r = 0; r < vis && top + r < m; r++) {
    int i = idx[top + r], y = y0 + r * rh;
    const PidDef* p = findPid(FRZ_PIDS[i]);
    if (r) c.drawFastHLine(6, y - 2, 226, K_LINE);
    T(c, 6, y + 3, p->name, F_D12, K_MUT);
    const char* un = p->unit; float fv = conv(u, un, obd.frz[i]);
    fmtv(b, sizeof(b), fv, p->dec);
    valUnit(c, 232, y, b, F_B9, un, F_D9, K_TXT);
  }
  scrollbar(c, top, vis, m, y0, vis * rh - 4);
  hints(c, "read", m > vis ? "scroll" : nullptr);
}

// ---------------------------------------------------------------- readiness
// ids: 0-2 continuous monitors, 10-17 spark monitors (byte C bits), 20-27 diesel, 100+ = extra PID rows
static const char* const CONT[3] = {"Misfire", "Fuel system", "Components"};
static const char* const SPARK[8] = {"Catalyst", "Heated catalyst", "EVAP system", "Secondary air", "A/C refrigerant", "O2 sensor", "O2 sensor heater", "EGR system"};
static const char* const DIESEL[8] = {"NMHC catalyst", "NOx / SCR", "", "Boost pressure", "", "Exhaust gas sensor", "Particulate filter", "EGR / VVT"};
int readyRows(uint16_t* ids, bool* ok, int max) {
  int n = 0;
  if (obd.rdyState != 2) return 0;
  const uint8_t* r = obd.rdy;
  bool diesel = r[1] & 0x08;
  for (int i = 0; i < 3 && n < max; i++) if (r[1] & (1 << i)) { ids[n] = i; ok[n++] = !(r[1] & (0x10 << i)); }
  for (int i = 0; i < 8 && n < max; i++) {
    if (diesel && !DIESEL[i][0]) continue;
    if (r[2] & (1 << i)) { ids[n] = (diesel ? 20 : 10) + i; ok[n++] = !(r[3] & (1 << i)); }
  }
  return n;
}
static int readyCount(int& total) {
  uint16_t ids[20]; bool ok[20]; int n = readyRows(ids, ok, 20), k = 0;
  for (int i = 0; i < n; i++) k += ok[i];
  total = n; return k;
}
static void pgReady(Cv& c, const Ui& u) {
  header(c, u, "Readiness");
  if (offline(c, u)) return;
  if (obd.rdyState <= 1) { centerMsg(c, u, "Reading", "readiness monitors", K_MUT, true); return; }
  if (obd.rdyState == 3) { centerMsg(c, u, "No answer", "A: try again", K_AMB, false); hints(c, "read", nullptr); return; }
  uint16_t ids[24]; bool ok[24]; int n = readyRows(ids, ok, 20);
  int k = 0; for (int i = 0; i < n; i++) k += ok[i];
  // extra rows from PIDs
  float extra[3]; const char* xname[3]; int xn = 0;
  if (have(0x31, 60000)) { extra[xn] = u.mph ? obd.val[0x31] * 0.621371f : obd.val[0x31]; xname[xn++] = u.mph ? "Miles since clear" : "Km since clear"; }
  if (have(0x30, 60000)) { extra[xn] = obd.val[0x30]; xname[xn++] = "Warm-ups since clear"; }
  char b[32];
  bool all = k == n;
  int w = all ? 64 : 82;
  c.fillSmoothRoundRect(6, 25, w, 15, 7, all ? K_GRN : K_AMB);
  T(c, 6 + w / 2, 28, all ? "ALL DONE" : "NOT READY", F_D9, K_BG, TC_DATUM);
  snprintf(b, sizeof(b), "%d of %d complete", k, n);
  T(c, 6 + w + 8, 27, b, F_D12, K_TXT);
  const int vis = 4, rh = 20, y0 = 44, tot = n + xn;
  int top = u.sel; if (top > tot - vis) top = tot - vis; if (top < 0) top = 0;
  for (int r = 0; r < vis && top + r < tot; r++) {
    int i = top + r, y = y0 + r * rh;
    if (r) c.drawFastHLine(6, y - 2, 226, K_LINE);
    if (i < n) {
      uint16_t id = ids[i];
      const char* nm = id < 10 ? CONT[id] : id < 20 ? SPARK[id - 10] : DIESEL[id - 20];
      T(c, 6, y + 2, nm, F_D12, K_TXT);
      if (ok[i]) { c.fillSmoothCircle(222, y + 8, 6, RGB(20, 70, 35)); T(c, 210, y + 2, "OK", F_D12, K_GRN, TR_DATUM); c.drawWideLine(219, y + 8, 221, y + 11, 1.5f, K_GRN); c.drawWideLine(221, y + 11, 226, y + 5, 1.5f, K_GRN); }
      else T(c, 232, y + 2, "incomplete", F_D12, K_AMB, TR_DATUM);
    } else {
      T(c, 6, y + 2, xname[i - n], F_D12, K_MUT);
      snprintf(b, sizeof(b), "%d", (int)extra[i - n]);
      T(c, 232, y + 2, b, F_D12, K_TXT, TR_DATUM);
    }
  }
  scrollbar(c, top, vis, tot, y0, vis * rh - 4);
  hints(c, "read", tot > vis ? "scroll" : nullptr);
}

// ---------------------------------------------------------------- live data
static void pgLive(Cv& c, const Ui& u) {
  header(c, u, "Live data");
  if (offline(c, u)) return;
  const int vis = 4, rh = 25, y0 = 23;
  int top = u.sel; if (top > u.liveN - vis) top = u.liveN - vis; if (top < 0) top = 0;
  char b[16];
  for (int r = 0; r < vis && top + r < u.liveN; r++) {
    uint16_t pid = u.live[top + r]; int y = y0 + r * rh;
    const PidDef* p = findPid(pid);
    if (r) c.drawFastHLine(6, y - 1, 226, K_LINE);
    T(c, 6, y + 7, p->name, F_D12, K_MUT);
    const char* un = p->unit; float lv = conv(u, un, obd.val[pid]);
    if (have(pid, 5000)) fmtv(b, sizeof(b), lv, p->dec); else strcpy(b, "-");
    valUnit(c, 230, y + 2, b, F_B12, un, F_D9, K_TXT);
  }
  scrollbar(c, top, vis, u.liveN, y0, vis * rh - 2);
  hints(c, "up", "down");
}

// ---------------------------------------------------------------- mixture & O2
static void trimBar(Cv& c, int y, const char* name, uint16_t pid) {
  T(c, 6, y + 1, name, F_D12, K_MUT);
  int x0 = 52, w = 120, cx = x0 + w / 2;
  c.fillSmoothRoundRect(x0, y + 2, w, 10, 3, K_PANEL);
  c.drawFastVLine(cx, y, 14, K_MUT);
  char b[12];
  if (have(pid, 5000)) {
    float v = obd.val[pid]; float a = fabsf(v);
    uint16_t col = a <= 10 ? K_GRN : a <= 20 ? K_AMB : K_REDL;
    int len = (int)(fminf(a, 25) / 25 * (w / 2 - 1));
    if (v >= 0) c.fillRect(cx, y + 3, len, 8, col); else c.fillRect(cx - len, y + 3, len, 8, col);
    snprintf(b, sizeof(b), "%+.1f", v);
    valUnit(c, 232, y - 1, b, F_B9, "%", F_D9, col);
  } else T(c, 232, y + 1, "-", F_D12, K_MUT, TR_DATUM);
}
static void pgMix(Cv& c, const Ui& u) {
  header(c, u, "Mixture & O2");
  if (offline(c, u)) return;
  // O2 graph
  int gx = 32, gy = 25, gw = 202, gh = 44;
  c.fillSmoothRoundRect(gx, gy, gw, gh, 4, K_PANEL);
  int my = gy + gh - 2 - (int)(0.45f * (gh - 4));
  for (int x = gx + 4; x < gx + gw - 4; x += 6) c.drawFastHLine(x, my, 3, K_LINE);
  int prevx = -1, prevy = 0;
  for (int i = 0; i < u.o2N; i++) {
    int x = gx + 2 + i * (gw - 4) / (O2_N - 1);
    float v = u.o2[i]; if (v < 0) v = 0; if (v > 1) v = 1;
    int y = gy + gh - 2 - (int)(v * (gh - 4));
    if (prevx >= 0) c.drawWideLine(prevx, prevy, x, y, 1.0f, K_AMB);
    prevx = x; prevy = y;
  }
  T(c, 4, gy + 2, "rich", F_D9, K_HINT); T(c, 4, gy + gh - 10, "lean", F_D9, K_HINT); T(c, 4, my - 4, ".45", F_D9, K_LINE);
  char b[32];
  if (!obd.supported[0x14]) T(c, SCR_W / 2, gy + 16, "no O2 sensor data", F_D12, K_MUT, TC_DATUM);
  // line under graph
  if (have(0x14, 3000)) { snprintf(b, sizeof(b), "O2 %.2f V", obd.val[0x14]); T(c, 6, 73, b, F_D12, K_TXT); }
  snprintf(b, sizeof(b), "%d switches / 10 s", u.o2Sw);
  T(c, 234, 73, b, F_D12, u.o2Sw >= 5 ? K_GRN : u.o2Sw >= 2 ? K_AMB : K_MUT, TR_DATUM);
  trimBar(c, 90, "STFT", 0x06);
  trimBar(c, 106, "LTFT", 0x07);
  hints(c, "reset", nullptr);
  T(c, SCR_W - 3, 125, "hold 2500 rpm when warm", F_D9, K_HINT, TR_DATUM);
}

// ---------------------------------------------------------------- battery
static void pgBatt(Cv& c, const Ui& u) {
  header(c, u, "Battery");
  if (!obd.link) { offline(c, u); return; }
  bool run = engineRunning();
  char b[24];
  float v = obd.val[PSEUDO_VBAT];
  bool ok = have(PSEUDO_VBAT, 3000);
  const char* verdict = "-"; uint16_t vc = K_MUT;
  if (ok) {
    if (!run) {
      if (v >= 12.6f) { verdict = "Fully charged"; vc = K_GRN; }
      else if (v >= 12.4f) { verdict = "Good"; vc = K_GRN; }
      else if (v >= 12.2f) { verdict = "Half charged"; vc = K_AMB; }
      else { verdict = "Low, charge it"; vc = K_REDL; }
    } else {
      if (v > 14.8f) { verdict = "Overcharging"; vc = K_REDL; }
      else if (v >= 13.5f) { verdict = "Charging OK"; vc = K_GRN; }
      else if (v >= 13.2f) { verdict = "Charging low"; vc = K_AMB; }
      else { verdict = "Not charging"; vc = K_REDL; }
    }
  }
  if (ok) snprintf(b, sizeof(b), "%.1f", v); else strcpy(b, "--.-");
  T(c, 8, 28, b, F_D40, ok ? K_TXT : K_MUT);
  int w = TW(c, b, F_D40);
  T(c, 12 + w, 54, "V", F_D18, K_MUT);
  T(c, 234, 30, run ? "engine running" : "engine off", F_D12, K_MUT, TR_DATUM);
  T(c, 234, 50, verdict, F_B9, vc, TR_DATUM);
  c.drawFastHLine(6, 80, 228, K_LINE);
  auto cell = [&](int x, const char* name, float val, bool has, uint16_t col) {
    T(c, x, 85, name, F_D9, K_MUT);
    if (has) snprintf(b, sizeof(b), "%.1f V", val); else strcpy(b, "-");
    T(c, x, 98, b, F_B9, has ? col : K_MUT);
  };
  cell(6, "MINIMUM", u.vMin, u.vMin > 0, K_TXT);
  cell(84, "MAXIMUM", u.vMax, u.vMax > 0, K_TXT);
  uint16_t dc = u.startDip >= 10.0f ? K_GRN : u.startDip >= 9.6f ? K_AMB : K_REDL;
  cell(162, "START DIP", u.startDip, u.startDip > 0, dc);
  hints(c, "reset", nullptr);
  T(c, SCR_W - 3, 125, "start the engine to test", F_D9, K_HINT, TR_DATUM);
}

// ---------------------------------------------------------------- dashboards
static void dashDots(Cv& c, const Ui& u) {
  for (int i = 0; i < DASH_N; i++) c.fillCircle(SCR_W - 8 - (DASH_N - 1 - i) * 8, SCR_H - 5, 2, i == u.dashStyle ? K_TXT : K_LINE);
}
static void rpmSegments(Cv& c, int y, int h0, int h1, float rpm, float maxRpm, uint16_t redline, bool flash) {
  const int N = 30, x0 = 4, sw = 6, gap = 2;
  for (int i = 0; i < N; i++) {
    float r = (i + 1) * maxRpm / N;
    int h = h0 + (h1 - h0) * i / (N - 1);
    uint16_t on = r > redline ? K_REDL : r > redline - 1000 ? K_AMB : K_GRN;
    if (flash) on = K_REDL;
    float f = (rpm - (r - maxRpm / N)) / (maxRpm / N);      // the leading segment lights up gradually
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    uint16_t col = f >= 1 ? on : f <= 0 ? K_SEGOFF : mix565(on, K_SEGOFF, f);
    c.fillRect(x0 + i * (sw + gap), y + h1 - h, sw, h, col);
  }
}
static void miniVal(Cv& c, int x, int y, const char* name, uint16_t pid, const char* unit, int dec, uint16_t col = K_TXT) {
  T(c, x, y, name, F_D9, K_MUT);
  char b[12]; bool h = have(pid, 5000);
  if (h) fmtv(b, sizeof(b), obd.val[pid], dec); else strcpy(b, "-");
  c.setFont(F_B12); int w = c.textWidth(b);
  T(c, x, y + 11, b, F_B12, h ? col : K_MUT);
  if (h) {
    if (unit[0] == '*') { c.drawCircle(x + w + 4, y + 15, 2, K_MUT); T(c, x + w + 8, y + 17, unit + 1, F_D9, K_MUT); }
    else T(c, x + w + 3, y + 17, unit, F_D9, K_MUT);
  }
}
static void hBar(Cv& c, int y, const char* name, uint16_t pid, float lo, float hi, const char* unit, int dec, uint16_t col) {
  T(c, 6, y, name, F_D12, K_MUT);
  char b[12]; bool h = have(pid, 5000);
  if (h) fmtv(b, sizeof(b), obd.val[pid], dec); else strcpy(b, "-");
  valUnit(c, 234, y - 3, b, F_B12, unit, F_D9, h ? K_TXT : K_MUT);
  c.fillSmoothRoundRect(6, y + 17, 228, 6, 3, K_PANEL);
  if (h) { float f = (obd.val[pid] - lo) / (hi - lo); if (f < 0) f = 0; if (f > 1) f = 1; if (f > 0.02f) c.fillSmoothRoundRect(6, y + 17, (int)(228 * f), 6, 3, col); }
}
static uint16_t tempCol(float t, float cold, float hot) { return t < cold ? K_BLU : t > hot ? K_REDL : K_GRN; }
static void pgDash(Cv& c, const Ui& u) {
  if (!obd.ready) { header(c, u, "Dashboards"); offline(c, u); return; }
  float rpm = u.rpmShown;
  if (u.dashStyle == 0) {                                // digital: segment bar, big rpm, speed
    bool shift = rpm >= u.redline && (u.ms / 90) % 2;
    float maxR = ((u.redline + 1500) / 1000) * 1000.0f;
    rpmSegments(c, 4, 8, 22, rpm, maxR, u.redline, shift);
    char b[12]; snprintf(b, sizeof(b), "%d", (int)(rpm / 10) * 10);
    T(c, 136, 34, b, F_SEG, rpm >= u.redline ? K_REDL : K_TXT, TR_DATUM);
    T(c, 136, 82, "RPM", F_D9, K_MUT, TR_DATUM);
    c.drawFastVLine(146, 34, 56, K_LINE);
    bool hs = have(0x0D, 4000);
    snprintf(b, sizeof(b), "%d", hs ? (int)lroundf(u.mph ? u.spdShown * 0.621371f : u.spdShown) : 0);
    T(c, 234, 36, b, F_D40, hs ? K_TXT : K_MUT, TR_DATUM);
    T(c, 234, 82, u.mph ? "MPH" : "KM/H", F_D9, K_MUT, TR_DATUM);
    c.drawFastHLine(4, 96, 232, K_LINE);
    miniVal(c, 6, 100, "COOLANT", 0x05, "*C", 0, have(0x05) ? tempCol(obd.val[0x05], 60, 105) : K_TXT);
    miniVal(c, 84, 100, "THROTTLE", 0x11, "%", 0);
    miniVal(c, 162, 100, "BATTERY", PSEUDO_VBAT, "V", 1);
  } else {                                               // gauges: four bars
    T(c, 5, 3, "GAUGES", F_D9, K_MUT);
    const int y0 = 17, rp = 28;
    hBar(c, y0, "Coolant", 0x05, 40, 120, "*C", 0, have(0x05) ? tempCol(obd.val[0x05], 60, 105) : K_GRN);
    if (obd.supported[0x5C]) hBar(c, y0 + rp, "Oil", 0x5C, 40, 140, "*C", 0, have(0x5C) ? tempCol(obd.val[0x5C], 70, 125) : K_GRN);
    else hBar(c, y0 + rp, "Intake air", 0x0F, -10, 70, "*C", 0, have(0x0F) && obd.val[0x0F] > 50 ? K_AMB : K_BLU);
    hBar(c, y0 + 2 * rp, "Engine load", 0x04, 0, 100, "%", 0, K_AMB);
    if (obd.supported[0x0B]) hBar(c, y0 + 3 * rp, "Intake pressure", 0x0B, 20, 105, "kPa", 0, K_BLU);
    else hBar(c, y0 + 3 * rp, "Throttle", 0x11, 0, 100, "%", 0, K_BLU);
  }
  dashDots(c, u);
}

// ---------------------------------------------------------------- clear codes
static void pgClear(Cv& c, const Ui& u) {
  header(c, u, "Clear codes");
  if (offline(c, u)) return;
  uint8_t st = obd.clrState;
  if (st == 1) { centerMsg(c, u, "Clearing...", "do not switch off", K_AMB, true); return; }
  if (st == 2) { centerMsg(c, u, "Codes cleared", obd.dtcN ? "but some codes came back" : "readiness tests start again", obd.dtcN ? K_AMB : K_GRN, false); hints(c, "ok", nullptr); return; }
  if (st == 3) { centerMsg(c, u, "Clearing failed", "the ECU did not confirm", K_REDL, false); hints(c, "hold: retry", nullptr); return; }
  // warning
  int tx = 10, ty = 28;
  c.fillTriangle(tx + 16, ty, tx, ty + 28, tx + 32, ty + 28, K_AMB);
  c.fillRect(tx + 15, ty + 9, 3, 11, K_BG); c.fillRect(tx + 15, ty + 22, 3, 3, K_BG);
  T(c, 52, 26, "Clears fault codes,", F_D12, K_TXT);
  T(c, 52, 41, "freeze frame and", F_D12, K_TXT);
  T(c, 52, 56, "readiness tests.", F_D12, K_TXT);
  char b[32]; snprintf(b, sizeof(b), "%d code%s stored now", obd.dtcN, obd.dtcN == 1 ? "" : "s");
  T(c, 52, 73, obd.dtcState == 2 ? b : "codes not read yet", F_D9, K_MUT);
  c.fillSmoothRoundRect(6, 94, 228, 22, 5, K_PANEL);
  if (u.holdPct >= 0) {
    int w = (int)(228 * u.holdPct);
    if (w > 6) c.fillSmoothRoundRect(6, 94, w, 22, 5, K_RED);
    T(c, SCR_W / 2, 99, "keep holding...", F_D12, RGB(255, 255, 255), TC_DATUM);
  } else T(c, SCR_W / 2, 99, "Hold A for 3 s to clear", F_D12, K_TXT, TC_DATUM);
  T(c, SCR_W / 2, 123, "ignition on", F_D9, K_HINT, TC_DATUM);
}

// ---------------------------------------------------------------- connection
static void pgConn(Cv& c, const Ui& u) {
  header(c, u, "Connection");
  char st[44], ad[40], el[28], pr[44], vin[20], os[28];
  LOCK();
  strlcpy(st, obd.status, sizeof(st)); strlcpy(ad, obd.adapter, sizeof(ad)); strlcpy(el, obd.elm, sizeof(el));
  strlcpy(pr, obd.proto, sizeof(pr)); strlcpy(vin, obd.vin, sizeof(vin)); strlcpy(os, obd.obdStd, sizeof(os));
  UNLOCK();
  T(c, 6, 24, st[0] ? st : "-", F_B9, obd.statusCol);
  int y = 46; const int rh = 13;
  auto row = [&](const char* n, const char* v) {
    T(c, 6, y, n, F_D9, K_MUT);
    c.setFont(F_D9); char t[48]; strlcpy(t, v[0] ? v : "-", sizeof(t));
    while (c.textWidth(t) > 172 && strlen(t) > 3) t[strlen(t) - 1] = 0;
    T(c, 60, y, t, F_D9, K_TXT);
    y += rh;
  };
  row("Mode", MODE_TXT[cfgMode]);
  row("Adapter", ad);
  row("ELM", el);
  row("Protocol", pr);
  row("VIN", obd.vinState == 3 ? "not supported" : vin);
  row("Standard", os);
  hints(c, "mode", nullptr);
  T(c, SCR_W - 3, 125, "hold A: scan", F_D9, K_MUT, TR_DATUM);
}

// ---------------------------------------------------------------- settings
static void setValue(const Ui& u, int i, char* b, int n) {
  static const char* BRT[4] = {"25 %", "50 %", "75 %", "100 %"};
  static const char* AOT[3] = {"never", "10 min", "30 min"};
  switch (i) {
    case 0: strlcpy(b, BRT[u.bright & 3], n); break;
    case 1: strlcpy(b, u.flip ? "flipped" : "normal", n); break;
    case 2: strlcpy(b, u.beep ? "on" : "off", n); break;
    case 3: snprintf(b, n, "%u rpm", u.redline); break;
    case 4: strlcpy(b, AOT[u.autoOff % 3], n); break;
    case 5: strlcpy(b, u.mph ? "mph" : "km/h", n); break;
    default: strlcpy(b, FW_VER, n); break;
  }
}
static void pgSet(Cv& c, const Ui& u) {
  header(c, u, "Settings");
  const int y0 = 24, rh = 24, vis = 4;
  int top = u.sel - 1; if (top < 0) top = 0; if (top > SET_N - vis) top = SET_N - vis;
  char b[20];
  for (int i = 0; i < vis; i++) {
    int k = top + i, y = y0 + i * rh; bool s = k == u.sel;
    if (s) c.fillSmoothRoundRect(3, y, 230, rh - 2, 5, K_PANEL);
    if (s) c.fillRect(3, y + 4, 3, rh - 10, K_RED);
    T(c, 12, y + 5, SET_TXT[k], F_D12, s ? K_TXT : K_MUT);
    setValue(u, k, b, sizeof(b));
    T(c, 226, y + 3, b, F_B9, s ? RGB(255, 255, 255) : K_TXT, TR_DATUM);
  }
  scrollbar(c, top, vis, SET_N, y0, vis * rh - 2);
  hints(c, u.sel < SET_N - 1 ? "change" : nullptr, "next");
}

static void pgOff(Cv& c, const Ui& u) {
  centerMsg(c, u, "Switching off", "no car seen for a while", K_MUT, false);
}

void drawPage(Cv& c, const Ui& u) {
  c.fillScreen(K_BG);
  switch (u.page) {
    case P_MENU:   pgMenu(c, u); break;
    case P_STATUS: pgStatus(c, u); break;
    case P_DTC:    pgDtc(c, u); break;
    case P_FREEZE: pgFreeze(c, u); break;
    case P_READY:  pgReady(c, u); break;
    case P_LIVE:   pgLive(c, u); break;
    case P_MIX:    pgMix(c, u); break;
    case P_BATT:   pgBatt(c, u); break;
    case P_DASH:   pgDash(c, u); break;
    case P_CLEAR:  pgClear(c, u); break;
    case P_CONN:   pgConn(c, u); break;
    case P_SET:    pgSet(c, u); break;
    case P_OFF:    pgOff(c, u); break;
  }
}
