# WellD Schematic — Net Connectivity Reference

**Status (2026-12-12): the schematic is complete and the board is laid out from it.** The four sheets (`power`, `mcu`, `sensors`, `interfaces`) are fully wired with stub + label connectivity. `kicad_wire_script.py` generated the first wiring; the sheets have been maintained in KiCad since, and the script now only holds the net table that mirrors this document (its generator was removed on 2026-12-12 so it can't overwrite KiCad edits). Two scripts check the sheets, locally and in CI:

- `netlist_check.py` re-extracts connectivity from the sheet geometry and diffs it against that table — **510 pins / 96 nets / 6 no-connect markers / 0 mismatches** (`netlist_check_output.txt`; 10 further pins are no-connect *type* — module NC pads, USB-C SBU, the RT9080's NC pin — and need no marker);
- `footprint_check.py` checks every symbol's pin numbers against its footprint's pad numbers in the KiCad 10.0.0 library and `WellD.pretty` — **181 symbols, every pin has its pad**.

If the sheets and this document ever disagree, treat it as a bug and reconcile.

**Battery architecture (design changes #18 + #19):** **1S Li-ion** — a single generic 18650 in an on-board SMD carrier (BT1), VBAT 3.0–4.2 V, with discrete 1S protection (U13 DW01A + Q6 FS8205A) between cell− and system GND. 1S is a deliberate product decision (the user chose it over 2S on 2026-07-19 for simplicity and parts ecosystem) — do not re-litigate it in later reviews.

**Connectivity style:** *stub + label*, not point-to-point wires — each pin has a short grid-aligned wire stub with a net label (electrically identical for netlisting/ERC):

- **power rails** (`GND`, `+3V3`, `+3V3_ADS`, `VBAT`, `VBAT_RAW`, `VLOOP`, `VUSB`, `VUSB_IN`, `VSOLAR`, `VSOLAR_IN`) → **global labels** (`PWR_FLAG` symbols drive ERC on GND / +3V3 / +3V3_ADS / VUSB / VSOLAR);
- **cross-sheet signals** → **hierarchical labels** + matching sheet pins on `welld.kicad_sch`, joined at the root by stubs + local labels;
- **sheet-local nets** → local labels;
- **unused pins** → explicit `(no_connect)` markers, 6 of them: **DW01A TD**, **TP4056 /STDBY** (only /CHRG is monitored), **MT3608B pin 6** (NC), **ESP32 GPIO4** (spare), **ADS1115 AIN3**, **MAX17048 ALRT** (the firmware polls);
- **stacked pins** (the module's GND pads, the USB-C B-row mirrors) share one stub + label.

**Convention:** connections below are given by **pin name** (as printed on the symbol); the pin numbers are in [Symbol pin-number verification](#symbol-pin-number-verification).

---

## Design changes (current design)

Changes #1–#17 (2026-07-05…07-14) belong to the superseded 2S design and are kept verbatim in [`history/design_history.md`](history/design_history.md).

| # | Change | Reason |
|---|--------|--------|
| 18 | **1S CONVERSION (2026-07-19)** — pack 2S1P → 1S (VBAT 3.0–4.2 V; battery mechanics finalised in #19). **U12 IP2326 boost-charger subsystem deleted** (U12, L3, R_VSET, C_BST2, C_SYS1/C_SYS2, R35) → **TP4056 1 A linear 1S charger** (SOP-8+EPAD; R65 1.2 kΩ → 1 A; RT1 NTC kept on TEMP with new R64 5.6 kΩ top resistor; CE strapped high; /CHRG → existing /CHRG_USB net). **U7 CN3722 controller + external buck stage deleted** (Q14, D16, C_COM1/2/3, R_COM2, R33/R34 CV divider) → **CN3791 1S MPPT buck charger** (fixed 4.2 V CV at BAT — first drawn as an integrated-switch part, corrected the same day to a controller with an external P-FET stage, see the CN3791 section; D21/L4/C40/RT2/R19/R20/R21 kept & repurposed; MPPT set ≈5.0 V for a 6 V panel via R20/R21 = 316k/100k, 1.205 V MPPT reference). **U1 AP63203WU buck deleted** (VIN min 3.8 V fails at 1S empty; L2, C_BST_AP, R_FBH/R_FBL, R11 removed) → **HT7333-A 250 mA LDO** (30 nA-class EN-less part; 3.3 V out, ~90 mV dropout, 4 µA Iq). TVS re-rates: D13 → SMAJ5.0A (VBAT max 4.2 V), D8/D14 → SMAJ10CA (panel ≤6 V nominal). Battery divider R7 330k → **100k** (divide-by-2, firmware ratio 430 → 200). MT3608B VLOOP stage unchanged. GPIO map unchanged (GPIO6 still reads active-low /CHRG_SOLAR; GPIO4 now genuinely spare in hardware). | User decision: 1S chosen deliberately for simplicity/ecosystem after an analysis that slightly favored 2S (≈320 vs ≈300 days runtime). All power-rail ICs reviewed for the 3.0–4.2 V range in the same pass. |
| 19 | **BATTERY CARRIER (2026-07-19)** — the Sinowatt 1S2P pack is dropped for a **single generic 18650 in an on-board SMD carrier (BT1**, replaces J1 XT30**)**. Generic bare cells have no PCM → discrete 1S protection added: **U13 DW01A** supervisor + **Q6 FS8205A** dual N-FET in the cell− → GND path (new nets BATT_N / DW_VCC / DW_OD / DW_OC / DW_CS / DW_D; R_DW1 100 Ω + C38 100 nF VCC filter, R58 1 kΩ on CS — the exact TP4056-module reference topology). D5 reverse-polarity P-FET stays (reverse *insertion* is now a real user risk); D13 SMAJ5.0A stays on VBAT_RAW. RT1/RT2 thermal coupling target is now the carrier/cell. Capacity ≈3–3.4 Ah (single cell, was ≈6.7 Ah 2P). | Pinouts drawn from the ubiquitous community maps — **verified against the DW01A-G and FS8205A datasheets 2026-07-19 (the FS8205A map was corrected then)**. |
| 20 | **4–20 mA ADC input hardening (2026-11-27)** — R3/R5 series limiters **100 Ω → 1 kΩ**, C3/C5 **1 µF → 100 nF**, C4/C6 (10 µF bulk) **DNP** — schematic value `10uF DNF` + DNP flag (footprints kept — do not fit: τ = (R2 + R3)·(C3 + C4) ≈ 11 ms reads the level 10–40 % low at the default 10 ms VLOOP warm-up; a fitted C4 would need `CONFIG_WELLD_VLOOP_SETTLE_MS` ≥ ≈110 ms). Values only; no net change (netlist re-verified, 0 mismatches). | With 100 Ω, a shorted transducer or cable (SIG clamped by D9 at ≈7–8 V while VLOOP is on) pushed ≈40 mA through R3 into the D1 clamp diode and on into +3V3, which the HT7333 LDO cannot sink — the rail and the ESP32/ADS1115 would be back-driven for every 10–20 ms loop read. 1 kΩ cuts that to ≈3.5 mA, below the awake rail load. The shunt node is a current source into R2, so C3 sees R2 + R3: the new filter is τ = 1.1 kΩ × 100 nF = 110 µs (fc ≈ 1.45 kHz), settling to 0.01 % in ≈1 ms. The old one was (100 + 100) Ω × 11 µF = 2.2 ms (fc ≈ 72 Hz) and needed ≈20 ms — up to ≈1 % low at a 10 ms read. *(Corrected after the 2026-11-27 senior review: the first version of this note left out R2 and C4.)* C34 (10 nF across R2) adds only ≈1 µs. Accuracy cost: (R2 + R3) vs the ADS1115 input impedance (≈6 MΩ) ≈ 0.02 % gain — below the 0.1 % shunt. |
| 21 | **Loop current limiters + VLOOP 12 → 16 V (2026-11-27, user decision)** — per channel a two-transistor limiter between VLOOP and LOOP+: R52/R54 22 Ω sense, Q8/Q10 **BCP53-16 (SOT-223: 1=B, 2=C, 3=E, 4=C tab — confirmed for Nexperia and onsemi and in KiCad's BCP53 symbol; check the chosen vendor's datasheet at order time)** pass, Q9/Q11 MMBT5401 clamp, R53/R55 15 kΩ base drive; D17/D19 SS34 steer LOOP+ surges into VLOOP/D11 (D17 cathode on VLOOP, D19 on VLOOP_CH2 after SJ2 — so an open SJ2 still isolates J5); D18/D20 SMAJ18A clamp each LOOP+ terminal. New nets LIM_E_CH1/2, LIM_B_CH1/2, LOOP_PWR_CH1/2; J4.1/J5.1 move off VLOOP/VLOOP_CH2 onto LOOP_PWR_CH1/2. VLOOP raised to 15.88 V (R24 100 k → 75 k); D11 SMAJ13A → **SMAJ18A** (VWM must cover 16.7 V). Netlist re-verified: 421 pins / 81 nets / 0 mismatches. Limiter simulated in ngspice (`hardware/pcb/sim/loop_limiter.cir`). | A shorted transducer cable connected VLOOP straight to GND or to the shunt node: the MT3608B ran into its switch current limit, the cell supplied ≈3–4 A and the DW01A over-current trip cut the whole device off until a charger reconnected (with solar: back each morning, tripped again at the first reading). The limiter caps each channel at ≈0.52–0.71 V / 22 Ω ≈ 24–32 mA over −20…+85 °C (simulated with the MMBT5401 clamp: ≈29 mA at 25 °C; ≈27–35 mA with the original MMBT3906) (above full scale and NAMUR 21–23 mA alarms), so a short is just reported (> 21 mA) and the boost draws ≤ ≈0.45 A even with both channels shorted. It costs ≈0.5 V at 20 mA, which 12 V could not afford (a transducer got only ≈9.4 V at 20 mA at VLOOP −5 %): at 16 V it gets ≈12.6 V (100 Ω shunt, VLOOP −5 %; ≈12.2 V since #25 put R70/R71, 2 × 10 Ω, in the loop): 9–36 V types with margin; 12 V-minimum types only with ≤ ≈11 Ω of loop cable, and none at the 130 Ω maximum shunt. **Electrical gate:** (1) MT3608B FB divider recomputed (0.6 V × (1 + 1910/75) = 15.88 V), limiter base drive R53/R55 present; (2) nets documented below; (3) ratings at VLOOP max 16.7 V (≥ 20 % margin): C20/C22 25 V ✓ (20.0 V), D15/D17/D19 SS34 40 V ✓, Q8/Q10 VCEO 80 V ✓, Q9/Q11 VCEO 40 V ✓, R53/R55 0402 50 V ✓, D11/D18/D20 VWM 18 V ≥ 16.7 V ✓; L1 peak ≈0.48 A at 3.2 V in with both channels at 20 mA, ≈0.7 A with both channels in current limit and ≈0.8 A with −20 % L and 1.0 MHz — the (still unresolved, fab checklist) L1 part must have **Isat ≥ 1 A**; C43 sits on the SW node, which now swings to ≈17 V — **marked DNF** (U8 pin 6 is NC, confirmed; its LCSC C14663 was also an 0603 part on an 0402 footprint); (4) n/a; (5) n/a. Surges (senior-review ngspice, ±1–2 kV / 42 Ω): positive shared by D18/D20 and D11, LOOP+ peaks 27–33 V, PNP E–B reverse ≤ ≈1.1 V (V_EBO 5 V); negative forward-clamped by D18/D20 at −2.9…−4.6 V. **Pass-transistor package corrected after review**: the first draw used an SOT-89 BCX53 with 1=B, whose pinout is vendor-dependent (Nexperia's SOT-89 BCX53 is 1=E, 2=C, 3=B — the board would never have powered a transducer); the BCP5x SOT-223 order is the common one (Nexperia and onsemi confirmed). Surge figures assume **SJ2 bridged**: with SJ2 open D20 takes a J5 surge alone (≈2 kW at 2 kV, beyond an SMAJ), so leave J5 LOOP+ unconnected when SJ2 is open. |
| 22 | **Pre-layout data pass (2026-11-28)** — no net or value change. U6: custom ESP32-C6-MINI-1U symbol replaced by Espressif's official `ESP32-C6-MINI-1/U` (copied into `welld.kicad_sym` as `ESP32-C6-MINI-1U`; footprint vendored as `WellD:ESP32-C6-MINI-1U`); mcu sheet wiring regenerated. J13: B-row pads wired (B6/B7 data, A9/B4/B9 VBUS, A12/B1/B12 GND, shell SH → GND) as hidden pins stacked on the A-row pins; SBU A8/B8 are no-connect pins. Q2/Q4/Q7: `welld:AO3400A` (G=1, S=2, D=3). U1 HT7333-A: SOT-89-3 (GND=1, VIN=2 = tab, VOUT=3). Footprints fixed to names that exist in KiCad 10 (L4 `L_Bourns_SRN6045TA`, U12 `SOIC-8-1EP_..._EP2.41x3.3mm`); J4–J7/J12 → Phoenix MC 1,5 G headers; SW1/SW2 → C&K KSC6xxJ; SJ2–SJ5 → bridged variants; GDT1/GDT2 → drawn `WellD:GDT_Littelfuse_GTCS23`. LCSC numbers re-verified against LCSC's catalogue. Machine checks: `netlist_check.py` 447 pins / 81 nets / 0 mismatches; `footprint_check.py` 163 symbols, every pin has its pad. **Electrical gate** (inline): no net or value changed, so companion passives, ratings, charger setpoints and pull-ups carry over from #21; the re-mapped pins were checked separately — every U6 GPIO net against the firmware's Kconfig GPIO defaults (8/8 match) and U1 VIN/VOUT against the HT73xx-A SOT-89 pin table. | The custom U6 symbol's pin numbers did not match the module's pads (3V3 would have landed on a GND pad); with only the A-row USB-C pads wired, USB data worked in one plug orientation only; `Device:Q_NMOS` numbers its pins D/G/S, which match no SOT-23 pad; LCSC only stocks the genuine Holtek HT7333-A in SOT-89; two footprint names did not exist; several LCSC fields pointed at unrelated parts (pin headers, a 10 kV diode). |
| 23 | **On-module antenna + sourcing (2026-12-01, user decision)** — U6 becomes the **ESP32-C6-MINI-1-H4** (PCB antenna) on KiCad's `RF_Module:ESP32-C6-MINI-1` footprint, whose courtyard carries the 15 mm antenna keep-out; the MINI-1U fits the same pads for an external-antenna build (bulkhead pigtail through the case). **J3 (SMA edge connector) deleted** — one GND pin and one no-connect fewer. Q6 FS8205A → **HXY 8205A** (same TSSOP-8 pinout, in stock). Netlist re-verified: 445 pins / 81 nets / 7 no-connect markers / 0 mismatches; `footprint_check.py`: 162 symbols OK. | The drawn RF path could not work: the pigtail's SMA plug would have occupied J3, the only port for the antenna. The user chose the on-module antenna, with a hole in the case for an external antenna where needed. The Fortune FS8205A had no stock at LCSC. |
| 24 | **Original-plan restoration (2026-12-02, user decision)** — five items of the first design brought back. **(1) Charger interlock:** solar charging disables the USB charger — /CHRG_SOLAR low turns on Q12 (AO3407A, source on +3V3), which drives CHG_INH high (R56 100 k pull-down) and turns on Q13 (AO3400A), pulling TP4056 CE (new net USB_CE, R57 10 k pull-up to VUSB) low. Done in hardware rather than on GPIO4 as first planned: the firmware sleeps > 99 % of the time, and with a flat cell (+3V3 absent) Q12 cannot turn on, so USB charging always works. **(2) USB charge current:** R65 1.2 k → **2 k** (≈580 mA, datasheet table). **(3) Solar charge current:** R19 0.1 Ω → **0.24 Ω** (I_CH = 120 mV / 0.24 Ω = **500 mA**). **(4) 3.3 V LDO:** HT7333-A → **RT9080-33GJ5** (TSOT-23-5, 2 µA Iq, **600 mA** — the 802.15.4 TX peak is up to ≈305 mA at full power, beyond both the HT7333-A's 250 mA and the TPS7A0533's 200 mA from the original brief); EN tied to VIN. **(5) Fuel gauge:** **U10 MAX17048** (TDFN-8 2×2) on the shared I²C bus (0x36), VDD/CELL on VBAT with C37 100 nF, CTG/QSTRT/EP to GND, ALRT unused; the firmware reads its VCELL and SOC (EP8) and keeps the AIN2 divider as the fallback. Netlist: 467 pins / 83 nets / 8 no-connect markers / 0 mismatches; `footprint_check.py`: 168 symbols OK. | The user asked to restore the original plan's charger interlock, charge currents, ultra-low-Iq regulator and fuel gauge after the 2026-12-01 review found them dropped. The 500/580 mA currents also halve the TP4056's dissipation and remove the ≈2.2 A worst-case co-charge. |
| 25 | **Field-hardening pass (2026-12-06, user decision)** — **(1) Solar hot-charge cutoff:** the spare LM2903 half (U14 B) now stops solar charging above **+44.2 °C** (releases at +41.5 °C): IN2− = NTC_T (the same cell NTC as the cold cutoff), IN2+ = NTC_HOT (R67 100 k / R68 15 k from VSOLAR, R69 1 M hysteresis from OUT2), OUT2 = NTC_HOT_OUT (R66 100 k pull-up) → **Q15 AO3400A** clamps MPPT_REF in parallel with Q7 — solar now charges only inside +2…+44 °C, matching the USB path's +8…+44 °C. **(2) Coordinated surge stage, fitted:** GDT1/GDT2 become **3-electrode 90 V TDK T83-A90X** (10 kA 8/20 µs, LCSC C2760379) from both field lines to a new **EARTH** net, and a **10 Ω pulse-proof series resistor** (Vishay CRCW1206-HP, R70–R73) now sits between each field terminal and its TVS — before this the 2-pole DNF GDTs sat directly across the TVS and could never reach spark-over. **(3) Earth terminal:** H5 = plated M4 lug pad (bond to the well casing), bonded to GND through **R74 0 Ω** (remove it to float the board). **(4)** every bulk MLCC is X7R (C17/C22 → 10 µF 50 V 1206, C20 → 22 µF 25 V 1210). | Outdoor longevity: a hot box in the sun must not charge the cell above 45 °C; induced lightning surges on the well cable are the main way the board gets damaged; X5R parts are only rated to +85 °C **(3) DS18B20 probe cable (5 m down the well):** GDT3 (same TDK tube) from J6 VCC/DQ to EARTH; R28 becomes a 100 Ω pulse-proof 1206 fed straight from +3V3 (C7 removed — it sat on the unprotected field node); new **R75 220 Ω** pulse-proof in DQ so D12 (2.5 A 8/20 µs) sees ≤ 2.7 A before the tube fires. |
| 26 | **Limiter sense R52/R54 22 Ω → 20 Ω (2026-12-11, user decision)** — value change only (same 0603 footprint, PCBWay BOM UNI-ROYAL 0603WAF200JT5E, C22950, Basic). Re-simulated with the fitted MMBT5401 clamp (`sim/loop_limiter.cir`): short-circuit limit ≈26–36 mA over −20…+85 °C (35.5 / 31.6 / 28.4 / 27.5 / 26.1 mA at −20 / 25 / 60 / 70 / 85 °C), drop at 20 mA 0.46 V (was 0.50 V), pass dissipation into a dead short 0.38–0.57 W (SOT-223 on ≈1 cm² copper, ≤ 15 ms by default), R52/R54 ≈25 mW at the limit. **Electrical gate:** (1) n/a; (2) no net change; (3) shunt voltage in a LOOP+→SIG short ≤ 3.56 V at −20 °C, inside the ADS1115's VDD + 0.3 V input limit, R3/R5 1 kΩ limit anything beyond; L1 peak ≈0.9 A with both loops in current limit (Isat ≈2 A, ≥ 1 A required); boost draw ≤ ≈0.5 A with both channels shorted; (4)/(5) n/a. | With 22 Ω and the MMBT5401's lower V_BE the limit fell to ≈25 mA at 70 °C and 23.7 mA at 85 °C — below the firmware's 25 mA early-cut threshold (used with a raised `CONFIG_WELLD_VLOOP_SETTLE_MS`), so a hot short was held at the limit for the whole warm-up instead of being switched off after 10 ms. 20 Ω keeps the limit above 25 mA at every temperature (≈1 mA margin at 85 °C — confirm on the bench) and still well above full scale and NAMUR alarm currents. |
| 27 | **Pre-production review (2026-12-11)** — three part/copper changes, no net change, no footprint change. **(1) D13 SMAJ5.0A → SMAJ5.0CA-TR (ST, C123776, bidirectional).** D13 sits directly across the holder (VBAT_RAW–GND), ahead of D5. With a cell inserted backwards a unidirectional part is forward-biased: BATT_N is then the positive terminal, the DW01A is reverse-fed through R_DW1 (its pins sit within a diode drop of BATT_N), the 8205A's discharge FET conducts through its body diode and its charge FET is turned on as a source follower (gate near BATT_N, source = GND pulled toward cell− by D13), so the cell is shorted through Q6 and D13 at several amps — D5 never sees it. A bidirectional part stands off 5 V both ways; the only reverse current left is ≈30 mA through R_DW1 (≈90 mW in a 0402 — a fault condition, remove the cell). The ST part is kept for its ≤ 20 µA leakage at 5 V. **(2) D5 and Q3 AO3407A → AO3401A (AOS, C15127, Basic)** — logic-level P-FET for the two battery-current switches driven with V_GS = −VBAT (see `bom_footprints.md`, alternatives table). Q5, Q12, Q14 unchanged. **(3) J6/J7 terminal → GDT3/GDT4 traces 0.5 → 1.0 mm**, as on J4/J5 (the section that carries the tube's surge current before the series resistors). **Electrical gate:** (1) n/a; (2) no net change (netlist identical apart from the three values); (3) AO3401A 30 V V_DS / ±12 V V_GS vs VBAT ≤ 4.2 V and D13's ≤ 9.2 V clamp; SMAJ5.0CA 5 V standoff vs 4.2 V; (4) n/a; (5) n/a. **Also recorded:** the sleep budget gains the reverse leakage of the two solar-stage Schottkys that sit at VBAT in the dark (D21 to GND, D16 through Q14's body diode) — see the solar section and `fab_checklist.md` check 5 |
| 28 | **Solar cold limit R_NT3 100 k → 82 k (2026-12-25)** — value change only (same 0402 footprint, UNI-ROYAL 0402WGF8202TCE, C4142, 1 %). Solar charging now stops at **+4.3 °C** falling and restarts at **+7.2 °C** rising (worst case +2.9…+5.8 / +5.9…+8.6 °C); the hot limits don't move. **Also:** the loose antenna pigtail SHIP3 becomes an IPEX 3 (W.FL / MHF3) → SMA-female bulkhead cable (kinghelm KH-IPEX3-SMA-RG081-150mm, C709347); the module's socket is third generation, so the U.FL / IPEX 1 cable on the list could not be plugged in. **Electrical gate:** (1) n/a; (2) no net change (netlist identical apart from the one value); (3) NTC_REF moves from 0.50 to 0.45·VSOLAR, further inside the LM2903's common-mode range; (4)/(5) n/a. | With 100 k the documented +2 °C was wrong: R63 loads RT2 while charging, which put the real trip at about 0 °C (−1.4 °C at the tolerance limits), so a cell could be charged below freezing and permanently damaged. |
| 29 | **EARTH bus 1.5 → 3 mm (2026-12-25)** — copper width only, on the B.Cu track that joins the four GDT centre pins to H5; no part, net or footprint change. The layout rule asked for ≥ 2 mm and the board had 1.5 mm; 3 mm is the widest that passes DRC without moving parts. Rough fusing estimate for a 20 µs surge: ≈3.4 → ≈7 kA (the tubes are rated 10 kA). `placement_constraints.md` now also describes the as-laid-out positions of C23, C24, C37, D8, D14 and C21, which were reviewed and left where they are. **Electrical gate:** (1)–(5) n/a, no schematic change |
| 30 | **Part quality review (2026-12-25)** — part and value changes only; no net, footprint or copper change. The first boards are a small, long-life run, so the cost-downs that gave up quality are undone and three parts LCSC had run out of are replaced. D16/D21 SS34 → **STPS1L40A** (ST, low leakage); D6/D15/D17/D19 SS34 → **MBRA340T3G** (onsemi); Q6 8205A → **AO8810** (AOS); F2 2.5 A → **1.5 A hold** (Bourns MF-MSMF150/24X-2); D8/D14 → ST; Q9/Q11 → onsemi; RT1/RT2 → Nanjing Shiheng; FB1, the 10 µF 0805s and C8 → Murata; D4/D7 → Lite-On; J4–J7/J12 and their plugs → Phoenix Contact. Full table and the parts kept: `bom_footprints.md`, *Quality review*. **Electrical gate:** (1) companion parts unchanged; (2) no net change; (3) MBRA340T3G and STPS1L40A 40 V vs 16.7 V VLOOP and the 17 V solar clamp ✓, STPS1L40A 1 A vs the 0.5 A solar charge ✓, AO8810 20 V V_DS and ±8 V V_GS vs ≤ 4.2 V ✓, F2 24 V vs 5 V and 1.00 A hold at 60 °C vs 0.58 A ✓; (4)/(5) n/a. | D16 and D21 stay two different parts from D17/D19 on purpose: the first pair needs low leakage, the second a 3 A die, so that ≈45 A of surge doesn't lift LOOP+ far above VLOOP. |
| 31 | **C20 not fitted (2026-12-26)** — C20 (22 µF on VLOOP) gets the DNP flag and the value `22uF 25V DNF`; the footprint stays. No net, copper or Gerber change. At every reading Q3 joins VBAT to the empty VLOOP capacitors through L1 and D15, a path the MT3608B cannot limit. In simulation the 32 µF of C20 + C22 pulled +3V3 to 2.36 V on a 3.4 V cell with 0.25 Ω (worn or very cold), below the ESP32-C6's 2.51 V brownout level, so the device could restart at every reading. With C22 alone the lowest value is 2.93 V. That still rests on the MT3608B's own soft-start, whose time the datasheet doesn't give: #32 removes that dependence. **Electrical gate:** (1) C22 (10 µF 50 V X7R, ≈7 µF at 16 V) stays as the output capacitor; ripple and stability are bench check 8; (2) no net change; (3) C22 50 V vs 16.7 V and a 28.5 V simulated surge peak ✓ (C20 was a 25 V part); (4)/(5) n/a. | Found by simulating the whole board before the first order; the earlier reviews had accepted the inrush for its effect on L1 only. |
| 32 | **Soft start for the 16 V supply, and a safe SJ1 (2026-12-26)** — new Q16 (AO3401A), R78 (3.3 Ω 1206 pulse-proof), R79 (150 kΩ), C47 (220 nF), R80 (30 kΩ). *R78 and R79, and the figures that follow from them here and in #33, are superseded by #34.* Q4 now drives **LOOP_ON_N**: Q16 turns on at once and charges C22 from VBAT through R78 and L1 (**LOOP_PRE**), while R79/C47 hold back Q3's gate (**Q3_GATE**), so Q3 shorts out Q16 + R78 later: typically after 8–11 ms, 3–19 ms over all parts and cells. R29 moves from Q3_GATE to LOOP_ON_N. R80 sits between SJ1 pad B (**SJ1_FEED**) and VBAT. **Simulation** (cell with 0.25 Ω, no soft-start in the MT3608B): lowest +3V3 at 3.4 V 2.31 → 3.04 V, at 3.2 V 2.31 → 2.85 V; two independent models agree within 0.05 V. Over 60 random part sets for each cell and load, the lowest value is 2.69 V (3.2 V cell, both sensor cables shorted). VLOOP is up in 3 ms with one loop, 19 ms at worst with two (all with C22 alone; #33 has the figures with C20). **Never pulse VBOOST_EN to soften the start:** with this circuit it closes Q3 before C22 is charged, and the dip comes back (2.4 V simulated). **Electrical gate:** (1) R29 still pulls LOOP_ON_N up, so both P-FETs are off in sleep; (2) new nets LOOP_ON_N, LOOP_PRE, SJ1_FEED; (3) R78 0.75 W: 5 W at the first instant, 7 mJ a start normally and 25 mJ over 25 ms with both cables shorted; Vishay's curve for repeated pulses (document 20043, 1206) allows about 27 W for 1 ms, 8 W for 10 ms and 5 W for 30 ms ✓; C47 16 V vs 4.2 V ✓; (4)/(5) n/a. | #31 relied on an undocumented soft-start time or on firmware. A bridged SJ1 put up to 4.2 V on GPIO5 (limit 3.6 V); with R80 and R27 it gets 3.23 V at a full cell. |
| 33 | **USB plug-in spike damped, C20 fitted again (2026-12-26)** — **(1)** new R81 (0.47 Ω 1206, 0.33 W) in series between F2 pin 2 (new net **VUSB_F**) and VUSB. A live cable's inductance rings with the empty C27 and C28; in simulation VUSB peaked above 9 V with a long cable, over the TP4056's 8 V absolute maximum. With R81 the peak is 5.7 V with 5.5 V at the plug (`sim/usb_plugin.py`; a second model with other cables gives 6.3 V at worst). R64 stays on VUSB, behind R81, so the charge current's 0.27 V drop doesn't move the TP4056's temperature window. **(2)** C20 is fitted again, as **10 µF 50 V X7R 1210** (was 22 µF 25 V, then left off in #31). C22 alone gives about 7 µF at 16 V, and the MT3608B datasheet recommends 22 µF; with C20 it is about 14 µF. #32 now limits the surge, so C20 no longer pulls the battery down: see the lowest +3V3 below. **Simulation with C20 fitted** (very worn cell, 0.28 Ω with its contacts, no soft-start in the MT3608B): lowest +3V3 with one loop 3.03 V at 3.4 V and 2.86 V at 3.25 V, even if Q3 closes as early as its parts allow; 2.71 V with both sensor cables shorted. In a separate model, 600 random boards from −20 to +50 °C stay at 2.86 V or higher. These need R79 = 150 kΩ: with the 100 kΩ first drawn, an early Q3 gave 2.71 V. VLOOP is up in 4–8 ms with one loop, 26 ms at worst with two and 31 ms with both cables shorted, so the firmware waits 40 ms. **Don't switch the supply off and on again within 150 ms:** Q3's gate is still charged, the start resistor is skipped, and the rail drops to 2.43 V. **Electrical gate:** (1) n/a; (2) new net VUSB_F, no net renamed; (3) R81 0.16 W at the 0.58 A charge ✓ (rated 0.33 W at 70 °C), VCC 4.67 V while charging from 5.0 V, above the TP4056's 4.5 V; C20 50 V vs 16.7 V ✓; (4)/(5) n/a. | Found by the second simulation of the whole board. Both changes went in with #32's copper change, before the first order. |
| 34 | **R78 3.3 Ω → 2.2 Ω, R79 150 kΩ → 330 kΩ (2026-12-26)** — value changes only, same footprints: no net, copper or Gerber change. The MT3608B datasheet gives its maximum duty as 90 % **minimum**, with no typical or maximum, and #32 and #33 were simulated at about 91 %. A higher duty turns more of the current through R78 into heat and less into charge, so VLOOP can still be low when Q3 closes and the surge comes back. A lower R78 charges the rail in time and a slower Q3 waits for it. The values are chosen for the standard build, **the pressure transducer on J4** (user decision: the second loop and the other sensors are options). **Simulation** (two independent ngspice models, one loop, no soft-start in the MT3608B, worn 3.2 V cell of 0.25 Ω, true 95 % duty): lowest +3V3 2.71 V, also with the sensor cable shorted and with Q3 as early as its parts allow; 2.61 V with a 0.35 Ω cell at 96.5 %. In a faster model checked against those, the old values gave 2.54 V, and 2.40 V with the 0.35 Ω cell, under the ESP32-C6's 2.51 V restart level; 60 random boards with the new values stay at 2.71 V or higher. **Cost:** the first surge is larger, so at 91 % the lowest +3V3 is 2.73 V instead of 2.85 V. VLOOP is up in 2–8 ms, before Q3 closes 7–45 ms after Q16 (typically 19–23 ms). **Keep the supply off for 250 ms before switching it on again** (was 150 ms). **With the optional second loop there is less margin** (faster model): at 95 % the lowest is 2.53 V at 3.2 V and 2.76 V at 3.4 V, and VLOOP can need more than 40 ms, so set `CONFIG_WELLD_BATT_EMPTY_MV` to 3400 and `CONFIG_WELLD_VLOOP_SETTLE_MS` to 60 or more there (the local config template has 500); both cables shorted at 95 % can still restart the processor below a ≈3.5 V cell. The chip's real maximum duty is unknown: bench check 16 measures it. **Electrical gate:** (1)/(2) n/a; (3) R78 0.75 W: 6 W at the first instant with a full cell, 8–24 mJ a start and 34 mJ with the cable shorted, within Vishay's repeated-pulse curve (27 W for 1 ms, 8 W for 10 ms, 5 W for 30 ms) ✓; two sensors with both cables shorted at 95 % and a late Q3 reach 173 mJ over 32 ms, slightly over it; Q16 ≤ 2 A ✓; (4)/(5) n/a. | Found by comparing two independent simulations of the start-up. Before the first order. |
| 35 | **U9 pads 0.35 → 0.30 mm (2026-12-30)** — footprint change only: the gap between pads goes from 0.15 to 0.20 mm, so PCBWay can print solder mask there. No net, value or track change. |
| 36 | **CN3791 wired as its datasheet asks (2026-12-30)** — **(1)** U7 pin 4 (/DONE, unused) goes to GND; it was open. The datasheet says to ground unused status outputs. The symbol is now `welld:CN3791_SSOP10_DONE_GND`: same pins and drawing, with /DONE typed passive, because ERC reports an open-collector pin on a net that carries a power flag. **(2)** The BAT sense line now runs beside the CSP line to R19 pad 2. It used to drop straight into the VBAT plane next to U7, so the reading included the plane's own voltage drop. Its two vias pass through that plane without touching it (rule "CN3791 BAT sense vias off the VBAT plane" in `welld.kicad_dru`). No part or value change. |

---

## Net Inventory

| Net name | Voltage | Description |
|----------|---------|-------------|
| GND | 0V | Ground plane |
| +3V3 | 3.3V | Main logic rail (U1 RT9080-33GJ5 LDO output) |
| VBAT | 3.0–4.2V | Battery rail after the D5 reverse-polarity switch (single 18650 cell) |
| VBAT_RAW | 3.0–4.2V | Cell positive before D5 (BT1 +, D13, D5 drain, R_DW1 feed) |
| BATT_N | ≈0V | Cell negative (BT1 −) — **not** system GND: joined to GND through the Q6 protection FETs |
| DW_VCC | 3.0–4.2V | DW01A supply (R_DW1/C38 filtered from cell+) |
| DW_OD / DW_OC | gate drive | DW01A discharge/charge FET gate outputs → Q6 G1/G2 |
| DW_CS | ≈0V | DW01A current-sense input (R58 to system GND) |
| DW_D | ≈0V | Q6 common-drain node (D1+D2 tied) |
| VUSB | 5V | Charger supply: USB-C VBUS after F2 and R81 |
| VUSB_F | 5V | Between F2 and R81 (0.47 Ω, #33) |
| VUSB_IN | 5V | USB-C VBUS raw (J13 VBUS pins, before F2) |
| VSOLAR | ≤10V (Voc) | Solar input after D6 diode = CN3791 VCC node (6 V-nominal panel) |
| VSOLAR_IN | ≤10V (Voc) | Solar panel raw (J12 terminal, before D6) |
| VLOOP | 16V ±5% (15.88 V nominal) | Boost output (MT3608B + D15), loop power — feeds the per-channel limiters (#21); 12 V until 2026-11-27 |
| VLOOP_SW | switching | MT3608B SW node (L1 / D15 anode) |
| VLOOP_L | 3.0–4.2V gated | Q3 drain → L1 input (boost disconnect branch) |
| +3V3_ADS | 3.3V filtered | ADS1115 VDD (after FB1 ferrite bead) |
| MT_FB | 0.6V | MT3608B feedback divider mid-point (R23/R24) |
| MPPT_REF | 1.205V | CN3791 MPPT (6) divider mid-point (R20/R21 = 316k/100k → V_MP ≈ 5.0 V; ✅ 1.205 V ref datasheet-verified) |
| SOLAR_SW | switching | Q14 drain → D16 anode (external P-FET buck — the CN3791 is a **controller**, verified 2026-07-19) |
| SOLAR_FW | switching | Freewheel node: D16 cathode / D21 cathode / L4 in |
| CN_DRV | gate drive | U7 DRV (10) → Q14 gate; R62 300 k gate–source pull-off |
| CN_CS | 3.0–4.2V | Current-sense node: L4 out / R19 (R_CS 0.24 Ω) / U7 CSP (8); ✅ I_CH = 120 mV/R_CS verified → 500 mA |
| CN_VG | analog | U7 VG (1) gate-driver regulator — C40 100 nF to **VCC** (✅ datasheet-verified) |
| CN_COM / COM_RC | analog | U7 COM (5) loop compensation: 220 nF + 120 Ω series to GND (✅ datasheet values) |
| NTC_T | 0–0.5·VSOLAR | Cold-cutoff temperature node: R_NT1 (30 k) / RT2 (10 k B3950) divider → U14 IN1+ (ratiometric — threshold independent of panel voltage) |
| NTC_REF | 0.45·VSOLAR | Cold-cutoff reference node: R_NT2/R_NT3 (100 k/82 k, #28) → U14 IN1− |
| NTC_OUT | 0/VSOLAR | U14 OUT1 (o.c., R59 100 k) → Q7 gate; R63 330 k back to NTC_T gives ≈3 °C hysteresis |
| NTC_HOT | ≈0.13·VSOLAR | Hot-cutoff reference: R67 100 k / R68 15 k from VSOLAR → U14 IN2+; R69 1 M from NTC_HOT_OUT (≈2.7 °C hysteresis) (#25) |
| NTC_HOT_OUT | 0/VSOLAR | U14 OUT2 (o.c., R66 100 k pull-up) → Q15 gate — high (Q15 on) above +44.2 °C (#25) |
| ADS_DRDY | signal | ADS1115 ALERT/RDY open-drain → GPIO22 (R61 pull-up); moved off GPIO12 = USB D− |
| I2C_SDA | signal | I²C SDA → **GPIO18** (R9 pull-up) — moved off GPIO10 (not bonded on MINI-1, 2026-07-21) |
| I2C_SCL | signal | I²C SCL → **GPIO19** (R10 pull-up) — moved off GPIO11 |
| ADC_CH0 | 0–2.0V | ADS1115 AIN0 (CH1 4-20mA after protection chain) |
| ADC_CH1 | 0–2.0V | ADS1115 AIN1 (CH2 4-20mA after protection chain) |
| ADC_CH2 | 0–2.1V | ADS1115 AIN2 (battery divider mid-point, ÷2) — firmware must use the ±4.096 V PGA range |
| VBAT_SW | 3.0–4.2V gated | Q5 drain → R7 top (battery divider, gated) |
| Q3_GATE / Q5_GATE | analog | P-FET gate nodes (level-shifted from GPIO5 / GPIO15) |
| 1WIRE | signal | DS18B20 data → GPIO7 (R6 pull-up) |
| LOOP_TERM_CH1/2 | signal | 4-20mA SIG inputs (shunt top) — from J4.2/J5.2 through R71/R73 10 Ω (#25) |
| LOOP_PWR_CH1/2 | ≈ VLOOP − 0.5 V at 20 mA | Current-limited LOOP+ — limiter output (#21), to J4.1/J5.1 through R70/R72 10 Ω (#25) |
| FIELD_PWR_CH1/2, FIELD_SIG_CH1/2 | field side | J4/J5 LOOP+ and SIG terminals: GDT1/GDT2 to EARTH, then the 10 Ω surge resistors R70–R73 (#25) |
| FIELD_1W_VCC, FIELD_1W_DQ | field side | J6 VCC / DATA terminals: GDT3 to EARTH; VCC fed by R28 100 Ω from +3V3, DQ through R75 220 Ω to 1WIRE_TERM (#25) |
| FIELD_SPARE_VCC, FIELD_SPARE_SIG | field side | J7 spare-terminal supply / signal: GDT4 to EARTH; supply fed by R76 100 Ω from +3V3, signal through R77 220 Ω to GPIO3 (#25) |
| EARTH | earth | GDT1–GDT4 centre electrodes, H5 M4 earth lug (bond to a steel well casing; empty on a dug well), R74 0 Ω to GND (#25) |
| LIM_E_CH1/2, LIM_B_CH1/2 | analog | Limiter sense node (R52/R54 low side = pass emitter = clamp base) and pass-transistor base node (#21) |
| SHUNT_IN_1/2, SHUNT_OUT_1/2 | analog | Shunt chain intermediate nets (see ADC_CH0/1) |
| /CHRG_SOLAR | signal | CN3791 /CHRG (open-drain, active-low) → GPIO6, R25 pull-up |
| /CHRG_USB | signal | TP4056 /CHRG (open-drain, LOW = charging) → R38 pull-up → TP15 only |
| USB_CE | 0/VUSB | TP4056 CE (8): R57 10 k pull-up to VUSB, pulled low by Q13 while solar is charging (charger interlock, #24); **GPIO4 stays spare** |
| CHG_INH | 0/3.3V | Interlock gate node: Q12 drain (+3V3 when /CHRG_SOLAR is low) → Q13 gate; R56 100 k pull-down (#24) |
| USB_PROG | analog | TP4056 PROG pin → R65 2 kΩ → GND (≈580 mA per the REV 2.4 datasheet table) |
| USB_NTC | analog | TP4056 TEMP pin: R64 5.6k from VUSB, RT1 10k NTC to GND (✅ computed window **+8…+44 °C**) |
| BATT_DIV_EN | signal | GPIO15 → Q2 gate (HIGH enables battery divider via Q5) |
| VBOOST_EN | signal | GPIO5 → MT3608B EN + Q4 gate (HIGH = 16 V loop on); R27 pull-down |
| GPIO14_LED | signal | Status LED (GPIO14 → R14 → D4 → SJ3 → GND) |
| FACTORY_RESET | signal | GPIO23 → TP13 pad (hold LOW at boot = NVS + Zigbee network erase, re-pair with permit-join); moved off GPIO13 = USB D+ |
| UART_TX / UART_RX | signal | Debug UART GPIO16/GPIO17 → SJ4/SJ5 → J10 |
| EN | signal | ESP32-C6 EN (R15 pull-up, C36, SW1, J10) |
| BOOT | signal | ESP32-C6 GPIO9 (R12 pull-up, SW2, J10) |

---

## Net-by-Net Pin Connections

### GND

| Component | Pin | Note |
|-----------|-----|------|
| U1 RT9080 | GND (2) | LDO GND |
| U7 CN3791 | GND (2) | Solar charger GND |
| U8 MT3608B | GND | Boost GND |
| U9 ADS1115 | GND **and ADDR** | ADDR→GND sets I²C address 0x48 |
| U6 ESP32-C6-MINI-1 | GND (all) | Module GND + thermal pad |
| U11 USBLC6-2SC6 | GND | USB ESD clamp |
| U12 TP4056 | GND (3) + EPAD | Charger GND + thermal pad (needs copper pour — 580 mA linear charge dissipates ≈0.8 W at mid-charge; thermal regulation folds back) |
| R65 | pin 2 | TP4056 PROG resistor low side (2 kΩ → ≈580 mA) |
| Q13 AO3400A | S (2) | Charger-interlock pull-down source (#24) |
| R56 | pin 2 | CHG_INH pull-down (#24) |
| U10 MAX17048 | GND (4), CTG (1), QSTRT (6), EP (9) | Fuel-gauge ground; CTG and QSTRT to GND per the datasheet (#24) |
| C37 | pin 2 | MAX17048 VDD bypass |
| RT1 | pin 2 | TP4056 TEMP (pin 1) NTC low side |
| D21 | anode | CN3791 catch Schottky (cathode → SOLAR_SW) |
| D1, D12 PRTR5V0U2X | GND | Rail clamps |
| C44, C45, C46 | pin 2 | U11 VBUS / D1 VCC / D12 VCC bypass (2026-12-06 pre-production review) |
| R24 | pin 2 | MT3608B FB divider low side |
| R21 | pin 2 | MPPT divider low side |
| R26 | pin 2 | Q2 gate pull-down |
| R27 | pin 2 | VBOOST_EN pull-down |
| R31 | pin 2 | D5 gate pull-down (turns load switch ON) |
| R8 | pin 2 | Battery divider low side (direct to GND — Q2 no longer in this leg) |
| R50, R51 | pin 2 | USB-C CC pull-downs |
| C8 | pin 2 | 1 nF across R8 |
| C9, C10, C16 | pin 2 | U1 VIN decoupling |
| C11, C12, C41 | pin 2 | +3V3 output decoupling |
| C17, C21 | pin 2 | CN3791 VIN filters |
| C18 | pin 2 | CN3791 BAT cap |
| C19 | pin 2 | MT3608B VIN bypass |
| C20, C22 | pin 2 | VLOOP output caps |
| C23, C24 | pin 2 | ADS1115 VDD decoupling (+3V3_ADS side) |
| C13 | pin 2 | ESP32-C6 VCC3V3 decoupling (100 nF; with C15 = Espressif's 10 µF + 100 nF reference) |
| C15 | pin 2 | ESP32-C6 bulk |
| C36 | pin 2 | ESP32 EN reset-delay cap |
| C27, C28 | pin 2 | VUSB filters |
| C29 | pin 2 | TP4056 BAT-side bypass |
| C3–C6, C34, C35 | pin 2 | 4-20mA filter/bypass caps |
| R2, R4 | pin 2 (shunt low side) | 4-20mA shunt return |
| R53, R55 | pin 2 | Loop-limiter base drive (#21) |
| D18, D20 SMAJ18A | anode (pin 2) | LOOP+ terminal clamps (#21) |
| D9, D10, D11 | anode (pin 2) | Unidirectional TVS (SMAJ5.0A, D11 SMAJ18A); pin 1 = cathode on the protected net (D_SMA pad 1 = band) |
| D13 | pin 2 | Bidirectional SMAJ5.0CA across the cell (#27) |
| D8, D14 | pin 2 | Bidirectional SMAJ10CA on the solar input |
| Q2 | S | AO3400A source |
| Q6 AO8810 | S2 (6,7) | Protection pair system-GND (P−) side |
| R58 | pin 2 | DW01A CS sense return |
| R60 | pin 2 | CN3791 COM compensation network low side |
| RT2 | pin 2 | Cold-cutoff NTC low side (revived 2026-07-19 for the LM2903 cutoff — no longer on a charger TEMP pin) |
| R_NT3 | pin 2 | Cold-cutoff reference divider low side |
| U14 LM2903 | GND (4) | Comparator ground (both halves are used since #25: IN2+ is NTC_HOT, not GND) |
| C39 | pin 2 | U14 supply bypass |
| Q7 | S | MPPT clamp N-FET source |
| R74 (0 Ω 1206) | pin 1 | GND–EARTH bond (fitted; pin 2 on EARTH) — remove to float the board (#25) |
| R68, Q15 | pin 2 / S | Hot-cutoff reference low side / hot MPPT clamp source (#25) |
| SW1 | pin 2 | Reset to GND |
| SW2 | pin 2 | Boot to GND |
| D4 | cathode via SJ3 | Status LED return |
| J4, J5 | pin 3 | Loop GND return |
| J6 | pin 3 | DS18B20 GND |
| J7 | pin 3 | Spare GND |
| J8 | GND pin | I²C header |
| J9 | GND pin | GPIO header |
| J10 | GND pin | Programming header |
| J12 | SOLAR− | Solar return |
| J13 | GND (A1/B1 etc.) | USB-C shield/GND |
| TP4 | pad | GND test point |

### +3V3

| Component | Pin | Note |
|-----------|-----|------|
| U1 RT9080 | VOUT (5) | LDO output — no inductor, no FB divider; EN tied to VIN (always on) |
| C41, C11, C12 | pin 1 | Output caps at U1 VOUT |
| FB1 | pin 1 | Ferrite feed to +3V3_ADS |
| R9, R10 | pin 1 | I²C pull-ups |
| R61 | pin 1 | ADS_DRDY pull-up |
| R25 | pin 1 | /CHRG_SOLAR pull-up |
| R38 | pin 1 | /CHRG_USB pull-up (to TP15) |
| R6 | pin 1 | 1-Wire pull-up |
| R28 (100 Ω 1206 pulse-proof) | pin 1 | Feed to J6 VCC (FIELD_1W_VCC) — also the probe cable's surge-coordination resistor (#25) |
| R12, R13 | pin 1 | BOOT / GPIO8 strapping pull-ups |
| R15 | pin 1 | ESP32 EN pull-up |
| R22 | pin 1 | Solar-charge LED feed (DNF) |
| U6 ESP32-C6-MINI-1 | 3V3 (all) | Module supply |
| C13, C15 | pin 1 | Module decoupling/bulk |
| J7 | pin 1 | Spare sensor supply |
| J8, J9, J10 | 3V3 pin | Headers |
| D1 PRTR5V0U2X | VCC | ADC clamp rail |
| D12 PRTR5V0U2X | VCC | 1-Wire clamp rail |
| C45, C46 | pin 1 | 100 nF on the D1 / D12 VCC pins: a clamped surge returns to +3V3 right there (the nearest other +3V3 capacitors are 65–79 mm away) |
| Q12 AO3407A | S (2) | Charger-interlock P-FET source — no +3V3 (flat cell) means no inhibit (#24) |
| TP3 | pad | +3V3 test point |

> **TP4056 CE (design change #24):** CE (pin 8) is pulled up to VUSB by R57 and pulled low by the hardware interlock (Q12/Q13, see *Charger interlock* below) while the solar charger is charging. **GPIO4 stays spare** — the first design drove CE from GPIO4 in firmware, which would release the interlock whenever the MCU sleeps.

### +3V3_ADS

| Component | Pin | Note |
|-----------|-----|------|
| FB1 | pin 2 | Ferrite output |
| U9 ADS1115 | VDD | |
| C23 (100nF), C24 (1µF) | pin 1 | On U9 side of FB1, within 1 mm of VDD |

### VBAT

| Component | Pin | Note |
|-----------|-----|------|
| D5 AO3401A | S (source) | Load-switch output |
| U1 RT9080 | VIN (1) + EN (3) | LDO input; EN tied to VIN (always enabled) |
| U7 CN3791 | BAT (7) | Charge-current sense negative input + 4.2 V CV regulation point (pack side of R19/R_CS) |
| R19 (R_CS, 0.24 Ω) | pin 2 | Sense resistor output → VBAT (pin 1 → CN_CS node / U7 CSP) |
| U10 MAX17048 | VDD (3) + CELL (2) | Fuel-gauge supply **and** cell-voltage sense (VCELL is measured VDD–GND); CELL is not connected inside the MAX17048 (#24) |
| C37 (100 nF) | pin 1 | MAX17048 VDD bypass, at the pin |
| U8 MT3608B | IN | Boost controller supply (stays connected; <1 µA when EN low) |
| Q3 AO3401A | S (source) | Boost inductor disconnect switch input |
| Q5 AO3407 | S (source) | Battery divider disconnect switch input |
| R29 | pin 1 | Q3 gate pull-up |
| R16 | pin 1 | Q5 gate pull-up |
| C9, C10, C16 | pin 1 | U1 VIN decoupling (100n / 1µ / 10µ) |
| C18 | pin 1 | CN3791 BAT cap |
| C19 | pin 1 | MT3608B VIN bypass |
| U12 TP4056 | BAT (5) | Charger output; C29 pin 1 here. ⚠️ Verify BAT-pin dark quiescent with USB absent (datasheet: <2 µA typ) |
| TP1 | pad | VBAT test point (after D5) |

### VBAT_RAW

| Component | Pin | Note |
|-----------|-----|------|
| BT1 18650 carrier | + (pin 1) | Cell positive (J1 XT30 deleted 2026-07-19 — the carrier is the battery connection) |
| R_DW1 (100Ω) | pin 1 | DW01A VCC filter feed (pin 2 → DW_VCC) |
| D13 SMAJ5.0CA | terminal 1 | Battery TVS, bidirectional (other terminal GND) |
| D5 AO3401A | D (drain) | Load-switch input (body diode conducts drain→source at first connect, then channel enhances: gate held at GND by R31, Vgs = −VBAT) |
| D5 AO3401A | G (gate) | → R31 pin 1 (R31 pin 2 → GND) |
| TP11 | pad | Before D5 |

### Battery carrier + 1S protection (BT1 / U13 DW01A / Q6 AO8810 — new 2026-07-19)

A generic bare 18650 has no PCM, so the standard TP4056-ecosystem protection pair sits in the cell− path: `BT1 − (BATT_N) → Q6 S1 → [FET1] → DW_D (D1+D2 tied) → [FET2] → Q6 S2 → GND (P−)`. The DW01A is referenced to the cell (GND pin on BATT_N) and cuts the appropriate FET on over-discharge (≈2.50 V), over-charge (≈4.30 V), or over-current (CS threshold across the FET pair).

| Component | Pin | Connection |
|-----------|-----|------------|
| BT1 | + (1) / − (2) | VBAT_RAW / BATT_N. 18650 carrier, footprint **`WellD:BatteryHolder_MYOUNG_BH-18650-B1BA002_1x18650`** (project footprint from the MYOUNG drawing, 2026-12-06; was the Keystone 1042) |
| U13 DW01A | OD (1) | DW_OD → Q6 G1 (discharge-blocking FET, source at cell−) |
| U13 DW01A | CS (2) | DW_CS → R58 (1 kΩ) → GND — senses P− relative to cell− across the FET pair |
| U13 DW01A | OC (3) | DW_OC → Q6 G2 (charge-blocking FET, source at P−) |
| U13 DW01A | TD (4) | **NC** (test/delay pin — floats in every reference design) |
| U13 DW01A | VCC (5) | DW_VCC ← R_DW1 (100 Ω) ← VBAT_RAW; C38 (100 nF) to BATT_N |
| U13 DW01A | GND (6) | BATT_N (cell−) |
| Q6 AO8810 | S1 (2,3) / G1 (4) | BATT_N / DW_OD |
| Q6 AO8810 | S2 (6,7) / G2 (5) | GND / DW_OC |
| Q6 AO8810 | D (1,8) | DW_D — drains are **internally common** (✅ verified); both pins tied on the PCB too |

✅ **Verified 2026-07-19 (blocker #11a/b)**: DW01A pin map (OD=1, CS=2, OC=3, TD=4, VCC=5, GND=6) and thresholds (over-discharge 2.40 V / release 3.0 V; over-charge 4.30 V / release 4.1 V) confirmed against datasheet sources; the 100 Ω/100 nF/1 kΩ network is the documented typical application. FS8205A pin map **corrected** to the real TSSOP-8 layout (D=1&8 internally common, S1=2&3, G1=4, G2=5, S2=6&7; 20 V, ±12 V VGS, ~6 A). The chargers and load all sit on the **system** side (VBAT/GND), so protection trips isolate the cell, exactly as on the pack PCM this replaces. **Fitted parts since #30:** U13 is PUOLOP's DW01A (over-discharge 2.50 V / release 2.90 V, over-charge 4.30 V / 4.10 V, over-current 150 mV) and Q6 is AOS's AO8810 (20 V, ±8 V V_GS, 7 A, same pin map).

### VLOOP (16 V boost — corrected topology; 12 V until design change #21)

Current path: `VBAT → Q3 (P-FET switch) → L1 → SW node → D15 (Schottky) → VLOOP`; at start-up `VBAT → Q16 → R78 → L1` until Q3 closes (#32)

| Component | Pin | Net segment | Note |
|-----------|-----|-------------|------|
| Q3 AO3401A | S | VBAT | Disconnect switch |
| Q3 AO3401A | D | VLOOP_L | To inductor |
| Q3 AO3401A | G | Q3_GATE | Through R79 (330k) from LOOP_ON_N, C47 (220nF) to VBAT: closes 7–45 ms after Q16, typically 19–23 ms (#32, #34) |
| Q16 AO3401A | S / D / G | VBAT / LOOP_PRE / LOOP_ON_N | Start switch: on at once (#32) |
| R78 (2.2 Ω 1206) | 1 / 2 | LOOP_PRE / VLOOP_L | Limits the current that charges C20 and C22 until Q3 closes |
| R29 (100k) | 1 / 2 | VBAT / LOOP_ON_N | Holds Q16 and, through R79, Q3 off |
| Q4 AO3400A | D | LOOP_ON_N | Level shifter: pulls Q16's gate low, and Q3's through R79 |
| Q4 AO3400A | G | VBOOST_EN | With R27 pull-down |
| Q4 AO3400A | S | GND | |
| L1 | pin 1 | VLOOP_L | Inductor input |
| L1 | pin 2 | VLOOP_SW | Switch node |
| U8 MT3608B | SW | VLOOP_SW | Internal low-side switch |
| U8 MT3608B | pin 6 | — (no-connect) | NC per the MT3608B datasheet; the unfitted C43 was removed 2026-12-06 |
| D15 MBRA340T3G | anode | VLOOP_SW | Boost rectifier |
| D15 MBRA340T3G | cathode | VLOOP | |
| C22, C20 (10µF 50V each; C20 1210, #33) | pin 1 | VLOOP | Output filter (50 V ≥ 1.2 × 16.7 V) |
| R23 (1.91M) | pin 1 | VLOOP | FB divider high side; pin 2 → MT_FB |
| R24 (**75k**) | pin 1 | MT_FB | pin 2 → GND. VOUT = 0.6 × (1 + 1910/75) = **15.88 V** (#21; was 100 k → 12.06 V) |
| U8 MT3608B | FB | MT_FB | |
| D11 **SMAJ18A** | cathode | VLOOP | Unidirectional TVS, anode → GND (#21: was SMAJ13A). Also absorbs LOOP+ surges steered in by D17/D19 |
| R52 / Q9 E / D17 K | — | VLOOP | CH1 limiter input, clamp emitter, CH1 surge-steering cathode (see *Loop current limiters*) |
| SJ2 | A/B | VLOOP ↔ VLOOP_CH2 | Bridged by default; open to isolate CH2 (feeds the CH2 limiter R54 / Q11 E and the D19 steering cathode). With SJ2 open CH2 is unpowered; never feed J5 LOOP+ from an external supply above ≈18 V — D20 clamps it from 20 V |
| J4 / J5 | LOOP+ (pin 1) | FIELD_PWR_CH1 / FIELD_PWR_CH2 → R70 / R72 10 Ω → LOOP_PWR_CH1 / LOOP_PWR_CH2 | Loop power **through the limiters** since #21 (was VLOOP / VLOOP_CH2 directly) and the surge resistors since #25 |
| TP2 | pad | VLOOP | Test point |

### VBOOST_EN

| Component | Pin | Note |
|-----------|-----|------|
| U6 ESP32-C6 | GPIO5 | Driven HIGH for `CONFIG_WELLD_VLOOP_SETTLE_MS` (default and minimum 40 ms) before a loop read |
| U8 MT3608B | EN | HIGH = boost active |
| Q4 AO3400A | G | Enables Q16 at once and Q3 after R79/C47 |
| R27 (100k) | pin 1 | Pull-down to GND — holds boost + Q3 off while GPIO5 is isolated in deep sleep |
| SJ1 | A/B | Leave open (A = VBOOST_EN, B = SJ1_FEED → R80 30 kΩ → VBAT). Bridged, it holds the loop supply on while the module sleeps or is in reset, for a bench measurement (`docs/installation.md` section 11); R80 and R27 keep GPIO5 at ≤ 3.3 V (#32; before, a bridge put VBAT straight on the pin) |

### VSOLAR / VSOLAR_IN

| Component | Pin | Note |
|-----------|-----|------|
| J12 | SOLAR+ | Panel input (max Voc **10 V** with SMAJ10CA — 6 V-nominal panels) |
| D14 SMAJ10CA | terminal 1 | First TVS at terminal (other terminal GND) |
| D6 MBRA340T3G | anode | VSOLAR_IN — backfeed block |
| D6 MBRA340T3G | cathode | VSOLAR (CN3791 VIN node) |
| D8 SMAJ10CA | terminal 1 | Second-stage TVS at CN3791 VIN (other terminal GND) |
| U7 CN3791 | VCC (9) | Supply input (✅ 4.5–28 V verified; abs max 30 V) |
| Q14 AO3407A | S (source) | Buck high-side P-FET input (external stage back — CN3791 is a controller) |
| R62 (300k) | pin 1 | Gate–source pull-off (pin 2 → CN_DRV / Q14 gate) |
| C40 (100nF) | pin 2 | VG bypass returns to **VCC**, not GND (pin 1 → U7 VG (1)) — ✅ verified: "connect 100 nF between VG and VCC" |
| U14 LM2903 | VCC (8) | Cold-cutoff comparator supply — **solar-powered: zero draw at night** (C39 100 nF at pin) |
| R_NT1, R_NT2, R59 | pin 1 | Cold-cutoff divider tops / OUT1 pull-up |
| R66, R67 | pin 1 | Hot-cutoff OUT2 pull-up / reference divider top (#25) |
| C17 (10µF **50V**), C21 (100nF 50V) | pin 1 | VIN filters |
| R20 | pin 1 | MPPT divider high side (senses CN3791 VIN node) |
| TP10 | pad | VSOLAR_IN test point at J12 |

### MPPT_REF

| Component | Pin | Note |
|-----------|-----|------|
| U7 CN3791 | MPPT (1) | Regulates panel to V_MP when divider mid = **1.205 V** (CN3791 reference) |
| R20 (**316k**) | pin 2 | High side from VSOLAR; V_MP = 1.205 × (1 + 316/100) ≈ **5.01 V** (6 V-nominal panel) |
| R21 (100k) | pin 1 | Low side to GND |
| Q7 / Q15 AO3400A | D | Charge-temperature clamps (cold / hot): either pulls MPPT_REF low and stops solar charging (#25) |

> **Re-set 2026-07-19** (1S conversion, design change #18): the CN3791's MPPT reference genuinely is **1.205 V** (unlike the CN3722's 1.04 V — see design change #15 history). ⚠️ Recompute R20 for the actual panel's V_MP before ordering.

### CN3791 — pin map and power stage (SSOP-10; ✅ DATASHEET-VERIFIED + CORRECTED 2026-07-19)

**Correction (datasheet verification pass, 2026-07-19):** the CN3791 is **not** an integrated-switch part — like its CN3722 sibling it is a **controller** whose DRV pin drives an **external P-FET buck stage** (DS: "gate driver … drives the external pass transistor", 40 ns into 2000 pF, gate clamp 8 V). The external stage is restored: `VSOLAR → Q14 (AO3407A) → SOLAR_SW → D16 (series Schottky, blocks night back-feed through the FET body diode into the MPPT divider and VCC) → SOLAR_FW → L4 (22 µH) → CN_CS → R19 (R_CS 0.24 Ω) → VBAT`, `D21` freewheeling GND → SOLAR_FW. What it does NOT need vs the CN3722: no CV divider (fixed 4.2 V ±1 % at BAT) and one COM pin instead of three. **It also has NO TEMP pin — see the temperature-cutoff warning below.** Pin map verified against the Consonance datasheet extractions and the Soldered Electronics open-hardware KiCad design:

| U7 pin | Name | Connection |
|--------|------|------------|
| 1 | VG | C40 (100 nF) → **VCC** (gate-driver regulator; VG ≈ VCC − 6.3 V, clamped (VCC−VG) ≤ 8 V) |
| 2 | GND | GND |
| 3 | /CHRG | /CHRG_SOLAR net (open-drain, LOW = charging) — R25 pull-up, GPIO6, D7/R22, TP14 |
| 4 | /DONE | Open-drain, LOW = charge done. Unused (no spare GPIO), so tied to **GND** as the datasheet asks (#36) |
| 5 | COM | Loop compensation: C42 220 nF in series with R60 120 Ω → GND (datasheet-required values) |
| 6 | MPPT | MPPT_REF divider mid (R20/R21 = 316k/100k → V_MP = 1.205 × (1+316/100) ≈ 5.01 V; 1.205 V ref ✅) |
| 7 | BAT | VBAT, by its own sense line to R19 pad 2 (#36) — current-sense negative **and 4.2 V CV point**. Sleep current BAT+CSP ≈ **9 µA at 4.2 V** (power budget) |
| 8 | CSP | CN_CS node (inductor side of R19) — current-sense positive |
| 9 | VCC | VSOLAR (C17/C21/D8 at pin); 4.5–28 V operating, 30 V abs max |
| 10 | DRV | CN_DRV → Q14 gate; R62 300 k gate–source pull-off (per the Soldered reference design) |

**Charge current** (✅ verified): I_CH = 120 mV / R_CS = 120 mV / 0.24 Ω = **500 mA** (design change #24 — the original brief's figure; it was 1.2 A with 0.1 Ω). R19: 0.24 Ω 1 % 1206, RALEC RTT06R240FTP (P ≈ 0.06 W). Switching frequency 300 kHz.

> The CN3791 has no TEMP/NTC pin, so solar charging gets its cold-charge protection from the discrete LM2903 cutoff in the next section (added 2026-07-19 — it resolved old blocker #10f).

### Solar charge-temperature window (U14 LM2903 — cold cutoff 2026-07-19 #10f, hot cutoff 2026-12-06 #25)

The CN3791 has no TEMP pin, so cold-charge protection is discrete. **Powered from VSOLAR**: at night the whole circuit is dead (D6 blocks the battery; D16 blocks the FET-body back-feed), so the circuit itself draws nothing in sleep (what remains is the reverse leakage of the two Schottkys that hold off the cell voltage, D16 and the freewheel diode D21: low-leakage STPS1L40A since #30, at most a few µA each at 25 °C, roughly doubling every 10 °C — see `fab_checklist.md` check 5); in daylight its ~1 mA is free panel power. Both dividers are ratiometric to VSOLAR, so the temperature threshold is independent of panel voltage (valid for VSOLAR ≳ 3 V — below the CN3791's own 4.5 V UVLO anyway).

Operation: cold → RT2 resistance rises → NTC_T > NTC_REF → OUT1 releases (pulled up by R59) → **Q7 clamps the MPPT pin low** → the CN3791 sees a "collapsed panel" and backs the duty cycle to zero — charging stops. Warm → OUT1 sinks low → Q7 off → normal MPPT operation. R63 gives ≈3 °C of hysteresis.

Cold limits (#28): NTC_REF = 82/(100 + 82) = 0.451·VSOLAR. While charging, OUT1 is low, so R63 sits **in parallel with RT2**: trip when RT2 ∥ 330 k = 24.6 kΩ → RT2 = 26.6 kΩ ≈ **+4.2 °C falling**. While clamped, OUT1 is high and R63 + R59 sit in parallel with R_NT1: release at RT2 = 23.0 kΩ ≈ **+7.1 °C rising**. (From Nanjing Shiheng's R–T table for the fitted CMFA103F3950; the plain B equation gives +4.5 / +7.4 °C.) Worst case with every part at its limit at once (resistors 1 % + 100 ppm/°C over 25 °C, RT2 1 % and B 1 %, comparator offset 15 mV at 5 V): trip **+2.9…+5.8 °C**, release **+5.9…+8.6 °C**.

Why 82 k: Li-ion cells may be charged down to 0 °C *at the cell* (Samsung 35E datasheet), but RT2 reads the board beside the holder, which warms faster than the cell on a sunny morning, so the limit needs margin. Neighbouring values, trip / release: 100 k +0.1 / +3.3 °C (worst case −1.4 °C, below freezing), 91 k +2.1 / +5.1 °C (worst case +0.6 °C, no room for the cell's lag), 75 k +6.2 / +9.0 °C (safe, but gives up more winter charging for margin that isn't needed).

Hot cutoff (comparator B, #25): hot → RT2 falls → NTC_T < NTC_HOT → OUT2 releases (pulled up by R66) → **Q15 clamps the MPPT pin low** exactly like Q7. NTC_HOT = 0.129·VSOLAR (R67 100 k / R68 15 k, R69 1 M to the low OUT2) → trip at RT2 = 4.49 kΩ ≈ **+44.2 °C rising**; with OUT2 high, R69 + R66 lift it to 0.141·VSOLAR → release at RT2 = 4.98 kΩ ≈ **+41.5 °C falling** (computed with R63 330 k across RT2, as it is while OUT1 sinks low in the warm range; B3950). Solar charging therefore runs only inside **+4…+44 °C** (nominal; it restarts above +7 °C after a cold stop), the same upper limit as the TP4056 USB path (+8…+44 °C). R_NT3 is not in the hot path, so #28 leaves the hot limits as they were.

| Component | Pin | Connection |
|-----------|-----|------------|
| U14 LM2903 | VCC (8) / GND (4) | VSOLAR / GND; C39 100 nF at VCC. Industry-universal dual-comparator pinout (OUT1=1, IN1−=2, IN1+=3, GND=4, IN2+=5, IN2−=6, OUT2=7, VCC=8) — confirm on the vendor DS at order time |
| U14 | IN1+ (3) | NTC_T: VSOLAR → R_NT1 (30 k) → node → RT2 (10 k B3950, thermally coupled to the **cell**) → GND |
| U14 | IN1− (2) | NTC_REF: VSOLAR → R_NT2 (100 k) → node → R_NT3 (82 k, #28) → GND (0.45·VSOLAR) |
| U14 | OUT1 (1) | NTC_OUT: R59 (100 k → VSOLAR) pull-up; → Q7 gate; R63 (330 k) positive feedback to NTC_T |
| U14 | IN2+ (5) | NTC_HOT: VSOLAR → R67 (100 k) → node → R68 (15 k) → GND; R69 (1 M) from NTC_HOT_OUT (hysteresis) |
| U14 | IN2− (6) | NTC_T (shared with IN1+ — one NTC on the cell serves both limits) |
| U14 | OUT2 (7) | NTC_HOT_OUT: R66 (100 k → VSOLAR) pull-up; → Q15 gate; R69 (1 M) positive feedback to NTC_HOT |
| Q7 AO3400A | G / D / S | NTC_OUT / **MPPT_REF** / GND — clamps the MPPT divider mid-point below the 1.205 V reference when cold. Note: Vgs ≈ VSOLAR (≤10 V worst case) vs the AO3400A ±12 V abs max — acceptable; revisit if a >6 V-nominal panel is ever specified |
| Q15 AO3400A | G / D / S | NTC_HOT_OUT / **MPPT_REF** / GND — hot clamp, in parallel with Q7 (same Vgs note) |

Design notes: the clamp is small-signal (through R20 316 k from VSOLAR) — no power-path contention with the DRV driver; the comparator common-mode (≈0.45·VSOLAR at the trip point) stays inside the LM2903 range (V+ − 1.5 V) for VSOLAR ≥ 3 V. Bench-verify trip/release and zero charge current while clamped (`fab_checklist.md` check 7).

### /CHRG_SOLAR

| Component | Pin | Note |
|-----------|-----|------|
| U7 CN3791 | /CHRG (3) | Open-drain, LOW = charging |
| R25 (4.7k) | pin 2 | Pull-up to +3V3 (**new** — was internal-pull-up only) |
| U6 ESP32-C6 | GPIO6 | Input; firmware reads LOW = charging |
| D7 LED | cathode | Solar-charge indicator (green): +3V3 → R22 (1k, **DNF**) → D7 anode; D7 cathode → /CHRG_SOLAR. Lights while charging. DNF by default to save power. |
| Q12 AO3407A | G (1) | Charger interlock: LOW (solar charging) turns Q12 on → TP4056 disabled (#24) |
| TP14 | pad | CHRG_SOL test point |

**Open point — /CHRG while a temperature cutoff holds (not confirmed; `fab_checklist.md` check 7).** Q7/Q15 stop the current by pulling MPPT low, and the CN3791 has no input that tells it charging is forbidden, so /CHRG may stay LOW although no current flows. `solar_charging` would then read `true` in the cold or the heat, and the interlock would hold the TP4056 off. The second effect hardly matters: the TP4056's own +8…+44 °C window is closed at those temperatures too, except for about 41.5–44 °C while cooling down.

### VUSB / VUSB_IN / USB-C

| Component | Pin | Note |
|-----------|-----|------|
| J13 USB-C | VBUS (A4/B4/A9/B9) | VUSB_IN. D+ = A6 **and** B6, D− = A7 **and** B7 (both rows wired, so either plug orientation works); SBU A8/B8 NC; shell SH → GND |
| U11 USBLC6-2SC6 | VBUS | ESD clamp on VUSB_IN |
| C44 (100nF) | pin 1 | On U11's VBUS pin, as ST DS4260 fig. 17 shows (the next VUSB_IN-side capacitor is behind F2) |
| U11 | IO1 (1/6) / IO2 (3/4) | J13 D− → IO1 (pin 1); IO1' (pin 6) → **ESP32 GPIO12 (USB D−)**. J13 D+ → IO2 (pin 3); IO2' (pin 4) → **ESP32 GPIO13 (USB D+)**. USB-C now carries data (console/programming), not just power |
| F2 polyfuse (1.5 A hold, 3 A trip) | pin 1 / pin 2 | VUSB_IN → VUSB_F (TP4056 draws ≈0.58 A charge + margin; linear, no boost input multiplication) |
| R81 (0.47 Ω 1206) | pin 1 / pin 2 | VUSB_F → VUSB; damps the ringing when a live USB cable is plugged in (#33) |
| C27 (4.7µF) | pin 1 | VUSB after R81 |
| U12 TP4056 | VCC (4) | VUSB; C28 (10µF) pin 1 at pin |
| R57 (10k) | pin 1 | VUSB → USB_CE pull-up (TP4056 CE; Q13 pulls it low while solar charges — #24) |
| R64 (5.6k) | pin 1 | VUSB → TEMP-node divider top (see TP4056 PROG / TEMP below) |
| J13 | CC1 → R50 (5.1k) → GND; CC2 → R51 (5.1k) → GND | Sink advertising 5 V |

#### TP4056 (U12) — full pin map (SOP-8 + EPAD, 1S conversion 2026-07-19)

The IP2326 boost charger (and its L3 / C_BST2 / C_SYS1 / C_SYS2 / R_VSET / R35 support parts) is **deleted** — a 1S pack charges directly from 5 V USB with a linear charger.

| U12 pin | Name | Connection |
|---------|------|------------|
| 1 | TEMP | USB_NTC node: R64 (5.6 k) from VUSB, RT1 (10 k NTC B3950, thermally coupled to cell) to GND — ✅ **computed** window **+8…+44 °C** (cold trip +7.9 °C at V_TEMP=80 %·VIN → RT1=22.4 k; hot trip +43.7 °C at 45 %·VIN → RT1=4.58 k) (**USB-path charge-temperature cutoff**, review O-1) |
| 2 | PROG | R65 2 kΩ → GND → **≈580 mA** (REV 2.4 table; I_CH ≈ 1100–1200 V / R65) |
| 3 | GND | GND |
| 4 | VCC | VUSB (C28 10 µF at pin) |
| 5 | BAT | VBAT (C29 10 µF at pin) |
| 6 | /STDBY | **NC** — only /CHRG is monitored |
| 7 | /CHRG | /CHRG_USB net → R38 pull-up → TP15 (open-drain, LOW = charging) |
| 8 | CE | USB_CE: R57 10 k pull-up to VUSB; Q13 pulls it low while the solar charger is charging (interlock, #24) |
| 9 | EPAD | GND (thermal pour per Group G — 580 mA linear charge dissipates ≈0.8 W at mid-charge; the TP4056 thermally regulates ≈120 °C die) |

### Charger interlock — USB_CE / CHG_INH (design change #24)

Solar charging has priority: while the CN3791 reports charging (/CHRG_SOLAR low), the TP4056 is held in shutdown, so the two chargers never co-charge the cell. The chain is passive and runs while the MCU sleeps; it needs no firmware (**GPIO4 stays spare**).

| Component | Pin | Note |
|-----------|-----|------|
| Q12 AO3407A | G (1) | /CHRG_SOLAR (CN3791 open-drain, R25 pull-up to +3V3) |
| Q12 | S (2) | +3V3 — with the cell flat the LDO is off, Q12 cannot turn on, and USB charging is never blocked |
| Q12 | D (3) | CHG_INH |
| R56 (100k) | pin 1 / pin 2 | CHG_INH → GND (Q13 off by default) |
| Q13 AO3400A | G (1) | CHG_INH |
| Q13 | S (2) | GND |
| Q13 | D (3) | USB_CE |
| R57 (10k) | pin 1 / pin 2 | VUSB → USB_CE |
| U12 TP4056 | CE (8) | USB_CE — high = charge, low = shutdown (BAT drain < 2 µA) |

Levels (AOS datasheets): /CHRG_SOLAR is pulled near 0 V while charging (open drain sinking R25's 0.7 mA) → Q12 V_GS ≈ −3.2 V, beyond the AO3407A's worst-case V_GS(th) of −2.5 V (at 250 µA — R56 needs only 33 µA) → CHG_INH ≈ 3.3 V → Q13 V_GS ≈ 3.3 V (AO3400A V_GS(th) 0.65–1.45 V; R_DS(on) < 48 mΩ already at 2.5 V) → CE ≈ 0 V. Costs only while solar is charging: 33 µA in R56 and, with USB also plugged in, 0.5 mA in R57. With both sources present and the panel weak, USB charging stays off until the CN3791 stops charging — unplug the panel to fast-charge from USB.

### /CHRG_USB

| Component | Pin | Note |
|-----------|-----|------|
| U12 TP4056 | /CHRG (7) | Charge-status output (open-drain per datasheet, LOW = charging) |
| R38 (4.7k) | pin 2 | Pull-up to +3V3 |
| TP15 | pad | Hardware-only test point (no GPIO) |

### TP4056 PROG / TEMP

| Component | Pin | Note |
|-----------|-----|------|
| U12 TP4056 | PROG (2) | R65 (2 kΩ) → GND → **≈580 mA** charge current (REV 2.4 table: 2 k → 580 mA, 1.2 k → 900 mA; design change #24 restored the original brief's figure) |
| U12 TP4056 | TEMP (1) | R64 5.6 k from VUSB + RT1 10 k NTC (B3950, thermally coupled to cell) to GND. Charging suspends when V_TEMP < 45 % or > 80 % of VCC → ✅ **computed window +8…+44 °C** (**charge-temperature cutoff**, review O-1 in `history/component_selection_review.md`) — **do not strap fixed**. Cold end +8 °C is conservative-safe for Li-ion (below ~+5 °C risks plating); to lower it to ≈+4 °C use R64 6.8 k, but that pulls the hot end to +39 °C |

> **2026-07-19 (1S conversion):** U12 is now the ubiquitous NanJing/TPower TP4056 in SOP-8 with exposed pad (footprint `Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm` since 2026-11-28 — the EP2.29x2.29 name never existed in KiCad; the 2.41 × 3.3 mm land matches LCSC's pattern for C16581). The load-during-charge caveat applies (no power-path): the device's wake cycle draws from BAT while charging, which can marginally extend the CV tail — acceptable at a ~seconds-per-hour duty cycle.

### RT9080 LDO (U1) — design change #24 (2026-12-02)

The 3.3 V rail is a Richtek **RT9080-33GJ5** (TSOT-23-5: VIN=1, GND=2, EN=3, NC=4, VOUT=5): **2 µA Iq** (4 µA max), **600 mA** (current limit ≥ 610 mA), dropout 0.31 V typ / 0.53 V max at 600 mA (≈0.5 Ω pass element), stable with ceramic capacitors (≥ 1 µF in and out, no upper limit on C_OUT). It replaces the HT7333-A (250 mA), which itself replaced the AP63203WU buck in the 1S conversion (VIN min 3.8 V — failed at 1S empty). The ESP32-C6-MINI-1 draws up to ≈305 mA during 802.15.4 TX at full power, so 250 mA was not enough — nor was the TPS7A0533 (200 mA) of the original brief. Wi-Fi stays disabled.

In dropout the rail is VBAT minus I × R_DS: ≈0.16 V typ (≈0.27 V max) at 305 mA, so a 3.2 V resting cell gives ≈3.0 V during a full-power TX burst once cell and protection-FET sag are counted — the reason for `CONFIG_WELLD_BATT_EMPTY_MV` = 3200 and the bench check in `fab_checklist.md`.

| Component | Pin | Note |
|-----------|-----|------|
| U1 | VIN (1) | VBAT; C9/C10/C16 at pin |
| U1 | EN (3) | VBAT — tied to VIN, always enabled (V_IH 0.9 V) |
| U1 | VOUT (5) | +3V3 rail (C41/C11/C12 here) |
| U1 | GND (2) | GND |
| U1 | NC (4) | no internal connection — left open |

### ADS_DRDY

| Component | Pin | Note |
|-----------|-----|------|
| U9 ADS1115 | ALERT (pin 2) | Open-drain conversion-ready |
| R61 (4.7k) | pin 2 | Pull-up to +3V3 |
| U6 ESP32-C6 | **GPIO22** | Falling-edge interrupt (moved off GPIO12 = native USB D−, 2026-07-22) |
| TP12 | pad | Test point |

### I2C_SDA / I2C_SCL

| Component | Pin | Note |
|-----------|-----|------|
| U9 ADS1115 | SDA (pin 9) / SCL (pin 10) | True TI MSOP-10 numbering: ADDR=1, ALERT=2, GND=3, AIN0=4, AIN1=5, AIN2=6, AIN3=7, VDD=8, SDA=9, SCL=10 |
| U10 MAX17048 | SDA (8) / SCL (7) | Fuel gauge, address 0x36 (#24). Internal SDA/SCL pull-downs (0.2 µA) — the gauge shuts down only if both lines stay low > 2.5 s, which R9/R10 to the always-on +3V3 prevent in deep sleep |
| U6 ESP32-C6 | **GPIO18** (SDA) / **GPIO19** (SCL) | Moved off GPIO10/11 — **not available on the ESP32-C6-MINI-1 module** (verified against the official Espressif KiCad symbol, 2026-07-21) |
| R9 / R10 (4.7k) | pin 2 | Pull-ups to +3V3 |
| J8 | SDA/SCL pins | I²C header (DNF): 3V3 / GND / SDA / SCL |
| TP8 / TP9 | pads | Test points |

### ADC_CH0 / ADC_CH1 (4-20 mA inputs)

CH1 path: `J4 SIG → GDT1 (to EARTH) → R71 10 Ω → D9 clamp → R2 shunt (‖ C34) → R3 1 kΩ → ADC_CH0 (C3 100 nF, C4 DNP, D1 ch.1) → U9 AIN0` (values per design change #20)

| Component | Pin | Net segment | Note |
|-----------|-----|-------------|------|
| J4 | SIG (pin 2) | FIELD_SIG_CH1 | Loop return from transmitter |
| GDT1 TDK T83-A90X (3-electrode 90 V) | 1 / 2 / 3 | FIELD_PWR_CH1 / **EARTH** / FIELD_SIG_CH1 | Coarse stage: both field lines to earth; a 3-electrode tube fires both gaps together, so no line-to-line surge is left behind (#25) |
| R70 / R71 (10 Ω 1206 pulse-proof, Vishay CRCW1206-HP) | 1 → 2 | FIELD_PWR_CH1 → LOOP_PWR_CH1 / FIELD_SIG_CH1 → LOOP_TERM_CH1 | Coordination resistors: while the TVS clamps, the terminal voltage climbs I × 10 Ω until the GDT sparks over (≈500 V at 1 kV/µs, ≈ 50 A through the TVS for < 1 µs). Loop cost 0.2 V each at 20 mA — the shunt reads after R71, so accuracy is unchanged (#25) |
| D9 SMAJ5.0A | terminal 1 | LOOP_TERM_CH1 | Clamp to GND (SMAJ3.3CA → SMAJ5.0A 2026-07-14, blocker #6) |
| R2 (100Ω 0.1%) | pin 1 | LOOP_TERM_CH1 | Shunt top; **pin 2 → GND** (loop current returns through R2) |
| C34 (10nF) | pins 1–2 | across R2 | HF bypass, within 1 mm |
| R3 (1kΩ) | pin 1 | LOOP_TERM_CH1 (shunt top) | Series limiter — caps fault current into the D1 clamp at ≈3.5 mA (#20) |
| R3 | pin 2 | ADC_CH0 | |
| C3 (100nF), C4 (10µF **DNP**, value `10uF DNF`) | pin 1 | ADC_CH0 | RC filter with R2 + R3 (τ ≈ 110 µs, fc ≈ 1.45 kHz); C4 footprint only — fitting it makes τ ≈ 11 ms (#20) |
| D1 PRTR5V0U2X | IO1 | ADC_CH0 | Clamp to +3V3/GND |
| U9 ADS1115 | AIN0 | ADC_CH0 | 20 mA × 100 Ω = 2.0 V max; firmware reads it on the **±4.096 V PGA** since 1.2.0 (±2.048 V clipped at 20.47 mA, hiding the > 21 mA short fault) |
| TP5 | pad | LOOP_TERM_CH1 | At shunt top |

CH2 identical: `J5 SIG → GDT2 → R73 10 Ω → D10 → R4 (‖ C35) → R5 1 kΩ → ADC_CH1 (C5 100 nF, C6 DNP, D1 IO2) → U9 AIN1`, TP6 at shunt top; GDT2 and R72 (LOOP+) / R73 (SIG) as GDT1 and R70 / R71.

**Earth (#25):** EARTH = GDT1.2, GDT2.2, GDT3.2, GDT4.2, **H5** (plated M4 lug pad at the cable edge — bond it to a steel well casing with ≥ 4 mm² wire, leave it empty on a dug well) and **R74 0 Ω** to GND. Board GND is earthed at this one point; remove R74 to float the board (e.g. a transducer whose body is not isolated from its loop). Without an earth wire the GDTs still clamp line-to-line and dump to board GND through R74.

### Loop current limiters (design change #21 — one per channel)

`VLOOP → R52 20 Ω → LIM_E_CH1 → Q8 (PNP pass) → LOOP_PWR_CH1 = J4 LOOP+` — Q9 (PNP clamp) senses the R52 drop: once I × 20 Ω reaches its V_BE (≈0.52–0.71 V over −20…+85 °C for the MMBT5401) it pulls Q8's base up and holds the current at ≈26–36 mA (`sim/loop_limiter.cir`). CH2 is identical from `VLOOP_CH2` (after SJ2) to J5 LOOP+.

| Component | Pin | Net | Note |
|-----------|-----|-----|------|
| R52 / R54 (20 Ω 0603; 22 Ω until #26) | 1 / 2 | VLOOP (CH2: VLOOP_CH2) / LIM_E_CH1 (LIM_E_CH2) | Sense resistor |
| Q8 / Q10 BCP53-16 (SOT-223: 1=B, 2=C, 3=E, 4=C tab) | E (3) | LIM_E_CH1 / LIM_E_CH2 | Pass transistor emitter |
| Q8 / Q10 | B (1) | LIM_B_CH1 / LIM_B_CH2 | Pulled low by R53/R55 (≈1 mA drive) |
| Q8 / Q10 | C (2) | LOOP_PWR_CH1 / LOOP_PWR_CH2 | To J4.1 / J5.1 through R70 / R72 (#25) |
| Q9 / Q11 MMBT5401 (SOT-23: 1=B, 2=E, 3=C) | E (2) | VLOOP / VLOOP_CH2 | Clamp emitter at the top of the sense resistor |
| Q9 / Q11 | B (1) | LIM_E_CH1 / LIM_E_CH2 | Clamp base at the bottom of the sense resistor |
| Q9 / Q11 | C (3) | LIM_B_CH1 / LIM_B_CH2 | Steals the pass base drive when limiting |
| R53 / R55 (15 kΩ 0402) | 1 / 2 | LIM_B_CH1 (LIM_B_CH2) / GND | Base drive |
| D17 / D19 MBRA340T3G | K (1) | VLOOP / VLOOP_CH2 | Surge steering: LOOP+ above the limiter input bypasses the limiter into D11/C22 — PNP E–B reverse stays ≤ ≈1 V. D19 sits after SJ2 so an open SJ2 does not tie J5 to VLOOP |
| D17 / D19 | A (2) | LOOP_PWR_CH1 / LOOP_PWR_CH2 | |
| D18 / D20 SMAJ18A | K (1) | LOOP_PWR_CH1 / LOOP_PWR_CH2 | Terminal clamp: negatives forward-clamped at ≈−1 V, positives at ≥ 20 V |
| D18 / D20 | A (2) | GND | |

> In a dead short the pass transistor dissipates up to ≈0.38–0.57 W (simulated, −20…+85 °C) for as long as VLOOP is on (40–45 ms by default; up to `CONFIG_WELLD_VLOOP_SETTLE_MS` if raised — the firmware then checks for a short after 40 ms). SOT-223 with ≥ 1 cm² of collector copper handles that. A LOOP+→SIG short reads 26–36 mA (2.6–3.6 V on the shunt; the −20 °C end is just inside the ADS1115's VDD + 0.3 V input limit, and R3/R5 1 kΩ limit the current of anything beyond it), which the firmware reports as a short-circuit; a LOOP+→GND short bypasses the shunt and reads as an open loop.

### ADC_CH2 (battery divider — corrected high-side gating)

Path: `VBAT → Q5 (P-FET) → R7 (100k) → mid (ADC_CH2) → R8 (100k) → GND` (÷2 for 1S, changed 2026-07-19 — was 330k/100k ÷4.3 for 2S)

| Component | Pin | Note |
|-----------|-----|------|
| Q5 AO3407 | S | VBAT |
| Q5 AO3407 | D | VBAT_SW → R7 pin 1 |
| Q5 AO3407 | G | Q5_GATE: R16 (100k) to VBAT; Q2 drain pulls low to enable |
| Q2 AO3400A | D | Q5_GATE |
| Q2 AO3400A | G | BATT_DIV_EN (GPIO15), R26 (4.7k) pull-down |
| Q2 AO3400A | S | GND |
| R7 | pin 2 | ADC_CH2 (mid) |
| R8 | pin 1 / pin 2 | mid / GND |
| C8 (**1 nF**) | pins 1–2 | across R8 — τ ≈ 50 µs (R7‖R8 = 50 k), settles well inside the 1 ms firmware enable window |
| U9 ADS1115 | AIN2 | 4.2 V × 100/200 = **2.1 V max — exceeds the ±2.048 V PGA range**; ✅ firmware reads AIN2 on the **±4.096 V PGA** (1S firmware-handoff item, done together with `CONFIG_WELLD_BATT_DIVIDER_RATIO` 430 → 200) |

> With Q5 off, the divider is fully dead: AIN2 rests at 0 V through R8 and there is no sneak path into the ADS1115 ESD diodes (the old low-side switch leaked ~14 µA into AIN2 during sleep).

### 1WIRE

| Component | Pin | Note |
|-----------|-----|------|
| J6 | DATA (pin 2) | DS18B20 data — FIELD_1W_DQ (probe cable, up to 5 m down the well) |
| GDT3 TDK T83-A90X | 1 / 2 / 3 | FIELD_1W_VCC / **EARTH** / FIELD_1W_DQ — coarse stage for the probe cable (#25) |
| R75 (220 Ω 1206 pulse-proof, Vishay CRCW1206-HP) | 1 → 2 | FIELD_1W_DQ → 1WIRE_TERM. Limits D12 to ≤ 2.7 A (600 V impulse sparkover / 220 Ω) until GDT3 fires; adds ≈ 0.15 V to the DS18B20 low level (0.7 mA pull-up current), far inside the ESP32 V_IL of 0.83 V, and 0.1 µs of RC with the cable (#25) |
| D12 PRTR5V0U2X | IO1 | Clamp on 1WIRE_TERM, board side of R75 (IO2 clamps the J7 spare signal, GPIO3 — see below) |
| R6 (4.7k) | pin 2 | Pull-up to +3V3 |
| R32 (33Ω, **populate**) | pin 1 / pin 2 | Terminal side / GPIO side series resistor |
| U6 ESP32-C6 | GPIO7 | 1-Wire master |
| TP7 | pad | GPIO7 side of R32 |
| J6 VCC (pin 1) | ← R28 (100 Ω pulse-proof) ← +3V3 | FIELD_1W_VCC, GDT3 pin 1. The +3V3 bulk caps (and D12's rail clamp) absorb the ≤ 6 A, < 1 µs pre-sparkover pulse (≈ 0.2 V rail bump); 1.5 mA conversion current drops 0.15 V. No cap on the field node (C7 removed, #25). External power mode only |

### EN (ESP32 reset)

| Component | Pin | Note |
|-----------|-----|------|
| U6 ESP32-C6 | EN | |
| R15 (10k, **new**) | pin 2 | Pull-up to +3V3 |
| C36 (1µF, **new**) | pin 1 | To GND — 10 ms power-on delay |
| SW1 | pin 1 | Push to GND = reset |
| J10 | EN pin | Programming header |

### BOOT

| Component | Pin | Note |
|-----------|-----|------|
| U6 ESP32-C6 | GPIO9 | Strapping (LOW = download mode) |
| R12 (10k) | pin 2 | Pull-up to +3V3 |
| SW2 | pin 1 | Push to GND |
| J10 | GPIO9 pin | |

GPIO8 strapping: R13 (10k) pull-up to +3V3, no other connection.

### GPIO14_LED (status LED — moved off GPIO13)

| Component | Pin | Note |
|-----------|-----|------|
| U6 ESP32-C6 | **GPIO14** | LED drive (was GPIO13 — conflicted with factory-reset strap) |
| R14 (1k) | pin 1 / pin 2 | GPIO14 / D4 anode |
| D4 green | cathode | → SJ3 → GND (SJ3 bridged; open to save current) |

### FACTORY_RESET

| Component | Pin | Note |
|-----------|-----|------|
| U6 ESP32-C6 | **GPIO23** | Internal pull-up at boot; hold LOW ≥ boot = NVS + Zigbee network erase, re-pair with permit-join (moved off GPIO13 = native USB D+, 2026-07-22) |
| TP13 (**new**) | pad | Field-accessible pad — short to TP4/GND while powering on |

### UART_TX / UART_RX

| Component | Pin | Note |
|-----------|-----|------|
| U6 ESP32-C6 | GPIO16 (TX) / GPIO17 (RX) | UART0 default pins |
| SJ4 / SJ5 | A→B | In series to J10 (bridged-variant jumpers, closed by default) |
| J10 | TX/RX pins | Programming header: TX / RX / GND / 3V3 / GPIO9 / EN |

### J7 spare sensor / J9 GPIO header

J7 is a field terminal like J6, so it gets the same coarse/fine surge stage (#25, 2026-12-06): a sensor on it may sit on a cable as long as the probe's.

| Component | Pin | Note |
|-----------|-----|------|
| J7 | 1 / 2 / 3 | FIELD_SPARE_VCC / FIELD_SPARE_SIG / GND |
| GDT4 TDK T83-A90X | 1 / 2 / 3 | FIELD_SPARE_VCC / **EARTH** / FIELD_SPARE_SIG — coarse stage |
| R76 (100 Ω 1206 pulse-proof, Vishay CRCW1206-HP) | 1 → 2 | FIELD_SPARE_VCC ← +3V3. Same role as R28: the +3V3 bulk caps absorb the ≤ 6 A pre-sparkover pulse. **Spare-sensor supply budget: ≤ 5 mA** (0.5 V drop); it is always on, so it also counts against the sleep current |
| R77 (220 Ω 1206 pulse-proof, Vishay CRCW1206-HP) | 1 → 2 | FIELD_SPARE_SIG → GPIO3. Limits the D12 clamp to ≤ 2.7 A until GDT4 fires; 220 Ω is negligible for a digital input and for the ESP32 ADC's sampling |
| D12 PRTR5V0U2X | IO2 | Clamp on GPIO3, board side of R77 (the spare channel of the 1-Wire clamp) |

- J9 (8-pin, DNF): +3V3, GND, GPIO0, GPIO1, GPIO2, GPIO3, GPIO20, GPIO21. J9's GPIO3 is the board side of R77, so it is protected too.

### MAX17048 fuel gauge (U10) — design change #24

ModelGauge 1-cell Li-ion gauge: cell voltage (VCELL, 78.125 µV/LSB, ±7.5 mV at 3.6 V) and state of charge (SOC, 1/256 %) over I²C at **0x36**, no sense resistor. Supply current 23 µA active, ≈4 µA in hibernate (entered automatically when the cell is idle — nearly always here). The firmware only reads it (VCELL, SOC, VERSION) — it runs on its power-on defaults — and falls back to the AIN2 divider when it is absent or has no valid reading (the first ≈1 s after a cell is inserted).

| U10 pin | Name | Connection |
|---------|------|------------|
| 1 | CTG | GND (datasheet: connect to ground) |
| 2 | CELL | VBAT — not internally connected on the MAX17048 (the MAX17049's sense input) |
| 3 | VDD | VBAT — supply and VCELL sense; C37 100 nF at the pin |
| 4 | GND | GND |
| 5 | ALRT | **NC** (no-connect marker) — open-drain alert, unused: the firmware polls each wakeup |
| 6 | QSTRT | GND (quick-start unused) |
| 7 | SCL | I2C_SCL |
| 8 | SDA | I2C_SDA |
| 9 | EP | GND (exposed pad) |

### RF

No RF net on the board: U6 is the **ESP32-C6-MINI-1U-H4** (decision 2026-12-06), whose W.FL / MHF3 port (third generation, not U.FL) feeds an external antenna through a W.FL → SMA bulkhead pigtail in the case. The **ESP32-C6-MINI-1**, with its antenna on the module, fits the same pads, and the layout keeps its antenna keep-out. Antenna placement rules: `placement_constraints.md` → *RF Layout Rules*.

---

## Power-On Sequence Reference

1. Cell inserted into BT1 → DW01A powers from cell+ (R_DW1/C38) and enables both Q6 FETs (BATT_N ≈ GND) → VBAT_RAW → D5 body diode conducts, then channel enhances (gate at GND via R31) → VBAT. A reversed cell is blocked by D5 and — because D13 is bidirectional (#27) — draws only ≈30 mA through R_DW1 and the DW01A's input diode until it is taken out; a deeply-discharged cell is isolated by the DW01A until a charger raises it.
2. U1 RT9080 LDO regulates (EN tied to VIN — always on) → +3V3 → C36/R15 delay → ESP32 boots. U10 MAX17048 powers up from VBAT and has its first VCELL/SOC ≈1 s later.
3. Boost idles: R27 holds MT3608B EN + Q4 low. Both chargers are autonomous — the CN3791 charges whenever panel power is present, the TP4056 whenever VBUS is present **and the CN3791 is not charging** (interlock Q12/Q13, #24; no enable GPIOs).
4. Firmware: GPIO5 HIGH → U8 EN + Q4 → Q16 closes, then Q3 → VLOOP = 16 V (`CONFIG_WELLD_VLOOP_SETTLE_MS`, default 40 ms, for C20 and C22 to charge through R78 and then Q3, and the transducer to start, #32; the rail passes the old 12 V level sooner than it used to reach it) → each LOOP+ fed through its ≈26–36 mA limiter → loop read → GPIO5 LOW.
5. Firmware: GPIO15 HIGH → Q2 → Q5 closes → divider live (settles < 1 ms with C8 = 1 nF) → AIN2 read → GPIO15 LOW.
6. Deep sleep: all control GPIOs driven LOW then isolated; R27/R26/R31 define every switch state passively. No DC path from VBAT except U1 (2 µA Iq), U10 (≈4 µA in hibernate) and IC quiescents.

---

## Symbol pin-number verification

Wiring above uses **pin names**; footprints connect by pin **number**. `footprint_check.py` confirms every symbol's pin numbers against its footprint's pads (KiCad 10.0.0 library + `WellD.pretty`); the table records where each pinout came from.

| Symbol | Pinout (number = pad) | Source |
|--------|-----------------------|--------|
| welld:ESP32-C6-MINI-1 (U6) | Espressif official `ESP32-C6-MINI-1/U` (MINI-1 and MINI-1U share the pinout) — see the map below | Espressif kicad-libraries (applied 2026-11-28; the custom symbol it replaced had wrong numbers throughout); footprint KiCad `RF_Module:ESP32-C6-MINI-1`, pads identical to Espressif's MINI-1 and MINI-1U lands |
| welld:ADS1115 (U9) | ADDR=1, ALERT=2, GND=3, AIN0=4, AIN1=5, AIN2=6, AIN3=7, VDD=8, SDA=9, SCL=10 | TI MSOP-10 |
| welld:RT9080 (U1) | **TSOT-23-5: VIN=1, GND=2, EN=3, NC=4, VOUT=5** | Richtek RT9080 datasheet DS9080-05 (June 2017) pin table; footprint KiCad `Package_TO_SOT_SMD:TSOT-23-5` |
| welld:MAX17048 (U10) | CTG=1, CELL=2, VDD=3, GND=4, ALRT=5, QSTRT=6, SCL=7, SDA=8, EP=9 (TDFN-8 2×2, Maxim 21-0168) | MAX17048/MAX17049 datasheet pin description; footprint KiCad `Package_DFN_QFN:TDFN-8-1EP_2x2mm_P0.5mm_EP0.8x1.2mm` (drawn to 21-0168, EP = pad 9) |
| welld:MT3608B (U8) | SW=1, GND=2, FB=3, EN=4, IN=5, NC=6 | Aerosemi MT3608B datasheet (re-checked 2026-11-28 with LCSC C19189893): FB 0.6 V, 4 A switch limit, 2.5–24 V in |
| welld:CN3791_SSOP10_DONE_GND (U7) | VG=1, GND=2, /CHRG=3, /DONE=4, COM=5, MPPT=6, BAT=7, CSP=8, VCC=9, DRV=10 | Consonance datasheet + Soldered Electronics reference design |
| welld:TP4056 (U12) | TEMP=1, PROG=2, GND=3, VCC=4, BAT=5, /STDBY=6, /CHRG=7, CE=8, EPAD=9 | NanJing Top Power datasheet REV 2.4 |
| welld:DW01A (U13) | OD=1, CS=2, OC=3, TD=4, VCC=5, GND=6 | DW01A-G datasheet |
| welld:FS8205A (Q6) | D=1 & 8 (common), S1=2 & 3, G1=4, G2=5, S2=6 & 7 (TSSOP-8) | Fortune FS8205A datasheet; the fitted AOS AO8810 (C21426, #30) has the same pin order (its datasheet, rev 8) |
| welld:LM393 (U14) | OUT1=1, IN1−=2, IN1+=3, GND=4, IN2+=5, IN2−=6, OUT2=7, VCC=8 | industry-standard dual comparator (onsemi LM2903DR2G) |
| welld:AO3407 (D5, Q3, Q5, Q12, Q14) | G=1, S=2, D=3 | AOS AO3407A SOT-23 (Q5, Q12, Q14) and AOS AO3401A SOT-23 (D5, Q3 — same pinout, #27) |
| welld:AO3400A (Q2, Q4, Q7, Q13) | G=1, S=2, D=3 | AOS AO3400A SOT-23 (replaced `Device:Q_NMOS`, whose pins are numbered D/G/S, 2026-11-28) |
| welld:BCP53 (Q8, Q10) | B=1, C=2, E=3 (tab = 2) | Nexperia BCP53-16,115 / onsemi BCP53-16T1G — check any other vendor's datasheet; never substitute an SOT-89 BCX53 (vendor-dependent pinout) |
| welld:MMBT3906 (Q9, Q11 — fitted as MMBT5401) | B=1, E=2, C=3 | standard SOT-23 small-signal order |
| welld:PRTR5V0U2X (D1, D12) | GND=1, I/O1=2, I/O2=3, VCC=4 (SOT-143B) | Nexperia datasheet |
| welld:USBLC6_2SC6 (U11) | I/O1=1, GND=2, I/O2=3, I/O2=4, VBUS=5, I/O1=6 | ST datasheet (1 and 6, 3 and 4 are the same line — flow-through) |
| welld:USB_C_Power (J13) | A4/A9/B4/B9 VBUS, A1/A12/B1/B12 + SH GND, A5 CC1, B5 CC2, A6/B6 D+, A7/B7 D−, A8/B8 SBU (NC) | HRO TYPE-C-31-M-12 pads in `Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12` |
| Device:D_TVS / D_Schottky / LED | 1 = K, 2 = A | KiCad convention; D_SMA / D_SMB pad 1 = cathode band |

### U6 pin map (official ESP32-C6-MINI-1/U symbol)

| Module pin | Net | GPIO | Note |
|------------|-----|------|------|
| 1, 2, 11, 14, 36–53 | `GND` | — | 49 = exposed pad; one visible GND pin, the rest stacked hidden pins |
| 3 | `+3V3` | — | module supply |
| 4, 7, 21, 32–35 | — | — | NC (no-connect pins in the symbol; no marker needed) |
| 5 | `GPIO2` | 2 | J9 header |
| 6 | `GPIO3` | 3 | J7 spare through R77 220 Ω, D12 IO2 clamp / J9 header (ADC1_CH3) |
| 8 | `EN` | — | R15 pull-up, C36, SW1, J10 |
| 9 | — | 4 | spare (no-connect marker; the charger interlock is hardware-only) |
| 10 | `VBOOST_EN` | 5 | MT3608B EN + Q4 |
| 12 / 13 | `GPIO0` / `GPIO1` | 0 / 1 | J9 header |
| 15 | `/CHRG_SOLAR` | 6 | solar-charge detect input |
| 16 | `1WIRE` | 7 | DS18B20 |
| 17 / 18 | `USB_DM` / `USB_DP` | 12 / 13 | native USB D−/D+ ← U11.6 / U11.4 |
| 19 | `GPIO14_LED` | 14 | status LED |
| 20 | `BATT_DIV_EN` | 15 | JTAG-select strap, held low by R26 — harmless |
| 22 | `GPIO8` | 8 | strap, R13 pull-up |
| 23 | `BOOT` | 9 | strap, R12 pull-up + SW2 + J10 |
| 24 / 25 | `I2C_SDA` / `I2C_SCL` | 18 / 19 | GPIO10/11 are not bonded out on the MINI-1/1U |
| 26 / 27 | `GPIO20` / `GPIO21` | 20 / 21 | J9 header |
| 28 | `ADS_DRDY` | 22 | DRDY falling-edge interrupt |
| 29 | `FACTORY_RESET` | 23 | TP13 — hold LOW at boot |
| 30 / 31 | `UART_RX` / `UART_TX` | 17 / 16 | U0RXD / U0TXD → SJ5 / SJ4 → J10 |

---

## Open items

Nothing in this document blocks layout. The remaining decisions and checks (RF path, BT1 holder, sourcing risks, bench verification) are tracked in [`README.md`](README.md) and [`fab_checklist.md`](fab_checklist.md). The resolved and obsolete datasheet-verification blockers (#1–#11) and the old "components still needing resolution" table are in [`history/design_history.md`](history/design_history.md).
