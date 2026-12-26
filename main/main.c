#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_sleep.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "sensor.h"
#include "zigbee.h"
#include "welld_core.h"
#include "sdkconfig.h"
#include "welld_nvs.h"
#include "settings.h"
#include "status_led.h"
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

static const char *TAG = "main";

/* After this many consecutive failed send attempts (this wakeup included) the
 * next sleep is stretched to the maximum interval until a send succeeds: a
 * failed wakeup keeps the radio searching for up to ~25 s, so retrying at the
 * normal 5-min cadence during a coordinator outage would drain an 18650 in
 * weeks. There is no automatic network-state wipe — the stack's own rejoin
 * resumes the existing membership when the coordinator returns, while a wipe
 * would orphan the device until permit-join is reopened. The GPIO factory
 * reset is the manual re-pair path. */
#define FAIL_BACKOFF_THRESHOLD  3


/* OTA rollback: count consecutive boots without a successful Zigbee send.
 * If the new OTA image is broken (crashes before send), we roll back to
 * the previous partition after 3 failed boot attempts. An image that crashes
 * even before this guard runs is caught by the bootloader instead — see
 * boot_attempts_init().
 *
 * RTC_NOINIT_ATTR, not RTC_DATA_ATTR: the bootloader loads RTC_DATA_ATTR
 * variables again on every reset except a deep-sleep wakeup, so a crashing
 * image would reset its own counter each time and never reach the limit
 * (the case until 1.5.2). The header's checksum tells real data from the
 * random contents after a power-on.
 *
 * The counter is armed only while the running image is UNPROVEN: NVS key
 * WELLD_NVS_KEY_IMG_OK stores the version string of the last image that
 * completed a successful send. An image that has EVER sent successfully is
 * never rolled back — otherwise a routine coordinator outage (3 wakeups
 * without an ACK) would flip a healthy image back to the old slot, which
 * would then re-OTA ~1.5 MB over the radio. Storing the version string
 * (rather than a bool) self-invalidates the marker when a new image boots:
 * a fresh OTA image sees a mismatching string and is unproven until its own
 * first successful send. */
/* Magic bumped 0x574C4403 → 0x574C4408 for the checksum and image_id. */
#define BOOT_ATTEMPTS_MAGIC  0x574C4408UL
#define BOOT_ATTEMPTS_LIMIT  3

RTC_NOINIT_ATTR static struct {
    welld_rtc_header_t hdr;
    uint32_t image_id;   /* the image that count belongs to */
    uint8_t  count;      /* increments each boot, cleared on ZB_SENT */
} s_boot_attempts;

static void boot_attempts_seal(void)
{
    welld_rtc_seal(&s_boot_attempts.hdr, BOOT_ATTEMPTS_MAGIC, sizeof(s_boot_attempts));
}

/* True when the proven-image marker in NVS matches the running image's
 * version string. Requires NVS to be initialised. */
static bool image_is_proven(void)
{
    nvs_handle_t h;
    char stored[sizeof(((esp_app_desc_t *)0)->version)];
    size_t len = sizeof(stored);
    bool proven = false;
    if (nvs_open(WELLD_NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_str(h, WELLD_NVS_KEY_IMG_OK, stored, &len) == ESP_OK) {
            proven = (strcmp(stored, esp_app_get_description()->version) == 0);
        }
        nvs_close(h);
    }
    return proven;
}

/* Stamp the running image's version string as the proven marker.
 * Called only from the post-send success path, which can never coincide
 * with the low-battery no-NVS-writes rule (the guard skips the send
 * entirely). Write-on-change: skipped when the stored string already
 * matches, so this costs one NVS commit per new image, not per wakeup. */
static void image_mark_proven(void)
{
    if (image_is_proven()) {
        return;
    }
    nvs_handle_t h;
    if (nvs_open(WELLD_NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
        const char *ver = esp_app_get_description()->version;
        esp_err_t err = nvs_set_str(h, WELLD_NVS_KEY_IMG_OK, ver);
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "image v%s marked proven — OTA rollback disarmed", ver);
        } else {
            ESP_LOGW(TAG, "proven-image marker write: %s", esp_err_to_name(err));
        }
        nvs_close(h);
    }
}

/* Hand a freshly updated image over from the bootloader's rollback to the
 * counter below. With CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE the bootloader
 * starts a new image once in the PENDING_VERIFY state and goes back to the
 * previous one if it resets before it is marked valid — which covers a crash
 * ahead of this point. From here on the counter takes over: the bootloader's
 * single attempt would undo a good update as soon as the coordinator was
 * unreachable for one wakeup.
 * The state is checked first so that an image flashed over USB, which has no
 * update state, does not log an error on every boot. */
static void image_confirm_started(void)
{
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "new image not marked as started: %s", esp_err_to_name(err));
        }
    }
}

static void boot_attempts_init(void)
{
    if (!welld_rtc_valid(&s_boot_attempts.hdr, BOOT_ATTEMPTS_MAGIC, sizeof(s_boot_attempts))) {
        memset(&s_boot_attempts, 0, sizeof(s_boot_attempts));
    }
    uint32_t running_id;
    memcpy(&running_id, esp_app_get_description()->app_elf_sha256, sizeof(running_id));
    /* A proven image is pinned to 0, so accumulated coordinator outages can
     * never roll back a known-good image. */
    bool roll_back = welld_boot_attempt(&s_boot_attempts.image_id, &s_boot_attempts.count,
                                        running_id, image_is_proven(), BOOT_ATTEMPTS_LIMIT);
    boot_attempts_seal();
    /* Only now: the attempt is on record before the bootloader lets go. */
    image_confirm_started();

    if (roll_back) {
        ESP_LOGW(TAG, "boot attempt %d/%d — rolling back to previous firmware",
                 s_boot_attempts.count, BOOT_ATTEMPTS_LIMIT);
        /* The previous image lives in the inactive OTA slot. We cannot use
         * esp_ota_get_last_invalid_partition() here: nothing ever marks the
         * old slot ESP_OTA_IMG_INVALID in this app-level rollback scheme, so
         * that call always returns NULL and rollback would never fire.
         * esp_ota_get_partition_description() gates against an empty slot
         * (first flash, no OTA yet): it fails on erased flash. */
        const esp_partition_t *run  = esp_ota_get_running_partition();
        const esp_partition_t *prev = esp_ota_get_next_update_partition(NULL);
        esp_app_desc_t prev_desc;
        if (prev && prev != run &&
            esp_ota_get_partition_description(prev, &prev_desc) == ESP_OK) {
            esp_err_t err = esp_ota_set_boot_partition(prev);
            if (err == ESP_OK) {
                ESP_LOGI(TAG, "OTA rollback → %s (v%s)", prev->label, prev_desc.version);
                /* Clear the counter before restarting: it survives
                 * esp_restart(). (The previous image has another image_id
                 * and starts from 0 anyway.) */
                s_boot_attempts.count = 0;
                boot_attempts_seal();
                esp_restart();
            } else {
                ESP_LOGE(TAG, "rollback failed: %s", esp_err_to_name(err));
            }
        } else {
            ESP_LOGW(TAG, "no valid previous partition to roll back to");
        }
        s_boot_attempts.count = 0;
        boot_attempts_seal();
    }
}

static void boot_attempts_clear(void)
{
    s_boot_attempts.count = 0;
    boot_attempts_seal();
}

/* A wakeup that never attempts a send (low-battery guard) must not count
 * towards rollback — the image had no chance to prove itself, and 3
 * consecutive low-battery skips would otherwise roll back an unproven-but-
 * working image. RTC-memory only; safe under the low-battery
 * no-NVS-writes rule. */
static void boot_attempts_uncount(void)
{
    if (s_boot_attempts.count > 0) {
        s_boot_attempts.count--;
        boot_attempts_seal();
    }
}

/* Power-profiling: time spent in each phase of the wake cycle (us).
 * Logged before deep sleep to help optimize battery life. */
static struct {
    int64_t t_i2c_init;
    int64_t t_sensors;
    int64_t t_zigbee;
    int64_t t_total;
} s_profile;

/* Bump this constant whenever the struct layout below changes.
 * A mismatch on wakeup (e.g. after an OTA that reorders fields) zeroes the
 * struct and treats the boot as cold, preventing stale data from producing a
 * spurious rate-of-change spike. Encode as 'W','E','L','D' + version byte. */
#define HISTORY_MAGIC 0x574C4401UL

/* RTC slow memory: preserved across deep sleep, zeroed on any other reset —
 * after a crash or an update the elapsed time is not known, so the next rate
 * is NaN rather than a wrong one.
 *
 * Tracks the last valid water level and the cumulative time elapsed since that
 * reading (sleep duration + active phase of each intermediate wakeup) so the
 * rate-of-change calculation uses actual elapsed time rather than just the
 * programmed sleep interval. */
RTC_DATA_ATTR static struct {
    uint32_t magic;
    bool     valid;
    float    last_level_m;
    uint32_t elapsed_since_last_valid_sec;
    uint32_t pending_sleep_sec;
    uint32_t last_active_sec;   /* active-phase duration of the previous wakeup */
} s_history;

/* Store-and-forward buffer: readings saved when Zigbee send fails.
 * On the next successful send, the backlog is burst-reported so the
 * coordinator receives the full history (preserving rate accuracy).
 * Preserved across deep sleep and across a crash or watchdog restart
 * (RTC_NOINIT_ATTR, see s_boot_attempts); empty after a power-on. */
/* Magic bumped 0x574C4404 → 0x574C4406 when the dead sleep_sec[] field was
 * removed (RTC layout change; 0x574C4405 is taken by the RTC event log), and
 * 0x574C4406 → 0x574C4407 when level2_m[] was added for loop 2 (1.4.0), and
 * 0x574C4407 → 0x574C4409 for the checksum (1.6.0). */
#define STORE_MAGIC      0x574C4409UL
#define STORE_ENTRIES    ZIGBEE_MAX_BACKLOG

RTC_NOINIT_ATTR static struct {
    welld_rtc_header_t hdr;
    uint8_t  count;
    float    level_m[STORE_ENTRIES];
    float    level2_m[STORE_ENTRIES];   /* loop 2 (J5); -1 when disabled or no reading */
    float    battery_v[STORE_ENTRIES];
    float    temp_c[STORE_ENTRIES];
} s_store;

static void store_seal(void)
{
    welld_rtc_seal(&s_store.hdr, STORE_MAGIC, sizeof(s_store));
}

static void store_clear(void)
{
    s_store.count = 0;
    store_seal();
}

/* Once per boot, before the store is used. A software restart is the end of
 * an update (the backlog went out before the download), a rollback or a
 * factory reset: what is still stored was sent already or belongs to a
 * network the device has left, so it starts empty. */
static void store_init(bool software_restart)
{
    if (!welld_rtc_valid(&s_store.hdr, STORE_MAGIC, sizeof(s_store))) {
        memset(&s_store, 0, sizeof(s_store));
        store_seal();
    } else if (software_restart) {
        store_clear();
    } else if (s_store.count > 0) {
        ESP_LOGI(TAG, "%u reading(s) waiting to be sent", (unsigned)s_store.count);
    }
}

static void store_push(float level_m, float level2_m, float battery_v, float temp_c)
{
    if (s_store.count >= STORE_ENTRIES) {
        /* shift oldest out */
        for (int i = 0; i < STORE_ENTRIES - 1; i++) {
            s_store.level_m[i]   = s_store.level_m[i + 1];
            s_store.level2_m[i]  = s_store.level2_m[i + 1];
            s_store.battery_v[i] = s_store.battery_v[i + 1];
            s_store.temp_c[i]    = s_store.temp_c[i + 1];
        }
        s_store.count = STORE_ENTRIES - 1;
    }
    int idx = s_store.count++;
    s_store.level_m[idx]   = level_m;
    s_store.level2_m[idx]  = level2_m;
    s_store.battery_v[idx] = battery_v;
    s_store.temp_c[idx]    = temp_c;
    store_seal();
}

/* RTC event log — small ring buffer of structured events for field debugging.
 * Preserved across deep sleep and across a crash or watchdog restart
 * (RTC_NOINIT_ATTR, see s_boot_attempts) — the crash is what one wants to
 * read about; empty after a power-on. Each entry is a 32-bit
 * timestamp — seconds since the last cold boot, from the RTC-backed system
 * clock (time()), which keeps running through deep sleep; esp_timer would
 * restart at 0 on every wakeup — and an 8-bit event code. */
/* Magic bumped 0x574C4402 → 0x574C4405 when head grew uint8_t → uint32_t
 * (a uint8_t head wrapped after 256 events, making rtc_log_print() report
 * an empty/short log once per wrap), and 0x574C4405 → 0x574C440A for the
 * checksum (1.6.0). */
#define RTC_LOG_MAGIC    0x574C440AUL
#define RTC_LOG_ENTRIES  16

/* Codes are stable across firmware versions (the ring survives OTA), so
 * retired codes keep their decode entries and are never reused. */
typedef enum {
    RTC_EVT_BOOT            = 0x01,
    RTC_EVT_SENSOR_OK       = 0x02,
    RTC_EVT_ZB_SENT         = 0x03,
    RTC_EVT_ZB_FAIL         = 0x04,
    RTC_EVT_LOW_BATT_SKIP   = 0x05,
    RTC_EVT_NVS_WIPE        = 0x06,   /* retired 1.2.0: automatic NVS wipe removed */
    RTC_EVT_OTA_START       = 0x07,   /* reserved — never logged */
    RTC_EVT_OTA_COMPLETE    = 0x08,   /* reserved — a completed OTA reboots */
    RTC_EVT_OTA_ABORT       = 0x09,
    RTC_EVT_FACTORY_RESET   = 0x0B,
    RTC_EVT_BROWNOUT        = 0x0C,
    RTC_EVT_WATCHDOG        = 0x0D,
    RTC_EVT_BATT_INVALID    = 0x0E,   /* battery read failed or implausible — guard blind */
    RTC_EVT_SETTINGS        = 0x0F,   /* settings written over Zigbee and saved */
    RTC_EVT_CRASH           = 0x10,   /* previous run ended in a panic */
} rtc_event_t;

RTC_NOINIT_ATTR static struct {
    welld_rtc_header_t hdr;
    uint32_t head;   /* total events ever logged; index = head % RTC_LOG_ENTRIES */
    uint32_t ts[RTC_LOG_ENTRIES];
    uint8_t  ev[RTC_LOG_ENTRIES];
} s_rtc_log;

static void rtc_log_init(void)
{
    if (!welld_rtc_valid(&s_rtc_log.hdr, RTC_LOG_MAGIC, sizeof(s_rtc_log))) {
        memset(&s_rtc_log, 0, sizeof(s_rtc_log));
        welld_rtc_seal(&s_rtc_log.hdr, RTC_LOG_MAGIC, sizeof(s_rtc_log));
    }
}

static void rtc_log_event(rtc_event_t ev)
{
    uint32_t now_sec = (uint32_t)time(NULL);
    uint32_t idx = s_rtc_log.head % RTC_LOG_ENTRIES;
    s_rtc_log.ts[idx] = now_sec;
    s_rtc_log.ev[idx] = (uint8_t)ev;
    s_rtc_log.head++;
    welld_rtc_seal(&s_rtc_log.hdr, RTC_LOG_MAGIC, sizeof(s_rtc_log));
}

#ifdef CONFIG_WELLD_RTC_LOG_PRINT_ENABLED
static void rtc_log_print(void)
{
    if (s_rtc_log.head == 0) return;
    uint32_t count = (s_rtc_log.head < RTC_LOG_ENTRIES) ? s_rtc_log.head : RTC_LOG_ENTRIES;
    uint32_t start = (s_rtc_log.head >= RTC_LOG_ENTRIES) ? s_rtc_log.head % RTC_LOG_ENTRIES : 0;
    ESP_LOGI(TAG, "RTC event log (last %u entries):", (unsigned)count);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t idx = (start + i) % RTC_LOG_ENTRIES;
        const char *name = "unknown";
        switch (s_rtc_log.ev[idx]) {
            case RTC_EVT_BOOT:          name = "BOOT";          break;
            case RTC_EVT_SENSOR_OK:     name = "SENSOR_OK";     break;
            case RTC_EVT_ZB_SENT:       name = "ZB_SENT";       break;
            case RTC_EVT_ZB_FAIL:       name = "ZB_FAIL";       break;
            case RTC_EVT_LOW_BATT_SKIP: name = "LOW_BATT_SKIP"; break;
            case RTC_EVT_NVS_WIPE:      name = "NVS_WIPE";      break;
            case RTC_EVT_OTA_START:     name = "OTA_START";     break;
            case RTC_EVT_OTA_COMPLETE:  name = "OTA_COMPLETE";  break;
            case RTC_EVT_OTA_ABORT:     name = "OTA_ABORT";     break;
            case RTC_EVT_FACTORY_RESET: name = "FACTORY_RESET"; break;
            case RTC_EVT_BROWNOUT:      name = "BROWNOUT";      break;
            case RTC_EVT_WATCHDOG:      name = "WATCHDOG";      break;
            case RTC_EVT_BATT_INVALID:  name = "BATT_INVALID";  break;
            case RTC_EVT_SETTINGS:      name = "SETTINGS";      break;
            case RTC_EVT_CRASH:         name = "CRASH";         break;
        }
        ESP_LOGI(TAG, "  [%u] t=%lus  %s", (unsigned)i, (unsigned long)s_rtc_log.ts[idx], name);
    }
}
#endif

/* Initialise the Zigbee stack's dedicated NVS partition (WELLD_ZB_STORAGE_
 * PARTITION). esp-zigbee-lib opens it on start-up and abort()s if it cannot,
 * so this must succeed before zigbee_send(); on failure the caller skips the
 * send rather than crash-looping. */
static bool zb_storage_init(void)
{
    esp_err_t err = nvs_flash_init_partition(WELLD_ZB_STORAGE_PARTITION);
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase_partition(WELLD_ZB_STORAGE_PARTITION);
        if (err == ESP_OK) {
            err = nvs_flash_init_partition(WELLD_ZB_STORAGE_PARTITION);
        }
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Zigbee storage partition '%s' unavailable (%s) — was the "
                 "current partition table flashed? Reports disabled.",
                 WELLD_ZB_STORAGE_PARTITION, esp_err_to_name(err));
        return false;
    }
    return true;
}

/* Factory reset: hold GPIO23 LOW at boot to erase NVS and the Zigbee network
 * state, then reboot factory-new — the device steers and needs permit-join
 * on the coordinator to join again. Internal pull-up keeps it HIGH by
 * default; short to GND for reset. The proven-image marker is re-stamped:
 * it is firmware health, not user state, and losing it would re-arm OTA
 * rollback while the device waits for permit-join, letting 3 join-less
 * wakeups flip a healthy image back to the old slot. */
static bool factory_reset_check(void)
{
#ifdef CONFIG_WELLD_FACTORY_RESET_GPIO
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << CONFIG_WELLD_FACTORY_RESET_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    vTaskDelay(pdMS_TO_TICKS(10));  /* let pull-up settle */
    if (!gpio_get_level(CONFIG_WELLD_FACTORY_RESET_GPIO)) {
        ESP_LOGW(TAG, "factory reset GPIO held LOW — erasing NVS and Zigbee network state");
        rtc_log_event(RTC_EVT_FACTORY_RESET);
        bool img_was_proven = image_is_proven();
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
        esp_err_t err = nvs_flash_erase_partition(WELLD_ZB_STORAGE_PARTITION);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Zigbee storage erase failed: %s", esp_err_to_name(err));
        }
        if (img_was_proven) {
            image_mark_proven();
        }
        ESP_LOGI(TAG, "erased; rebooting factory-new");
        status_led_reset_done();
        esp_restart();
        return true;  /* never reached */
    }
#endif
    return false;
}

/* Spare terminal J7 as a contact input (CONFIG_WELLD_SPARE_INPUT_ENABLED).
 * The internal pull resistor is on only while reading — a closed contact
 * draws ~70 uA through it — and the level is the majority of 3 samples 1 ms
 * apart, so a bouncing or noisy contact on a long cable reads as one state.
 * Returns 1 = active, 0 = inactive, -1 = input not enabled. */
static int read_spare_input(void)
{
#if CONFIG_WELLD_SPARE_INPUT_ENABLED
#if CONFIG_WELLD_SPARE_INPUT_ACTIVE_LOW
    const bool active_low = true;
#else
    const bool active_low = false;
#endif
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << CONFIG_WELLD_SPARE_INPUT_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = active_low ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = active_low ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    /* Cable + D12 capacitance (~1 nF) through the ~45 kOhm pull settles in
     * well under 1 ms. */
    esp_rom_delay_us(1000);
    int high = 0;
    for (int i = 0; i < 3; i++) {
        high += gpio_get_level(CONFIG_WELLD_SPARE_INPUT_GPIO);
        esp_rom_delay_us(1000);
    }
    gpio_set_pull_mode(CONFIG_WELLD_SPARE_INPUT_GPIO, GPIO_FLOATING);
    bool level_high = high >= 2;
    return (active_low ? !level_high : level_high) ? 1 : 0;
#else
    return -1;
#endif
}

/* NVS wear-leveling: cache the last-written value so we skip redundant
 * commits. Flash endurance is ~100k cycles; at 288 wakeups/day this
 * extends NVS life from ~1 year to effectively unlimited. */
static uint32_t s_cached_fail_count = UINT32_MAX;

static uint32_t read_fail_count(void)
{
    nvs_handle_t h;
    uint32_t count = 0;
    if (nvs_open(WELLD_NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u32(h, WELLD_NVS_KEY_FAILS, &count);
        nvs_close(h);
    }
    s_cached_fail_count = count;
    return count;
}

static void write_fail_count(uint32_t count)
{
    if (count == s_cached_fail_count) {
        return;  /* no change → skip NVS write entirely */
    }
    nvs_handle_t h;
    if (nvs_open(WELLD_NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
        esp_err_t _err = nvs_set_u32(h, WELLD_NVS_KEY_FAILS, count);
        if (_err != ESP_OK)
            ESP_LOGW(TAG, "fail counter write: %s", esp_err_to_name(_err));
        _err = nvs_commit(h);
        if (_err != ESP_OK)
            ESP_LOGW(TAG, "fail counter commit: %s", esp_err_to_name(_err));
        nvs_close(h);
        s_cached_fail_count = count;
    }
}

/* Power down all peripheral GPIOs, isolate them for deep sleep, and enter
 * deep sleep for the requested duration. Called from every exit path in
 * app_main() so no wake cycle leaks power through partially-driven outputs.
 *
 * Sequence:
 *  1. sensor_pre_sleep_cleanup() — removes ADS1115 DRDY ISR (prevents a
 *     spurious GPIO22 edge from waking the CPU during sleep entry) and
 *     deletes the I2C master bus (prevents port 0 staying claimed across
 *     wakeups).
 *  2. Drive power-control outputs LOW: GPIO5 (VLOOP), GPIO15 (BATT_DIV_EN).
 *     Both are already LOW after sensor reads; driven LOW again here as a
 *     belt-and-suspenders guard before isolation.
 *  3. esp_sleep_config_gpio_isolate() — disconnects all GPIO pads from the
 *     GPIO matrix so outputs hold their last state but draw no dynamic
 *     current.  The power-control outputs are already LOW before this call
 *     so they remain LOW in isolation. */
static void enter_deep_sleep(uint32_t sleep_sec)
{
    sensor_pre_sleep_cleanup();
    gpio_set_level(CONFIG_WELLD_VLOOP_GPIO, 0);
    gpio_set_level(CONFIG_WELLD_BATT_DIV_EN_GPIO, 0);
    esp_sleep_config_gpio_isolate();
    esp_deep_sleep((uint64_t)sleep_sec * 1000000ULL);
}

/* One wake cycle — see CLAUDE.md for the full sequencing rationale. */
void app_main(void)
{
    int64_t wakeup_start_us = esp_timer_get_time();

    /* Put this task under the 30 s task watchdog until the radio starts. The
     * watchdog's own check covers only code that keeps the CPU busy; a driver
     * that waits for ever leaves the idle task running and would keep the
     * device awake until the battery is flat. Everything up to zigbee_send()
     * takes a few seconds at most. */
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_task_wdt_add(NULL));

    rtc_log_init();
    rtc_log_event(RTC_EVT_BOOT);

    /* Log boot reason for field diagnostics */
    esp_reset_reason_t reason = esp_reset_reason();
    switch (reason) {
        case ESP_RST_BROWNOUT:
            ESP_LOGW(TAG, "boot reason: brownout");
            rtc_log_event(RTC_EVT_BROWNOUT);
            break;
        case ESP_RST_TASK_WDT:
        case ESP_RST_INT_WDT:
        case ESP_RST_WDT:
            ESP_LOGW(TAG, "boot reason: watchdog timeout");
            rtc_log_event(RTC_EVT_WATCHDOG);
            break;
        case ESP_RST_PANIC:
            ESP_LOGW(TAG, "boot reason: crash");
            rtc_log_event(RTC_EVT_CRASH);
            break;
        case ESP_RST_DEEPSLEEP:
            ESP_LOGI(TAG, "boot reason: deep-sleep wakeup");
            break;
        case ESP_RST_SW:
            ESP_LOGI(TAG, "boot reason: software restart (OTA, rollback or factory reset)");
            break;
        default:
            ESP_LOGI(TAG, "boot reason: %d", (int)reason);
            break;
    }

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* Factory reset: check GPIO before any other logic */
    factory_reset_check();

    /* Heartbeat flash (status LED D4) — done and dark long before the ADC reads. */
    status_led_heartbeat();

    /* The Zigbee stack's own NVS partition (network keys / PAN / parent). */
    bool zb_storage_ok = zb_storage_init();

    /* OTA rollback protection: count boots without a successful send */
    boot_attempts_init();

    /* Detect a stale or uninitialised RTC struct: any start but a deep-sleep
     * wakeup (the image's zeros), or an OTA that changed the struct layout.
     * Either way, zero the struct and re-stamp the magic so subsequent
     * wakeups are clean. */
    if (s_history.magic != HISTORY_MAGIC) {
        memset(&s_history, 0, sizeof(s_history));
        s_history.magic = HISTORY_MAGIC;
    }
    store_init(reason == ESP_RST_SW);

    /* Accumulate elapsed time from the previous wakeup: both the programmed sleep
     * duration and the active phase, so the rate calculation reflects wall-clock
     * time rather than just sleep time. Must run before every exit path — the
     * I2C-failure abort, the low-battery guard and the normal cycle — or the
     * skipped wakeup's sleep would silently vanish from the next rate window. */
    if (s_history.valid) {
        s_history.elapsed_since_last_valid_sec +=
            s_history.pending_sleep_sec + s_history.last_active_sec;
    }

    /* Print events from previous wakeups — useful for field diagnosis when the
     * device is monitored over USB, but adds up to 17 log lines per production
     * wakeup.  Gated behind CONFIG_WELLD_RTC_LOG_PRINT_ENABLED (default off). */
#ifdef CONFIG_WELLD_RTC_LOG_PRINT_ENABLED
    rtc_log_print();
#endif

    /* Settings the coordinator may have written over Zigbee (saved in NVS),
     * else the Kconfig defaults: each loop's range (depth at 20 mA), each
     * loop's offset and the report interval. */
    welld_settings_t settings;
    settings_load(&settings);
    sensor_set_max_depth_cm(0, (int)settings.value[WELLD_SETTING_MAX_DEPTH_CM]);
    sensor_set_max_depth_cm(1, (int)settings.value[WELLD_SETTING_MAX_DEPTH2_CM]);
    uint32_t normal_sleep_sec = (uint32_t)settings.value[WELLD_SETTING_SLEEP_SEC];

    /* Initialise the I²C bus (ADS1115 + optional MAX17048) and power-control GPIOs.
     * Must be called before any sensor_read_level() or sensor_read_battery_v(). */
    int64_t t0 = esp_timer_get_time();
    if (sensor_i2c_init() != ESP_OK) {
        ESP_LOGE(TAG, "I2C init failed — aborting wakeup");
        s_history.pending_sleep_sec = normal_sleep_sec;
        s_history.last_active_sec =
            (uint32_t)((esp_timer_get_time() - wakeup_start_us) / 1000000LL);
        enter_deep_sleep(normal_sleep_sec);
    }
    s_profile.t_i2c_init = esp_timer_get_time() - t0;

    /* Read the solar charger's /CHRG signal (GPIO6, CN3791 open-drain
     * output) to determine whether solar charging
     * is active. Active-low: LOW means solar charging is in progress.
     * Reported to Zigbee coordinator via zigbee_send(). */
    bool solar_charging = false;
    {
        gpio_config_t in_cfg = {
            .pin_bit_mask = 1ULL << CONFIG_WELLD_SOLAR_DETECT_GPIO,
            .mode         = GPIO_MODE_INPUT,
            .pull_up_en   = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type    = GPIO_INTR_DISABLE,
        };
        gpio_config(&in_cfg);
        solar_charging = !gpio_get_level(CONFIG_WELLD_SOLAR_DETECT_GPIO);
        if (solar_charging) {
            ESP_LOGI(TAG, "solar charging active (GPIO6 LOW)");
        }
    }

    /* Contact on the spare terminal J7 (-1 when not enabled). */
    int spare_input = read_spare_input();
#if CONFIG_WELLD_SPARE_INPUT_ENABLED
    ESP_LOGI(TAG, "spare input J7: %s", spare_input ? "active" : "inactive");
#endif


    /* Consecutive failed send attempts before this wakeup — reported on EP5
     * and used for the failure backoff below. */
    uint32_t fail_count = read_fail_count();

    /* Read sensors before powering the radio. The ADC is sensitive to 802.15.4
     * RF interference, so all ADC reads must complete before zigbee_send().
     * The battery is read FIRST so the low-battery guard below can run before
     * the level (16 V VLOOP boost) and temperature (DS18B20, whose probe-change
     * path writes the ROM code to NVS) reads — a wakeup that won't report must
     * not burn loop power or touch NVS below the flash-safe voltage. */
    t0 = esp_timer_get_time();
    /* Battery source: the MAX17048 fuel gauge when it has a valid reading
     * (cell voltage ±7.5 mV plus a model-based state of charge for EP8),
     * otherwise the gated divider on ADS1115 AIN2 — no gauge fitted, a
     * gauge within ~1 s of its power-on (VCELL still 0), a failed read, or
     * an implausible value. */
    float gauge_v     = -1.0f;
    float battery_soc = -1.0f;
    float battery_v;
    if (sensor_read_gauge(&gauge_v, &battery_soc) &&
        welld_gauge_reading_valid(gauge_v, battery_soc, CONFIG_WELLD_BATT_EMPTY_MV,
                                  CONFIG_WELLD_BATT_FULL_MV)) {
        battery_v = gauge_v;
    } else {
        battery_soc = -1.0f;
        battery_v   = sensor_read_battery_v();
    }
    welld_batt_state_t batt_state = welld_battery_state(battery_v, CONFIG_WELLD_BATT_EMPTY_MV,
                                                        CONFIG_WELLD_BATT_FULL_MV);
    if (batt_state == WELLD_BATT_INVALID) {
        /* No usable battery reading from either source: the divider read
         * failed, or its value is one a running device cannot have (below
         * ~2 V: no divider fitted, Q5/R7 open, AIN2 floating; far above full
         * charge: R8 open). Don't let it trip the low-battery guard on every
         * wakeup — but the guard is now blind, so say so: an RTC event
         * locally, and EP2 reports -1, which the converter publishes as
         * battery_voltage/battery = null. */
        if (battery_v < 0.0f) {
            ESP_LOGW(TAG, "battery read failed (ADS1115 AIN2) — reporting it as unknown");
        } else {
            ESP_LOGW(TAG, "battery reading %.2f V is implausible — divider/AIN2 fault? ignoring it",
                     battery_v);
        }
        rtc_log_event(RTC_EVT_BATT_INVALID);
        battery_v = -1.0f;
    }

    /* Flash programming requires VCC >= 2.7 V. A Zigbee TX burst (up to
     * ~300 mA through the RT9080 in dropout) on a nearly-dead cell can dip
     * below that, corrupting NVS. If the battery is at
     * or below the empty threshold, skip the remaining sensor reads, the send,
     * and all NVS writes, and sleep as long as possible to conserve the
     * remaining charge. */
    if (batt_state == WELLD_BATT_LOW) {
        ESP_LOGW(TAG, "battery critically low (%.2f V <= %.2f V) — skipping send",
                 battery_v, CONFIG_WELLD_BATT_EMPTY_MV / 1000.0f);
        rtc_log_event(RTC_EVT_LOW_BATT_SKIP);
        /* This wakeup never attempts a send — un-count its boot attempt so
         * low-battery skips cannot accumulate towards an OTA rollback.
         * RTC-memory only, so the no-NVS-writes rule holds. */
        boot_attempts_uncount();
        uint32_t low_batt_sleep = normal_sleep_sec;
#ifdef CONFIG_WELLD_SLEEP_MAX_SEC
        if (low_batt_sleep < CONFIG_WELLD_SLEEP_MAX_SEC) low_batt_sleep = CONFIG_WELLD_SLEEP_MAX_SEC;
#endif
        s_history.pending_sleep_sec = low_batt_sleep;
        s_history.last_active_sec =
            (uint32_t)((esp_timer_get_time() - wakeup_start_us) / 1000000LL);
        /* Invalidate the rate history entirely. The level can drift
         * arbitrarily far across a low-battery blackout while the elapsed
         * accumulator is repeatedly reset here, so pairing the stale
         * last_level_m with a short elapsed window on recovery would
         * produce a huge false rate spike. Invalidating means the first
         * valid reading after recovery re-seeds history and reports
         * rate = NaN once (EP4 report skipped). */
        s_history.valid = false;
        s_history.elapsed_since_last_valid_sec = 0;
        enter_deep_sleep(low_batt_sleep);
    }

    /* Battery is healthy — read the remaining sensors (still before the radio).
     * sensor_read_levels() returns the water column above each transducer
     * (loop 2 = -1 unless CONFIG_WELLD_LOOP2_ENABLED), both in one VLOOP
     * window. */
    float level_m;
    float level2_m;
    sensor_read_levels(&level_m, &level2_m);
    float temperature_c = sensor_read_temperature();
    s_profile.t_sensors = esp_timer_get_time() - t0;
    if (level_m >= 0.0f) {
        rtc_log_event(RTC_EVT_SENSOR_OK);
        /* Density correction applies to the water column only; the offset is
         * geometry (where zero is), so it is added afterwards. */
        if (temperature_c > -127.0f) {
            level_m = sensor_level_temp_compensate(level_m, temperature_c);
        }
        level_m = sensor_apply_level_offset(level_m);
    }
#if CONFIG_WELLD_LOOP2_ENABLED
    /* Loop 2: offset only. The DS18B20 sits with the loop 1 transducer, and
     * the density correction is below 0.1 % in well water. */
    if (level2_m >= 0.0f) {
        level2_m = sensor_level_with_offset(level2_m,
                                            (int)settings.value[WELLD_SETTING_OFFSET2_CM]);
    }
#endif

#ifdef CONFIG_WELLD_SELFTEST_ENABLED
    sensor_selftest();
#endif

    float rate_cm_per_hour = NAN;
    if (s_history.valid && level_m >= 0.0f) {
        rate_cm_per_hour = welld_rate_cm_per_hour(s_history.last_level_m,
                                                   level_m,
                                                   s_history.elapsed_since_last_valid_sec);
    }

    /* Zigbee send with store-and-forward burst. Without its storage partition
     * the stack would abort() on start-up, so count the wakeup as a failed
     * send instead (store-and-forward and the failure backoff still apply). */
    t0 = esp_timer_get_time();
    /* From here this task only waits, for minutes during an update;
     * zigbee_send() limits that itself. */
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_task_wdt_delete(NULL));
    zigbee_set_settings(&settings);
    bool sent = zb_storage_ok &&
                zigbee_send(level_m, level2_m, battery_v, battery_soc, temperature_c,
                            rate_cm_per_hour, fail_count, solar_charging, spare_input,
                            s_store.count,
                            s_store.level_m, s_store.level2_m, s_store.battery_v,
                            s_store.temp_c);
    s_profile.t_zigbee = esp_timer_get_time() - t0;
    if (zb_storage_ok && zigbee_ota_aborted()) {
        rtc_log_event(RTC_EVT_OTA_ABORT);
    }
    if (!sent) {
        if (zb_storage_ok && zigbee_not_joined()) {
            status_led_not_joined();
        } else {
            status_led_send_failed();
        }
    }

    switch (welld_post_send_action(fail_count, sent)) {
    case WELLD_FAIL_INCREMENT:
        write_fail_count(fail_count + 1);
        ESP_LOGW(TAG, "Zigbee send failed (%lu consecutive)",
                 (unsigned long)(fail_count + 1));
        rtc_log_event(RTC_EVT_ZB_FAIL);
        /* The backlog may have arrived before the link failed. */
        if (zb_storage_ok && zigbee_backlog_delivered()) {
            store_clear();
        }
        /* Save reading for next successful send */
        store_push(level_m, level2_m, battery_v, temperature_c);
        break;
    case WELLD_FAIL_RESET:
        write_fail_count(0);
        /* fall through */
    case WELLD_FAIL_NONE:
        rtc_log_event(RTC_EVT_ZB_SENT);
        store_clear();
        boot_attempts_clear();
        /* First successful send from this image disarms OTA rollback
         * (write-on-change; a no-op on every later wakeup). Cannot coincide
         * with the low-battery no-NVS-writes path — that path never sends. */
        image_mark_proven();
        break;
    }

    /* Update history only on valid readings. Bad reading → history holds the
     * previous valid level + accumulating elapsed for the next good one. */
    if (level_m >= 0.0f) {
        s_history.valid                        = true;
        s_history.last_level_m                 = level_m;
        s_history.elapsed_since_last_valid_sec = 0;
    }

    /* Settings written over Zigbee this wakeup: save them (the battery is
     * healthy here — the low-battery path never reaches the radio) and use
     * them: a new interval from this sleep on, the rest from the next reading.
     * A new range or offset for loop 1 shifts the reported level, which the
     * next rate of change would show as a false jump — restart the history. */
    {
        uint32_t written = zb_storage_ok ? zigbee_settings_written(&settings) : 0;
        if (written != 0) {
            settings_store(&settings, written);
            rtc_log_event(RTC_EVT_SETTINGS);
            normal_sleep_sec = (uint32_t)settings.value[WELLD_SETTING_SLEEP_SEC];
            if (written & WELLD_SETTINGS_LEVEL1_MASK) {
                s_history.valid                        = false;
                s_history.elapsed_since_last_valid_sec = 0;
            }
        }
    }

    uint32_t sleep_sec = normal_sleep_sec;
#if CONFIG_WELLD_ADAPTIVE_SLEEP_ENABLED
    if (!isnan(rate_cm_per_hour)) {
        sleep_sec = welld_adaptive_sleep_sec(rate_cm_per_hour,
                                             normal_sleep_sec,
                                             CONFIG_WELLD_SLEEP_MIN_SEC,
                                             CONFIG_WELLD_SLEEP_MAX_SEC);
    }
#endif
    /* Coordinator-outage backoff (see FAIL_BACKOFF_THRESHOLD). */
    {
        uint32_t fails_now   = sent ? 0 : fail_count + 1;
#ifdef CONFIG_WELLD_SLEEP_MAX_SEC
        uint32_t backoff_sec = CONFIG_WELLD_SLEEP_MAX_SEC;
#else
        uint32_t backoff_sec = normal_sleep_sec;
#endif
        uint32_t backed_off = welld_fail_backoff_sleep_sec(fails_now, FAIL_BACKOFF_THRESHOLD,
                                                           sleep_sec, backoff_sec);
        if (backed_off != sleep_sec) {
            ESP_LOGW(TAG, "%lu consecutive send failures — backing off to %lu s",
                     (unsigned long)fails_now, (unsigned long)backed_off);
        }
        sleep_sec = backed_off;
    }
    s_history.pending_sleep_sec = sleep_sec;
    s_history.last_active_sec =
        (uint32_t)((esp_timer_get_time() - wakeup_start_us) / 1000000LL);

    s_profile.t_total = esp_timer_get_time() - wakeup_start_us;
    ESP_LOGI(TAG, "profile: i2c=%lld us sensors=%lld us zigbee=%lld us total=%lld us",
             s_profile.t_i2c_init, s_profile.t_sensors, s_profile.t_zigbee, s_profile.t_total);

    ESP_LOGI(TAG, "sleeping %lu s", (unsigned long)sleep_sec);

#ifdef CONFIG_WELLD_DIAGNOSTIC_MODE_ENABLED
    {
        uint32_t stay_ms = CONFIG_WELLD_DIAGNOSTIC_STAY_AWAKE_SEC * 1000U;
        /* uint32_t is unsigned long on ESP-IDF's RISC-V toolchain — %u is a
         * -Werror=format build break once this option is enabled. */
        ESP_LOGI(TAG, "diagnostic mode — staying awake %lu ms", (unsigned long)stay_ms);
        vTaskDelay(pdMS_TO_TICKS(stay_ms));
    }
#endif

    enter_deep_sleep(sleep_sec);
}
