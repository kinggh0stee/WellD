# WellD

Battery-powered well-level monitor for the ESP32-C6. Each wakeup it reads a 4–20 mA submersible pressure transducer, a DS18B20 temperature probe, and the battery (MAX17048 fuel gauge: voltage + state of charge); reports them over Zigbee to Zigbee2MQTT; then deep-sleeps until the next cycle.

- **Radio:** Zigbee 3.0 over the C6's built-in 802.15.4 — no extra modules
- **Battery life:** months on a single 18650 cell at the default 5-minute interval (deep sleep between readings)
- **Adaptive sleep:** sleep duration scales with how fast the level is changing — longer windows when stable, shorter during transients
- **Rate-of-change reporting:** `water_level_rate` in cm/h; distinguishes "well recovering" from "well being drawn down"
- **Outage-tolerant:** keeps its network membership through coordinator outages (resumes on its own when the coordinator is back), buffers failed readings for a burst re-send, and backs off to the maximum sleep interval after 3 consecutive failed sends to save the battery
- **OTA:** Zigbee OTA Upgrade client (queries the coordinator every wakeup), dual 1.5 MB app slots, rollback guard
- **Sentinels:** open-loop (< 3.5 mA) and short-circuit (> 21 mA) transducer faults both report `null` water level so Home Assistant can alert on wiring faults

---

## Hardware — Custom PCB

The current design is a purpose-built custom PCB: 115 × 116 mm, 4 layers, ENIG, conformal-coated, assembled by PCBWay. Design files, BOM and fab checklist live in [`hardware/pcb/`](hardware/pcb/).

**Installing one at a well:** see [`docs/installation.md`](docs/installation.md) — parts to buy, mounting, the 18650 cell, antenna, earth bond, cable wiring, first power-up, pairing and field diagnostics, with pictures rendered from the board.

### Key ICs

| IC | Role |
|----|------|
| ESP32-C6-MINI-1U-H4 | MCU + Zigbee radio (W.FL / MHF3 antenna port → external antenna on the case) |
| ADS1115 (0x48) | 16-bit I²C ADC — shunt voltage (AIN0) + battery divider (AIN2, the fallback battery reading) |
| MAX17048 (0x36) | Fuel gauge — cell voltage (±7.5 mV) and ModelGauge state of charge over I²C, no sense resistor, ≈4 µA in hibernate. The firmware's primary battery source (EP2 voltage, EP8 state of charge); the AIN2 divider takes over when it has no valid reading |
| RT9080-33GJ5 | 3.3 V LDO in TSOT-23-5 (2 µA Iq, 600 mA, ≈0.5 Ω in dropout) — sized for the module's ≈305 mA full-power 802.15.4 TX peak, which the earlier HT7333-A (250 mA) could not supply. In dropout (a low cell during TX) the rail follows the battery minus ≈0.16 V; the ESP32-C6 runs down to 3.0 V |
| MT3608B | 16 V **asynchronous** boost for the 4–20 mA loop supply (VLOOP, GPIO5-gated; 12 V until design change #21). Each loop channel is fed through a ≈26–36 mA current limiter (Q8–Q11). D15 (MBRA340T3G Schottky) rectifies the switch node; a Q3/Q4 load-disconnect switch in series with L1 blocks the permanent VBAT leak to the loop terminals during deep sleep |
| CN3791 | 1S MPPT solar buck charge **controller** (external AO3407A P-FET stage; 500 mA charge current, fixed 4.2 V CV, MPPT ≈5.0 V for 6 V-nominal panels; panel Voc limited to **10 V** by the SMAJ10CA input TVS). A solar-powered LM2903 charge-temperature window clamps charging below ≈+4 °C (until it is back above ≈+7 °C) and above ≈+44 °C — zero battery draw at night |
| TP4056 | USB-C linear charger, ≈580 mA (2026-07-19 1S conversion — replaced the IP2326 boost selection, which itself replaced the non-functional TP5100). Charges whenever VBUS is present **unless the solar charger is charging** — a hardware interlock (Q12/Q13) holds its CE low then, so the two chargers never add up; charge-temperature NTC window ≈ +8…+44 °C (computed) |
| DW01A + AO8810 | On-board 1S battery protection (supervisor U13 + AOS AO8810 dual N-FET Q6 in the cell− path) — added 2026-07-19 with the generic-18650 carrier; a bare cell has no PCM |

### Test points (production / field debug)

All 15 test points are bare 1.0 mm SMD pads (footprint only — not in the BOM or placement files), suitable for ICT fixture probes or a hook wire. Test points are placed scattered near their associated circuits rather than grouped in a single row.

| Ref | Net | Ref | Net |
|-----|-----|-----|-----|
| TP1 | VBAT (3.0–4.2 V, 1S range) | TP9 | I2C SCL |
| TP2 | VLOOP (16 V boost) | TP10 | VSOLAR_IN |
| TP3 | +3V3 | TP11 | VBAT_RAW (before D5 reverse-polarity MOSFET) |
| TP4 | GND | TP12 | ADS1115 DRDY (GPIO22) |
| TP5 | CH1 shunt top (LOOP_TERM_CH1, J4 SIG) | TP13 | FACTORY_RESET (GPIO23 — hold to TP4 GND while pressing and releasing RESET) |
| TP6 | CH2 shunt top (LOOP_TERM_CH2, J5 SIG) | TP14 | /CHRG_SOLAR (CN3791 charge status) |
| TP7 | 1WIRE | TP15 | /CHRG_USB (TP4056 charge status, with R38 pull-up) |
| TP8 | I2C SDA | | |

### Thermal design (layout rules)

The layout follows these thermal rules (full list in `hardware/pcb/placement_constraints.md`). The board is 4 layers: In1 is a solid GND plane under everything, In2 the VBAT plane. The TP4056 USB charger dissipates ≈0.8 W at mid-charge (580 mA): its exposed pad has four vias straight into In1 (placed between the paste openings, so they can't wick solder) plus top and bottom GND pours. The CN3791 is only a controller: the solar buck's heat is in its external P-FET and Schottky diodes, which get copper spread. Each loop-limiter pass transistor (Q8/Q10, SOT-223) has ≥ 1 cm² of collector copper for a shorted cable. The boost and solar hot loops are tight on the top layer over the unbroken In1 plane.

### GPIO map

| GPIO | Direction | Function |
|------|-----------|----------|
| 18 | SDA | I²C bus (ADS1115 + MAX17048) — GPIO10/11 are not bonded out on the ESP32-C6-MINI-1 module, so I²C is on GPIO18/19 |
| 19 | SCL | I²C bus (ADS1115 + MAX17048) |
| 12 | USB    | Native USB D− → USB-C (console/programming); from U11 USBLC6 |
| 5  | Output | MT3608B EN + Q4 gate — 16 V loop supply (`VLOOP`), with Q3/Q4 load-disconnect; R27 pull-down holds it off during deep sleep |
| 4  | —      | Spare — no schematic connection (the solar-priority charger interlock is in hardware: Q12/Q13 drive the TP4056 CE) |
| 6  | Input  | Solar charger /CHRG (CN3791) — solar-charging-active detect (active-low: LOW = charging; R25 external pull-up) |
| 7  | 1-Wire | DS18B20 data |
| 13 | USB    | Native USB D+ → USB-C (console/programming) |
| 22 | Input  | ADS1115 ALERT/DRDY (moved off GPIO12) |
| 23 | Input  | Factory reset (hold LOW at boot → NVS + Zigbee network erase, re-pair with permit-join; via TP13; moved off GPIO13) |
| 15 | Output | Battery-divider enable (`BATT_DIV_EN`) — drives the Q2 level-shifter that switches the Q5 high-side P-FET |
| 14 | Output | Status LED (D4 via R14/SJ3 — moved off GPIO13, now native USB D+): heartbeat flash every wakeup, failure patterns (see [Status LED](#status-led)) |
| 3  | Input  | Spare terminal J7 SIG through R77 (D12 clamp) — contact input with `CONFIG_WELLD_SPARE_INPUT_ENABLED` (off by default) |

### Connections (screw terminals)

| Terminal | Wire | ESD / surge protection |
|----------|------|------------------------|
| +V / SIG / GND (J4, J5) | 4–20 mA transducer, two-wire (+V = supply +, SIG = signal −, GND = shield) | GDT1 / GDT2 3-electrode 90 V tubes from +V and SIG to EARTH at the terminal, then R70–R73 10 Ω pulse-proof series resistors so the tube fires before the TVS is overloaded; D9 / D10 SMAJ5.0A TVS (400 W, DO-214AC); D18 / D20 SMAJ18A on each LOOP+ terminal, D17 / D19 MBRA340T3G steering LOOP+ surges into D11 (SMAJ18A on VLOOP), ≈26–36 mA current limiter per channel; D1 PRTR5V0U2X rail clamp at ADS1115 inputs |
| 1W VCC / DATA / GND (J6) | DS18B20 probe (optional, cable up to 5 m down the well) | GDT3 3-electrode 90 V tube to EARTH at the terminal; R75 220 Ω pulse-proof in DATA, then D12 PRTR5V0U2X rail clamp (SOT-143B, 0.5 pF — well below the 800 pF 1-Wire add limit); VCC fed through R28 100 Ω pulse-proof |
| SPARE 3V3 / SIG / GND (J7) | Spare sensor on GPIO3 (ADC1_CH3) | Same as J6: GDT4 to EARTH, R77 220 Ω pulse-proof to GPIO3 clamped by D12's second channel, supply through R76 100 Ω pulse-proof (≤ 5 mA budget) |
| EARTH (H5) | M4 lug: bond wire (≥ 4 mm²) to a **steel** well casing. Leave it empty on a dug well, with no ground rod ([why](docs/installation.md#5-antenna-and-earth)) | Common return of all four gas tubes; R74 (0 Ω) ties board GND to it, so without an earth wire they still clamp line to line and to board GND — remove R74 to float the board |
| Battery | Single generic 18650 (3.0–4.2 V) in the on-board SMD holder **BT1** (MYOUNG BH-18650-B1BA002, LCSC C2988620) — no cable, no connector (the XT30 was deleted 2026-07-19) | On-board 1S protection **DW01A + AO8810** in the cell− path (generic bare cells have no PCM): over-discharge ≈2.5 V, over-charge ≈4.3 V, over-current. D13 SMAJ5.0CA bidirectional TVS at the cell+ tab (bidirectional, so a reversed cell is not shorted through it); D5 AO3401A P-ch MOSFET in series on cell+ blocks a **reversed-inserted cell**; R31 10 kΩ gate pull-down holds D5 on |
| SOLAR+/−      | Solar panel, ≤ **10 V Voc** (6 V-nominal panels — 1S conversion 2026-07-19; the 2S design accepted 12 V panels) | D14 SMAJ10CA bidirectional TVS (400 W, DO-214AC) at the terminal, plus second-stage D8 SMAJ10CA at the CN3791 VIN (keep the panel lead short — no gas tube on this input) |

### RF / antenna

The board uses the **ESP32-C6-MINI-1U-H4**: no RF trace or connector on the board — the module's own W.FL / MHF3 socket (third generation; a U.FL plug doesn't fit) takes a W.FL → SMA-jack bulkhead pigtail to an external 2.4 GHz antenna on the case wall, for range at a wellhead (metal, pits, distance). The module sits in the top-right corner, opposite the cable edge, and the board keeps Espressif's copper keep-out at that end, so the internal-antenna **ESP32-C6-MINI-1-H4** (same pads) still fits for a site that doesn't need the external antenna. Firmware is identical for both modules.

### Assembly notes (PCBWay)

Connector placement (115 × 116 mm, 4-layer board; every terminal's name and pinout is printed beside it):

- **Bottom edge (left to right):** J12 (solar, 2-pos), J7 (spare sensor, 3-pos), J6 (DS18B20, 3-pos), H5 (M4 earth lug), J4 (loop ch1, 3-pos), J5 (loop ch2, 3-pos) — each behind its gas-discharge tube and series resistors, so the cable glands go in the bottom of the case
- **Left edge:** J13 (USB-C — charging **and** console/programming, SMD; D± wired to the ESP32 native USB pins)
- **Top-right corner:** U6, with J10 (programming header, 6-pin 1.27 mm pitch), RESET/BOOT buttons and the UART jumpers beside it; the antenna pigtail leaves from here
- **Top edge:** J8 (I²C) and J9 (GPIO) expansion headers; the BT1 18650 holder runs across the middle of the board
- **Mounting:** four M3 holes — the bottom corners, top-left, and the right edge below the module

- **J4, J5, J6, J7, J12** — Phoenix Contact MC 1,5 THT pluggable headers, 3.5 mm pitch (project footprint, Ø1.40 mm drill), wave-soldered. The mating Phoenix FMC 1,5 push-in plugs are not soldered: they are on the PCBWay BOM as ship-loose lines SHIP1/SHIP2 (see the installation guide's shopping list).
- **J10** — 1.27 mm pitch THT vertical programming header (6-pin), wave-soldered.
- **J8, J9** (expansion headers) — **DNF** (do not populate) on all production boards. Footprints are present on the PCB for future use; no components are installed.
- **Antenna:** the W.FL → SMA bulkhead pigtail and the antenna are not soldered (they ship loose, BOM lines SHIP3 and SHIP4); the pigtail is clipped onto U6's W.FL socket by hand when the board goes into the case.

### 4–20 mA loop

The MT3608B boost converter lifts VLOOP to **16 V** (R23 1.91 MΩ / R24 75 kΩ → 15.88 V) to power the transducer loop. Each channel's LOOP+ is fed through a two-transistor current limiter (sense resistor R52/R54, BCP53 pass Q8/Q10 in SOT-223, clamp Q9/Q11) that holds a shorted cable at ≈26–36 mA, so the firmware just reports the short — before design change #21 a short pulled amps from the cell and tripped the DW01A protection, leaving the device dead until a charger reconnected. The limiter costs ≈0.46 V at 20 mA, which is why VLOOP went from 12 V to 16 V: a transducer now gets at least ≈12.2 V at 20 mA (VLOOP −5 %, after the limiter, the two 10 Ω surge resistors and the 100 Ω shunt), comfortable for 9–36 V and 10–30 V types; 12 V-minimum types work only with short cables (≤ ≈11 Ω loop resistance). The boost is asynchronous: D15 (MBRA340T3G Schottky) carries the switch node to VLOOP, and a Q3 (P-FET) / Q4 (level-shifter) load-disconnect switch in series with the inductor prevents VBAT from leaking through L1 + D15 to the loop terminals during deep sleep. GPIO5 drives both the MT3608B EN and the Q4 gate; R27 pulls the net low while GPIO5 is isolated in deep sleep.

Firmware gates GPIO5 high for `CONFIG_WELLD_VLOOP_SETTLE_MS` — **10 ms** by default: MT3608B soft-start plus rail settling through the Q3 load-disconnect P-FET into C22 (raised from 5 ms in the 2026-07 PCB review) — before reading, then drives it low immediately after. Before that it pulses GPIO5 for about 0.1 s, each pulse a little longer than the last (`CONFIG_WELLD_VLOOP_SOFT_START`), so that charging the rail doesn't pull a worn or cold cell down far enough to restart the device. The transducer must also produce a valid output within that window: if its datasheet start-up (switch-on) time is longer, raise the option to match. Many datasheets give none, so the local config template starts at 500 ms; the [installation guide](docs/installation.md#8-configure) has a bench test for the right value.

The ADS1115 measures the voltage across a shunt resistor on the loop return: PGA ±4.096 V, single-shot at 860 SPS, AIN0 vs GND. (20 mA × 100 Ω = 2.0 V would sit at the very top of the ±2.048 V range, which clips at 20.47 mA — too low to see the > 21 mA short-circuit fault.)

10 nF X7R bypass capacitors (C34 / C35) are placed directly across each 100 Ω shunt resistor (R2 / R4) to suppress HF pickup from the loop cable. The RC corner is ~160 kHz, well above the measurement bandwidth.

Each loop cable first meets a 3-electrode 90 V gas-discharge tube (GDT1 / GDT2, TDK T83-A90X) that shorts both wires to the EARTH lug in a lightning-induced surge, then 10 Ω pulse-proof resistors (R70–R73) that make the tube fire before the board-side clamps saturate. The loop signal terminals are protected by SMAJ5.0A TVS diodes (D9 / D10, 400 W, DO-214AC/SMA). The 5 V standoff (6.4 V minimum breakdown) keeps the 2.0 V working point far below the knee, so leakage stays negligible; Behind them, R3 / R5 (1 kΩ) and the D1 rail clamp protect the ADS1115 inputs: with the cable shorted, the loop limiter keeps the signal node at ≤ ≈3.5 V; should a limiter fail, D9 holds it at ≈7–8 V while VLOOP is on and 1 kΩ limits the current D1 dumps into +3V3 to ≈3.5 mA (with the earlier 100 Ω it was ≈40 mA, more than the LDO-fed rail can absorb). C3 / C5 (100 nF) form a filter with the shunt and the series resistor (τ = (R2 + R3)·C3 ≈ 110 µs, ≈1.45 kHz) that settles to 0.01 % in about 1 ms; C4 / C6 are DNP footprints (value `10uF DNF`) — fitting them would slow the input to τ ≈ 11 ms. The forward diode of the TVS clamps negative transients. (The earlier SMAJ3.3CA leaked up to 800 µA at its standoff — replaced 2026-07-14.)

The probe cable (J6) can run 5 m down the well, so it gets the same first stage: GDT3 from VCC and DATA to EARTH, then R75 (220 Ω pulse-proof) in DATA and R28 (100 Ω pulse-proof) in the VCC feed. Behind R75 the DATA line is clamped by D12, a PRTR5V0U2X dual-channel rail clamp in SOT-143B (the same part as D1 at the ADS1115 inputs), with C46 (100 nF) on D12's VCC pin to take the clamped current. D12 clamps the data line to 3V3 + ~0.5 V during an ESD transient in sub-nanosecond response time. The added capacitance per channel is 0.5 pF, which is negligible compared to the 800 pF DS18B20 bus limit and does not affect 1-Wire timing.

### Battery monitoring

The **MAX17048 fuel gauge** (U10, I²C 0x36) is the primary source: each wakeup the firmware reads its cell voltage (VCELL, ±7.5 mV) and state of charge (SOC — ModelGauge, from the cell's voltage behaviour, no sense resistor) and reports them on EP2 and EP8. The gauge runs on its power-on defaults and hibernates at ≈4 µA while the cell is idle. When it has no valid reading — not fitted (dev boards), within ≈1 s of a cell being inserted, or an I²C failure — the firmware falls back to the divider below and EP8 reports "unknown".

The fallback battery voltage is read via the gated resistor divider (R7 100 kΩ / R8 100 kΩ) on ADS1115 AIN2. The divider is disconnected on the **high side** by Q5 (AO3407 P-FET) between VBAT and R7; GPIO15 drives the Q2 level-shifter (AO3400A) that pulls Q5's gate low. GPIO15 is pulsed HIGH for 1 ms (a busy-wait, exact at any tick rate) before reading, then LOW immediately after — C8 across R8 is 1 nF so the mid-node settles well inside that 1 ms window. With Q5 off the divider is completely dead: AIN2 rests at 0 V through R8, eliminating sleep leakage into the ADS1115 input ESD diodes. The divider ratio is 2.00 (200/100), mapping 4.2 V full charge to 2.1 V — the firmware reads AIN2 with the ADS1115 **±4.096 V** PGA (±2.048 V would clip right at full charge).

The battery protection chain: **BT1 cell+ (VBAT_RAW) → D13 (SMAJ5.0CA TVS, at the cell tab) → D5 (AO3401A reverse-polarity MOSFET) → VBAT system rail**, and on the negative side **cell− → Q6 (AO8810, switched by the U13 DW01A) → system GND**.

D13 is a SMAJ5.0CA bidirectional TVS (ST SMAJ5.0CA-TR, 400 W, DO-214AC/SMA). Its 5 V standoff is above the 4.2 V 1S full-charge voltage so it does not conduct in normal operation, and because it is bidirectional it does not conduct with a cell inserted backwards either (it sits across the holder, ahead of D5). Cable-induction surges are absorbed before they reach D5 and downstream circuits.

D5 (AO3401A, SOT-23) is a logic-level P-channel MOSFET placed in series on cell+. Its body diode blocks reverse current when the battery is connected with reversed polarity; in normal operation the MOSFET is on (Vgs = −Vbat — more than twice the −1.3 V Vgs(th) max even at the 3.0 V 1S cutoff, and inside the datasheet's −2.5 V test point of ≤ 85 mΩ, so the drop stays below 0.1 V at 1 A). Q3, the boost's input switch, is the same part for the same reason.

R31 (10 kΩ, 0402) connects D5's gate to GND. R31 holds Vgs = −Vbat so the MOSFET is unconditionally on whenever a battery is present, regardless of firmware state.

### Enclosure

The case is in [`hardware/case/`](hardware/case/README.md): a sealed, 3D-printed ASA box designed in OpenSCAD (`welld_case.scad`), with print-ready STLs, print settings, the hardware list and the assembly steps. A fit check renders it against the board's own 3D export.

![The WellD case](hardware/case/img/closed.png)

- **Size:** base 211 × 185 × 38 mm including its four mounting ears (screw holes 197 × 87 mm apart, so a post needs a backing board); lid 184 × 188 mm. Mount it with the glands facing down.
- **Openings:** six glands in the bottom wall (solar, spare, probe, earth wire, loop 1, loop 2); a split gland in the left wall for a USB-C cable that stays plugged into J13; an ePTFE breather vent; the antenna's SMA bulkhead in the top wall.
- **Seal:** 2 mm silicone cord in the lid, eight M3 screws into heat-set inserts outside the seal, and hard stops so the cord can't be over-squeezed.
- **Inside:** the board on four M3 standoffs, a captive M4 nut under the earth lug (H5), and pads on the lid that keep the 18650 in its holder.

What the board gives the case (mounting drawing [`docs/install/mounting.png`](docs/install/mounting.png)):

- **Board:** 115 × 116 × 1.6 mm, all parts on top; tallest is the 18650 holder with its cell, ≈21 mm. Four M3 holes (H1 (4, 4), H2 (111, 4), H3 (4, 112), H4 (111, 64) mm from the bottom-left corner).
- **Connectors:** the five pluggable terminals and the earth lug along the bottom edge; USB-C (J13) on the left edge, 102 mm up; the antenna's W.FL socket at (94.2, 110.4).
- **No battery bay:** the single 18650 lives in the on-board holder (BT1); the lid has to clear it and let it be swapped.
- **Reachable with the lid off:** TP13 / TP4 (factory reset), the RESET and BOOT buttons and the J10 PROG header in the top-right corner.

---

## Quickstart

### Prerequisites

- ESP-IDF **v6.0.1** installed and sourced — see the [Espressif getting-started guide](https://docs.espressif.com/projects/esp-idf/en/v6.0.1/esp32c6/get-started/)
- Custom PCB (or dev board — see legacy section below)

### Build and flash

```bash
git clone https://github.com/kinggh0stee/WellD.git
cd WellD

# one-time: select the target chip
idf.py set-target esp32c6

# local config — copy the template and edit it (gitignored; the root
# CMakeLists.txt layers it over sdkconfig.defaults). Defaults only seed a NEW
# sdkconfig — re-run `idf.py set-target esp32c6` after editing it.
cp sdkconfig.defaults.local.example sdkconfig.defaults.local
$EDITOR sdkconfig.defaults.local
idf.py set-target esp32c6

# build and flash
idf.py build
idf.py -p /dev/ttyACM0 flash monitor   # PCB USB-C (native USB); a dev board's UART port is usually /dev/ttyUSB0
```

Or use the interactive menu: `idf.py menuconfig` → **WellD Configuration**.

---

## Configuration

All options have sensible defaults. Only change what differs from your hardware.

### Sensor

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WELLD_SENSOR_SHUNT_MILLIOHMS` | `100000` | Loop shunt resistor value in milliohms (100 Ω = `100000`) |
| `CONFIG_WELLD_SENSOR_MAX_DEPTH_CM` | `600` | Full-scale depth at 20 mA, in cm (10–50000: 10 cm to 500 m). The default for `transducer_range`, which can be changed from Zigbee2MQTT ([Device settings](#5-device-settings)) |
| `CONFIG_WELLD_SENSOR_OFFSET_CM` | `0` | Level offset in cm applied after conversion (±600). The default for `level_offset`, changeable from Zigbee2MQTT; persisted in NVS |
| `CONFIG_WELLD_LOOP2_ENABLED` | `n` | Read the second 4–20 mA input (J5, ADS1115 AIN1) in the same loop-power window and report it on EP9 as `water_level_2`. Leave off when nothing is connected to J5 |
| `CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM` | `600` | Loop 2: full-scale depth at 20 mA, in cm (10–50000). The default for `transducer_range_2`. Only with `CONFIG_WELLD_LOOP2_ENABLED` |
| `CONFIG_WELLD_SENSOR2_OFFSET_CM` | `0` | Loop 2: level offset in cm (±600). The default for `level_offset_2`. Only with `CONFIG_WELLD_LOOP2_ENABLED` |
| `CONFIG_WELLD_DS18B20_GPIO` | `7` | GPIO connected to DS18B20 data pin |

### Battery

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WELLD_BATT_REPORT_ENABLED` | `y` | Report the battery over Zigbee: voltage on EP2 and fuel-gauge state of charge on EP8 (Analog Input). The battery is always measured internally for the low-battery guard (MAX17048, else the AIN2 divider); disabling this only removes the two Zigbee endpoints |
| `CONFIG_WELLD_BATT_DIVIDER_RATIO` | `200` | Divider ratio × 100 — matches the 100 kΩ / 100 kΩ divider (R7/R8): (100+100)/100 = 2.00 |
| `CONFIG_WELLD_BATT_FULL_MV` | `4200` | 1S full-charge voltage (mV): readings above 125 % of it are rejected as a measurement fault; the Z2M converter's `battery_full_mv` mirrors it for the voltage-derived percentage |
| `CONFIG_WELLD_BATT_EMPTY_MV` | `3200` | Voltage (mV) at or below which the device skips the Zigbee send and all NVS writes to protect flash. 3.2 V keeps the LDO-fed 3.3 V rail at ≈3.0 V (the ESP32-C6 minimum) during a full-power TX burst; at a 3.0 V cell the rail sags to ≈2.8 V. Costs the last ≈5 % of capacity |

### Sleep

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WELLD_SLEEP_DURATION_SEC` | `300` | Baseline sleep between readings (seconds); the default for `report_interval`, which can be changed from Zigbee2MQTT. When adaptive sleep is enabled, this is the "normal rate" window; the heavy-pumping band targets default/2 (integer division), so very short base values fall below `WELLD_SLEEP_MIN_SEC` and are clamped, making that band unreachable |
| `CONFIG_WELLD_ADAPTIVE_SLEEP_ENABLED` | `y` | Scale sleep duration to the observed level rate-of-change |
| `CONFIG_WELLD_SLEEP_MIN_SEC` | `60` | Lower bound on adaptive sleep (seconds) |
| `CONFIG_WELLD_SLEEP_MAX_SEC` | `1800` | Upper bound on adaptive sleep (seconds) |

### Zigbee

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WELLD_ZIGBEE_CHANNEL_MASK` | `0x07FFF800` | Channels to scan; narrow to your coordinator's channel to speed up joins |
| `CONFIG_WELLD_ZIGBEE_SEND_DELAY_MS` | `2000` | Minimum time the device stays awake after its last report, in which the coordinator can write settings or offer an update. The device stays awake longer only while a report is still waiting for its acknowledgement (a missing one is given up on after about 6.4 s) |
| `CONFIG_WELLD_ZIGBEE_JOIN_AWAKE_SEC` | `60` | Time the device stays awake after joining a network, so that Zigbee2MQTT can finish its interview. Only after pairing; normal wakeups are not affected |

### Hardware I/O

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WELLD_I2C_SDA_GPIO` | `18` | I²C SDA pin (ADS1115). GPIO10/11 unavailable on the MINI-1 module |
| `CONFIG_WELLD_I2C_SCL_GPIO` | `19` | I²C SCL pin (ADS1115) |
| `CONFIG_WELLD_VLOOP_GPIO` | `5` | MT3608B EN + Q3/Q4 load-disconnect — 16 V loop supply enable. Held HIGH for `CONFIG_WELLD_VLOOP_SETTLE_MS` before each 4–20 mA read, LOW right after |
| `CONFIG_WELLD_VLOOP_SETTLE_MS` | `10` | Loop warm-up before the reading (10–1000 ms). 10 ms covers the PCB's 16 V rail (it settles through the Q3 P-FET into C22); raise it to the transducer's datasheet start-up / switch-on time if that is longer. Above 10 ms the firmware samples AIN0 once the rail is up and switches the loop straight off at ≥ 25 mA, confirmed by a second reading 5 ms later (a cable shorted to the signal wire; shunts ≤ ≈115 Ω), instead of holding it on for the whole warm-up |
| `CONFIG_WELLD_VLOOP_SOFT_START` | `y` | Switch the 16 V loop supply on in growing pulses (about 0.1 s, before the warm-up) to limit the draw from a worn or cold cell. Turn it off only if bench check 16 in `fab_checklist.md` shows that the MT3608B's own soft-start is enough. No effect on a dev board with its own loop supply |
| `CONFIG_WELLD_SOLAR_DETECT_GPIO` | `6` | Solar charger /CHRG (CN3791) — solar-charging-active detect (active-low) |
| `CONFIG_WELLD_BATT_DIV_EN_GPIO` | `15` | Battery-divider enable — Q2 level-shifter gate, switching the Q5 high-side P-FET |
| `CONFIG_WELLD_ADS1115_DRDY_GPIO` | `22` | ADS1115 ALERT/DRDY interrupt input (moved off GPIO12, now native USB D−) |
| `CONFIG_WELLD_STATUS_LED_ENABLED` | `y` | Blink the status LED D4: a 20 ms heartbeat every wakeup and patterns when a report fails ([Status LED](#status-led)). About 1.3 mA while lit — well under 0.1 mAh a day. Opening SJ3 disables the LED in hardware |
| `CONFIG_WELLD_STATUS_LED_GPIO` | `14` | Status LED pin (GPIO14 → R14 → D4 → SJ3 → GND, active high) |
| `CONFIG_WELLD_SPARE_INPUT_ENABLED` | `n` | Read a dry contact on the spare terminal J7 every wakeup and report it on EP10 as `spare_input` — a float switch as an independent water alarm, a pump-running relay contact, a door switch. The internal pull resistor is on for ~4 ms per wakeup only |
| `CONFIG_WELLD_SPARE_INPUT_GPIO` | `3` | Spare input pin (J7 SIG through R77 220 Ω) |
| `CONFIG_WELLD_SPARE_INPUT_ACTIVE_LOW` | `y` | `y`: contact between J7 SIG and J7 GND, active when closed (internal pull-up). `n`: contact or 3.3 V logic output between J7 3V3 and SIG, active when closed / high (internal pull-down) |

### Advanced / diagnostics

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WELLD_ADC_OVERSAMPLE_ENABLED` | `n` | Take 3 ADS1115 samples per measurement and report the median. Opt-in for electrically noisy installations (pump motor interference, long cable runs). Costs ~6 ms extra active time per wakeup (two extra ~1.2 ms conversions per channel); leave off for maximum battery life |
| `CONFIG_WELLD_TEMP_COMPENSATION_ENABLED` | `y` | Correct the level for water density: `level × ρ(ref) / ρ(T)`, with the pure-water density of Tanaka (2001). Water warmer than the reference is less dense, so the transducer reads low and the level is raised — by 0.03 % at 10 °C and 0.43 % at 30 °C for the default reference. Skipped when the DS18B20 fails and outside 0–40 °C |
| `CONFIG_WELLD_TEMP_COMPENSATION_REF_C` | `4` | Water temperature the transducer's metre scale assumes (0–40 °C). Nearly every datasheet uses the conventional metre of water column (9.80665 kPa = 1000 kg/m³, water at ≈4 °C), so leave 4 unless yours states e.g. "calibrated in 20 °C water". Replaces the linear `…_PPM_PER_C` coefficient (removed in 1.2.1) |
| `CONFIG_WELLD_DS18B20_RESOLUTION_BITS` | `11` | DS18B20 conversion resolution: 9 / 10 / 11 / 12 bit. Conversion wait: 100 / 200 / 400 / 800 ms (the ds18b20 driver's timing). 11-bit gives 0.125 °C steps — adequate for well water monitoring and saves 400 ms per wakeup vs 12-bit |
| `CONFIG_WELLD_FACTORY_RESET_GPIO` | `23` | If this GPIO is held LOW at boot, NVS and the Zigbee network state are erased and the device reboots factory-new — re-pair it with permit-join (moved off GPIO13, now native USB D+). Internal pull-up enabled; leave unconnected for normal operation |
| `CONFIG_WELLD_SELFTEST_ENABLED` | `n` | Exercise all peripherals on every boot and log PASS/FAIL. Adds ~200 ms to boot time; useful for factory QA and PCB bring-up |
| `CONFIG_WELLD_DIAGNOSTIC_MODE_ENABLED` | `n` | Stay awake for `WELLD_DIAGNOSTIC_STAY_AWAKE_SEC` after each sensor read, printing verbose logs. Deep sleep is still entered after the window expires |
| `CONFIG_WELLD_DIAGNOSTIC_STAY_AWAKE_SEC` | `60` | Stay-awake window when diagnostic mode is enabled (seconds, 10–300). Depends on `WELLD_DIAGNOSTIC_MODE_ENABLED` |
| `CONFIG_WELLD_ZIGBEE_BACKOFF_MAX_MS` | `500` | Random delay before the Zigbee stack starts commissioning on each wakeup (0–5000 ms). Jitters start time to avoid simultaneous joins from multiple devices after a power outage |
| `CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC` | `240` | Abort an OTA download after this long without receiving a block (60–600 s). Measured since the last block — a full ~650 KB transfer takes many minutes and is never cut off while it is moving |
| `CONFIG_WELLD_RTC_LOG_PRINT_ENABLED` | `n` | Print RTC event log on wakeup — enable when diagnosing a retrieved device over USB; leave off in production |

---

## Zigbee2MQTT integration

### 1. Install the external converter (before pairing)

Zigbee2MQTT 2.x loads converters from the `external_converters` folder inside its data folder: the folder that holds `configuration.yaml`, for example `/opt/zigbee2mqtt/data`, or `/config/zigbee2mqtt` for the Home Assistant app (add-on). The converter needs its `lib` folder beside it, so copy both:

```bash
mkdir -p /opt/zigbee2mqtt/data/external_converters
cp -r zigbee2mqtt/welld.js zigbee2mqtt/lib /opt/zigbee2mqtt/data/external_converters/
```

New installations from Zigbee2MQTT 2.11 on have external converters switched off. Turn them on in `configuration.yaml`:

```yaml
advanced:
  enable_external_js: true
```

Restart Zigbee2MQTT:

```bash
sudo systemctl restart zigbee2mqtt
```

If the log says `Cannot find module './lib/welld_convert'`, the `lib` folder is missing. Zigbee2MQTT has then renamed the converter to `welld.js.invalid`: copy both again and restart. Pasting `welld.js` into the frontend's converter page doesn't work for the same reason. The `external_converters:` list in `configuration.yaml` was for Zigbee2MQTT 1.x and does nothing now.

### 2. Pair the device

Enable permit-join in `configuration.yaml`, power up the board, and wait for the join. First pairing takes up to 25 s, and the device then stays awake for another minute while Zigbee2MQTT interviews it; subsequent wakeups resume the network in a few seconds from the state cached in the `zb_storage` partition (no permit-join needed). Disable permit-join once paired.

### 3. MQTT payload

The device publishes to `zigbee2mqtt/<friendly_name>` on each wakeup:

```json
{
  "water_level": 3.42,
  "water_level_rate": 12.5,
  "temperature": 12.3,
  "battery_voltage": 3.92,
  "battery": 71,
  "zb_fails": 0,
  "device_lqi": 156,
  "solar_charging": false
}
```

- `water_level` is `null` when the pressure loop reads below 3.5 mA (open circuit / broken wire) or above 21 mA (short circuit / shorted transducer). Trigger a Home Assistant alert on `water_level is null` to catch both fault conditions.
- `water_level_2` (EP9, firmware ≥ 1.4.0) is the second transducer on J5, published only by devices built with `CONFIG_WELLD_LOOP2_ENABLED`, with its own range and offset (`CONFIG_WELLD_SENSOR2_*`) and the same `null` rule. It is stored and burst-reported after an outage like `water_level`, but has no temperature correction (the DS18B20 sits with the J4 transducer; the correction is below 0.1 % in well water) and no rate of change.
- `water_level_rate` is signed cm/h. Positive = recovering, negative = drawing down. Omitted on the first valid wakeup after a cold boot and during open-loop cycles.
- `temperature` is omitted when the DS18B20 is not detected.
- `battery_voltage` (EP2) is the MAX17048 fuel gauge's cell voltage, or — when the gauge has no valid reading — the ADS1115 AIN2 voltage divider (R7/R8 100 kΩ / 100 kΩ, switched high-side by Q5 under GPIO15 control).
- `battery` is the fuel gauge's state of charge (EP8, firmware ≥ 1.3.0), rounded to whole percent. The device sends it just before the voltage and the converter then keeps the voltage report from overwriting it, so `battery` changes once per wakeup. When the device reports no state of charge (no gauge, a gauge without a valid reading, or older firmware), `battery` is derived from `battery_voltage` using the device options `battery_full_mv` / `battery_empty_mv`. Options are coerced to numbers (YAML strings like `"4200"` are accepted) and fall back to the defaults 4200 / 3200 mV (matching the firmware's `CONFIG_WELLD_BATT_FULL_MV` / `CONFIG_WELLD_BATT_EMPTY_MV`) for anything missing or non-numeric. If the thresholds are misconfigured (`battery_full_mv <= battery_empty_mv`), the voltage is still published but the percentage is omitted. When the firmware cannot trust its battery reading (read failed, or below 2.0 V / above 125 % of full charge) it reports −1 and both `battery_voltage` and `battery` are published as `null`, so Home Assistant shows them unavailable — the low-battery guard is blind until the reading recovers.
- `zb_fails` is the number of consecutive failed send attempts that preceded this report (0 = healthy). From 3 failures the device sleeps its maximum interval between attempts until one succeeds.
- `device_lqi` is the link quality measured on the device side (EP6, 1–255) — the LQI of the device's parent entry in its own neighbor table. It is distinct from Zigbee2MQTT's own `linkquality` field, which comes from the coordinator side of the link. A value of 0 means "unknown" (no parent entry found) and is not published. Firmware ≤ 1.0.2 always sent 0, so the key only appears from firmware 1.0.3 onwards.
- `solar_charging` is a **boolean** (binary expose): `true` = the solar MPPT charger (CN3791) is actively charging, `false` = not charging.
- `spare_input` (EP10, firmware ≥ 1.5.0) is the contact on the spare terminal J7, `true` = active; only from devices built with `CONFIG_WELLD_SPARE_INPUT_ENABLED`.
- `transducer_range`, `level_offset` and `report_interval` (plus `transducer_range_2` / `level_offset_2` with loop 2) are the [device settings](#5-device-settings) the device is using, reported every wakeup (firmware ≥ 1.5.0).
- When previous sends failed, the buffered readings (up to 8, RTC store-and-forward) are burst-reported oldest-first before the current reading, so the coordinator receives the full history in order.
- A wakeup counts as sent only when the coordinator has acknowledged every report (firmware ≥ 1.6.0); otherwise its reading is buffered. The acknowledgement comes from the coordinator's radio. An adapter that keeps running while Zigbee2MQTT is stopped may still acknowledge, and that reading is lost.
- The converter rejects malformed reports: any non-numeric or non-finite `presentValue` is dropped instead of being published.

### 4. Home Assistant

The Z2M–Home Assistant integration auto-creates these entities:

| Entity | Unit / values |
|--------|---------------|
| `sensor.<name>_water_level` | m |
| `sensor.<name>_water_level_2` | m — only with `CONFIG_WELLD_LOOP2_ENABLED` |
| `sensor.<name>_water_level_rate` | cm/h |
| `sensor.<name>_temperature` | °C |
| `sensor.<name>_battery_voltage` | V |
| `sensor.<name>_battery` | % — fuel-gauge state of charge; voltage-derived without one (then omitted when `battery_full_mv <= battery_empty_mv`) |
| `sensor.<name>_zb_fails` | count, 0–255 |
| `sensor.<name>_device_lqi` | device-side LQI, 1–255 (needs firmware ≥ 1.0.3; 0 = unknown is never published) |
| `binary_sensor.<name>_solar_charging` | on / off |
| `binary_sensor.<name>_spare_input` | on / off — only with `CONFIG_WELLD_SPARE_INPUT_ENABLED` |
| `number.<name>_transducer_range`, `number.<name>_level_offset`, `number.<name>_report_interval` | settable — see [Device settings](#5-device-settings) |

#### Alerts blueprint

[`homeassistant/blueprints/automation/welld_alerts.yaml`](homeassistant/blueprints/automation/welld_alerts.yaml) is an automation blueprint for one WellD. It sends five alerts, each once when its condition starts:

| Alert | When |
|-------|------|
| Low water | `water_level` falls below your threshold (default 1.0 m) |
| Fast drop | `water_level_rate` falls faster than your threshold (default 300 cm/h): a leak, or a pump that won't stop. Keep it above your normal pumping |
| Sensor fault | `water_level` turns unknown: the transducer loop is open or shorted ([TROUBLESHOOTING.md](TROUBLESHOOTING.md)) |
| Low battery | `battery` falls below your threshold (default 20 %) |
| Silent | Nothing has arrived for your chosen time (default 2 h) |

Import it in Home Assistant under *Settings → Automations & scenes → Blueprints → Import blueprint* with the URL `https://github.com/kinggh0stee/WellD/blob/master/homeassistant/blueprints/automation/welld_alerts.yaml`. Then create an automation from it, pick the device's sensors, and add your notification as its action, using `{{ title }}` and `{{ message }}` (for example a `notify.mobile_app_<phone>` action). For the silent alert, pick Zigbee2MQTT's `last_seen` sensor: turn on *Settings → Advanced → Last seen* in Zigbee2MQTT and enable `sensor.<name>_last_seen` in Home Assistant. Without it, pick `battery_voltage`, which changes at most wakeups. Needs Home Assistant 2024.10 or newer.

### 5. Device settings

From firmware 1.5.0 the transducer range, the level offset and the report interval can be changed from Zigbee2MQTT (device page → *Exposes*, or the `number` entities in Home Assistant) instead of rebuilding the firmware:

| Setting | Unit | Range | Default (Kconfig) |
|---------|------|-------|-------------------|
| `transducer_range` | m | 0.1–500 | `CONFIG_WELLD_SENSOR_MAX_DEPTH_CM` / 100 — the water column at 20 mA, e.g. 5 for a 0–5 m transducer |
| `level_offset` | cm | −600–600 | `CONFIG_WELLD_SENSOR_OFFSET_CM` (see [Level offset calibration](#level-offset-calibration)) |
| `report_interval` | s | 30–3600 | `CONFIG_WELLD_SLEEP_DURATION_SEC` |
| `transducer_range_2`, `level_offset_2` | m, cm | as above | `CONFIG_WELLD_SENSOR2_*` — only on devices built with `CONFIG_WELLD_LOOP2_ENABLED` |

The device sleeps between reports, so a change takes a wakeup or two:

1. Zigbee2MQTT keeps the new value and sends it as soon as the device's next report arrives. The device collects it in the few seconds it stays awake and saves it.
2. The device uses it from then on: a new `report_interval` from the sleep that follows, a new range or offset from the next reading. A new range or offset for J4 restarts the rate of change, so `water_level_rate` skips one report instead of showing a false jump.
3. The device reports the settings it uses every wakeup; the value shown in Zigbee2MQTT changes once the device has applied it.

With adaptive sleep on (the default), `report_interval` is the interval while the level moves 5–10 cm/h; the device still stays between `CONFIG_WELLD_SLEEP_MIN_SEC` and `CONFIG_WELLD_SLEEP_MAX_SEC` (see [Adaptive sleep](#adaptive-sleep--rate-of-change)). The values live in the device's NVS: they survive OTA updates and power loss, and a [factory reset](#factory-reset) returns to the Kconfig defaults. A value Zigbee2MQTT has not delivered yet is lost if Zigbee2MQTT restarts; set it again. The settings travel in cluster 0xFC10 on endpoint 1 (attributes 0–4, no manufacturer code).

---

## OTA firmware updates

The device runs a Zigbee OTA Upgrade client. Zigbee2MQTT (`ota: true` in the converter) distributes images automatically once placed in its OTA folder.

### 1. Bump the version

Edit `PROJECT_VER` in the root `CMakeLists.txt`:

```cmake
set(PROJECT_VER "1.0.2")   # MAJOR.MINOR.PATCH
```

The OTA file-version `0xMMmmPP00` (major << 24 | minor << 16 | patch << 8; e.g. `1.0.2` → `0x01000200`) is derived from `PROJECT_VER` at build time — **don't edit `OTA_FW_VERSION` directly.** The build fails loudly on a malformed `PROJECT_VER`.

### 2. Build the OTA image

**From a GitHub Release (no local build):** commit the version bump to `master`, then tag it:

```bash
git tag v1.5.0 && git push origin v1.5.0
```

The *Release* workflow (`.github/workflows/release.yml`) checks that the tag equals `PROJECT_VER`, builds that commit in the same ESP-IDF container as CI, and publishes a GitHub Release with `welld-<ver>-unsigned.bin`, `welld-<ver>-unsigned.ota.zigbee` and `SHA256SUMS`. Deploy the `-unsigned.ota.zigbee` file as it is (step 3).

Only a board you built with **Secure Boot** on (off by default, see `sdkconfig.defaults.local.example`) refuses an unsigned update. For that one, download the `.bin` and sign it in an ESP-IDF terminal:

```bash
python tools/sign_ota.py --key secure_boot_signing_key.pem welld-1.5.0-unsigned.bin
```

That writes `welld-1.5.0-signed.bin` and `welld-1.5.0.ota.zigbee`, packed with the same manufacturer code, image type and file version as below. Deploy that `.ota.zigbee` instead.

**Locally:** after `idf.py build`, wrap the binary with the in-repo packer (stdlib Python; same file layout as esp-zigbee-sdk's `image_builder_tool`):

```bash
python tools/ota_image_create.py \
    --manufacturer-code 0x1234 \
    --image-type 0x0001 \
    --file-version 0x01000200 \
    --output welld-v1.0.2.zigbee \
    build/welld.bin
```

`--manufacturer-code` and `--image-type` **must** match the constants in `components/zigbee/zigbee.c` (`0x1234` / `0x0001`). The device rejects mismatched headers — don't wildcard them to `0xFFFF`.

`--file-version` must increase monotonically and match the `0xMMmmPP00` encoding of `PROJECT_VER`; the device only installs images with a higher version than the running one. (CI derives it automatically and packs `build/welld.ota.zigbee` on every build to prove the step works; the no-third-party-actions policy means it is not uploaded as an artifact.)

### 3. Deploy

```bash
cp welld-v1.0.2.zigbee /opt/zigbee2mqtt/data/ota/
```

List the file in a local OTA override index (`ota: zigbee_ota_override_index_location:` in Zigbee2MQTT's `configuration.yaml` — see the Zigbee2MQTT OTA documentation for the index format), then request the update for the device in the frontend. The device sends a Query Next Image request on every wakeup (a sleepy device can't be reached by an Image Notify), so the download starts on its next wakeup after the request; it arrives in ≤ 128-byte blocks — expect many minutes for a ~650 KB image — and the device reboots into the new firmware.

> **Upgrading to 1.5.0:** update the external converter first (the settings, `spare_input` and its tests are new), then OTA. The settings start at the values the device already uses (its Kconfig defaults and any stored offset), so nothing changes until you set one. Re-interview the device once if you build with `CONFIG_WELLD_SPARE_INPUT_ENABLED` (new endpoint 10). The status LED is on by default: a short flash every wakeup — open SJ3 or set `CONFIG_WELLD_STATUS_LED_ENABLED=n` to keep it dark.

> **Upgrading to 1.4.0:** nothing changes unless you build with `CONFIG_WELLD_LOOP2_ENABLED` for a second transducer on J5. That adds endpoint 9: update the external converter and re-interview the device once (Z2M frontend → device → *Reconfigure/Interview*) so `water_level_2` appears. The store-and-forward buffer's RTC layout changed, so a backlog held across the OTA reboot is discarded once.

> **Upgrading to 1.3.0:** the fuel-gauge state of charge arrives on a new endpoint (EP8). If `battery` keeps showing the voltage-derived percentage after the OTA on a board with the gauge, re-interview the device (Z2M frontend → device → *Reconfigure/Interview*) so Zigbee2MQTT learns the new endpoint, and update the external converter at the same time.

> **Upgrading from ≤ 1.0.2:** firmware 1.0.3 adds the battery endpoint (EP2) to the device descriptor. Zigbee2MQTT caches the endpoint list from the original interview, so after the OTA completes, re-interview the device (Z2M frontend → device → *Reconfigure/Interview*, or re-pair) to surface the new `battery_voltage` / `battery` entities. Also note the Kconfig option rename below — a stale `CONFIG_WELLD_BATT_ADC_CHANNEL=-1` line in `sdkconfig.defaults.local` is silently ignored; set `CONFIG_WELLD_BATT_REPORT_ENABLED=n` if you want battery reporting to stay off.

### OTA rollback guard

A bad update is undone in one of two ways, depending on how far it gets:

- **It crashes before the firmware's own guard runs:** the bootloader starts a new image once on trial (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`) and goes back to the previous image at the next reset. This part lives in the bootloader, which only a USB flash can change.
- **It crashes later, or runs but never manages to send:** the firmware counts consecutive boots without a successful Zigbee send. On the 3rd it rolls back to the previous image in the **inactive OTA slot** (`esp_ota_get_next_update_partition()`). The counter is kept in RTC memory that a crash or watchdog restart leaves alone (`RTC_NOINIT_ATTR`, with a checksum), and it belongs to one image, so a freshly updated or rolled-back image starts from 0.

An image that has sent successfully once is never rolled back, and nothing happens when the inactive slot holds no valid image (first flash).

---

## Operations

### Level offset calibration

Set `level_offset` from Zigbee2MQTT ([Device settings](#5-device-settings), firmware ≥ 1.5.0) or `CONFIG_WELLD_SENSOR_OFFSET_CM` at build time to shift the reported level without moving the transducer. For example, if the transducer hangs 15 cm above the well bottom, set the offset to `+15` to report depth from the bottom of the well (`level = column above the transducer + offset`); use a negative offset when your zero point is above the transducer, e.g. `-50` when it hangs 50 cm below the outlet pipe you want to measure from.

The offset is persisted in NVS (key `offset_cm` in namespace `welld`) and clamped to ±600 cm. It is added after the water-density correction, which applies to the measured water column only — the offset is geometry, not water. A reading that the offset would push below zero is reported as 0 m.

### Adaptive sleep & rate of change

The device remembers its last valid reading and elapsed time in RTC slow memory (preserved across deep sleep, zeroed on cold boot). At each wakeup it computes a signed rate of change in cm/h and uses it to:

1. **Report `water_level_rate`** to Zigbee2MQTT.
2. **Adjust the next sleep duration** when `CONFIG_WELLD_ADAPTIVE_SLEEP_ENABLED=y`:

   | Rate (cm/h) | Sleep target | Interval at defaults | Condition |
   |-------------|--------------|----------------------|-----------|
   | 0 – 2       | max          | 1800 s | well at rest |
   | 2 – 5       | default × 2  | 600 s  | slow drawdown |
   | 5 – 10      | default      | 300 s  | active pumping |
   | 10 – 20     | default / 2  | 150 s  | heavy pumping |
   | ≥ 20        | min          | 60 s   | rapid event |

   The middle bands scale from `WELLD_SLEEP_DURATION_SEC` (integer division for the /2 band); the result is always clamped to `[WELLD_SLEEP_MIN_SEC, WELLD_SLEEP_MAX_SEC]`, so a very short base value makes the heavy-pumping band collapse into the minimum.

Set `CONFIG_WELLD_ADAPTIVE_SLEEP_ENABLED=n` for a fixed reporting cadence.

### Status LED

With `CONFIG_WELLD_STATUS_LED_ENABLED` (default on) the green LED D4 shows what the device is doing, so it can be checked on site without a laptop:

| Pattern | Meaning |
|---------|---------|
| One short flash every report interval | Heartbeat: the device woke and took a reading |
| 3 short flashes, up to ~25 s after the heartbeat | The report did not get through: the coordinator or the device's parent router is unreachable. The reading is kept and sent with the next successful report; from 3 failures in a row the device waits its maximum interval between attempts |
| 2 long flashes, up to ~25 s after the heartbeat | Not on a network: the device is factory-new (or was reset) and could not join. Open permit-join on the coordinator; it tries again every wakeup |
| 5 fast flashes, then a restart | Factory reset done (GPIO23 held LOW at boot) |

No flash at all means no power, a flat cell (below `CONFIG_WELLD_BATT_EMPTY_MV` the device still flashes, then sleeps its maximum interval), or SJ3 open. Press RESET (SW1) to see a heartbeat straight away.

### Factory reset

Hold `CONFIG_WELLD_FACTORY_RESET_GPIO` (default GPIO23) LOW during boot to erase NVS (calibration offset, counters, cached DS18B20 ROM) and the Zigbee network state; the device reboots factory-new and joins again once permit-join is open on the coordinator. On the custom PCB, hold the TP13 pad to TP4 (GND) with tweezers or a wire, press and release RESET (SW1), and keep holding for a second; the USB console shows `factory reset GPIO held LOW — erasing NVS and Zigbee network state`. The internal pull-up is enabled; leaving the pin unconnected causes normal operation. This is the only way the network state is erased — the device never wipes it on its own.

### I2C bus recovery

On every boot, `sensor_i2c_init()` checks whether SDA is stuck LOW (a common symptom of a previous aborted transaction). If SDA is LOW, it clocks 9 SCL pulses to force any stuck I2C slave to release the bus before initialising the I2C master. This is a no-op under normal conditions.

### Pre-sleep GPIO and I2C cleanup

Before every `esp_deep_sleep()` call, `sensor_pre_sleep_cleanup()` is invoked automatically. It removes the ADS1115 DRDY ISR (GPIO22), deletes the I2C semaphore, and releases the I2C bus handles for GPIO18 (SDA) and GPIO19 (SCL). Without this step the I2C driver retains ownership of those GPIOs across the sleep boundary; the driver context is invalid after wakeup and the bus can be left in a partially-driven state. Combined with `esp_sleep_gpio_isolate()`, all GPIOs are in a defined low-leakage state before the core powers down.

### Low-battery protection

When the battery voltage (the fuel gauge's cell voltage, or the divider's without one) drops **to or below** `CONFIG_WELLD_BATT_EMPTY_MV`, the device skips the Zigbee send and all NVS writes, and sleeps for the maximum interval to conserve charge. The rate history is invalidated entirely on this path — the level can drift arbitrarily far across a low-battery blackout, so the first valid reading after recovery re-seeds the history and reports no rate once (the EP4 report is skipped) instead of producing a false rate spike.

A reading **below 2.0 V** or **above 125 % of `CONFIG_WELLD_BATT_FULL_MV`** is not treated as a battery level at all: a running device cannot have such a cell (the DW01A disconnects it at 2.5 V and 4.3 V), so the measurement path has failed — divider not fitted (dev-board builds), Q5/R7 open or AIN2 floating (reads ≈0 V), or R8 open (AIN2 pulled to the clamp, ≈7 V). These checks apply to the gauge's reading too — an implausible one hands over to the divider. If the divider's reading also fails them, the device logs `battery reading … is implausible` (or `battery read failed` when the ADS1115 does not answer), records `BATT_INVALID` in the RTC event log, skips the low-battery guard and keeps reporting — with the battery published as `null` (unavailable) so the fault is visible remotely. Without the window, a missing divider would read a few mV of noise and silence the device for good, and an open R8 would disable the guard without any sign.

### Expected serial output

Normal cycle:

```
I (sensor): voltage=1485 mV  current=14850 µA  level=3.42 m
I (sensor): temperature=12.3 °C
I (sensor): battery=3.921 V, 71.4 % (MAX17048)
I (zigbee): rejoined; reporting level=3.420 m temp=12.3 C batt=3.92 V soc=71.4 % rate=12.5 cm/h
I (main):   sleeping 300 s
```

Solar charging active:

```
I (main): solar charging active (solar /CHRG asserted)
```

No coordinator in range:

```
E (zigbee): timeout — no coordinator found
W (main):   Zigbee send failed (1 consecutive)
I (main):   sleeping 300 s
```

From the third consecutive failure the device backs off (`W (main): 3 consecutive send failures — backing off to 1800 s`) and keeps retrying at the maximum interval; its network membership is kept, so it resumes on its own when the coordinator is back.

Pressure transducer disconnected (open loop, < 3.5 mA):

```
E (sensor): transducer open loop (voltage=12 mV, 120 µA < 3.5 mA)
```

Pressure transducer short circuit (> 21 mA):

```
E (sensor): transducer short-circuit (voltage=2400 mV, 24000 µA > 21 mA)
```

DS18B20 ROM change (sensor replaced):

```
W (sensor): DS18B20 ROM changed: stored=28ff1234ab000002 active=28ff5678cd000003
```

---

## Power

The device spends nearly all of its time in deep sleep. Each wakeup is a few seconds of active current (I²C reads, Zigbee send, 1-Wire conversion): about 2.4 s in simulation, not yet measured on a board, followed by a sleep window of 1–30 minutes depending on rate-of-change. At the default 5-minute interval, average current is well under 1 mA — months of runtime on a single 18650 (3.6 V nominal, ≈3–3.4 Ah for a quality generic cell). The RT9080 LDO's 2 µA quiescent current and the MAX17048's ≈4 µA hibernate current keep the standby draw low (board budget ≈30–50 µA: ≈27–32 µA of IC current plus the reverse leakage of the solar Schottkys D16/D21), and the Q3/Q5 high-side disconnect switches leave no DC path from VBAT during sleep except the IC quiescents and that leakage. Charging is dual-path: solar via the CN3791 MPPT charger (500 mA) and USB-C via the TP4056 (≈580 mA). Both are autonomous, and solar has priority: while the CN3791 is charging, a hardware interlock keeps the TP4056 off, so the cell never sees both at once (with a flat cell the interlock is unpowered and USB charging always works).

Both power-control GPIOs (VLOOP, BATT_DIV_EN) are driven low and the GPIO matrix is isolated (`esp_sleep_gpio_isolate()`) before every `esp_deep_sleep()` call to eliminate leakage through partially-driven outputs during sleep.

---

## Development

### Project layout

```
main/                    wakeup orchestration, NVS fail counter, RTC history, settings, status LED
components/sensor/       I²C (ADS1115), DS18B20, GPIO power control
components/zigbee/       esp-zigbee-lib wrapper, OTA client, BDB commissioning task
components/welld_core/   pure helpers (rate-of-change, adaptive sleep, ZCL encoding)
zigbee2mqtt/welld.js     external converter for Zigbee2MQTT
hardware/pcb/            KiCad 10 project: schematic, BOM, layout rules, check scripts (start at hardware/pcb/README.md)
hardware/case/           OpenSCAD enclosure, print-ready STLs and its fit check (start at hardware/case/README.md)
test/sensor/             on-device Unity tests (1-Wire, NVS round-trips)
test/welld_core/         on-device Unity tests (rate, sleep, ZCL helpers)
test/host/               host CMake test project — no ESP-IDF required
```

### Host tests

Pure helpers (`sensor_level_from_mv`, `sensor_battery_from_mv`, `sensor_temp_in_range`, `welld_*`) are exercised by a plain CMake project under `test/host/`:

```bash
cmake -S test/host -B test/host/build
cmake --build test/host/build
ctest --test-dir test/host/build --output-on-failure
```

CI runs these on every push. No ESP-IDF or hardware required.

### On-device tests

For NVS round-trips and 1-Wire / ADC paths the host runner can't cover:

```bash
idf.py -C test/sensor build flash monitor
idf.py -C test/welld_core build flash monitor
```

CI builds these to catch compile breaks but cannot execute them (real hardware needed).

### CI

`.github/workflows/build.yml` runs eight jobs:

- **ESP-IDF build** — v6.0.1, `esp32c6`, builds the firmware and packs the `.zigbee` OTA image with `tools/ota_image_create.py` (nothing is uploaded — no third-party actions)
- **ESP-IDF build variants** — matrix `features_on` / `features_off`: compiles the code behind non-default Kconfig options
- **C static analysis** — cppcheck over all `main/` and `components/` C sources; fails the build on any finding
- **Version bump check** — PR-only gate; fails if firmware sources changed without bumping `PROJECT_VER` in `CMakeLists.txt`
- **Host unit tests** — plain `ubuntu-latest`, ctest, fetches Unity v2.6.0
- **On-device test build** — compile-only check for `test/sensor` and `test/welld_core`
- **Z2M converter tests** — Node 20, `npm test` in `zigbee2mqtt/`
- **Schematic checks** — KiCad 10.0.8 ERC plus `hardware/pcb/netlist_check.py` and `footprint_check.py`, in KiCad's Docker image: a schematic change that breaks a net, a footprint or ERC fails CI

The build steps live in `tools/ci_build.sh`, shared with `.github/workflows/release.yml`: pushing a `v*.*.*` tag that equals `PROJECT_VER` builds that commit and publishes a GitHub Release with the unsigned app image, its OTA file and checksums (see *OTA firmware updates*). It uses only the `gh` CLI that GitHub's runners already have.

---

## Dev-board build (without the PCB)

The firmware has no ESP32-C6 internal-ADC path — every analog reading goes through the ADS1115. To build on an off-the-shelf ESP32-C6 dev board, follow **[`docs/wiring.md`](docs/wiring.md)**: an ADS1115 breakout on GPIO18/19 (address 0x48, ALERT on GPIO22), the transducer shunt into AIN0 through a 4.7 kΩ protection resistor with an externally powered loop, the DS18B20 on GPIO7, and either a 100 kΩ/100 kΩ battery divider on AIN2 or **AIN2 tied to GND** with `CONFIG_WELLD_BATT_REPORT_ENABLED=n` (a floating AIN2 can read like a flat cell and trip the low-battery guard). Leave the PCB-only GPIOs (5, 6, 15, 23) unconnected. The guide includes a wiring diagram, a net-by-net checklist and the log lines to expect on first boot.
