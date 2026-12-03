# CLAUDE.md

Guidance for Claude Code in this repository. It holds what the code cannot tell you quickly — the invariants that break things when violated, and where things live. Details are in the code comments (`main/main.c` documents every wake-cycle step where it happens), `README.md` (user-facing: GPIO map, Kconfig options, payload, OTA, operations) and `hardware/pcb/README.md`.

## Project

WellD is a battery-powered ESP32-C6 well-level monitor. Each wakeup it reads a 4–20 mA pressure transducer through an ADS1115 I²C ADC, the battery through a MAX17048 fuel gauge (cell voltage + state of charge; a battery divider on the ADS1115 is the fallback) and a DS18B20 temperature probe, reports as a Zigbee end device to Zigbee2MQTT, then deep-sleeps. ESP-IDF **v6.0.1**, RISC-V ESP32-C6 only (guard target-specific code with `CONFIG_IDF_TARGET_ESP32C6`; there is no plan to support other targets). The custom PCB is in `hardware/pcb/` (KiCad 10; schematic done, layout in progress).

## Commands

```bash
idf.py set-target esp32c6                                # first time, and after editing sdkconfig.defaults.local
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # local config (gitignored)
idf.py build
idf.py -p /dev/ttyACM0 flash monitor   # PCB USB-C = native USB; dev-board UART ports are usually /dev/ttyUSB0
idf.py menuconfig                      # WellD Configuration / WellD Sensor / WellD Zigbee
idf.py fullclean                       # nukes build/ and managed_components/

# Host unit tests — the only firmware tests CI runs (plain gcc, Unity v2.6.0 via FetchContent)
cmake -S test/host -B test/host/build && cmake --build test/host/build && ctest --test-dir test/host/build --output-on-failure

# On-device tests (need hardware to run; CI only builds them)
idf.py -C test/sensor build flash monitor
idf.py -C test/welld_core build flash monitor

# Zigbee2MQTT converter tests (Node built-in runner)
cd zigbee2mqtt && npm ci && npm test

# Schematic checks — after every schematic change (needs KiCad 10)
python3 hardware/pcb/check.py
```

### Test rules

- Host and device tests share one source: add cases to `test/welld_core/main/test_welld_core.c` / `test/sensor/main/test_sensor.c`. Each ends with an `#ifdef HOST_BUILD` block swapping `app_main()` for `main()`; guard NVS / hardware-only tests with `#ifndef HOST_BUILD`.
- Host-testable logic lives in `components/welld_core/welld_core.c` and `components/sensor/sensor_pure.c` — both must stay free of NVS / ADC / log / FreeRTOS calls. `sensor_pure.c` includes `sdkconfig.h`; the host stub `test/host/stub_sdkconfig/sdkconfig.h` mirrors the Kconfig defaults — keep it in sync when `components/sensor/Kconfig` defaults change.
- On-device test projects pull one component in with `EXTRA_COMPONENT_DIRS = "../../components/<component>"` — the specific path, never the whole `components/` dir (sibling components like `zigbee` would build outside their managed-dependency context).

## Firmware architecture

### Wake cycle (`main/main.c`) — one `app_main()` = one report; the order is load-bearing

1. RTC event log + reset reason (16-entry RTC ring; printing gated by `CONFIG_WELLD_RTC_LOG_PRINT_ENABLED`).
2. NVS init (erase + retry on `NO_FREE_PAGES` / `NEW_VERSION_FOUND`).
3. Factory reset: GPIO23 held LOW at boot erases NVS **and** the Zigbee network state, re-stamps only the proven-image marker, reboots factory-new (re-pairing needs permit-join). Otherwise init the `zb_storage` partition — esp-zigbee-lib `abort()`s if it cannot open it, so a failed init skips the send (counted as a failure) instead of crash-looping.
4. OTA rollback guard: an RTC boot counter, cleared by a successful send; 3 boots without one → `esp_ota_set_boot_partition()` to the other slot. Armed **only while the running image is unproven** (NVS `img_ok` holds the version of the last image that ever sent), so a coordinator outage never rolls back a good image; low-battery-skip wakeups un-count themselves.
5. Validate RTC structs by magic; advance the rate-history elapsed time by the previous sleep + active time before any exit path.
6. `sensor_i2c_init()` (I²C + ADS1115, optional MAX17048 probe, power GPIOs to safe idle) — before any sensor read.
7. Solar detect (GPIO6, active-low).
8. Read the fail counter (`zb_fails`) — telemetry (EP5) and backoff input only. **There is no automatic network wipe**: the stack resumes its stored membership when the coordinator returns; a wipe would orphan the device until permit-join.
9. **All sensor reads before the radio** (the ADC is sensitive to 802.15.4 RF). Battery first: the MAX17048's VCELL + SOC when `welld_gauge_reading_valid()` accepts them, else the AIN2 divider with SOC = −1. VLOOP (GPIO5) HIGH for `CONFIG_WELLD_VLOOP_SETTLE_MS` (default and minimum 10 ms) before any 4–20 mA read, LOW right after. A valid level is temperature-compensated for water density, *then* offset (`sensor_apply_level_offset()` — geometry, never density-scaled).
10. Low-battery guard: `welld_battery_state()` marks failed/implausible readings INVALID (< 2.0 V or > 125 % of `CONFIG_WELLD_BATT_FULL_MV`) → guard skipped, `RTC_EVT_BATT_INVALID`, EP2 = −1 (published as `null`). At or below `CONFIG_WELLD_BATT_EMPTY_MV`: skip the remaining reads, the send **and every NVS write** (flash programming below 2.7 V during a TX spike corrupts NVS), invalidate the rate history, un-count the boot attempt, sleep `CONFIG_WELLD_SLEEP_MAX_SEC`.
11. Rate of change from RTC history (previous valid level + all elapsed sleep and active time since); NaN without a prior valid reading.
12. `zigbee_send()` blocks until sent / failed / OTA reboot; it also sends the store-and-forward backlog and an OTA Query Next Image (an offered image downloads before it returns).
13. `welld_post_send_action()`: fail counter written only on change (RAM cache — flash wear); a failed reading goes into the 8-entry RTC store-and-forward buffer; success clears it and the boot counter.
14. RTC history updated only for a valid reading (`level_m >= 0`); otherwise elapsed time keeps accumulating.
15. Next sleep: `welld_adaptive_sleep_sec()` (when enabled and a rate exists) else `CONFIG_WELLD_SLEEP_DURATION_SEC`; from 3 consecutive failed sends, `welld_fail_backoff_sleep_sec()` stretches to `CONFIG_WELLD_SLEEP_MAX_SEC`. Stored in `s_history.pending_sleep_sec`.
16. **Every exit goes through `enter_deep_sleep()`** (DRDY ISR + I²C bus removed, VLOOP / BATT_DIV_EN LOW, GPIO isolate). Never call `esp_deep_sleep()` directly.

RTC state (`main/main.c`, each struct guarded by a magic constant — **bump the magic whenever a struct layout changes**): `s_history` (rate history), `s_store` (store-and-forward ring), `s_rtc_log` (event ring), `s_boot_attempts` (rollback counter).

### Components

- `main/` — orchestration only; owns the NVS fail counter and all RTC state.
- `components/welld_core/` — pure decision/math helpers, ZCL encoders and the streaming OTA file parser, zero ESP-IDF dependencies; `welld_nvs.h` holds every NVS namespace/key and the `zb_storage` label.
- `components/sensor/` — ADS1115 (0x48; AIN0 4–20 mA shunt, AIN2 gated battery divider, both ±4.096 V; single-shot 860 SPS with ALERT/DRDY in conversion-ready mode — Hi_thresh MSB = 1, Lo_thresh MSB = 0, the reverse of the reset values; falling-edge ISR, OS bit confirmed over I²C, 10 ms polling fallback), MAX17048 (0x36, optional, read-only, power-on defaults; kept only when VERSION reads 0x001X), DS18B20 (resolution passed as the 0–3 enum index; external power only), power GPIOs. Owns NVS keys `offset_cm` and `ds18b20_rom`.
- `components/zigbee/` — esp-zigbee-lib wrapper and `zb_task` (10 KB stack). BDB steering **only when factory-new** (steering an on-network node opens the network); stored membership resumes on `DEVICE_REBOOT`. **The stack is never torn down**: `esp_zigbee_deinit()` from its callbacks frees structures the mainloop still uses, so `zigbee_send()` stops its timers and parks `zb_task` by holding the Zigbee lock, and the caller deep-sleeps.

### GPIO map (PCB; all configurable in the `WellD Sensor` Kconfig menu)

| GPIO | Function |
|---|---|
| 4 | Spare (the solar-priority charger interlock is hardware-only) |
| 5 | VLOOP enable — MT3608B EN + load switch, HIGH = 16 V loop supply |
| 6 | Solar charging detect (CN3791 /CHRG, active-low) |
| 7 | DS18B20 1-Wire |
| 12 / 13 | Native USB D− / D+ → USB-C (console, programming) |
| 14 | Status LED (no firmware support yet) |
| 15 | Battery divider enable (HIGH ≥ 1 ms before the AIN2 read) |
| 18 / 19 | I²C SDA / SCL (ADS1115 + MAX17048) — GPIO10/11 are not bonded out on the MINI-1 module |
| 22 | ADS1115 ALERT/DRDY (open-drain, external pull-up) |
| 23 | Factory reset (LOW at boot) |

A GPIO change starts in the schematic, then updates `components/sensor/Kconfig` defaults, `components/sensor/sensor.c`, this table and `README.md`.

### Zigbee endpoints (firmware ↔ `zigbee2mqtt/lib/welld_convert.js` contract)

| EP | Value | Notes |
|---|---|---|
| 1 | Water level, m (Analog Input) | −1 = open loop / short → `null`. Also hosts Basic and the OTA Upgrade client |
| 2 | Battery V (gauge VCELL, else divider) | −1 = unknown → `null`. Registered with EP8 under `CONFIG_WELLD_BATT_REPORT_ENABLED` |
| 3 | Temperature (0x0402, int16 × 0.01 °C) | 0x8000 = invalid |
| 4 | Level rate, cm/h | Always registered (stable descriptor), reported only when finite |
| 5 | Failed sends before this report | Always reported |
| 6 | Device-side parent LQI (1–255) | 0 = unknown, never published (Z2M's `linkquality` is the coordinator's view) |
| 7 | Solar charging (0/1) | Always reported |
| 8 | Battery state of charge, % (MAX17048) | Sent immediately before EP2; −1 = unknown. The converter keeps EP2's voltage-derived % from overwriting a fresh SoC for 10 s |

Reports are unsolicited attribute reports to the coordinator (0x0000); a non-empty store-and-forward buffer is burst-reported first.

### OTA

- **Version:** `PROJECT_VER` in the root `CMakeLists.txt` (`"MAJOR.MINOR.PATCH"` → `0xMMmmPP00`, derived in `components/zigbee/CMakeLists.txt`, which fails loudly on a malformed value). To release, bump `PROJECT_VER` — never edit `OTA_FW_VERSION`. CI requires a bump for any change under `main/` or `components/`.
- **`OTA_MANUFACTURER_CODE = 0x1234`, `OTA_IMAGE_TYPE = 0x0001`** (`components/zigbee/zigbee.c`) are a security boundary against rogue OTA servers — **never wildcard them to 0xFFFF**. Pack images with `tools/ota_image_create.py --manufacturer-code 0x1234 --image-type 0x0001`.
- Client: the sleepy device asks each wakeup (Query Next Image). Blocks are slices of the raw `.zigbee` file; `welld_ota_parser` writes only the Upgrade Image element to flash. A download silent for `CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC` (240 s) is aborted; the rollback guard (wake step 4) covers images that crash before reporting.
- Partitions (`partitions.csv`): two 1.5 MB OTA slots + the 16 KB `zb_storage` NVS partition; `CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y` must stay. OTA cannot change the partition table — that needs a serial flash.

### Secure Boot V2

Enabled in `sdkconfig.defaults` (ECDSA-P256). The larger bootloader pushes the partition table to `0x10000` — keep `partitions.csv` and `CONFIG_PARTITION_TABLE_OFFSET` in agreement. CI builds are deliberately unsigned; `CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES` is enabled only in `sdkconfig.defaults.local` on the machine holding `secure_boot_signing_key.pem` (gitignored — never commit it).

### Configuration layering

- `sdkconfig.defaults` (committed) — only settings that must always hold: flash size, Zigbee role, watchdog, brownout, secure boot.
- `sdkconfig.defaults.local` (gitignored; `.example` template) — appended by the root `CMakeLists.txt`. Defaults only seed a **new** `sdkconfig`: regenerate with `idf.py set-target esp32c6` after editing.
- `sdkconfig` — committed, regenerated by `menuconfig`; updates land via PRs. `dependencies.lock` — committed.
- Kconfig menus: `main/Kconfig.projbuild` (WellD Configuration), `components/sensor/Kconfig` (WellD Sensor), `components/zigbee/Kconfig` (WellD Zigbee). Every option has a `range` clause.

### Dependency pinning

Exact `==` pins in `components/*/idf_component.yml`: `esp-zigbee-lib ==2.0.1` (bundles zboss; `CONFIG_ZB_SDK_1xx=y` provides the 1.x API layer), `onewire_bus ==1.1.1`, `ds18b20 ==0.3.1`. Their APIs churn between point releases: bump one at a time, build on hardware, expect renames.

## Conventions

- New tunables: Kconfig option with a `range`, a `README.md` row, a commented line in `sdkconfig.defaults.local.example`.
- User-visible changes: an entry under `[Unreleased]` in `CHANGELOG.md` (Keep a Changelog, SemVer).
- Component `REQUIRES` lists are minimal and explicit — add to `REQUIRES` rather than relying on transitive includes.
- One `static const char *TAG` per `.c` file, named for its component (`"main"`, `"sensor"`, `"zigbee"`).
- Style: `.clang-format` / `.editorconfig`; `.pre-commit-config.yaml` for local hooks.
- NVS namespace/key strings and the `zb_storage` label live only in `welld_nvs.h` — never inline the literals.
- Delays and timeouts must be tick-rate independent: `CONFIG_FREERTOS_HZ` is 100, so `pdMS_TO_TICKS(1)` is 0 and `vTaskDelay(pdMS_TO_TICKS(10))` can return after ≈0 ms. Use `esp_rom_delay_us()` for sub-tick waits and `ticks_at_least_ms()` (`components/sensor/sensor.c`) for blocking ones.
- `uint32_t` is `unsigned long` on the RISC-V toolchain and `-Werror=format` is on: print with `%lu` + `(unsigned long)` cast, or `PRIu32`.

## Hardware (`hardware/pcb/`)

- Start at `hardware/pcb/README.md` (status, settled decisions, layout procedure). Docs: `schematic_connections.md` (why it is wired as it is: design changes, net voltages, pinout sources), `bom_footprints.md` (BOM), `placement_constraints.md` (layout rules), `fab_checklist.md` (path to boards); `history/` is the superseded decision record.
- **The KiCad files are the source of truth.** Edit them in KiCad — the GUI or the KiCad MCP server — never by regenerating or text-patching them with scripts.
- **After every schematic change `python3 hardware/pcb/check.py` must pass:** KiCad ERC 0 violations at every severity; KiCad's netlist equal to the reviewed `netlist_golden.txt` (for an intended change, `--update-netlist` and commit the golden diff with it); every symbol pin has its pad. CI runs it in `kicad/kicad:10.0.8`.
- References always end in a number (`C_BST1`, not `C_BST`) — KiCad treats anything else as unannotated.
- 1S Li-ion (one 18650 in BT1, DW01A + 8205A protection) is a settled user decision — do not propose 2S or a pack.

### Electrical correctness gate — before layout work after any schematic change

1. Every active IC has its companion passives: feedback dividers, bootstrap caps, decoupling, pull-ups on open-drain pins (ADS_DRDY, I²C — never rely on internal pull-ups), EN/PG resistors per datasheet.
2. The design docs reflect any new or changed nets (the golden netlist is the connectivity record).
3. Ratings cover the operating range with ≥ 20 % margin: VBAT 3.0–4.2 V, VLOOP 16 V (16.7 V max), VUSB 5 V, VSOLAR ≤ 10 V, +3V3.
4. Charger set-points: CV ≤ 4.20 V for 1S. The CN3791 regulates 4.2 V internally (MPPT reference **1.205 V**); the TP4056 is fixed 4.2 V with I_CH = 1200 V / R_PROG. Name the exact part and datasheet revision for any divider math — the CN3722 that preceded the CN3791 had V_FB = 2.416 V, and confusing the two once put the computed pack voltage at ≈16.7 V.

(The gate exists because the first generated schematics had correct symbols but no wires and missing feedback/pull-up passives; nothing caught it until a senior review.)

## Agents and /improve

Everything runs in Claude Code — no external models. Agents live in `.claude/agents/`; spawn one only when a large task sits squarely in its domain (each starts cold — give it the context). Otherwise work directly.

| Agent | Owns |
|---|---|
| `pcb-engineer` | `hardware/pcb/` — KiCad via the KiCad MCP server / kicad-cli; reports GPIO, outline and BOM changes |
| `firmware-engineer` | `main/`, `components/` |
| `z2m-converter` | `zigbee2mqtt/` |
| `test-engineer` | `test/`; runs the host and converter tests |
| `ci-engineer` | `.github/workflows/` |
| `docs-writer` | `README.md`, `docs/` |
| `senior-reviewer` | read-only gate over `hardware/pcb/`, `main/`, `components/`; BLOCKED on any CRITICAL finding |

`/improve` (`.claude/commands/improve.md`) is the change cycle: scope → implement → the checks the change affects → docs → `senior-reviewer` gate. Ordering that matters: hardware before firmware when a GPIO moves; firmware before the converter when an endpoint changes.

## CI (`.github/workflows/build.yml`)

Eight jobs, no third-party actions (inline git checkout; tools run via `docker run`): ESP-IDF build in `espressif/idf:v6.0.1` (also packs `build/welld.ota.zigbee` with codes read from `zigbee.c`, and fails if signed-binary config leaks in); build variants (`.github/ci/sdkconfig.features_on` / `features_off` overlays, so non-default Kconfig paths compile); cppcheck (fails on any finding); version-bump check (PRs); host unit tests; on-device test builds; converter tests (Node 20); schematic checks (`hardware/pcb/check.py` in `kicad/kicad:10.0.8`). Build outputs are not uploaded (that would need a third-party action).
