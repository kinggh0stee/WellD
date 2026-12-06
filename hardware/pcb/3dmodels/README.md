# 3D models

STEP models used by the board that KiCad 10's own 3D library does not ship.

| File | Used by | Source |
|---|---|---|
| `ESP32-C6-MINI-1.STEP` | U6 (fitted, shown) | Espressif, [`espressif/kicad-libraries`](https://github.com/espressif/kicad-libraries) `3dmodels/espressif.3dshapes/` |
| `ESP32-C6-MINI-1U.STEP` | U6 (external-antenna build, hidden) | same |

U6 uses KiCad's `RF_Module:ESP32-C6-MINI-1` footprint, whose pads sit 2.7 mm higher than in Espressif's own footprint, so the model offsets differ from Espressif's: MINI-1 (−6.55, −5.6, 0.5), MINI-1U (−6.75, 1.5, −8.45) rotated −90° about X. Paths are `${KIPRJMOD}/3dmodels/…` so the 3D view works from any clone.

Running *Update Footprints from Library* on U6 resets its model to KiCad's missing `ESP32-C6-MINI-1.step`; re-apply these entries afterwards.

For other projects, install **Espressif KiCad Library** from KiCad's Plugin and Content Manager instead: it carries every Espressif module's symbol, footprint and model.
