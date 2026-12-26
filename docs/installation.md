# Installing a WellD

This guide takes an assembled WellD board (rev A, 115 × 116 mm) from the box to a working well-level sensor in Zigbee2MQTT / Home Assistant. Every picture is rendered from the KiCad board by [`gen_install_images.py`](gen_install_images.py), so it shows the board exactly as built. For the dev-board build without the PCB, see [`wiring.md`](wiring.md).

![WellD rev A, 3D view](install/hero.png)

## 1. What you need

The PCBWay order brings the assembled board plus the parts marked **(PCBWay)** below, shipped loose: they are lines SHIP1–SHIP5 of the BOM. Everything else is bought separately.

| Item | Qty | What to buy | Notes |
|------|-----|-------------|-------|
| Battery | 1 | 18650 **Li-ion** cell, name brand (e.g. Samsung 35E, LG MJ1), unprotected, ≈65 mm long | **Never LiFePO4**: both chargers charge to 4.2 V. The board has its own protection (DW01A + AO8810); a longer "protected" cell may not fit the holder |
| Field plugs, 3-pole **(PCBWay)** | 4 | Phoenix Contact 1952270, FMC 1,5/3-ST-3,5 (LCSC C6656826) | For J4, J5, J6, J7. Push-in spring terminals; keep the same brand as the headers |
| Field plug, 2-pole **(PCBWay)** | 1 | Phoenix Contact 1952267, FMC 1,5/2-ST-3,5 (LCSC C5489831) | For J12 (solar) |
| Antenna pigtail **(PCBWay)** | 1 | **W.FL (IPEX 3 / MHF3)** to **SMA** female bulkhead, 0.81 mm cable, 100–150 mm (kinghelm KH-IPEX3-SMA-RG081-150mm, LCSC C709347) | Not U.FL (IPEX 1): the common, larger plug doesn't fit this module, and forcing it can break the socket. Check SMA vs RP-SMA: the pigtail and the antenna must match |
| Antenna **(PCBWay)** | 1 | 2.4 GHz, SMA male, 2–5 dBi (ZIISOR TX2400-JKS-20, 5 dBi, LCSC C54321736) | Outside the case, vertical, clear of the metal casing if possible |
| Level transducer | 1 or 2 | Submersible 4–20 mA, **2-wire**, supply range including 12 V (9–36 V types are ideal), **vented cable** | Pick the range to cover the deepest water column you expect; you enter it in the firmware (section 8). Input 2 (J5) is read only when the firmware is built with `CONFIG_WELLD_LOOP2_ENABLED` (see the J5 wiring row below) |
| Temperature probe | 1 | DS18B20 waterproof probe, 3-wire, 5 m cable | Hangs down the well beside the transducer (used for the water-density correction) |
| Solar panel | 1 | **6 V** nominal, 3–6 W, open-circuit voltage **≤ 10 V** | A "12 V" panel (Voc ≈ 21 V) would destroy the input protection |
| Earth wire | 1 | Green/yellow, ≥ 2.5 mm² (14 AWG), M4 ring lug, clamp for the casing or a ground rod | Bonds the surge protection to earth (section 5) |
| Case | 1 | The 3D-printed WellD case: print files and its full hardware list (cable glands, the USB split gland, breather vent, heat-set inserts, screws, seal cord) in [`hardware/case/`](../hardware/case/README.md) | ASA. Glands in the bottom wall, USB in the left wall, antenna on top |

Tools: a small flat screwdriver (to release the push-in plugs), a multimeter, a USB-C data cable and a computer with ESP-IDF v6.0.1 (see the main [README](../README.md#quickstart)).

## 2. Know the board

![Board overview with every connection labelled](install/overview.png)

- **Bottom edge:** the field connections, each with its pinout printed beside it — SOLAR (J12), SPARE (J7), TEMP PROBE (J6), the EARTH lug (H5), 4-20mA IN 1 (J4) and IN 2 (J5).
- **Middle:** the 18650 holder, with + and − marks outside both ends.
- **Top-right corner:** the ESP32-C6 module with its antenna socket, the RESET and BOOT buttons, the PROG header (J10) and the factory-reset pad.
- **Left edge:** USB-C, for charging, flashing and the serial console.

![The module corner: antenna socket, buttons, PROG header, jumpers](install/corner.png)

## 3. Mount the board in the case

![The WellD case with the lid off: the cable chamber below the board, the USB column on the left](../hardware/case/img/open.png)

The board goes in the 3D-printed WellD case. Print it and fit its glands, vent, inserts and antenna bulkhead as [`hardware/case/README.md`](../hardware/case/README.md) describes, then:

1. Drop the M4 nut into the pocket on top of the earth pillar (under H5) **before** the board goes in.
2. Screw the board onto its four standoffs: M3 × 6 with washers through H1–H4.
3. Mount the case on a wall, a post or the well casing (screws or stainless hose clamps through the four ears) with the **glands facing down**, so water runs off them instead of into them.

![Mounting drawing: holes, earth lug, connector and USB-C positions](install/mounting.png)

For an enclosure of your own: four M3 holes at H1 (4, 4), H2 (111, 4), H3 (4, 112) and H4 (111, 64) mm from the board's bottom-left corner, standoffs of at least 5 mm, about 21 mm of room above the board for the cell in its holder (and to take it out again), and no metal near the top-right corner, where the antenna pigtail leaves the module.

## 4. Fit the cell

![18650 holder: + end on the left, flat − end on the right](install/battery.png)

1. Put the **positive cap (+) at the left end** of the holder, the flat base (−) at the right end. The silkscreen marks both ends outside the holder.
2. The board powers up as soon as the cell is in; there is no power switch. A cell put in backwards is blocked by the reverse-polarity FET (D5): nothing powers up and nothing is damaged, but take it out again straight away — the protection circuit draws about 30 mA from a reversed cell.
3. If nothing happens with the cell the right way round, plug in USB-C for a few seconds: like most 18650 protection circuits, the DW01A can wake up in its "disconnected" state and a charger releases it.

The board charges the cell from USB-C (≈580 mA) and from the solar panel (500 mA, between about +4 and +44 °C). The two chargers never run together: solar has priority. Charging a lithium cell below freezing damages it for good, so after a cold spell solar charging waits until the board is back above about +7 °C.

## 5. Antenna and earth

**Antenna:** clip the W.FL (small) end of the pigtail onto the socket at the top-left corner of the module (press straight down until it clicks; never lever it with a screwdriver). Run the cable without sharp bends to the SMA bulkhead in the top wall of the case and screw the antenna on outside. Checking the link afterwards is part of section 10.

**Earth:** bolt the ring lug of the earth wire to the **EARTH lug (H5)** with an M4 screw, and run the wire as short and straight as possible to the steel well casing (a clamp on bare metal) or to a ground rod. All four gas-discharge tubes dump lightning surges from the field cables into this lug, so without it they can't do their job.

- R74, a 0 Ω resistor next to H5, joins the board's ground to EARTH. Leave it fitted. Remove it only if the board must float (for example, a transducer whose signal is tied to its own case and the casing is not the same earth).
- The solar input has TVS diodes but no gas tube: keep the panel lead short and mount the panel near the case.

## 6. Wire the field cables

![Field wiring: what goes into each plug](install/wiring.png)

Strip about 8 mm, push the wire straight into the plug (press the release slot with the screwdriver for stranded wire), and tug to check. Each plug only fits its own header one way round. Pin names are printed on the board above each header, and they're listed left to right:

| Plug | Pins (left to right) | Connect |
|------|----------------------|---------|
| **SOLAR (J12)** | + − | Panel + (red), panel − (black) |
| **SPARE (J7)** | 3V3 SIG GND | Optional extra sensor on GPIO3: supply (max 5 mA), signal, ground. With `CONFIG_WELLD_SPARE_INPUT_ENABLED` (firmware ≥ 1.5.0) it reads a dry contact such as a float switch or a pump relay: wire the contact between **SIG and GND** (or between 3V3 and SIG with `CONFIG_WELLD_SPARE_INPUT_ACTIVE_LOW=n`); it appears in Zigbee2MQTT as `spare_input`. Leave it unplugged if unused |
| **TEMP PROBE (J6)** | 3V3 DQ GND | DS18B20: red → 3V3, yellow or white (data) → DQ, black → GND. Colours vary between suppliers: check yours |
| **4-20mA IN 1 (J4)** | +V SIG GND | Transducer **+** (supply) → +V, transducer **−** (signal) → SIG, cable shield → GND |
| **4-20mA IN 2 (J5)** | +V SIG GND | A second transducer, wired the same way. Read only when the firmware is built with `CONFIG_WELLD_LOOP2_ENABLED` (firmware ≥ 1.4.0; set its range with `CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM`); it appears in Zigbee2MQTT as `water_level_2` after one re-interview |

- **The transducer's vent tube** (inside its cable) must end in free air, dry: inside the case behind a breather, or in the manufacturer's vent cap. A blocked or wet vent makes the reading drift with the weather.
- Hang the transducer and the probe at the bottom of the water column, clear of the pump intake. Note how far the transducer sits from the reference point you want (the well bottom, or the pump outlet): you'll need it for the offset in section 8.
- Each loop input is current-limited to about 30 mA, so a shorted or reversed cable reports a fault instead of damaging anything.

![Cable edge, 3D view](install/cables_3d.png)

## 7. Flash the firmware

Over **USB-C** (the module's native USB). In the case the cable stays plugged into J13 and leaves through the split gland in the left wall, so charging, flashing and the console all work with the lid closed:

```bash
idf.py set-target esp32c6
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # then edit it (section 8)
idf.py set-target esp32c6        # re-seeds sdkconfig from the edited defaults
idf.py build
idf.py -p COM5 flash monitor     # Windows: COMx; Linux: /dev/ttyACM0
```

The device sleeps most of the time, and while it sleeps its USB port disappears. If flashing can't connect, put it in download mode first (lid off): **hold BOOT, press and release RESET, then release BOOT**, and flash again. Press RESET afterwards to start the new firmware.

Over the **PROG header (J10, 1.27 mm pitch)**, with a 3.3 V USB-serial adapter: TX → adapter RX, RX → adapter TX, GND → GND, and BOOT / EN to the adapter's DTR / RTS if it supports auto-reset (otherwise use the buttons as above). **Leave the 3V3 pin unconnected while a cell is in** — the board makes its own 3.3 V. The UART jumpers SJ4 / SJ5 are closed from the factory.

## 8. Configure

Set these in `sdkconfig.defaults.local` before building (every option is in the main [README](../README.md#configuration)). From firmware 1.5.0 the first three are only starting values: you can change them later from Zigbee2MQTT as `transducer_range`, `level_offset` and `report_interval`, without reflashing ([Device settings](../README.md#5-device-settings)):

| Option | Set it to |
|--------|-----------|
| `CONFIG_WELLD_SENSOR_MAX_DEPTH_CM` | Your transducer's full-scale range in cm, i.e. the water depth at 20 mA (a 0–5 m sensor → `500`). Default 600 |
| `CONFIG_WELLD_SENSOR_OFFSET_CM` | Distance from the transducer to your zero point, ±600 cm: `+15` if it hangs 15 cm above the well bottom and you want depth from the bottom; `-50` if it hangs 50 cm below the outlet pipe you measure from |
| `CONFIG_WELLD_SLEEP_DURATION_SEC` | Reporting interval in seconds, default 300. Adaptive sleep shortens it while the level moves and lengthens it when the well is at rest |
| `CONFIG_WELLD_ZIGBEE_CHANNEL_MASK` | Your coordinator's channel only (e.g. `0x00008000` for channel 15) for faster joins; the default scans them all |
| `CONFIG_WELLD_VLOOP_SETTLE_MS` | Only if the transducer's datasheet gives a start-up time above 10 ms: set it to that time |

## 9. Pair with Zigbee2MQTT

1. Install the external converter **before** pairing: copy `zigbee2mqtt/welld.js` to the Zigbee2MQTT data folder, add it under `external_converters:` in `configuration.yaml`, and restart Zigbee2MQTT (details in the main [README](../README.md#zigbee2mqtt-integration)).
2. Turn on **permit join** and press RESET on the board (or insert the cell). The first join takes up to about 25 s, and the device then stays awake for another minute while Zigbee2MQTT interviews it. If the interview fails, do a factory reset (below) with permit join on, and it starts again.
3. The device appears in Zigbee2MQTT and reports `water_level`, `temperature`, `battery`, `battery_voltage`, `water_level_rate`, `solar_charging`, `device_lqi` and `zb_fails`, plus its settings (`transducer_range`, `level_offset`, `report_interval`). Turn permit join off again.

**The status LED** (green, D4) tells you what the device is doing without a laptop: one short flash every wakeup; **3 short flashes** a few seconds later = the report didn't get through (coordinator or router out of reach); **2 long flashes** = not on a network yet (open permit join; it retries every wakeup). Press RESET to make it wake now.

After that the device wakes every few minutes, reports and sleeps. It keeps its network membership through coordinator outages and through cell swaps; no re-pairing is needed.

**Factory reset** (only to move it to another coordinator): hold the **TP13** pad to **TP4 (GND)** with tweezers or a wire, press and release RESET, and keep holding for a second. The device erases its settings and network membership and joins again the next time permit join is open.

## 10. Check the installation

Close the case with everything in its final place (silica-gel pack in, the eight lid screws tightened in a cross pattern until the lid's pads touch the bosses), then watch a few reports in Zigbee2MQTT:

| Value | Healthy | If not |
|-------|---------|--------|
| `water_level` | A plausible depth in m | `null`: the loop reads below 3.5 mA (open: broken wire, cable not pushed fully into the plug, + and − swapped) or above 21 mA (short). Check J4 |
| `temperature` | Water temperature, °C | Missing: the probe isn't found. Check the J6 wiring, especially that DQ and 3V3 aren't swapped |
| `battery` / `battery_voltage` | 0–100 % / 3.0–4.2 V | `null`: the battery reading failed (see the test points below) |
| `device_lqi` | Above ≈100 | Low or the device often drops off: check the pigtail is clicked home, move the antenna away from metal, or use a higher-gain antenna |
| `zb_fails` | 0 | Above 0: sends are failing (coordinator out of range or offline). From 3 in a row the device waits 30 min between tries to save the battery |
| `solar_charging` | `true` in sunshine while the cell isn't full and the board is above about +7 °C | Always `false` in sunshine on a mild day: check the panel wiring and that the panel's open-circuit voltage is at least ≈6 V |

The level is right when it matches a tape measure: if it is off by a constant amount, adjust `level_offset` in Zigbee2MQTT; if the error grows with depth, check `transducer_range` against the transducer's range. A new value takes effect within two wakeups (the device picks it up the next time it reports, then uses it from the following reading); press RESET twice, a few seconds apart, to apply it at once.

## 11. Diagnostics on the bench

**Serial console:** plug in USB-C and run `idf.py -p COMx monitor`. Each wakeup prints the loop current, level, temperature, battery and the send result (examples in the main [README](../README.md#expected-serial-output)). For a longer look, build with `CONFIG_WELLD_DIAGNOSTIC_MODE_ENABLED=y`, which keeps the device awake after each reading.

**Test points:** 15 bare pads, each labelled on the board with its name. Measure against **TP4 (GND)**.

![Test point locations](install/testpoints.png)

| Pad | Signal | Expect |
|-----|--------|--------|
| TP1 | VBAT | Cell voltage, 3.0–4.2 V |
| TP11 | VBAT_RAW (cell + before the reverse-polarity FET) | Same as TP1 within a few tens of mV. Negative: cell in backwards |
| TP3 | +3V3 | 3.3 V |
| TP4 | GND | Reference |
| TP2 | VLOOP (16 V loop supply) | ≈15.9 V, but only for a few milliseconds per reading: a meter shows 0 V. Use a scope triggered on it |
| TP5 / TP6 | Loop 1 / loop 2 shunt (100 Ω) | 0.4–2.0 V during a reading (4–20 mA), 0 V otherwise |
| TP7 | 1-Wire data | 3.3 V when idle |
| TP8 / TP9 | I²C SDA / SCL | 3.3 V when idle |
| TP10 | VSOLAR_IN | Panel voltage, up to 10 V |
| TP12 | ADC data-ready | 3.3 V when idle |
| TP13 | FACTORY_RESET | Leave open (held to GND at reset = factory reset) |
| TP14 | Solar charging status | ≈0 V while solar charges, 3.3 V otherwise |
| TP15 | USB charging status | ≈0 V while USB charges, 3.3 V otherwise |

The whole board draws about 30–50 µA between readings.

**Solder jumpers** (factory settings are right for a normal install):

| Jumper | Factory | What it does |
|--------|---------|--------------|
| SJ1 VBOOST | Open | **Never bridge it on a board with the ESP32 module fitted.** It ties processor pin GPIO5 straight to the cell: up to 4.2 V on a 3.3 V pin, which the firmware also drives low. To keep the 16 V loop supply on for a measurement, use the steps below |
| SJ2 VLOOP | Bridged | Feeds loop input 2 (J5). Open it to isolate input 2; then leave J5's +V unconnected |
| SJ3 LED_DIS | Bridged | Status LED D4: a short flash every wakeup, failure patterns (section 9). Open to disconnect it |
| SJ4 / SJ5 UART_TX / RX | Bridged | Connect the module's UART to the PROG header J10 |

**Keeping the 16 V loop supply on for a measurement** (leave SJ1 open):

1. Hold the board in reset for the whole measurement: keep RESET pressed, or join EN to GND on the PROG header (J10). GPIO5 then lets go of the enable line.
2. Connect a **10 kΩ resistor** from TP3 (+3V3) to SJ1's **left** pad, the enable side, with the board turned so that the SJ1 label reads upright. The right pad is the cell. Don't let solder or the lead join the two.
3. TP2 now holds ≈15.9 V, so a meter can read it. Take the resistor off before you release reset: left on, it turns the supply back on whenever the board sleeps, which empties the cell.

If reset slips while the resistor is on, nothing is harmed: the pin sinks only about 0.3 mA through 10 kΩ. Don't leave out the resistor or feed the pad from the cell.

## 12. Maintenance

- **Firmware updates** come over Zigbee (OTA): see [OTA firmware updates](../README.md#ota-firmware-updates). The device fetches an offered image at its next wakeup; a broken image rolls itself back.
- **Cell swap:** a cell lasts for years with solar charging. Swap it like for like (Li-ion 18650); the device keeps its settings and network membership.
- **Yearly check:** cable glands tight, breather vent clear, transducer vent tube dry, silica-gel pack replaced (or dried in an oven), lid seal undamaged, earth clamp bright and tight, antenna connection tight.
