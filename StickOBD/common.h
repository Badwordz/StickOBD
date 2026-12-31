// StickOBD - shared definitions between the OBD task (obd.cpp) and the screen (ui.cpp)
#pragma once
#include <Arduino.h>

#define FW_NAME "StickOBD"
#define FW_VER  "1.0.0"

// ---------------------------------------------------------------- PIDs (mode 01)
#define PSEUDO_VBAT 0x100                               // battery voltage measured by the adapter (ATRV)
struct PidDef { uint16_t pid; const char* name; const char* unit; uint8_t bytes; uint8_t dec; float (*fn)(const uint8_t*); };
extern const PidDef PIDS[];
extern const int NUM_PIDS;
const PidDef* findPid(uint16_t pid);

// ---------------------------------------------------------------- fault codes
enum : uint8_t { DK_STORED = 0, DK_PENDING = 1, DK_PERM = 2 };
struct Dtc { char code[6]; uint8_t kind; };
#define MAX_DTC 24
#define FRZ_N 10
extern const uint8_t FRZ_PIDS[FRZ_N];

// state of a read: 0 = not yet, 1 = busy, 2 = done, 3 = no answer / not supported
struct Obd {
  volatile uint8_t link;                                // 0 = none, 2 = BLE, 3 = Wi-Fi
  volatile bool    ready;                               // the ECU answers
  char     status[44];
  uint16_t statusCol;
  char     adapter[40], elm[28], proto[44];
  bool     isCan;
  bool     supported[0x101];
  volatile float    val[0x101];
  volatile uint32_t valT[0x101];
  // fault codes
  Dtc      dtc[MAX_DTC];
  int      dtcN;
  volatile uint8_t dtcState;
  volatile uint32_t dtcSeq;                             // counts up after every successful read
  bool     milOn;
  int      milCount;                                    // number of codes according to PID 01
  // readiness monitors (mode 01 PID 01)
  uint8_t  rdy[4];
  volatile uint8_t rdyState;
  // freeze frame (mode 02)
  char     frzCode[6];
  float    frz[FRZ_N];
  bool     frzHave[FRZ_N];
  volatile uint8_t frzState;
  // vehicle (mode 09 / PID 1C)
  char     vin[20], obdStd[28];
  volatile uint8_t vinState;
  // clearing: 0 = idle, 1 = busy, 2 = cleared, 3 = failed, 4 = engine running
  volatile uint8_t clrState;
  // log lines for the connection page
  char     log[5][48];
  int      logN;
};
extern Obd obd;
extern SemaphoreHandle_t obdMtx;
#define LOCK()   xSemaphoreTake(obdMtx, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(obdMtx)

// requests from the screen to the OBD task
extern volatile bool rqDtc, rqClear, rqFreeze, rqReady, rqVin, rqScan, rqReconnect;
extern volatile bool obdQuiet;                          // dashboard open: skip the periodic fault-code read
extern volatile uint8_t cfgMode;                        // 0 = auto, 1 = BLE, 2 = Wi-Fi
extern const char* const MODE_TXT[3];
#define WANT_MAX 10
extern volatile uint16_t wantPids[WANT_MAX];            // the PIDs the current page wants to see
extern volatile int wantN;

void obdStart();
void obdLog(const char* fmt, ...);
bool fresh(uint16_t pid, uint32_t ms);
bool engineRunning();

// ---------------------------------------------------------------- fault code text (dtcdb.cpp)
const char* dtcText(const char* code);                  // SAE description, or nullptr
const char* dtcArea(const char* code);                  // system the code belongs to
bool        dtcIsMaker(const char* code);               // manufacturer code (P1xxx etc.)
