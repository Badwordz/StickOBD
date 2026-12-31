// StickOBD - mode 01 PID table (decoding as in SAE J1979)
#include "common.h"

#define A ((float)d[0])
#define B ((float)d[1])
#define PD(expr) [](const uint8_t* d) -> float { return (expr); }

const PidDef PIDS[] = {
  {0x01, "MIL status",       "",     1, 0, PD(A)},
  {0x04, "Engine load",      "%",    1, 0, PD(A * 100 / 255)},
  {0x05, "Coolant",          "*C",   1, 0, PD(A - 40)},
  {0x06, "Short trim B1",    "%",    1, 1, PD((A - 128) * 100 / 128)},
  {0x07, "Long trim B1",     "%",    1, 1, PD((A - 128) * 100 / 128)},
  {0x08, "Short trim B2",    "%",    1, 1, PD((A - 128) * 100 / 128)},
  {0x09, "Long trim B2",     "%",    1, 1, PD((A - 128) * 100 / 128)},
  {0x0A, "Fuel pressure",    "kPa",  1, 0, PD(A * 3)},
  {0x0B, "Intake pressure",  "kPa",  1, 0, PD(A)},
  {0x0C, "Engine speed",     "rpm",  2, 0, PD((A * 256 + B) / 4)},
  {0x0D, "Vehicle speed",    "km/h", 1, 0, PD(A)},
  {0x0E, "Ignition timing",  "*",    1, 1, PD(A / 2 - 64)},
  {0x0F, "Intake air",       "*C",   1, 0, PD(A - 40)},
  {0x10, "Air flow (MAF)",   "g/s",  2, 1, PD((A * 256 + B) / 100)},
  {0x11, "Throttle",         "%",    1, 0, PD(A * 100 / 255)},
  {0x14, "O2 B1S1",          "V",    2, 2, PD(A / 200)},
  {0x15, "O2 B1S2",          "V",    2, 2, PD(A / 200)},
  {0x18, "O2 B2S1",          "V",    2, 2, PD(A / 200)},
  {0x19, "O2 B2S2",          "V",    2, 2, PD(A / 200)},
  {0x1F, "Run time",         "s",    2, 0, PD(A * 256 + B)},
  {0x21, "Distance w/ MIL",  "km",   2, 0, PD(A * 256 + B)},
  {0x2F, "Fuel level",       "%",    1, 0, PD(A * 100 / 255)},
  {0x30, "Warm-ups (clear)", "",     1, 0, PD(A)},
  {0x31, "Dist. since clear","km",   2, 0, PD(A * 256 + B)},
  {0x33, "Baro pressure",    "kPa",  1, 0, PD(A)},
  {0x3C, "Catalyst temp",    "*C",   2, 0, PD((A * 256 + B) / 10 - 40)},
  {0x42, "ECU voltage",      "V",    2, 2, PD((A * 256 + B) / 1000)},
  {0x43, "Absolute load",    "%",    2, 0, PD((A * 256 + B) * 100 / 255)},
  {0x44, "Lambda target",    "",     2, 3, PD((A * 256 + B) / 32768)},
  {0x45, "Rel. throttle",    "%",    1, 0, PD(A * 100 / 255)},
  {0x46, "Ambient air",      "*C",   1, 0, PD(A - 40)},
  {0x4D, "Time w/ MIL",      "min",  2, 0, PD(A * 256 + B)},
  {0x4E, "Time since clear", "min",  2, 0, PD(A * 256 + B)},
  {0x5C, "Oil temp",         "*C",   1, 0, PD(A - 40)},
  {0x5E, "Fuel rate",        "L/h",  2, 1, PD((A * 256 + B) / 20)},
  {PSEUDO_VBAT, "Battery",   "V",    0, 1, nullptr},
};
#undef A
#undef B
#undef PD
const int NUM_PIDS = sizeof(PIDS) / sizeof(PIDS[0]);

const PidDef* findPid(uint16_t pid) {
  for (int i = 0; i < NUM_PIDS; i++) if (PIDS[i].pid == pid) return &PIDS[i];
  return nullptr;
}

// freeze frame: rpm, speed, coolant, load, MAP, throttle, trims, intake air, timing
const uint8_t FRZ_PIDS[FRZ_N] = {0x0C, 0x0D, 0x05, 0x04, 0x0B, 0x11, 0x06, 0x07, 0x0F, 0x0E};
