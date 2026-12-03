---
description: WellD improvement cycle — make a change, run the checks it affects, update its docs, then the senior-review gate.
---

Run a WellD improvement cycle for: $ARGUMENTS

## 1. Scope

Work out which areas the change touches from the request and `git status` / `git diff master...HEAD --stat`: **hardware** (`hardware/pcb/`), **firmware** (`main/`, `components/`), **converter** (`zigbee2mqtt/`), **tests**, **CI**, **docs**. Ask the user only if the request itself is ambiguous.

## 2. Implement

Do the work directly. Delegate to a domain agent only when the change is large and sits squarely in one domain — `pcb-engineer` (hardware), `firmware-engineer`, `z2m-converter`, `test-engineer`, `ci-engineer`, `docs-writer` — and give it the full context it needs; it starts cold. Domains with no shared files may run in parallel. Order when several are involved:

- **Hardware first.** A GPIO change must reach firmware (`components/sensor/Kconfig` defaults, `components/sensor/sensor.c`, the GPIO table in `CLAUDE.md` and `README.md`) before anything else depends on it.
- **Firmware → converter.** A new or changed Zigbee endpoint changes `zigbee2mqtt/lib/welld_convert.js` and its tests in the same cycle.
- Any change under `main/` or `components/` bumps `PROJECT_VER` in the root `CMakeLists.txt` (CI enforces it).

## 3. Check — only what the change affects, and report each result

| Changed | Run |
|---|---|
| `hardware/pcb/` schematic | `python3 hardware/pcb/check.py` — ERC 0, netlist = golden (`--update-netlist` for an intended change; show the golden diff), pins = pads |
| `main/`, `components/` | host tests: `cmake -S test/host -B test/host/build && cmake --build test/host/build && ctest --test-dir test/host/build --output-on-failure` (an `idf.py build` too when ESP-IDF is available — otherwise say CI will build it) |
| `zigbee2mqtt/` | `cd zigbee2mqtt && npm test` |

A failing check stops the cycle: report it; do not paper over it.

## 4. Docs

User-visible changes get an `[Unreleased]` entry in `CHANGELOG.md`. Keep the matching tables current — `README.md` (GPIO map, config options, payload, HA entities), `hardware/pcb/` docs (design-change row, BOM, placement rules, fab checklist) and `CLAUDE.md` where an invariant it states changed. New Kconfig options get a `README.md` row and a commented line in `sdkconfig.defaults.local.example`.

## 5. Senior review (gate)

If `hardware/pcb/`, `main/` or `components/` changed, spawn `senior-reviewer` last and include its full report. **BLOCKED** (any CRITICAL finding) means the cycle is not complete — surface the findings and stop.

## 6. Summary

What changed, each check run and its result, the docs updated, the reviewer's verdict, and anything left open.
