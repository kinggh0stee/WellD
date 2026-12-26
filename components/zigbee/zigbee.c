#include "zigbee.h"
#include "welld_core.h"
#include "welld_nvs.h"
#include "esp_zigbee.h"
#include "ezbee/bdb.h"
#include "ezbee/zcl/zcl_core.h"
#include "ezbee/zcl/cluster/basic_desc.h"
#include "ezbee/zcl/cluster/analog_input_desc.h"
#include "ezbee/zcl/cluster/temperature_measurement_desc.h"
#include "ezbee/zcl/cluster/ota_upgrade_desc.h"
#include "ezbee/zcl/cluster/ota_upgrade.h"
#include "ezbee/zcl/cluster/custom.h"
#include "ezbee/zcl/zcl_general_cmd.h"
#include "ezbee/nwk.h"
#include "ezbee/zha.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_random.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "sdkconfig.h"
#include <math.h>
#include <string.h>

static const char *TAG = "zigbee";

#define EP_LEVEL         1
#define EP_BATTERY       2
#define EP_TEMPERATURE   3
#define EP_RATE          4
#define EP_FAILS         5
#define EP_LQI           6
#define EP_SOLAR         7
#define EP_BATTERY_SOC   8
#define EP_LEVEL2        9   /* loop 2 (J5) — only with CONFIG_WELLD_LOOP2_ENABLED */
#define EP_SPARE         10  /* J7 contact — only with CONFIG_WELLD_SPARE_INPUT_ENABLED */
#define SEND_DELAY_MS    CONFIG_WELLD_ZIGBEE_SEND_DELAY_MS
#define TOTAL_TIMEOUT_MS 25000  /* max time to find coordinator before giving up */
#define JOIN_AWAKE_MS    (CONFIG_WELLD_ZIGBEE_JOIN_AWAKE_SEC * 1000)

/* OTA image identity — both fields must match the header of every .zigbee file
   built for this device. Using 0xFFFF (wildcard) would accept images from any
   OTA server with any manufacturer code (a security risk — a rogue OTA server
   on the same Zigbee network could flash arbitrary firmware).
   0x1234 / 0x0001 are placeholder values; a production deployment should use
   an allocated Zigbee Alliance manufacturer code for 0x1234. The device
   rejects images where either field mismatches, making these a meaningful
   access-control check even with placeholder values. */
#define OTA_MANUFACTURER_CODE  0x1234
#define OTA_IMAGE_TYPE         0x0001
#define OTA_HW_VERSION         0x0001   /* advertised in Query Next Image */

/* Event bits used to synchronise zb_task with zigbee_send() on the main task:
 * either one ends the wait. Whether the readings count as sent is decided by
 * the acknowledgements alone (s_delivery), so a FAIL_BIT from an update that
 * failed after they arrived does not fail the send.
 *
 * There is deliberately no "stack stopped" bit: esp-zigbee-lib 2.x's
 * esp_zigbee_launch_mainloop() only returns if select() fails, so the stack
 * cannot be torn down from inside its own callbacks (esp_zigbee_deinit()
 * there frees the task queue, lock and radio workflow the loop is still
 * using, and the loop then spins on an empty workflow list instead of
 * returning). zigbee_send() parks the stack under its lock instead and the
 * caller deep-sleeps — the same end state as the SDK's deep-sleep end-device
 * example, which enters deep sleep from inside the running stack. */
#define SENT_BIT    BIT0   /* all reports acknowledged and the finish window elapsed */
#define FAIL_BIT    BIT1   /* no network, a report not acknowledged, timeout, or OTA error */

/* ZCL character strings: first byte is length, no null terminator */
static char s_manufacturer[] = "\x05WellD";
static char s_model[]        = "\x08WellD-v1";
static char s_sw_build_id[18]; /* 1-byte length prefix + up to 16 chars */

/* Sensor values written by zigbee_send() (main task) and read by zb_task.
 * A portMEMORY_BARRIER() in zigbee_send() orders the writes against the
 * xTaskCreate() call so the compiler cannot move them past task creation. */
static EventGroupHandle_t s_events;
static float s_level_m;
static float s_level2_m;          /* loop 2; negative = no reading */
static float s_battery_v;
static float s_battery_soc_pct;   /* fuel-gauge state of charge; -1 = unknown */
static float s_temperature_c;
static float s_rate_cm_per_hour;  /* NaN = "no history yet", do not report */
static bool  s_solar_charging;
static int   s_spare_input;       /* 1 = active, 0 = inactive, -1 = not enabled */
static uint8_t s_store_count;
static const float *s_store_level_m;
static const float *s_store_level2_m;
static const float *s_store_battery_v;
static const float *s_store_temp_c;

/* volatile because s_ota_in_progress is written inside zb_task (via the Zigbee
   stack callbacks) and read by the alarm callbacks in the same task context —
   volatile prevents the compiler from caching the value across calls. */
static volatile bool   s_ota_in_progress  = false;
static volatile bool   s_ota_begin_failed = false;
static volatile bool   s_ota_aborted      = false;  /* see zigbee_ota_aborted() */
static int64_t         s_ota_last_block_us = 0; /* time of the last OTA progress */
static esp_ota_handle_t s_ota_handle     = 0;
static const esp_partition_t *s_ota_partition = NULL;
static welld_ota_parser_t s_ota_parser;     /* strips the .zigbee header/elements */
static uint32_t        s_zb_fails        = 0;   /* copied from main task before xTaskCreate */

/* Settings over Zigbee (WELLD_ZB_SETTINGS_CLUSTER_ID on EP_LEVEL). s_settings
   holds the values in effect (set by zigbee_set_settings() before the task
   starts); a write from the coordinator lands in s_settings_written, value
   first, then its bit in s_settings_written_mask — zigbee_settings_written()
   reads them after zigbee_send() has parked the stack. */
static welld_settings_t  s_settings;
static welld_settings_t  s_settings_written;
static volatile uint32_t s_settings_written_mask = 0;
/* True while the device has no network: factory-new at start-up and not
   (yet) joined by steering. See zigbee_not_joined(). */
static volatile bool     s_not_joined = false;
/* The device joined a network in this wakeup, at s_joined_us: it stays awake
   for JOIN_AWAKE_MS from then on. */
static volatile bool     s_just_joined = false;
static int64_t           s_joined_us   = 0;
/* Attribute storage handed to the stack (uint16 or int16 per setting). */
static union {
    uint16_t u;
    int16_t  s;
} s_settings_attr[WELLD_SETTING_COUNT];

/* FreeRTOS software timers replace esp_zb_scheduler_alarm so we avoid
   including the deprecated compat header. Timer callbacks post work items
   into the Zigbee task queue via esp_zigbee_task_queue_post(). */
static TimerHandle_t s_timeout_timer = NULL;
static TimerHandle_t s_finish_timer  = NULL;

/* Forward declarations */
static void do_finish_window(void *ctx);
static void do_timeout_check(void *ctx);

/* Fired TOTAL_TIMEOUT_MS after the Zigbee loop starts. If OTA is in progress
   we reschedule rather than ending the cycle — a Zigbee OTA of a ~650 KB
   image takes many minutes. The stall check measures time since the last
   OTA progress (CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC), not since the start, so
   a slow-but-moving transfer is never cut off while a hung one is.
   Once OTA finishes (reboot) or fails (clears s_ota_in_progress), the next
   fire raises FAIL_BIT to wake zigbee_send(). */
static void timeout_timer_cb(TimerHandle_t xTimer)
{
    esp_zigbee_task_queue_post(do_timeout_check, NULL);
}

/* Abort an OTA download in progress and release zigbee_send(). */
static void ota_fail(const char *why)
{
    ESP_LOGE(TAG, "OTA failed: %s — aborting", why);
    s_ota_aborted = true;
    if (s_ota_in_progress) {
        esp_ota_abort(s_ota_handle);
        s_ota_in_progress = false;
    }
    xEventGroupSetBits(s_events, FAIL_BIT);
}

/* Executed inside the Zigbee task context (via task_queue_post). */
static void do_timeout_check(void *ctx)
{
    if (s_ota_in_progress) {
        int64_t idle_s = (esp_timer_get_time() - s_ota_last_block_us) / 1000000LL;
        if (idle_s >= CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC) {
            ESP_LOGE(TAG, "OTA stalled: no block for %lld s", (long long)idle_s);
            ota_fail("stall timeout");
            return;
        }
        /* Reschedule for another TOTAL_TIMEOUT_MS */
        xTimerReset(s_timeout_timer, 0);
        return;
    }
    ESP_LOGE(TAG, "timeout — no network, or reports still not acknowledged");
    xEventGroupSetBits(s_events, FAIL_BIT);
}

/* Fired SEND_DELAY_MS after the last report was handed to the stack. The
   window gives the coordinator time to write settings and to offer an update.
   The cycle then ends as soon as every report is acknowledged — normally they
   are by now — and an update that started in the window ends it later. */
static void finish_timer_cb(TimerHandle_t xTimer)
{
    esp_zigbee_task_queue_post(do_finish_window, NULL);
}

/* welld_ota_parser sink: write one run of upgrade-image bytes to flash. */
static bool ota_write_sink(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    return esp_ota_write(s_ota_handle, data, len) == ESP_OK;
}

/* OTA client progress — called by the Zigbee stack for every stage, per the
 * esp-zigbee-sdk 2.0.1 OTA client contract:
 *
 *   START     → open an esp_ota handle on the inactive slot, reset the parser
 *   RECEIVING → the block is a slice of the raw .zigbee FILE (OTA header and
 *               sub-element headers included); only the Upgrade Image
 *               element's bytes are written to flash (welld_ota_parser)
 *   CHECK     → the whole file arrived and parsed cleanly
 *   APPLY     → esp_ota_end() (image validation) + set the boot partition
 *   FINISH    → reboot into the new image
 *   ABORT     → drop the partial image
 *
 * msg->out.result tells the stack whether to continue (SUCCESS) or abort. */
static void ota_progress(ezb_zcl_ota_upgrade_client_progress_message_t *msg)
{
    msg->out.result = EZB_ZCL_STATUS_SUCCESS;

    switch (msg->in.progress) {
    case EZB_ZCL_OTA_UPGRADE_PROGRESS_START: {
        uint32_t file_size = msg->in.start.image_size;
        s_ota_last_block_us = esp_timer_get_time();
        /* esp_ota_get_next_update_partition selects whichever of ota_0/ota_1
           is not currently running, so we always write to the inactive slot */
        s_ota_partition = esp_ota_get_next_update_partition(NULL);
        if (!s_ota_partition) {
            ESP_LOGE(TAG, "OTA: no update partition found");
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            s_ota_begin_failed = true;
            return;
        }
        /* Erase only what the file needs (it is a few dozen bytes larger
           than the app image) instead of the whole 1.5 MB slot, and let
           esp_ota_begin reject a file that cannot fit. */
        if (esp_ota_begin(s_ota_partition, file_size ? file_size : OTA_SIZE_UNKNOWN,
                          &s_ota_handle) != ESP_OK) {
            ESP_LOGE(TAG, "OTA: esp_ota_begin failed (file %lu bytes)",
                     (unsigned long)file_size);
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            s_ota_begin_failed = true;
            return;
        }
        welld_ota_parser_init(&s_ota_parser, file_size);
        s_ota_in_progress = true;
        ESP_LOGI(TAG, "OTA started → %s (file v0x%08lx, %lu bytes)", s_ota_partition->label,
                 (unsigned long)msg->in.start.file_version, (unsigned long)file_size);
        break;
    }

    case EZB_ZCL_OTA_UPGRADE_PROGRESS_RECEIVING:
        if (!s_ota_in_progress) {
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            break;
        }
        s_ota_last_block_us = esp_timer_get_time();
        if (!welld_ota_parser_feed(&s_ota_parser, msg->in.receiving.block,
                                   msg->in.receiving.block_size, ota_write_sink, NULL)) {
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            ota_fail("malformed .zigbee file or flash write error");
        }
        break;

    case EZB_ZCL_OTA_UPGRADE_PROGRESS_CHECK:
        if (!s_ota_in_progress || !welld_ota_parser_complete(&s_ota_parser)) {
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            ota_fail("incomplete image");
        }
        break;

    case EZB_ZCL_OTA_UPGRADE_PROGRESS_APPLY:
        /* esp_ota_end validates the image (and its signature under Secure
           Boot); esp_ota_set_boot_partition updates otadata so the
           bootloader selects the new image on the next boot. */
        if (!s_ota_in_progress) {
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            break;
        }
        /* esp_ota_end frees the handle whatever its result — clear the flag
           first so ota_fail() cannot esp_ota_abort() a consumed handle. */
        s_ota_in_progress = false;
        esp_err_t end_err = esp_ota_end(s_ota_handle);
        s_ota_handle = 0;
        if (end_err != ESP_OK || esp_ota_set_boot_partition(s_ota_partition) != ESP_OK) {
            msg->out.result = EZB_ZCL_STATUS_ABORT;
            ota_fail("image validation or boot-partition update");
            break;
        }
        /* Keep zigbee_send() waiting until FINISH reboots us; restart the
           stall window for the server's upgrade-time delay. (Should the
           stall check fire anyway, the new image is already the boot
           partition and takes over at the next wakeup.) */
        s_ota_in_progress   = true;
        s_ota_last_block_us = esp_timer_get_time();
        ESP_LOGI(TAG, "OTA image applied (%lu bytes)", (unsigned long)s_ota_parser.image_bytes);
        break;

    case EZB_ZCL_OTA_UPGRADE_PROGRESS_FINISH:
        ESP_LOGI(TAG, "OTA complete — rebooting");
        esp_restart();
        break;

    case EZB_ZCL_OTA_UPGRADE_PROGRESS_ABORT:
        ESP_LOGW(TAG, "OTA aborted by stack");
        if (s_ota_in_progress) ota_fail("aborted by stack");
        break;

    default:
        break;
    }
}

/* Loop 2's settings exist only on a build that reads loop 2. */
static bool setting_present(int id)
{
#if CONFIG_WELLD_LOOP2_ENABLED
    return id >= 0 && id < WELLD_SETTING_COUNT;
#else
    return id >= 0 && id < WELLD_SETTING_COUNT &&
           id != WELLD_SETTING_MAX_DEPTH2_CM && id != WELLD_SETTING_OFFSET2_CM;
#endif
}

static int32_t setting_decode(int id, const void *value)
{
    if (welld_setting_is_signed(id)) {
        int16_t v;
        memcpy(&v, value, sizeof(v));
        return v;
    }
    uint16_t v;
    memcpy(&v, value, sizeof(v));
    return v;
}

/* A write from the coordinator was accepted: keep it for main.c. Reached
   from the custom-cluster write hook and the core set-attribute callback —
   whichever the stack calls; recording the same value twice is harmless. */
static void settings_note_write(uint8_t ep_id, uint16_t attr_id, const void *value)
{
    if (ep_id != EP_LEVEL || value == NULL || !setting_present(attr_id)) return;
    int32_t v = setting_decode(attr_id, value);
    if (!welld_setting_valid(attr_id, v)) return;
    s_settings_written.value[attr_id] = v;
    portMEMORY_BARRIER();
    s_settings_written_mask |= 1UL << attr_id;
    ESP_LOGI(TAG, "setting %u written by the coordinator: %ld", (unsigned)attr_id, (long)v);
}

/* The SDK's custom-cluster hook types take non-const pointers. */
// cppcheck-suppress constParameterCallback
static ezb_zcl_status_t settings_check_value(uint16_t attr_id, uint8_t ep_id, void *value)
{
    if (ep_id != EP_LEVEL || value == NULL || !setting_present(attr_id)) {
        return EZB_ZCL_STATUS_INVALID_VALUE;
    }
    return welld_setting_valid(attr_id, setting_decode(attr_id, value))
               ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INVALID_VALUE;
}

// cppcheck-suppress constParameterCallback
static void settings_write_attr(uint8_t ep_id, uint16_t attr_id, void *new_value, uint16_t manuf_code)
{
    (void)manuf_code;
    settings_note_write(ep_id, attr_id, new_value);
}

static void settings_cluster_init(uint8_t ep_id)   { (void)ep_id; }
static void settings_cluster_deinit(uint8_t ep_id) { (void)ep_id; }

static ezb_zcl_cluster_desc_t make_settings_cluster(void)
{
    ezb_zcl_custom_cluster_config_t cfg = {
        .cluster_id  = WELLD_ZB_SETTINGS_CLUSTER_ID,
        .init_func   = settings_cluster_init,
        .deinit_func = settings_cluster_deinit,
    };
    ezb_zcl_cluster_desc_t desc = ezb_zcl_custom_create_cluster_desc(&cfg, EZB_ZCL_CLUSTER_SERVER);
    for (int id = 0; id < WELLD_SETTING_COUNT; id++) {
        if (!setting_present(id)) continue;
        int32_t v = welld_setting_clamp(id, s_settings.value[id]);
        uint8_t type;
        if (welld_setting_is_signed(id)) {
            s_settings_attr[id].s = (int16_t)v;
            type = EZB_ZCL_ATTR_TYPE_INT16;
        } else {
            s_settings_attr[id].u = (uint16_t)v;
            type = EZB_ZCL_ATTR_TYPE_UINT16;
        }
        if (ezb_zcl_custom_cluster_desc_add_attr(desc, (uint16_t)id, type,
                EZB_ZCL_ATTR_ACCESS_READ_WRITE | EZB_ZCL_ATTR_ACCESS_REPORTING,
                &s_settings_attr[id]) != EZB_ERR_NONE) {
            ESP_LOGW(TAG, "settings attribute %d not added", id);
        }
    }
    ezb_zcl_custom_cluster_handlers_t handlers = {
        .cluster_id     = WELLD_ZB_SETTINGS_CLUSTER_ID,
        .cluster_role   = EZB_ZCL_CLUSTER_SERVER,
        .check_value_cb = settings_check_value,
        .write_attr_cb  = settings_write_attr,
    };
    if (ezb_zcl_custom_cluster_handlers_register(&handlers) != EZB_ERR_NONE) {
        ESP_LOGW(TAG, "settings cluster handlers not registered");
    }
    return desc;
}

/* Report the settings in effect, so the coordinator shows what the device
   uses (one frame per attribute; ~1 ms of radio each). */
static void report_settings(void)
{
    ezb_zcl_report_attr_cmd_t report = {
        .cmd_ctrl = {
            .dst_addr   = EZB_ADDRESS_SHORT(0x0000),
            .dst_ep     = 1,
            .src_ep     = EP_LEVEL,
            .cluster_id = WELLD_ZB_SETTINGS_CLUSTER_ID,
            .manuf_code = EZB_ZCL_STD_MANUF_CODE,
            .fc = { .direction = 1 },
        },
    };
    for (int id = 0; id < WELLD_SETTING_COUNT; id++) {
        if (!setting_present(id)) continue;
        report.payload.attr_id = (uint16_t)id;
        ezb_zcl_report_attr_cmd_req(&report);
    }
}

static void zb_action_handler(ezb_zcl_core_action_callback_id_t callback_id, void *message)
{
    switch (callback_id) {
    case EZB_ZCL_CORE_SET_ATTR_VALUE_CB_ID: {
        ezb_zcl_set_attr_value_message_t *set = message;
        if (set->info.cluster_id == WELLD_ZB_SETTINGS_CLUSTER_ID) {
            const void *v = set->in.attribute.data.value;
            uint16_t   id = set->in.attribute.id;
            bool ok = v != NULL && setting_present(id) &&
                      welld_setting_valid(id, setting_decode(id, v));
            if (ok) settings_note_write(set->info.dst_ep, id, v);
            set->out.result = ok ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INVALID_VALUE;
        }
        break;
    }
    case EZB_ZCL_CORE_OTA_UPGRADE_CLIENT_PROGRESS_CB_ID:
        ota_progress(message);
        break;
    case EZB_ZCL_CORE_OTA_UPGRADE_QUERY_NEXT_IMAGE_RSP_CB_ID: {
        /* Accept whatever the server offers — the stack has already matched
           manufacturer code / image type and starts the download (PROGRESS_
           START) when the status is SUCCESS. */
        ezb_zcl_ota_upgrade_query_next_image_rsp_message_t *rsp = message;
        if (rsp->in.image.status == EZB_ZCL_OTA_UPGRADE_STATUS_CODE_SUCCESS) {
            ESP_LOGI(TAG, "OTA: server offers v0x%08lx (%lu bytes)",
                     (unsigned long)rsp->in.image.file_version,
                     (unsigned long)rsp->in.image.size);
        }
        rsp->out.result = EZB_ZCL_STATUS_SUCCESS;
        break;
    }
    default:
        break;
    }
}

/* Ask the OTA server (the coordinator, endpoint 1 on Zigbee2MQTT) for a newer
 * image. A sleepy device has to ask: an Image Notify from the server only
 * reaches it if it happens to poll its parent in the few seconds it is awake.
 * Zigbee2MQTT answers "no image" until an update is requested for the device,
 * then serves the file on the device's next query. */
static void send_ota_query(void)
{
    ezb_zcl_ota_upgrade_query_next_image_req_cmd_t query = {
        .cmd_ctrl = {
            .dst_addr        = EZB_ADDRESS_SHORT(0x0000),
            .dst_ep          = 1,
            .src_ep          = EP_LEVEL,
            .dis_default_rsp = true,
        },
        .payload = {
            .fc           = 0x01,   /* hardware version present */
            .manuf_code   = OTA_MANUFACTURER_CODE,
            .image_type   = OTA_IMAGE_TYPE,
            .file_version = OTA_FW_VERSION,
            .hw_version   = OTA_HW_VERSION,
        },
    };
    if (ezb_zcl_ota_upgrade_query_next_image_cmd_req(&query) != EZB_ERR_NONE) {
        ESP_LOGW(TAG, "OTA query not sent");
    }
}

/* Reports of this wakeup, in sending order: the store-and-forward backlog
 * (oldest first), then the current readings. Built once by build_reports(),
 * sent by send_next_reports() as the acknowledgements come in. */
typedef struct {
    uint8_t  ep;
    uint16_t cluster_id;
    uint16_t attr_id;
    union {
        float   f;
        int16_t temp;   /* 0.01 °C */
    } value;
} report_t;

/* Up to 4 per stored reading (level, level 2, battery, temperature) and 10
 * for the current one. */
#define MAX_REPORTS (ZIGBEE_MAX_BACKLOG * 4 + 10)
_Static_assert(MAX_REPORTS <= UINT8_MAX, "welld_delivery_t counts in uint8_t");

static report_t         s_reports[MAX_REPORTS];
static welld_delivery_t s_delivery;
static bool             s_window_elapsed;   /* see SEND_DELAY_MS */

static report_t *next_report(void)
{
    if (s_delivery.total >= MAX_REPORTS) {
        ESP_LOGE(TAG, "report list full — report dropped");
        return NULL;
    }
    return &s_reports[s_delivery.total++];
}

/* Present Value of the Analog Input cluster on an endpoint. */
static void add_report(uint8_t ep, float value)
{
    report_t *r = next_report();
    if (!r) return;
    r->ep         = ep;
    r->cluster_id = EZB_ZCL_CLUSTER_ID_ANALOG_INPUT;
    r->attr_id    = EZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID;
    r->value.f    = value;
}

/* Temperature Measurement cluster (0x0402), endpoint 3. Skipped when the
 * DS18B20 returned -127 (not found or out of range). */
static void add_temperature_report(float temp_c)
{
    if (temp_c <= -127.0f) return;
    report_t *r = next_report();
    if (!r) return;
    r->ep         = EP_TEMPERATURE;
    r->cluster_id = EZB_ZCL_CLUSTER_ID_TEMPERATURE_MEASUREMENT;
    r->attr_id    = EZB_ZCL_ATTR_TEMPERATURE_MEASUREMENT_MEASURED_VALUE_ID;
    r->value.temp = welld_zb_encode_temp(temp_c);
}

/* Device-side link quality: walk the stack's neighbor table and take the LQI
 * of the parent entry (an end device has exactly one parent; its link is the
 * one that matters). Runs in zb_task with the network up. 0 = no parent entry
 * found = "unknown" — the Z2M converter skips publishing 0, so a failed
 * lookup can never masquerade as a dead link. */
static float parent_lqi(void)
{
    ezb_nwk_info_iterator_t nbr_it = EZB_NWK_INFO_ITERATOR_INIT;
    ezb_nwk_neighbor_info_t nbr;
    while (ezb_nwk_get_next_neighbor(&nbr_it, &nbr) == EZB_ERR_NONE) {
        if (nbr.relationship == EZB_NWK_RELATIONSHIP_PARENT) {
            return (float)nbr.lqi;
        }
    }
    return 0.0f;
}

static void build_reports(void)
{
    memset(&s_delivery, 0, sizeof(s_delivery));

    /* Store-and-forward burst: re-send previously-failed readings FIRST,
       oldest to newest, then the current reading below. Zigbee2MQTT keeps the
       last-received value per attribute, so the current reading must be the
       final report on each endpoint — bursting after it would leave the
       coordinator showing the oldest backlog entry until the next wakeup. */
    for (uint8_t i = 0; i < s_store_count; i++) {
        if (s_store_level_m[i] >= 0.0f) add_report(EP_LEVEL, s_store_level_m[i]);
#if CONFIG_WELLD_LOOP2_ENABLED
        /* Same compile-time gate as the EP_LEVEL2 endpoint registration. */
        if (s_store_level2_m[i] >= 0.0f) add_report(EP_LEVEL2, s_store_level2_m[i]);
#endif
#if CONFIG_WELLD_BATT_REPORT_ENABLED
        /* Same compile-time gate as the EP_BATTERY endpoint registration:
           without it the burst would report on an unregistered endpoint. */
        add_report(EP_BATTERY, welld_zb_battery_present_value(s_store_battery_v[i]));
#endif
        add_temperature_report(s_store_temp_c[i]);
    }
    s_delivery.backlog = s_delivery.total;

    /* Water level — endpoint 1 */
    add_report(EP_LEVEL, s_level_m);

#if CONFIG_WELLD_LOOP2_ENABLED
    /* Water level of loop 2 (J5) — endpoint 9. Always reported when
       registered, like EP1: a negative value (open loop, short, failed read)
       is published by the converter as null. */
    add_report(EP_LEVEL2, s_level2_m);
#endif

#if CONFIG_WELLD_BATT_REPORT_ENABLED
    /* Battery state of charge — endpoint 8, from the MAX17048 fuel gauge.
       Always reported, and sent BEFORE the EP2 voltage: the converter
       publishes a valid value as `battery` and then keeps the EP2 report that
       follows from overwriting it with its voltage-derived percentage; -1 (no
       gauge, or no valid gauge reading this wakeup) lets EP2's
       voltage-derived percentage stand. */
    add_report(EP_BATTERY_SOC, welld_zb_soc_present_value(s_battery_soc_pct));

    /* Battery voltage — endpoint 2. Always reported: an unknown battery (read
       failed or implausible) goes out as -1, which the converter publishes as
       null, so the last good voltage does not stay on show while the
       low-battery guard is blind. */
    add_report(EP_BATTERY, welld_zb_battery_present_value(s_battery_v));
#endif

    add_temperature_report(s_temperature_c);

    /* Level rate of change — endpoint 4. Skipped when NaN (no previous
       reading to compare against). */
    if (!isnan(s_rate_cm_per_hour)) add_report(EP_RATE, s_rate_cm_per_hour);

    /* Zigbee failure counter — endpoint 5. Reported as a float so the Z2M
       converter can treat it uniformly. */
    add_report(EP_FAILS, (float)s_zb_fails);

    /* Link quality (LQI) — endpoint 6 */
    add_report(EP_LQI, parent_lqi());

    /* Solar charging state — endpoint 7. 1.0 = charging, 0.0 = not charging. */
    add_report(EP_SOLAR, s_solar_charging ? 1.0f : 0.0f);

#if CONFIG_WELLD_SPARE_INPUT_ENABLED
    /* Spare input J7 — endpoint 10. 1.0 = active. */
    if (s_spare_input >= 0) add_report(EP_SPARE, s_spare_input ? 1.0f : 0.0f);
#endif
}

/* End the cycle once its outcome is settled (runs in zb_task). */
static void check_cycle(void)
{
    switch (welld_cycle_next(welld_delivery_state(&s_delivery), s_window_elapsed,
                             s_ota_in_progress, s_just_joined)) {
    case WELLD_CYCLE_SENT:
        xEventGroupSetBits(s_events, SENT_BIT);
        break;
    case WELLD_CYCLE_FAILED:
        ESP_LOGW(TAG, "%u of %u reports acknowledged by the coordinator",
                 (unsigned)s_delivery.confirmed, (unsigned)s_delivery.total);
        xEventGroupSetBits(s_events, FAIL_BIT);
        break;
    case WELLD_CYCLE_WAIT:
        break;
    }
}

/* The finish window is over (posted to zb_task by finish_timer_cb). */
static void do_finish_window(void *ctx)
{
    (void)ctx;
    if (s_ota_begin_failed) {
        ESP_LOGW(TAG, "OTA begin failed; the readings are not affected");
    }
    s_window_elapsed = true;
    check_cycle();
}

/* The SDK's callback type takes a non-const pointer. */
// cppcheck-suppress constParameterCallback
static void report_confirmed(ezb_zcl_cmd_cnf_t *cnf, void *user_ctx);

/* Send reports until the stack has enough of them in flight (see
 * welld_delivery_can_send). The attribute is set first because the stack
 * reads its value when it builds the report frame. After the last report come
 * the settings and the update query, then the finish window starts. */
static void send_next_reports(void)
{
    if (s_delivery.requested >= s_delivery.total) return;

    while (welld_delivery_can_send(&s_delivery)) {
        report_t *r = &s_reports[s_delivery.requested++];
        ezb_zcl_set_attr_value(r->ep, r->cluster_id, EZB_ZCL_CLUSTER_SERVER, r->attr_id,
                               EZB_ZCL_STD_MANUF_CODE, &r->value, false);
        ezb_zcl_report_attr_cmd_t cmd = {
            .cmd_ctrl = {
                .dst_addr   = EZB_ADDRESS_SHORT(0x0000),
                .dst_ep     = 1,
                .src_ep     = r->ep,
                .cluster_id = r->cluster_id,
                .manuf_code = EZB_ZCL_STD_MANUF_CODE,
                .fc         = { .direction = 1 },  /* to client */
                .cnf_ctx    = { .cb = report_confirmed },
            },
            .payload = { .attr_id = r->attr_id },
        };
        if (ezb_zcl_report_attr_cmd_req(&cmd) != EZB_ERR_NONE) {
            ESP_LOGW(TAG, "report on endpoint %u not accepted by the stack", (unsigned)r->ep);
            s_delivery.failed++;
        }
    }

    if (s_delivery.requested >= s_delivery.total) {
        /* The settings in effect (settings over Zigbee). Zigbee2MQTT sends
           any setting waiting for this device as soon as the first report
           arrives; the write reaches the device during its finish window. */
        report_settings();

        /* Ask the coordinator for a newer firmware image (see send_ota_query). */
        send_ota_query();

        /* After a join the longer window is already running (start_join_window). */
        if (!s_just_joined) xTimerStart(s_finish_timer, 0);
    }
}

/* Called by the stack once per report: status 0 when the coordinator's
 * acknowledgement arrived, otherwise after the last repeat went unanswered. */
// cppcheck-suppress constParameterCallback
static void report_confirmed(ezb_zcl_cmd_cnf_t *cnf, void *user_ctx)
{
    (void)user_ctx;
    if (cnf->status == EZB_ZCL_STATUS_SUCCESS) {
        s_delivery.confirmed++;
        send_next_reports();
    } else {
        ESP_LOGW(TAG, "report on endpoint %u not acknowledged (status 0x%02x)",
                 (unsigned)cnf->src_ep, (unsigned)cnf->status);
        s_delivery.failed++;
    }
    check_cycle();
}

/* Report this wakeup's readings to the coordinator (short address 0x0000). */
static void send_reports(void)
{
    build_reports();
    send_next_reports();
    check_cycle();
}

/* Keep the device awake for a while after joining. Zigbee2MQTT now interviews
 * it: about 19 requests, one after the other, for the endpoints and the
 * device's name. It starts an interview only when a device joins, so one cut
 * off by deep sleep leaves the device paired but unknown. */
static void start_join_window(void)
{
    if (JOIN_AWAKE_MS <= SEND_DELAY_MS) return;
    s_joined_us   = esp_timer_get_time();
    s_just_joined = true;
    /* Both calls (re)start their timer. */
    xTimerChangePeriod(s_finish_timer, pdMS_TO_TICKS(JOIN_AWAKE_MS), 0);
    xTimerChangePeriod(s_timeout_timer, pdMS_TO_TICKS(JOIN_AWAKE_MS + TOTAL_TIMEOUT_MS), 0);
    ESP_LOGI(TAG, "joined a network — staying awake %d s for the coordinator's questions",
             JOIN_AWAKE_MS / 1000);
}

static void log_and_send_reports(const char *how)
{
    if (isnan(s_rate_cm_per_hour)) {
        ESP_LOGI(TAG, "%s; reporting level=%.3f m temp=%.1f C batt=%.2f V soc=%.1f %% rate=n/a",
                 how, s_level_m, s_temperature_c, s_battery_v, s_battery_soc_pct);
    } else {
        ESP_LOGI(TAG, "%s; reporting level=%.3f m temp=%.1f C batt=%.2f V soc=%.1f %% rate=%.1f cm/h",
                 how, s_level_m, s_temperature_c, s_battery_v, s_battery_soc_pct,
                 s_rate_cm_per_hour);
    }
    send_reports();
}

/* Application signal handler — called by the Zigbee stack from within the
 * mainloop task context. Drives the BDB commissioning state machine:
 *   SKIP_STARTUP → INITIALIZATION → (already on a network) send reports
 *                                 → (factory-new) NETWORK_STEERING → send reports
 * Every deep-sleep wakeup is a "reboot" for the stack: with network state in
 * zb_storage, BDB initialisation resumes the existing membership (rejoining
 * the parent if needed) and DEVICE_REBOOT reports success — no steering. Only
 * a factory-new device (first boot, or after the GPIO factory reset) steers,
 * which needs permit-join open on the coordinator. This mirrors the SDK's
 * deep_sleep_end_device example; steering a node that is already on a
 * network is the BDB "open the network" procedure, not a join.
 * Returns true when the signal is handled (prevents further propagation). */
static bool zb_signal_handler(const ezb_app_signal_t *signal)
{
    ezb_app_signal_type_t sig_type = ezb_app_signal_get_type(signal);

    switch (sig_type) {
    case EZB_ZDO_SIGNAL_SKIP_STARTUP:
        if (CONFIG_WELLD_ZIGBEE_BACKOFF_MAX_MS > 0) {
            uint32_t backoff_ms = esp_random() % CONFIG_WELLD_ZIGBEE_BACKOFF_MAX_MS;
            if (backoff_ms > 0) {
                vTaskDelay(pdMS_TO_TICKS(backoff_ms));
                ESP_LOGI(TAG, "Zigbee steering backoff %lu ms", (unsigned long)backoff_ms);
            }
        }
        ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_INITIALIZATION);
        return true;

    case EZB_BDB_SIGNAL_DEVICE_FIRST_START:
    case EZB_BDB_SIGNAL_DEVICE_REBOOT: {
        const ezb_bdb_signal_simple_params_t *params = ezb_app_signal_get_params(signal);
        s_not_joined = ezb_bdb_is_factory_new();
        if (params->status != EZB_BDB_STATUS_SUCCESS) {
            ESP_LOGE(TAG, "init/rejoin failed (status=%d)", params->status);
            xEventGroupSetBits(s_events, FAIL_BIT);
        } else if (s_not_joined) {
            /* No stored network: scan + join (needs permit-join). */
            ESP_LOGI(TAG, "factory-new — starting network steering");
            ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_NETWORK_STEERING);
        } else {
            log_and_send_reports("rejoined");
        }
        return true;
    }

    case EZB_BDB_SIGNAL_STEERING: {
        const ezb_bdb_signal_simple_params_t *params = ezb_app_signal_get_params(signal);
        if (params->status == EZB_BDB_STATUS_SUCCESS) {
            s_not_joined = false;
            start_join_window();
            log_and_send_reports("joined");
        } else {
            ESP_LOGE(TAG, "steering failed (status=%d)", params->status);
            xEventGroupSetBits(s_events, FAIL_BIT);
        }
        return true;
    }

    default:
        return false;
    }
}

/* Create an Analog Input cluster initialised to initial_value.
 * Used for both the water level and battery voltage endpoints. */
static ezb_zcl_cluster_desc_t make_ai_cluster(float initial_value)
{
    ezb_zcl_analog_input_cluster_server_config_t cfg = {
        .out_of_service = 0,
        .present_value  = initial_value,
        .status_flags   = 0,
    };
    return ezb_zcl_analog_input_create_cluster_desc(&cfg, EZB_ZCL_CLUSTER_SERVER);
}

/* FreeRTOS task that owns the Zigbee radio for one wakeup cycle:
 *   1. Init the stack as an End Device
 *   2. Register clusters and endpoints
 *   3. Run esp_zigbee_launch_mainloop() — it does not return in normal
 *      operation; zigbee_send() parks it under the stack lock once the cycle
 *      is resolved and the caller deep-sleeps (see SENT_BIT/FAIL_BIT). */
static void zb_task(void *pvParameters)
{
    /* Combined init: platform config + device config in one call */
    esp_zigbee_config_t zb_cfg = {
        .device_config = {
            .device_type         = EZB_NWK_DEVICE_TYPE_END_DEVICE,
            .install_code_policy = false,
            .zed_config = {
                /* ed_timeout: how long the coordinator keeps this device in its child
                   table between polls — 256 min >> sleep interval, so the parent
                   never ages us out between wakeups. */
                .ed_timeout = EZB_NWK_ED_TIMEOUT_256MIN,
                /* keep_alive: poll interval in ms while awake. 1 s, so a setting
                   that Zigbee2MQTT writes in reply to the first report (held by
                   the parent until the device polls) is collected well inside
                   the finish window. */
                .keep_alive = 1000,
            },
        },
        .platform_config = {
            /* NVS partition for the stack's network datasets (keys, PAN,
               parent, frame counters) — must exist in partitions.csv and be
               initialised by app_main before this task runs: the platform
               layer abort()s if it cannot open it. */
            .storage_partition_name = WELLD_ZB_STORAGE_PARTITION,
            .radio_config = { .radio_mode = ESP_ZIGBEE_RADIO_MODE_NATIVE },
        },
    };
    ESP_ERROR_CHECK(esp_zigbee_init(&zb_cfg));

    /* Register OTA and ZCL action callback before starting the stack */
    ezb_zcl_core_action_handler_register(zb_action_handler);
    /* Register app signal handler */
    ezb_app_signal_add_handler(zb_signal_handler);

    /* Build ZCL sw_build_id string from the app version baked in at compile time.
     * ZCL Basic cluster SW Build ID max is 16 chars; buffer is sized accordingly.
     * esp_app_desc_t.version is 32 bytes — longer strings are truncated to 16. */
    _Static_assert(sizeof(s_sw_build_id) >= 17,
                   "s_sw_build_id must hold ZCL length byte + 16 chars");
    {
        const char *ver = esp_app_get_description()->version;
        size_t vlen = strlen(ver);
        size_t packed = welld_pack_zcl_string(s_sw_build_id, sizeof(s_sw_build_id), ver);
        if (packed < vlen + 1)
            ESP_LOGW(TAG, "sw_build_id truncated: '%s' → %u chars", ver,
                     (unsigned)(packed - 1));
    }

    /* Basic cluster — device identity visible in Zigbee2MQTT and HA */
    ezb_zcl_basic_cluster_server_config_t basic_cfg = {
        .zcl_version  = EZB_ZCL_BASIC_ZCL_VERSION_DEFAULT_VALUE,
        .power_source = 0x03,  /* battery */
    };
    ezb_zcl_cluster_desc_t basic_desc = ezb_zcl_basic_create_cluster_desc(&basic_cfg,
                                                                           EZB_ZCL_CLUSTER_SERVER);
    ezb_zcl_basic_cluster_desc_add_attr(basic_desc,
        EZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, s_manufacturer);
    ezb_zcl_basic_cluster_desc_add_attr(basic_desc,
        EZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID,  s_model);
    ezb_zcl_basic_cluster_desc_add_attr(basic_desc,
        EZB_ZCL_ATTR_BASIC_SW_BUILD_ID_ID,       s_sw_build_id);

    /* Build the device descriptor and add all endpoints to it */
    ezb_af_device_desc_t dev_desc = ezb_af_create_device_desc();

    ezb_af_ep_config_t ep_cfg = {
        .app_profile_id     = EZB_AF_HA_PROFILE_ID,
        .app_device_id      = EZB_ZHA_SIMPLE_SENSOR_DEVICE_ID,
        .app_device_version = 0,
    };

    /* Endpoint 1 — water level (Analog Input).
     * Also hosts the Basic cluster (required on EP1) and the OTA client. */
    ep_cfg.ep_id = EP_LEVEL;
    ezb_af_ep_desc_t level_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(level_ep, basic_desc);
    ezb_af_endpoint_add_cluster_desc(level_ep, make_ai_cluster(s_level_m));

    /* OTA upgrade client on endpoint 1.
     * upgrade_server_id = 0xFFFFFFFFFFFFFFFF: discover the OTA server by broadcast
     *   rather than hardcoding a coordinator address.
     * manufacturer_id / image_type_id: must match every .zigbee file built for
     *   this device — see comment on OTA_MANUFACTURER_CODE above. */
    ezb_zcl_ota_upgrade_cluster_client_config_t ota_cfg = {
        .upgrade_server_id    = 0xFFFFFFFFFFFFFFFFULL,
        .file_offset          = EZB_ZCL_OTA_UPGRADE_FILE_OFFSET_DEFAULT_VALUE,
        .image_upgrade_status = EZB_ZCL_OTA_UPGRADE_IMAGE_UPGRADE_STATUS_DEFAULT_VALUE,
        .manufacturer_id      = OTA_MANUFACTURER_CODE,
        .image_type_id        = OTA_IMAGE_TYPE,
    };
    ezb_zcl_cluster_desc_t ota_desc = ezb_zcl_ota_upgrade_create_cluster_desc(&ota_cfg,
                                                                               EZB_ZCL_CLUSTER_CLIENT);
    /* Advertise the running firmware version so the coordinator can gate upgrades.
     * Without this the attribute defaults to 0xFFFFFFFF (unknown), defeating
     * downgrade protection and causing spurious re-upgrade offers. */
    static const uint32_t s_ota_current_ver   = OTA_FW_VERSION;
    static const uint32_t s_ota_downloaded_ver = EZB_ZCL_OTA_UPGRADE_DOWNLOADED_FILE_VERSION_DEFAULT_VALUE;
    ezb_zcl_ota_upgrade_cluster_desc_add_attr(ota_desc,
        EZB_ZCL_ATTR_OTA_UPGRADE_CURRENT_FILE_VERSION_ID, &s_ota_current_ver);
    ezb_zcl_ota_upgrade_cluster_desc_add_attr(ota_desc,
        EZB_ZCL_ATTR_OTA_UPGRADE_DOWNLOADED_FILE_VERSION_ID, &s_ota_downloaded_ver);
    ezb_zcl_ota_upgrade_set_download_block_size(EP_LEVEL, 128);
    ezb_zcl_ota_upgrade_set_hw_version(EP_LEVEL, OTA_HW_VERSION);
    ezb_af_endpoint_add_cluster_desc(level_ep, ota_desc);
    /* Settings over Zigbee — writable from the coordinator (see welld_core.h). */
    ezb_af_endpoint_add_cluster_desc(level_ep, make_settings_cluster());
    ezb_af_device_add_endpoint_desc(dev_desc, level_ep);

#if CONFIG_WELLD_BATT_REPORT_ENABLED
    /* Endpoint 2 — battery voltage (Analog Input).
     * The Z2M converter converts this to a percentage using configurable
     * full/empty voltage thresholds, avoiding hard-coding chemistry in fw. */
    ep_cfg.ep_id = EP_BATTERY;
    ezb_af_ep_desc_t batt_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(batt_ep, make_ai_cluster(s_battery_v));
    ezb_af_device_add_endpoint_desc(dev_desc, batt_ep);
#endif

    /* Endpoint 3 — water temperature (Temperature Measurement, cluster 0x0402).
     * welld_zb_encode_temp returns 0x8000 (ZCL invalid) when no sensor present. */
    int16_t temp_zb = welld_zb_encode_temp(s_temperature_c);
    ezb_zcl_temperature_measurement_cluster_server_config_t temp_cfg = {
        .measured_value = temp_zb,
        .min_measured_value = -4000,   /* -40.00 °C */
        .max_measured_value =  12500,  /* 125.00 °C */
    };
    ep_cfg.ep_id = EP_TEMPERATURE;
    ezb_af_ep_desc_t temp_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(temp_ep,
        ezb_zcl_temperature_measurement_create_cluster_desc(&temp_cfg, EZB_ZCL_CLUSTER_SERVER));
    ezb_af_device_add_endpoint_desc(dev_desc, temp_ep);

    /* Endpoint 4 — level rate of change in cm/h (Analog Input).
     * Always registered so the device descriptor is stable across wakeups;
     * reports are conditionally suppressed in send_reports() when there is
     * no previous reading to compare against (first valid wakeup). */
    float initial_rate = isnan(s_rate_cm_per_hour) ? 0.0f : s_rate_cm_per_hour;
    ep_cfg.ep_id = EP_RATE;
    ezb_af_ep_desc_t rate_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(rate_ep, make_ai_cluster(initial_rate));
    ezb_af_device_add_endpoint_desc(dev_desc, rate_ep);

    /* Endpoint 5 — Zigbee failure counter (Analog Input).
       Always registered so the descriptor is stable across wakeups. */
    float initial_fails = (float)s_zb_fails;
    ep_cfg.ep_id = EP_FAILS;
    ezb_af_ep_desc_t fails_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(fails_ep, make_ai_cluster(initial_fails));
    ezb_af_device_add_endpoint_desc(dev_desc, fails_ep);

    /* Endpoint 6 — Link Quality (LQI) (Analog Input). */
    ep_cfg.ep_id = EP_LQI;
    ezb_af_ep_desc_t lqi_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(lqi_ep, make_ai_cluster(0.0f));
    ezb_af_device_add_endpoint_desc(dev_desc, lqi_ep);

    /* Endpoint 7 — Solar charging state (Analog Input). */
    float initial_solar = s_solar_charging ? 1.0f : 0.0f;
    ep_cfg.ep_id = EP_SOLAR;
    ezb_af_ep_desc_t solar_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(solar_ep, make_ai_cluster(initial_solar));
    ezb_af_device_add_endpoint_desc(dev_desc, solar_ep);

#if CONFIG_WELLD_BATT_REPORT_ENABLED
    /* Endpoint 8 — battery state of charge from the MAX17048 fuel gauge
     * (Analog Input, %; -1 = unknown). Same compile-time gate as EP2. */
    ep_cfg.ep_id = EP_BATTERY_SOC;
    ezb_af_ep_desc_t soc_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(soc_ep,
        make_ai_cluster(welld_zb_soc_present_value(s_battery_soc_pct)));
    ezb_af_device_add_endpoint_desc(dev_desc, soc_ep);
#endif

#if CONFIG_WELLD_LOOP2_ENABLED
    /* Endpoint 9 — water level of loop 2 (J5), Analog Input, metres. */
    ep_cfg.ep_id = EP_LEVEL2;
    ezb_af_ep_desc_t level2_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(level2_ep, make_ai_cluster(s_level2_m));
    ezb_af_device_add_endpoint_desc(dev_desc, level2_ep);
#endif

#if CONFIG_WELLD_SPARE_INPUT_ENABLED
    /* Endpoint 10 — spare input J7 (Analog Input, 0/1). */
    ep_cfg.ep_id = EP_SPARE;
    ezb_af_ep_desc_t spare_ep = ezb_af_create_endpoint_desc(&ep_cfg);
    ezb_af_endpoint_add_cluster_desc(spare_ep, make_ai_cluster(s_spare_input > 0 ? 1.0f : 0.0f));
    ezb_af_device_add_endpoint_desc(dev_desc, spare_ep);
#endif

    ESP_ERROR_CHECK(ezb_af_device_desc_register(dev_desc));

    ezb_bdb_set_primary_channel_set(CONFIG_WELLD_ZIGBEE_CHANNEL_MASK);
    ESP_ERROR_CHECK(esp_zigbee_start(false));

    /* Arm the watchdog timer before entering the blocking mainloop */
    xTimerStart(s_timeout_timer, 0);

    /* Does not return in normal operation (only on an internal select()
       failure) — zigbee_send() parks the loop under the stack lock. */
    esp_zigbee_launch_mainloop();

    ESP_LOGE(TAG, "Zigbee mainloop exited unexpectedly");
    xEventGroupSetBits(s_events, FAIL_BIT);
    vTaskDelete(NULL);
}

/* Send sensor readings over Zigbee and block until the outcome is known.
 *
 * Lifecycle:
 *   1. Store readings in module-level globals (read by zb_task/send_reports)
 *   2. Spawn zb_task which initialises the stack and rejoins (or, when
 *      factory-new, steers onto) the network
 *   3. Wait for SENT_BIT (success) or FAIL_BIT (timeout / error) — kept
 *      waiting while an OTA download runs
 *   4. Park the stack: stop the timers and take the Zigbee lock, which the
 *      mainloop releases around each select(), so zb_task freezes outside
 *      any stack processing — no frame, dataset (NVS) write or flash
 *      operation in flight. The caller deep-sleeps next, which powers the
 *      radio down. Nothing is freed: the event group, timers and task live
 *      until deep sleep resets the chip (zigbee_send() runs once per boot).
 *
 * Returns true when the coordinator acknowledged every report. */
bool zigbee_send(float level_m,
                 float level2_m,
                 float battery_v,
                 float battery_soc_pct,
                 float temperature_c,
                 float rate_cm_per_hour,
                 uint32_t zb_fails,
                 bool solar_charging,
                 int spare_input,
                 uint8_t store_count,
                 const float *store_level_m,
                 const float *store_level2_m,
                 const float *store_battery_v,
                 const float *store_temp_c)
{
    s_ota_begin_failed  = false;
    s_window_elapsed    = false;
    s_just_joined       = false;
    memset(&s_delivery, 0, sizeof(s_delivery));
    s_ota_aborted       = false;
    s_level_m           = level_m;
    s_level2_m          = level2_m;
    s_battery_v         = battery_v;
    s_battery_soc_pct   = battery_soc_pct;
    s_temperature_c     = temperature_c;
    s_rate_cm_per_hour  = rate_cm_per_hour;
    s_zb_fails          = zb_fails;
    s_solar_charging    = solar_charging;
    s_spare_input       = spare_input;
    s_store_count       = store_count < ZIGBEE_MAX_BACKLOG ? store_count : ZIGBEE_MAX_BACKLOG;
    s_store_level_m     = store_level_m;
    s_store_level2_m    = store_level2_m;
    s_store_battery_v   = store_battery_v;
    s_store_temp_c      = store_temp_c;
    portMEMORY_BARRIER();  /* prevent compiler from moving writes past xTaskCreate */
    s_events            = xEventGroupCreate();

    /* Create the one-shot timers. pdFALSE = one-shot (auto-reload off). */
    s_timeout_timer = xTimerCreate("zb_timeout", pdMS_TO_TICKS(TOTAL_TIMEOUT_MS),
                                   pdFALSE, NULL, timeout_timer_cb);
    s_finish_timer  = xTimerCreate("zb_finish",  pdMS_TO_TICKS(SEND_DELAY_MS),
                                   pdFALSE, NULL, finish_timer_cb);

    if (!s_timeout_timer || !s_finish_timer) {
        ESP_LOGE(TAG, "failed to create Zigbee timers");
        if (s_timeout_timer) xTimerDelete(s_timeout_timer, 0);
        if (s_finish_timer)  xTimerDelete(s_finish_timer, 0);
        vEventGroupDelete(s_events);
        return false;
    }

    if (xTaskCreate(zb_task, "zb_task", 10240, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "failed to create Zigbee task");
        xTimerDelete(s_timeout_timer, 0);
        xTimerDelete(s_finish_timer, 0);
        vEventGroupDelete(s_events);
        return false;
    }

    /* Wait for SENT/FAIL. After a join that takes JOIN_AWAKE_MS longer, which
     * the timers in zb_task end. During an OTA download neither bit is set for
     * potentially many minutes (welld_cycle_next() waits while
     * s_ota_in_progress), so keep re-waiting while OTA is running instead of
     * falling through on timeout and deep-sleeping mid-transfer. The wait is
     * still bounded — the stall watchdog in do_timeout_check aborts an OTA
     * that receives no block for CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC, and a
     * successful OTA ends in esp_restart(). That check runs in zb_task, so if
     * zb_task itself hangs, give up here one minute later: the update starts
     * over at a later wakeup. */
    EventBits_t bits;
    bool ota_running;
    bool joining;
    do {
        bits = xEventGroupWaitBits(s_events, SENT_BIT | FAIL_BIT,
                                   pdFALSE, pdFALSE,
                                   pdMS_TO_TICKS(TOTAL_TIMEOUT_MS + 5000));
        ota_running = s_ota_in_progress;
        if (ota_running && (bits & (SENT_BIT | FAIL_BIT)) == 0 &&
            esp_timer_get_time() - s_ota_last_block_us >
                (CONFIG_WELLD_OTA_STALL_TIMEOUT_SEC + 60) * 1000000LL) {
            ESP_LOGE(TAG, "OTA stalled and the Zigbee task does not respond — giving up");
            s_ota_aborted = true;
            ota_running   = false;
        }
        joining = s_just_joined &&
                  esp_timer_get_time() - s_joined_us < (JOIN_AWAKE_MS + TOTAL_TIMEOUT_MS) * 1000LL;
    } while ((bits & (SENT_BIT | FAIL_BIT)) == 0 && (ota_running || joining));

    /* Park the stack (step 4 above). */
    xTimerStop(s_timeout_timer, 0);
    xTimerStop(s_finish_timer, 0);
    if (!esp_zigbee_lock_acquire(pdMS_TO_TICKS(2000))) {
        ESP_LOGW(TAG, "Zigbee lock not acquired — sleeping with the stack running");
    }

    /* Whatever ended the wait — the finish window, a failed update or the
       timeout — the readings were sent if the coordinator acknowledged all. */
    return welld_delivery_state(&s_delivery) == WELLD_DELIVERY_DONE;
}

bool zigbee_backlog_delivered(void)
{
    return welld_delivery_backlog_done(&s_delivery);
}

bool zigbee_ota_aborted(void)
{
    return s_ota_aborted;
}

bool zigbee_not_joined(void)
{
    return s_not_joined;
}

void zigbee_set_settings(const welld_settings_t *current)
{
    s_settings              = *current;
    s_settings_written_mask = 0;
}

uint32_t zigbee_settings_written(welld_settings_t *out)
{
    uint32_t mask = s_settings_written_mask;
    portMEMORY_BARRIER();
    for (int id = 0; id < WELLD_SETTING_COUNT; id++) {
        if (mask & (1UL << id)) out->value[id] = s_settings_written.value[id];
    }
    return mask;
}
