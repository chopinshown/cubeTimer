# Cube Timer

ESP32-S3 firmware for a standalone two-hand speedcubing timer. The OLED shows
minutes, seconds, and hundredths. A phone can read the latest solve or subscribe
to result notifications over BLE.

See the [hardware design](hardware/README.md) for the full-scale hand layout,
parts, carrier circuit, and bench checks.

## Rev C firmware

Use the four-electrode configuration for the [integrated Rev C PCB](hardware/rev-c/cube_timer.kicad_pro).
From the repository root, activate the ESP-IDF environment and run:

```sh
idf.py -B build-revc -D SDKCONFIG="$PWD/build-revc/sdkconfig" -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.rev-c' build
idf.py -B build-revc -p /dev/cu.usbmodemXXXX flash monitor
```

The dedicated build directory keeps this configuration separate from a Rev B
build. T4/T5 report the left hand and T6/T7 the right. A light landing on
either strip should trigger its hand once the thresholds are tuned.

## Prototype wiring

Use an ESP32-S3 development board, a 128×64 I²C SSD1306 module at address
`0x3c`, and two separate copper-foil electrodes. Power the development board
through USB. Choose an OLED module that runs on 3.3 V and keep its I²C pull-ups
at 3.3 V.

| Connection | ESP32-S3 | Notes |
| --- | --- | --- |
| Left electrode | GPIO4 | 510 Ω in series, close to the ESP32-S3 |
| Right electrode | GPIO5 | 510 Ω in series, close to the ESP32-S3 |
| OLED SDA | GPIO8 | Pull up to 3.3 V if the module lacks a pull-up |
| OLED SCL | GPIO9 | Pull up to 3.3 V if the module lacks a pull-up |
| OLED VCC | 3V3 | Check module pin order |
| OLED GND | GND | Common ground |

Place the electrodes under an insulating overlay, one on each side of the
display. Start with copper foil under thin plastic and keep the sensor leads
short and separated from each other and from the display wiring. Keep both pads
clear at power-up for baseline calibration.

Espressif recommends a series resistor at the touch GPIO and notes a conducted
susceptibility limitation on the ESP32-S3 touch peripheral. Validate touch
behavior in the final enclosure and with the intended power arrangement.
[Espressif ESP32-S3 schematic checklist](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html).

## Build and use

Activate ESP-IDF 6.0.x, then run:

```sh
idf.py build
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

1. Place both hands on the pads. The left and right marks indicate contact.
2. Hold for 550 ms until the center bar appears. Lift both hands to start.
3. Touch either side to stop. The result stays visible while you lift your hands
   and prepare for the next solve.

The ESP32-S3 measures time using its monotonic clock. Pad sampling runs every
5 ms with 15 ms of debounce. Display refresh and touch recognition run in
separate tasks. To tune for the physical electrodes, adjust
`TOUCH_ON_PERMILLE` and `TOUCH_OFF_PERMILLE` in `main/main.c`. Verify that
either hand alone activates only its own mark, that both hands activate the
center bar after the hold, and that contact remains stable with BLE connected.

## BLE app interface

Scan for `CubeTimer` or filter by the service UUID below. Enable notifications
on the result characteristic. A generic BLE client can exercise the interface.

| Field | Value |
| --- | --- |
| Service UUID | `078c96e2-ed40-45bf-98d5-04730c5b2ddf` |
| Result characteristic UUID | `5cb79567-c84a-48d6-8d95-04810f5c5dca` |
| Operations | Read, Notify |
| Payload | Unsigned 32-bit elapsed milliseconds, little-endian |
| No result since boot | `ff ff ff ff` |
| Example | `d2 04 00 00` is 1.234 seconds |

The device keeps one completed result in RAM so the app can read it after
reconnecting. The app can collect solve history by saving each notification.
Wi-Fi provisioning, network sync, and a dedicated phone app are future work.
