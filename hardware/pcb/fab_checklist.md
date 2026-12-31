# Path to fabrication — ordered checklist

Updated 2026-12-25. The schematic is machine-checked (`netlist_check.py`: 497 pins / 92 nets / 0 mismatches; `footprint_check.py`: 181 symbols, every pin has its pad; KiCad ERC 0 violations) and the board is laid out: 4 layers, 115 × 116 mm, fully routed, KiCad DRC 0 errors / 0 unconnected. Everything below is what still stands between this repo and boards on the bench. The background for each step is in [`README.md`](README.md).

## 0. Decisions before layout — settled 2026-12-01

- [x] Antenna: ESP32-C6-MINI-1U-H4 + W.FL / MHF3 → SMA bulkhead pigtail to an external antenna (2026-12-06; plug generation corrected 2026-12-25); no RF copper on the board, antenna keep-out kept so the MINI-1 still fits
- [x] BT1: MYOUNG BH-18650-B1BA002 (LCSC C2988620) on the project footprint from its drawing
- [x] Sourcing: every line name-brand where it matters and in stock at LCSC on 2026-12-25 (design change #30; list in `bom_footprints.md`, *Sourcing*). Check stock again on the day of the order
- [x] GDT1/GDT2 **fitted** (design change #25, 2026-12-06): 3-electrode TDK T83-A90X to a new EARTH net, with 10 Ω pulse-proof series resistors R70–R73 so the GDT and the TVS coordinate; H5 M4 earth lug, R74 0 Ω GND–EARTH bond
- [x] Solar hot-charge cutoff on U14's spare comparator (Q15, trip +44.2 °C) — design change #25
- [x] Every bulk MLCC X7R (−55…+125 °C)
- [x] Board: **4 layers** (signal / GND / power / signal), **ENIG**, **conformal coating**, 115 × 116 mm outline, cables on the bottom edge and the antenna end at the top (2026-12-06)
- [x] Original plan restored (design change #24, 2026-12-02): solar-priority charger interlock (Q12/Q13), USB charge ≈580 mA (R65 2 kΩ), solar charge 500 mA (R19 0.24 Ω), RT9080-33GJ5 LDO (2 µA Iq, 600 mA), MAX17048 fuel gauge (U10)

## 1. First KiCad 10 session

- [x] Open `welld.kicad_pro`, let KiCad re-save the sheets, run ERC; only the waivable categories listed in the README should remain (2026-12-06: 0 errors after PWR_FLAGs on DW_VCC and BATT_N, the DW01A's supply and cell-negative nets, which only the passive cell drives)
- [x] Re-run `netlist_check.py` and `footprint_check.py` after the re-save — both must still pass (2026-12-06)

Done in the 2026-11-28 / 12-01 passes (no action needed): official Espressif symbol for U6 on KiCad's MINI-1 footprint (antenna keep-out in its courtyard); J3 removed; USB-C B-row pins wired; AO3400A pin numbers; U1 SOT-89; footprints that did not exist in KiCad 10 replaced; SJ2–SJ5 bridged variants; LCSC fields corrected; DNF flags on C4, C6, C43, R22, GDT1, GDT2, J8, J9; test pads and solder jumpers out of the BOM.

## 2. Layout

- [x] Follow the procedure in `README.md` and the rules in `placement_constraints.md` (2026-12-06)
- [x] U6 antenna end at a board edge; copper keep-out over the antenna region on all four layers (U6's footprint keep-out spans every copper layer since its library refresh; `fab_prep.py`'s In1/In2 rule area duplicates it); BT1 24.7 mm, the boost and the solar buck > 60 mm from the antenna end
- [ ] Mounting holes agreed with the enclosure design (placed: H1/H2 bottom corners, H3 top-left, H4 right edge, all M3); TP13 (factory reset) reachable with the lid off
- [x] Q8/Q10 collector tabs on ≈1 cm² of copper (F.Cu heat-spreader zones: 1.17 / 0.97 cm²); TP4056 EP: 4 vias between the paste windows into the In1 GND plane; pours under L1/L4: the outer-layer rule is superseded by the solid In1 plane on 4 layers (`placement_constraints.md`, Group A)
- [x] DRC clean: 0 errors, 0 unconnected (2026-12-06). Only warnings: U6's outline over the top edge (intended, 2×). Every footprint matches its library (D1, D12, U7, Q8, Q10 and U6 refreshed in KiCad)
- [x] Field silkscreen: terminal and header pinouts, battery polarity, Li-ion-only warning, ID block (name, revision, gh0stee.com, date) with serial box, every reference label shown (`silk_field.py`)

## 3. Order

- [ ] PCBWay board options: **4 layers, 1.6 mm, FR-4 Tg 170 (high-Tg)**, **1 oz copper outer and inner** (matches the stackup in the board file and its Gerber job file: no impedance control, but the In1 GND and In2 VBAT planes spread the charger heat better), **ENIG** (≥ 2 µin gold), green mask (purple, red and blue have the same limit: 0.19 mm between pads for a solder mask bridge; other colours need 0.22 mm, and U9, U10 and J13 have 0.20 mm), white silkscreen, **vias tented** (covered with mask on both sides, so the coating seals them and no solder wicks into them), IPC Class 2, electrical test
- [ ] PCBWay assembly options: **conformal coating** (acrylic or silicone; mask-off list: J4–J7, J10, J12, J13, BT1 contacts, SW1/SW2, every TP pad, H1–H5 and the W.FL antenna socket on U6), and THT assembly for GDT1–GDT4, J4–J7, J10 and J12 (or hand-solder them); BT1 is SMD with two unplated locating pegs
- [ ] Three global fiducials (FID1–FID3) are on the board for the pick-and-place camera — confirm PCBWay sees them in the CPL
- [ ] Run `fab_prep.py` once on the board (scripting console; inner antenna keep-out, drill/place origin at the bottom-left corner, H5 out of the position file), save, then `python3 make_fab_outputs.py`: it writes `pcbway_production/` (Gerber zip, CPL, BOM, DRC report) and refuses on a DRC error or a BOM/CPL mismatch. Upload `welld-gerbers.zip`, `welld-pos.csv` and `pcbway_bom.csv`, and check every part's rotation in PCBWay's placement preview — the script cannot
- [ ] Export the BOM and placement (CPL) files with DNP parts excluded (`make_fab_outputs.py` checks this: 161 parts + 3 fiducials, matching the BOM, plus 10 loose items on SHIP1–SHIP5). **Any package made before change #36 (2026-12-30) is out of date, the Gerbers included: rebuild it**, check that R78 is on its own line as C1854860, R79 with R63 as C25778, R81 as C104946 and C20 as C77102, and check that the BOM has R_NT3 on its own line as C4142 and SHIP3 as C709347. Then check that **C4, C6, R22, J8, J9** are absent (GDT1–GDT4 are fitted since #25) and no TP or SJ appears. A fitted C4/C6 slows the AIN0/AIN1 inputs to τ ≈ 11 ms and reads the level 10–40 % low at the default 10 ms warm-up — invisible to the firmware's range checks
- [ ] LCSC numbers were verified against LCSC's catalogue on 2026-11-28; re-check stock at order time, especially the parts in the BOM's *Sourcing risks* table
- [ ] Q8/Q10: if any vendor other than Nexperia or onsemi is substituted, check its BCP53 datasheet for B=1, C=2, E=3 (never an SOT-89 BCX53)
- [ ] Loose items (BOM lines SHIP1–SHIP5: field plugs, antenna pigtail, antenna, three M12 glands): confirm in the quote that PCBWay buys them and ships them loose with the boards, and that they substitute neither the pigtail (IPEX 3 / W.FL plug, SMA-female bulkhead) nor the antenna (SMA-male), both standard polarity. The pigtail had 125 in stock on 2026-12-25. If they decline, order the same LCSC numbers from LCSC
- [ ] Off-board items still to buy: the 18650 cell and the case hardware that LCSC does not carry (BOM → *Not on the board*; `hardware/case/README.md`)

## 4. First-article bench checks (before sealing the enclosure)

| # | Check | Why |
|---|-------|-----|
| 1 | MT3608B pin continuity (SW ↔ L1 node, IN ↔ VBAT) before first power-on | pinout from the datasheet; never checked on a board |
| 2 | +3V3 regulates; scope the rail current during 802.15.4 TX + sensor reads (≈300 mA peak expected at full TX power) | U1 (RT9080) is rated 600 mA; the peak sets the dropout in #3 |
| 3 | With a 3.2 V cell (bench supply on the BT1 pads): +3V3 ≥ 3.0 V during a full-power TX burst, VLOOP ≥ 15.1 V with a 20 mA load, no brownout reset. If +3V3 dips below 3.0 V, raise `CONFIG_WELLD_BATT_EMPTY_MV` (e.g. 3300) or lower the 802.15.4 TX power | RT9080 dropout ≈0.16 V typ at 305 mA plus cell/FET sag — confirms the margin of `CONFIG_WELLD_BATT_EMPTY_MV` = 3200 |
| 4 | TP4056 charges at ≈580 mA (R65 2 kΩ) without thermal fold-back inside the enclosure | ≈0.8 W linear dissipation at mid-charge; the pour size is an estimate |
| 5 | Sleep current at 4.2 V, panel dark, room temperature: ≈27–32 µA of IC current (ESP32-C6 deep sleep ≈7 µA + RT9080 ≈2 µA + MAX17048 hibernate ≈4 µA + CN3791 BAT/CSP ≈9 µA + DW01A ≈3 µA + TP4056 BAT leak < 2 µA + ADS1115/DS18B20 ≈1.5 µA + Q6/D13 leakage) **plus the reverse leakage of D16 and D21** (STPS1L40A since #30, each holding off the cell voltage in the dark: ST gives 6 µA typical and 35 µA maximum at 40 V / 25 °C, and less at 4.2 V). Expect ≈30–40 µA; flag anything above ≈60 µA and find the part by lifting D16/D21. About 700 µA extra means that the ADS1115 still holds ALERT low (0 V instead of 3.3 V across R61): firmware older than 1.6.2, or the release before sleep failed. The Schottky share roughly doubles every 10 °C (about ten times more in a 60 °C enclosure), still small against the cell and the panel | battery budget; the first budget left the Schottkys out (#27) |
| 6 | Charger interlock: with USB plugged in and the panel charging (TP14 low), the TP4056 is off (TP15 high, no USB charge current); cover the panel → USB charging resumes. With the cell below the DW01A cut-off (+3V3 absent), USB charging starts even with the panel connected | design change #24: solar priority, and a flat cell can never lock out USB |
| 7 | NTC cut-offs: TP4056 stops outside RT1's computed +8…+44 °C window; the LM2903 clamps solar charging below ≈+4.2 °C (release ≈+7.1 °C) and above ≈+44 °C (release ≈+41.5 °C) with zero charge current while clamped — heat RT2 with a hot-air pencil set low, or swap it for a resistor: 4.3 kΩ (hot) and 30 kΩ (cold) must stop charging, 20 kΩ must let it run. **While it clamps, also read TP14 and `solar_charging`:** if TP14 stays low, the CN3791 still reports charging with no current flowing, and the status is wrong in the cold and the heat — note it in TROUBLESHOOTING.md | outdoor Li-ion; thresholds are computed (#25, #28); /CHRG during a clamp is not confirmed (`schematic_connections.md`, /CHRG_SOLAR) |
| 8 | MT3608B EN-low shutdown < 1 µA; VLOOP 15.1–16.7 V (15.88 V nominal) from VBAT 3.2–4.2 V, and steady on a scope at 4 and 20 mA with C20 and C22 fitted (#33) | sleep budget; boost ratio up to ≈5× at a low cell |
| 9 | CN3791 charge current ≈500 mA at R19 = 0.24 Ω; L4 stays out of saturation | sense formula and Isat margin from the datasheet |
| 10 | Loop reading vs a calibrator (4 / 12 / 20 mA) within the shunt's 0.1 %; SMAJ5.0A and GDT leakage invisible on the shunt; R74 0 Ω bridges GND to H5 (< 0.1 Ω) | D9/D10 choice; earth bond (#25) |
| 11 | ADS1115 AIN2 reads correctly up to a 4.2 V cell (÷2 divider, ±4.096 V range) | clipping at full charge was a past failure |
| 12 | Protection trip and recovery: cell isolated below ≈2.5 V, and note whether it recovers by itself or only on a charger; over-current trip. **Reversed cell** (through an ammeter, a few seconds): ≈30 mA and nothing powers up; fit it the right way round afterwards and the board starts normally. Amps instead of milliamps means D13 is not the bidirectional SMAJ5.0CA | DW01A/AO8810 path; D13 (#27) |
| 13 | USB console and flashing work with the USB-C plug in **both** orientations | B-row data pins wired 2026-11-28 |
| 14 | Zigbee link quality (EP6 `device_lqi`) at the intended install distance, enclosure **closed** and in place | checks the pigtail, bulkhead and antenna at the real install position |
| 15 | MAX17048 answers at 0x36 (boot log `battery=… V, … % (MAX17048)`); its VCELL within ±20 mV of a DMM across the cell; SOC plausible after an hour at rest. Lift U10's SDA (or test a board without U10): the log falls back to `battery=… V (divider)` and Z2M's `battery` to the voltage-derived % | fuel gauge (design change #24) and its fallback path |
| 16 | **Worn-cell start:** feed the BT1 pads from 3.4 V through 0.33 Ω and scope +3V3 and TP2 while the 16 V supply switches on. +3V3 must stay above 2.6 V, with no reset (≈2.8 V expected). TP2 should reach 15 V within 10 ms, and +3V3 should show no second, deeper dip when Q3 closes, 7–45 ms after GPIO5 goes HIGH (19–23 ms expected). **Also scope U8 pin 1 (SW) in the first 2 ms and note the maximum duty** (on-time ÷ period while TP2 is still low): one sensor holds up to 96 %. Above that, or on a two-sensor board, repeat at the firmware's low-battery level with every loop at 20 mA | design changes #32 and #34; the MT3608B has no maker's simulation model, and its datasheet gives only a minimum for the maximum duty (90 %) |
| 17 | **USB plug-in:** no cell, scope VUSB at C28, and plug in a live USB cable ten times (the longest one you have). The peak must stay below 7 V (below 6 V expected). While charging, R81 should drop about 0.27 V | design change #33; the TP4056 is rated for 8 V at most |

**Loop current limiters + 16 V loop (design change #21):**

- VLOOP at TP2 with the loop supply held on: 15.1–16.7 V. Hold it on by bridging SJ1 while the board is in reset (`docs/installation.md` section 11), and open SJ1 afterwards. With a 20 mA calibrator in the loop, VLOOP ≥ 15.1 V; then, with SJ1 open and the firmware running, the reading settled within ±20 µA at the 40 ms sample (a 12 V-minimum transducer at 20 mA needs VLOOP ≥ ≈14.9 V: 2.0 V shunt, 0.4 V R70/R71, ≈0.5 V limiter)
- J4 LOOP+ shorted to SIG through an ammeter: ≈26–36 mA (≈32 mA at room temperature, simulated with the MMBT5401 clamp and 20 Ω R52/R54; outside ≈29–35 mA at room temperature the CJ part's V_BE differs from the model, so recheck the hot end: it must stay above 21 mA for short detection, and above 25 mA for the firmware's early cut with a raised `CONFIG_WELLD_VLOOP_SETTLE_MS` — simulated ≈26 mA at 85 °C); the firmware logs `transducer short-circuit`; the device keeps running (no DW01A trip)
- J4 LOOP+ shorted to GND: same current, no DW01A trip; the firmware logs `transducer open loop` (the shunt sees nothing)
- 20 mA calibrator: LOOP+ at the J4 plug ≥ VLOOP − 0.75 V (≈0.66 V expected: limiter ≈0.46 V, R70 0.2 V); repeat on J5 with SJ2 bridged
- With SJ2 open: J5 LOOP+ ≈0 V while VLOOP is on (channel 2 isolated) — leave J5 LOOP+ unconnected in that state
- D9, D10, D11, D18, D20 are unidirectional parts drawn with the generic TVS symbol: polarity comes only from the D_SMA pad 1 = cathode (band) convention, so check every SMAJ orientation at assembly (a reversed D18/D20 is a limited LOOP+→GND short that reads as an open loop)

## 5. Enclosure

The case is `hardware/case/` (start at its README). Its fit check against the board's 3D export is clean (2026-12-07). With the first boards and prints:

- [ ] Measure the three vendor-dependent items in the case README (cell height in its holder, USB-C plug length, the split gland's lock nut) and change the model if any is larger
- [ ] The board drops onto the standoffs without pushing; the field plugs, the USB-C plug and the cell go in and out with the lid off
- [ ] Hose test with the board out and every gland plugged: no water inside
- [ ] Bench check #14 (radio) with the lid closed and the antenna on its bulkhead
