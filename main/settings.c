#include "settings.h"
#include "sensor.h"
#include "welld_nvs.h"
#include "nvs.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include <stdbool.h>

static const char *TAG = "main";

#if CONFIG_WELLD_LOOP2_ENABLED
#define DEFAULT_DEPTH2_CM  CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM
#define DEFAULT_OFFSET2_CM CONFIG_WELLD_SENSOR2_OFFSET_CM
#else
/* Loop 2 off: never used for a reading, but kept valid for the coordinator. */
#define DEFAULT_DEPTH2_CM  CONFIG_WELLD_SENSOR_MAX_DEPTH_CM
#define DEFAULT_OFFSET2_CM 0
#endif

/* NVS key of each setting. NULL: loop 1's offset, which the sensor component
 * already stores (sensor_get_offset_cm / sensor_set_offset_cm). */
static const char *const k_key[WELLD_SETTING_COUNT] = {
    [WELLD_SETTING_MAX_DEPTH_CM]  = WELLD_NVS_KEY_DEPTH,
    [WELLD_SETTING_OFFSET_CM]     = NULL,
    [WELLD_SETTING_SLEEP_SEC]     = WELLD_NVS_KEY_SLEEP,
    [WELLD_SETTING_MAX_DEPTH2_CM] = WELLD_NVS_KEY_DEPTH2,
    [WELLD_SETTING_OFFSET2_CM]    = WELLD_NVS_KEY_OFFSET2,
};

static int32_t default_value(int id)
{
    switch (id) {
    case WELLD_SETTING_MAX_DEPTH_CM:  return CONFIG_WELLD_SENSOR_MAX_DEPTH_CM;
    case WELLD_SETTING_OFFSET_CM:     return CONFIG_WELLD_SENSOR_OFFSET_CM;
    case WELLD_SETTING_SLEEP_SEC:     return CONFIG_WELLD_SLEEP_DURATION_SEC;
    case WELLD_SETTING_MAX_DEPTH2_CM: return DEFAULT_DEPTH2_CM;
    case WELLD_SETTING_OFFSET2_CM:    return DEFAULT_OFFSET2_CM;
    default:                          return 0;
    }
}

void settings_load(welld_settings_t *out)
{
    nvs_handle_t h;
    bool open = nvs_open(WELLD_NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK;

    for (int id = 0; id < WELLD_SETTING_COUNT; id++) {
        int32_t v = default_value(id);
        if (k_key[id] == NULL) {
            v = sensor_get_offset_cm();
        } else if (open) {
            int32_t stored;
            if (nvs_get_i32(h, k_key[id], &stored) == ESP_OK) v = stored;
        }
        out->value[id] = welld_setting_clamp(id, v);
    }
    if (open) nvs_close(h);
}

void settings_store(const welld_settings_t *values, uint32_t mask)
{
    nvs_handle_t h;
    bool open  = false;
    bool dirty = false;

    for (int id = 0; id < WELLD_SETTING_COUNT; id++) {
        if ((mask & (1UL << id)) == 0) continue;
        int32_t v = welld_setting_clamp(id, values->value[id]);
        ESP_LOGI(TAG, "setting %d = %ld (from the coordinator, used from the next wakeup)",
                 id, (long)v);
        if (k_key[id] == NULL) {
            sensor_set_offset_cm((int)v);   /* write-on-change inside */
            continue;
        }
        if (!open) {
            if (nvs_open(WELLD_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
                ESP_LOGW(TAG, "settings: NVS open failed — not saved");
                return;
            }
            open = true;
        }
        int32_t old;
        if (nvs_get_i32(h, k_key[id], &old) == ESP_OK && old == v) continue;
        esp_err_t err = nvs_set_i32(h, k_key[id], v);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "setting %d write: %s", id, esp_err_to_name(err));
        } else {
            dirty = true;
        }
    }
    if (open) {
        if (dirty) {
            esp_err_t err = nvs_commit(h);
            if (err != ESP_OK) ESP_LOGW(TAG, "settings commit: %s", esp_err_to_name(err));
        }
        nvs_close(h);
    }
}
