# WellD PCB — Bill of Materials

**Board:** 4 layers (signal / GND / power / signal), 115 × 116 mm, 1.6 mm FR-4 Tg 170, 1 oz copper on all four layers, ENIG, conformal-coated (`fab_checklist.md` section 3).
**Assembly:** PCBWay PCBA, parts ordered by the LCSC numbers below; every fitted and loose part was in stock at LCSC on 2026-12-25 (live check). Single-sided (top) SMT plus THT connectors.
**Source of truth:** the Value / Footprint / LCSC fields in the schematic. This document mirrors them one row per reference (181 references, test points grouped) and adds the MPN and the reason for each choice. Every LCSC number was looked up in LCSC's catalogue on **2026-11-28** and stock re-checked on **2026-12-01** (several older numbers pointed at unrelated parts — pin headers, a 10 kV diode — and were replaced); the parts added by design change #24 on **2026-12-02** (U1 RT9080-33GJ5 C841192, U10 MAX17048G+T10 C2682616, R19 RTT06R240FTP C104937) were looked up that day, all in stock. "Generic" means any LCSC part of that value, tolerance and size.

**Fit legend:** **DNF** = footprint placed, part not fitted (schematic DNP flag). *Footprint only* = bare pads with no part (test points, solder jumpers) — excluded from the BOM and placement files.

## Not on the board

**Shipped loose with the PCBWay order** (2026-12-11): the BOM's `Loose` lines, designators SHIP1–SHIP5, marked "DO NOT ASSEMBLE - ship loose with the boards". Quantities are per board. Ask PCBWay to confirm at the quote stage that they buy and ship them; if they decline, the same LCSC numbers can be ordered from LCSC directly.

| BOM line | Item | Qty | Part (LCSC) | Notes |
|----------|------|-----|-------------|-------|
| SHIP1 | Field plugs, 3-pos | 4 | Phoenix Contact 1952270, FMC 1,5/3-ST-3,5 (C6656826), push-in spring | Mate with the J4–J7 Phoenix headers. Keep plug and header the same brand |
| SHIP2 | Field plug, 2-pos | 1 | Phoenix Contact 1952267, FMC 1,5/2-ST-3,5 (C5489831), push-in spring | Mates with J12 |
| SHIP3 | Antenna pigtail | 1 | kinghelm KH-IPEX3-SMA-RG081-150mm (C709347), IPEX Gen 3 (W.FL / MHF3) → SMA-female bulkhead, 0.81 mm cable, 150 ± 5 mm | Plugs into U6's socket, which is the **third-generation** size (Espressif datasheet section 10.2: Hirose W.FL, I-PEX MHF III, Amphenol AMMC); a U.FL / IPEX 1 plug doesn't fit it. The SMA end goes through the case's top wall. The maker's drawing gives a female shell with a female contact (standard polarity, not RP-SMA) and an 11 mm thread with washers and nut. It shows a D-flat without a dimension and the listing gives no temperature rating: check the flat against the case's 5.9 mm hole on arrival. 125 in stock (LCSC, 2026-12-25). Replaced BAT WIRELESS BWIPX1-SMA-1.13L150 (C784404, IPEX Gen 1) on 2026-12-25 |
| SHIP4 | Antenna | 1 | ZIISOR TX2400-JKS-20 (C54321736), 2.4 GHz, 5 dBi, 195 mm | **SMA-male, standard polarity**: the datasheet gives SMA-J, internal thread with an inner pin, which mates with SHIP3. Accept no RP-SMA substitute. Rated −30 °C; below that it still works, the rubber jacket only stiffens |
| SHIP5 | Cable glands M12×1.5 | 3 | HIWA M12*1.5 (C128868), nylon, IP68 | The case's SPARE, PROBE and EARTH holes. The M16 glands are not in LCSC's catalogue |

**Bought separately:**

| Item | Qty | Part | Notes |
|------|-----|------|-------|
| 18650 cell | 1 | generic quality 18650, ≈3–3.4 Ah | Charge current ≤ 0.58 A from USB or 0.5 A from solar (≈0.2C) — the interlock stops the two chargers adding up. Lithium cells cannot ship with the boards |
| Enclosure | 1 | 3D-printed WellD case and the rest of its hardware | Print files, the M16 glands, the USB split gland, breather vent, inserts, screws and seal cord: `hardware/case/README.md` |

## Project library parts (`WellD.pretty`, `welld.kicad_sym`)

| Item | Source |
|------|--------|
| `welld:ESP32-C6-MINI-1` symbol | Copied from Espressif's kicad-libraries (`ESP32-C6-MINI-1/U`, CC-BY-SA 4.0 with the KiCad design exception); footprint is KiCad's own `RF_Module:ESP32-C6-MINI-1` |
| `WellD:DEGSON_15EDGRC-3.5-03P_1x03_P3.50mm_Horizontal`, `…-02P_1x02_…` | Drawn 2026-12-05 from the DEGSON 15EDGRC-3.5-XXP-1Y-00A(H) customer drawing: 3.5 mm pitch, Ø1.40 mm drill (DEGSON's recommended hole for the □0.80 mm pin — the Phoenix footprint's 1.2 mm left ≈0.07 mm around the pin diagonal), 2.4 × 3.6 mm pads (0.5 mm annular ring across the pitch, 1.1 mm pad gap), body outline 3.5·N+0.8 × 9.2 mm with the pin row 1.20 mm from the rear face, courtyard +0.5 mm. The 3D model is KiCad's Phoenix MC 1,5 G (outline within 0.11 mm). **Since #30 it carries the Phoenix Contact MC 1,5/…-G-3,5 header** (1844223 / 1844210), the part DEGSON's copies: same 3.5 mm pitch and 0.8 × 0.8 mm pins. Phoenix's datasheet gives a 1.2 mm hole; the 1.40 mm one is kept because it is easier to wave-solder |
| `WellD:MSOP-10_3x3mm_P0.5mm_PadW0.30mm` | U9 (#35, 2026-12-30): KiCad 10's `Package_SO:MSOP-10_3x3mm_P0.5mm` with the pads narrowed from 0.35 to 0.30 mm, the pad width in TI's DGS0010A land pattern. The gap between pads goes from 0.15 to 0.20 mm, so PCBWay can print solder mask there (it needs 0.19 mm). Pad positions and length are unchanged |
| `WellD:GDT_Littelfuse_GTCS23` | Drawn 2026-11-28 from the Littelfuse GTCS23 datasheet land pattern (pads 2.0 × 3.0 mm, 2.0 mm gap) |
| Other `welld:` symbols (chargers, regulator, fuel gauge, protection, ADC, transistors) | Drawn for this project; pinouts and sources in `schematic_connections.md` → *Symbol pin-number verification* |

Every other footprint is from the KiCad 10 standard library; `footprint_check.py` confirms each exists and matches its symbol's pins.

## Battery and protection

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| BT1 | 18650 holder | `WellD:BatteryHolder_MYOUNG_BH-18650-B1BA002_1x18650` | MYOUNG BH-18650-B1BA002 | C2988620 | Single generic 18650 (≈3–3.4 Ah). SMT, gold-plated phosphor-bronze contacts, −25…+85 °C. Project footprint from MYOUNG drawing WD-CP-0088 (pads 7.77 × 7.35 mm, Ø2.40 mm locating hole beside +); pad pitch kept at the Keystone 1042's 79.38 mm (drawing 79.26 ± 0.30). Replaced the Keystone 1042 on 2026-12-06: in stock at LCSC (2,170) at $1.47, so no global sourcing. Pad 1 = + |
| U13 | DW01A | `Package_TO_SOT_SMD:SOT-23-6` | DW01A (PUOLOP) | C351410 | 1S protection supervisor: over-discharge 2.50 V (release 2.90), over-charge 4.30 V (release 4.10), over-current 150 mV (PUOLOP datasheet). R_DW1 + C38 + R58 = datasheet typical application |
| Q6 | AO8810 | `Package_SO:TSSOP-8_4.4x3mm_P0.65mm` | AO8810 (AOS) | C21426 | Dual N-FET in the cell− path; every load and charge ampere goes through it. 20 V, 7 A, ≤ 21.5 mΩ per FET at 3.1 V, ESD-protected gates (±8 V; the DW01A drives them with the cell voltage). Same common-drain TSSOP-8 pinout as the FS8205A symbol (D=1&8, S1=2&3, G1=4, G2=5, S2=6&7 — AOS datasheet rev 8). Was an HXY 8205A clone (C5148694) until #30 |
| R_DW1 | 100R | `Resistor_SMD:R_0402_1005Metric` | — | generic | DW01A VCC filter |
| C38 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | DW01A VCC filter (to BATT_N) |
| R58 | 1k | `Resistor_SMD:R_0402_1005Metric` | — | generic | DW01A CS series resistor to system GND |
| D5 | AO3401A | `Package_TO_SOT_SMD:SOT-23` | AO3401A (AOS) | C15127 | Reverse-polarity P-FET on cell+ (gate held low by R31) — blocks a reversed cell. Logic-level part (#27): V_GS(th) −0.5…−1.3 V, R_DS(on) ≤ 85 mΩ guaranteed at −2.5 V, so it is fully on down to the 3.0 V cell cut-off (the AO3407A it replaced has a −2.4 V worst-case threshold and no R_DS(on) figure below −4.5 V). Same SOT-23 pinout, symbol `welld:AO3407` |
| R31 | 10k | `Resistor_SMD:R_0402_1005Metric` | — | generic | D5 gate pull-down |
| D13 | SMAJ5.0CA | `Diode_SMD:D_SMA` | SMAJ5.0CA-TR (ST) | C123776 | Cell+ TVS, **bidirectional** (#27): 5 V standoff clears 4.2 V in both directions, so a cell inserted backwards cannot forward-bias it (the unidirectional SMAJ5.0A sat across the holder ahead of D5 and would have conducted). Keep the ST part: ≤ 20 µA at 5 V, where other brands' SMAJ5.0CA allow 800 µA — it sits across the cell in sleep |

## USB-C charging (TP4056)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| J13 | USB-C | `Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12` | TYPE-C-31-M-12 (HRO) | C165948 | USB-C (power + native-USB console). Both pad rows wired (D± on A6/B6, A7/B7) so either plug orientation works |
| U11 | USBLC6-2SC6 | `Package_TO_SOT_SMD:SOT-23-6` | USBLC6-2SC6 (ST) | C7519 | VBUS + D± ESD clamp (flow-through: 1/6 and 3/4 are the same line) |
| C44 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U11 VBUS bypass on its pin (ST DS4260 fig. 17); the next VUSB_IN capacitor sits behind F2 |
| F2 | PTC 1.5A hold | `Fuse:Fuse_1812_4532Metric` | MF-MSMF150/24X-2 (Bourns) | C78695 | 1.5 A hold / 3.0 A trip, 24 V, 0.03–0.12 Ω. Still holds 1.00 A at 60 °C and 0.69 A at 85 °C, above the 0.58 A linear charge. The 2.5 A / 5 A part before it (#30) could not trip on a 3 A USB supply |
| R81 | 0R47 | `Resistor_SMD:R_1206_3216Metric` | RTT06R470FTP (RALEC) | C104946 | In series between F2 and the charger: damps the USB plug-in spike (#33). 1 %, 0.33 W; carries 0.16 W while charging |
| C27 | 4.7uF | `Capacitor_SMD:C_0805_2012Metric` | — | generic | VUSB input filter after F2 and R81 |
| U12 | TP4056 | `Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm` | TP4056-42-ESOP8 (Top Power) | C16581 | ≈580 mA linear charger. EPAD to a GND pour with thermal vias (≈0.8 W at mid-charge; thermal regulation folds back at ≈120 °C die). Land = LCSC/JLC pattern (EP 2.40 × 3.30 mm). CE is driven by the solar-priority interlock (Q12/Q13) |
| C28 | 10uF 25V | `Capacitor_SMD:C_0805_2012Metric` | — | generic | TP4056 VCC bypass |
| C29 | 10uF 25V | `Capacitor_SMD:C_0805_2012Metric` | — | generic | TP4056 BAT bypass |
| R65 | 2k | `Resistor_SMD:R_0402_1005Metric` | — | generic | 2 kΩ → ≈580 mA (TP4056 REV 2.4 table) — the original brief's USB charge current (design change #24; was 1.2 kΩ ≈ 0.9–1 A) |
| R64 | 5k6 | `Resistor_SMD:R_0402_1005Metric` | — | generic | TEMP divider top; with RT1 → charge window +8…+44 °C (computed) |
| RT1 | NTC 10k B3950 | `Resistor_SMD:R_0603_1608Metric` | CMFA103F3950 (Nanjing Shiheng) | C2889049 | Thermally couple to the cell — USB-path charge-temperature cutoff |
| R38 | 4k7 | `Resistor_SMD:R_0402_1005Metric` | — | generic | /CHRG_USB pull-up (to TP15 only) |
| R50 | 5k1 | `Resistor_SMD:R_0402_1005Metric` | — | generic | CC1 sink 5.1 kΩ |
| R51 | 5k1 | `Resistor_SMD:R_0402_1005Metric` | — | generic | CC2 sink 5.1 kΩ |

## Charger interlock — solar disables USB charging (design change #24)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| Q12 | AO3407A | `Package_TO_SOT_SMD:SOT-23` | AO3407A (AOS) | C15155 | Interlock P-FET: on while the CN3791 charges (/CHRG_SOLAR low) → CHG_INH = +3V3. Source on +3V3, so a flat cell (no rail) never blocks USB charging |
| Q13 | AO3400A | `Package_TO_SOT_SMD:SOT-23` | AO3400A (AOS) | C20917 | Interlock N-FET: pulls TP4056 CE low — USB charger off while solar charges |
| R56 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | CHG_INH pull-down (Q13 off by default) |
| R57 | 10k | `Resistor_SMD:R_0402_1005Metric` | — | generic | TP4056 CE pull-up to VUSB (USB charging enabled by default) |

## Solar charging (CN3791)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| J12 | Solar | `WellD:DEGSON_15EDGRC-3.5-02P_1x02_P3.50mm_Horizontal` | 1844210, MC 1,5/2-G-3,5 (Phoenix Contact) | C3584780 | 2-pos pluggable header; panel ≤ 10 V Voc (6 V-nominal panel) |
| D14 | SMAJ10CA | `Diode_SMD:D_SMA` | SMAJ10CA-TR (ST) | C132953 | First TVS at the solar terminal (10 V bidirectional) |
| D6 | MBRA340T3G | `Diode_SMD:D_SMA` | MBRA340T3G (onsemi) | C26178 | Solar back-feed block. 3 A / 40 V, ≤ 0.45 V at 3 A, 100 A surge |
| D8 | SMAJ10CA | `Diode_SMD:D_SMA` | SMAJ10CA-TR (ST) | C132953 | Second-stage TVS at CN3791 VCC |
| C17 | 10uF 50V | `Capacitor_SMD:C_1206_3216Metric` | — | generic | CN3791 VCC filter (X7R) |
| C21 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | HF bypass at CN3791 VCC |
| U7 | CN3791 | `Package_SO:SSOP-10_3.9x4.9mm_P1.00mm` | CN3791 (Consonance) | C154992 | 1S MPPT buck charge **controller** (external P-FET), fixed 4.2 V CV, MPPT ref 1.205 V, 300 kHz |
| Q14 | AO3407A | `Package_TO_SOT_SMD:SOT-23` | AO3407A (AOS) | C15155 | Buck high-side P-FET — the part already used for Q5/Q12 (and, until #27, D5/Q3 — symbol `welld:AO3407`, same G=1/S=2/D=3 pins and pin positions as the old `welld:SI2319CDS`). 30 V V_DS vs ≤ 10 V VSOLAR (17 V TVS clamp); ±20 V V_GS vs the CN3791's 8 V gate clamp; 48 mΩ @ 10 V and 16 nC vs the SI2319CDS's 21 nC. Was Vishay SI2319CDS-T1-GE3 (C146287, $1.12, second source gone) — cost-down 2026-12-05; bench-check the CN3791 switching waveform |
| R62 | 300k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Q14 gate–source pull-off |
| D16 | STPS1L40A | `Diode_SMD:D_SMA` | STPS1L40A (ST) | C165940 | Series diode after Q14 — blocks night back-feed. Holds off the cell voltage all night, so it is a **low-leakage** part: ≤ 35 µA at 40 V / 25 °C against 500 µA for the SS34 before it. 1 A average for the 0.5 A solar charge |
| D21 | STPS1L40A | `Diode_SMD:D_SMA` | STPS1L40A (ST) | C165940 | Freewheel diode (GND → SOLAR_FW). Low leakage for the same reason as D16 |
| L4 | 22uH | `Inductor_SMD:L_Bourns_SRN6045TA` | SRN6045TA-220M (Bourns) | C2044314 | 22 µH, Isat 3.3 A (peak ≈0.55 A at the 500 mA charge); Sunlord SWPA6045S220MT (C83454) is a same-size second source with Isat 2.2 A |
| R19 | 0R24 | `Resistor_SMD:R_1206_3216Metric` | RTT06R240FTP (RALEC) | C104937 | R_CS: I_CH = 120 mV / 0.24 Ω = 500 mA (≈0.06 W) — the original brief's solar charge current (design change #24; was 0.1 Ω = 1.2 A). 1 %, 200 ppm/°C |
| C18 | 10uF | `Capacitor_SMD:C_0805_2012Metric` | — | generic | CN3791 BAT filter |
| R20 | 316k | `Resistor_SMD:R_0402_1005Metric` | — | generic | MPPT divider top → V_MP = 1.205 × (1 + 316/100) ≈ 5.0 V — recompute for the actual panel |
| R21 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | MPPT divider bottom |
| C40 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | VG → VCC (not GND) |
| C42 | 220nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | COM compensation (series with R60) |
| R60 | 120R | `Resistor_SMD:R_0402_1005Metric` | — | generic | COM compensation |
| R25 | 4k7 | `Resistor_SMD:R_0402_1005Metric` | — | generic | /CHRG_SOLAR pull-up (GPIO6 and the interlock gate Q12) |
| D7 | LED | `LED_SMD:LED_0603_1608Metric` | — | generic | Solar-charging LED (+3V3 → R22 → D7 → /CHRG_SOLAR). Stays dark until R22 is fitted |
| R22 | 1k DNF **DNF** | `Resistor_SMD:R_0402_1005Metric` | — | generic | D7 series resistor — DNF by default (fit for bench debug) |

## Solar cold-charge cutoff (LM2903)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| U14 | LM2903 | `Package_SO:SOIC-8_3.9x4.9mm_P1.27mm` | LM2903DR2G (onsemi, −40…+105 °C) | C57474 | Solar cold-charge cutoff, powered from VSOLAR (zero draw at night) |
| RT2 | NTC 10k B3950 | `Resistor_SMD:R_0603_1608Metric` | CMFA103F3950 (Nanjing Shiheng) | C2889049 | Thermally couple to the cell; trip ≈ +4.2 °C falling, release ≈ +7.1 °C (Shiheng's R–T table). 1 %, −40…+125 °C |
| R_NT1 | 30k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Cutoff temperature divider top |
| R_NT2 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Reference divider top (0.45·VSOLAR) |
| R_NT3 | 82k | `Resistor_SMD:R_0402_1005Metric` | 0402WGF8202TCE (UNI-ROYAL, 1 %, 100 ppm/°C) | generic → C4142 | Reference divider bottom: **sets the cold limit** (design change #28; was 100 k, which tripped at about 0 °C). 383,800 in stock (LCSC, 2026-12-25) |
| R59 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | OUT1 pull-up to VSOLAR |
| R63 | 330k | `Resistor_SMD:R_0402_1005Metric` | — | generic | ≈3 °C hysteresis on the cold limit |
| C39 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U14 supply bypass |
| Q7 | AO3400A | `Package_TO_SOT_SMD:SOT-23` | AO3400A (AOS) | C20917 | Clamps the CN3791 MPPT pin when cold |
| R66 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Hot-cutoff OUT2 pull-up to VSOLAR (#25) |
| R67 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Hot-cutoff reference divider top (#25) |
| R68 | 15k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Hot-cutoff reference divider bottom → trip +44.2 °C (#25) |
| R69 | 1M | `Resistor_SMD:R_0402_1005Metric` | 0402WGF1004TCE (UNI-ROYAL) | generic → C26083 | Hot-cutoff hysteresis → release +41.5 °C (#25) |
| Q15 | AO3400A | `Package_TO_SOT_SMD:SOT-23` | AO3400A (AOS) | C20917 | Clamps the CN3791 MPPT pin when hot (#25) |

## 3.3 V LDO (RT9080)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| U1 | RT9080-33GJ5 | `Package_TO_SOT_SMD:TSOT-23-5` | RT9080-33GJ5 (Richtek) | C841192 | 3.3 V LDO, 600 mA, 2 µA Iq (4 µA max), ≈0.5 Ω in dropout. **TSOT-23-5: VIN=1, GND=2, EN=3 (tied to VIN), NC=4, VOUT=5**. Sized for the module's ≈305 mA full-power 802.15.4 TX peak (design change #24; replaced the 250 mA HT7333-A) |
| C9 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U1 VIN bypass |
| C10 | 1uF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U1 VIN |
| C16 | 10uF | `Capacitor_SMD:C_0805_2012Metric` | — | generic | U1 VIN bulk |
| C11 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | +3V3 bypass |
| C12 | 1uF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | +3V3 |
| C41 | 10uF | `Capacitor_SMD:C_0805_2012Metric` | — | generic | +3V3 output cap at U1 (name kept from the buck era) |

## 16 V loop boost (MT3608B)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| U8 | MT3608B | `Package_TO_SOT_SMD:SOT-23-6` | MT3608B (Aerosemi) | C19189893 | 16 V async boost, GPIO5-gated; FB 0.6 V, 4 A switch limit |
| L1 | 4.7uH | `Inductor_SMD:L_Vishay_IFSC-1515AH_4x4x1.8mm` | IFSC1515AHER4R7M01 (Vishay) | C844955 | 4.7 µH, Isat ≈2 A (≥ 1 A required: ≈0.9 A peak with both loops in current limit), DCR 90 mΩ |
| D15 | MBRA340T3G | `Diode_SMD:D_SMA` | MBRA340T3G (onsemi) | C26178 | Boost rectifier SW → VLOOP |
| Q3 | AO3401A | `Package_TO_SOT_SMD:SOT-23` | AO3401A (AOS) | C15127 | VLOOP input disconnect (VBAT → L1) — stops sleep leakage into the loop terminals. Logic-level part like D5 (#27): carries the boost's ≈0.9 A inductor peaks with V_GS = −VBAT |
| Q16 | AO3401A | `Package_TO_SOT_SMD:SOT-23` | AO3401A (AOS) | C15127 | Start switch of the 16 V supply (design change #32): on at once, charges C20 and C22 through R78 |
| R78 | 2R2 HP | `Resistor_SMD:R_1206_3216Metric` | CRCW12062R20FKEAHP (Vishay, pulse-proof, 0.75 W) | C1854860 | Limits the start-up surge until Q3 closes (#32; was 3.3 Ω, #34). 3,968 in stock (parts snapshot of 2026-12-05). Don't substitute a standard thick-film part: it takes up to 6 W for under a millisecond at every reading |
| R79 | 330k | `Resistor_SMD:R_0402_1005Metric` | 0402WGF3303TCE (UNI-ROYAL) | C25778 | Q3 gate delay with C47 (τ ≈ 73 ms, #32; was 150 kΩ, #34). Shares its BOM line with R63 |
| C47 | 220nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | Q3 gate delay (#32) |
| Q4 | AO3400A | `Package_TO_SOT_SMD:SOT-23` | AO3400A (AOS) | C20917 | Q3 gate driver (VBOOST_EN) |
| R29 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Q3 gate pull-up (off by default) |
| R27 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | VBOOST_EN pull-down (GPIO5 floats in deep sleep) |
| R23 | 1.91M | `Resistor_SMD:R_0402_1005Metric` | — | generic | FB top: VLOOP = 0.6 × (1 + 1910/75) = 15.88 V |
| R24 | 75k | `Resistor_SMD:R_0402_1005Metric` | — | generic | FB bottom (design change #21: was 100 k → 12 V) |
| C19 | 10uF | `Capacitor_SMD:C_0805_2012Metric` | — | generic | U8 VIN bypass |
| C20 | 10uF 50V | `Capacitor_SMD:C_1210_3225Metric` | GRM32ER71H106KA12L (Murata) | C77102 | VLOOP output beside C22, X7R 1210 (#33). Not the 22 µF 25 V part of the first package |
| C22 | 10uF 50V | `Capacitor_SMD:C_1206_3216Metric` | CGA5L1X7R1H106KT0Y0N (TDK) | C531431 | VLOOP output, X7R 1206 |
| D11 | SMAJ18A | `Diode_SMD:D_SMA` | SMAJ18A-13-F (Diodes) | C134965 | VLOOP clamp (VWM 18 V ≥ 16.7 V); also takes LOOP+ surges steered in by D17/D19 |
| SJ1 | VBOOST *(footprint only, not in BOM)* | `Jumper:SolderJumper-2_P1.3mm_Open_TrianglePad1.0x1.5mm` | — | generic | Leave open; bridge only to hold the loop supply on for a measurement (`docs/installation.md` section 11) |
| R80 | 30k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Between SJ1 and VBAT: keeps GPIO5 at ≤ 3.3 V with SJ1 bridged (#32) |
| SJ2 | VLOOP *(footprint only, not in BOM)* | `Jumper:SolderJumper-2_P1.3mm_Bridged_RoundedPad1.0x1.5mm` | — | generic | Bridged: VLOOP → VLOOP_CH2 (open to isolate channel 2 — then leave J5 LOOP+ unconnected) |

## 4–20 mA channels

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| J4 | 4-20mA_1 | `WellD:DEGSON_15EDGRC-3.5-03P_1x03_P3.50mm_Horizontal` | 1844223, MC 1,5/3-G-3,5 (Phoenix Contact) | C3580576 | CH1 loop: LOOP+ / SIG / GND. Phoenix header on the project footprint named after its DEGSON copy (see *Project library parts*) |
| J5 | 4-20mA_2 | `WellD:DEGSON_15EDGRC-3.5-03P_1x03_P3.50mm_Horizontal` | 1844223, MC 1,5/3-G-3,5 (Phoenix Contact) | C3580576 | CH2 loop (read with firmware option `CONFIG_WELLD_LOOP2_ENABLED`) |
| D9 | SMAJ5.0A | `Diode_SMD:D_SMA` | SMAJ5.0A-TR (ST) | C98802 | CH1 SIG clamp |
| D10 | SMAJ5.0A | `Diode_SMD:D_SMA` | SMAJ5.0A-TR (ST) | C98802 | CH2 SIG clamp |
| GDT1 | GDT 90V 3-pole | `WellD:GDT_TDK_T83-A90X_3Pin_P4.40mm` | B88069X8300B502 (TDK/EPCOS T83-A90X) | C2760379 | **Fitted (#25)**: CH1 LOOP+ and SIG to EARTH; 10 kA (10× 8/20 µs), −40…+125 °C, UL 497B. THT, hand-soldered or PCBWay THT assembly |
| GDT2 | GDT 90V 3-pole | `WellD:GDT_TDK_T83-A90X_3Pin_P4.40mm` | B88069X8300B502 (TDK/EPCOS T83-A90X) | C2760379 | **Fitted (#25)**: as GDT1, CH2 |
| GDT3 | GDT 90V 3-pole | `WellD:GDT_TDK_T83-A90X_3Pin_P4.40mm` | B88069X8300B502 (TDK/EPCOS T83-A90X) | C2760379 | **Fitted (#25)**: J6 DS18B20 cable (VCC, DQ) to EARTH — the optional probe can hang 5 m down the well |
| R75 | 220R HP | `Resistor_SMD:R_1206_3216Metric` | CRCW1206220RFKEAHP (Vishay, pulse-proof) | C2078575 | DQ surge-coordination resistor between J6 and D12 (#25) |
| GDT4 | GDT 90V 3-pole | `WellD:GDT_TDK_T83-A90X_3Pin_P4.40mm` | B88069X8300B502 (TDK/EPCOS T83-A90X) | C2760379 | **Fitted (#25)**: J7 spare terminal (supply, signal) to EARTH |
| R76 | 100R HP | `Resistor_SMD:R_1206_3216Metric` | CRCW1206100RFKEAHP (Vishay, pulse-proof) | C844642 | J7 supply feed from +3V3 + surge coordination, as R28 (#25) |
| R77 | 220R HP | `Resistor_SMD:R_1206_3216Metric` | CRCW1206220RFKEAHP (Vishay, pulse-proof) | C2078575 | J7 signal surge-coordination resistor between J7 and D12 I/O2 (#25) |
| R70, R71, R72, R73 | 10R HP | `Resistor_SMD:R_1206_3216Metric` | CRCW120610R0FKEAHP (Vishay, pulse-proof) | C511457 | Surge-coordination series resistors between the J4/J5 terminals and the TVS (#25) |
| R74 | 0R | `Resistor_SMD:R_1206_3216Metric` | 1206W4F0000T5E (UNI-ROYAL) | C17888 | GND–EARTH bond — remove to float the board (#25) |
| H5 | EARTH M4 *(not in BOM)* | `MountingHole:MountingHole_4.3mm_M4_Pad_Via` | — | — | Earth lug pad at the cable edge: M4 screw + ring lug, bond to a steel well casing; left empty on a dug well (#25) |
| R2 | 100R 0.1% | `Resistor_SMD:R_0805_2012Metric` | RT0805BRD07100RL (Yageo) | C110773 | CH1 shunt, 0.1 %, 25 ppm/°C, 125 mW (0.12 W in a limited short, 10–15 ms per wake) |
| R4 | 100R 0.1% | `Resistor_SMD:R_0805_2012Metric` | RT0805BRD07100RL (Yageo) | C110773 | CH2 shunt (as R2) |
| C34 | 10nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | HF bypass across R2 |
| C35 | 10nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | HF bypass across R4 |
| R3 | 1k | `Resistor_SMD:R_0402_1005Metric` | — | generic | CH1 series limiter (≈3.5 mA into D1 on a fault) |
| R5 | 1k | `Resistor_SMD:R_0402_1005Metric` | — | generic | CH2 series limiter |
| C3 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | AIN0 filter: τ = (R2 + R3)·C3 ≈ 110 µs |
| C5 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | AIN1 filter |
| C4 | 10uF DNF **DNF** | `Capacitor_SMD:C_0805_2012Metric` | — | generic | DNF — would make τ ≈ 11 ms (level reads 10–40 % low at the 10 ms warm-up) |
| C6 | 10uF DNF **DNF** | `Capacitor_SMD:C_0805_2012Metric` | — | generic | DNF — as C4 |
| D1 | PRTR5V0U2X | `Package_TO_SOT_SMD:SOT-143` | PRTR5V0U2X,215 (Nexperia) | C12333 | ADS1115 AIN0/AIN1 rail clamp |
| C45 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | D1 VCC bypass on its pin: the clamp current a surge pushes into D1 returns to +3V3 here, not through 65 mm of rail |

## Loop current limiters (design change #21)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| R52 | 20R | `Resistor_SMD:R_0603_1608Metric` | — | generic | CH1 limiter sense (≈25 mW at the limit). 22R until design change #26 (2026-12-11); PCBWay BOM: UNI-ROYAL 0603WAF200JT5E (C22950, Basic) |
| R54 | 20R | `Resistor_SMD:R_0603_1608Metric` | — | generic | CH2 limiter sense (as R52) |
| Q8 | BCP53-16 | `Package_TO_SOT_SMD:SOT-223-3_TabPin2` | BCP53-16,115 (Nexperia) | C85085 | CH1 pass transistor: ≤ ≈0.56 W into a dead short — ≥ 1 cm² collector copper. Never substitute an SOT-89 BCX53 |
| Q10 | BCP53-16 | `Package_TO_SOT_SMD:SOT-223-3_TabPin2` | BCP53-16,115 (Nexperia) | C85085 | CH2 pass (as Q8) |
| Q9 | MMBT5401 | `Package_TO_SOT_SMD:SOT-23` | MMBT5401LT1G (onsemi) | C21488 | CH1 clamp (E on VLOOP, B on the sense node). Symbol stays `welld:MMBT3906` (same B=1, E=2, C=3 pinout); 150 V V_CEO. Was MMBT3906LT1G — JLCPCB Basic swap, 2026-12-05. Its lower V_BE moved the limit to ≈24–32 mA with the 22 Ω sense resistors (simulated 2026-12-07); R52/R54 became 20 Ω (#26) for ≈26–36 mA. Confirm with the limiter bench check (fab checklist section 4) |
| Q11 | MMBT5401 | `Package_TO_SOT_SMD:SOT-23` | MMBT5401LT1G (onsemi) | C21488 | CH2 clamp (as Q9) |
| R53 | 15k | `Resistor_SMD:R_0402_1005Metric` | — | generic | CH1 pass base drive (≈1 mA) |
| R55 | 15k | `Resistor_SMD:R_0402_1005Metric` | — | generic | CH2 pass base drive |
| D17 | MBRA340T3G | `Diode_SMD:D_SMA` | MBRA340T3G (onsemi) | C26178 | CH1 LOOP+ surge steering → VLOOP/D11. A 3 A diode on purpose: a 1 A part drops several volts at ≈45 A, too much for Q8's emitter–base junction |
| D19 | MBRA340T3G | `Diode_SMD:D_SMA` | MBRA340T3G (onsemi) | C26178 | CH2 LOOP+ surge steering → VLOOP_CH2 (after SJ2). 3 A part, as D17 |
| D18 | SMAJ18A | `Diode_SMD:D_SMA` | SMAJ18A-13-F (Diodes) | C134965 | CH1 LOOP+ terminal clamp (cathode LOOP+) |
| D20 | SMAJ18A | `Diode_SMD:D_SMA` | SMAJ18A-13-F (Diodes) | C134965 | CH2 LOOP+ terminal clamp |

## Fuel gauge (MAX17048, design change #24)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| U10 | MAX17048G+T10 | `Package_DFN_QFN:TDFN-8-1EP_2x2mm_P0.5mm_EP0.8x1.2mm` | MAX17048G+T10 (Analog Devices) | C2682616 | ModelGauge fuel gauge, I²C 0x36: cell voltage (±7.5 mV) + state of charge (EP8), no sense resistor; ≈4 µA in hibernate. VDD/GND routed straight to the cell side of VBAT. ALRT unused (NC) |
| C37 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U10 VDD bypass (0.1 µF per datasheet), at the pin |

## Battery divider (fallback battery measurement)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| Q5 | AO3407A | `Package_TO_SOT_SMD:SOT-23` | AO3407A (AOS) | C15155 | High-side divider switch (dead divider in sleep) |
| R16 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Q5 gate pull-up |
| Q2 | AO3400A | `Package_TO_SOT_SMD:SOT-23` | AO3400A (AOS) | C20917 | Q5 gate driver (GPIO15) |
| R26 | 4k7 | `Resistor_SMD:R_0402_1005Metric` | — | generic | Q2 gate pull-down |
| R7 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Divider top (÷2: 4.2 V → 2.1 V on AIN2, read on the ±4.096 V range) |
| R8 | 100k | `Resistor_SMD:R_0402_1005Metric` | — | generic | Divider bottom |
| C8 | 1nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | Across R8 — settles in < 1 ms |

## ADC (ADS1115)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| U9 | ADS1115 | `WellD:MSOP-10_3x3mm_P0.5mm_PadW0.30mm` | ADS1115IDGSR (TI) | C37593 | 16-bit I²C ADC, address 0x48 (ADDR → GND) |
| FB1 | 600R@100MHz | `Inductor_SMD:L_0603_1608Metric` | BLM18KG601SN1D (Murata) | C85833 | Ferrite in the +3V3 feed to U9 VDD (0603); 1.3 A, 150 mΩ |
| C23 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U9 VDD bypass (U9 side of FB1) |
| C24 | 1uF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | U9 VDD |
| R9 | 4k7 | `Resistor_SMD:R_0402_1005Metric` | — | generic | SDA pull-up (GPIO18; ADS1115 + MAX17048) |
| R10 | 4k7 | `Resistor_SMD:R_0402_1005Metric` | — | generic | SCL pull-up (GPIO19) |
| R61 | 4.7k | `Resistor_SMD:R_0402_1005Metric` | — | generic | ALERT/RDY open-drain pull-up (GPIO22) |

## MCU (ESP32-C6-MINI-1U)

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| U6 | ESP32-C6-MINI-1U-H4 | `RF_Module:ESP32-C6-MINI-1` | ESP32-C6-MINI-1U-H4 (Espressif) | C20627095 | W.FL / MHF3 socket (third generation, not U.FL) for the external antenna (pigtail off-board); same pads as the MINI-1, footprint courtyard keeps the antenna keep-out. Internal-antenna option: ESP32-C6-MINI-1-H4 (C6553337) |
| C13 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | Module decoupling |
| C15 | 10uF | `Capacitor_SMD:C_0805_2012Metric` | — | generic | Module bulk |
| R15 | 10k | `Resistor_SMD:R_0402_1005Metric` | — | generic | EN pull-up |
| C36 | 1uF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | EN power-on delay (≈10 ms with R15) |
| R12 | 10k | `Resistor_SMD:R_0402_1005Metric` | — | generic | GPIO9 / BOOT strap pull-up |
| R13 | 10k | `Resistor_SMD:R_0402_1005Metric` | — | generic | GPIO8 strap pull-up |
| SW1 | RESET | `Button_Switch_SMD:SW_Push_1P1T_NO_CK_KSC6xxJ` | KSC641JLFS (C&K) | C226344 | Reset (EN → GND), 6.2 mm IP67, J-lead |
| SW2 | BOOT | `Button_Switch_SMD:SW_Push_1P1T_NO_CK_KSC6xxJ` | KSC641JLFS (C&K) | C226344 | Boot (GPIO9 → GND) |
| D4 | Green | `LED_SMD:LED_0603_1608Metric` | — | generic | Status LED (GPIO14 → R14 → D4 → SJ3 → GND) — driven by `CONFIG_WELLD_STATUS_LED_ENABLED` (default on: a heartbeat flash every wakeup, plus error patterns) |
| R14 | 1k | `Resistor_SMD:R_0402_1005Metric` | — | generic | LED current limit |
| SJ3 | LED_DIS *(footprint only, not in BOM)* | `Jumper:SolderJumper-2_P1.3mm_Bridged_RoundedPad1.0x1.5mm` | — | generic | Bridged: open to disconnect the LED |

## DS18B20 1-Wire

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| J6 | DS18B20 | `WellD:DEGSON_15EDGRC-3.5-03P_1x03_P3.50mm_Horizontal` | 1844223, MC 1,5/3-G-3,5 (Phoenix Contact) | C3580576 | DS18B20: VCC / DATA / GND |
| D12 | PRTR5V0U2X | `Package_TO_SOT_SMD:SOT-143` | PRTR5V0U2X,215 (Nexperia) | C12333 | I/O1: 1-Wire DATA clamp; I/O2: J7 spare signal (GPIO3) clamp |
| C46 | 100nF | `Capacitor_SMD:C_0402_1005Metric` | — | generic | D12 VCC bypass on its pin: takes the surge current R75/R77 pass after GDT3/GDT4 fire |
| R6 | 4k7 | `Resistor_SMD:R_0402_1005Metric` | — | generic | 1-Wire pull-up |
| R28 | 100R HP | `Resistor_SMD:R_1206_3216Metric` | CRCW1206100RFKEAHP (Vishay, pulse-proof) | C844642 | J6 VCC feed from +3V3 + probe-cable surge coordination (#25; was 100R 0402) |
| R32 | 33R | `Resistor_SMD:R_0402_1005Metric` | — | generic | GPIO7 series protection — populate |

## Expansion and programming

| Ref | Value | Footprint | MPN | LCSC | Notes |
|-----|-------|-----------|-----|------|-------|
| J7 | Spare | `WellD:DEGSON_15EDGRC-3.5-03P_1x03_P3.50mm_Horizontal` | 1844223, MC 1,5/3-G-3,5 (Phoenix Contact) | C3580576 | Spare: supply (R76 from +3V3, ≤ 5 mA) / signal (R77 to GPIO3) / GND; GDT4-protected (#25) |
| J8 | I2C **DNF** | `Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical` | — | generic | DNF I²C header |
| J9 | GPIO **DNF** | `Connector_PinHeader_2.54mm:PinHeader_1x08_P2.54mm_Vertical` | — | generic | DNF GPIO header |
| J10 | PROG | `Connector_PinHeader_1.27mm:PinHeader_1x06_P1.27mm_Vertical` | 1×6 1.27 mm header | C22438103 | TX / RX / GND / 3V3 / GPIO9 / EN |
| SJ4 | UART_TX *(footprint only, not in BOM)* | `Jumper:SolderJumper-2_P1.3mm_Bridged_RoundedPad1.0x1.5mm` | — | generic | Bridged: UART_TX to J10 |
| SJ5 | UART_RX *(footprint only, not in BOM)* | `Jumper:SolderJumper-2_P1.3mm_Bridged_RoundedPad1.0x1.5mm` | — | generic | Bridged: UART_RX to J10 |

## Test points

TP1–TP15: `TestPoint:TestPoint_Pad_1.0x1.0mm`, bare pads — **footprint only, excluded from the BOM and placement files**. Nets: TP1 VBAT · TP2 VLOOP · TP3 +3V3 · TP4 GND · TP5 LOOP_TERM_CH1 (CH1 shunt top) · TP6 LOOP_TERM_CH2 · TP7 1WIRE · TP8 I2C_SDA · TP9 I2C_SCL · TP10 VSOLAR_IN · TP11 VBAT_RAW · TP12 ADS_DRDY · TP13 FACTORY_RESET (keep reachable with the lid off) · TP14 /CHRG_SOLAR · TP15 /CHRG_USB.

## Sourcing (live LCSC stock, 2026-12-25)

All 76 BOM lines were looked up on LCSC on 2026-12-25: every one is in stock and its MPN matches the row above. The ones that cover the fewest boards are below; every other line covers at least 1,000 boards. Stock moves, so check again on the day of the order.

| Part | In stock | Boards | If it runs out |
|------|----------|--------|----------------|
| SHIP1 3-pole plugs, Phoenix 1952270 | C6656826: 84 | 21 | Also sold by Phoenix distributors (DigiKey, Mouser, RS). Any 3.5 mm Phoenix MC 1,5 / FMC 1,5 3-pole plug mates |
| SHIP4 antenna, ZIISOR TX2400-JKS-20 | C54321736: 75 | 75 | Any 2.4 GHz antenna with a standard-polarity SMA-male plug |
| SHIP5 M12 glands, HIWA | C128868: 260 | 86 | Any M12×1.5 IP68 gland |
| L1 Vishay IFSC1515AHER4R7M01 | C844955: 105 | 105 | Single source at LCSC; Vishay distributors |
| SHIP3 pigtail, kinghelm KH-IPEX3-SMA-RG081-150mm | C709347: 125 | 125 | Must be IPEX 3 (W.FL / MHF3) to SMA-female bulkhead |
| J4–J7 Phoenix 1844223 | C3580576: 648 | 162 | DEGSON 15EDGRC-3.5-03P-14-00A(H) (C5160226), with DEGSON plugs |
| J12 Phoenix 1844210 | C3584780: 325 | 325 | DEGSON 15EDGRC-3.5-02P-14-00A(H) (C5160225), with a DEGSON plug |
| BT1 MYOUNG BH-18650-B1BA002 | C2988620: 435 | 435 | The Keystone 1042 lands on the same pad centres (its locating hole is 0.29 mm off — add it to the footprint first) |
| SHIP2 2-pole plug, Phoenix 1952267 | C5489831: 463 | 463 | As SHIP1 |
| U6 ESP32-C6-MINI-1U-H4 | C20627095: 510 | 510 | — |
| GDT1–GDT4 TDK B88069X8300B502 | C2760379: 2,129 | 532 | Littelfuse SL1003A090R (C2936130) and RUILON 3R090TB-8 (C47121) share the 4.4 mm 3-lead layout |

### Quality review (2026-12-25, design change #30)

The first boards are a small run meant to last for years outdoors, so every line was checked again for the right part, not the cheapest one. The cost-downs of 2026-12-05 that gave up quality are undone. Three parts also had to change because LCSC had none left (10 µF, RT1/RT2, FB1). All are drop-in: same footprint, pinout and copper. The parts now cost about $36.70 per board instead of $29.40, loose parts included.

| Refs | Was | Now | Why |
|------|-----|-----|-----|
| C15, C16, C18, C19, C28, C29, C41 | Samsung CL21B106KAYQNNE (no stock) | Murata GRM21BZ71E106KE15L (C237493) | Same 10 µF 25 V X7R 0805 |
| RT1, RT2 | Sunlord SDNT1608X103F3950FTF (delisted) | Nanjing Shiheng CMFA103F3950 (C2889049) | Same 10 k / B3950 / 1 %; the cut-offs move by about 0.1 °C |
| FB1 | Sunlord GZ1608D601TF (delisted) | Murata BLM18KG601SN1D (C85833) | The original part; 1.3 A instead of 200 mA |
| D16, D21 | MDD SS34 | ST STPS1L40A (C165940) | They hold off the cell voltage in the dark: 35 µA maximum leakage (40 V, 25 °C) instead of 500 µA, rated to 175 °C |
| D6, D15, D17, D19 | MDD SS34 | onsemi MBRA340T3G (C26178) | Same 3 A / 40 V; lower forward drop, 100 A surge, 150 °C |
| Q6 | HXY 8205A clone | AOS AO8810 (C21426) | The FET in the battery path from its original maker, with lower resistance |
| D8, D14 | LGE SMAJ10CA | ST SMAJ10CA-TR (C132953) | Same maker as the board's other TVS diodes D9, D10 and D13 |
| Q9, Q11 | CJ MMBT5401 | onsemi MMBT5401LT1G (C21488) | Same type and pinout |
| F2 | LUTE 2.5 A hold / 5 A trip | Bourns MF-MSMF150/24X-2, 1.5 A / 3 A (C78695) | Name brand, 24 V, and it can trip on a 3 A USB supply |
| J4–J7, J12, SHIP1, SHIP2 | DEGSON 15EDG | Phoenix Contact MC 1,5 headers, FMC 1,5 push-in plugs | The original connector system |
| D4, D7 | XINGLIGHT | Lite-On LTST-C191KGKT (C125098) | −55 °C instead of −40 °C, same colour and voltage |
| C8 | Fenghua | Murata GRM155R71H102KA01D (C77018) | Same 1 nF 50 V X7R |

**Looked at and kept:**

- **U13 DW01A (PUOLOP):** its datasheet marks it auto-recovery. ABLIC's S-8261AAJ (C125801) has tighter limits and the same pinout, but it powers down after an over-discharge until a charger is connected, may need one after a cell swap too, and needs R_DW1 at 300 Ω or more. The auto-wake Diodes AP9101C had no stock in SOT-26.
- **BT1 (MYOUNG):** gold-plated phosphor-bronze contacts, which matters more in damp air than the brand.
- **Q14 AO3407A (AOS):** lower resistance and gate charge than the Vishay SI2319CDS it replaced.
- **C10, C12, C24, C36 (CCTC):** the only 1 µF X7R 0402 above 10 V at LCSC. The name-brand ones are 10 V or 6.3 V parts.
- **R19 (RALEC):** 200 ppm/°C; the Yageo alternative is 600 ppm/°C and rated for less power.
- **UNI-ROYAL resistors:** the same 1 % / 100 ppm/°C as the name brands. Where accuracy or surge matters the parts are already Yageo thin film (R2, R4) and Vishay pulse-proof (R28, R70–R73, R75–R77).
- **SHIP4 (antenna), SHIP5 (glands):** no better-known equivalent had useful stock at LCSC. Both are outside the electronics and easy to replace in the field.

### Part audit (2026-12-06)

Every fitted line was checked for rating against its circuit, operating temperature (an outdoor well head: below 0 °C in winter, hot in a sealed box in summer), manufacturer and 3D model.

- **Changed:** U14 LM393 → **LM2903DR2G** (C57474). U14 is the solar cold-charge cutoff, so it must work below freezing; the LM393 is rated 0…+70 °C, the LM2903 −40…+105 °C with the same pinout.
- **Temperature:** every MLCC is X7R (−55…+125 °C; X5R removed 2026-12-06), the ICs −40 °C or lower, and BT1 −25 °C, the same as a Li-ion cell's discharge limit. J13 (USB-C, −30 °C) is used only for service.
- **Ratings confirmed:** R2/R4 (125 mW) dissipate 122 mW at the 35 mA limiter maximum into a shorted sensor, but VLOOP is on for only ~10–100 ms per wakeup, well inside a thin-film resistor's short-time overload. C20 and C22 on the 16.7 V VLOOP rail are 50 V parts. The SMAJ18A on VLOOP stands off 18 V against 16.7 V.
- **Clones kept:** U13 DW01A (PUOLOP) is a second-source copy of the Fortune part, which LCSC does not sell. Q6 was one too (HXY 8205A) until #30.
- **3D models:** every fitted part has one; see `3dmodels/README.md`.

### PCBWay turnkey BOM

`pcbway_bom.csv` (generated, gitignored like the other `pcbway_*.csv` outputs) is the file to upload with a PCBWay turnkey order: one line per manufacturer part number with designators, quantity, manufacturer, MPN, package, SMD/THT and the LCSC number as the distributor part number. DNF parts are left out. The last five lines (Type `Loose`, SHIP1–SHIP5) are bought with the order and shipped loose, never placed — see *Not on the board*; `make_fab_outputs.py` leaves them out of its BOM/CPL cross-check. Regenerate it after any schematic change with `python3 make_pcbway_bom.py`. The script reads the schematic through kicad-cli and resolves MPNs from the JLCPCB parts snapshot (Konnect `download_jlcpcb_database`). The "generic" resistors and capacitors above are pinned there to specific parts: Samsung, Murata, TDK, Taiyo Yuden and CCTC MLCCs, UNI-ROYAL 1 % thick film and a Yageo 1.91 M. Their voltage ratings cover the worst-case rail, so the 100 nF line is 50 V and C22 on VLOOP is a 50 V TDK part. D4/D7 are yellow-green 574 nm LEDs, because a true-green LED (Vf ≈ 2.9 V) barely lights from +3V3 through 1 kΩ. It comes to 76 lines: 71 for the 155 placed parts (10 THT: J4–J7, J12, J10 and GDT1–GDT4) and 5 loose lines (SHIP1–SHIP5, 10 items). The parts cost about $36.70 per board at LCSC's small-quantity prices, loose items included, before PCBWay's margin (2026-12-25).

### Cost-down for PCBWay (2026-12-05)

History: the F2 and J4–J7/J12 rows were undone by #30; Q14 stands.

| Ref | Was | Now | Saving / reason |
|-----|-----|-----|-----------------|
| Q14 (was M_SOLAR) | Vishay SI2319CDS-T1-GE3 (C146287, $1.12) | AO3407A (C15155, $0.095) | ≈$1.03 and one fewer unique part; the SI2319's only second source had gone. Bench-check the CN3791 switching waveform |
| F2 | Bourns MF-MSMF250/16X-2 (C210838, $1.88, 200 in stock) | LUTE 1812L250/16GR (C19078727, $0.064) | ≈$1.82; same 2.5 A hold / 5 A trip / 16 V / 1812 |
| J4–J7, J12 | Phoenix Contact 1844223 / 1844210 | DEGSON 15EDGRC-3.5-03P/02P-14-00A(H) (C5160226 / C5160225) | ≈$3–5 per board and no global-sourcing wait. Fit checked against the DEGSON drawing (see the J4 row); field plugs are DEGSON 15EDGKN push-in |

### Designators renumbered (2026-12-05)

Designators without a trailing number were exported by kicad-cli as unannotated (`C_DW?`), which breaks PCBWay's BOM-to-placement matching. They now use plain numbers above the existing maximums (older documents under `history/` keep the old names):

C_DW → C38 · C_NTC → C39 · C_VG → C40 · C_BUCK → C41 · C_COM → C42 · C_BST → C43 · R_CS_DW → R58 · R_PU → R59 · R_COM → R60 · R_DRDY → R61 · R_DRV → R62 · R_HYS → R63 · R_NTC → R64 · R_PROG → R65 · D_SOLAR → D21 · L_SOLAR → L4 · M_SOLAR → Q14 · RT_SOLAR → RT2

### JLCPCB library type and Basic swaps (applied 2026-12-05)

This only matters if the board is assembled at **JLCPCB**, which charges a setup fee (typically ≈$3) for each distinct Extended part. The BOM targets PCBWay, which prices differently. Before the swaps below, of the 34 distinct fitted LCSC parts only AO3400A (C20917), LM393DR2G (C7955) and SS34 (C8678) were **Basic** and TP4056-42-ESOP8 (C16581) **Preferred**; the other 30 were Extended. After them: 33 distinct parts — 5 Basic, 1 Preferred, 27 Extended (32 and 26 since the SI2319CDS cost-down below). No Basic part exists in the snapshot for the TVS diodes, ESD arrays, DW01A/8205A, NTCs, 0.1 % shunts, 0R24 sense resistor, the ICs or the module.

The three accepted swaps below were applied to the schematic on 2026-12-05 (netlist and footprint checks pass) and remove three Extended parts (≈$9 per JLCPCB order) — D6 reuses the SS34 already on the board. **History since #30:** FB1 is the Murata bead again, D6 is an onsemi MBRA340T3G (its `D_SMA` footprint stays) and Q9/Q11 are onsemi's MMBT5401, so the board is no longer tuned for JLCPCB's Basic library.

| Refs | Was (Extended) | Basic part | Check |
|------|----------------|-----------------|-------|
| D5, Q3 | AO3407A (C15155) | **AO3401A (AOS, C15127, Basic) — adopted 2026-12-11 (#27)** | First rejected as a cost swap because its V_GS max is ±12 V (AO3407A ±20 V) and D13's clamp reaches 13.4 V at its rated 174 A 8/20 µs surge. Reviewed again for gate drive: both FETs are driven with V_GS = −VBAT only (3.0–4.2 V), where the AO3407A (V_GS(th) max −2.4 V, R_DS(on) specified only at −4.5 V and −10 V) has ≈0.6–0.8 V of worst-case overdrive at a low cell; the AO3401A is specified at −2.5 V (≤ 85 mΩ). The ±12 V limit holds: no cable reaches VBAT_RAW, and D13 clamps at ≤ 9.2 V even at its full 43.5 A 10/1000 µs rating. Q5, Q12 (µA loads) and Q14 (8 V gate drive from the CN3791) stay AO3407A |
| Q9, Q11 | MMBT3906LT1G (C53444) | MMBT5401 (CJ, C8326, 983 k) | Same B=1, E=2, C=3 order. 150 V V_CEO — far more margin than the 40 V MMBT3906 on the 16.7 V VLOOP. The limit current is set by V_BE across R52/R54: simulated with the MMBT5401 model it is ≈26–36 mA with 20 Ω R52/R54 (≈24–32 mA with the 22 Ω they had until 2026-12-11; ≈27–35 mA with the MMBT3906); confirm on the bench |
| FB1 | BLM18KG601SN1D (C85833) | GZ1608D601TF (Sunlord, C1002, 1.14 M) | 600 Ω @ 100 MHz, 0603. Rated 200 mA / 450 mΩ vs 1.3 A / 150 mΩ — U9 draws < 1 mA, so the drop is negligible |
| D6 | MBRS140T3G (C133091, SMB) | SS34 (C8678 — already on the board) | Needs a footprint change `D_SMB` → `D_SMA` (no layout yet, so cheap). 3 A / 40 V; reverse leakage at ≤ 4.2 V of night back-feed is in the µA range at room temperature, comparable to the MBRS140 |

Parts removed over the design's history (IP2326, CN3722 buck stage, AP63203WU, XT30 pack connector, the J3 SMA, …) are listed in `history/design_history.md` and the CHANGELOG.
