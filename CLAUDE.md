# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

WellD is an ESP32-C6 battery-powered well-level monitor. Each wakeup it reads a 4–20 mA pressure transducer through an ADS1115 I²C ADC, the battery through a MAX17048 fuel gauge (cell voltage + state of charge; a battery divider on the ADS1115 is the fallback), reads a DS18B20 temperature probe, joins a Zigbee HA network as an end device, reports to Zigbee2MQTT, then deep-sleeps. Built with ESP-IDF **v6.0.1** for the RISC-V ESP32-C6.

## Commands

```bash
# First-time setup. Copy and edit the local config (gitignored) before set-target:
# defaults only seed a new sdkconfig
cp sdkconfig.defaults.local.example sdkconfig.defaults.local
idf.py set-target esp32c6

# Build / flash / monitor
idf.py build
idf.py -p /dev/ttyACM0 flash monitor  # PCB USB-C = native USB; dev-board UART ports are usually /dev/ttyUSB0
idf.py menuconfig          # WellD Configuration / WellD Sensor / WellD Zigbee submenus
idf.py fullclean           # nukes build/ and managed_components/
```

### Tests

Three test layers:

**Host (`test/host/`)** — plain CMake project, plain gcc, runs in CI. Reuses the on-device test sources as-is with `-DHOST_BUILD` (each test file ends with an `#ifdef HOST_BUILD` block that swaps `app_main()` for `int main(void)`). Compiles `welld_core.c` and `sensor_pure.c` (both host-clean — no NVS/ADC/log/freertos), links against Unity (fetched via `FetchContent` to `v2.6.0`):

```bash
cmake -S test/host -B test/host/build
cmake --build test/host/build
ctest --test-dir test/host/build --output-on-failure
```

These are the only firmware tests CI actually runs. Add new test cases to the on-device test files (`test/welld_core/main/test_welld_core.c`, `test/sensor/main/test_sensor.c`) — host and device share the same source. Guard NVS / hardware-only tests with `#ifndef HOST_BUILD`.

**On-device (`test/<component>/`)** — standalone ESP-IDF projects that pull a single component in via `EXTRA_COMPONENT_DIRS = "../../components/<component>"` (must be the specific component path, not the whole `components/` dir — otherwise ESP-IDF discovers sibling components like `zigbee` and tries to build them outside their managed-dependency context). Cover NVS round-trips and 1-Wire / I²C paths that the host runner can't:

```bash
idf.py -C test/sensor build flash monitor       # runs UNITY_BEGIN()/UNITY_END() over serial
idf.py -C test/welld_core build flash monitor
```

CI only **builds** the on-device tests (no QEMU); they need real hardware to run.

**Z2M converter (`zigbee2mqtt/test/`)** — Node's built-in test runner against the pure conversion logic in `zigbee2mqtt/lib/welld_convert.js`:

```bash
cd zigbee2mqtt && npm ci && npm test
```

Pure functions intended for host testing belong in `components/sensor/sensor_pure.c` or `components/welld_core/welld_core.c` — both translation units must stay free of NVS/ADC/log/freertos calls so they compile on any host. `sensor_pure.c` includes `sdkconfig.h`; the host harness provides a stub at `test/host/stub_sdkconfig/sdkconfig.h` that mirrors the Kconfig defaults — keep it in sync if `components/sensor/Kconfig` defaults change.

## Architecture

### Wake-cycle flow (`main/main.c`)

One `app_main()` = one report. The order matters and is load-bearing:

1. **RTC event log + boot reason** — a 16-entry RTC-memory ring buffer records structured events (boot, sensor OK, send, fail, low-battery skip, OTA abort, factory reset, brownout, watchdog, invalid battery reading, settings saved, crash). Printing on wakeup is gated behind `CONFIG_WELLD_RTC_LOG_PRINT_ENABLED` (default off).
2. **NVS init** — the default `nvs` partition (erase + retry on `NO_FREE_PAGES` / `NEW_VERSION_FOUND`).
3. **Factory reset check, then Zigbee storage** — `CONFIG_WELLD_FACTORY_RESET_GPIO` (default 23, internal pull-up) held LOW at boot erases NVS **and** the Zigbee network state, re-stamps only the proven-image marker, and reboots factory-new (it then steers and needs permit-join). Otherwise the stack's dedicated `zb_storage` NVS partition is initialised (same erase + retry). esp-zigbee-lib `abort()`s at start-up if it cannot open that partition, so when its init fails the wakeup skips the send (counted as a failure) instead of crash-looping. Then the status LED heartbeat (`main/status_led.c`, one 20 ms flash on GPIO14, `CONFIG_WELLD_STATUS_LED_ENABLED`, default on; the factory reset flashes 5× before rebooting) — dark again long before the ADC reads.
4. **OTA rollback guard** — an RTC boot-attempt counter (`welld_boot_attempt()`, tied to the running image's ELF hash) increments each boot and is cleared on a successful Zigbee send. At 3 consecutive boots without a send, `esp_ota_set_boot_partition()` rolls back to the inactive partition (protects against a broken OTA image that crashes before reporting). Anything that crashes ahead of the guard is the bootloader's job (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`): once the counter is written, `image_confirm_started()` marks the new image valid so that the bootloader's single attempt doesn't undo a good update. The counter is **armed only while the running image is unproven**: NVS key `"img_ok"` stores the version string of the last image that ever sent successfully, so a coordinator outage can never roll back a known-good image, and low-battery-skip wakeups un-count themselves (they never attempt a send).
5. **RTC struct validation** — each RTC struct carries a magic constant; a mismatch (cold boot, or an OTA that changed the layout) zeroes the struct. **Bump the magic whenever you change an RTC struct layout.** The `RTC_NOINIT_ATTR` structs also carry a checksum: check them with `welld_rtc_valid()` and call `welld_rtc_seal()` after every change. The rate-history elapsed accumulator then advances by the previous wakeup's sleep + active time — before any exit path, so an aborted wakeup's sleep never drops out of the next rate window. Then **settings load** (`settings_load()`, `main/settings.c`): the settings the coordinator may have written over Zigbee — loop 1/2 range, loop 1/2 offset, report interval — from NVS, else their Kconfig defaults; the ranges go to `sensor_set_max_depth_cm()`, loop 1's offset is the sensor's own `offset_cm` key, and the interval replaces `CONFIG_WELLD_SLEEP_DURATION_SEC` in every sleep decision below.
6. **`sensor_i2c_init()`** — brings up the I²C bus + ADS1115, probes the optional MAX17048 fuel gauge (0x36 — absent is not an error), and drives the power-control GPIOs to safe idle. Must precede any sensor read.
7. **Solar detect + spare input** — GPIO6 (solar charger /CHRG, active-low input; CN3791 on the 1S board) sampled and later reported on EP7. With `CONFIG_WELLD_SPARE_INPUT_ENABLED` (default off) the J7 contact on GPIO3 is read too — internal pull on for ~4 ms only, majority of 3 samples — and reported on EP10.
8. **Fail counter read** — NVS namespace `"welld"`, key `"zb_fails"` (names centralised in `components/welld_core/include/welld_nvs.h`): consecutive failed send attempts before this wakeup. Telemetry (EP5) and input to the failure backoff (step 15) only — there is **no automatic network-state wipe**: when the coordinator returns, the stack resumes its stored membership on its own, whereas a wipe would orphan the device until permit-join is reopened.
9. **Read the battery first, then the low-battery guard, then the remaining sensors — all before the radio.** The ADC is sensitive to 802.15.4 RF interference, so all `sensor_read_*` calls must precede `zigbee_send`. The battery is read before level/temperature so the guard can bail out before burning VLOOP power or risking the DS18B20 probe-change NVS write. Battery source: the MAX17048's VCELL + SOC when `welld_gauge_reading_valid()` accepts them, else the AIN2 divider (`sensor_read_battery_v()`) with the state of charge reported as unknown (−1) — no gauge fitted, a gauge within ≈1 s of power-on (VCELL still 0), or a failed/implausible read. GPIO5 (VLOOP) must be HIGH for `CONFIG_WELLD_VLOOP_SETTLE_MS` (default and minimum 40 ms — C20 and C22 charge through the start resistor R78 until the Q3 load-disconnect P-FET closes, so that it can't brown out +3V3 on a worn or cold cell, design change #32; raise it for a transducer with a longer start-up time) before any 4–20 mA read, and LOW immediately after. Never pulse the pin to soften the start: Q3 would close before the rail is charged. These minimums are tick-rate independent (`ticks_at_least_ms()` / `esp_rom_delay_us()` — see Conventions). `sensor_read_levels()` reads both loops in one VLOOP window (loop 2 on J5/AIN1 only with `CONFIG_WELLD_LOOP2_ENABLED`, default off; −1 otherwise) and returns the water column above each transducer. A valid loop 1 reading is temperature-compensated for water density (`CONFIG_WELLD_TEMP_COMPENSATION_ENABLED`, default on) and only then gets the level offset (`sensor_apply_level_offset()` — the offset is geometry, so it must not be density-scaled); a valid loop 2 reading gets only its own offset (setting `level_offset_2`, default `CONFIG_WELLD_SENSOR2_OFFSET_CM` — the DS18B20 sits with the loop 1 transducer).
10. **Low-battery guard** — `welld_battery_state()` first classifies read failures and implausible readings as INVALID (< 2.0 V `WELLD_BATT_PLAUSIBLE_MIN_MV`, or > 125 % of `CONFIG_WELLD_BATT_FULL_MV`: a running device can't have such a cell, so the divider/AIN2 path has failed). INVALID skips the guard, logs `RTC_EVT_BATT_INVALID`, and sends EP2 = −1, which the converter publishes as `null` — the guard is blind and must be visibly so. Then, if battery ≤ `CONFIG_WELLD_BATT_EMPTY_MV`, skip the remaining sensor reads, the Zigbee send, *and all NVS writes* (flash programming below 2.7 V during a TX spike corrupts NVS), invalidate the rate history (the level can drift arbitrarily during the blackout, so the first reading after recovery reports rate = NaN), un-count the boot attempt, and sleep for `CONFIG_WELLD_SLEEP_MAX_SEC`.
11. **Compute rate of change** from RTC-memory history: the previous valid level plus cumulative elapsed time (sleep durations **and** active-phase durations) across any intervening invalid wakeups. NaN if there's no prior valid reading yet.
12. **`zigbee_send()` blocks** until the cycle is resolved (sent, failed/timed out, or an OTA reboot), then parks the stack under its lock — it is never torn down (see Components). Receives level / loop 2 level / battery voltage / battery state of charge / temperature / rate / fail count / solar state / spare input, plus the store-and-forward backlog (level, loop 2 level, battery voltage, temperature — not the state of charge); after the readings it reports the settings in effect (cluster 0xFC10, set by `zigbee_set_settings()` beforehand) and sends an OTA Query Next Image, and an offered image is downloaded before it returns. Settings the coordinator writes during the finish window are collected with `zigbee_settings_written()` (the device polls its parent every second while awake, `keep_alive = 1000`). A failed send flashes the LED: 2 long when `zigbee_not_joined()` (factory-new, steering failed), else 3 short.
13. **Post-send bookkeeping** via `welld_post_send_action()` — the fail counter is written only on change (an in-RAM cache skips redundant NVS commits; flash has limited write cycles). On failure the reading is pushed into the 8-entry RTC store-and-forward buffer; on success the buffer and boot-attempt counter are cleared. An aborted OTA download is logged as `OTA_ABORT`.
14. **Update RTC history** — only when this wakeup's reading was valid (`level_m >= 0`). On an open-loop reading the previous `last_level_m` is kept and elapsed time keeps accumulating so the next valid reading spans the full gap. Then the **settings written** this wakeup are saved (`settings_store()`, write-on-change, logged as `RTC_EVT_SETTINGS`; the low-battery path never gets here) and used at once: a new interval for this sleep, the rest from the next reading. A new loop 1 range or offset (`WELLD_SETTINGS_LEVEL1_MASK`) invalidates the rate history, so the next rate is NaN instead of a false jump.
15. **Pick next sleep duration** via `welld_adaptive_sleep_sec()` (baseline = the `report_interval` setting) when `CONFIG_WELLD_ADAPTIVE_SLEEP_ENABLED` and a rate is available; otherwise the `report_interval` setting (default `CONFIG_WELLD_SLEEP_DURATION_SEC`). Then the **failure backoff**: from 3 consecutive failed sends (this one included) `welld_fail_backoff_sleep_sec()` stretches it to `CONFIG_WELLD_SLEEP_MAX_SEC` until a send succeeds — a failed wakeup keeps the radio searching for up to ~25 s. Stored in `s_history.pending_sleep_sec` so the next wakeup knows how long it slept.
16. **`enter_deep_sleep()`** — every exit path goes through this helper: `sensor_pre_sleep_cleanup()` (releases the ADS1115 ALERT pin, which otherwise draws 0.7 mA through R61 all through sleep; removes the DRDY ISR, deletes the I²C bus), drives VLOOP / BATT_DIV_EN LOW, then `esp_sleep_config_gpio_isolate()` and `esp_deep_sleep()`. Never call `esp_deep_sleep()` directly.

### RTC-memory state (survives deep sleep, empty after a power-on)

All in `main/main.c`, each guarded by its own magic constant. `RTC_DATA_ATTR` survives **only** deep sleep — the bootloader reloads it on every other reset, a crash included. State that must survive a crash is `RTC_NOINIT_ATTR` with a `welld_rtc_header_t` (magic + checksum).

- `s_history` (`RTC_DATA_ATTR`) — `last_level_m`, `elapsed_since_last_valid_sec`, `pending_sleep_sec`, `last_active_sec` (`valid = false` is the cold-boot signal). Zeroed by a crash on purpose: the elapsed time is unknown then, so the next rate is NaN.
- `s_store` (`RTC_NOINIT_ATTR`) — 8-entry store-and-forward ring of readings whose send failed; burst-reported on the next successful send so the coordinator gets the full history. Emptied after a software restart (update, rollback, factory reset).
- `s_rtc_log` (`RTC_NOINIT_ATTR`) — 16-entry event ring for field debugging.
- `s_boot_attempts` (`RTC_NOINIT_ATTR`) — OTA rollback counter and the image it belongs to.

### Components

- `main/` — orchestration only; owns the NVS fail counter, the settings written over Zigbee (`settings.c`: NVS keys `depth_cm`, `sleep_sec`, `depth2_cm`, `offset2_cm`) and all RTC-memory state; `status_led.c` drives D4.
- `components/welld_core/` — pure decision/math helpers (`welld_post_send_action`, `welld_fail_backoff_sleep_sec`, `welld_delivery_*` / `welld_cycle_next`, `welld_boot_attempt`, `welld_rtc_seal` / `welld_rtc_valid`, `welld_battery_state`, `welld_rate_cm_per_hour`, `welld_adaptive_sleep_sec`, `welld_gauge_reading_valid`, the settings-over-Zigbee table (`WELLD_ZB_SETTINGS_CLUSTER_ID`, `welld_setting_t`, `welld_setting_range` / `_valid` / `_clamp` / `_is_signed` — ranges match the Kconfig ranges), ZCL encoding helpers incl. `welld_zb_battery_present_value` / `welld_zb_soc_present_value`, and the streaming Zigbee OTA file parser `welld_ota_parser_*`) with zero ESP-IDF dependencies, plus `welld_nvs.h` (shared NVS namespace/key and partition-label defines).
- `components/sensor/` — ADS1115 (I²C addr 0x48) + MAX17048 fuel gauge (0x36, optional: probed with `i2c_master_probe()` and kept only when its VERSION register reads 0x001X; read-only — VCELL 78.125 µV/LSB, SOC 1/256 %, both registers MSB first; it runs on its power-on defaults) + DS18B20 + power-control GPIOs. AIN0 reads the loop 1 shunt (J4), AIN1 the loop 2 shunt (J5, read only with `CONFIG_WELLD_LOOP2_ENABLED`, its own full scale `CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM`; either loop's full scale can be overridden at runtime with `sensor_set_max_depth_cm()`, which main.c feeds from the settings), AIN2 the gated battery divider (the battery fallback), all on the ±4.096 V range (AIN2 reaches 2.1 V at full charge; on AIN0/AIN1 it keeps the >21 mA short check measurable). Conversions run single-shot at 860 SPS with the ALERT/DRDY pin in conversion-ready mode (Hi_thresh MSB = 1, Lo_thresh MSB = 0 — the reset values do the opposite): a falling-edge ISR on GPIO22 releases a semaphore, the OS bit is then confirmed over I²C, and a missing edge falls back to polling after 10 ms. DS18B20 resolution is passed to the driver as its 0–3 enum index, and the per-device trigger's own wait (100/200/400/800 ms) is the only conversion delay. Owns NVS keys `"offset_cm"` and `"ds18b20_rom"`. `sensor_level_from_mv()` / `sensor_battery_from_mv()` / `sensor_gauge_vcell_v()` / `sensor_gauge_soc_pct()` / `sensor_gauge_version_ok()` / `sensor_temp_in_range()` / `sensor_level_with_offset()` / `sensor_temp_level_factor()` (water-density correction: ρ(ref)/ρ(T), Tanaka 2001, reference `CONFIG_WELLD_TEMP_COMPENSATION_REF_C`, default 4 °C = the conventional metre of water) are the pure functions exposed for host tests. Optional median-of-three oversampling (`CONFIG_WELLD_ADC_OVERSAMPLE_ENABLED`) and a peripheral self-test (`CONFIG_WELLD_SELFTEST_ENABLED`). PCB GPIO assignments (all configurable: the sensor and power pins in the `WellD Sensor` Kconfig menu; factory reset, status LED and spare input in `WellD Configuration`):

  | GPIO | PCB function |
  |------|---------------|
  | 3 | Spare terminal J7 SIG through R77 (D12 clamp) — contact input with `CONFIG_WELLD_SPARE_INPUT_ENABLED` (default off), reported on EP10 |
  | 4 | Spare — no schematic connection (the solar-priority charger interlock is hardware-only: Q12/Q13 drive the TP4056 CE) |
  | 5 | MT3608B VLOOP boost enable — HIGH → 16 V VLOOP active (each LOOP+ through a ≈26–36 mA limiter, design changes #21/#26) |
  | 6 | Solar charging detect input (/CHRG from the CN3791 MPPT charger, active-low — LOW = solar charging in progress) |
  | 7 | DS18B20 1-Wire data (external power mode required; parasite power unsupported) |
  | 18 | I2C SDA (ADS1115 + MAX17048) — not GPIO10, which is **not bonded out on the ESP32-C6-MINI-1 module** |
  | 19 | I2C SCL (ADS1115 + MAX17048) — not GPIO11, also unavailable on the MINI-1 module |
  | 12 | Native USB **D−** → USB-C (console/programming); routed from U11 USBLC6 (2026-07-22) |
  | 13 | Native USB **D+** → USB-C (console/programming) |
  | 14 | Status LED (D4 via R14, SJ3 to GND) — `CONFIG_WELLD_STATUS_LED_ENABLED` (default on): heartbeat flash every wakeup, 3 short = send failed, 2 long = not joined, 5 fast = factory reset |
  | 15 | Battery divider enable (Q2 gate; pulse HIGH ≥1 ms before AIN2 read) |
  | 22 | ADS1115 ALERT/DRDY (open-drain conversion-ready, external 4.7 kΩ pull-up) |
  | 23 | Factory reset (hold LOW at boot → NVS + Zigbee network erase; rejoin needs permit-join) |
- `components/zigbee/` — esp-zigbee-lib wrapper. Spawns `zb_task`, which initialises the stack with its network datasets in the dedicated `zb_storage` NVS partition (`storage_partition_name` — the platform layer `abort()`s if it can't open it), resumes the stored membership on `DEVICE_REBOOT` and runs BDB network steering **only when factory-new** (as in the SDK's `deep_sleep_end_device` example — steering an on-network node is the BDB "open the network" procedure), with a randomised start backoff (`CONFIG_WELLD_ZIGBEE_BACKOFF_MAX_MS`). Synchronisation back to the caller uses a FreeRTOS event group with `SENT_BIT` / `FAIL_BIT`. After a successful steering the device stays awake for `CONFIG_WELLD_ZIGBEE_JOIN_AWAKE_SEC` (default 60 s, `start_join_window()`), whatever the reports do, because Zigbee2MQTT interviews a device only when it joins. **The stack is never torn down**: `esp_zigbee_launch_mainloop()` only returns on an internal `select()` failure, and `esp_zigbee_deinit()` from inside its callbacks frees the task queue, lock and radio workflow the loop still uses. `zigbee_send()` instead stops its timers and takes the Zigbee lock (released by the mainloop around each `select()`), parking `zb_task` outside any stack processing, and the caller deep-sleeps.

### Zigbee endpoints

- EP 1 — Analog Input (water level, metres). Also hosts the Basic cluster, the OTA Upgrade client and the **settings cluster 0xFC10** (server, plain attributes, no manufacturer code): 0 = loop 1 range (cm, uint16), 1 = loop 1 offset (cm, int16), 2 = report interval (s, uint16), 3/4 = loop 2 range/offset (only with `CONFIG_WELLD_LOOP2_ENABLED`). Read/write/reportable; a write outside the `welld_setting_range()` range is refused (INVALID_VALUE). All are reported every wakeup after the readings.
- EP 2 — Analog Input (battery volts — the fuel gauge's VCELL, else the divider). Only registered when `CONFIG_WELLD_BATT_REPORT_ENABLED` (default on). The battery is always measured internally for the low-battery guard regardless. Always reported when registered: −1 (`welld_zb_battery_present_value()`) means "battery unknown" and the converter publishes `battery_voltage` / `battery` as `null`.
- EP 3 — Temperature Measurement (0x0402, int16 × 0.01 °C). `0x8000` is the ZCL "invalid" sentinel.
- EP 4 — Analog Input (level rate of change, cm/h, signed). Always registered (the descriptor has to be stable across wakeups), but **only reported when the rate is finite** — `isnan(rate)` means there is no prior valid reading and the EP4 report frame is skipped.
- EP 5 — Analog Input (failed send attempts that preceded this report). Always reported.
- EP 6 — Analog Input (device-side LQI, 1–255). Read from the stack's neighbor table: the LQI of the parent entry (`ezb_nwk_get_next_neighbor`, `EZB_NWK_RELATIONSHIP_PARENT`). 0 = no parent entry found = "unknown"; the converter publishes nonzero values as `device_lqi` and never publishes 0 — Z2M's own `linkquality` key comes from the coordinator and was shadowing this endpoint.
- EP 7 — Analog Input (solar charging state, 0/1). Always reported.
- EP 8 — Analog Input (battery state of charge, %, from the MAX17048). Registered and reported under the same gate as EP2, and sent **immediately before EP2**: −1 (`welld_zb_soc_present_value()`) = unknown (no gauge or no valid reading). The converter publishes a valid value as `battery` and, for 10 s per device, keeps the following EP2 report from overwriting it with the voltage-derived percentage; with no fresh state of charge (−1, older firmware) EP2's voltage-derived `battery` stands.
- EP 9 — Analog Input (water level of loop 2, metres, J5). Registered and reported only when `CONFIG_WELLD_LOOP2_ENABLED` (default off); negative = no reading, published as `null`. Burst-reported from the store-and-forward buffer like EP1; no rate, no temperature compensation.
- EP 10 — Analog Input (spare input J7, 0/1, 1 = active). Registered and reported only when `CONFIG_WELLD_SPARE_INPUT_ENABLED` (default off); not buffered.

When the store-and-forward buffer is non-empty, previously-failed readings are burst-reported before the current one. Reports are unsolicited `zcl_report_attr_cmd_req` to short address `0x0000` (the coordinator), each with a confirmation callback: the stack asks for an APS ACK, repeats a report 3 times at 1.6 s intervals, then calls back with the result (read from the 2.0.1 library). `welld_delivery_can_send()` keeps at most 16 in flight (the stack has 64 message buffers and a full backlog is over 30 reports) and holds the current readings until the whole backlog is acknowledged. The send succeeds only when every report was acknowledged. The Z2M external converter (`zigbee2mqtt/welld.js`, logic in `zigbee2mqtt/lib/welld_convert.js`) translates EP IDs to `water_level` / `water_level_2` / `battery_voltage` / `battery` / `temperature` / `water_level_rate` / `zb_fails` / `device_lqi` / `solar_charging` / `spare_input` keys and cluster 0xFC10 to the settable `transducer_range` (m) / `level_offset` (cm) / `report_interval` (s) / `transducer_range_2` / `level_offset_2` — a set is kept pending in memory and written when the device's next report arrives (it is awake then), and cleared once the device reports the new value; `battery` is the fuel-gauge state of charge (EP8), or — without one — the percentage it computes from the `battery_full_mv` / `battery_empty_mv` device options.

### OTA — the version pipeline

The OTA image version is **derived from `PROJECT_VER`** in the root `CMakeLists.txt` at build time:

```
PROJECT_VER = "MAJOR.MINOR.PATCH"  →  OTA_FW_VERSION = 0xMMmmPP00
```

This conversion lives in `components/zigbee/CMakeLists.txt` (it fails the build loudly on a malformed `PROJECT_VER`) and is passed as a `-D` compile definition. **To cut a new firmware release, bump `PROJECT_VER` in the root `CMakeLists.txt`** — don't touch `OTA_FW_VERSION` directly. CI enforces a version bump on any PR that touches `main/` or `components/`.

`OTA_MANUFACTURER_CODE = 0x1234` and `OTA_IMAGE_TYPE = 0x0001` are hardcoded in `components/zigbee/zigbee.c`. Any `.zigbee` OTA file passed to Zigbee2MQTT must be packed with those exact values via the in-repo `tools/ota_image_create.py` (`--manufacturer-code 0x1234 --image-type 0x0001`; byte-for-byte the layout of esp-zigbee-sdk's `image_builder_tool`); the device rejects mismatched headers. **Do not wildcard these to `0xFFFF`** — they're a security boundary against rogue OTA servers. CI packs `build/welld.ota.zigbee` on every build, reading both codes from `zigbee.c` (not uploaded — see CI).

OTA client flow (esp-zigbee-lib 2.x): a sleepy device has to ask — `zigbee_send()` sends Query Next Image each wakeup, and Zigbee2MQTT serves the file on the first query after an update is requested. RECEIVING blocks are slices of the raw `.zigbee` **file** (OTA header + sub-element headers included); `welld_ota_parser` writes only the Upgrade Image element to flash. Stages: START (`esp_ota_begin` erasing only the file size) → RECEIVING → CHECK (whole file parsed) → APPLY (`esp_ota_end` + boot partition) → FINISH (reboot).

OTA failure handling is two-layered:
- **Stall watchdog** — a download that receives no block for `CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC` (default 240 s, measured since the last block — a full ~650 KB transfer takes many minutes) is aborted so a hung transfer can't keep the radio alive indefinitely.
- **Rollback guard** — 3 consecutive boots without a successful Zigbee send roll the boot partition back to the previous image, and the bootloader undoes an image that crashes before the guard runs (see wake-cycle step 4).

The partition table (`partitions.csv`) defines dual 1.5 MB OTA slots (`ota_0` / `ota_1`) plus the 16 KB `zb_storage` NVS partition for the Zigbee stack (in the gap before `ota_0`); `esp_ota_get_next_update_partition(NULL)` always returns the inactive one. OTA cannot change the partition table — a layout change needs a serial flash. `sdkconfig.defaults` pins `CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y` to fit them — don't drop this without resizing partitions.

### Secure Boot V2

**Off by default (2026-12-26).** With it on, `idf.py flash` leaves the bootloader out and the chip refuses unsigned firmware, so a new board flashed by the guide never started. Turning it on is a local, permanent choice per board: the steps are in `sdkconfig.defaults.local.example`. The partition table stays at offset `0x10000` because a Secure Boot bootloader is ~44 KB — keep `partitions.csv` and `CONFIG_PARTITION_TABLE_OFFSET` in agreement. **CI builds are intentionally unsigned**, and a board with Secure Boot off installs them as they are; `CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES` belongs only in `sdkconfig.defaults.local` on the machine holding `secure_boot_signing_key.pem` (gitignored — never commit it).

### Configuration layering

- `sdkconfig.defaults` — **committed**, contains only settings that must hold regardless of local config (flash size, Zigbee role, watchdog, brownout).
- `sdkconfig.defaults.local` — **gitignored**, user-specific overrides (`.example` template at repo root). The root `CMakeLists.txt` appends it to `SDKCONFIG_DEFAULTS` when present (ESP-IDF alone reads only `sdkconfig.defaults`). Defaults only seed a **new** `sdkconfig`, so after editing it regenerate with `idf.py set-target esp32c6`.
- `sdkconfig` — **committed and regenerated** by `menuconfig` (CI regenerates its own copy from `sdkconfig.defaults` via `set-target`). Updates land via PRs.
- `dependencies.lock` — managed component pins, committed.

WellD Kconfig options are split across three menus: `main/Kconfig.projbuild` (`WellD Configuration` — sleep, diagnostics, OTA stall, factory reset), `components/sensor/Kconfig` (`WellD Sensor` — GPIOs, ADS1115, calibration, battery thresholds, temperature compensation), and `components/zigbee/Kconfig` (`WellD Zigbee` — channel mask, send delay, awake time after a join). Kconfig `range` clauses defend against bad values from `sdkconfig.defaults.local`.

### Dependency pinning

`components/sensor/idf_component.yml` and `components/zigbee/idf_component.yml` use **exact `==` pins**, not `^`:

```
espressif/esp-zigbee-lib: "==2.0.1"
espressif/onewire_bus:    "==1.1.1"
espressif/ds18b20:        "==0.3.1"
```

Don't add `esp-zboss-lib` as a separate dependency: zboss is bundled inside `esp-zigbee-lib` (with `CONFIG_ZB_SDK_1xx=y` providing the 1.x API compat layer). These libraries change their APIs between point releases. Bump them one at a time and run a hardware build; expect to fix API renames.

### Failure recovery semantics

- Coordinator outage / failed send (any report not acknowledged, so also a router that is up while the coordinator is down) → reading buffered (below); from 3 consecutive failures the device sleeps `CONFIG_WELLD_SLEEP_MAX_SEC` between attempts until a send succeeds. Network membership is kept: when the coordinator is back, the stack resumes its stored membership (rejoining its parent with the stored keys — no permit-join). There is no automatic network wipe; re-pairing to a different coordinator is the GPIO23 factory reset.
- Failed sends are buffered (8 entries, RTC memory) and burst-reported after the next successful send, preserving rate accuracy.
- DS18B20 missing or out-of-range → temperature omitted from report, retried next wake. Temperature compensation is skipped when the probe read fails.
- Pressure-loop current < 3.5 mA → `water_level = -1.0` reported (converter forwards as `null`, HA marks unavailable).
- Shorted loop cable (PCB) → each LOOP+ is current-limited to ≈26–36 mA in hardware (design changes #21/#26): LOOP+→SIG reads as a short-circuit (> 21 mA), LOOP+→GND as an open loop; both report `null` and the device keeps running (before #21 a short tripped the DW01A and killed the device until a charger reconnected).
- Battery at/below `CONFIG_WELLD_BATT_EMPTY_MV` → send and NVS writes skipped entirely; device sleeps the maximum interval.
- Task watchdog (30 s, `CONFIG_ESP_TASK_WDT_PANIC` = restart) and brownout detection are enabled in `sdkconfig.defaults`; the reset reason is logged into the RTC event ring on the next boot. The watchdog watches the idle task (code that spins) and, from the top of `app_main()` to `zigbee_send()`, the main task (a driver that waits for ever); `zigbee_send()` bounds its own waits. New blocking code before the radio must stay well under 30 s.
- Field recovery without tools: hold GPIO23 LOW at boot for a factory reset (NVS + Zigbee network erase; re-pairing needs permit-join).

## Conventions

- ESP32-C6-specific code (RISC-V, single core + LP core): guard with `CONFIG_IDF_TARGET_ESP32C6`. There is no plan to support other targets — `set-target` is C6 only.
- New tunables go in the appropriate Kconfig menu with a `range` clause, and get a documentation row in `README.md` and a commented line in `sdkconfig.defaults.local.example`.
- User-visible changes get an entry under `[Unreleased]` in `CHANGELOG.md` (Keep a Changelog format, SemVer).
- Component `REQUIRES` lists are minimal and explicit; prefer adding to `REQUIRES` over reaching for transitive includes.
- Log tag convention: one `static const char *TAG` per `.c` file, named for the component (`"main"`, `"sensor"`, `"zigbee"`).
- Code style is enforced by `.clang-format` / `.editorconfig`; `.pre-commit-config.yaml` is available for local hooks.
- NVS namespace/key strings (and the `zb_storage` partition label) live only in `components/welld_core/include/welld_nvs.h` — never inline the literals.
- Minimum delays and timeouts must be tick-rate independent. `CONFIG_FREERTOS_HZ` is 100, so `pdMS_TO_TICKS(1)` is 0 and `vTaskDelay(pdMS_TO_TICKS(10))` can return after ~0 ms: use `esp_rom_delay_us()` for sub-tick waits and `ticks_at_least_ms()` (round up + 1 tick, `components/sensor/sensor.c`) for blocking ones.
- uint32_t is `unsigned long` on ESP-IDF's RISC-V toolchain and format mismatches are build errors (`-Werror=format`): print it as `%lu` with an `(unsigned long)` cast or `PRIu32`.
- `AGENTS.md` is a compact mirror of this file for OpenCode sessions; keep the two consistent when commands or architecture change.

## Sub-Agent Routing Rules

Agents live in `.claude/agents/`; the list below says which files each one owns. Do the work directly by default: every agent starts cold, re-reads the context and reports back. Use one only for a large piece of work that stands on its own, or for several sizeable pieces in unrelated areas. Don't use one for a change you could finish in a few tool calls, or to double-check your own work. Brief it fully the first time, start independent ones in a single message, and don't redo its work. The `/improve` cycle and its `senior-reviewer` gate keep their own rules.

## Agent responsibilities summary
- `pcb-engineer`      → `hardware/pcb/`
- `case-engineer`     → `hardware/case/` (OpenSCAD enclosure; re-run its fit check after any layout change)
- `firmware-engineer` → `main/`, `components/`
- `z2m-converter`     → `zigbee2mqtt/`
- `test-engineer`     → `test/`, runs `zigbee2mqtt/npm test`
- `docs-writer`       → `README.md`, `docs/`
- `ci-engineer`       → `.github/workflows/`
- `senior-reviewer`   → final review gate; reads `hardware/pcb/`, `main/`, `components/`; reviews on Claude (plus a Kimi K2 second opinion when the opencode MCP server is connected); blocks the `/improve` cycle on CRITICAL findings

## Handoff order for hardware changes
PCB agent → firmware agent (pin map) → case agent (dimensions) → test agent → docs agent

## Handoff order for firmware-only changes
Firmware agent → test agent → docs agent

**Parallel** (no shared files — safe to run simultaneously):
- `firmware-engineer` + `test-engineer` + `z2m-converter` + `case-engineer`

**Sequential** (output of one constrains the next):
- `pcb-engineer` → `firmware-engineer` (pin map may change) → `case-engineer` (board dimensions may change)

**PCB agent required outputs** on every invocation:
1. Summary of what changed and why
2. Updated GPIO map (if any pin changed)
3. PCB dimensions (if board outline changed)
4. BOM diff (if components changed)
5. Any constraints `firmware-engineer` or `case-engineer` must know about

**Handoff contract**: when the PCB agent changes a GPIO assignment, the firmware agent must update `components/sensor/sensor.c`, `components/sensor/Kconfig` defaults, and the GPIO table in this file before any case work begins.

**Hardware sub-agent routing**:
- PCB changes first → outputs GPIO map + dimensions → case and firmware agents consume those outputs
- Case-only changes (no PCB change) → case-engineer runs independently
- Never run PCB and case agents on the same files simultaneously

**`senior-reviewer` runs last** in every `/improve` cycle that touches PCB or firmware. It is a gate, not a contributor — it reads but never writes. If it returns BLOCKED, resolve the CRITICAL items before marking the cycle complete.

## Hardware layout

`hardware/pcb/` is the **current** KiCad 10 design: the schematic is complete and maintained in KiCad (stub + label wiring; `kicad_wire_script.py` generated it once and now only holds the intended-net table, its generator removed so it can't overwrite KiCad edits) and the board is laid out — `welld.kicad_pcb`, 4 layers, 115 × 116 mm, fully routed and DRC-clean, cables on the bottom edge, field silkscreen from `silk_field.py`. Start at `hardware/pcb/README.md` (files, checks, the design decisions — ESP32-C6-MINI-1U with a W.FL / MHF3 → SMA bulkhead pigtail to an external antenna, sourcing — and the layout procedure). `schematic_connections.md` is the authoritative net-by-net wiring reference, `bom_footprints.md` the BOM (it says when its LCSC numbers were last checked), `placement_constraints.md` the layout rules, `fab_checklist.md` the path to boards; `history/` holds superseded 2S-era documents. After any schematic change both checks must pass: `python3 hardware/pcb/netlist_check.py` (connectivity vs the net table: update `NETS` / `NC_PINS` in `kicad_wire_script.py` and `schematic_connections.md` when a connection changes) and `python3 hardware/pcb/footprint_check.py` (every symbol pin has a pad of the same number in the KiCad 10 library); CI runs both, plus KiCad ERC, on every push and pull request. The enclosure is `hardware/case/` (`welld_case.scad`, OpenSCAD 2026.12+ with `--backend Manifold`; print files and assembly in its README). After any layout change, re-export the board model with `kicad-cli pcb export stl` (command in that README) and run `-D 'part="fitcheck"'`: an empty result is the pass. The field installation guide is `docs/installation.md`; its pictures (`docs/install/`) are rendered from the board by `docs/gen_install_images.py` — re-run it with KiCad's Python (`"C:/Program Files/KiCad/10.0/bin/python.exe" docs/gen_install_images.py`) after any layout change.

## Electrical correctness gate (hardware changes)

**Before any PCB layout work begins after a schematic change**, perform this checklist inline or via the senior-reviewer:

1. **IC companion passives** — every active IC must have all required passive components present in the schematic: feedback dividers (buck/boost), bootstrap caps, decoupling caps, pull-ups on open-drain pins, PG/EN resistors per datasheet.
2. **Net connectivity** — verify `hardware/pcb/schematic_connections.md` reflects any new or changed nets. If wires are missing from a schematic sheet, this document is the authoritative reference.
3. **Voltage ratings** — all component ratings must cover the operating range with ≥20% margin: VBAT 3.0–4.2V (1S — since 2026-07-19), VLOOP 16V (15.88 V nominal, 16.7 V max — since 2026-11-27, design change #21), VUSB 5V, VSOLAR ≤10V, +3V3.
4. **CV/CC setpoints** — verify charger output voltage is ≤4.20V for 1S Li-ion. The CN3791 regulates 4.2V internally at its BAT pin (no CV divider) and its MPPT reference is **1.205V**; the TP4056 is fixed 4.2V with I_CH = 1200V/R_PROG. **History lesson (keep):** the CN3722 that preceded it had V_FB = 2.416V, *not* 1.205V — confusing the two references once put the computed pack voltage at ≈16.7V (design change #13). Always name the exact part and datasheet revision when doing charger divider math.
5. **Open-drain pull-ups** — any open-drain signal (ADS_DRDY, I²C) must have an external pull-up resistor; do not rely on internal weak pull-ups alone.

**Why this gate exists**: an earlier schematic had every component symbol but no wire connections and several critical passives missing, and nothing caught it until a full review. The gate keeps a schematic like that out of layout.

## CI

`.github/workflows/build.yml` has eight jobs. No third-party actions are used — every job does an inline git checkout, ESP-IDF jobs run inside `docker run espressif/idf:v6.0.1` and the schematic checks inside `docker run kicad/kicad:10.0.8`:

- **ESP-IDF build (esp32c6)** — builds the firmware, derives the OTA file version from `PROJECT_VER`, packs `build/welld.ota.zigbee` with `tools/ota_image_create.py` (manufacturer code / image type read from `zigbee.c`; the step fails rather than skips), and guards against `CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES=y` leaking into the CI sdkconfig (build outputs are not uploaded as artifacts — that would need `actions/upload-artifact`, which the no-third-party-actions policy excludes).
- **ESP-IDF build variants** — matrix `features_on` / `features_off`: rebuilds with the `.github/ci/sdkconfig.<variant>` overlay so code behind non-default Kconfig options (diagnostic mode, self-test, oversampling, RTC log print, a long loop warm-up; battery reporting, temperature compensation, adaptive sleep off) is compiled too.
- **C static analysis (cppcheck)** — runs `cppcheck` over all C source files under `components/` and `main/`; fails on any warning, style, performance, or portability finding.
- **Version bump check** — on pull requests only; fails if any `main/` or `components/` source changed without a matching bump to `PROJECT_VER` in `CMakeLists.txt`.
- **Host unit tests** — plain `ubuntu-latest`, no Docker, no ESP-IDF. Runs the `test/host/` suite (welld_core — including the OTA file parser — and sensor pure helpers) via ctest. Fetches Unity at configure time.
- **On-device unit tests (build only)** — builds `test/sensor` and `test/welld_core` for esp32c6 to catch compile breaks. The tests themselves need real hardware to execute.
- **Zigbee2MQTT converter tests** — Node 20, runs `npm test` in `zigbee2mqtt/` against the external converter.
- **Schematic checks (KiCad ERC / netlist / footprints)** — seeds KiCad's global library tables from the image's templates, then runs `kicad-cli sch erc --severity-all --exit-code-violations` on `hardware/pcb/welld.kicad_sch`, `hardware/pcb/netlist_check.py` and `hardware/pcb/footprint_check.py` (against the image's footprint library); any violation or mismatch fails the job.
