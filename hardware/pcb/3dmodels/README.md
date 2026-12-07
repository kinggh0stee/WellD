# 3D models

STEP models for parts whose model KiCad 10's own 3D library lacks or only approximates. Paths are `${KIPRJMOD}/3dmodels/…` so the 3D view works from any clone.

| File | Used by | Source | Offset (x, y, z) mm | Rotation z |
|---|---|---|---|---|
| `ESP32-C6-MINI-1.STEP` | U6 (internal-antenna build, hidden) | Espressif, [`espressif/kicad-libraries`](https://github.com/espressif/kicad-libraries) | (−6.55, −5.6, 0.5) | 0 |
| `ESP32-C6-MINI-1U.STEP` | U6 (fitted MINI-1U, shown) | same | (−6.75, 1.5, −8.45), rot x −90 | 0 |
| `HRO_TYPE-C-31-M-12.step` | J13 | LCSC/EasyEDA, C165948 | (0, −1.575, 0) | 180 |
| `Vishay_IFSC1515AH.step` | L1 | LCSC/EasyEDA, C844955 | 0 | 0 |
| `LUTE_1812L.step` | F2 | LCSC/EasyEDA, C19078727 | 0 | 0 |
| `Maxim_TDFN-8_2x2mm.step` | U10 | LCSC/EasyEDA, C2682616 | 0 | 90 |
| `TopPower_ESOP-8.step` | U12 | LCSC/EasyEDA, C16581 | 0 | 0 |
| `MYOUNG_BH-18650-B1BA002.step` | BT1 | LCSC/EasyEDA, C2988620 | 0 | −90 |
| `DEGSON_15EDGRC-3.5-02P.step` | J12 | LCSC/EasyEDA, C5160225 | (1.75, −3.35, 7.0) | 0 |
| `TDK_T83-A90X.step` | GDT1–GDT4 | Simplified, written by `make_gdt_step.py` from the footprint (TDK datasheet B88069X8300); also set in the `WellD.pretty` footprint | 0 | 0 |

Every placement was checked in a `kicad-cli pcb render`: IC pin-1 dimples sit at the footprint's pin-1 marker, J13's contacts land on their pads, and J12's body fills its outline. Top-down renders can't show height or which way a connector faces, so J12 was also checked side-on: this STEP is drawn with its body below z = 0 and needs a +7.0 mm z offset, and with rotation 0 its plug opening faces the board edge like J4–J7. BT1's model puts its locating peg in the footprint's NPTH hole and its moulded "+" at pad 1, which agrees with the footprint. LCSC's own BT1 footprint numbers the pads the other way round, so don't copy pad numbers from it.

TDK publishes no STEP for the T83 and LCSC has none, so `make_gdt_step.py` builds one from faceted solids: Ø8 × 10 mm ceramic body with end caps and the centre electrode, and the leads bent down and back under the body into their holes (`python3 make_gdt_step.py` rewrites it). It is only for the 3D view and the STEP export, close enough to check height (≈9.2 mm) and clearance.

The DEGSON 3-pin header (J4–J7, C5160226) has no LCSC model; those keep KiCad's Phoenix MC 1,5/3-G-3,5 model, whose outline is within 0.11 mm.

*Update Footprints from Library* resets a footprint's model to the library's; re-apply these entries afterwards. In KiCad a positive z rotation turns the model clockwise seen from above.

For other projects, install **Espressif KiCad Library** from KiCad's Plugin and Content Manager.
