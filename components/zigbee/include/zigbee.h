#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Rejoins (or, when factory-new, steers onto) a Zigbee HA network, reports
 * all readings and sends an OTA Query Next Image to the coordinator:
 *   ep1 = water level (m)
 *   ep2 = battery voltage (V) — only when CONFIG_WELLD_BATT_REPORT_ENABLED
 *   ep3 = temperature (°C)    — only when DS18B20 is present
 *   ep4 = level rate of change (cm/h, signed) — only when finite (not first
 *         valid wakeup, not open-loop transducer)
 *   ep5 = Zigbee failure counter (0–255 float) — always reported
 *   ep6 = link quality (LQI, 0–255 float) — always reported
 *   ep7 = solar charging state (0/1 float) — always reported
 *   ep8 = battery state of charge (%, MAX17048 fuel gauge; -1 = unknown) —
 *         only when CONFIG_WELLD_BATT_REPORT_ENABLED, sent before ep2
 *   ep9 = water level of loop 2 (m, J5; negative = no reading) — only when
 *         CONFIG_WELLD_LOOP2_ENABLED
 *
 * store_count > 0 triggers burst-reporting of previously-failed readings
 * from the RTC store-and-forward buffer (up to STORE_ENTRIES).
 *
 * Sentinels: battery_v and battery_soc_pct = -1 are reported as "unknown"
 * (the converter publishes null / falls back to the voltage-derived
 * percentage); temperature_c = -127 and rate_cm_per_hour = NaN skip their
 * endpoint.
 *
 * Returns once the cycle is resolved, with the stack parked under its lock —
 * call at most once per boot and deep-sleep afterwards. An OTA offered by
 * the coordinator is downloaded before returning; a completed OTA reboots
 * and never returns. */
bool zigbee_send(float level_m,
                 float level2_m,
                 float battery_v,
                 float battery_soc_pct,
                 float temperature_c,
                 float rate_cm_per_hour,
                 uint32_t zb_fails,
                 bool solar_charging,
                 uint8_t store_count,
                 const float *store_level_m,
                 const float *store_level2_m,
                 const float *store_battery_v,
                 const float *store_temp_c);

/* True when an OTA download started during zigbee_send() and was aborted
 * (stall, malformed .zigbee file, flash write or image validation failure,
 * or aborted by the server). */
bool zigbee_ota_aborted(void);
