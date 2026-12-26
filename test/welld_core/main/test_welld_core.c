/* Single source of truth for the welld_core test suite. Compiled both
 * on-device (via ESP-IDF Unity, providing app_main) and on the host
 * (via plain CMake at test/host/, providing main with -DHOST_BUILD). */

#include "unity.h"
#include "welld_core.h"
#include <math.h>
#include <string.h>

#ifdef HOST_BUILD
void setUp(void) {}
void tearDown(void) {}
#endif

/* welld_post_send_action --------------------------------------------------- */

static void test_post_send_success_already_zero(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_NONE, welld_post_send_action(0, true));
}

static void test_post_send_success_after_failures(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_RESET, welld_post_send_action(3, true));
}

static void test_post_send_failure_increments(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_INCREMENT, welld_post_send_action(0, false));
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_INCREMENT, welld_post_send_action(4, false));
}

static void test_post_send_success_after_many_failures(void)
{
    /* A send that succeeds after a long outage still resets — success
     * always clears the counter, however large it grew. */
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_RESET, welld_post_send_action(5, true));
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_RESET, welld_post_send_action(1000, true));
}

static void test_post_send_failure_ignores_count(void)
{
    /* Failure increments no matter how large the counter already is. */
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_INCREMENT, welld_post_send_action(5, false));
    TEST_ASSERT_EQUAL_INT(WELLD_FAIL_INCREMENT, welld_post_send_action(0xFFFFFFFFu, false));
}

/* State kept in RTC memory across a crash ------------------------------------ */

typedef struct {
    welld_rtc_header_t hdr;
    uint8_t  count;
    float    value[4];
} rtc_sample_t;

#define RTC_SAMPLE_MAGIC 0x574C44F0UL

static rtc_sample_t make_rtc_sample(void)
{
    rtc_sample_t s;
    memset(&s, 0, sizeof(s));
    s.count    = 2;
    s.value[1] = 3.25f;
    welld_rtc_seal(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s));
    return s;
}

static void test_rtc_sealed_is_valid(void)
{
    rtc_sample_t s = make_rtc_sample();
    TEST_ASSERT_TRUE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s)));
}

static void test_rtc_change_needs_a_new_seal(void)
{
    rtc_sample_t s = make_rtc_sample();
    s.count = 3;
    TEST_ASSERT_FALSE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s)));
    welld_rtc_seal(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s));
    TEST_ASSERT_TRUE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s)));
}

static void test_rtc_other_layout_is_invalid(void)
{
    rtc_sample_t s = make_rtc_sample();
    TEST_ASSERT_FALSE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC + 1, sizeof(s)));
}

static void test_rtc_power_on_contents_are_invalid(void)
{
    /* After a power-on the memory holds anything, also all zeros or ones. */
    rtc_sample_t s;
    memset(&s, 0x00, sizeof(s));
    TEST_ASSERT_FALSE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s)));
    memset(&s, 0xFF, sizeof(s));
    TEST_ASSERT_FALSE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s)));
}

static void test_rtc_any_flipped_bit_is_found(void)
{
    /* A brownout can corrupt single bits while the magic stays intact. */
    for (size_t bit = 0; bit < sizeof(rtc_sample_t) * 8; bit++) {
        rtc_sample_t s = make_rtc_sample();
        ((uint8_t *)&s)[bit / 8] ^= (uint8_t)(1U << (bit % 8));
        TEST_ASSERT_FALSE(welld_rtc_valid(&s.hdr, RTC_SAMPLE_MAGIC, sizeof(s)));
    }
}

/* OTA rollback decision ------------------------------------------------------ */

static void test_boot_attempt_crashing_image_rolls_back_on_third_boot(void)
{
    uint32_t image = 0;
    uint8_t  count = 0;
    TEST_ASSERT_FALSE(welld_boot_attempt(&image, &count, 0xAAAA, false, 3));
    TEST_ASSERT_FALSE(welld_boot_attempt(&image, &count, 0xAAAA, false, 3));
    TEST_ASSERT_TRUE(welld_boot_attempt(&image, &count, 0xAAAA, false, 3));
}

static void test_boot_attempt_proven_image_never_rolls_back(void)
{
    uint32_t image = 0xAAAA;
    uint8_t  count = 2;
    for (int boot = 0; boot < 300; boot++) {
        TEST_ASSERT_FALSE(welld_boot_attempt(&image, &count, 0xAAAA, true, 3));
        TEST_ASSERT_EQUAL_INT(0, count);
    }
}

static void test_boot_attempt_new_image_starts_from_zero(void)
{
    /* The old image had 2 failed wakeups when it installed the update: the
     * new image must still get a count of its own. */
    uint32_t image = 0xAAAA;
    uint8_t  count = 2;
    TEST_ASSERT_FALSE(welld_boot_attempt(&image, &count, 0xBBBB, false, 3));
    TEST_ASSERT_EQUAL_INT(1, count);
    TEST_ASSERT_TRUE(image == 0xBBBB);
    TEST_ASSERT_FALSE(welld_boot_attempt(&image, &count, 0xBBBB, false, 3));
    TEST_ASSERT_TRUE(welld_boot_attempt(&image, &count, 0xBBBB, false, 3));
}

/* Delivery of a wakeup's reports ---------------------------------------------- */

/* Sends whatever may be sent now, as zigbee.c does; returns how many went out. */
static int delivery_pump(welld_delivery_t *d)
{
    int sent = 0;
    while (welld_delivery_can_send(d)) {
        d->requested++;
        sent++;
    }
    return sent;
}

static void test_delivery_normal_wakeup_goes_out_at_once(void)
{
    welld_delivery_t d = { .total = 9 };
    TEST_ASSERT_EQUAL_INT(9, delivery_pump(&d));
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_PENDING, welld_delivery_state(&d));
    d.confirmed = 8;
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_PENDING, welld_delivery_state(&d));
    d.confirmed = 9;
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_DONE, welld_delivery_state(&d));
}

static void test_delivery_nothing_prepared_is_not_sent(void)
{
    /* No network: the reports were never built. */
    welld_delivery_t d = { 0 };
    TEST_ASSERT_FALSE(welld_delivery_can_send(&d));
    TEST_ASSERT_TRUE(welld_delivery_state(&d) != WELLD_DELIVERY_DONE);
    TEST_ASSERT_FALSE(welld_delivery_backlog_done(&d));
}

static void test_delivery_one_missing_ack_fails_the_send(void)
{
    welld_delivery_t d = { .total = 9, .requested = 9, .confirmed = 8, .failed = 1 };
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_FAILED, welld_delivery_state(&d));
}

static void test_delivery_failure_stops_the_burst(void)
{
    welld_delivery_t d = { .total = 33, .backlog = 24 };
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_MAX_IN_FLIGHT, delivery_pump(&d));
    d.failed = 1;
    TEST_ASSERT_EQUAL_INT(0, delivery_pump(&d));
    TEST_ASSERT_FALSE(welld_delivery_backlog_done(&d));
}

static void test_delivery_full_backlog_is_paced_and_kept_in_order(void)
{
    /* 8 stored readings with loop 2: 32 reports, then 10 current ones. */
    welld_delivery_t d = { .total = 42, .backlog = 32 };
    delivery_pump(&d);
    while (welld_delivery_state(&d) == WELLD_DELIVERY_PENDING) {
        TEST_ASSERT_TRUE(d.requested - d.confirmed > 0);   /* never stuck */
        TEST_ASSERT_TRUE(d.requested - d.confirmed <= WELLD_DELIVERY_MAX_IN_FLIGHT);
        /* No current reading leaves before the last stored one arrived. */
        TEST_ASSERT_TRUE(d.requested <= d.backlog || d.confirmed >= d.backlog);
        d.confirmed++;
        delivery_pump(&d);
    }
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_DONE, welld_delivery_state(&d));
    TEST_ASSERT_EQUAL_INT(42, d.confirmed);
}

static void test_delivery_backlog_arrived_but_current_failed(void)
{
    welld_delivery_t d = { .total = 33, .backlog = 24, .requested = 33,
                           .confirmed = 27, .failed = 1 };
    TEST_ASSERT_EQUAL_INT(WELLD_DELIVERY_FAILED, welld_delivery_state(&d));
    TEST_ASSERT_TRUE(welld_delivery_backlog_done(&d));
}

static void test_cycle_waits_for_acks_after_the_window(void)
{
    /* The coordinator is down behind a working router: when the 2 s window
     * is over nothing is acknowledged, and until 1.5.2 that was "sent". */
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_WAIT,
                          welld_cycle_next(WELLD_DELIVERY_PENDING, true, false, false));
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_FAILED,
                          welld_cycle_next(WELLD_DELIVERY_FAILED, true, false, false));
}

static void test_cycle_keeps_the_window_for_settings(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_WAIT,
                          welld_cycle_next(WELLD_DELIVERY_DONE, false, false, false));
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_SENT,
                          welld_cycle_next(WELLD_DELIVERY_DONE, true, false, false));
}

static void test_cycle_update_download_holds_the_device_awake(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_WAIT,
                          welld_cycle_next(WELLD_DELIVERY_DONE, true, true, false));
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_WAIT,
                          welld_cycle_next(WELLD_DELIVERY_FAILED, true, true, false));
}

static void test_cycle_join_window_is_kept_whatever_the_reports_do(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_WAIT,
                          welld_cycle_next(WELLD_DELIVERY_DONE, false, false, true));
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_WAIT,
                          welld_cycle_next(WELLD_DELIVERY_FAILED, false, false, true));
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_SENT,
                          welld_cycle_next(WELLD_DELIVERY_DONE, true, false, true));
    TEST_ASSERT_EQUAL_INT(WELLD_CYCLE_FAILED,
                          welld_cycle_next(WELLD_DELIVERY_FAILED, true, false, true));
}

/* welld_zb_encode_temp ----------------------------------------------------- */

static void test_encode_temp_positive(void)
{
    TEST_ASSERT_EQUAL_INT16(2345, welld_zb_encode_temp(23.45f));
}

static void test_encode_temp_negative(void)
{
    TEST_ASSERT_EQUAL_INT16(-1050, welld_zb_encode_temp(-10.5f));
}

static void test_encode_temp_zero(void)
{
    TEST_ASSERT_EQUAL_INT16(0, welld_zb_encode_temp(0.0f));
}

static void test_encode_temp_invalid_sentinel(void)
{
    TEST_ASSERT_EQUAL_HEX16(0x8000, (uint16_t)welld_zb_encode_temp(-127.0f));
}

static void test_encode_temp_just_above_sentinel(void)
{
    /* -126.99 °C is > -127.0, so it should encode normally, not return 0x8000 */
    TEST_ASSERT_EQUAL_INT16(-12699, welld_zb_encode_temp(-126.99f));
}

static void test_encode_temp_just_below_sentinel(void)
{
    /* -127.01 °C <= -127.0, so it must return the ZCL invalid sentinel */
    TEST_ASSERT_EQUAL_HEX16(0x8000, (uint16_t)welld_zb_encode_temp(-127.01f));
}

/* welld_zb_battery_present_value ------------------------------------------ */

static void test_battery_present_value_passes_readings(void)
{
    TEST_ASSERT_EQUAL_FLOAT(3.7f, welld_zb_battery_present_value(3.7f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, welld_zb_battery_present_value(0.0f));
}

static void test_battery_present_value_unknown_is_minus_one(void)
{
    /* Always reported: -1 tells the converter "unknown" (published as null)
     * instead of the last good voltage staying on show. */
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_battery_present_value(-1.0f));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_battery_present_value(-0.001f));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_battery_present_value(NAN));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_battery_present_value(INFINITY));
}

/* welld_zb_soc_present_value ---------------------------------------------- */

static void test_soc_present_value_passes_readings(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, welld_zb_soc_present_value(0.0f));
    TEST_ASSERT_EQUAL_FLOAT(57.25f, welld_zb_soc_present_value(57.25f));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, welld_zb_soc_present_value(100.0f));
}

static void test_soc_present_value_unknown_is_minus_one(void)
{
    /* -1 = no gauge / no valid reading: the converter then derives the
     * battery percentage from the EP2 voltage. */
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_soc_present_value(-1.0f));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_soc_present_value(-0.01f));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_soc_present_value(100.01f));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_soc_present_value(NAN));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, welld_zb_soc_present_value(INFINITY));
}

/* welld_pack_zcl_string ---------------------------------------------------- */

static void test_pack_zcl_string_short(void)
{
    char buf[18] = {0};
    size_t n = welld_pack_zcl_string(buf, sizeof(buf), "1.2.3");
    TEST_ASSERT_EQUAL_size_t(6, n);
    TEST_ASSERT_EQUAL_INT(5, (int)(unsigned char)buf[0]);
    TEST_ASSERT_EQUAL_MEMORY("1.2.3", buf + 1, 5);
}

static void test_pack_zcl_string_truncates_to_buffer(void)
{
    /* 18-byte buffer matches s_sw_build_id in zigbee.c → max 17 payload bytes */
    char buf[18] = {0};
    const char *src = "this-is-a-very-long-version-string-that-exceeds-buffer";
    size_t n = welld_pack_zcl_string(buf, sizeof(buf), src);
    TEST_ASSERT_EQUAL_size_t(18, n);
    TEST_ASSERT_EQUAL_INT(17, (int)(unsigned char)buf[0]);
    TEST_ASSERT_EQUAL_MEMORY(src, buf + 1, 17);
}

static void test_pack_zcl_string_empty(void)
{
    char buf[4] = {(char)0xff, (char)0xff, (char)0xff, (char)0xff};
    size_t n = welld_pack_zcl_string(buf, sizeof(buf), "");
    TEST_ASSERT_EQUAL_size_t(1, n);
    TEST_ASSERT_EQUAL_INT(0, (int)(unsigned char)buf[0]);
}

static void test_pack_zcl_string_zero_buffer(void)
{
    char dummy = 0x55;
    TEST_ASSERT_EQUAL_size_t(0, welld_pack_zcl_string(&dummy, 0, "x"));
    TEST_ASSERT_EQUAL_INT(0x55, (int)(unsigned char)dummy);  /* untouched */
}

static void test_pack_zcl_string_null_src(void)
{
    /* NULL src is treated like an empty string */
    char buf[4] = {(char)0xff, (char)0xff, (char)0xff, (char)0xff};
    size_t n = welld_pack_zcl_string(buf, sizeof(buf), NULL);
    TEST_ASSERT_EQUAL_size_t(1, n);
    TEST_ASSERT_EQUAL_INT(0, (int)(unsigned char)buf[0]);
}

static void test_pack_zcl_string_over_255_clamped(void)
{
    /* ZCL length byte is uint8 — payloads > 255 must be clamped to 255. */
    char src[300];
    char buf[300];
    memset(src, 'A', 299);
    src[299] = '\0';
    memset(buf, 0, sizeof(buf));
    size_t n = welld_pack_zcl_string(buf, sizeof(buf), src);
    TEST_ASSERT_EQUAL_size_t(256, n);  /* 1 length byte + 255 payload */
    TEST_ASSERT_EQUAL_INT(255, (int)(unsigned char)buf[0]);
}

/* welld_rate_cm_per_hour --------------------------------------------------- */

static void test_rate_zero_change(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, welld_rate_cm_per_hour(2.0f, 2.0f, 3600));
}

static void test_rate_rising(void)
{
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f,
        welld_rate_cm_per_hour(2.0f, 2.5f, 3600));
}

static void test_rate_falling(void)
{
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -50.0f,
        welld_rate_cm_per_hour(3.0f, 2.75f, 1800));
}

static void test_rate_open_loop_returns_nan(void)
{
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(-1.0f, 2.0f, 3600)));
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(2.0f, -1.0f, 3600)));
}

static void test_rate_zero_elapsed_returns_nan(void)
{
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(2.0f, 2.5f, 0)));
}

static void test_rate_accumulated_elapsed(void)
{
    /* Simulates 5 invalid wakeups each sleeping 300 s before a valid reading.
     * elapsed = 1500 s, delta = +0.5 m → 50 cm / (1500/3600 h) = 120 cm/h. */
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 120.0f,
        welld_rate_cm_per_hour(2.0f, 2.5f, 1500));
}

static void test_rate_nan_after_history_invalidation(void)
{
    /* Low-battery invalidation contract (main.c): the low-battery path sets
     * s_history.valid = false and zeroes elapsed_since_last_valid_sec. On the
     * first valid reading after recovery main.c skips the rate call entirely,
     * but even a stale last_level_m paired with the zeroed elapsed counter
     * must yield NaN — never a huge false rate spike. */
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(2.0f, 4.5f, 0)));
}

static void test_rate_nan_input_propagates(void)
{
    /* Defensive: a NaN level on either side must never produce a finite rate
     * (EP4 is only reported when the rate is finite). */
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(NAN, 2.0f, 3600)));
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(2.0f, NAN, 3600)));
}

static void test_rate_both_invalid_returns_nan(void)
{
    /* Two consecutive open-loop readings → still no rate. */
    TEST_ASSERT_TRUE(isnan(welld_rate_cm_per_hour(-1.0f, -1.0f, 3600)));
}

static void test_rate_zero_level_is_valid(void)
{
    /* 0.0 m is a legitimate reading (empty well), not a sentinel — rate must
     * be computed, not NaN. 0.0 → 0.5 m over 1 h = +50 cm/h. */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f,
        welld_rate_cm_per_hour(0.0f, 0.5f, 3600));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -50.0f,
        welld_rate_cm_per_hour(0.5f, 0.0f, 3600));
}

/* welld_adaptive_sleep_sec ------------------------------------------------- */
/*
 * Five-band schedule (tuned for well behaviour):
 *   abs_rate < 2  cm/h  → max_sec        (idle / recovery)
 *   abs_rate < 5  cm/h  → default × 2   (slow drawdown)
 *   abs_rate < 10 cm/h  → default        (active pumping)
 *   abs_rate < 20 cm/h  → default / 2   (heavy pumping)
 *   abs_rate ≥ 20 cm/h  → min_sec        (rapid event)
 * Result is always clamped to [min_sec, max_sec].
 */

static void test_adaptive_sleep_stable_stretches(void)
{
    /* 0.5 cm/h: < 2.0 → max_sec = 1800 */
    TEST_ASSERT_EQUAL_UINT32(1800, welld_adaptive_sleep_sec(0.5f, 300, 60, 1800));
}

static void test_adaptive_sleep_slow_drift(void)
{
    /* 3.0 cm/h: < 5.0 → default * 2 = 600 */
    TEST_ASSERT_EQUAL_UINT32(600, welld_adaptive_sleep_sec(3.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_normal(void)
{
    /* 7.0 cm/h: < 10.0 → default = 300 */
    TEST_ASSERT_EQUAL_UINT32(300, welld_adaptive_sleep_sec(7.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_rapid(void)
{
    /* 15.0 cm/h: < 20.0 → default / 2 = 150 */
    TEST_ASSERT_EQUAL_UINT32(150, welld_adaptive_sleep_sec(15.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_very_rapid(void)
{
    /* 100.0 cm/h: ≥ 20.0 → min_sec = 60 */
    TEST_ASSERT_EQUAL_UINT32(60, welld_adaptive_sleep_sec(100.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_sign_independent(void)
{
    /* Falling and rising at the same rate should produce the same sleep */
    TEST_ASSERT_EQUAL_UINT32(
        welld_adaptive_sleep_sec( 15.0f, 300, 60, 1800),
        welld_adaptive_sleep_sec(-15.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_clamps_to_max(void)
{
    /* Idle: < 2.0 → max_sec; also tests that band already returns max_sec */
    TEST_ASSERT_EQUAL_UINT32(1800, welld_adaptive_sleep_sec(0.0f, 900, 60, 1800));
}

static void test_adaptive_sleep_clamps_to_min(void)
{
    /* Very fast rate, tiny default → band returns min_sec, clamp confirms */
    TEST_ASSERT_EQUAL_UINT32(60, welld_adaptive_sleep_sec(100.0f, 60, 60, 1800));
}

static void test_adaptive_sleep_boundary_2(void)
{
    /* Exactly 2.0 cm/h: < 2.0f is false → < 5.0f → default * 2 = 600 */
    TEST_ASSERT_EQUAL_UINT32(600, welld_adaptive_sleep_sec(2.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_boundary_5(void)
{
    /* Exactly 5.0 cm/h: < 5.0f is false → < 10.0f → default = 300 */
    TEST_ASSERT_EQUAL_UINT32(300, welld_adaptive_sleep_sec(5.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_boundary_10(void)
{
    /* Exactly 10.0 cm/h: < 10.0f is false → < 20.0f → default / 2 = 150 */
    TEST_ASSERT_EQUAL_UINT32(150, welld_adaptive_sleep_sec(10.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_boundary_20(void)
{
    /* Exactly 20.0 cm/h: < 20.0f is false → min_sec = 60 */
    TEST_ASSERT_EQUAL_UINT32(60, welld_adaptive_sleep_sec(20.0f, 300, 60, 1800));
}

static void test_adaptive_sleep_fast_band_clamps_to_min(void)
{
    /* Fast band is default / 2: with default = 100 that gives 50, which is
     * below min_sec = 60 → the clamp must lift it back to min_sec. */
    TEST_ASSERT_EQUAL_UINT32(60, welld_adaptive_sleep_sec(15.0f, 100, 60, 1800));
}

static void test_adaptive_sleep_slow_band_clamps_to_max(void)
{
    /* Slow band is default × 2: with default = 1000 that gives 2000, above
     * max_sec = 1800 → the clamp must cap it at max_sec. */
    TEST_ASSERT_EQUAL_UINT32(1800, welld_adaptive_sleep_sec(3.0f, 1000, 60, 1800));
}

static void test_adaptive_sleep_fast_band_exact_half(void)
{
    /* default / 2 lands exactly on min_sec: no clamp needed, value passes. */
    TEST_ASSERT_EQUAL_UINT32(60, welld_adaptive_sleep_sec(15.0f, 120, 60, 1800));
}

static void test_adaptive_sleep_boundary_just_below_2(void)
{
    /* 1.999 cm/h stays in the idle band → max_sec. */
    TEST_ASSERT_EQUAL_UINT32(1800, welld_adaptive_sleep_sec(1.999f, 300, 60, 1800));
}

static void test_adaptive_sleep_boundary_just_below_20(void)
{
    /* 19.999 cm/h stays in the heavy-pumping band → default / 2. */
    TEST_ASSERT_EQUAL_UINT32(150, welld_adaptive_sleep_sec(19.999f, 300, 60, 1800));
}

/* welld_battery_state ----------------------------------------------------- */

static void test_battery_state_read_failure_is_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(-1.0f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(NAN, 3200, 4200));
}

static void test_battery_state_near_zero_is_invalid_not_low(void)
{
    /* A missing/open divider reads a few mV of noise. Classifying that as
     * LOW would skip every send forever. */
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(0.0f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(0.004f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(1.99f, 3200, 4200));
}

static void test_battery_state_low_band(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_LOW, welld_battery_state(2.0f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_LOW, welld_battery_state(3.0f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_LOW, welld_battery_state(3.2f, 3200, 4200));
}

static void test_battery_state_ok(void)
{
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_OK, welld_battery_state(3.21f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_OK, welld_battery_state(4.2f, 3200, 4200));
    /* A charger's CV phase or a protection-board overshoot stays plausible. */
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_OK, welld_battery_state(4.35f, 3200, 4200));
}

static void test_battery_state_implausibly_high_is_invalid(void)
{
    /* R8 open: AIN2 sits at the ADS1115 clamp and a 1S pack reads ~7 V.
     * Treating that as OK would disable the low-battery guard silently. */
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(7.2f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(5.26f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_OK, welld_battery_state(5.24f, 3200, 4200));
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_INVALID, welld_battery_state(INFINITY, 3200, 4200));
    /* full_mv 0 disables the upper bound */
    TEST_ASSERT_EQUAL_INT(WELLD_BATT_OK, welld_battery_state(7.2f, 3200, 0));
}

/* welld_gauge_reading_valid ----------------------------------------------- */

static void test_gauge_reading_valid_accepts_plausible(void)
{
    TEST_ASSERT_TRUE(welld_gauge_reading_valid(3.8f, 62.0f, 3200, 4200));
    TEST_ASSERT_TRUE(welld_gauge_reading_valid(4.2f, 100.0f, 3200, 4200));
    /* A low cell is still a valid reading — the guard needs to see it. */
    TEST_ASSERT_TRUE(welld_gauge_reading_valid(3.1f, 0.0f, 3200, 4200));
}

static void test_gauge_reading_valid_rejects_unconverted_and_failed(void)
{
    /* First second after the gauge's power-on: VCELL still 0. */
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(0.0f, 0.0f, 3200, 4200));
    /* sensor_read_gauge() failure outputs */
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(-1.0f, -1.0f, 3200, 4200));
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(NAN, 50.0f, 3200, 4200));
}

static void test_gauge_reading_valid_rejects_bad_soc_or_voltage(void)
{
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(3.8f, -1.0f, 3200, 4200));
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(3.8f, 100.5f, 3200, 4200));
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(3.8f, NAN, 3200, 4200));
    /* Above 125 % of full: not a 1S cell — use the divider instead. */
    TEST_ASSERT_FALSE(welld_gauge_reading_valid(5.3f, 90.0f, 3200, 4200));
}

/* welld_fail_backoff_sleep_sec -------------------------------------------- */

static void test_backoff_below_threshold_keeps_normal(void)
{
    TEST_ASSERT_EQUAL_UINT32(300, welld_fail_backoff_sleep_sec(0, 3, 300, 1800));
    TEST_ASSERT_EQUAL_UINT32(300, welld_fail_backoff_sleep_sec(2, 3, 300, 1800));
}

static void test_backoff_at_and_above_threshold(void)
{
    TEST_ASSERT_EQUAL_UINT32(1800, welld_fail_backoff_sleep_sec(3, 3, 300, 1800));
    TEST_ASSERT_EQUAL_UINT32(1800, welld_fail_backoff_sleep_sec(500, 3, 300, 1800));
}

static void test_backoff_never_shortens(void)
{
    /* An adaptive interval already longer than the backoff is kept. */
    TEST_ASSERT_EQUAL_UINT32(3600, welld_fail_backoff_sleep_sec(10, 3, 3600, 1800));
}

static void test_backoff_threshold_zero_disables(void)
{
    TEST_ASSERT_EQUAL_UINT32(300, welld_fail_backoff_sleep_sec(100, 0, 300, 1800));
}

/* welld_ota_parser ---------------------------------------------------------- */
/* Builds .zigbee files byte-for-byte like esp-zigbee-sdk's
 * tools/image_builder_tool and tools/ota_image_create.py: 56-byte mandatory
 * header (+ optional fields), then tag/length/value sub-elements. */

#define OTA_TEST_PAYLOAD_LEN 300
#define OTA_TEST_BUF_LEN     1024

static uint8_t  s_ota_file[OTA_TEST_BUF_LEN];
static uint8_t  s_ota_out[OTA_TEST_BUF_LEN];
static size_t   s_ota_out_len;
static int      s_ota_sink_calls;
static int      s_ota_sink_fail_at;   /* fail on this call number (0 = never) */

static bool ota_test_sink(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    s_ota_sink_calls++;
    if (s_ota_sink_fail_at && s_ota_sink_calls == s_ota_sink_fail_at) return false;
    TEST_ASSERT_TRUE(s_ota_out_len + len <= sizeof(s_ota_out));
    memcpy(s_ota_out + s_ota_out_len, data, len);
    s_ota_out_len += len;
    return true;
}

static void ota_put16(uint8_t *b, uint16_t v)
{
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
}

static void ota_put32(uint8_t *b, uint32_t v)
{
    for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> (8 * i));
}

static uint8_t ota_payload_byte(size_t i)
{
    /* First byte is the ESP image magic, as in a real welld.bin. */
    return i == 0 ? 0xE9 : (uint8_t)(i * 7 + 3);
}

/* Append a tag/length/value element; value bytes are payload pattern bytes
 * for the upgrade image, 0xA5 filler for anything else. */
static size_t ota_put_elem(uint8_t *b, uint16_t tag, uint32_t len)
{
    ota_put16(b, tag);
    ota_put32(b + 2, len);
    for (uint32_t i = 0; i < len; i++) {
        b[6 + i] = tag == WELLD_OTA_TAG_UPGRADE_IMAGE ? ota_payload_byte(i) : 0xA5;
    }
    return 6 + len;
}

/* Header with `opt_len` optional-field bytes (4 = min/max HW version). */
static size_t ota_put_header(uint8_t *b, uint8_t opt_len)
{
    memset(b, 0, WELLD_OTA_HEADER_MIN_LEN + opt_len);
    ota_put32(b, WELLD_OTA_FILE_IDENTIFIER);
    ota_put16(b + 4, 0x0100);                      /* header version */
    ota_put16(b + 6, (uint16_t)(WELLD_OTA_HEADER_MIN_LEN + opt_len));
    ota_put16(b + 8, opt_len ? 0x0004 : 0x0000);   /* field control */
    ota_put16(b + 10, 0x1234);                     /* manufacturer code */
    ota_put16(b + 12, 0x0001);                     /* image type */
    ota_put32(b + 14, 0x01020000);                 /* file version */
    ota_put16(b + 18, 0x0002);                     /* stack version */
    return WELLD_OTA_HEADER_MIN_LEN + opt_len;
}

static void ota_finish_header(uint8_t *b, size_t total)
{
    ota_put32(b + 52, (uint32_t)total);            /* total image size */
}

/* Standard single-element file, as CI produces it. */
static size_t ota_build_simple(void)
{
    size_t n = ota_put_header(s_ota_file, 0);
    n += ota_put_elem(s_ota_file + n, WELLD_OTA_TAG_UPGRADE_IMAGE, OTA_TEST_PAYLOAD_LEN);
    ota_finish_header(s_ota_file, n);
    return n;
}

static void ota_reset_sink(void)
{
    s_ota_out_len = 0;
    s_ota_sink_calls = 0;
    s_ota_sink_fail_at = 0;
}

static bool ota_feed_in_blocks(welld_ota_parser_t *p, size_t total, size_t block)
{
    for (size_t off = 0; off < total; off += block) {
        size_t n = total - off < block ? total - off : block;
        if (!welld_ota_parser_feed(p, s_ota_file + off, n, ota_test_sink, NULL)) return false;
    }
    return true;
}

static void ota_assert_payload(size_t len)
{
    TEST_ASSERT_EQUAL_UINT32(len, s_ota_out_len);
    for (size_t i = 0; i < len; i++) {
        TEST_ASSERT_EQUAL_HEX8(ota_payload_byte(i), s_ota_out[i]);
    }
}

static void test_ota_parse_single_block(void)
{
    size_t total = ota_build_simple();
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_TRUE(welld_ota_parser_feed(&p, s_ota_file, total, ota_test_sink, NULL));
    TEST_ASSERT_TRUE(welld_ota_parser_complete(&p));
    TEST_ASSERT_EQUAL_UINT32(OTA_TEST_PAYLOAD_LEN, p.image_bytes);
    ota_assert_payload(OTA_TEST_PAYLOAD_LEN);
}

static void test_ota_parse_any_block_size(void)
{
    /* Block boundaries must be able to split every field: the 8-byte header
     * prefix, the header tail and the 6-byte element header. */
    static const size_t sizes[] = {1, 2, 3, 5, 6, 7, 8, 9, 50, 55, 56, 57, 61,
                                   62, 63, 64, 100, 128, 223};
    size_t total = ota_build_simple();
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        welld_ota_parser_t p;
        ota_reset_sink();
        welld_ota_parser_init(&p, (uint32_t)total);
        TEST_ASSERT_TRUE(ota_feed_in_blocks(&p, total, sizes[i]));
        TEST_ASSERT_TRUE(welld_ota_parser_complete(&p));
        ota_assert_payload(OTA_TEST_PAYLOAD_LEN);
    }
}

static void test_ota_parse_first_image_byte_is_esp_magic(void)
{
    /* The bug this parser fixes: the raw stream starts 0x1E (file id LE),
     * which esp_ota_write() rejects. The sink must see 0xE9 first. */
    size_t total = ota_build_simple();
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_EQUAL_HEX8(0x1E, s_ota_file[0]);
    TEST_ASSERT_TRUE(ota_feed_in_blocks(&p, total, 64));
    TEST_ASSERT_EQUAL_HEX8(0xE9, s_ota_out[0]);
}

static void test_ota_parse_optional_header_fields(void)
{
    size_t n = ota_put_header(s_ota_file, 4);   /* min/max hardware version */
    n += ota_put_elem(s_ota_file + n, WELLD_OTA_TAG_UPGRADE_IMAGE, OTA_TEST_PAYLOAD_LEN);
    ota_finish_header(s_ota_file, n);
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)n);
    TEST_ASSERT_TRUE(ota_feed_in_blocks(&p, n, 7));
    TEST_ASSERT_TRUE(welld_ota_parser_complete(&p));
    ota_assert_payload(OTA_TEST_PAYLOAD_LEN);
}

static void test_ota_parse_skips_other_elements(void)
{
    /* Signature before and integrity code after the image: only the image
     * bytes reach the sink. */
    size_t n = ota_put_header(s_ota_file, 0);
    n += ota_put_elem(s_ota_file + n, 0x0001, 10);
    n += ota_put_elem(s_ota_file + n, WELLD_OTA_TAG_UPGRADE_IMAGE, OTA_TEST_PAYLOAD_LEN);
    n += ota_put_elem(s_ota_file + n, 0x0003, 16);
    ota_finish_header(s_ota_file, n);
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)n);
    TEST_ASSERT_TRUE(ota_feed_in_blocks(&p, n, 5));
    TEST_ASSERT_TRUE(welld_ota_parser_complete(&p));
    ota_assert_payload(OTA_TEST_PAYLOAD_LEN);
}

static void test_ota_parse_unknown_file_size(void)
{
    size_t total = ota_build_simple();
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, 0);
    TEST_ASSERT_TRUE(ota_feed_in_blocks(&p, total, 64));
    TEST_ASSERT_TRUE(welld_ota_parser_complete(&p));
    ota_assert_payload(OTA_TEST_PAYLOAD_LEN);
}

static void test_ota_parse_rejects_bad_file_identifier(void)
{
    size_t total = ota_build_simple();
    s_ota_file[0] ^= 0xFF;
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, total, ota_test_sink, NULL));
    TEST_ASSERT_FALSE(welld_ota_parser_complete(&p));
    TEST_ASSERT_EQUAL_UINT32(0, s_ota_out_len);
}

static void test_ota_parse_rejects_bad_header_length(void)
{
    size_t total = ota_build_simple();
    welld_ota_parser_t p;

    ota_put16(s_ota_file + 6, WELLD_OTA_HEADER_MIN_LEN - 1);
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, total, ota_test_sink, NULL));

    ota_put16(s_ota_file + 6, WELLD_OTA_HEADER_MAX_LEN + 1);
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, total, ota_test_sink, NULL));
}

static void test_ota_parse_truncated_is_incomplete(void)
{
    size_t total = ota_build_simple();
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_TRUE(welld_ota_parser_feed(&p, s_ota_file, total - 1, ota_test_sink, NULL));
    TEST_ASSERT_FALSE(welld_ota_parser_complete(&p));
}

static void test_ota_parse_rejects_data_past_file_size(void)
{
    size_t total = ota_build_simple();
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total - 10);
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, total, ota_test_sink, NULL));
    /* A failed parser stays failed. */
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, 1, ota_test_sink, NULL));
    TEST_ASSERT_FALSE(welld_ota_parser_complete(&p));
}

static void test_ota_parse_rejects_element_past_file_end(void)
{
    /* Element length field claims more bytes than the file holds. */
    size_t total = ota_build_simple();
    ota_put32(s_ota_file + WELLD_OTA_HEADER_MIN_LEN + 2, OTA_TEST_PAYLOAD_LEN + 1);
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, total, ota_test_sink, NULL));
}

static void test_ota_parse_rejects_duplicate_image(void)
{
    size_t n = ota_put_header(s_ota_file, 0);
    n += ota_put_elem(s_ota_file + n, WELLD_OTA_TAG_UPGRADE_IMAGE, 20);
    n += ota_put_elem(s_ota_file + n, WELLD_OTA_TAG_UPGRADE_IMAGE, 20);
    ota_finish_header(s_ota_file, n);
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)n);
    TEST_ASSERT_FALSE(welld_ota_parser_feed(&p, s_ota_file, n, ota_test_sink, NULL));
}

static void test_ota_parse_no_image_is_incomplete(void)
{
    size_t n = ota_put_header(s_ota_file, 0);
    n += ota_put_elem(s_ota_file + n, 0x0001, 10);
    ota_finish_header(s_ota_file, n);
    welld_ota_parser_t p;
    ota_reset_sink();
    welld_ota_parser_init(&p, (uint32_t)n);
    TEST_ASSERT_TRUE(welld_ota_parser_feed(&p, s_ota_file, n, ota_test_sink, NULL));
    TEST_ASSERT_FALSE(welld_ota_parser_complete(&p));
}

static void test_ota_parse_sink_failure_aborts(void)
{
    size_t total = ota_build_simple();
    welld_ota_parser_t p;
    ota_reset_sink();
    s_ota_sink_fail_at = 2;
    welld_ota_parser_init(&p, (uint32_t)total);
    TEST_ASSERT_FALSE(ota_feed_in_blocks(&p, total, 64));
    TEST_ASSERT_FALSE(welld_ota_parser_complete(&p));
}

/* ── Settings over Zigbee ───────────────────────────────────────────────── */

static void test_setting_ranges_match_kconfig(void)
{
    int32_t lo, hi;
    TEST_ASSERT_TRUE(welld_setting_range(WELLD_SETTING_MAX_DEPTH_CM, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(10, lo);
    TEST_ASSERT_EQUAL_INT32(50000, hi);
    TEST_ASSERT_TRUE(welld_setting_range(WELLD_SETTING_OFFSET_CM, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(-600, lo);
    TEST_ASSERT_EQUAL_INT32(600, hi);
    TEST_ASSERT_TRUE(welld_setting_range(WELLD_SETTING_SLEEP_SEC, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(30, lo);
    TEST_ASSERT_EQUAL_INT32(3600, hi);
    TEST_ASSERT_TRUE(welld_setting_range(WELLD_SETTING_MAX_DEPTH2_CM, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(50000, hi);
    TEST_ASSERT_TRUE(welld_setting_range(WELLD_SETTING_OFFSET2_CM, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(-600, lo);
}

static void test_setting_valid_edges(void)
{
    TEST_ASSERT_TRUE(welld_setting_valid(WELLD_SETTING_MAX_DEPTH_CM, 10));
    TEST_ASSERT_TRUE(welld_setting_valid(WELLD_SETTING_MAX_DEPTH_CM, 50000));
    TEST_ASSERT_FALSE(welld_setting_valid(WELLD_SETTING_MAX_DEPTH_CM, 9));
    TEST_ASSERT_FALSE(welld_setting_valid(WELLD_SETTING_MAX_DEPTH_CM, 50001));
    TEST_ASSERT_FALSE(welld_setting_valid(WELLD_SETTING_MAX_DEPTH_CM, 0));
    TEST_ASSERT_TRUE(welld_setting_valid(WELLD_SETTING_OFFSET_CM, -600));
    TEST_ASSERT_TRUE(welld_setting_valid(WELLD_SETTING_OFFSET_CM, 0));
    TEST_ASSERT_FALSE(welld_setting_valid(WELLD_SETTING_OFFSET_CM, 601));
    TEST_ASSERT_FALSE(welld_setting_valid(WELLD_SETTING_SLEEP_SEC, 29));
    TEST_ASSERT_TRUE(welld_setting_valid(WELLD_SETTING_SLEEP_SEC, 3600));
}

static void test_setting_unknown_id(void)
{
    int32_t lo = 1, hi = 2;
    TEST_ASSERT_FALSE(welld_setting_range(-1, &lo, &hi));
    TEST_ASSERT_FALSE(welld_setting_range(WELLD_SETTING_COUNT, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(1, lo);   /* outputs untouched */
    TEST_ASSERT_FALSE(welld_setting_valid(WELLD_SETTING_COUNT, 100));
    TEST_ASSERT_FALSE(welld_setting_is_signed(WELLD_SETTING_COUNT));
    TEST_ASSERT_EQUAL_INT32(12345, welld_setting_clamp(WELLD_SETTING_COUNT, 12345));
    TEST_ASSERT_TRUE(welld_setting_range(WELLD_SETTING_SLEEP_SEC, NULL, NULL));
}

static void test_setting_signedness(void)
{
    TEST_ASSERT_FALSE(welld_setting_is_signed(WELLD_SETTING_MAX_DEPTH_CM));
    TEST_ASSERT_TRUE(welld_setting_is_signed(WELLD_SETTING_OFFSET_CM));
    TEST_ASSERT_FALSE(welld_setting_is_signed(WELLD_SETTING_SLEEP_SEC));
    TEST_ASSERT_FALSE(welld_setting_is_signed(WELLD_SETTING_MAX_DEPTH2_CM));
    TEST_ASSERT_TRUE(welld_setting_is_signed(WELLD_SETTING_OFFSET2_CM));
}

static void test_setting_clamp(void)
{
    TEST_ASSERT_EQUAL_INT32(10, welld_setting_clamp(WELLD_SETTING_MAX_DEPTH_CM, -5));
    TEST_ASSERT_EQUAL_INT32(50000, welld_setting_clamp(WELLD_SETTING_MAX_DEPTH_CM, 70000));
    TEST_ASSERT_EQUAL_INT32(600, welld_setting_clamp(WELLD_SETTING_MAX_DEPTH_CM, 600));
    TEST_ASSERT_EQUAL_INT32(-600, welld_setting_clamp(WELLD_SETTING_OFFSET2_CM, -1000));
    TEST_ASSERT_EQUAL_INT32(30, welld_setting_clamp(WELLD_SETTING_SLEEP_SEC, 1));
}

static void test_setting_level1_mask(void)
{
    TEST_ASSERT_TRUE(WELLD_SETTINGS_LEVEL1_MASK & (1U << WELLD_SETTING_MAX_DEPTH_CM));
    TEST_ASSERT_TRUE(WELLD_SETTINGS_LEVEL1_MASK & (1U << WELLD_SETTING_OFFSET_CM));
    TEST_ASSERT_FALSE(WELLD_SETTINGS_LEVEL1_MASK & (1U << WELLD_SETTING_SLEEP_SEC));
    TEST_ASSERT_FALSE(WELLD_SETTINGS_LEVEL1_MASK & (1U << WELLD_SETTING_OFFSET2_CM));
}

static int run_tests(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_setting_ranges_match_kconfig);
    RUN_TEST(test_setting_valid_edges);
    RUN_TEST(test_setting_unknown_id);
    RUN_TEST(test_setting_signedness);
    RUN_TEST(test_setting_clamp);
    RUN_TEST(test_setting_level1_mask);
    RUN_TEST(test_post_send_success_already_zero);
    RUN_TEST(test_post_send_success_after_failures);
    RUN_TEST(test_post_send_failure_increments);
    RUN_TEST(test_post_send_success_after_many_failures);
    RUN_TEST(test_post_send_failure_ignores_count);
    RUN_TEST(test_rtc_sealed_is_valid);
    RUN_TEST(test_rtc_change_needs_a_new_seal);
    RUN_TEST(test_rtc_other_layout_is_invalid);
    RUN_TEST(test_rtc_power_on_contents_are_invalid);
    RUN_TEST(test_rtc_any_flipped_bit_is_found);
    RUN_TEST(test_boot_attempt_crashing_image_rolls_back_on_third_boot);
    RUN_TEST(test_boot_attempt_proven_image_never_rolls_back);
    RUN_TEST(test_boot_attempt_new_image_starts_from_zero);

    RUN_TEST(test_delivery_normal_wakeup_goes_out_at_once);
    RUN_TEST(test_delivery_nothing_prepared_is_not_sent);
    RUN_TEST(test_delivery_one_missing_ack_fails_the_send);
    RUN_TEST(test_delivery_failure_stops_the_burst);
    RUN_TEST(test_delivery_full_backlog_is_paced_and_kept_in_order);
    RUN_TEST(test_delivery_backlog_arrived_but_current_failed);
    RUN_TEST(test_cycle_waits_for_acks_after_the_window);
    RUN_TEST(test_cycle_keeps_the_window_for_settings);
    RUN_TEST(test_cycle_update_download_holds_the_device_awake);
    RUN_TEST(test_cycle_join_window_is_kept_whatever_the_reports_do);
    RUN_TEST(test_encode_temp_positive);
    RUN_TEST(test_encode_temp_negative);
    RUN_TEST(test_encode_temp_zero);
    RUN_TEST(test_encode_temp_invalid_sentinel);
    RUN_TEST(test_encode_temp_just_above_sentinel);
    RUN_TEST(test_encode_temp_just_below_sentinel);
    RUN_TEST(test_battery_present_value_passes_readings);
    RUN_TEST(test_battery_present_value_unknown_is_minus_one);
    RUN_TEST(test_soc_present_value_passes_readings);
    RUN_TEST(test_soc_present_value_unknown_is_minus_one);
    RUN_TEST(test_pack_zcl_string_short);
    RUN_TEST(test_pack_zcl_string_truncates_to_buffer);
    RUN_TEST(test_pack_zcl_string_empty);
    RUN_TEST(test_pack_zcl_string_zero_buffer);
    RUN_TEST(test_pack_zcl_string_null_src);
    RUN_TEST(test_pack_zcl_string_over_255_clamped);
    RUN_TEST(test_rate_zero_change);
    RUN_TEST(test_rate_rising);
    RUN_TEST(test_rate_falling);
    RUN_TEST(test_rate_open_loop_returns_nan);
    RUN_TEST(test_rate_zero_elapsed_returns_nan);
    RUN_TEST(test_rate_accumulated_elapsed);
    RUN_TEST(test_rate_nan_after_history_invalidation);
    RUN_TEST(test_rate_nan_input_propagates);
    RUN_TEST(test_rate_both_invalid_returns_nan);
    RUN_TEST(test_rate_zero_level_is_valid);
    RUN_TEST(test_adaptive_sleep_stable_stretches);
    RUN_TEST(test_adaptive_sleep_slow_drift);
    RUN_TEST(test_adaptive_sleep_normal);
    RUN_TEST(test_adaptive_sleep_rapid);
    RUN_TEST(test_adaptive_sleep_very_rapid);
    RUN_TEST(test_adaptive_sleep_sign_independent);
    RUN_TEST(test_adaptive_sleep_clamps_to_max);
    RUN_TEST(test_adaptive_sleep_clamps_to_min);
    RUN_TEST(test_adaptive_sleep_boundary_2);
    RUN_TEST(test_adaptive_sleep_boundary_5);
    RUN_TEST(test_adaptive_sleep_boundary_10);
    RUN_TEST(test_adaptive_sleep_boundary_20);
    RUN_TEST(test_adaptive_sleep_fast_band_clamps_to_min);
    RUN_TEST(test_adaptive_sleep_slow_band_clamps_to_max);
    RUN_TEST(test_adaptive_sleep_fast_band_exact_half);
    RUN_TEST(test_adaptive_sleep_boundary_just_below_2);
    RUN_TEST(test_adaptive_sleep_boundary_just_below_20);
    RUN_TEST(test_battery_state_read_failure_is_invalid);
    RUN_TEST(test_battery_state_near_zero_is_invalid_not_low);
    RUN_TEST(test_battery_state_low_band);
    RUN_TEST(test_battery_state_ok);
    RUN_TEST(test_battery_state_implausibly_high_is_invalid);
    RUN_TEST(test_gauge_reading_valid_accepts_plausible);
    RUN_TEST(test_gauge_reading_valid_rejects_unconverted_and_failed);
    RUN_TEST(test_gauge_reading_valid_rejects_bad_soc_or_voltage);
    RUN_TEST(test_backoff_below_threshold_keeps_normal);
    RUN_TEST(test_backoff_at_and_above_threshold);
    RUN_TEST(test_backoff_never_shortens);
    RUN_TEST(test_backoff_threshold_zero_disables);
    RUN_TEST(test_ota_parse_single_block);
    RUN_TEST(test_ota_parse_any_block_size);
    RUN_TEST(test_ota_parse_first_image_byte_is_esp_magic);
    RUN_TEST(test_ota_parse_optional_header_fields);
    RUN_TEST(test_ota_parse_skips_other_elements);
    RUN_TEST(test_ota_parse_unknown_file_size);
    RUN_TEST(test_ota_parse_rejects_bad_file_identifier);
    RUN_TEST(test_ota_parse_rejects_bad_header_length);
    RUN_TEST(test_ota_parse_truncated_is_incomplete);
    RUN_TEST(test_ota_parse_rejects_data_past_file_size);
    RUN_TEST(test_ota_parse_rejects_element_past_file_end);
    RUN_TEST(test_ota_parse_rejects_duplicate_image);
    RUN_TEST(test_ota_parse_no_image_is_incomplete);
    RUN_TEST(test_ota_parse_sink_failure_aborts);
    return UNITY_END();
}

#ifdef HOST_BUILD
int main(void) { return run_tests(); }
#else
void app_main(void) { run_tests(); }
#endif
