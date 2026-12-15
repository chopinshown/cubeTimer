# Cube Timer

ESP32-S3 firmware for a standalone two-hand speedcubing timer. The OLED shows
minutes, seconds, and hundredths. A phone can read the latest solve or subscribe
to result notifications over BLE. The timer also serves a local Wi-Fi dashboard
with device information and persistent solve history.

See the [hardware design](hardware/README.md) for the full-scale hand layout,
parts, carrier circuit, and bench checks.

## Wi-Fi and solve history

Before building, create `main/wifi_local.h` locally. This file is ignored by
Git. Replace the placeholders with the 2.4 GHz network credentials.

```c
#define TIMER_WIFI_SSID "your-network"
#define TIMER_WIFI_PASSWORD "your-password"
```

With both settings present, the timer connects at startup, retries after
disconnects and synchronizes its clock using SNTP. Open the HTTP address
printed in the serial log on a device on the same network. The dashboard
mirrors the physical timer and both hand sensors, including solves of
20 seconds or less. The browser polls `GET /api/timer` and advances the
running display between samples. The ESP32 sets the final time. A lost
connection freezes the display until it can sync again.

The dashboard shows device status and 25 saved solves per page, newest
first, in Singapore time. Use **Delete** beside a solve and confirm its number and duration to
remove it permanently. Anyone who can reach the timer on the LAN can view
and delete solves. The dashboard uses `DELETE /api/records?id=123` with
the saved solve ID. Deleting a solve frees a slot for the next result.
Without the local file the timer runs offline and still saves solves.

Only durations strictly greater than 20 seconds enter the history. The
dedicated `solves` partition holds the last 1,000 records across restarts.
Solves before the first time sync receive their start timestamps when the
clock syncs during that boot. If power is lost first, their durations are
retained and their start times display as unavailable. BLE reports every
solve, including shorter ones.

## Firmware updates over Wi-Fi

The first installation requires a **full USB flash** with the new bootloader
and partition table. Use the Rev C commands below with a fresh build directory.
The two app slots use a 4 MB flash layout. Existing NVS and the 256 KiB
solve history at `0x1c0000` retain their addresses. Avoid `erase-flash` to
keep records. The initial USB flash selects the first application slot.

Each build creates `build-ota/cube_timer.ota` alongside the USB image.
The first configure creates a private 32-byte `main/ota.key`. Back up
this key and the local Wi-Fi header privately. To build updates from another
checkout, restore both before configuring. A different key requires USB
installation. The raw application binary contains secrets, so keep it private.

After the initial flash, build an update with `idf.py -B build-ota build`.
Keep power connected and the timer idle. Choose one transfer method:

- **Web** — open the device dashboard, expand **Firmware update**, choose
  `cube_timer.ota`, and press **Install and restart**.
- **TCP** — run the command below in the ESP-IDF environment, replacing
  the example address with the timer's current IP. Add `--transport http`
  to test the web endpoint from the command line.

```sh
python tools/ota.py send 192.168.0.111 build-ota/cube_timer.ota
```

Both methods use the same authenticated, encrypted package. TCP port 3232
accepts a four-byte big-endian package length followed by the package.
HTTP accepts a raw POST body at `/api/ota`. The timer checks each 2048-byte
block with AES-256-GCM, writes the inactive slot, validates the ESP32-S3
application, and replies `OK` before restarting. A failed transfer leaves
the running slot selected. A new image is confirmed after startup checks
and five seconds of uptime. Reset during probation triggers bootloader
rollback if a valid previous image is available. Verify the running version
on the dashboard after the reboot. Anyone with a valid package can replay
it on a device with the same key. Use these endpoints on a trusted LAN.

## Rev C firmware

Use the four-electrode configuration for the [integrated Rev C PCB](hardware/rev-c/cube_timer.kicad_pro).
From the repository root, activate the ESP-IDF environment and run:

```sh
idf.py -B build-ota -D SDKCONFIG="$PWD/build-ota/sdkconfig" -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.rev-c' build
idf.py -B build-ota -p /dev/cu.usbmodemXXXX flash monitor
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

The BLE characteristic returns the most recent result since boot. The web
page reads persistent history through `GET /api/status?page=0`, where
page numbers start at zero, durations are in microseconds and start times
are Unix milliseconds. A zero start timestamp means time was unavailable.
