// StickOBD - drawing of all pages (no hardware access here, so the same code renders on a PC for screenshots)
#pragma once
#include "common.h"
#ifdef HOST_RENDER
#include <lgfx/v1/LGFX_Sprite.hpp>
#else
#include <M5GFX.h>
#endif
typedef lgfx::LGFX_Sprite Cv;

#define SCR_W 240
#define SCR_H 135

enum Page : uint8_t { P_MENU, P_STATUS, P_DTC, P_FREEZE, P_READY, P_LIVE, P_MIX, P_BATT, P_DASH, P_CLEAR, P_CONN, P_SET, P_OFF };

#define MENU_N 11
extern const uint8_t MENU_PAGE[MENU_N];
extern const char* const MENU_TXT[MENU_N];

#define SET_N 7
#define DASH_N 2
#define O2_N 110

struct Ui {
  uint8_t  page = P_MENU;
  int      menuSel = 0;
  int      sel = 0;                // selected item / scroll position on the current page
  uint8_t  dashStyle = 0;
  float    holdPct = -1;           // Clear codes: progress of holding A (0..1), -1 = not pressed
  uint32_t ms = 0;                 // time, for blinking and animation
  float    rpmShown = 0, spdShown = 0;   // smoothed for the dashboards (spring + prediction, as on HondaOBD Dash)
  // settings
  uint8_t  bright = 2, flip = 0, beep = 1, autoOff = 1, mph = 0;
  uint16_t redline = 7000;
  // stick battery
  uint8_t  battPct = 100;
  bool     charging = false;
  // battery test
  float    vMin = 0, vMax = 0, startDip = 0;
  // mixture
  float    o2[O2_N];
  int      o2N = 0, o2Sw = 0;
  // live data: supported PIDs in list order
  uint16_t live[48];
  int      liveN = 0;
};

void drawPage(Cv& c, const Ui& u);
int  readyRows(uint16_t* ids, bool* ok, int max);   // rows of the readiness page (shared with the scroll logic)
const char* const* setNames();
