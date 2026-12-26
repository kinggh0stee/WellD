#include "welld_core.h"
#include <math.h>
#include <string.h>

/* CRC-32 (IEEE 802.3, reflected), bit by bit: the RTC structs are < 200 bytes
 * and are sealed a few times per wakeup, so a table is not worth its flash. */
static uint32_t crc32_of(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFUL;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320UL : 0U);
        }
    }
    return ~crc;
}

static uint32_t rtc_payload_crc(const welld_rtc_header_t *hdr, size_t struct_size)
{
    return crc32_of((const uint8_t *)hdr + sizeof(*hdr), struct_size - sizeof(*hdr));
}

void welld_rtc_seal(welld_rtc_header_t *hdr, uint32_t magic, size_t struct_size)
{
    hdr->magic = magic;
    hdr->crc   = rtc_payload_crc(hdr, struct_size);
}

bool welld_rtc_valid(const welld_rtc_header_t *hdr, uint32_t magic, size_t struct_size)
{
    return hdr->magic == magic && hdr->crc == rtc_payload_crc(hdr, struct_size);
}

bool welld_boot_attempt(uint32_t *image_id, uint8_t *count, uint32_t running_id,
                        bool proven, uint8_t limit)
{
    if (*image_id != running_id) {
        *image_id = running_id;
        *count    = 0;
    }
    if (proven) {
        *count = 0;
        return false;
    }
    if (*count < UINT8_MAX) (*count)++;
    return *count >= limit;
}

welld_fail_action_t welld_post_send_action(uint32_t effective_count, bool sent)
{
    if (!sent) return WELLD_FAIL_INCREMENT;
    return effective_count == 0 ? WELLD_FAIL_NONE : WELLD_FAIL_RESET;
}

uint32_t welld_fail_backoff_sleep_sec(uint32_t consecutive_fails,
                                      uint32_t threshold,
                                      uint32_t normal_sec,
                                      uint32_t backoff_sec)
{
    if (threshold == 0 || consecutive_fails < threshold) return normal_sec;
    return backoff_sec > normal_sec ? backoff_sec : normal_sec;
}

bool welld_delivery_can_send(const welld_delivery_t *d)
{
    if (d->failed > 0 || d->requested >= d->total) return false;
    uint8_t in_flight = (uint8_t)(d->requested - d->confirmed);   /* failed == 0 */
    if (d->backlog > 0 && d->requested == d->backlog && in_flight > 0) return false;
    return in_flight < WELLD_DELIVERY_MAX_IN_FLIGHT;
}

welld_delivery_state_t welld_delivery_state(const welld_delivery_t *d)
{
    if (d->failed > 0) return WELLD_DELIVERY_FAILED;
    /* total == 0: the network never came up, so nothing was prepared. */
    if (d->total == 0 || d->confirmed < d->total) return WELLD_DELIVERY_PENDING;
    return WELLD_DELIVERY_DONE;
}

bool welld_delivery_backlog_done(const welld_delivery_t *d)
{
    /* The reports after the backlog wait for all of it, so the first
     * `backlog` confirmations are the backlog's. */
    return d->backlog > 0 && d->confirmed >= d->backlog;
}

welld_cycle_t welld_cycle_next(welld_delivery_state_t delivery, bool window_elapsed,
                               bool ota_running, bool just_joined)
{
    if (ota_running) return WELLD_CYCLE_WAIT;
    if (just_joined && !window_elapsed) return WELLD_CYCLE_WAIT;
    if (delivery == WELLD_DELIVERY_FAILED) return WELLD_CYCLE_FAILED;
    if (delivery == WELLD_DELIVERY_DONE && window_elapsed) return WELLD_CYCLE_SENT;
    return WELLD_CYCLE_WAIT;
}

welld_batt_state_t welld_battery_state(float battery_v, uint32_t empty_mv,
                                       uint32_t full_mv)
{
    /* Written as !(v >= min) / !(v <= max) so NaN lands in INVALID too. */
    if (!(battery_v >= (float)WELLD_BATT_PLAUSIBLE_MIN_MV / 1000.0f)) {
        return WELLD_BATT_INVALID;
    }
    if (full_mv != 0) {
        float max_v = (float)full_mv * (float)WELLD_BATT_PLAUSIBLE_MAX_PCT_OF_FULL / 100000.0f;
        if (!(battery_v <= max_v)) return WELLD_BATT_INVALID;
    }
    return battery_v <= (float)empty_mv / 1000.0f ? WELLD_BATT_LOW : WELLD_BATT_OK;
}

bool welld_gauge_reading_valid(float vcell_v, float soc_pct, uint32_t empty_mv,
                               uint32_t full_mv)
{
    if (welld_battery_state(vcell_v, empty_mv, full_mv) == WELLD_BATT_INVALID) {
        return false;
    }
    return soc_pct >= 0.0f && soc_pct <= 100.0f;   /* also rejects NaN */
}

int16_t welld_zb_encode_temp(float temp_c)
{
    if (temp_c <= -127.0f) {
        return (int16_t)0x8000;  /* ZCL invalid sentinel */
    }
    return (int16_t)(temp_c * 100.0f + (temp_c >= 0.0f ? 0.5f : -0.5f));
}

float welld_zb_battery_present_value(float battery_v)
{
    return (isfinite(battery_v) && battery_v >= 0.0f) ? battery_v : -1.0f;
}

float welld_zb_soc_present_value(float soc_pct)
{
    return (soc_pct >= 0.0f && soc_pct <= 100.0f) ? soc_pct : -1.0f;   /* NaN -> -1 */
}

size_t welld_pack_zcl_string(char *out, size_t out_size, const char *src)
{
    if (out_size < 1) return 0;
    size_t max_payload = out_size - 1;
    size_t len = src ? strlen(src) : 0;
    if (len > max_payload) len = max_payload;
    if (len > 255) len = 255;  /* ZCL length byte is uint8 */
    out[0] = (char)len;
    if (len > 0) memcpy(out + 1, src, len);
    return 1 + len;
}

float welld_rate_cm_per_hour(float prev_level_m,
                             float curr_level_m,
                             uint32_t elapsed_sec)
{
    /* -1.0f = open-loop transducer sentinel. Either reading invalid → no rate. */
    if (prev_level_m < 0.0f || curr_level_m < 0.0f) return NAN;
    if (elapsed_sec == 0) return NAN;
    float delta_cm = (curr_level_m - prev_level_m) * 100.0f;
    float hours    = (float)elapsed_sec / 3600.0f;
    return delta_cm / hours;
}

/* Adaptive sleep — five-band rate-of-change schedule tuned for well behaviour:
 *
 *  Band                  Typical scenario         Sleep target
 *  abs_rate < 2 cm/h     Idle / recovery          max_sec  (e.g. 30 min)
 *  2–5 cm/h              Slow drawdown            default × 2
 *  5–10 cm/h             Active pumping           default
 *  10–20 cm/h            Heavy pumping            default / 2
 *  ≥ 20 cm/h             Rapid event / failure    min_sec  (e.g. 2 min)
 *
 * The result is always clamped to [min_sec, max_sec] so extreme base values
 * cannot produce unsafe sleep durations. */
uint32_t welld_adaptive_sleep_sec(float rate_cm_per_hour,
                                  uint32_t default_sec,
                                  uint32_t min_sec,
                                  uint32_t max_sec)
{
    float    abs_rate = fabsf(rate_cm_per_hour);
    uint32_t scaled;

    if      (abs_rate < 2.0f)   scaled = max_sec;
    else if (abs_rate < 5.0f)   scaled = default_sec * 2;
    else if (abs_rate < 10.0f)  scaled = default_sec;
    else if (abs_rate < 20.0f)  scaled = default_sec / 2;
    else                        scaled = min_sec;

    if (scaled < min_sec) scaled = min_sec;
    if (scaled > max_sec) scaled = max_sec;
    return scaled;
}

/* ── Settings over Zigbee ───────────────────────────────────────────────── */

static const struct {
    int32_t min;
    int32_t max;
    bool    is_signed;
} k_setting_range[WELLD_SETTING_COUNT] = {
    [WELLD_SETTING_MAX_DEPTH_CM]  = {   10, 50000, false },
    [WELLD_SETTING_OFFSET_CM]     = { -600,   600, true  },
    [WELLD_SETTING_SLEEP_SEC]     = {   30,  3600, false },
    [WELLD_SETTING_MAX_DEPTH2_CM] = {   10, 50000, false },
    [WELLD_SETTING_OFFSET2_CM]    = { -600,   600, true  },
};

bool welld_setting_range(int id, int32_t *min_out, int32_t *max_out)
{
    if (id < 0 || id >= WELLD_SETTING_COUNT) return false;
    if (min_out) *min_out = k_setting_range[id].min;
    if (max_out) *max_out = k_setting_range[id].max;
    return true;
}

bool welld_setting_valid(int id, int32_t value)
{
    int32_t lo;
    int32_t hi;
    if (!welld_setting_range(id, &lo, &hi)) return false;
    return value >= lo && value <= hi;
}

bool welld_setting_is_signed(int id)
{
    return id >= 0 && id < WELLD_SETTING_COUNT && k_setting_range[id].is_signed;
}

int32_t welld_setting_clamp(int id, int32_t value)
{
    int32_t lo;
    int32_t hi;
    if (!welld_setting_range(id, &lo, &hi)) return value;
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

/* ── Zigbee OTA upgrade file parser ─────────────────────────────────────── */

enum {
    OTA_PARSE_HDR_PREFIX,   /* file id (4) + header version (2) + header length (2) */
    OTA_PARSE_HDR_SKIP,     /* rest of the header up to hdr_len (not needed here) */
    OTA_PARSE_ELEM_HDR,     /* element tag (2) + element length (4) */
    OTA_PARSE_ELEM_VAL,     /* element value */
    OTA_PARSE_ERROR,
};

#define OTA_HDR_PREFIX_LEN  8U
#define OTA_ELEM_HDR_LEN    6U

static uint16_t le16(const uint8_t *b)
{
    return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t le32(const uint8_t *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

void welld_ota_parser_init(welld_ota_parser_t *p, uint32_t file_size)
{
    memset(p, 0, sizeof(*p));
    p->file_size = file_size;
    p->state = OTA_PARSE_HDR_PREFIX;
}

/* Copy up to `want` bytes of a fixed-size field into p->scratch. Returns the
 * number of bytes taken from data; the field is complete when
 * p->scratch_len == want. */
static size_t ota_take_field(welld_ota_parser_t *p, const uint8_t *data,
                             size_t len, size_t want)
{
    size_t n = want - p->scratch_len;
    if (n > len) n = len;
    memcpy(p->scratch + p->scratch_len, data, n);
    p->scratch_len = (uint8_t)(p->scratch_len + n);
    return n;
}

static bool ota_fail(welld_ota_parser_t *p)
{
    p->state = OTA_PARSE_ERROR;
    return false;
}

bool welld_ota_parser_feed(welld_ota_parser_t *p, const uint8_t *data,
                           size_t len, welld_ota_sink_t sink, void *ctx)
{
    if (p->state == OTA_PARSE_ERROR) return false;
    if (len > 0 && !data) return ota_fail(p);
    if (p->file_size != 0 && len > (size_t)(p->file_size - p->consumed)) {
        return ota_fail(p);   /* more data than the announced file size */
    }

    while (len > 0) {
        size_t n = 0;
        switch (p->state) {
        case OTA_PARSE_HDR_PREFIX:
            n = ota_take_field(p, data, len, OTA_HDR_PREFIX_LEN);
            if (p->scratch_len == OTA_HDR_PREFIX_LEN) {
                p->hdr_len = le16(p->scratch + 6);
                if (le32(p->scratch) != WELLD_OTA_FILE_IDENTIFIER ||
                    p->hdr_len < WELLD_OTA_HEADER_MIN_LEN ||
                    p->hdr_len > WELLD_OTA_HEADER_MAX_LEN ||
                    (p->file_size != 0 && p->hdr_len > p->file_size)) {
                    return ota_fail(p);
                }
                p->scratch_len = 0;
                p->state = OTA_PARSE_HDR_SKIP;
            }
            break;

        case OTA_PARSE_HDR_SKIP: {
            uint32_t left = p->hdr_len - p->consumed;
            n = len < left ? len : left;
            if (n == left) p->state = OTA_PARSE_ELEM_HDR;
            break;
        }

        case OTA_PARSE_ELEM_HDR:
            n = ota_take_field(p, data, len, OTA_ELEM_HDR_LEN);
            if (p->scratch_len == OTA_ELEM_HDR_LEN) {
                p->elem_tag       = le16(p->scratch);
                p->elem_remaining = le32(p->scratch + 2);
                p->scratch_len    = 0;
                if (p->elem_tag == WELLD_OTA_TAG_UPGRADE_IMAGE) {
                    if (p->image_seen || p->elem_remaining == 0) return ota_fail(p);
                    p->image_seen = true;
                }
                if (p->file_size != 0 &&
                    p->elem_remaining > p->file_size - (p->consumed + (uint32_t)n)) {
                    return ota_fail(p);   /* element runs past the end of the file */
                }
                if (p->elem_remaining > 0) p->state = OTA_PARSE_ELEM_VAL;
            }
            break;

        case OTA_PARSE_ELEM_VAL:
            n = len < p->elem_remaining ? len : p->elem_remaining;
            if (p->elem_tag == WELLD_OTA_TAG_UPGRADE_IMAGE) {
                if (!sink || !sink(ctx, data, n)) return ota_fail(p);
                p->image_bytes += (uint32_t)n;
            }
            p->elem_remaining -= (uint32_t)n;
            if (p->elem_remaining == 0) p->state = OTA_PARSE_ELEM_HDR;
            break;

        default:
            return ota_fail(p);
        }
        p->consumed += (uint32_t)n;
        data += n;
        len  -= n;
    }
    return true;
}

bool welld_ota_parser_complete(const welld_ota_parser_t *p)
{
    return p->state == OTA_PARSE_ELEM_HDR && p->scratch_len == 0 &&
           p->image_seen &&
           (p->file_size == 0 || p->consumed == p->file_size);
}
