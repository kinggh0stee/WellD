# WellD PCB — KiCad 10 project

**Status (2026-12-03): the schematic is complete, ERC-clean and machine-checked, the pre-layout decisions are settled (below), and PCB layout has not started** — there is no `welld.kicad_pcb` yet; KiCad creates it the first time the PCB editor is opened from the project.

## Files

| File | What it is |
|------|------------|
| `welld.kicad_pro`, `welld.kicad_sch` | KiCad 10 project and root sheet |
| `power` / `mcu` / `sensors` / `interfaces.kicad_sch` | The four sub-sheets — **the source of truth**: edit them in KiCad (GUI or the KiCad MCP server) |
| `welld.kicad_sym`, `WellD.pretty/` | Project symbol and footprint libraries (custom parts, the Espressif ESP32-C6-MINI-1/U symbol, the GDT land pattern) |
| `netlist_golden.txt` | The **reviewed netlist** — KiCad's export of every net, pin, no-connect and part (value / footprint / DNP). Never hand-edited; `check.py --update-netlist` rewrites it |
| `check.py` | The schematic checks (below) |
| `schematic_connections.md` | **Why the circuit is wired the way it is** — design changes, net voltages, subsystem notes, the pinout source of every custom symbol |
| `bom_footprints.md` | **BOM**: one row per part — value, footprint, MPN, verified LCSC number, reason |
| `placement_constraints.md` | **Layout rules**: must-be-near groups, must-be-apart distances, thermal pours, board edges |
| `fab_checklist.md` | Ordered path from here to boards on the bench, including the first-article test list |
| `kicad_place_script.py` | PCB-editor scripting-console script: a rough starting spread of all footprints (layout step 4; delete it once the placement exists) |
| `sim/loop_limiter.cir` | ngspice deck for the loop current limiter (design change #21) |
| `history/` | Superseded documents (2S design, early reviews, the old KiCad guide) — decision record only |

## Checks

Run after every schematic edit — CI runs the same script in KiCad's official `kicad/kicad:10.0.8` image:

```bash
python3 hardware/pcb/check.py                    # needs KiCad 10 (kicad-cli) and Python 3
python3 hardware/pcb/check.py --update-netlist   # after a deliberate connectivity / part change
```

1. **ERC** must report **0 violations** at every severity — there is no waiver list.
2. **Netlist:** KiCad's netlist export must equal `netlist_golden.txt`. When it doesn't, the diff is printed. If the change was intended, re-run with `--update-netlist` and commit the golden diff together with the schematic change — reviewers read that diff, not the `.kicad_sch` noise.
3. **Footprints:** every symbol pin has a pad of the same number (an unmatched pin silently loses its net at import) and every named pad has a pin.

## Design decisions settled before layout (2026-12-01)

1. **Antenna: on-module PCB antenna.** U6 is the **ESP32-C6-MINI-1-H4** on KiCad's `RF_Module:ESP32-C6-MINI-1` footprint, whose courtyard includes Espressif's 15 mm antenna keep-out. The SMA edge connector J3 was removed: no RF copper on the board. The MINI-1U (U.FL port) has the same pads, so a board that needs more range can be built with the **ESP32-C6-MINI-1U-H4** instead, plus a U.FL → SMA-jack bulkhead pigtail through the hole planned in the case for an external antenna. Only one of the two modules is fitted, so the antenna keep-out stays in the layout either way.
2. **BT1: Keystone 1042** on KiCad's own land. It is not stocked by LCSC, so PCBWay sources it (global sourcing) or it is consigned. The LCSC MYOUNG BH-18650-B1BA002 does not fit this land (pads 82.6 mm vs 79.4 mm apart).
3. **Sourcing:** Q6 is now the **HXY 8205A** (LCSC C5148694, ≈17 k in stock; same TSSOP-8 pinout as the FS8205A it replaces — datasheet-checked). L_SOLAR1 is back in stock at LCSC (≈2.9 k). J4–J7 (Phoenix 1844223) stay — LCSC holds only a handful, so they go through PCBWay global sourcing like BT1.
4. **GDT1/GDT2** stay as DNF footprints for site-specific fitting (long, buried or aerial cable runs).
5. **Original plan restored (design change #24, 2026-12-02).** A recheck against the first design brief found five items dropped along the way; all are back: (a) **charger interlock** — while the solar charger is charging, Q12/Q13 hold the TP4056's CE low, so the two chargers never add up; it is in hardware (the brief used GPIO4, which would release it whenever the MCU sleeps), and a flat cell can never lock out USB charging; (b) **USB charge ≈580 mA** (R_PROG1 2 kΩ, was ≈1 A); (c) **solar charge 500 mA** (R19 0.24 Ω, was 1.2 A); (d) **RT9080-33GJ5 LDO** — 2 µA Iq like the brief asked for, but 600 mA: the module's full-power 802.15.4 TX peak (≈305 mA) is more than the brief's TPS7A0533 (200 mA) or the HT7333-A (250 mA) could supply; (e) **MAX17048 fuel gauge** (U10, I²C 0x36) — the firmware's primary battery source and the state of charge on Zigbee EP8, with the AIN2 divider as fallback.

Choices from the 2026-11-28 pass, easy to revisit: SW1/SW2 C&K KSC641JLFS (IP67, J-lead); L1 Vishay IFSC1515AHER4R7M01 (Isat ≈2 A); J4–J7/J12 Phoenix MC 1,5 pluggable headers.

Known firmware gap, not a layout blocker: channel 2 (J5, AIN1) is fully wired but the firmware reads only channel 1.

## Layout procedure (KiCad 10)

1. **Open and check.** ✅ Done 2026-12-03 from the command line (ERC 0 violations; design change #25 in `schematic_connections.md`). When the project is first opened in the KiCad GUI, let it re-save the sheets and re-run `check.py` — it must still pass with no golden diff.
2. **Board setup.** Net classes and rules are in `welld.kicad_pro` (✅ 2026-12-03): **Default** 0.2 mm track / 0.2 mm clearance, vias 0.6 mm pad / 0.3 mm drill; **Power** ≥ 0.5 mm, vias 0.8 / 0.4 mm (GND, VBAT, VBAT_RAW, VUSB, VUSB_IN, VSOLAR, VSOLAR_IN, VLOOP and `/power/` BATT_N, SOLAR_SW, SOLAR_FW, CN_CS, VLOOP_SW, VLOOP_L); **Loop** ≥ 0.4 mm (`/VLOOP_CH2`, `/sensors/` LOOP_PWR_CH1/2, LIM_E_CH1/2). Assignments use KiCad's exact net names (sheet-local nets carry their sheet path) and are recorded per net in `netlist_golden.txt`, so `check.py` flags any class change. Project minimums: 0.2 mm track and clearance, 0.3 mm drill, 0.5 mm copper-to-edge — inside any standard 2-layer process. The stackup is set when the board file is created: KiCad's default 2-layer stackup (1.6 mm FR-4, 35 µm = 1 oz copper) is the target — confirm it in Board Setup → Physical Stackup after import.
3. **Import.** Tools → Update PCB from Schematic (F8): expect 168 footprints and no errors (no missing footprints, no unmatched pins — that is what `check.py` guarantees).
4. **Starting spread.** Tools → Scripting Console, paste `kicad_place_script.py`. Positions are rough starting points around a ≈100 × 60 mm board.
5. **Place** by the groups in `placement_constraints.md`: U6 with its antenna end at a board edge (ideally overhanging it) and its keep-out courtyard clear, battery carrier band along one long edge, field connectors along the opposite long edge, USB-C on a short edge; the boost hot loop, the solar buck hot loop, the ADS1115 analog island ≥ 20 mm from the boost, the TP4056 thermal pour, the loop limiters with ≥ 1 cm² collector copper, the MAX17048 with its VDD/GND sense routed straight to the cell side.
6. **Outline.** Draw Edge.Cuts around the finished placement. Add mounting holes (e.g. 4 × `MountingHole:MountingHole_3.2mm_M3`) at positions agreed with the enclosure, and fiducials if the assembler asks for them.
7. **Route** power first (short, wide; the hot loops in `placement_constraints.md`), then the Kelvin sense pair to R19, then signals. GND pour on both layers with via stitching; no pour under L1 or L_SOLAR1. Draw a **rule area (keep-out: tracks, vias, pours; all layers)** over U6's antenna and the keep-out region its courtyard marks — the courtyard only stops other parts, not copper.
8. **DRC**, then outputs per `fab_checklist.md` (Gerbers + drill, BOM and placement files with DNP parts excluded).

Re-run `check.py` after any schematic edit during layout.
