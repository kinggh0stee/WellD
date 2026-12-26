#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifndef HOST_BUILD
#include "esp_err.h"
#else
typedef int esp_err_t;
#endif

/* reads 4-20 mA transducer via ADC; maps 4 mA → 0 m, 20 mA → MAX_DEPTH_CM/100 m.
   Returns the water column above the transducer, WITHOUT the level offset —
   apply sensor_level_temp_compensate() (density) first, then
   sensor_apply_level_offset(). Returns -1 if the loop current is below
   3.5 mA (transducer disconnected) and -2 on a short (> 21 mA). */
float sensor_read_level(void);

/* Read both 4-20 mA inputs in one VLOOP power window: loop 1 (J4, AIN0) into
   *level_m and, when CONFIG_WELLD_LOOP2_ENABLED, loop 2 (J5, AIN1) into
   *level2_m (scaled by CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM). Same units and
   sentinels as sensor_read_level(): the water column in metres, -1 = open
   loop / read failure / not read, -2 = short. *level2_m is -1 when loop 2 is
   disabled; level2_m may be NULL. Both loops share the 16 V supply, so a
   dead short on either during a long warm-up switches it off and the other
   loop reports -1 for that wakeup. */
void sensor_read_levels(float *level_m, float *level2_m);

/* Add the level offset (NVS, else CONFIG_WELLD_SENSOR_OFFSET_CM) to a water
   column reading and clamp the result at 0 m. Call it after the density
   correction: the offset is geometry (where zero is), not water. */
float sensor_apply_level_offset(float column_m);

/* pure: column_m + offset_cm / 100, clamped at 0 m. */
float sensor_level_with_offset(float column_m, int offset_cm);

/* pure level calculation from a shunt voltage in mV; exposed for unit testing */
float sensor_level_from_mv(int volt_mv);

/* pure: as sensor_level_from_mv() for a transducer whose 20 mA full scale is
   max_depth_cm (> 0) — loop 2 has its own range. */
float sensor_level_from_mv_range(int volt_mv, int max_depth_cm);

/* pure: convert ADC mV through a resistor divider to battery volts.
   divider_ratio_x100 is the ratio * 100 (e.g. 200 = 2.00x), matching
   CONFIG_WELLD_BATT_DIVIDER_RATIO. */
float sensor_battery_from_mv(int adc_mv, int divider_ratio_x100);

/* pure: whether the 1-Wire search should ask for another device after a step
   that found a device (found), read a damaged address (bad_crc) or did
   neither, i.e. ended or failed. `steps` counts the steps taken so far. A
   data line held low makes every step fail at once with an error that is not
   "no more devices", so anything but a device or a damaged address ends the
   search, and SENSOR_PROBE_SEARCH_MAX steps end it in any case. */
#define SENSOR_PROBE_SEARCH_MAX  16
bool sensor_probe_search_continue(bool found, bool bad_crc, int steps);

/* pure: returns true when the temperature is within the DS18B20 rated range
   (-55..125 °C). Used to discard glitched readings. */
bool sensor_temp_in_range(float temp_c);

/* pure: water-density correction factor for a level reading taken in water
   at temp_c, when the transducer's metre scale assumes water at ref_temp_c
   (4 = the conventional metre of water column). Returns rho(ref)/rho(temp),
   pure-water density per Tanaka (2001); 1.0 outside 0–40 °C or for NaN.
   Multiply the level by it. */
float sensor_temp_level_factor(float temp_c, int ref_temp_c);

/* reads battery voltage via the gated ADC resistor divider (ADS1115 AIN2) —
   the fallback when the fuel gauge has no valid reading; returns volts, or
   -1 if the read failed */
float sensor_read_battery_v(void);

/* Read the MAX17048 fuel gauge (I2C 0x36, probed by sensor_i2c_init()): cell
   voltage in volts and state of charge in percent. Returns false — with both
   outputs -1 — when no gauge answered at init or a register read failed. A
   gauge within ~1 s of its power-on reset reads 0 V until its first
   conversion; the caller's plausibility check (welld_gauge_reading_valid)
   rejects that. */
bool sensor_read_gauge(float *vcell_v, float *soc_pct);

/* pure: MAX17048 VCELL register word to volts (78.125 uV per LSB). */
float sensor_gauge_vcell_v(uint16_t raw);

/* pure: MAX17048 SOC register word to percent (1/256 % per LSB), clamped to
   100 % — ModelGauge can read slightly above 100 % on a full cell. */
float sensor_gauge_soc_pct(uint16_t raw);

/* pure: true for a MAX17048/MAX17049 VERSION register value (0x001X). */
bool sensor_gauge_version_ok(uint16_t version);

/* reads DS18B20 on CONFIG_WELLD_DS18B20_GPIO; returns °C, or -127 if not found */
float sensor_read_temperature(void);

/* get/set the water-level offset (cm). Persisted in NVS; initialised from
   CONFIG_WELLD_SENSOR_OFFSET_CM on first boot. */
int  sensor_get_offset_cm(void);
void sensor_set_offset_cm(int offset_cm);

/* test-only: drop the in-memory offset cache so the next sensor_get_offset_cm()
   call re-reads NVS. Lets a test verify NVS round-trip without rebooting. */
void sensor_offset_cache_reset(void);

/* Water column at 20 mA for loop ch (0 = loop 1 / J4, 1 = loop 2 / J5), in
   cm, for this wakeup's sensor_read_levels(). <= 0 (the default) uses the
   build-time CONFIG_WELLD_SENSOR_MAX_DEPTH_CM / CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM;
   main.c sets the value written over Zigbee (WELLD_SETTING_MAX_DEPTH*_CM). */
void sensor_set_max_depth_cm(int ch, int max_depth_cm);

/* Initialise the shared I2C bus, register the ADS1115 (0x48) and probe for
 * the optional MAX17048 fuel gauge (0x36 — absent is not an error).
 * Also configures VLOOP and BATT_DIV_EN GPIO outputs and drives them LOW.
 * Must be called before any sensor_read_level() or sensor_read_battery_v(). */
esp_err_t sensor_i2c_init(void);

/* Apply temperature compensation to a raw water-level reading: multiplies it
 * by sensor_temp_level_factor() (water-density correction, 20 °C reference)
 * when CONFIG_WELLD_TEMP_COMPENSATION_ENABLED. Returns metres. */
float sensor_level_temp_compensate(float level_m, float temp_c);

/* Release I2C bus driver and remove the ADS1115 DRDY ISR before deep sleep.
 * Must be called from every code path that leads to esp_deep_sleep() so the
 * I2C peripheral is not left in a partially initialised state on the next
 * wakeup and the DRDY GPIO interrupt does not fire spuriously during sleep. */
void sensor_pre_sleep_cleanup(void);

/* Self-test: exercise every peripheral and log PASS/FAIL over serial.
 * Useful for factory QA and PCB bring-up. */
void sensor_selftest(void);
