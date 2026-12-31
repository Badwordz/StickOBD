![StickOBD: OBD-II diagnostics for the M5Stack StickS3](docs/img/banner.jpg)

# StickOBD

An OBD-II diagnostic tool for the **M5Stack StickS3**. Plug a Bluetooth LE or Wi-Fi ELM327 adapter into your car and the StickS3 reads, explains and clears fault codes, shows freeze frame data, readiness monitors and live data, and tests your mixture and battery. Two digital dashboards with a smooth rev bar, shift light and limiter beep come along. No phone or app needed.

**[Open the web installer](https://badwordz.github.io/StickOBD/)** and flash it from Chrome or Edge.

> **No car at hand?** Try it at your desk with **[FakeOBD](https://github.com/Badwordz/FakeOBD)**, an ELM327 simulator for an ESP32 or an M5Stack Atom Lite. StickOBD was developed and tested with it.

## Screens

<p align="center">
  <img src="docs/img/overview.png" width="32%" alt="Overview with MIL, fault codes, readiness, battery and coolant"> <img src="docs/img/fault-code.png" width="32%" alt="Fault code P0133 with its description"> <img src="docs/img/fault-code-honda.png" width="32%" alt="Honda fault code P1259 VTEC">
  <img src="docs/img/freeze-frame.png" width="32%" alt="Freeze frame"> <img src="docs/img/readiness.png" width="32%" alt="Readiness monitors"> <img src="docs/img/live-data.png" width="32%" alt="Live data">
  <img src="docs/img/mixture.png" width="32%" alt="Mixture and O2 sensor graph with fuel trims"> <img src="docs/img/battery.png" width="32%" alt="Battery test"> <img src="docs/img/clear-codes.png" width="32%" alt="Clear codes">
  <img src="docs/img/dash-digital.png" width="32%" alt="Digital dashboard"> <img src="docs/img/dash-shift.png" width="32%" alt="Digital dashboard at the redline"> <img src="docs/img/dash-gauges.png" width="32%" alt="Gauges dashboard">
</p>

Rendered with the firmware's own drawing code and sample data, not photos.

## Features

| | |
|---|---|
| **Fault codes** | Stored, pending and permanent codes, each with a description. More than 160 generic codes and the common Honda codes (such as P1259 VTEC) are built in. Other codes show which system they belong to |
| **Clear codes** | Hold the front button for 3 seconds. Clears the codes, the freeze frame and the readiness monitors |
| **Freeze frame** | Engine speed, speed, coolant, load, intake pressure, throttle, fuel trims, intake air and timing at the moment the code was stored |
| **Readiness** | Which self-tests are complete, plus the distance and warm-ups since the codes were cleared. Handy after clearing and before an inspection |
| **Live data** | Every value your ECU supports, in a scrolling list |
| **Mixture & O2** | Graph of the front O2 sensor, switches per 10 seconds, and short and long fuel trims in colour |
| **Battery** | Resting voltage, charging voltage and the dip while starting, each with a verdict |
| **Dashboards** | *Digital*: segment rev bar with shift light, rpm, speed, coolant, throttle and battery. *Gauges*: coolant, intake air or oil, engine load and intake pressure |
| **Beeps** | A short beep for every new stored fault code, and a limiter beep above your redline |
| **Adapters** | Finds BLE and Wi-Fi ELM327 adapters by itself and remembers which kind worked |
| **Power** | Switches off after 10 or 30 minutes without a car or a button press. Press the front button to wake it |

## Hardware

- **M5Stack StickS3**
- An **ELM327 adapter** with Bluetooth LE or Wi-Fi:

| Adapter | Works |
|---|---|
| Bluetooth LE (often sold as "iOS compatible"), with OBD, ELM, CHX, V-LINK, Veepeak or Konnwei in its name | yes |
| Wi-Fi, an open network with OBD, ELM327, V-LINK, Vgate, Veepeak or Konnwei in its name | yes |
| Classic Bluetooth | **no**, the ESP32-S3 has no classic Bluetooth |

- Power from the StickS3's own battery, or a USB car charger

Built and tested on a 1999 Honda Civic EJ9 (ISO 9141-2, K-line). StickOBD uses standard OBD-II requests and tries every protocol, so other cars and CAN should work too, but only the K-line has been tested in a car.

## Install

Open **https://badwordz.github.io/StickOBD/** in Chrome or Edge on a computer and press Install.

You can also find StickOBD on [M5Burner](https://burner.m5stack.com/firmwares?keyword=StickOBD).

This replaces the firmware on your StickS3. You can always put the factory firmware back from M5Stack's website, [burner.m5stack.com](https://burner.m5stack.com/).

If the StickS3 isn't found, hold the reset button on the side for about 2 seconds until the green LED blinks. It is then in download mode. If the screen stays black after installing, press the power button once.

## First start

1. Plug the adapter into the OBD port and switch the ignition on.
2. Switch the StickS3 on. It searches for BLE and Wi-Fi adapters by itself and connects.
3. Open **Overview** or **Fault codes**. The codes and readiness monitors are read as soon as the ECU answers.

The first connection to an older car can take up to a minute, while StickOBD tries each protocol.

## Controls

| Button | Action |
|---|---|
| Front (KEY1, **A**) | open a page, or the action shown at the bottom left (read again, reset, change) |
| Side (KEY2, **B**) | next item, next code, scroll, next dashboard |
| Hold side | back to the menu, from any page |
| Hold front | Clear codes: hold 3 s to clear. Connection: scan for adapters |

## Settings

Brightness, screen flip (180°), beeps, redline for the shift light and limiter beep (3000 to 9000 rpm), auto off (never, 10 or 30 minutes), and km/h or mph. The Connection page switches between Auto, BLE only and Wi-Fi only, and shows the adapter, ELM version, protocol and VIN.

## Build it yourself

Arduino IDE 2.x or arduino-cli with **esp32 by Espressif Systems** 3.3.x and the libraries **M5Unified** and **M5GFX** (0.3.x). Board **ESP32S3 Dev Module** with:

- USB CDC On Boot: Enabled, USB Mode: Hardware CDC and JTAG
- Flash Size: 8MB, Partition Scheme: 8M with spiffs, PSRAM: OPI PSRAM

Or with arduino-cli:

```
arduino-cli compile -b esp32:esp32:esp32s3:CDCOnBoot=cdc,USBMode=hwcdc,FlashSize=8M,PartitionScheme=default_8MB,PSRAM=opi StickOBD
```

`tests/render.sh` renders every page on a computer with the real drawing code, which is how the screenshots above were made.

## Related projects

- **[HondaOBD Dash](https://github.com/Badwordz/HondaOBD-CYD)**: OBD-II dashboard with ten Honda-inspired gauge styles for the ESP32 Cheap Yellow Display. StickOBD's connection code comes from it.
- **[FakeOBD](https://github.com/Badwordz/FakeOBD)**: ELM327 simulator, to test StickOBD without a car.
- **[StickWatch](https://github.com/Badwordz/StickWatch)**: smartwatch firmware for the same StickS3.

Questions, ideas or something you built with it? Join the [Discord](https://discord.gg/crHrDhnBtG) or open an issue.

## License

MIT, see [LICENSE](LICENSE). Not affiliated with M5Stack or Honda. Clearing fault codes does not fix the cause: check what a code means before you clear it.
