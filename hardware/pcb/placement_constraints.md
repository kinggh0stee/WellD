# WellD PCB — Placement Constraints

These are **rules and groupings only** — no positions dictated. Place components wherever you want in KiCad, but respect these constraints. The current layout (4 layers, 115 × 116 mm) follows them. Board size is still not a constraint: grow the outline rather than crowd parts (the case is then refitted). `kicad_place_script.py`, which gave the first layout its rough starting spread, is retired.

---

## Board Edge Requirements

These components must land on a specific board edge:

| Component | Edge | Why |
|-----------|------|-----|
| J13 (USB-C) | Any short edge | Connector body extends off-board; case cutout is on this wall |
| U6 (ESP32-C6-MINI-1) — antenna end | Any edge | The antenna end sits flush with (ideally overhangs) Edge.Cuts. The fitted MINI-1U uses an external antenna through its W.FL / MHF3 socket; the position and the 15 mm keep-out in KiCad's footprint courtyard are kept so a MINI-1, with its antenna on the module, still fits |
| J4, J5, J6, J7, J12 (Phoenix Contact MC 1,5 pluggable headers, `WellD:DEGSON_15EDGRC-3.5-0xP` footprints) | One long edge | Field wiring exits through cable glands on this face of the enclosure; the plugs pull out horizontally, so leave finger room in front |
| BT1 (18650 carrier) | Body parallel to a long edge | ≈78×21 mm SMD holder (`WellD:BatteryHolder_MYOUNG_BH-18650-B1BA002_1x18650`, MYOUNG BH-18650-B1BA002, pads 79.38 mm apart) — dominates the board; see Group H. No case battery bay needed (cell lives on the PCB) |
| J10 (programming header) | Any edge or interior — but keep accessible | Pogo-pin fixture needs vertical clearance; keep clear of large caps |

> **Keep the antenna edge away from J13** (the USB-C shell) and from the BT1 cell — metal next to the antenna detunes it.

---

## Must-Be-Near Groups (hard rules from datasheets)

### Group A — MT3608B boost hot loop
`Q3 (and Q16 → R78 at start-up) → L1 → U8 SW → D15 → C22` and C20 — the SW→D15→C22 loop must be tight.
- L1 within **3mm** of U8 SW pin
- D15 (MBRA340T3G rectifier) within **3mm** of U8 SW pin; C20/C22 within **3mm** of D15 cathode
- U8 pin 6 is NC (MT3608B datasheet); its unfitted cap C43 was removed 2026-12-06
- C19 within **2mm** of U8 IN pin
- Q3/Q4/R29 (VLOOP disconnect) upstream of L1 — not timing-critical, keep within ~10mm
- R27 (VBOOST_EN pull-down) anywhere on the GPIO5 net
- **No copper pour under L1 on either layer** — switching node EMI. *Superseded on the 4-layer board (2026-12-06):* the solid In1 GND plane lies 0.2 mm under every part, so it is the inductor's real neighbour whatever the outer layers carry, and an unbroken reference plane under the power stage is the 4-layer practice. What still holds: keep the SW node copper small, and route nothing sensitive under L1/L4 (as built, nothing passes under L1; only the DC NTC_T line runs under L4, on B.Cu behind both inner planes).
- Keep the SW→L1→VOUT hot trace under **10mm**, min **0.5mm wide**
- Surround this island with a GND via-stitch perimeter

### Group B — RT9080 LDO (TSOT-23-5, design change #24)
`U1, C9/C10/C16 (VIN), C41/C11/C12 (VOUT)`
- Pinout **VIN=1, GND=2, EN=3, NC=4, VOUT=5** — EN (3) ties to VIN (1) right at the part; NC (4) stays unconnected
- C9/C10/C16 on the VIN side, within **2mm** (C16 = 10µF bulk)
- C41 (10µF 0805) + C11/C12 on VOUT (5), within **3mm** — LDO stability wants the output cap close
- Up to ≈305 mA flows during 802.15.4 TX: VBAT → U1 → U6 3V3 traces ≥ 0.5 mm (Power class) and short, so the rail's dropout margin at a low cell is not spent in copper. A small copper spread on the GND pin is enough (≈0.3 W for milliseconds; TSOT-23-5 θJA ≈230 °C/W)
- No switching node, no inductor, no pour restrictions — placement is only about lead length

### Group C — ADS1115 analog island
`U9, FB1, C23, C24, R9, R10, R61`
- FB1 in series with +3V3 feed to U9 VDD
- C23 (100nF) and C24 (1µF) on the **U9 side** of FB1, C23 nearest the U9 VDD pin: C23 within **1.5mm**, C24 within **2mm** (as laid out: 1.2 and 1.9 mm, pad edge to pad edge; the ADS1115 draws well under 1 mA, so this is close enough)
- Keep U9 **≥20mm from U8** (MT3608B switching noise)
- Keep U9 away from L1 and L4 (inductor EMI)
- R61 (4.7kΩ pull-up for ADS_DRDY) can be anywhere near U9 or near the GPIO22 trace

### Group D — CN3791 solar charger thermal (corrected 2026-07-19 — controller, external FET carries the heat)
`U7, C17, C18, R19, R20, R21`
- A modest GND pour under U7 suffices (the controller itself dissipates little); the real heat is in Q14 / D16 / D21 (Group L) — spread copper there
- Mirror the pour on B.Cu and stitch with the same vias
- U7 must be **≥15mm from U6** (ESP32 module)
- U7 and U8 must be **≥8mm apart**

### Group E0 — Field surge stage and earth (design change #25)
`J4 → GDT1 → R70 (LOOP+) / R71 (SIG) → TVS` (CH2: `J5 → GDT2 → R72 / R73`), `H5` earth lug, `R74` GND–EARTH bond
- GDT1/GDT2 directly behind their terminal block, pins 1/3 lined up with LOOP+/SIG; the series resistors right after the GDT and **before** any TVS, so the surge path is terminal → GDT → R → TVS in that physical order
- H5 (M4 lug) at the cable edge between/next to J4–J5; EARTH from all four GDT centre pins to H5 as one short, wide bus: **3 mm track on B.Cu** (1.5 mm until 2026-12-25, #29). It runs on the bottom because the field tracks from the terminals to the tubes cross it on the top. This is the path that carries the kA, so it must reach H5 directly rather than through the GND plane, and stay clear of every signal. Rough fusing estimate for a 20 µs surge in 1 oz copper (Onderdonk): ≈7 kA at 3 mm, ≈3.4 kA at 1.5 mm; the tubes are rated 10 kA
- R74 next to H5; board GND reaches EARTH only through it (one bond point). EARTH copper keeps **≥ 0.5 mm** to every other net, checked by the "Cable-side surge clearance" rule in `welld.kicad_dru` (0.5 mm of coated spacing stands off well over 1 kV). The bus's closest neighbours are the GDT side pads, ≈0.65 mm away: 3 mm is the widest it can go without moving parts (3.5 mm fails DRC)
- Nothing but the GDT, R70–R73, the field nets and EARTH between the terminals and the TVS row (no signal or plane-tie vias in that strip)

### Group E — 4-20mA shunt and protection chain (CH1)
`J4 → GDT1 → R71 → D9 → R2 → C34 → R3 → D1 → C3 (C4 DNP) → U9 AIN0`
- D9 within **3mm** of R71 (the inner side of the surge resistor)
- C34 within **1mm** of R2 pads (across the shunt)
- TP5 (test point) at the R2/R3 shunt-top node
- Same grouping for CH2: `J5 → D10 → R4 → C35 → R5 → D1 CH2 → C5 (C6 DNP) → U9 AIN1`

### Group E2 — Loop current limiters (design change #21, one per channel)
`VLOOP → R52 → Q8 → J4 LOOP+` (CH2: `VLOOP_CH2 → R54 → Q10 → J5 LOOP+`), clamp Q9/Q11 and base resistor R53/R55 beside them.
- **D18/D20 (SMAJ18A) within 3 mm of R70/R72** (the inner side of the LOOP+ surge resistor), short fat return to GND
- **D17/D19 (MBRA340T3G steering) with short, ≥ 0.5 mm traces** — surge current flows LOOP+ → D17 → VLOOP → D11 (CH1) and LOOP+ → D19 → VLOOP_CH2 → **SJ2** → VLOOP → D11 (CH2, ≈45 A at 2 kV): place SJ2 next to D19 and D11, keep the whole path short and ≥ 0.5 mm, and D11 close to where they meet VLOOP
- Q9/Q11 next to R52/R54 (it senses their drop; no other current in that trace)
- **Q8/Q10 (BCP53, SOT-223) collector tab on ≥ 1 cm² of LOOP_PWR copper** — up to ≈0.55 W into a dead short while VLOOP is on (see the thermal table)

### Group F — ESP32-C6 module decoupling
`U6, C13, C15, R15, C36`
- C13 (100 nF) and C15 (10 µF), Espressif's reference pair, as close to the module 3V3 pad (pin 3) as the antenna keep-out allows, C13 nearest (C30–C33 removed 2026-12-06)
- C15 (10µF bulk) within **5mm** of module
- R15/C36 (EN reset RC) within **5mm** of the module EN pad, C36 ground via short
- Antenna rules are in *RF Layout Rules* below — the module sits at a board edge

### Group G — TP4056 USB linear-charger cluster (rewritten 2026-07-19 for the 1S conversion — no switching loop anymore)
`J13, U11, F2, R81, U12, C27, C28, C29, R65, R64, R38, R50, R51, RT1`

**No hot loop** — the TP4056 is linear. The dominant constraint is **thermal**, not di/dt:
- **EPAD thermal**: solder the exposed pad (land 2.41 × 3.3 mm) to a GND pour; **10×10mm solid GND copper on F.Cu** around U12, ≥6 thermal vias (0.3 mm drill in or right beside the EP) through to a matching B.Cu pour — **580 mA charge from 5 V dissipates ≈0.8 W at mid-charge** (R65 2 kΩ since design change #24; the TP4056 thermally regulates at ≈120 °C die, so an undersized pour silently slows charging rather than failing). *As built (2026-12-06):* four 0.3 mm vias inside the EP, set between its four paste windows so they cannot wick the paste, straight into the solid In1 GND plane 0.2 mm below and on to the B.Cu pour (≈92 mm² of B.Cu GND in the 10 × 10 mm window; the F.Cu pour is broken up by U12's own signal traces). Six would put vias under the paste windows; first-article check #4 confirms the margin.
- U12 must be **≥10mm from U6** (ESP32) and away from RT1's pack-coupling path — a hot charger next to the pack NTC would false-trip the charge-temperature window
- C28 (10µF) within **2mm** of U12 VCC (4); C27 (4.7µF) just behind it on VUSB
- C29 (10µF) within **3mm** of BAT (5) — output (VBAT) side
- R65 within **3mm** of PROG (2), GND end to quiet ground (it is the current-set sense — keep it off the EPAD pour's high-ripple return)
- R64 + RT1: divider junction at TEMP (1); route the NTC pair away from the hot U12 area; thermistor body thermally coupled to the **pack**, so expect a wired stub or pack-adjacent placement
- R50/R51 within **3mm** of J13 CC1/CC2 pins; U11, F2 and R81 between J13 VBUS and U12 VCC — total VUSB trace under **15mm**
- **USB data**: both pad rows are wired (A6+B6 = D+, A7+B7 = D−) — join each pair at the connector, then run D+/D− side by side through U11 to U6 pins 17/18 (full-speed USB: keep the pair short and together; no impedance control needed at this length)

### Group L — CN3791 external buck stage (re-corrected 2026-07-19 — the CN3791 is a controller; FET stage restored)
`U7, Q14, D16, D21, L4, R19 (R_CS), R62, C17, C21, C40, C42, R60`

**Hot loop (buck, external P-FET):** `C17/C21 (VIN caps) → Q14 S→D → SOLAR_SW → D16 → SOLAR_FW ← D21 (catch, GND→FW)`; L4 carries SOLAR_FW to CN_CS.
- C17 (10µF 50V) + C21 (100nF) within **3mm** of Q14 source / U7 VCC (9); the C17-ground → D21-anode-ground path must be short — this is the fast di/dt loop
- Q14, D16, D21 within **5mm** of each other; SOLAR_SW / SOLAR_FW copper small
- D21 anode ground and C17 ground tied at one point into the pour (loop closure)
- L4 after the FW node (pours under it: see the L1 note — superseded on 4 layers)
- **Kelvin current sense:** R19 (R_CS 0.24 Ω 1206 — 500 mA charge) in the L4→VBAT path; route **CSP (8) and BAT (7) as a paired sense track directly to the two R19 pads** — no shared copper with the power path, ≥0.2mm gap from the switching nodes. Done on the board since #36: both lines run side by side on B.Cu, and BAT's two vias are kept off the VBAT plane by a rule in `welld.kicad_dru` that finds them by position, so update the rule if either via moves
- C40 (100nF) within **2mm** of VG (1), returned to **VCC** (✅ datasheet-verified)
- Gate drive DRV (10) → Q14 gate: short, ≤10mm; R62 (300k) gate–source at the FET
- C42 (220nF) + R60 (120Ω) within **5mm** of COM (5), ground end to quiet analog ground
- RT2 (revived for the LM2903 cutoff): thermistor body thermally coupled to the **cell/carrier**, wired stub or cell-adjacent placement — same rule as RT1; keep the NTC pair away from switching nodes
- The heat now lives in Q14/D16/D21, not U7 — the Group D pour under U7 shrinks in importance; give Q14 a modest copper spread instead

### Group N — Solar charge-temperature window (cold 2026-07-19, hot #25 2026-12-06)
`U14 (LM2903), RT2, R_NT1, R_NT2, R_NT3, R59, R63, C39, Q7, R66, R67, R68, R69, Q15`
- Small-signal analog: place near U7's MPPT corner (Q7 and Q15 drains land on the MPPT_REF node — keep both traces short)
- C39 within **2mm** of U14 VCC (8)
- Divider nodes NTC_T / NTC_REF / NTC_HOT away from SOLAR_SW/SOLAR_FW switching copper (≥2 mm)
- RT2 body couples to the cell, not to this cluster — expect a routed pair out to the carrier area

### Group H — Battery carrier + input protection (rewritten 2026-07-19)
`BT1, U13, Q6, R_DW1, C38, R58, D13, D5, R31`
- **BT1 placement (resolved 2026-07-19 — board size is unconstrained per user)**: put the carrier on the **top side, its own band along one long edge**, and grow the outline to fit — working target ≈**100 × 60 mm** (final dims set at layout; the case consumes them afterwards). Single-sided assembly, no back-side reflow. Keep the carrier band away from the antenna edge and off the MT3608B/CN3791 switching islands.
- Protection cluster (U13/Q6/R_DW1/C38/R58) tight at BT1's **negative** terminal: the BATT_N → Q6 S1 → drains → S2 → GND path carries every load and charge ampere — short, wide copper (≥1 mm), no via detours if possible
- R58's GND end on the **system** side (P−), R_DW1/C38 referenced to BATT_N — do not mix the two grounds around U13; the DW01A senses the FET-pair drop between them
- D13 (SMAJ5.0CA) within **5mm** of BT1 cell+ tab
- D5 and R31 between D13 and VBAT rail — R31 within **2mm** of D5 gate
- RT1 (USB-path TEMP window) and RT2 (solar-path LM2903 cutoff) both thermally coupled to the carrier/cell body

### Group K2 — MAX17048 fuel gauge (design change #24)
`U10, C37`
- The gauge measures VCELL between its **VDD and GND pins**, so load current must not flow in that path: route VDD (with CELL) as its own trace from the VBAT node at D5's source, and GND straight to the cell-side ground at the protection cluster — not through the boost or LDO return copper. A few mV of IR drop is a few tenths of a percent of SOC
- C37 (100 nF) within **3mm** of VDD (3) / GND (4) (as laid out: 2.5 and 2.2 mm, pad edge to pad edge; the gauge draws only microamps, so the separate VDD and GND traces above matter more)
- EP (pad 9) to GND with 1–2 vias; CTG (1) and QSTRT (6) to GND at the pins
- SDA/SCL tee off the I²C bus (R9/R10 pull-ups already on it); keep U10 away from L1 and L4 like the ADS1115
- Away from heat sources (U12, Q14): the gauge's model assumes it sits near cell temperature

### Group K3 — Charger interlock (design change #24)
`Q12, Q13, R56, R57`
- Near U12: Q13 drain and R57 on the CE (8) trace; Q12 gate on the /CHRG_SOLAR trace (any point — it is a slow logic level). Nothing critical: no switching, microamp currents

### Group K — Battery divider (gated)
`Q5, R16, Q2, R26, R7, R8, C8`
- Whole group near U9's analog island; the ADC_CH2 trace (R7/R8 mid → U9 AIN2) short and away from L1/L4
- C8 (1nF) directly across R8

### Group I — DS18B20 interface (optional probe, cable up to 5 m down the well, #25)
`J6 → GDT3 → R75 (DQ) / R28 (VCC) → D12, R6, R32`
- GDT3 directly behind J6, pins 1/3 lined up with J6 VCC (pin 1) / DATA (pin 2); centre pin on the 3 mm EARTH bus with GDT1/GDT2 (Group E0)
- R75 right after GDT3 in the DQ line, **before** D12; R28 right after GDT3 in the VCC line (its +3V3 end goes to the rail, not to the field strip)
- D12 within **3 mm** of R75 pin 2 (the board side), short GND
- R6 (pull-up) anywhere on 1WIRE_TERM; R32 near the GPIO end
- Same keep-clear rule as Group E0: only GDT3, R75, R28 and the field nets between J6 and D12

### Group I2 — J7 spare terminal (#25)
`J7 → GDT4 → R77 (signal) / R76 (supply) → D12 I/O2 → GPIO3`
- GDT4 directly behind J7, pins 1/3 lined up with J7 supply (pin 1) / signal (pin 2); centre pin on the EARTH bus with GDT1–GDT3
- R77 right after GDT4 in the signal line, R76 in the supply line (its +3V3 end goes to the rail, not to the field strip)
- D12 I/O2 on the board side of R77, before the trace continues to the ESP32 (R77's 220 Ω limits the clamp current, so a short stub to D12 is enough)
- Same keep-clear rule: only GDT4, R76, R77 and the field nets between J7 and the resistors

### Group J — Solar input protection
`J12, D14, D6, D8, C17, C21`
- D14 (SMAJ10CA) is the first part after J12 SOLAR+, **on** the 1 mm track to D6 rather than on a stub, so a surge passes its pad before anything else (as laid out: 6.3 mm from the J12 pad)
- D6 between D14 and U7 VIN (Schottky backfeed block)
- D8 (SMAJ10CA, second-stage TVS) within **6mm** of D6's cathode, ahead of the run to C17 / U7 VCC (as laid out: 5.2 mm between pad centres, C17 ≈22 mm further on). It clamps at 17 V, well below C17's 50 V and the CN3791's 30 V limit, so the distance to C17 is not critical
- C21 sits with C17 at Q14's source (Group L), not at D8

---

## Must-Be-Apart Rules

| Components | Minimum gap | Reason |
|-----------|-------------|--------|
| U7 (CN3791) and U6 (ESP32) | 15mm | Switching-stage noise (Q14/D16) and RF isolation |
| U8 (MT3608B) and U9 (ADS1115) | 20mm | 1.2MHz switching noise corrupts ADC readings |
| U8 (MT3608B) and U7 (CN3791) | 8mm | Thermal — both dissipate power simultaneously |
| L1/L4 (inductors) and U9 (ADS1115) | 15mm | Inductor EMI fields |
| U6 antenna and the BT1 cell, the U8/L1 boost, Q14/L4 | 15mm | Metal and switching nodes detune / desense the on-module antenna |

---

## RF Layout Rules (U6)

U6 is the **ESP32-C6-MINI-1U** (decision 2026-12-06): its W.FL / MHF3 socket feeds an external antenna through a bulkhead pigtail. The board carries no RF trace or connector, and the layout keeps the MINI-1's antenna rules so the internal-antenna module still fits.

- Put the module at a board edge with the antenna end facing out — flush with Edge.Cuts or overhanging it (Espressif's preferred placement).
- KiCad's `RF_Module:ESP32-C6-MINI-1` courtyard marks the 15 mm keep-out around the antenna; keep every other part out of it, and add a **rule area (no tracks, vias or pours, all layers)** over the antenna and that region — copper anywhere under or beside the antenna detunes it.
- Solid GND under the module body (not under the antenna), stitched with vias around the module's GND pads.
- The enclosure must be RF-transparent (plastic) over the antenna; keep the 18650 cell, the boost and the solar buck ≥ 15 mm away.
- Leave hand access to the module's top surface so the W.FL / MHF3 plug can be fitted, and room in the case for the pigtail to reach the bulkhead without a tight bend. The keep-out stays empty.

---

## Thermal Copper Pours Required

| Component | Pour size | Layer | Via stitching |
|-----------|-----------|-------|---------------|
| Q14 / D16 / D21 (solar buck) | copper spread at each part | F.Cu, GND/net pours as routing allows | the CN3791 controller itself needs no special pour |
| Q8, Q10 BCP53 (loop limiters, #21 — ≈0.55 W only during a dead short while VLOOP is on, 10–15 ms per wakeup by default) | ≥ 1 cm² on the collector tab (LOOP_PWR_CH1/2 net) — built: F.Cu heat-spreader zones, ≈1.2 cm² (Q8) / ≈1.0 cm² (Q10) | F.Cu (B.Cu mirror optional) | 2–4 vias if mirrored |
| U12 TP4056 | 10×10mm | F.Cu + B.Cu, GND net (EPAD soldered) | ≥6 vias, 0.3 mm drill in/around the EP (≈0.8 W at the 580 mA linear charge — thermal regulation folds back if undersized); built: 4 between the paste windows into the In1 plane (see Group G) |

---

## Test Point Placement Notes

- TP1/TP3/TP4: near U1 (TP1=VBAT at U1 VIN side, TP3=+3V3 at output, TP4=GND)
- TP2: near C20/C22 on VLOOP rail
- TP5/TP6: within 3mm of R2/R4 (on the R3/R5 side of the shunt)
- TP7: near J6 DATA, on the GPIO7 side of D12
- TP8/TP9: near J8 I²C header
- TP10: near J12 solar input terminal
- TP11: near the BT1 cell+ pad (VBAT_RAW, before D5)
- TP12: near U6 GPIO22 area
- TP13 (FACTORY_RESET): board edge or otherwise reachable with the lid off — field-recovery pad, pair visually with TP4 (GND)
- TP14: near U7 /CHRG pin
- TP15: near U12 /CHRG pin
