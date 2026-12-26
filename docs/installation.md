# Installing a WellD

This guide takes an assembled WellD board (rev A, 115 × 116 mm) from the box to a working well-level sensor in Zigbee2MQTT / Home Assistant. Every picture is rendered from the KiCad board by [`gen_install_images.py`](gen_install_images.py), so it shows the board exactly as built. For the dev-board build without the PCB, see [`wiring.md`](wiring.md).

The steps are written for a **dug well**: a concrete ring with a concrete lid. Where a drilled well with a steel casing differs, the guide says so.

**Do the bench work first.** Fit the cell (section 4), flash and configure the board (7 and 8), pair it (9), and try the transducer in a bucket of water before anything goes outside.

![WellD rev A, 3D view](install/hero.png)

## 1. What you need

The PCBWay order brings the assembled board plus the parts marked **(PCBWay)** below, shipped loose: they are lines SHIP1–SHIP5 of the BOM. Everything else is bought separately.

| Item | Qty | What to buy | Notes |
|------|-----|-------------|-------|
| Battery | 1 | 18650 **Li-ion** cell, name brand (e.g. Samsung 35E, LG MJ1), unprotected, ≈65 mm long | **Never LiFePO4**: both chargers charge to 4.2 V. The board has its own protection (DW01A + AO8810); a longer "protected" cell may not fit the holder |
| Field plugs, 3-pole **(PCBWay)** | 4 | Phoenix Contact 1952270, FMC 1,5/3-ST-3,5 (LCSC C6656826) | For J4, J5, J6, J7. Push-in spring terminals; keep the same brand as the headers |
| Field plug, 2-pole **(PCBWay)** | 1 | Phoenix Contact 1952267, FMC 1,5/2-ST-3,5 (LCSC C5489831) | For J12 (solar) |
| Antenna pigtail **(PCBWay)** | 1 | **W.FL (IPEX 3 / MHF3)** to **SMA** female bulkhead, 0.81 mm cable, 100–150 mm (kinghelm KH-IPEX3-SMA-RG081-150mm, LCSC C709347) | Not U.FL (IPEX 1): the common, larger plug doesn't fit this module, and forcing it can break the socket. Check SMA vs RP-SMA: the pigtail and the antenna must match |
| Antenna **(PCBWay)** | 1 | 2.4 GHz, SMA male, 2–5 dBi (ZIISOR TX2400-JKS-20, 5 dBi, LCSC C54321736) | Outside the case, vertical, clear of metal: the solar panel, its bracket, a steel casing |
| Level transducer | 1 | Submersible 4–20 mA, **2-wire**, supply range including 12 V (9–36 V types are ideal), **vented cable**, long enough to reach the case in one piece (section 3) | Pick the range to cover the deepest water column you expect; you enter it in the firmware (section 8). In a drinking-water well, look for one approved for drinking water. A second one is optional: Input 2 (J5) is read only when the firmware is built with `CONFIG_WELLD_LOOP2_ENABLED` (see the J5 wiring row below) |
| Temperature probe | optional | DS18B20 waterproof probe, 3-wire, 5 m cable | Shows the water temperature. The depth doesn't need it: at 8–10 °C it corrects 5 m of water by about 1 mm, and a ±0.5 % transducer is only good to ±30 mm. Without it, leave J6 empty |
| Solar panel | 1 | **6 V** nominal, 3–6 W, open-circuit voltage **≤ 10 V** | A "12 V" panel (Voc ≈ 21 V) would destroy the input protection |
| Earth wire | steel casing only | Green/yellow, ≥ 4 mm² (12 AWG), M4 ring lug, clamp for the casing | Bonds the surge protection to the casing (section 5). **A dug well gets none** |
| Mounting parts | 1 set | Post, backing board, screws, conduit and sealant: see [section 3](#mount-the-case-on-a-wooden-post) | |
| Case | 1 | The 3D-printed WellD case: print files and its full hardware list (cable glands, the USB split gland, breather vent, heat-set inserts, screws, seal cord) in [`hardware/case/`](../hardware/case/README.md) | ASA. Glands in the bottom wall, USB in the left wall, antenna on top |

Tools: a small flat screwdriver (to release the push-in plugs), a multimeter, a USB-C data cable and a computer with ESP-IDF v6.0.1 (see the main [README](../README.md#quickstart)).

## 2. Know the board

![Board overview with every connection labelled](install/overview.png)

- **Bottom edge:** the field connections, each with its pinout printed beside it — SOLAR (J12), SPARE (J7), TEMP PROBE (J6), the EARTH lug (H5), 4-20mA IN 1 (J4) and IN 2 (J5).
- **Middle:** the 18650 holder, with + and − marks outside both ends.
- **Top-right corner:** the ESP32-C6 module with its antenna socket, the RESET and BOOT buttons, the PROG header (J10) and the factory-reset pad.
- **Left edge:** USB-C, for charging, flashing and the serial console.

![The module corner: antenna socket, buttons, PROG header, jumpers](install/corner.png)

## 3. Mount the board and the case

![The WellD case with the lid off: the cable chamber below the board, the USB column on the left](../hardware/case/img/open.png)

The board goes in the 3D-printed WellD case. Print it and fit its glands, vent, inserts and antenna bulkhead as [`hardware/case/README.md`](../hardware/case/README.md) describes, then:

1. Drop the M4 nut into the pocket on top of the earth pillar (under H5) **before** the board goes in. It is only used with an earth wire, but it can't be added later.
2. Screw the board onto its four standoffs: M3 × 6 with washers through H1–H4.
3. Close every opening you don't use with a blanking plug. A dug well with one transducer uses four: SOLAR, LOOP 1, the breather vent and the antenna. SPARE, LOOP 2, EARTH, PROBE and USB get plugs.

![Mounting drawing: holes, earth lug, connector and USB-C positions](install/mounting.png)

For an enclosure of your own: four M3 holes at H1 (4, 4), H2 (111, 4), H3 (4, 112) and H4 (111, 64) mm from the board's bottom-left corner, standoffs of at least 5 mm, about 21 mm of room above the board for the cell in its holder (and to take it out again), and no metal near the top-right corner, where the antenna pigtail leaves the module.

### Mount the case on a wooden post

The case hangs on a post beside the well, with the solar panel above it and the glands facing down, so water runs off them instead of into them.

**The four screw holes are 197 mm apart across and 87 mm apart up and down.** That is wider than a 4×4 (89 mm) or a 6×6 (140 mm), so the case goes on a backing board and the board goes on the post. Don't hang it by the hose-clamp slots: the band pulls on thin plastic ears.

| Item | Qty | Notes |
|------|-----|-------|
| Wooden post, 4×4, about 2.4 m (8 ft) | 1 | Rot-resistant untreated wood such as cedar or larch is the careful choice beside a drinking-water well |
| Backing board, 250 × 300 × 19 mm, exterior PVC or plywood | 1 | Seal the edges of plywood |
| Exterior structural screws, 75 mm or longer | 4 | Backing board to post, in two rows of two |
| #10 × 1 in (25 mm) stainless pan-head screws with washers | 4 | Case to backing board |
| PVC conduit with elbows, about 25 mm inside | 1 run | From the lid to the post, and up the post |
| Sealant rated for contact with drinking water | 1 | Around the conduit where it goes through the lid |
| Cord grip or duct seal | 2 | Closes both ends of the conduit around the cable |
| Cable grip or clamp | 1 | Carries the transducer's weight at the lid, so that no gland does |

1. **Lay the cable out first.** Measure from the lid's hole to the post and up to the case, and add 300 mm for a drip loop and the wiring. What is left is how deep the transducer can hang (below).
2. **Pick the spot.** At least 0.6 m (2 ft) from the concrete ring, where winter sun reaches the case and the panel: the cell charges only while the board is above about +7 °C.
3. **Keep the hole shallow.** Before you dig, find out where the buried water line and pump cable leave the well, and how deep the well's clay seal (apron) is. Keep away from the first two, and stay at least 0.6 m (2 ft) above the third. A hole 0.6–0.9 m (2–3 ft) deep is enough. Refill it with the soil that came out or with clay, packed in layers and sloped away from the well. Gravel would lead surface water down beside the well. Frost can move a shallow post a little, so leave slack in the cable.
4. **Screw the backing board to the post,** with the bottom of the case at least 0.8 m above the ground, clear of snow.
5. **Screw the case to the board** through its four ears. Snug is enough: the ears are plastic.
6. **Put the panel on the same post,** facing south, about 60° from flat so that snow slides off. Keep the panel and its bracket at least 0.3 m from the antenna.

**How deep can the transducer hang?** Its vented cable should reach the case in one piece. For example, a 6 m cable with 1.7 m used between the lid and the case leaves the transducer 4.3 m below the lid. In a well 6 m deep whose lid stands 0.3 m above the ground, that is about 2 m above the bottom, so WellD can't see the last 2 m of water. If you need to see it, buy a transducer with a longer cable, or join the cable:

- Make the joint in a dry box just above the lid, never in the well.
- The box needs a breather vent, a silica-gel pack and the transducer's vent tube left open inside it.
- Run shielded two-wire outdoor cable (18–22 AWG) from there to the case, with the shield joined through.

**Other places:**
- **On the lid:** the same post in a metal post base, bolted near the lid's edge, away from the lifting loops and at least 100 mm in from the edge. No digging and less cable outside the well, but it has to come off before the lid is lifted.
- **Beside a drilled well:** the same post and backing board, with the cable through the conduit opening of the well cap.
- **On a wall:** screws through the four ears.
- **Not under the lid:** it is damp there, and concrete blocks the radio.

### Bring the cable through the lid

A hole in the lid is a way in for surface water and insects, so it gets sealed like one. Check your local rules: many ask for watertight openings and for disinfecting the well after the work.

1. **Set the lid aside to drill it,** so that no dust or slurry falls into the well. Keep people and animals away from the open well, and never climb in.
2. **Drill inside the ring's inner edge,** away from the lifting loops. 25 mm lets the bare cable end come up from below. To lower the transducer from above, the hole has to pass its body.
3. **Set the conduit in the hole with the sealant.** Let it stand 50–75 mm above the lid, then turn it toward the post with elbows. It should fall away from the well, so that water in it can't run back.
4. **Hang the transducer** from the cable grip, clear of the pump intake. Don't let it lie on the bottom.
5. **Close both ends of the conduit** around the cable.
6. **Leave a drip loop** below the case, then bring the cable up into its gland.
7. **Disinfect the well and have the water tested** before anyone drinks from it.

## 4. Fit the cell

![18650 holder: + end on the left, flat − end on the right](install/battery.png)

1. Put the **positive cap (+) at the left end** of the holder, the flat base (−) at the right end. The silkscreen marks both ends outside the holder.
2. The board powers up as soon as the cell is in; there is no power switch. A cell put in backwards is blocked by the reverse-polarity FET (D5): nothing powers up and nothing is damaged, but take it out again straight away — the protection circuit draws about 30 mA from a reversed cell.
3. If nothing happens with the cell the right way round, plug in USB-C for a few seconds: like most 18650 protection circuits, the DW01A can wake up in its "disconnected" state and a charger releases it.

The board charges the cell from USB-C (≈580 mA) and from the solar panel (500 mA, between about +4 and +44 °C). The two chargers never run together: solar has priority. Charging a lithium cell below freezing damages it for good, so after a cold spell solar charging waits until the board is back above about +7 °C.

## 5. Antenna and earth

**Antenna:** clip the W.FL (small) end of the pigtail onto the socket at the top-left corner of the module (press straight down until it clicks; never lever it with a screwdriver). Run the cable without sharp bends to the SMA bulkhead in the top wall of the case and screw the antenna on outside. Checking the link afterwards is part of section 10.

**Earth: a dug well gets no earth wire and no ground rod.** Leave the **EARTH lug (H5)** empty and plug its gland. The board runs on a cell and a 6 V panel in a plastic case, so nothing needs an earth for safety, and the parts are safe without one: the gas tubes still limit a surge between the two wires of a cable, and to the board's ground through R74. The cable shield and the transducer's body already tie the board to the well water. A rod some metres away would be a second earth, and in a nearby lightning strike the voltage between the two would drive current through the transducer cable and the board.

**A drilled well with a steel casing:** bolt the ring lug of the earth wire to H5 with an M4 screw, and run the wire as short and straight as possible to a clamp on bare metal of the casing. The gas tubes then send surges from the field cables into the casing. Use the casing and not a separate rod.

- R74, a 0 Ω resistor next to H5, joins the board's ground to EARTH. Leave it fitted, with or without an earth wire. Remove it only if the board must float (for example, a transducer whose signal is tied to its own case and the casing is not the same earth).
- The solar input has TVS diodes but no gas tube: keep the panel lead short and mount the panel near the case.

## 6. Wire the field cables

![Field wiring: what goes into each plug](install/wiring.png)

Strip about 8 mm, push the wire straight into the plug (press the release slot with the screwdriver for stranded wire), and tug to check. Each plug only fits its own header one way round. Pin names are printed on the board above each header, and they're listed left to right:

| Plug | Pins (left to right) | Connect |
|------|----------------------|---------|
| **SOLAR (J12)** | + − | Panel + (red), panel − (black) |
| **SPARE (J7)** | 3V3 SIG GND | Optional extra sensor on GPIO3: supply (max 5 mA), signal, ground. With `CONFIG_WELLD_SPARE_INPUT_ENABLED` (firmware ≥ 1.5.0) it reads a dry contact such as a float switch or a pump relay: wire the contact between **SIG and GND** (or between 3V3 and SIG with `CONFIG_WELLD_SPARE_INPUT_ACTIVE_LOW=n`); it appears in Zigbee2MQTT as `spare_input`. Leave it unplugged if unused |
| **TEMP PROBE (J6)** | 3V3 DQ GND | Optional. DS18B20: red → 3V3, yellow or white (data) → DQ, black → GND. Colours vary between suppliers: check yours |
| **4-20mA IN 1 (J4)** | +V SIG GND | Transducer **+** (supply, often red) → +V, transducer **−** (signal, often black) → SIG, cable shield → GND |
| **4-20mA IN 2 (J5)** | +V SIG GND | A second transducer, wired the same way. Read only when the firmware is built with `CONFIG_WELLD_LOOP2_ENABLED` (firmware ≥ 1.4.0; set its range with `CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM`); it appears in Zigbee2MQTT as `water_level_2` after one re-interview |

- **The transducer's vent tube** (inside its cable) must end in free air, dry: inside the case behind a breather, or in the manufacturer's vent cap. A blocked or wet vent makes the reading drift with the weather.
- Hang the transducer as deep as its cable allows, clear of the pump intake and off the bottom (section 3). Note how far the transducer sits from the reference point you want (the well bottom, or the pump outlet): you'll need it for the offset in section 8.
- Each loop input is current-limited to about 30 mA, so a shorted or reversed cable reports a fault instead of damaging anything.

![Cable edge, 3D view](install/cables_3d.png)

## 7. Flash the firmware

Do this on the bench, over **USB-C** (the module's native USB). Later updates go over Zigbee (section 12), so the case can stay closed and its USB opening plugged. If you'd rather keep a USB cable in the case, it stays plugged into J13 and leaves through the split gland in the left wall:

```bash
idf.py set-target esp32c6
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # then edit it (section 8)
idf.py set-target esp32c6        # re-seeds sdkconfig from the edited defaults
idf.py build
idf.py -p COM5 flash monitor     # Windows: COMx; Linux: /dev/ttyACM0
```

The build has Secure Boot off, so nothing has to be signed. Turning it on locks a chip to one key for good; read the steps in `sdkconfig.defaults.local.example` before the first flash if you want it.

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
| `CONFIG_WELLD_VLOOP_SETTLE_MS` | The transducer's start-up time in ms (10–1000). The template sets **500**, because many datasheets don't give one and too short a wait gives low readings or none. Lower it with the test below |

**Find the transducer's start-up time (on the bench).** Hang the transducer in a bucket or a length of pipe filled with water, at a depth you can measure. Build with 1000 and note the level. Then try 500, 100 and 10, and keep the lowest value that still gives the same level. A long wait costs battery: 500 ms is about 2.6 mAh a day at 5-minute reports.

## 9. Pair with Zigbee2MQTT

1. Install the external converter **before** pairing: copy `zigbee2mqtt/welld.js` **and the folder `zigbee2mqtt/lib`** into the `external_converters` folder of Zigbee2MQTT's data folder, set `enable_external_js: true` under `advanced:` in `configuration.yaml`, and restart Zigbee2MQTT (details in the main [README](../README.md#zigbee2mqtt-integration)).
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
| `temperature` | Water temperature, °C. Missing without a probe | Missing with a probe: it isn't found. Check the J6 wiring, especially that DQ and 3V3 aren't swapped |
| `battery` / `battery_voltage` | 0–100 % / 3.0–4.2 V | `null`: the battery reading failed (see the test points below) |
| `device_lqi` | Above ≈100 | Low or the device often drops off: check the pigtail is clicked home, move the antenna away from metal, or use a higher-gain antenna |
| `zb_fails` | 0 | Above 0: sends are failing (coordinator out of range or offline). From 3 in a row the device waits 30 min between tries to save the battery |
| `solar_charging` | `true` in sunshine while the cell isn't full and the board is above about +7 °C | Always `false` in sunshine on a mild day: check the panel wiring and that the panel's open-circuit voltage is at least ≈6 V |

The level is right when it matches a tape measure: if it is off by a constant amount, adjust `level_offset` in Zigbee2MQTT; if the error grows with depth, check `transducer_range` against the transducer's range. A new value takes effect within two wakeups (the device picks it up the next time it reports, then uses it from the following reading); press RESET twice, a few seconds apart, to apply it at once.

**In winter** the cell charges only when the sun warms the board above about +7 °C, so for some weeks WellD may live off the cell alone. Watch `battery`, and raise `report_interval` (for example to 1800 s) if it falls steadily.

**The alerts blueprint's fast-drop alert** needs a limit above your normal pumping. In a dug well with a 36-inch (0.9 m) ring, 15 litres a minute lowers the level by about 137 cm an hour. The default is 300 cm/h.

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
| TP2 | VLOOP (16 V loop supply) | ≈15.9 V, but only during a reading, for the warm-up time set in section 8. A meter shows 0 V or a brief jump: use a scope triggered on it, or hold the supply on as described below |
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
- **Cell swap:** solar charging should make a cell last for years. Swap it like for like (Li-ion 18650); the device keeps its settings and network membership.
- **Yearly check:** cable glands tight, breather vent clear, transducer vent tube dry, silica-gel pack replaced (or dried in an oven), lid seal undamaged, antenna connection tight, conduit and lid hole still sealed, post firm. With a steel casing: earth clamp bright and tight.
