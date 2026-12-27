# WellD PCB — KiCad 10 project

**Status (2026-12-25): ready to order.** `welld.kicad_pcb` is a 4-layer 115 × 116 mm board, fully routed (KiCad DRC: 0 errors, 0 unconnected, no schematic differences; ERC 0 violations), with a field-readable silkscreen, and the pre-production review is done (design change #27, then #28 to #30 on 2026-12-25 and #31 to #34 on 2026-12-26). `make_fab_outputs.py` writes the PCBWay package; what is left — the order-time checks and the first-article bench checks — is in `fab_checklist.md` sections 3 and 4.

## Files

| File | What it is |
|------|------------|
| `welld.kicad_pro`, `welld.kicad_sch` | KiCad 10 project and root sheet |
| `power` / `mcu` / `sensors` / `interfaces.kicad_sch` | The four sub-sheets (stub + label wiring, maintained in KiCad) |
| `welld.kicad_sym`, `WellD.pretty/` | Project symbol and footprint libraries (custom parts, the Espressif ESP32-C6-MINI-1/U symbol, the GDT land pattern) |
| `schematic_connections.md` | **Net-by-net wiring reference** and the pinout source of every custom symbol |
| `bom_footprints.md` | **BOM**: one row per part — value, footprint, MPN, verified LCSC number, reason |
| `placement_constraints.md` | **Layout rules**: must-be-near groups, must-be-apart distances, thermal pours, board edges |
| `fab_checklist.md` | Ordered path from here to boards on the bench, including the first-article test list |
| `kicad_wire_script.py` | The intended-net table (`NETS` / `NC_PINS`, from `schematic_connections.md`) that `netlist_check.py` checks against. It generated the first wiring; that generator was removed (2026-12-12) so it can't overwrite edits made in KiCad. Update the table by hand when a connection changes |
| `netlist_check.py` | Re-extracts connectivity from the sheet geometry and diffs it against that table |
| `footprint_check.py` | Checks every symbol's pin numbers against its footprint's pads (KiCad 10.0.0 library + `WellD.pretty`) |
| `welld.kicad_pcb`, `welld.kicad_dru` | The board (4 layers, 115 × 116 mm) and its custom design rules (0.5 mm surge clearance on the cable-side nets, one-spoke ground for J8/J10) |
| `silk_field.py` | PCB-editor scripting-console script: the field silkscreen (terminal and header pinouts, battery polarity, cell warning, ID block), then `silk_labels.py` |
| `silk_labels.py` | Places every reference label (1.0 mm, 0.8 mm where tight) and the function name of each test point, button and solder jumper |
| `fab_prep.py` | PCB-editor scripting-console script, run once before the first fab package: extends U6's antenna keep-out to the inner planes (In1/In2, so the internal-antenna MINI-1 still works as a drop-in), puts the drill/place origin at the board's bottom-left corner and keeps the H5 earth lug out of the position file |
| `make_fab_outputs.py` | Builds the PCBWay order package in `pcbway_production/` (gitignored): Gerber + drill zip, placement file, turnkey BOM, DRC report; refuses on a DRC error, a missing file or a BOM/placement mismatch |
| `make_pcbway_bom.py` | Writes the PCBWay turnkey BOM `pcbway_bom.csv` from the schematic (see `bom_footprints.md`) |
| `3dmodels/make_gdt_step.py` | Writes the simplified TDK T83-A90X gas-tube STEP model (KiCad's library has none) |
| `3dmodels/` | STEP models for parts KiCad's library lacks (its README lists the placements) |
| `kicad_place_script.py` | Retired (2026-12-12). It gave the first layout a rough starting spread of all footprints; pasted into the routed board it would have moved every part, so its moves were removed and it only prints a notice. The old positions are in git history |
| `sim/loop_limiter.cir` | ngspice deck for the loop current limiter (design change #21) |
| `sim/vloop_start.py`, `sim/usb_plugin.py` | ngspice models of the 16 V start from a weak cell (#32, #34) and of the USB plug-in spike (#33) |
| `history/` | Superseded documents (2S design, early reviews, the old KiCad guide) — decision record only |

Installation pictures for [`docs/installation.md`](../../docs/installation.md) are rendered from this board by `docs/gen_install_images.py`.

## Checks

Run both after any schematic edit (they need only Python 3; `footprint_check.py` downloads the KiCad footprints it needs once, or uses a local KiCad install via `--kicad-footprints`):

```bash
python3 hardware/pcb/netlist_check.py      # 510 pins / 96 nets / 0 mismatches
python3 hardware/pcb/footprint_check.py    # 187 symbols — every pin has its pad
```

KiCad 10.0.8 ERC (2026-12-12): **0 errors, 0 warnings**. CI runs the same ERC (all severities) and both scripts on every push and pull request, in the *Schematic checks* job (KiCad's 10.0.8 Docker image), so a change that breaks one of them fails the build.

**Reading the schematic.** Every sheet is laid out in labelled functional blocks (a blue heading per block: USB input, solar charger, battery protection, boost, ADC, loop channels, 1-Wire, spare I/O, ...), with no overlapping parts, labels or fields. Rails use global labels (`+3V3`, `GND`, `VBAT` ...), signals that cross sheets use hierarchical labels, and everything else uses local labels on short stubs. The root sheet shows the four sheets with their pin names inside each box and the net labels outside. The re-layout (2026-12-06) changed no connection: the kicad-cli netlist is identical before and after. `welld.kicad_sym` opens in KiCad 10.0.8: until 2026-12-06 its header carried the schematic format number (20260306, written by the May generator script) instead of the symbol-library one (20251024), so KiCad refused to load it.

## Design decisions settled before layout (2026-12-01)

1. **Antenna: external, through the case (decision 2026-12-06).** U6 is the **ESP32-C6-MINI-1U-H4**: its W.FL / MHF3 socket (third generation, smaller than U.FL) takes a W.FL → SMA-jack bulkhead pigtail to a 2.4 GHz antenna on the case wall, for range at a wellhead. The board carries no RF trace or connector. It sits on KiCad's `RF_Module:ESP32-C6-MINI-1` footprint (the MINI-1 and MINI-1U share the pads), whose courtyard keeps Espressif's 15 mm antenna keep-out, so a board can still be built with the internal-antenna **ESP32-C6-MINI-1-H4** instead.
2. **BT1: MYOUNG BH-18650-B1BA002** (LCSC C2988620) on a project footprint drawn from MYOUNG's drawing. It replaced the Keystone 1042 (not stocked by LCSC) on 2026-12-06; the earlier note that it did not fit (82.6 mm pitch) was a misreading — the drawing gives 79.26 ± 0.30 mm.
3. **Sourcing:** name-brand parts for a small, long-life run (design change #30, 2026-12-25), all in stock at LCSC. Q6 is the **AOS AO8810** (same TSSOP-8 pinout as the FS8205A — datasheet-checked). J4–J7/J12 are Phoenix Contact MC 1,5 headers on the project footprints first drawn for DEGSON's copy (Ø1.40 mm drill, same pins). What changed, what was kept and why: `bom_footprints.md`, *Quality review*.
4. **Surge protection fitted (design change #25, 2026-12-06).** GDT1/GDT2 are 3-electrode 90 V TDK T83-A90X tubes from both lines of each loop to a new **EARTH** net, with a 10 Ω pulse-proof resistor (R70–R73) between each terminal and its TVS so the tube actually fires before the TVS is overloaded. **H5** is an M4 earth lug at the cable edge for a bond wire to a steel well casing (left empty on a dug well), joined to the tubes by a 3 mm bottom-layer track (#29); R74 (0 Ω) ties board GND to EARTH — remove it to float the board. The DS18B20 probe cable (J6, up to 5 m down the well) gets the same tube (GDT3) with pulse-proof series resistors R75 (220 Ω, data) and R28 (100 Ω, VCC), and the spare terminal J7 gets the same again (GDT4, R77 220 Ω to GPIO3 clamped by D12's spare channel, R76 100 Ω supply feed — spare-sensor budget ≤ 5 mA).
5. **Original plan restored (design change #24, 2026-12-02).** A recheck against the first design brief found five items dropped along the way; all are back: (a) **charger interlock** — while the solar charger is charging, Q12/Q13 hold the TP4056's CE low, so the two chargers never add up; it is in hardware (the brief used GPIO4, which would release it whenever the MCU sleeps), and a flat cell can never lock out USB charging; (b) **USB charge ≈580 mA** (R65 2 kΩ, was ≈1 A); (c) **solar charge 500 mA** (R19 0.24 Ω, was 1.2 A); (d) **RT9080-33GJ5 LDO** — 2 µA Iq like the brief asked for, but 600 mA: the module's full-power 802.15.4 TX peak (≈305 mA) is more than the brief's TPS7A0533 (200 mA) or the HT7333-A (250 mA) could supply; (e) **MAX17048 fuel gauge** (U10, I²C 0x36) — the firmware's primary battery source and the state of charge on Zigbee EP8, with the AIN2 divider as fallback.

Choices from the 2026-11-28 pass, easy to revisit: SW1/SW2 C&K KSC641JLFS (IP67, J-lead); L1 Vishay IFSC1515AHER4R7M01 (Isat ≈2 A); J4–J7/J12 Phoenix Contact MC 1,5 pluggable headers (project footprints) with FMC 1,5 push-in plugs.

Channel 2 (J5, AIN1) is read by firmware ≥ 1.4.0 built with `CONFIG_WELLD_LOOP2_ENABLED` (Zigbee EP9, `water_level_2`).

## Layout procedure (KiCad 10)

This is how the current board was made (2026-12-06), kept as the procedure for a re-layout. The result: cables along the bottom edge (J12 solar, J7 spare, J6 probe, H5 earth lug, J4/J5 loops, each behind its gas tube and series resistors), the 18650 holder across the middle, U6 in the top-right corner with the PROG header and buttons beside it, USB-C on the left edge, I²C/GPIO headers along the top; M3 holes H1/H2 at the bottom corners, H3 top-left, H4 on the right edge below the antenna.

1. **Open and check.** Open `welld.kicad_pro`; let KiCad 10 re-save the sheets. Run **ERC**. Expected, waivable: "input pin not driven" on passive-driven analog inputs (ADS1115 AINx, FB pins) and style warnings on generated label placement. Anything else is a finding — fix it in the schematic, re-run `netlist_check.py` and `footprint_check.py`.
2. **Board setup** (PCB editor → Board Setup), before importing: **4 layers** (F.Cu signal / In1 solid GND / In2 power / B.Cu signal), 1.6 mm FR-4 **Tg 170**, 1 oz copper on all four layers (the board's stackup; 35 µm inner), **ENIG**, vias **tented**. Design rules inside PCBWay's standard process: 0.2 mm track / 0.2 mm clearance for signals, vias 0.3 mm drill / 0.6 mm pad. Net classes: **Power** (VBAT, VBAT_RAW, BATT_N, VUSB, VUSB_IN, VSOLAR, VSOLAR_IN, SOLAR_SW, SOLAR_FW, CN_CS, VLOOP, VLOOP_SW, VLOOP_L, GND) ≥ 0.5 mm; **Loop** (VLOOP_CH2, LOOP_PWR_CH1/2, LIM_E_CH1/2) ≥ 0.4 mm; default 0.2 mm.
3. **Import.** Tools → Update PCB from Schematic (F8): expect 188 footprints (176 parts, plus the test points and solder jumpers that only exist on the board) and no errors (no missing footprints, no unmatched pins — that is what `footprint_check.py` guarantees).
4. **Starting spread.** For the first layout, `kicad_place_script.py` (pasted into Tools → Scripting Console) gave every footprint a rough starting position around a ≈100 × 60 mm board (the first, 2-layer outline); the current placement was done by hand, group by group. The script is retired (2026-12-12) and now only prints a notice, so it can't move parts on the routed board.
5. **Place** by the groups in `placement_constraints.md`: U6 with its antenna end at a board edge (ideally overhanging it) and its keep-out courtyard clear, battery carrier band along one long edge, field connectors along the opposite long edge, USB-C on a short edge; the boost hot loop, the solar buck hot loop, the ADS1115 analog island ≥ 20 mm from the boost, the TP4056 thermal pour, the loop limiters with ≥ 1 cm² collector copper, the MAX17048 with its VDD/GND sense routed straight to the cell side.
6. **Outline.** Draw Edge.Cuts around the finished placement. Add mounting holes (4 × `MountingHole:MountingHole_3.2mm_M3`) where the enclosure can reach them, and three fiducials (`Fiducial:Fiducial_1mm_Mask2mm`, board-only) near the corners.
7. **Route** power first (short, wide; the hot loops in `placement_constraints.md`), then the Kelvin sense pair to R19, then signals. In1 is a solid GND plane and In2 the VBAT plane (stopping short of the cable band); top and bottom get GND pours stitched to In1 on a ≈5 mm grid, none in the cable band. On 4 layers the old 2-layer rule "no pour under L1/L4" is dropped: the unbroken In1 plane under the inductors is the better return path. Draw a **rule area (keep-out: tracks, vias, pours; all layers)** over U6's antenna and the keep-out region its courtyard marks — the courtyard only stops other parts, not copper.
8. **Silkscreen.** Tools → Scripting Console: `exec(open(r".../hardware/pcb/silk_field.py").read())`, then save. It (re)builds the field texts in the group `field_silk` and places every label; re-run it after moving parts.
9. **DRC**, then outputs per `fab_checklist.md` (Gerbers + drill, BOM and placement files with DNP parts excluded).

Re-run `netlist_check.py` and `footprint_check.py` after KiCad first re-saves the sheets (to confirm nothing moved) and after any schematic edit during layout.
