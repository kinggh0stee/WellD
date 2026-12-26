/* Single source of truth for the sensor test suite. Pure-math tests are
 * shared between on-device (ESP-IDF Unity, app_main) and host (plain
 * CMake at test/host/, main + -DHOST_BUILD) builds. NVS round-trip
 * tests run on-device only — flash isn't available on the host. */

#include "unity.h"
#include "sensor.h"
#include "sdkconfig.h"   /* host: test/host/stub_sdkconfig */
#include <math.h>

#ifndef HOST_BUILD
#include "nvs_flash.h"
#endif

#ifdef HOST_BUILD
void setUp(void) {}
void tearDown(void) {}
#endif

/* All level cases assume default config: 100 Ω shunt, 6 m max depth.
 * At 100 Ω: I(µA) = V(mV) * 10, so 400 mV = 4 mA, 2000 mV = 20 mA. */

static void test_open_loop_zero(void)
{
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, sensor_level_from_mv(0));
}

static void test_open_loop_below_threshold(void)
{
    /* 349 mV → 3490 µA → below 3500 µA open-loop threshold */
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, sensor_level_from_mv(349));
}

static void test_open_loop_threshold_boundary(void)
{
    /* 350 mV → 3500 µA → exactly at threshold; code uses < 3500, so this is
     * treated as live (not open-loop). Falls in the 3.5–4 mA dead band: the
     * raw ratio is negative and gets clamped to 0 → 0 m. */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, sensor_level_from_mv(350));
}

static void test_dead_band_negative_ratio_clamped(void)
{
    /* 380 mV → 3.8 mA → ratio = (3800-4000)/16000 = -0.0125 → clamped to 0 */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, sensor_level_from_mv(380));
}

static void test_4ma_zero_m(void)
{
    /* 400 mV = 4 mA → 0 m */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, sensor_level_from_mv(400));
}

static void test_midscale(void)
{
    /* 1200 mV = 12 mA → 50 % of 6 m = 3 m */
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 3.0f, sensor_level_from_mv(1200));
}

static void test_full_scale(void)
{
    /* 2000 mV = 20 mA → 6 m */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.0f, sensor_level_from_mv(2000));
}

static void test_overcurrent_clamped(void)
{
    /* above 20 mA should clamp to max depth, not exceed it */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.0f, sensor_level_from_mv(2500));
}

/* Loop 2 has its own full-scale range (CONFIG_WELLD_SENSOR2_MAX_DEPTH_CM). */
static void test_range_scales_to_its_own_full_scale(void)
{
    /* 0-10 m transducer: 12 mA → 5 m, 20 mA → 10 m, 4 mA → 0 m */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 5.0f, sensor_level_from_mv_range(1200, 1000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, sensor_level_from_mv_range(2000, 1000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, sensor_level_from_mv_range(400, 1000));
    /* 0-1 m transducer, quarter scale (8 mA) */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.25f, sensor_level_from_mv_range(800, 100));
}

static void test_range_keeps_open_loop_and_clamp(void)
{
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, sensor_level_from_mv_range(0, 1000));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, sensor_level_from_mv_range(349, 1000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, sensor_level_from_mv_range(2500, 1000));
}

static void test_default_range_matches_loop_1(void)
{
    for (int mv = 0; mv <= 2600; mv += 50) {
        TEST_ASSERT_EQUAL_FLOAT(sensor_level_from_mv(mv),
                                sensor_level_from_mv_range(mv, CONFIG_WELLD_SENSOR_MAX_DEPTH_CM));
    }
}

static void test_battery_2x_divider(void)
{
    /* 1500 mV at the ADC * 2.00x = 3.00 V */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, sensor_battery_from_mv(1500, 200));
}

static void test_battery_3x_divider(void)
{
    /* 1100 mV at the ADC * 3.00x = 3.30 V (a 3:1 divider) */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.3f, sensor_battery_from_mv(1100, 300));
}

static void test_battery_zero_adc(void)
{
    /* 0 mV ADC reading (dead/disconnected battery) must return 0.0 V */
    TEST_ASSERT_EQUAL_FLOAT(0.0f, sensor_battery_from_mv(0, 200));
}

static void test_battery_no_divider(void)
{
    /* ratio_x100 = 100 means a 1:1 direct measurement (no resistor divider) */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.3f, sensor_battery_from_mv(3300, 100));
}

/* MAX17048 register conversions (datasheet Table 2) ---------------------- */

static void test_gauge_vcell_lsb(void)
{
    /* 78.125 uV per LSB: 46080 LSB = 3.600 V, 53760 LSB = 4.200 V */
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 3.6f, sensor_gauge_vcell_v(46080));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 4.2f, sensor_gauge_vcell_v(53760));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.000078125f, sensor_gauge_vcell_v(1));
    /* Before its first conversion after power-on the gauge reads 0 V. */
    TEST_ASSERT_EQUAL_FLOAT(0.0f, sensor_gauge_vcell_v(0));
    /* Full scale 0xFFFF = 5.12 V: no wrap. */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.12f, sensor_gauge_vcell_v(0xFFFF));
}

static void test_gauge_soc_lsb(void)
{
    /* Upper byte = whole percent, lower byte = 1/256 % */
    TEST_ASSERT_EQUAL_FLOAT(50.0f, sensor_gauge_soc_pct(0x3200));
    TEST_ASSERT_EQUAL_FLOAT(50.5f, sensor_gauge_soc_pct(0x3280));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, sensor_gauge_soc_pct(0x0000));
}

static void test_gauge_soc_clamped_to_100(void)
{
    /* ModelGauge can read a little over 100 % on a full cell. */
    TEST_ASSERT_EQUAL_FLOAT(100.0f, sensor_gauge_soc_pct(0x6400));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, sensor_gauge_soc_pct(0x6580));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, sensor_gauge_soc_pct(0xFFFF));
}

static void test_gauge_version(void)
{
    TEST_ASSERT_TRUE(sensor_gauge_version_ok(0x0011));
    TEST_ASSERT_TRUE(sensor_gauge_version_ok(0x0012));
    TEST_ASSERT_TRUE(sensor_gauge_version_ok(0x001F));
    /* An absent device reads 0x0000 or 0xFFFF; other parts at 0x36 differ. */
    TEST_ASSERT_FALSE(sensor_gauge_version_ok(0x0000));
    TEST_ASSERT_FALSE(sensor_gauge_version_ok(0xFFFF));
    TEST_ASSERT_FALSE(sensor_gauge_version_ok(0x0020));
    TEST_ASSERT_FALSE(sensor_gauge_version_ok(0x4011));
}

static void test_temp_in_range(void)
{
    TEST_ASSERT_TRUE(sensor_temp_in_range(25.0f));
    TEST_ASSERT_TRUE(sensor_temp_in_range(-55.0f));   /* lower bound inclusive */
    TEST_ASSERT_TRUE(sensor_temp_in_range(125.0f));   /* upper bound inclusive */
    TEST_ASSERT_FALSE(sensor_temp_in_range(-127.0f)); /* sensor not-found marker */
    TEST_ASSERT_FALSE(sensor_temp_in_range(125.1f));
    TEST_ASSERT_FALSE(sensor_temp_in_range(-55.1f));
}

/* Water-density correction. Oracle: tabulated density of air-free water
 * (kg/m3, ITS-90 tables) — independent of the formula under test:
 * 0 °C 999.8428, 4 °C 999.9750, 10 °C 999.7026, 20 °C 998.2067,
 * 30 °C 995.6511, 40 °C 992.2204. The exact correction for a reading taken
 * at T, on a metre scale that assumes water at Tref, is rho(Tref)/rho(T). */
static void test_temp_factor_unity_at_reference(void)
{
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(4.0f, 4));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(20.0f, 20));
}

static void test_temp_factor_matches_density_table(void)
{
    /* 4 °C reference = the conventional metre of water (1000 kg/m3). Water
     * away from 4 °C is less dense, presses less per metre and under-reads,
     * so the correction RAISES the level. Pre-1.2.1 firmware lowered it in
     * cold water (wrong sign, 20 °C reference). */
    TEST_ASSERT_FLOAT_WITHIN(2e-5f, 999.9750f / 999.7026f, sensor_temp_level_factor(10.0f, 4));
    TEST_ASSERT_FLOAT_WITHIN(2e-5f, 999.9750f / 998.2067f, sensor_temp_level_factor(20.0f, 4));
    TEST_ASSERT_FLOAT_WITHIN(2e-5f, 999.9750f / 995.6511f, sensor_temp_level_factor(30.0f, 4));
    TEST_ASSERT_FLOAT_WITHIN(2e-5f, 999.9750f / 992.2204f, sensor_temp_level_factor(40.0f, 4));
    /* density anomaly: 0 °C water is lighter than 4 °C water */
    TEST_ASSERT_FLOAT_WITHIN(2e-5f, 999.9750f / 999.8428f, sensor_temp_level_factor(0.0f, 4));
    TEST_ASSERT_TRUE(sensor_temp_level_factor(10.0f, 4) > 1.0f);
}

static void test_temp_factor_other_reference(void)
{
    /* A transducer calibrated in 20 °C water over-reads in colder, denser
     * water: factor < 1. */
    float f = sensor_temp_level_factor(10.0f, 20);
    TEST_ASSERT_TRUE(f < 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(2e-5f, 998.2067f / 999.7026f, f);
}

static void test_level_with_offset(void)
{
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.15f, sensor_level_with_offset(2.0f, 15));   /* 15 cm above the bottom */
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.5f, sensor_level_with_offset(2.0f, -50));   /* zero above the transducer */
    TEST_ASSERT_EQUAL_FLOAT(0.0f, sensor_level_with_offset(0.3f, -50));           /* clamped at 0 m */
    TEST_ASSERT_EQUAL_FLOAT(2.0f, sensor_level_with_offset(2.0f, 0));
}

static void test_density_correction_scales_the_column_not_the_offset(void)
{
    /* 30 °C water, 4 °C reference: the 3 m column is corrected (x1.00434),
     * the -150 cm offset is not — the old order scaled both. */
    float f = sensor_temp_level_factor(30.0f, 4);
    float level = sensor_level_with_offset(3.0f * f, -150);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 3.0f * f - 1.5f, level);
    /* the old order, ((3.0 - 1.5) * f), was off by |offset| * (f - 1) */
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.5f * (f - 1.0f), level - (3.0f - 1.5f) * f);
}

static void test_temp_factor_outside_range_is_skipped(void)
{
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(-0.5f, 4));   /* ice / probe in air */
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(40.5f, 4));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(NAN, 4));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(10.0f, 41));  /* bad reference */
    TEST_ASSERT_EQUAL_FLOAT(1.0f, sensor_temp_level_factor(10.0f, -1));
}

/* 1-Wire probe search: the loop in sensor_read_temperature() ------------------ */

typedef enum { STEP_FOUND, STEP_BAD_CRC, STEP_NO_MORE, STEP_ERROR } probe_step_t;

/* Runs the search loop against a bus that answers `script` and then repeats
 * its last answer for ever; returns the number of steps taken. */
static int probe_search_steps(const probe_step_t *script, int len)
{
    int steps = 0;
    probe_step_t step;
    do {
        step = script[steps < len ? steps : len - 1];
        steps++;
        if (steps > 1000) break;   /* a hang */
    } while (sensor_probe_search_continue(step == STEP_FOUND, step == STEP_BAD_CRC, steps));
    return steps;
}

static void test_probe_search_one_probe(void)
{
    const probe_step_t bus[] = { STEP_FOUND, STEP_NO_MORE };
    TEST_ASSERT_EQUAL_INT(2, probe_search_steps(bus, 2));
}

static void test_probe_search_no_probe(void)
{
    const probe_step_t bus[] = { STEP_NO_MORE };
    TEST_ASSERT_EQUAL_INT(1, probe_search_steps(bus, 1));
}

static void test_probe_search_retries_a_damaged_address(void)
{
    const probe_step_t bus[] = { STEP_BAD_CRC, STEP_FOUND, STEP_NO_MORE };
    TEST_ASSERT_EQUAL_INT(3, probe_search_steps(bus, 3));
}

static void test_probe_search_shorted_line_ends_at_once(void)
{
    /* Data line held low: every step fails with a timeout or an
     * invalid-state error, never with "no more devices". */
    const probe_step_t bus[] = { STEP_ERROR };
    TEST_ASSERT_EQUAL_INT(1, probe_search_steps(bus, 1));
}

static void test_probe_search_is_capped_on_a_noisy_line(void)
{
    const probe_step_t crc[]   = { STEP_BAD_CRC };
    const probe_step_t ghost[] = { STEP_FOUND };   /* all-zero addresses pass the CRC */
    TEST_ASSERT_EQUAL_INT(SENSOR_PROBE_SEARCH_MAX, probe_search_steps(crc, 1));
    TEST_ASSERT_EQUAL_INT(SENSOR_PROBE_SEARCH_MAX, probe_search_steps(ghost, 1));
}

#ifndef HOST_BUILD
/* NVS round-trip tests need real flash — on-device only. */

static void test_offset_round_trip(void)
{
    sensor_set_offset_cm(-42);
    sensor_offset_cache_reset();   /* force re-read from NVS */
    TEST_ASSERT_EQUAL_INT(-42, sensor_get_offset_cm());

    sensor_set_offset_cm(123);
    sensor_offset_cache_reset();
    TEST_ASSERT_EQUAL_INT(123, sensor_get_offset_cm());
}

static void test_offset_clamped_on_set(void)
{
    sensor_set_offset_cm(9999);
    sensor_offset_cache_reset();
    TEST_ASSERT_EQUAL_INT(600, sensor_get_offset_cm());

    sensor_set_offset_cm(-9999);
    sensor_offset_cache_reset();
    TEST_ASSERT_EQUAL_INT(-600, sensor_get_offset_cm());
}
#endif  /* !HOST_BUILD */

static int run_tests(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_open_loop_zero);
    RUN_TEST(test_open_loop_below_threshold);
    RUN_TEST(test_open_loop_threshold_boundary);
    RUN_TEST(test_dead_band_negative_ratio_clamped);
    RUN_TEST(test_4ma_zero_m);
    RUN_TEST(test_midscale);
    RUN_TEST(test_full_scale);
    RUN_TEST(test_overcurrent_clamped);
    RUN_TEST(test_range_scales_to_its_own_full_scale);
    RUN_TEST(test_range_keeps_open_loop_and_clamp);
    RUN_TEST(test_default_range_matches_loop_1);
    RUN_TEST(test_battery_2x_divider);
    RUN_TEST(test_battery_3x_divider);
    RUN_TEST(test_battery_zero_adc);
    RUN_TEST(test_battery_no_divider);
    RUN_TEST(test_gauge_vcell_lsb);
    RUN_TEST(test_gauge_soc_lsb);
    RUN_TEST(test_gauge_soc_clamped_to_100);
    RUN_TEST(test_gauge_version);
    RUN_TEST(test_temp_in_range);
    RUN_TEST(test_temp_factor_unity_at_reference);
    RUN_TEST(test_temp_factor_matches_density_table);
    RUN_TEST(test_temp_factor_other_reference);
    RUN_TEST(test_temp_factor_outside_range_is_skipped);
    RUN_TEST(test_level_with_offset);
    RUN_TEST(test_density_correction_scales_the_column_not_the_offset);
    RUN_TEST(test_probe_search_one_probe);
    RUN_TEST(test_probe_search_no_probe);
    RUN_TEST(test_probe_search_retries_a_damaged_address);
    RUN_TEST(test_probe_search_shorted_line_ends_at_once);
    RUN_TEST(test_probe_search_is_capped_on_a_noisy_line);

#ifndef HOST_BUILD
    RUN_TEST(test_offset_round_trip);
    RUN_TEST(test_offset_clamped_on_set);
#endif
    return UNITY_END();
}

#ifdef HOST_BUILD
int main(void) { return run_tests(); }
#else
void app_main(void)
{
    /* NVS is required for the offset round-trip tests. The other tests do
     * not depend on it but a single init keeps the test app simple. */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    run_tests();
}
#endif
