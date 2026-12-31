/* StickOBD - OBD-II diagnostic tool for the M5Stack StickS3
   Reads, explains and clears fault codes, shows freeze frame, readiness monitors, live data,
   mixture/O2 and battery tests, plus two digital dashboards. Connects to a BLE or Wi-Fi ELM327 adapter.

   Board: ESP32S3 Dev Module, USB CDC On Boot: Enabled, Flash 8MB, Partition: 8M with spiffs, PSRAM: OPI
   Libraries: M5Unified, M5GFX

   KEY1 (front) = open / action    KEY2 (side) = next / scroll    hold KEY2 = back to the menu
   MIT License                                                                                         */
#include <M5Unified.h>
#include "common.h"

void uiSetup();
void uiLoop();

void setup() {
  Serial.begin(115200);
  auto c = M5.config();
  c.fallback_board = m5::board_t::board_M5StickS3;
  c.internal_imu = false;
  c.output_power = false;                               // no 5 V out on the Grove port
  c.led_brightness = 0;
  M5.begin(c);
  Serial.printf("\n%s %s\n", FW_NAME, FW_VER);
  obdStart();
  uiSetup();
}

void loop() { uiLoop(); }
