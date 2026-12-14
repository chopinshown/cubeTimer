# Cube Timer hardware

## Rev C integrated timer

The [Rev C KiCad project](rev-c/cube_timer.kicad_pro) combines the four touch
electrodes and ESP32-S3 on a 260 × 85 mm main PCB. The OLED module mounts
on standoffs between the hand pads. See the [board preview](rev-c/top.png)
for component placement before installing the display.

### Printable bottom tray

The [assembled and split views](rev-c/case/tray-preview.png) show the open
top and the dovetail joints. The OLED and fasteners are illustrative.
Choose one print option for the 260 × 85 mm Rev C-2L board.

| Print option | Bed footprint | Files |
| --- | --- | --- |
| One piece | 266 × 91 mm | [Full tray](rev-c/case/tray-full.stl) |
| Two pieces | 141 × 91 mm and 132.75 × 91 mm | [Left half](rev-c/case/tray-left.stl) and [right half](rev-c/case/tray-right.stl) |

Print in millimeters at 100% scale with the flat underside on the bed,
ribs facing up. Start with PLA or PETG, a 0.4 mm nozzle, 0.2 mm layers,
four perimeters, and 20% infill. The geometry prints support-free.
Allow extra bed space if using a brim. Center each split STL in the slicer.

1. Tap the four printed 2.6 mm pilot holes M3 × 0.5 with a bottoming
   tap. The holes are 5.8 mm deep.
2. For the split tray, lay the right half flat and lower the three tabs of
   the left half into the matching sockets. The joint has 0.25 mm clearance.
3. Check that solder tails and display fasteners project at most 4 mm
   below the PCB. Seat the board on the ribs with USB-C at the wide rear
   opening left of the antenna recess. Verify that the board sits flat.
4. Fit four M3 × 6 mm pan-head machine screws through H1-H4.
   Tighten evenly by hand until snug. The
   installed PCB holds the halves together.
5. Check plug seating and recalibrate with hands clear. Test both pad
   pairs with the tray installed.

The rim is 8.6 mm tall, 0.4 mm below the nominal PCB top. The floor is
2.4 mm thick with 5 mm of clearance below the board between supports.
The mounting pattern is 248 × 73 mm. The [STEP solid](rev-c/case/tray-full.step)
and [FreeCAD generator](rev-c/case/tray.py) are available for adjustments.
The generator accepts an optional output directory and writes all three
STLs and the one-piece STEP file. On macOS with FreeCAD 1.1 installed,
run this from the repository root:

```sh
fc=/Applications/FreeCAD.app/Contents/Resources
PYTHONPATH="$fc/lib" "$fc/bin/python" hardware/rev-c/case/tray.py
```

### Board construction

The current PCB is marked Rev C 2L. It uses two copper layers, F.Cu
and B.Cu, at a nominal board thickness of 1.6 mm. OLED SDA runs on the
two outer layers. Ground fill on B.Cu and a local fill on F.Cu are tied
by stitching vias near the ESP32-S3 and USB route. USB differential
impedance and signal integrity still need validation with the new
stackup. The Gerber job identifies this layout as C-2L.
[Espressif USB routing guidance](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html#usb).

| Electrode from left | GPIO / touch channel | Series resistor | Logical hand |
| --- | --- | --- | --- |
| E1 | GPIO4 / T4 | R7, 510 Ω | Left |
| E2 | GPIO5 / T5 | R8, 510 Ω | Left |
| E3 | GPIO6 / T6 | R9, 510 Ω | Right |
| E4 | GPIO7 / T7 | R10, 510 Ω | Right |

Populate all four resistors. Each electrode is a 29 × 50 mm rounded
top-copper pad with a 4 mm gap to its partner. The top solder mask
covers the full electrode and serves as the touch surface. Rounded
silkscreen outlines and centered labels show where to place each hand.
The ground fills terminate before the hand zones. The module
antenna occupies a recess at the rear, clear of the hand electrodes.
USB-C exits the rear to the left of the antenna.

The center display is the blue-PCB, 0.96-inch, 128 × 64 I²C module
in the supplied drawing. Its PCB is 24.7 × 27.0 mm (±0.2 mm), with four
Ø2.8 mm holes on a 20.5 × 23.0 mm pattern. H5–H8 on the timer use
Ø2.7 mm clearance holes for M2.5 hardware. Fit insulating standoffs
whose height matches the mated header so tightening the screws does
not bend the module. J6 is a top-mounted four-way 2.54 mm socket.
With the display facing the solver and its header toward the rear,
the square pad at the left is pin 1.

| J6 pin | OLED marking | Main-board connection |
| --- | --- | --- |
| 1 | GND | Ground |
| 2 | VDD | 3.3 V |
| 3 | SCK | I²C SCL, GPIO9 |
| 4 | SDA | I²C SDA, GPIO8 |

The module outline and 21.74 × 10.86 mm active area are on F.Fab.
Dwgs.User shows the 22.74 × 11.86 mm viewing area, offset 0.98 mm
from the left edge and 6.08 mm from the top of the module PCB. The
[panel template](front-panel-four-pad.svg) shows this position at 1:1 scale.
The firmware uses SSD1306 initialization and 7-bit address 0x3C.
Verify these settings and 3.3 V operation on the sample module.

### USB-C and tactile switches

| Ref | Part | Package and installation | SZLCSC |
| --- | --- | --- | --- |
| J1 | SHOU HAN TYPE-C 16PIN 2MD(073) | 16-contact USB-C receptacle, 7.35 mm shell depth, rated 5 V / 3 A. The land pattern, pin order, locating holes and shell slots fit the existing USB4105 footprint. | [C2765186](https://item.szlcsc.com/2901843.html) |
| SW1 and SW2 | Kinghelm KH-6X6X5H-STM | Normally open, four-pin SMD switch with a 6 × 6 mm body and a 5 mm actuator height. | [C2837531](https://item.szlcsc.com/3009601.html) |

The SHOU HAN recommended layout specifies a 0.8 mm PCB. Rev C uses a
1.6 mm stackup, so verify solder engagement in all four plated shell
slots on the first assembly. The KiCad render uses the USB4105 model
as a visual approximation. [SHOU HAN drawing](https://www.lcsc.com/datasheet/C2765186.pdf).

The Kinghelm footprint uses four 1 × 1 mm lands on 9 × 4.5 mm centers.
Allow for the 5 mm actuator when setting enclosure clearance. The KiCad
render uses a PTS645 model for the switch appearance. [Kinghelm drawing](https://www.lcsc.com/datasheet/C2837531.pdf).

Select the [Rev C firmware configuration](../README.md#rev-c-firmware).
Either electrode registers its hand. Check each pad individually, both pads
on one side, and both hands together. On the finished solder-mask surface,
check hover, light contact, and release near each pad edge. Verify USB signal integrity
with the chosen stackup and check supply temperature under radio load.
KiCad reports zero ERC or DRC errors and zero schematic parity issues.
The single DRC warning is the trimmed antenna-end silkscreen on U1.

## Rev B carrier and foil prototype


The first build is a USB-powered tabletop timer with two insulated hand rests
and a center display. An ESP32-S3-WROOM-1 handles touch, timing, Wi-Fi and BLE.
Start with a dev board and removable foil electrodes. The front panel drawing
is sized for an actual hand-fit check before committing to a PCB and enclosure.

## Front panel

Print [the layout](front-panel.svg) at actual size and check the 50 mm scale
bar. Dimensions are starting values for the prototype.

| Feature | Starting dimensions |
| --- | --- |
| Enclosure footprint | 260 × 85 mm |
| Left and right hand rests | 68 × 56 mm, centers 172 mm apart |
| Display window allowance | 58 × 30 mm, centered. Cut the final opening to the selected display's active area. |
| Touch cover | 0.8–1.0 mm polycarbonate over the electrodes |
| Display orientation | Tilt the center display toward the solver. A 15° wedge is a starting point. |
| Base | Rubber feet near the corners, with rear cable exit |

Put the foil on the underside of the cover, adhesive side against the plastic,
with a soldered or mechanically captured lead. Avoid an air gap over the
electrode and keep fasteners, foil decoration, and grounded metal away from it.
Support the overlay with the enclosure around each hand rest.

## Touch geometry

For the first hand-placement test, cut two **56 × 40 mm rounded foil
electrodes** using the dashed outlines in the full-scale drawing. Center one
under each 68 × 56 mm hand rest. Connect the left foil to J2 pin 1 and
the right foil to J3 pin 1. This uses the two existing sense channels.

Espressif's 8–15 mm diameter guidance applies to fingertip electrodes.
The larger foil is a prototype choice for palm and finger landings. Before
fixing its size, check center and edge stops, slow approaches, and release.
Choose a threshold that reliably detects light contact while a hovering
hand remains idle. Compare a smaller foil if approach alone triggers the pad.
The optional J4/J5 channels allow a split-electrode trial if needed.

Place a 510 Ω series resistor near each touch pin. Use short, separated
sensor routes and keep them away from USB, display clocks, and the radio antenna. For PCB electrodes follow Espressif's
hatched ground guidance around the electrode and track, and start with
0.5–1 mm trace-to-ground spacing. Avoid solid copper immediately beneath the
electrodes in the first coupon. [Espressif layout guide](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html#touch-sensor)
and [schematic checklist](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html#touch-sensor).

### Four-electrode panel option

The [four-electrode template](front-panel-four-pad.svg) follows the reference
sketch. It uses two independent 29 × 50 mm electrodes under each hand rest,
with a 4 mm insulating gap in each pair. Dimensions are trial values.
The proposed gesture logic counts either electrode on a side as one hand.

| Panel position from left | Touch channel | Rev B carrier signal | Series resistor |
| --- | --- | --- | --- |
| Left 1 | T4 / GPIO4 | J2 pin 1 | R7 |
| Left 2 | T5 / GPIO5 | J3 pin 1 | R8 |
| Right 1 | T6 / GPIO6 | J4 pin 1 | R9 |
| Right 2 | T7 / GPIO7 | J5 pin 1 | R10 |

For a Rev B trial, populate all four 510 Ω resistors and use the header
numbers above. The existing J3 silkscreen reads RIGHT and J4 reads LEFT 2.
The default Rev B firmware treats T5 as the right hand. Use the Rev C
four-electrode configuration for this panel. Check each strip alone, a landing across each gap, and a
hover above each pair through the intended cover.

## Electrical design

Open the [Rev B carrier schematic](cube_timer_carrier.kicad_sch) in KiCad.
J2–J5 are electrode headers with signal on pin 1 and ground on pin 2.
Connect the foil to signal only. J6 brings out GND, 3V3, SDA, SCL, and
optional display reset in that order. J7 exposes service signals. Its
power pins are measurement points when the carrier is USB-powered.

The schematic leaves C1/C2 (USB tuning), R9/R10 (second electrodes), and
R11/R12 (carrier I²C pull-ups) unpopulated by default.

| Circuit | Connection and components |
| --- | --- |
| Controller | ESP32-S3-WROOM-1-N8 on the carrier. Use an ESP32-S3 dev board for the bench build. |
| Left hand | GPIO4 through 510 Ω to left electrode |
| Right hand | GPIO5 through 510 Ω to right electrode |
| Optional second electrodes | GPIO6 for left and GPIO7 for right, each through its own 510 Ω resistor. Leave open in the two-electrode prototype. |
| Display | 3V3, GND, SDA GPIO8, SCL GPIO9. Reserve GPIO10 for module reset if required. Fit one set of 3.3 V I²C pull-ups across the bus. Start with 4.7 kΩ if the display has none and verify rise time with the chosen cable at 400 kHz. |
| USB-C receptacle | Tie A6/B6 together for D+ and A7/B7 together for D−. Use separate 5.1 kΩ, 1% Rd resistors from CC1 and CC2 to GND. Connect USB data through a low-capacitance ESD array near the receptacle and 22 Ω series resistors near the module. D− goes to GPIO19 and D+ to GPIO20. Allow unpopulated shunt capacitor footprints at the module. |
| 3.3 V rail | USB 5 V to Diodes Inc. AP7361C-33E-13, a fixed 3.3 V, 1 A LDO in SOT-223. Fit 4.7 µF X7R at the input and 22 µF X7R at the output. The tab is ground. Place 10 µF and 100 nF near the ESP32-S3 module supply and connect all module ground pads. |
| Reset | EN pulled to 3.3 V with 10 kΩ and bypassed to GND with 1 µF. Momentary switch from EN to GND. |
| Boot | GPIO0 pulled to 3.3 V with 10 kΩ. Momentary switch from GPIO0 to GND. Leave GPIO3, GPIO45 and GPIO46 unloaded in this design. |
| Debug pads | GND, 3V3, VBUS, GPIO43 (UART0 TX), GPIO44 (UART0 RX) |

For the bench display, use the 128×64 I²C SSD1306 at `0x3c` from the
firmware wiring. For a larger enclosure display, the **2.42-inch Waveshare
SSD1309 module** is a candidate. It requires module-specific initialization,
an I²C mode configuration, and the module's pinout and mounting drawing.
Check readability from seated and standing positions before fixing the
enclosure cutout. [Waveshare display documentation](https://www.waveshare.com/wiki/2.42inch_OLED_Module).

Power and USB references. [ESP32-S3-WROOM-1 module datasheet](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf),
[Espressif USB-C hardware guide](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_overview/usb_typec_hardware_guide.html),
and [Diodes Inc. AP7361C datasheet](https://www.diodes.com/datasheet/download/AP7361C.pdf).

## MIDIFOX-T99 power reference

The supplied `MIDIFOX-T99 V1.0.SchDoc` uses AMS1117-3.3 at U7.
Its input connects to the board's VIN net with C40 (10 µF). Its 3.3 V
output has C41 (10 µF) and C37 (100 µF, 10 V). U7 uses pin 1 for
ground, pin 2 for output, and pin 3 for input. The Cube Timer Rev B
AP7361C-33E-13 uses pin 1 for input, pin 2 and the tab for ground, and
pin 3 for output. Adopting the reference part would require changing the
symbol and footprint mapping and checking dropout and output-capacitor
requirements against the selected manufacturer's datasheet.

## Antenna placement

Use the ESP32-S3-WROOM-1-N8's integrated 2.4 GHz PCB antenna for Wi-Fi and
BLE. The carrier needs only the module footprint and antenna clearance.
Place the module at the rear center, between the hand rests, with its antenna
end facing the plastic rear wall. Extend the antenna section beyond the
carrier edge and keep the feed point close to that edge. If it must sit
within the carrier outline, use an edge cutout sized from Espressif's keepout
drawing. Keep all carrier copper, traces, and components out of that cutout
and retain ground copper and stitching vias under the module body.

Allow at least 15 mm of clearance inside the enclosure from the radiating
section to nearby conductive items, including OLED metalwork, copper foil,
fasteners, and USB hardware. Put USB-C off center and route its cable away
from the antenna. Test BLE solve delivery and Wi-Fi throughput with the case
closed, cable attached, and both hands on the pads.

[Espressif module placement and antenna guidance](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html#general-principles-of-pcb-layout-for-modules-positioning-a-module-on-a-base-board).

## Carrier layout

- Use a continuous ground reference beneath the 90 Ω USB differential pair.
  Keep the USB and display routes away from the touch inputs. Follow the
  module land pattern and antenna keepout shown in Espressif's drawing.
- Spread heat from the LDO’s grounded tab into the ground plane. At 5 V input
  and 500 mA sustained load the regulator dissipates about 0.85 W. Verify
  rail droop and temperature with the enclosure closed, the display active,
  and sustained Wi-Fi traffic. The regulator’s 1 A electrical rating depends
  on maintaining its junction temperature within the operating limits.
- Keep display and electrode wiring in separate paths. Leave the electrode
  cover removable so sensing geometry can change without replacing the carrier.
- Use a regulated 5 V USB source rated for at least 1 A for radio stress testing.
  Measure input current and verify the applicable USB current limits before
  treating the PC data port as a normal power source. Battery power and
  charging are outside this design revision.

[Espressif PCB layout guide](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html).

## Rev B PCB

Open the [KiCad project](cube_timer_carrier.kicad_pro) or the
[carrier PCB](cube_timer_carrier.kicad_pcb). The carrier is 78 × 43 mm,
with four 3.2 mm mounting holes on a 70 × 35 mm pattern. The antenna
overhangs the rear edge. USB-C exits the left edge of the carrier,
23 mm forward of the rear edge. Align the enclosure cable opening with
that location. The hand electrodes and display attach by cable.

The board uses four copper layers and a nominal 1.6 mm thickness.
In1 is a ground reference. In2 carries the short, wide power feeds
with ground fill elsewhere. The AP7361C ground tab joins a top-side
thermal pour and stitching vias. The USB pair has a coupled top-layer
run from the ESD device toward the series resistors, with vias at the
connector fanout. Confirm the 90 Ω differential target using the
fabricator's final stackup. Confirm assembly handling of the 0.20 mm
plated drills in the ESP32-S3 module's center ground pad.
[Espressif USB routing guidance](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html#usb).

KiCad DRC reports zero errors, zero unconnected items and zero
schematic parity issues. The library comparison reports one warning
because the module's overhanging silkscreen lines were removed from
the board copy of its footprint.

## Bench checks before fabrication

1. Tape the paper layout to a base and confirm a natural resting position.
   Mark where each hand reliably contacts the cover and move the foil there.
2. With the overlay installed, record idle, left-only, right-only, and
   both-hand readings for each channel. Compare untouched excursions with
   the smallest intentionally touched signal and check for cross-coupling.
3. Compare measurements on a USB adapter and a laptop. Repeat while the
   display updates and during BLE and Wi-Fi traffic. Check that each touched
   zone remains asserted throughout a two-second hold and releases cleanly.
4. Run 50 start/stop cycles with several hand positions. Accept the geometry
   only if both hands are required to arm and either hand reliably stops
   a running solve. Probe VBUS and 3V3 for supply dips during radio activity.
5. Confirm enclosure display readability, mounting and antenna clearance.
   Verify the carrier hole pattern, USB-C opening, and antenna overhang against the case.

The Rev B schematic passes KiCad 10 electrical rules with zero errors and
warnings. Use the bench results and the selected display module to finalize
the enclosure and validate the PCB before fabrication.
