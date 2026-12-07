#pragma once
#include <stdint.h>
#include "welld_core.h"

/* Settings that the coordinator can change over Zigbee (see welld_core.h,
 * WELLD_ZB_SETTINGS_CLUSTER_ID). Each comes from NVS when one was written,
 * else from its Kconfig default; values outside the allowed range are
 * clamped. Loop 2's values are loaded and stored even when loop 2 is off. */
void settings_load(welld_settings_t *out);

/* Persist the settings flagged in mask (bit = welld_setting_t), skipping any
 * whose stored value already matches. Writes NVS: never call it on the
 * low-battery path. */
void settings_store(const welld_settings_t *values, uint32_t mask);
