// Renders every StickOBD page with sample data to shots/*.raw (render.sh turns them into PNG)
#include "screens.h"
#include <string>
Obd obd; SemaphoreHandle_t obdMtx;
volatile bool rqDtc, rqClear, rqFreeze, rqReady, rqVin, rqScan, rqReconnect;
volatile uint8_t cfgMode = 0;
const char* const MODE_TXT[3] = {"Auto", "BLE", "Wi-Fi"};
volatile uint16_t wantPids[WANT_MAX]; volatile int wantN;
static uint32_t now = 100000;
uint32_t millis() { return now; }
bool fresh(uint16_t pid, uint32_t ms) { return obd.valT[pid] && now - obd.valT[pid] < ms; }
bool engineRunning() { return fresh(0x0C, 3000) && obd.val[0x0C] > 400; }
static void setv(uint16_t p, float v) { obd.val[p] = v; obd.valT[p] = now - 100; obd.supported[p] = true; }
static void shot(lgfx::LGFX_Sprite& c, const Ui& u, const char* name) {
  drawPage(c, u);
  std::string f = std::string("shots/") + name + ".raw";
  FILE* fp = fopen(f.c_str(), "wb");
  const uint16_t* p = (const uint16_t*)c.getBuffer();
  for (int i = 0; i < SCR_W * SCR_H; i++) { uint16_t v = __builtin_bswap16(p[i]); uint8_t rgb[3] = {(uint8_t)((v >> 8) & 0xF8), (uint8_t)((v >> 3) & 0xFC), (uint8_t)(v << 3)}; fwrite(rgb, 1, 3, fp); }
  fclose(fp);
}
int main() {
  lgfx::LGFX_Sprite c; c.setColorDepth(16); c.createSprite(SCR_W, SCR_H);
  Ui u; u.ms = now; u.battPct = 72;
  // offline
  strcpy(obd.status, "Searching BLE..."); obd.statusCol = 0x94B2;
  u.page = P_STATUS; shot(c, u, "00_offline");
  // connected, K-line Civic with FakeOBD-like data
  obd.link = 2; obd.ready = true; strcpy(obd.status, "Connected"); obd.statusCol = 0x07E0;
  strcpy(obd.adapter, "OBDBLE"); strcpy(obd.elm, "ELM327 v1.5"); strcpy(obd.proto, "ISO 9141-2");
  strcpy(obd.obdStd, "OBD-II (CARB)"); obd.vinState = 3;
  setv(0x0C, 3420); setv(0x0D, 87); setv(0x05, 88); setv(0x0F, 24); setv(0x04, 46); setv(0x11, 22);
  setv(0x0B, 58); setv(0x0E, 18.5f); setv(0x06, 2.3f); setv(0x07, -6.3f); setv(0x14, 0.71f); setv(0x15, 0.62f);
  setv(PSEUDO_VBAT, 14.1f); setv(0x31, 412); setv(0x30, 23); setv(0x01, 0x81);
  obd.milOn = true; obd.dtcState = 2; obd.dtcN = 3;
  strcpy(obd.dtc[0].code, "P0133"); obd.dtc[0].kind = DK_STORED;
  strcpy(obd.dtc[1].code, "P1259"); obd.dtc[1].kind = DK_STORED;
  strcpy(obd.dtc[2].code, "P0420"); obd.dtc[2].kind = DK_PENDING;
  obd.rdyState = 2; obd.rdy[0] = 0x82; obd.rdy[1] = 0x07; obd.rdy[2] = 0x65; obd.rdy[3] = 0x21;   // cat, evap, O2, O2 heater; cat + O2 heater... incomplete
  obd.frzState = 2; strcpy(obd.frzCode, "P0133");
  float fz[FRZ_N] = {2450, 72, 88, 36, 48, 18, 12.0f, 6.0f, 22, 24};
  for (int i = 0; i < FRZ_N; i++) { obd.frz[i] = fz[i]; obd.frzHave[i] = true; }
  for (uint16_t p : {0x0C, 0x0D, 0x05, 0x0F, 0x04, 0x11, 0x0B, 0x0E, 0x06, 0x07, 0x14, 0x15}) u.live[u.liveN++] = p;
  u.live[u.liveN++] = PSEUDO_VBAT;
  for (int i = 0; i < O2_N; i++) u.o2[i] = 0.45f + 0.38f * sinf(i * 0.55f) * (i % 9 < 7 ? 1 : 0.6f);
  u.o2N = O2_N; u.o2Sw = 8;
  u.page = P_MENU; u.menuSel = 0; shot(c, u, "01_menu");
  u.page = P_STATUS; shot(c, u, "02_overview");
  u.page = P_DTC; u.sel = 0; shot(c, u, "03_dtc_p0133");
  u.sel = 1; shot(c, u, "04_dtc_p1259");
  u.sel = 2; shot(c, u, "05_dtc_pending");
  u.page = P_FREEZE; u.sel = 0; shot(c, u, "06_freeze");
  u.page = P_READY; u.sel = 0; shot(c, u, "07_readiness");
  u.page = P_LIVE; u.sel = 0; shot(c, u, "08_live");
  u.page = P_MIX; shot(c, u, "09_mixture");
  u.page = P_BATT; u.vMin = 10.3f; u.vMax = 14.3f; u.startDip = 10.3f; shot(c, u, "10_battery");
  u.rpmShown = 3420; u.spdShown = 87; u.page = P_DASH; u.dashStyle = 0; shot(c, u, "11_dash_digital");
  setv(0x0C, 7250); u.rpmShown = 7180; u.ms = 0; shot(c, u, "12_dash_shift"); setv(0x0C, 3420); u.ms = now;
  u.dashStyle = 1; shot(c, u, "13_dash_gauges");
  setv(0x0C, 0); obd.valT[0x0C] = 0; setv(PSEUDO_VBAT, 12.5f);
  u.page = P_CLEAR; shot(c, u, "15_clear");
  u.holdPct = 0.55f; shot(c, u, "16_clear_holding"); u.holdPct = -1;
  u.page = P_CONN; shot(c, u, "17_connection");
  u.page = P_SET; u.sel = 0; shot(c, u, "18_settings"); u.sel = 5; u.mph = 1; shot(c, u, "20_settings_mph"); u.page = P_DASH; u.dashStyle = 0; u.rpmShown = 3420; u.spdShown = 87; shot(c, u, "21_dash_mph"); u.page = P_LIVE; u.sel = 0; shot(c, u, "22_live_mph"); u.mph = 0;
  obd.dtcN = 0; obd.milOn = false; u.page = P_DTC; u.sel = 0; shot(c, u, "19_dtc_none");
  return 0;
}
