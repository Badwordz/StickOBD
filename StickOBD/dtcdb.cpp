// StickOBD - descriptions of common fault codes (SAE J2012 generic P0 codes, plus Honda P1 codes).
// Codes that are not in the list still get the system they belong to, from their digits.
#include "common.h"

struct DtcDef { uint16_t c; const char* t; };

// sorted by code
static const DtcDef DB[] = {
  {0x0100, "Mass air flow circuit malfunction"},
  {0x0101, "Mass air flow circuit range/performance"},
  {0x0102, "Mass air flow circuit low input"},
  {0x0103, "Mass air flow circuit high input"},
  {0x0105, "MAP/barometric pressure circuit malfunction"},
  {0x0106, "MAP/barometric pressure circuit range/performance"},
  {0x0107, "MAP/barometric pressure circuit low input"},
  {0x0108, "MAP/barometric pressure circuit high input"},
  {0x0110, "Intake air temperature circuit malfunction"},
  {0x0111, "Intake air temperature circuit range/performance"},
  {0x0112, "Intake air temperature circuit low input"},
  {0x0113, "Intake air temperature circuit high input"},
  {0x0115, "Engine coolant temperature circuit malfunction"},
  {0x0116, "Engine coolant temperature circuit range/performance"},
  {0x0117, "Engine coolant temperature circuit low input"},
  {0x0118, "Engine coolant temperature circuit high input"},
  {0x0120, "Throttle position sensor A circuit malfunction"},
  {0x0121, "Throttle position sensor A range/performance"},
  {0x0122, "Throttle position sensor A circuit low input"},
  {0x0123, "Throttle position sensor A circuit high input"},
  {0x0125, "Insufficient coolant temperature for closed loop fuel control"},
  {0x0128, "Coolant thermostat: temperature below regulating temperature"},
  {0x0130, "O2 sensor circuit malfunction (bank 1 sensor 1)"},
  {0x0131, "O2 sensor circuit low voltage (bank 1 sensor 1)"},
  {0x0132, "O2 sensor circuit high voltage (bank 1 sensor 1)"},
  {0x0133, "O2 sensor circuit slow response (bank 1 sensor 1)"},
  {0x0134, "O2 sensor circuit no activity detected (bank 1 sensor 1)"},
  {0x0135, "O2 sensor heater circuit malfunction (bank 1 sensor 1)"},
  {0x0136, "O2 sensor circuit malfunction (bank 1 sensor 2)"},
  {0x0137, "O2 sensor circuit low voltage (bank 1 sensor 2)"},
  {0x0138, "O2 sensor circuit high voltage (bank 1 sensor 2)"},
  {0x0139, "O2 sensor circuit slow response (bank 1 sensor 2)"},
  {0x0140, "O2 sensor circuit no activity detected (bank 1 sensor 2)"},
  {0x0141, "O2 sensor heater circuit malfunction (bank 1 sensor 2)"},
  {0x0150, "O2 sensor circuit malfunction (bank 2 sensor 1)"},
  {0x0151, "O2 sensor circuit low voltage (bank 2 sensor 1)"},
  {0x0152, "O2 sensor circuit high voltage (bank 2 sensor 1)"},
  {0x0153, "O2 sensor circuit slow response (bank 2 sensor 1)"},
  {0x0154, "O2 sensor circuit no activity detected (bank 2 sensor 1)"},
  {0x0155, "O2 sensor heater circuit malfunction (bank 2 sensor 1)"},
  {0x0156, "O2 sensor circuit malfunction (bank 2 sensor 2)"},
  {0x0157, "O2 sensor circuit low voltage (bank 2 sensor 2)"},
  {0x0158, "O2 sensor circuit high voltage (bank 2 sensor 2)"},
  {0x0159, "O2 sensor circuit slow response (bank 2 sensor 2)"},
  {0x0160, "O2 sensor circuit no activity detected (bank 2 sensor 2)"},
  {0x0161, "O2 sensor heater circuit malfunction (bank 2 sensor 2)"},
  {0x0170, "Fuel trim malfunction (bank 1)"},
  {0x0171, "System too lean (bank 1)"},
  {0x0172, "System too rich (bank 1)"},
  {0x0173, "Fuel trim malfunction (bank 2)"},
  {0x0174, "System too lean (bank 2)"},
  {0x0175, "System too rich (bank 2)"},
  {0x0190, "Fuel rail pressure sensor circuit malfunction"},
  {0x0191, "Fuel rail pressure sensor range/performance"},
  {0x0192, "Fuel rail pressure sensor circuit low input"},
  {0x0193, "Fuel rail pressure sensor circuit high input"},
  {0x0200, "Injector circuit malfunction"},
  {0x0201, "Injector circuit malfunction, cylinder 1"},
  {0x0202, "Injector circuit malfunction, cylinder 2"},
  {0x0203, "Injector circuit malfunction, cylinder 3"},
  {0x0204, "Injector circuit malfunction, cylinder 4"},
  {0x0205, "Injector circuit malfunction, cylinder 5"},
  {0x0206, "Injector circuit malfunction, cylinder 6"},
  {0x0217, "Engine overtemperature condition"},
  {0x0219, "Engine overspeed condition"},
  {0x0220, "Throttle position sensor B circuit malfunction"},
  {0x0230, "Fuel pump primary circuit malfunction"},
  {0x0234, "Turbo/supercharger overboost condition"},
  {0x0299, "Turbo/supercharger underboost condition"},
  {0x0300, "Random/multiple cylinder misfire detected"},
  {0x0301, "Cylinder 1 misfire detected"},
  {0x0302, "Cylinder 2 misfire detected"},
  {0x0303, "Cylinder 3 misfire detected"},
  {0x0304, "Cylinder 4 misfire detected"},
  {0x0305, "Cylinder 5 misfire detected"},
  {0x0306, "Cylinder 6 misfire detected"},
  {0x0325, "Knock sensor 1 circuit malfunction (bank 1)"},
  {0x0326, "Knock sensor 1 circuit range/performance (bank 1)"},
  {0x0327, "Knock sensor 1 circuit low input (bank 1)"},
  {0x0328, "Knock sensor 1 circuit high input (bank 1)"},
  {0x0335, "Crankshaft position sensor A circuit malfunction"},
  {0x0336, "Crankshaft position sensor A range/performance"},
  {0x0337, "Crankshaft position sensor A circuit low input"},
  {0x0338, "Crankshaft position sensor A circuit high input"},
  {0x0339, "Crankshaft position sensor A circuit intermittent"},
  {0x0340, "Camshaft position sensor A circuit malfunction"},
  {0x0341, "Camshaft position sensor A range/performance"},
  {0x0342, "Camshaft position sensor A circuit low input"},
  {0x0343, "Camshaft position sensor A circuit high input"},
  {0x0351, "Ignition coil A primary/secondary circuit malfunction"},
  {0x0352, "Ignition coil B primary/secondary circuit malfunction"},
  {0x0353, "Ignition coil C primary/secondary circuit malfunction"},
  {0x0354, "Ignition coil D primary/secondary circuit malfunction"},
  {0x0400, "Exhaust gas recirculation (EGR) flow malfunction"},
  {0x0401, "EGR flow insufficient detected"},
  {0x0402, "EGR flow excessive detected"},
  {0x0403, "EGR circuit malfunction"},
  {0x0404, "EGR circuit range/performance"},
  {0x0405, "EGR sensor A circuit low"},
  {0x0406, "EGR sensor A circuit high"},
  {0x0410, "Secondary air injection system malfunction"},
  {0x0420, "Catalyst system efficiency below threshold (bank 1)"},
  {0x0421, "Warm-up catalyst efficiency below threshold (bank 1)"},
  {0x0430, "Catalyst system efficiency below threshold (bank 2)"},
  {0x0440, "Evaporative emission (EVAP) system malfunction"},
  {0x0441, "EVAP system incorrect purge flow"},
  {0x0442, "EVAP system leak detected (small leak)"},
  {0x0443, "EVAP purge control valve circuit malfunction"},
  {0x0446, "EVAP vent control circuit malfunction"},
  {0x0451, "EVAP pressure sensor range/performance"},
  {0x0452, "EVAP pressure sensor low input"},
  {0x0453, "EVAP pressure sensor high input"},
  {0x0455, "EVAP system leak detected (gross leak)"},
  {0x0456, "EVAP system leak detected (very small leak)"},
  {0x0457, "EVAP system leak detected (fuel cap loose/off)"},
  {0x0460, "Fuel level sensor circuit malfunction"},
  {0x0480, "Cooling fan 1 control circuit malfunction"},
  {0x0491, "Secondary air injection system (bank 1)"},
  {0x0500, "Vehicle speed sensor malfunction"},
  {0x0501, "Vehicle speed sensor range/performance"},
  {0x0505, "Idle control system malfunction"},
  {0x0506, "Idle control system rpm lower than expected"},
  {0x0507, "Idle control system rpm higher than expected"},
  {0x0520, "Engine oil pressure sensor/switch circuit malfunction"},
  {0x0530, "A/C refrigerant pressure sensor circuit malfunction"},
  {0x0560, "System voltage malfunction"},
  {0x0562, "System voltage low"},
  {0x0563, "System voltage high"},
  {0x0600, "Serial communication link malfunction"},
  {0x0601, "Internal control module memory checksum error"},
  {0x0602, "Control module programming error"},
  {0x0603, "Internal control module keep alive memory (KAM) error"},
  {0x0604, "Internal control module RAM error"},
  {0x0605, "Internal control module ROM error"},
  {0x0606, "Control module processor fault"},
  {0x0700, "Transmission control system malfunction"},
  {0x0705, "Transmission range sensor circuit malfunction"},
  {0x0715, "Input/turbine speed sensor circuit malfunction"},
  {0x0720, "Output speed sensor circuit malfunction"},
  {0x0730, "Incorrect gear ratio"},
  {0x0740, "Torque converter clutch circuit malfunction"},
  {0x0750, "Shift solenoid A malfunction"},
  {0x0755, "Shift solenoid B malfunction"},
  {0x0760, "Shift solenoid C malfunction"},
  // Honda
  {0x1128, "Honda: MAP signal lower than expected"},
  {0x1129, "Honda: MAP signal higher than expected"},
  {0x1149, "Honda: primary O2 (A/F) sensor range/performance"},
  {0x1162, "Honda: primary O2 (A/F) sensor circuit malfunction"},
  {0x1259, "Honda: VTEC system malfunction"},
  {0x1297, "Honda: electrical load detector circuit low input"},
  {0x1298, "Honda: electrical load detector circuit high input"},
  {0x1361, "Honda: TDC sensor intermittent interruption"},
  {0x1362, "Honda: TDC sensor no signal"},
  {0x1381, "Honda: cylinder position sensor intermittent interruption"},
  {0x1382, "Honda: cylinder position sensor no signal"},
  {0x1456, "Honda: EVAP system leak (fuel tank side)"},
  {0x1457, "Honda: EVAP system leak (canister side)"},
  {0x1491, "Honda: EGR valve lift insufficient detected"},
  {0x1498, "Honda: EGR valve lift sensor high voltage"},
  {0x1519, "Honda: idle air control valve circuit malfunction"},
  {0x1607, "Honda: ECM internal circuit malfunction"},
  {0x1705, "Honda: A/T gear position switch short"},
  {0x1706, "Honda: A/T gear position switch open"},
  {0x1753, "Honda: A/T lock-up control solenoid valve A"},
  {0x1768, "Honda: A/T clutch pressure control solenoid valve A"},
};
static const int DB_N = sizeof(DB) / sizeof(DB[0]);

static int hx(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static int codeNum(const char* code) {                  // "P0133" -> 0x0133, -1 if not a P code
  if (!code || code[0] != 'P') return -1;
  int v = 0;
  for (int i = 1; i <= 4; i++) { int h = hx(code[i]); if (h < 0) return -1; v = v * 16 + h; }
  return v;
}

const char* dtcText(const char* code) {
  int v = codeNum(code);
  if (v < 0) return nullptr;
  int lo = 0, hi = DB_N - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2;
    if (DB[m].c == v) return DB[m].t;
    if (DB[m].c < v) lo = m + 1; else hi = m - 1;
  }
  return nullptr;
}

bool dtcIsMaker(const char* code) {
  if (!code || !code[0]) return false;
  char d = code[1];
  if (code[0] == 'P') return d == '1' || d == '3';
  return d == '1' || d == '2';                           // B, C, U: 0 and 3 generic
}

const char* dtcArea(const char* code) {
  if (!code || !code[0]) return "";
  switch (code[0]) {
    case 'C': return "Chassis";
    case 'B': return "Body";
    case 'U': return "Network / communication";
  }
  switch (code[2]) {
    case '0': case '1': return "Fuel and air metering";
    case '2': return "Fuel and air metering (injectors)";
    case '3': return "Ignition system or misfire";
    case '4': return "Auxiliary emission controls";
    case '5': return "Speed, idle control, inputs";
    case '6': return "Computer and output circuits";
    case '7': case '8': case '9': return "Transmission";
    case 'A': case 'B': case 'C': return "Hybrid propulsion";
  }
  return "Powertrain";
}
