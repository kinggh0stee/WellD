# AGENTS.md — OpenCode Session Guide

Compact reference for agents working in this repo. For full architecture and hardware context see `CLAUDE.md`.

## Project

WellD — ESP32-C6 battery-powered well-level monitor. ESP-IDF **v6.0.1** only. One `app_main()` = one wakeup → read sensors → Zigbee report → deep sleep.

## Developer Commands

```bash
# First-time setup (edit the copied file before set-target: defaults only seed a new sdkconfig)
cp sdkconfig.defaults.local.example sdkconfig.defaults.local
idf.py set-target esp32c6

# Build / flash / monitor
idf.py build
idf.py -p /dev/ttyACM0 flash monitor  # PCB USB-C = native USB; dev-board UART ports are usually /dev/ttyUSB0
idf.py menuconfig          # WellD Configuration / WellD Sensor / WellD Zigbee submenus
idf.py fullclean           # nukes build/ and managed_components/

# Host tests (no ESP-IDF, runs in CI)
cmake -S test/host -B test/host/build
cmake --build test/host/build
ctest --test-dir test/host/build --output-on-failure

# On-device tests (needs hardware; CI only builds them)
idf.py -C test/sensor build flash monitor
idf.py -C test/welld_core build flash monitor

# Zigbee2MQTT converter tests
cd zigbee2mqtt && npm test
```

## Architecture Constraints (Load-Bearing)

- **Sensor reads must precede `zigbee_send()`** — the ADC is sensitive to 802.15.4 RF interference.
- **Battery source:** the MAX17048 fuel gauge (I²C 0x36, optional — probed at init, read-only) when `welld_gauge_reading_valid()` accepts its VCELL/SOC; otherwise the ADS1115 AIN2 divider, with the state of charge reported as unknown (−1). Voltage → EP2, state of charge → EP8 (sent just before EP2; the converter lets a valid EP8 own `battery`).
- **GPIO5 (VLOOP) HIGH for `CONFIG_WELLD_VLOOP_SETTLE_MS` (default/minimum 10 ms) before a 4–20 mA read, LOW immediately after.** (16 V rail settles through the Q3 load-disconnect P-FET into C22; raise it for slow-starting transducers.) Before that, `vloop_soft_start()` pulses the pin for ≈0.1 s (`CONFIG_WELLD_VLOOP_SOFT_START`, default on).
- **Two 4–20 mA loops, one VLOOP window:** `sensor_read_levels()` reads loop 1 (J4, AIN0 → EP1 `water_level`) and, only with `CONFIG_WELLD_LOOP2_ENABLED` (default off), loop 2 (J5, AIN1 → EP9 `water_level_2`, own range/offset `CONFIG_WELLD_SENSOR2_*`, no temperature compensation or rate). Both are in the RTC store-and-forward buffer.
- **Settings over Zigbee (fw ≥ 1.5.0):** cluster 0xFC10 on EP1 (attrs 0–4: loop 1 range cm, loop 1 offset cm, report interval s, loop 2 range/offset; ranges = the Kconfig ranges, `welld_setting_*` in welld_core). `main/settings.c` loads them from NVS (else Kconfig defaults) before the sensor reads, `zigbee_set_settings()` reports them each wakeup, `zigbee_settings_written()` returns coordinator writes, and main saves them after the send (never on the low-battery path). A new loop 1 range/offset invalidates the rate history. The converter keeps a set pending and writes it when the device's next report arrives.
- **Status LED D4 (GPIO14, `CONFIG_WELLD_STATUS_LED_ENABLED`, default on):** 20 ms heartbeat after the factory-reset check (before the ADC reads), 3 short = send failed, 2 long = not joined (`zigbee_not_joined()`), 5 fast = factory reset.
- **Spare input J7 (GPIO3, `CONFIG_WELLD_SPARE_INPUT_ENABLED`, default off):** contact read with the internal pull on for ~4 ms only (majority of 3) → EP10 `spare_input`.
- **Power-control outputs (GPIO5 VLOOP, GPIO15 BATT_DIV_EN) are driven LOW before `esp_sleep_config_gpio_isolate()`**; in deep sleep the pads float and the R27/R26 pull-downs hold the switches off. Every exit path goes through `enter_deep_sleep()`.
- **Minimum delays/timeouts must be tick-rate independent** — `CONFIG_FREERTOS_HZ=100`, so `pdMS_TO_TICKS(1) == 0`. Use `esp_rom_delay_us()` or `ticks_at_least_ms()` (sensor.c).
- **Zigbee network state lives in the `zb_storage` NVS partition** (`WELLD_ZB_STORAGE_PARTITION`). app_main initialises it; esp-zigbee-lib `abort()`s if it can't open it.
- **`zigbee_send()` blocks** until the cycle is resolved (sent/failed/OTA reboot), then parks the stack under `esp_zigbee_lock_acquire()` — never call `esp_zigbee_deinit()` from stack callbacks (the 2.x mainloop doesn't return). Steering runs only when factory-new.
- **No automatic network wipe.** `zb_fails` (namespace `"welld"`) is telemetry; from 3 consecutive failures the device backs off to `CONFIG_WELLD_SLEEP_MAX_SEC`. GPIO23 factory reset erases NVS + `zb_storage`.
- **OTA_FW_VERSION is derived from `PROJECT_VER`** in root `CMakeLists.txt` at build time. To release: bump `PROJECT_VER` only; never edit `OTA_FW_VERSION` directly.
- **OTA manufacturer/image type are hardcoded** (`0x1234` / `0x0001` in `components/zigbee/zigbee.c`). Do not wildcard to `0xFFFF`. Pack images with `tools/ota_image_create.py`; the 2.x client receives the raw `.zigbee` file and `welld_ota_parser` (welld_core) extracts the image.

## Testing Gotchas

- **Host tests reuse on-device test sources.** `test/host/CMakeLists.txt` compiles them with `-DHOST_BUILD`, which swaps `app_main()` for `main()` via `#ifdef HOST_BUILD` at the bottom of each test file.
- **Pure helpers only in `sensor_pure.c` and `welld_core.c`.** These files must stay free of NVS/ADC/log/freertos calls so they compile on any host.
- **`test/host/stub_sdkconfig/sdkconfig.h` mirrors Kconfig defaults.** Keep it in sync if `components/sensor/Kconfig` defaults change.
- **On-device test apps must use `EXTRA_COMPONENT_DIRS = "../../components/<component>"`** (specific component path, not the whole `components/` dir) — otherwise ESP-IDF discovers sibling components like `zigbee` and tries to build them outside their managed-dependency context.
- **Guard hardware-only test cases with `#ifndef HOST_BUILD`.**

## Dependency & Config Rules

- **Exact `==` pins** in `components/sensor/idf_component.yml` and `components/zigbee/idf_component.yml`. Bump one at a time and run a hardware build; expect API renames.
- **Config layering:**
  - `sdkconfig.defaults` — committed, holds invariant settings (flash size, Zigbee role).
  - `sdkconfig.defaults.local` — gitignored, user overrides; appended to `SDKCONFIG_DEFAULTS` by the root `CMakeLists.txt`. Regenerate with `idf.py set-target esp32c6` after editing.
  - `sdkconfig` — committed and regenerated by `menuconfig`. Updates land via PRs.
- **New tunables** go in the appropriate Kconfig menu with a `range` clause.

## Monorepo Boundaries

| Directory | Ownership |
|-----------|-----------|
| `main/` | Wake orchestration, NVS fail counter, RTC history, settings over Zigbee (`settings.c`), status LED (`status_led.c`) |
| `components/sensor/` | ADS1115, MAX17048 fuel gauge, DS18B20, battery divider, GPIO power control |
| `components/zigbee/` | esp-zigbee-lib wrapper, OTA client, BDB task |
| `components/welld_core/` | Pure helpers: rate-of-change, adaptive sleep, failure backoff, battery-reading classification (incl. fuel-gauge validity), settings ranges/validation, ZCL encoding, OTA file parser |
| `zigbee2mqtt/` | External converter (`welld.js`) and its Node tests |
| `test/host/` | Host CMake test runner (Unity v2.6.0) |
| `test/sensor/`, `test/welld_core/` | Standalone ESP-IDF test apps for on-device hardware |
| `hardware/pcb/` | KiCad 10 project — schematic complete, 4-layer 115 × 116 mm board laid out and DRC-clean; start at `hardware/pcb/README.md`. After schematic edits run `netlist_check.py` and `footprint_check.py` (both must pass); `history/` = superseded 2S-era docs |
| `hardware/case/` | OpenSCAD enclosure (`welld_case.scad`) and print-ready STLs; start at `hardware/case/README.md`. After a layout change re-export `board.stl` and run `part="fitcheck"`: an empty result is the pass |
| `docs/` | `installation.md` field installation guide; its pictures in `docs/install/` are rendered from the board by `gen_install_images.py` (re-run with KiCad's Python after any layout change) |

## Style Conventions

- One `static const char *TAG` per `.c` file, named for the component (`"main"`, `"sensor"`, `"zigbee"`).
- Component `REQUIRES` lists are minimal and explicit; prefer adding to `REQUIRES` over transitive includes.
- Guard ESP32-C6-specific code with `CONFIG_IDF_TARGET_ESP32C6`.

## Sub-Agent Routing

- **Parallel** (no shared files): `firmware-engineer` + `test-engineer` + `z2m-converter` + `case-engineer`
- **Sequential**: `pcb-engineer` → `firmware-engineer` (pin map) → `case-engineer` (dimensions)
- **Handoff contract**: PCB GPIO changes must update `components/sensor/sensor.c`, the Kconfig defaults (`components/sensor/Kconfig`, `main/Kconfig.projbuild`), and `CLAUDE.md` before any case work begins.

## CI

`.github/workflows/build.yml` runs eight jobs:
1. ESP-IDF build (esp32c6, v6.0.1) — builds firmware and packs `build/welld.ota.zigbee` with `tools/ota_image_create.py` (no artifact uploads — no third-party actions policy)
2. ESP-IDF build variants (matrix `features_on` / `features_off`, `.github/ci/sdkconfig.*` overlays) — compiles the non-default Kconfig paths
3. C static analysis (cppcheck) — fails on any warning across `main/` and `components/`
4. Version bump check (PR-only) — fails if firmware sources changed without bumping `PROJECT_VER`
5. Host unit tests (plain ubuntu-latest, ctest) — no ESP-IDF or hardware required
6. On-device test build (compile-only for `test/sensor` and `test/welld_core`)
7. Zigbee2MQTT converter tests (Node 20, `npm test`)
8. Schematic checks (`kicad/kicad:10.0.8` Docker image) — KiCad ERC at all severities, `hardware/pcb/netlist_check.py` and `hardware/pcb/footprint_check.py`
