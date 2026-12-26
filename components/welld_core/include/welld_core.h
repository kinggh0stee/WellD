#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Pure helpers extracted from main/sensor/zigbee for unit testing.
 * No ESP-IDF or hardware dependencies — safe to call from a host harness. */

/* ── State kept in RTC memory across a crash ──────────────────────────────
 *
 * RTC_DATA_ATTR variables survive deep sleep only: on every other reset the
 * bootloader loads them again from the image. State that must survive a crash
 * is RTC_NOINIT_ATTR instead, which nothing initialises — after a power-on it
 * holds random bits, and a brownout can corrupt part of it. Such a struct
 * starts with this header, and is used only when welld_rtc_valid() accepts it.
 * Zero the whole struct before its first welld_rtc_seal() (the checksum
 * includes padding) and seal it again after every change. */
typedef struct {
    uint32_t magic;   /* layout version — bump it when the struct changes */
    uint32_t crc;     /* CRC-32 of everything after this header */
} welld_rtc_header_t;

void welld_rtc_seal(welld_rtc_header_t *hdr, uint32_t magic, size_t struct_size);
bool welld_rtc_valid(const welld_rtc_header_t *hdr, uint32_t magic, size_t struct_size);

/* OTA rollback decision, once per boot. *count is the number of consecutive
 * boots of image *image_id without a successful send; both are updated here.
 * A different running_id means that another image was running before: its
 * count says nothing about this one, so it starts again. A proven image (one
 * that has sent successfully) is pinned to 0. Returns true when this boot is
 * the limit-th in a row, i.e. the image should be rolled back. */
bool welld_boot_attempt(uint32_t *image_id, uint8_t *count, uint32_t running_id,
                        bool proven, uint8_t limit);

typedef enum {
    WELLD_FAIL_NONE,        /* sent ok, counter already 0 — no NVS write needed */
    WELLD_FAIL_RESET,       /* sent ok, counter was nonzero — clear it */
    WELLD_FAIL_INCREMENT,   /* send failed — bump counter */
} welld_fail_action_t;

/* Decide what to write to NVS for the failure counter after a Zigbee send.
 * effective_count is the consecutive-failure count loaded from NVS at boot. */
welld_fail_action_t welld_post_send_action(uint32_t effective_count, bool sent);

/* Sleep duration for the next cycle once this wakeup's send outcome is known.
 * consecutive_fails counts failures INCLUDING this wakeup (0 after a
 * successful send). From `threshold` failures on, the sleep is stretched to
 * `backoff_sec` so a coordinator outage does not cost a full radio-on search
 * every normal interval; an already-longer normal_sec is never shortened.
 * threshold == 0 disables the backoff. */
uint32_t welld_fail_backoff_sleep_sec(uint32_t consecutive_fails,
                                      uint32_t threshold,
                                      uint32_t normal_sec,
                                      uint32_t backoff_sec);

/* ── Delivery of one wakeup's reports ─────────────────────────────────────
 *
 * Every report asks the coordinator for an acknowledgement (APS ACK). The
 * Zigbee stack repeats a report 3 times at 1.6 s intervals and then tells us
 * whether the acknowledgement came. A wakeup counts as sent only when every
 * report was acknowledged.
 *
 * Reports are sent in order: the stored readings (`backlog` of them) first,
 * then this wakeup's. At most WELLD_DELIVERY_MAX_IN_FLIGHT wait for their
 * acknowledgement at a time — with a full backlog there are over 30, and each
 * takes up to 2 of the stack's 64 message buffers. This wakeup's reports
 * start only when the whole backlog is acknowledged, so a repeated old report
 * can't arrive after a new one. */
#define WELLD_DELIVERY_MAX_IN_FLIGHT  16

typedef struct {
    uint8_t total;       /* reports to send this wakeup, backlog included */
    uint8_t backlog;     /* the first `backlog` of them are stored readings */
    uint8_t requested;   /* handed to the stack so far */
    uint8_t confirmed;   /* acknowledged by the coordinator */
    uint8_t failed;      /* refused by the stack or never acknowledged */
} welld_delivery_t;

typedef enum {
    WELLD_DELIVERY_PENDING,
    WELLD_DELIVERY_DONE,     /* every report was acknowledged */
    WELLD_DELIVERY_FAILED,   /* at least one was not */
} welld_delivery_state_t;

/* True when the next report (number d->requested) may be sent now. */
bool welld_delivery_can_send(const welld_delivery_t *d);

welld_delivery_state_t welld_delivery_state(const welld_delivery_t *d);

/* True when there was a backlog and all of it was acknowledged — also when
 * this wakeup's own reports failed afterwards. */
bool welld_delivery_backlog_done(const welld_delivery_t *d);

/* What zigbee_send() should do now:
 *   window_elapsed — the minimum awake time after the last report is over
 *                    (the coordinator may write settings in it)
 *   ota_running    — an update is downloading; the cycle ends with it
 *   just_joined    — the device joined the network in this wakeup. The window
 *                    is then longer, and it is kept even when a report fails:
 *                    the coordinator is still asking what this device is */
typedef enum {
    WELLD_CYCLE_WAIT,
    WELLD_CYCLE_SENT,
    WELLD_CYCLE_FAILED,
} welld_cycle_t;

welld_cycle_t welld_cycle_next(welld_delivery_state_t delivery, bool window_elapsed,
                               bool ota_running, bool just_joined);

/* A battery reading below this cannot come from a running device: the DW01A
 * isolates the cell at 2.4 V and the LDO-fed rail browns the ESP32-C6 out
 * well above that. Anything lower means the measurement path failed (divider
 * not fitted on a dev board, Q5/R7 open, AIN2 floating near 0 V; a fuel
 * gauge that has not converted yet reads 0 V). */
#define WELLD_BATT_PLAUSIBLE_MIN_MV 2000U

/* ...nor can one above this percentage of the full-charge voltage: with R8
 * open, AIN2 is pulled up to the ADS1115 input clamp and a 1S pack reads
 * ~7 V. */
#define WELLD_BATT_PLAUSIBLE_MAX_PCT_OF_FULL 125U

typedef enum {
    WELLD_BATT_INVALID,  /* read failed (-1), NaN or implausible: report the
                          * battery as unknown and skip the low-battery guard */
    WELLD_BATT_LOW,      /* at/below the empty threshold: skip the send */
    WELLD_BATT_OK,
} welld_batt_state_t;

/* Classify a battery reading in volts against the empty and full-charge
 * thresholds (mV). Without the plausibility window a missing divider reads a
 * few mV of noise — "critically low" — and the device would never report
 * again, while an open R8 would read ~7 V and disable the guard silently.
 * full_mv == 0 disables the upper bound. */
welld_batt_state_t welld_battery_state(float battery_v, uint32_t empty_mv,
                                       uint32_t full_mv);

/* True when a MAX17048 fuel-gauge reading can stand in for the battery
 * divider: welld_battery_state() accepts the cell voltage as plausible (not
 * WELLD_BATT_INVALID) and the state of charge lies within 0–100 %. A gauge
 * that has not finished its first conversion after power-on reads 0 V and
 * fails here, as does a failed read (-1 in both). */
bool welld_gauge_reading_valid(float vcell_v, float soc_pct, uint32_t empty_mv,
                               uint32_t full_mv);

/* Encode a temperature in °C as ZCL Temperature Measurement value (int16,
 * units of 0.01 °C). Returns 0x8000 — the ZCL "invalid" sentinel — when the
 * input is the sensor's -127 not-found marker. */
int16_t welld_zb_encode_temp(float temp_c);

/* EP2 present value for a battery reading: the reading itself when it is a
 * finite, non-negative voltage, otherwise -1.0 — the "battery unknown"
 * sentinel (read failed or implausible). It is always reported, so the Z2M
 * converter can publish battery_voltage / battery as null instead of leaving
 * the last good value on show while the low-battery guard is blind. */
float welld_zb_battery_present_value(float battery_v);

/* EP8 present value for the fuel-gauge state of charge: the value itself
 * when it is within 0–100 %, otherwise -1.0 — "unknown" (no gauge, or no
 * valid gauge reading this wakeup), on which the Z2M converter derives the
 * battery percentage from the EP2 voltage instead. */
float welld_zb_soc_present_value(float soc_pct);

/* Pack a C string into a ZCL character string (1-byte length prefix, no
 * null terminator) into out[0..out_size-1]. Truncates src to fit out_size-1
 * bytes of payload. Returns the number of bytes written (1 + payload len),
 * or 0 if out_size < 1. */
size_t welld_pack_zcl_string(char *out, size_t out_size, const char *src);

/* Compute the water-level rate of change in cm/hour.
 * prev_level_m / curr_level_m are in metres; elapsed_sec is the time between
 * the two readings (sum of intervening sleep durations).
 *
 * Returns NAN if either reading is the open-loop sentinel (-1) or elapsed
 * is 0 — NAN lets the caller distinguish "no rate available" from a
 * legitimate zero rate (stable water level). */
float welld_rate_cm_per_hour(float prev_level_m,
                             float curr_level_m,
                             uint32_t elapsed_sec);

/* Map a level rate-of-change to a sleep duration. Stable wells get longer
 * sleeps (saving battery); fast-changing wells get shorter sleeps (catching
 * transients). The result is clamped to [min_sec, max_sec].
 *
 * Five-band schedule (absolute rate, cm/h → sleep target):
 *   < 2   (idle / recovery)      → max_sec
 *   < 5   (slow drawdown)        → 2× default_sec
 *   < 10  (active pumping)       → default_sec
 *   < 20  (heavy pumping)        → ½× default_sec
 *   ≥ 20  (rapid event / fault)  → min_sec */
uint32_t welld_adaptive_sleep_sec(float rate_cm_per_hour,
                                  uint32_t default_sec,
                                  uint32_t min_sec,
                                  uint32_t max_sec);

/* ── Settings over Zigbee (firmware >= 1.5.0) ───────────────────────────────
 * Writable attributes of the manufacturer-range cluster WELLD_ZB_SETTINGS_
 * CLUSTER_ID on endpoint 1; the attribute ID is the welld_setting_t value.
 * The coordinator writes one while the device is awake; the device saves it
 * to NVS after its send and uses it from the next wakeup on. The ranges match
 * the Kconfig ranges of the build-time defaults. */
#define WELLD_ZB_SETTINGS_CLUSTER_ID 0xFC10U

typedef enum {
    WELLD_SETTING_MAX_DEPTH_CM  = 0, /* loop 1: water column at 20 mA, cm (uint16) */
    WELLD_SETTING_OFFSET_CM     = 1, /* loop 1: level offset, cm (int16) */
    WELLD_SETTING_SLEEP_SEC     = 2, /* report interval, s (uint16) */
    WELLD_SETTING_MAX_DEPTH2_CM = 3, /* loop 2 (J5): water column at 20 mA, cm (uint16) */
    WELLD_SETTING_OFFSET2_CM    = 4, /* loop 2 (J5): level offset, cm (int16) */
    WELLD_SETTING_COUNT
} welld_setting_t;

typedef struct {
    int32_t value[WELLD_SETTING_COUNT];
} welld_settings_t;

/* Allowed range of setting id (false for an unknown id). */
bool welld_setting_range(int id, int32_t *min_out, int32_t *max_out);

/* True when value is allowed for setting id. */
bool welld_setting_valid(int id, int32_t value);

/* True when the setting is signed (int16 attribute), false for uint16. */
bool welld_setting_is_signed(int id);

/* Value clamped into the setting's range (value itself for an unknown id). */
int32_t welld_setting_clamp(int id, int32_t value);

/* Bit mask of the settings whose change makes the next rate of change
 * meaningless (loop 1's range or offset moves the reported level). */
#define WELLD_SETTINGS_LEVEL1_MASK     ((1U << WELLD_SETTING_MAX_DEPTH_CM) | (1U << WELLD_SETTING_OFFSET_CM))

/* ── Zigbee OTA upgrade file parser (ZCL spec 07-5123, §11.4) ─────────────────
 *
 * esp-zigbee-lib 2.x hands the OTA client the raw .zigbee file stream: the
 * OTA header (file identifier 0x0BEEF11E, header length, …, optional fields)
 * followed by sub-elements (2-byte tag, 4-byte length, value). Only the value
 * of the Upgrade Image element (tag 0x0000) is the ESP app image that may be
 * written to the OTA partition — writing the raw stream makes esp_ota_write()
 * reject the first byte (0x1E, not the 0xE9 image magic). This streaming
 * parser accepts arbitrary block boundaries and forwards only upgrade-image
 * bytes to a sink callback. All multi-byte fields are little-endian. */

#define WELLD_OTA_FILE_IDENTIFIER    0x0BEEF11EUL
#define WELLD_OTA_HEADER_MIN_LEN     56U     /* mandatory header fields */
#define WELLD_OTA_HEADER_MAX_LEN     69U     /* + every optional field */
#define WELLD_OTA_TAG_UPGRADE_IMAGE  0x0000U

/* Receives one contiguous run of upgrade-image bytes; return false to abort. */
typedef bool (*welld_ota_sink_t)(void *ctx, const uint8_t *data, size_t len);

typedef struct {
    uint32_t file_size;       /* total file size announced at start, 0 = unknown */
    uint32_t consumed;        /* file bytes consumed so far */
    uint32_t hdr_len;         /* OTA header length field */
    uint32_t elem_remaining;  /* bytes left in the current element's value */
    uint32_t image_bytes;     /* upgrade-image bytes handed to the sink */
    uint16_t elem_tag;        /* tag of the element being consumed */
    uint8_t  scratch[8];      /* fixed-size field assembled across blocks */
    uint8_t  scratch_len;
    uint8_t  state;           /* internal parse state */
    bool     image_seen;      /* an upgrade-image element header was parsed */
} welld_ota_parser_t;

/* Reset the parser for a new download of `file_size` bytes (0 = unknown). */
void welld_ota_parser_init(welld_ota_parser_t *p, uint32_t file_size);

/* Consume one received block. Upgrade-image bytes are passed to sink(ctx, …)
 * in order. Returns false — and stays failed for every later call — on a
 * malformed stream (bad file identifier, impossible header length, duplicate
 * or empty image element, data past the announced file size) or when the
 * sink returns false. */
bool welld_ota_parser_feed(welld_ota_parser_t *p, const uint8_t *data,
                           size_t len, welld_ota_sink_t sink, void *ctx);

/* True once the stream ended cleanly on an element boundary, exactly one
 * upgrade-image element was received in full, and (when the size was
 * announced) the whole file was consumed. */
bool welld_ota_parser_complete(const welld_ota_parser_t *p);
