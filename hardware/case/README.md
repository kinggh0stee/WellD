# WellD case

A sealed, 3D-printed ASA enclosure for the WellD board (rev A, 115 × 116 mm). Cable glands in the bottom wall, a breather vent, the antenna on top, a USB-C cable through a split gland, and ears for screws.

![The closed case](img/closed.png)

## Files

| File | What it is |
|------|------------|
| `welld_case.scad` | The parametric design (OpenSCAD 2026.12 or newer; the Manifold backend renders it in seconds) |
| `stl/welld_case_base.stl` | The base, already lying on its back for printing |
| `stl/welld_case_lid.stl` | The lid, already lying on its outer face for printing |
| `stl/welld_case_testfit.stl` | A one-hour test piece cut from the base; print it first (below) |
| `img/` | The renders on this page |
| `board.stl` | Not committed: the board model for the assembly views and the fit check (see below) |

![Exploded view with the board](img/exploded.png)

## Design

- **Size:** base 211 × 185 × 38 mm including the ears; lid 184 × 188 × 8 mm. Inside: 160 × 166 × 34 mm.
- **Inside layout:**
  - The board sits on four M3 standoffs, 8 mm above the back plate.
  - A 40 mm **cable chamber** below the board gives the field plugs, wire bends and gland nuts their room.
  - A 40 mm **column** on the left takes the USB-C cable from its gland down into J13, and has two zip-tie bars for a silica-gel pack.
- **Seal:** a 2 mm silicone cord in a groove in the lid, pressed by a tongue on the base's rim, 20 % compression. Eight M3 screws go into heat-set inserts in bosses *outside* the seal, so no screw hole leads inside. Pads under the lid stop it on the bosses, so the cord can't be over-squeezed. The lid overhangs the base by 1.5 mm all round as a drip edge.
- **Openings:** every hole is in a vertical wall and has a 45° roof, so it prints without support.

  | Where | Opening | For |
  |-------|---------|-----|
  | Bottom wall | 3 × M16×1.5 gland | SOLAR (J12), LOOP 1 (J4), LOOP 2 (J5) |
  | Bottom wall | 3 × M12×1.5 gland | SPARE (J7), PROBE (J6), EARTH (to H5) |
  | Left wall, 4 mm above J13's line | M20×1.5 split gland | USB-C cable, plugs already on |
  | Right wall, in the cable chamber | M12×1.5 hole | ePTFE breather vent (also where the transducer's vent tube breathes) |
  | Top wall, centre | 6.5 mm D-hole, 5.9 mm across the flat | SMA bulkhead of the antenna pigtail |

- **Earth lug:** the pillar under H5 holds a captive M4 nut, so the earth ring lug bolts on from the top.
- **The cell stays put:** three pads on the lid stop 1.5 mm above the top of the 18650 cell.
- **Mounting:** four ears on the back plate. Each has a 5.5 mm screw hole (M5 / #10). **The four holes are 197 mm apart across and 87 mm apart up and down**, wider than a 4×4 or 6×6 post, so on a post the case goes on a backing board ([installation guide, section 3](../../docs/installation.md#mount-the-case-on-a-wooden-post)). The 14 × 4 mm slots beside the holes were meant for hose clamps around a pipe; don't hang the case by them, because the band pulls on the thin plastic ears. Mount the case with the glands facing down.
- **Lid labels:** WellD, gh0stee.com, and the name of each opening above it (debossed).

![Section through the cell: board on its standoffs, holder, lid pads](img/section.png)

## Fit check

The design is checked against the real board, taken from the KiCad layout with every fitted part's 3D model. The check also covers "keep-out" volumes for what the board model doesn't contain:
- the 18650 cell;
- the field plugs, up to 18 mm past the board edge and 12.5 mm tall;
- the USB-C plug and its cable up to the gland;
- the gland, vent and USB lock nuts;
- the SMA bulkhead's body.

```bash
# from the repository root: the board model, origin at the board's bottom-left corner
kicad-cli pcb export stl hardware/pcb/welld.kicad_pcb -o hardware/case/board.stl --no-dnp --drill-origin --subst-models -f
cd hardware/case
openscad -D 'part="fitcheck"' -o fit.stl welld_case.scad
```

`ERROR: Current top level object is empty.` is the pass: nothing in the case touches the board, the cell, the plugs or the nuts, and no nut or SMA body touches the board. Anything else it writes to `fit.stl` is a collision. Checked 2026-12-07; to confirm the check works, try `-D cell_gap=-2` or `-D sma_z=10`, which both collide.

Other views: `part="assembly"`, `"exploded"`, `"open"` (no lid), `"section"` (cut through the cell) and `"testfit"`.

## Before you print: three things to measure

The model is built from the board file, but three bought items vary by vendor. Check them, and change the setting if needed:

| Check | Assumed | Setting |
|-------|---------|---------|
| Top of the 18650 cell above the board, cell in its holder | ≤ 21 mm (the lid pads stop 1.5 mm higher) | `cell_top` |
| USB-C plug plus its strain relief, straight out of J13 | ≤ 30 mm; the cable then bends 6 mm up to the gland | `gap_left` |
| The USB split gland's lock nut, across the flats | ≤ 27 mm | `nut_r()` |

## Test-fit print first

`stl/welld_case_testfit.stl` is cut from the real base, so it matches it exactly: the four board standoffs and the earth pillar on thin bars, plus two short pieces of wall with the SOLAR (M16), SPARE (M12) and USB (M20) holes, standing on small feet. About 25 g of ASA and an hour on the printer, with the same settings as below.

![Test-fit print](img/testfit.png)

With it you can check, before the 10-hour base:
1. **Hole spacing:** press two inserts in and lay the board on the standoffs. The holes must line up without pushing. If they're short by about 0.5 mm, the shrinkage compensation isn't set (see the table below).
2. **Inserts:** they go in straight, flush, and hold an M3 screw.
3. **Earth nut:** the M4 nut drops into the hex pocket and an M4 × 10 screw catches it through the earth lug.
4. **Glands:** an M16, an M12 and the M20 split gland screw in by hand, and their lock nuts tighten flat against the wall.

## Print

Settings for a Bambu P1S / X1C / H2D in ASA (enclosed printer, door closed):

| Setting | Value |
|---------|-------|
| Material | **ASA**: keeps its strength and colour for years in sun and heat. PETG only under a sun shield |
| Layer / nozzle | 0.2 mm / 0.4 mm |
| Walls | 5 loops: the walls are then solid, which is what keeps water out |
| Top / bottom | 6 / 6 layers |
| Infill | 25 % gyroid |
| Supports | None |
| Brim | 5 mm on the base; its corners lift first |
| Shrinkage | ASA shrinks about 0.5 %. Set it in the filament settings (Bambu Studio: *Filament → Shrinkage*, ≈ 99.5 %), or the board's 107 mm hole spacing comes out 0.5 mm short |

Print the base on its back and the lid on its outer face, as the STLs lie. The textured PEI plate gives the lid a good outer face, and the debossed labels read correctly from outside.

## Hardware

| Item | Qty | Notes |
|------|-----|-------|
| Heat-set inserts, M3 × 5.7 (OD 4.6, e.g. Ruthex RX-M3x5.7) | 12 | 8 for the lid, 4 for the board. 4.0 mm holes, 6.5 mm deep |
| Screws, M3 × 12, A4 stainless, button head | 8 | Lid |
| Screws, M3 × 6, A4 stainless, plus M3 washers | 4 + 4 | Board |
| M4 nut, A4 stainless | 1 | Captive in the pillar under H5; used only with an earth wire (steel casing) |
| M4 × 10 screw, A4 stainless, plus a spring washer | 1 | Earth ring lug on H5; steel casing only |
| Silicone cord, 2.0 mm solid (O-ring cord) | 0.7 m | Lid seal; buy 1 m |
| Cable glands, nylon IP68, M16×1.5 (cable 4–8 mm) | 3 | SOLAR, LOOP 1, LOOP 2; with their sealing washers. A dug well with one transducer needs 2 |
| Cable glands, nylon IP68, M12×1.5 (cable 3–6.5 mm) | 3 | SPARE, PROBE, EARTH. Come with the PCBWay order (BOM line SHIP5, HIWA M12*1.5, LCSC C128868) |
| Split cable gland, M20×1.5, IP67, for pre-terminated cables (e.g. PFLITSCH UNI Split Gland M20, polycarbonate), with the split seal insert for your USB-C cable's diameter | 1 | USB. Body, seal and dome nut all open, so it closes around a cable whose plugs are already on; no ordinary gland lets a USB-C plug through |
| Blanking plugs, M12×1.5 / M16×1.5 / M20×1.5 | as needed | For every opening nothing goes through. A dug well with one transducer: 1 × M16 (LOOP 2), 3 × M12 (SPARE, EARTH, PROBE), 1 × M20 (USB, if you skip the cable) |
| Breather vent, M12×1.5, ePTFE membrane, IP68 (e.g. GORE PolyVent M12) | 1 | Right wall. Lets the case breathe without letting water in, and stops condensation pumping in |
| USB-C cable, plus a silicone cap or sealed pouch for its outer end | 1 | Optional: stays installed through the split gland, see below. Updates go over Zigbee, so you can plug the hole and open the lid for the rare USB job |
| Silica-gel pack, 5–10 g | 1 | Tied to the bars in the left column; replace it at the yearly check |
| #10 × 1 in (or M5 × 25) stainless pan-head screws, with washers | 4 | Case to a backing board or a wall |

## Assemble

1. **Inserts:** press the 12 inserts in with a soldering iron at about 240 °C, flush with the surface. Before setting the four board inserts, lay the board on the standoffs: the holes must line up without pushing.
2. **Glands, vent, SMA:**
   - Fit each gland and the vent from outside, sealing washer outside and lock nut inside. Fit blanking plugs where no cable goes. The USB split gland goes on later, around its cable (step 5).
   - The pigtail's SMA bulkhead goes through the top wall from the inside, its flat against the hole's flat: hex body inside, O-ring or washer and nut outside.
3. **Earth nut:** drop the M4 nut into the hex pocket on top of the pillar under H5 *before* the board goes in.
4. **Board:** 4 × M3 × 6 with washers.
5. **USB cable:**
   - Plug the cable straight into J13 and lead it out through the hole in the left wall.
   - Build the split gland around the cable as its instructions show: body halves through the wall, lock nut inside, split seal insert around the cable, dome nut on. Leave the cable gently curved inside, not pulling on J13, and tighten the dome nut.
   - Keep the outer end capped. The case stays sealed either way; the cap only protects the plug. Without a cable, close the hole with an M20 blanking plug.
6. **Antenna:** click the pigtail's small W.FL (IPEX 3) plug onto the module's socket (straight down; never lever it). Screw the antenna onto the SMA outside.
7. **Field cables:** through their glands, into the plugs (push-in), plugs onto the headers. Leave a little slack in the chamber, then tighten the glands.
8. **Earth (steel casing only):** ring lug on H5 with the M4 × 10 and spring washer, into the captive nut.
9. **Cell and desiccant:** fit the cell (+ at the left end of the holder). Zip-tie the silica-gel pack in the left column.
10. **Seal:**
    - Press the silicone cord into the lid's groove without stretching it. Cut it to length so the ends butt together at the top edge, and join them with a drop of silicone-rated cyanoacrylate.
    - Fit the lid and tighten the eight screws in a cross pattern until the lid's pads meet the bosses. The pads set the compression; tighter does nothing.
11. **Mount** with the glands facing down (installation guide, section 3).

A quick leak test before the first install: close the case with the board out and every gland plugged, hold it under a running hose for a minute, and look for water.
