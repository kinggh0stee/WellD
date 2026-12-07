const test = require('node:test');
const assert = require('node:assert/strict');

const {
    convertLevel,
    convertBattery,
    convertRate,
    convertFails,
    convertLqi,
    convertSolar,
    convertSoc,
    convertAnalogInput,
    GAUGE_SOC_FRESH_MS,
    DEFAULT_BATTERY_FULL_MV,
    DEFAULT_BATTERY_EMPTY_MV,
} = require('../lib/welld_convert');

/* convertLevel ------------------------------------------------------------ */

test('water level rounds to 2 decimal places', () => {
    assert.equal(convertLevel(1.23456), 1.23);
    assert.equal(convertLevel(0), 0);
});

test('water level negative → null (open-loop transducer)', () => {
    assert.equal(convertLevel(-1), null);
    assert.equal(convertLevel(-0.0001), null);
});

test('convertLevel returns undefined for null/NaN/Infinity', () => {
    assert.equal(convertLevel(null), undefined);
    assert.equal(convertLevel(NaN), undefined);
    assert.equal(convertLevel(Infinity), undefined);
});

/* convertBattery ---------------------------------------------------------- */

test('battery percentage uses defaults when options omitted', () => {
    /* 3.7 V with default 3.2 V empty / 4.2 V full → 50 % */
    const out = convertBattery(3.7);
    assert.equal(out.battery_voltage, 3.7);
    assert.equal(out.battery, 50);
});

test('battery percentage clamps to 0 below empty threshold', () => {
    const out = convertBattery(2.7);
    assert.equal(out.battery, 0);
});

test('battery percentage clamps to 100 above full threshold', () => {
    const out = convertBattery(4.5);
    assert.equal(out.battery, 100);
});

test('battery percentage honours custom full/empty options', () => {
    /* Custom conservative range: empty 3.2 V, full 4.0 V → 3.6 V → 50 % */
    const out = convertBattery(3.6, {battery_full_mv: 4000, battery_empty_mv: 3200});
    assert.equal(out.battery, 50);
});

test('battery percentage rounds to nearest integer', () => {
    /* With the defaults (1000 mV span, voltage rounded to 10 mV) every
       percentage is already whole, so use a 1200 mV span: 3.61 V with
       3.0 V empty / 4.2 V full → 0.61/1.2*100 = 50.833…% → rounds to 51 */
    const out = convertBattery(3.61, {battery_full_mv: 4200, battery_empty_mv: 3000});
    assert.equal(out.battery, 51);
});

test('battery defaults match the firmware Kconfig defaults', () => {
    /* If these drift, the JS converter will silently misreport %.
       Firmware >= 1.2.1 (1S board): 4200 / 3200 mV — see
       CONFIG_WELLD_BATT_FULL_MV / CONFIG_WELLD_BATT_EMPTY_MV. */
    assert.equal(DEFAULT_BATTERY_FULL_MV, 4200);
    assert.equal(DEFAULT_BATTERY_EMPTY_MV, 3200);
});

test('equal thresholds: voltage still reported, percentage omitted (no division by zero)', () => {
    /* The voltage reading is valid even when the % is incomputable. */
    assert.deepEqual(convertBattery(3.6, {battery_full_mv: 3600, battery_empty_mv: 3600}),
        {battery_voltage: 3.6});
});

test('inverted thresholds (full < empty): voltage still reported, percentage omitted', () => {
    assert.deepEqual(convertBattery(3.6, {battery_full_mv: 3000, battery_empty_mv: 4200}),
        {battery_voltage: 3.6});
});

test('battery options arriving as strings (YAML config) are coerced', () => {
    const out = convertBattery(3.6, {battery_full_mv: '4000', battery_empty_mv: '3200'});
    assert.equal(out.battery, 50);
});

test('non-finite battery options fall back to defaults instead of publishing NaN', () => {
    const out = convertBattery(3.7, {battery_full_mv: NaN, battery_empty_mv: 'garbage'});
    assert.equal(out.battery, 50);
    assert.ok(Number.isFinite(out.battery));
});

test('a single provided battery option combines with the other default', () => {
    /* full 4000 (custom), empty 3200 (default) → 3.6 V = 50 % */
    const out = convertBattery(3.6, {battery_full_mv: 4000});
    assert.equal(out.battery, 50);
});

test('convertBattery returns undefined for null/NaN/Infinity', () => {
    assert.equal(convertBattery(null), undefined);
    assert.equal(convertBattery(NaN), undefined);
    assert.equal(convertBattery(Infinity), undefined);
});

test('negative battery (firmware "unknown" sentinel) → voltage and % both null', () => {
    /* -1 = read failed or implausible: the firmware's low-battery guard is
       blind, so HA must show the battery unavailable — not a stale value,
       and not 0 % (which the percentage clamp would otherwise produce). */
    assert.deepEqual(convertBattery(-1), {battery_voltage: null, battery: null});
    assert.deepEqual(convertBattery(-0.01, {battery_full_mv: 4200, battery_empty_mv: 3200}),
        {battery_voltage: null, battery: null});
});

test('18650 battery at full charge (4200 mV) reports 100 %', () => {
    const out = convertBattery(4.2);
    assert.equal(out.battery_voltage, 4.2);
    assert.equal(out.battery, 100);
});

test('18650 battery at midpoint (3700 mV) reports 50 %', () => {
    /* (3700 - 3200) / (4200 - 3200) * 100 = 50 % */
    const out = convertBattery(3.7);
    assert.equal(out.battery_voltage, 3.7);
    assert.equal(out.battery, 50);
});

test('18650 battery at the empty threshold (3200 mV) reports 0 %', () => {
    const out = convertBattery(3.2);
    assert.equal(out.battery_voltage, 3.2);
    assert.equal(out.battery, 0);
});

test('18650 battery below the empty threshold (3000 mV) clamps to 0 %', () => {
    /* The firmware stops reporting at/below 3.2 V, but a stored backlog
       or an older image may still send lower readings. */
    const out = convertBattery(3.0);
    assert.equal(out.battery_voltage, 3);
    assert.equal(out.battery, 0);
});

/* convertAnalogInput ------------------------------------------------------ */

test('endpoint 1 dispatches to water level', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 1},
        data: {presentValue: 2.5},
    });
    assert.deepEqual(result, {water_level: 2.5});
});

test('endpoint 1 with negative present value reports null', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 1},
        data: {presentValue: -1},
    });
    assert.deepEqual(result, {water_level: null});
});

test('endpoint 9 dispatches to the second water level', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 9},
        data: {presentValue: 4.257},
    });
    assert.deepEqual(result, {water_level_2: 4.26});
});

test('endpoint 9 with negative present value reports null', () => {
    /* -1 = open loop or failed read, -2 = short: both unavailable */
    for (const pv of [-1, -2]) {
        const result = convertAnalogInput({
            endpoint: {ID: 9},
            data: {presentValue: pv},
        });
        assert.deepEqual(result, {water_level_2: null});
    }
});

test('endpoint 9 with a malformed present value publishes nothing', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 9},
        data: {presentValue: 'abc'},
    });
    assert.equal(result, undefined);
});

test('endpoint 2 dispatches to battery converter', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 2},
        data: {presentValue: 3.7},
    });
    assert.equal(result.battery_voltage, 3.7);
    assert.equal(result.battery, 50);
});

/* convertRate ------------------------------------------------------------- */

test('water level rate rounds to 1 decimal', () => {
    assert.equal(convertRate(12.345), 12.3);
    assert.equal(convertRate(-12.345), -12.3);
    assert.equal(convertRate(0), 0);
});

test('convertRate returns undefined for null/NaN/Infinity', () => {
    assert.equal(convertRate(null), undefined);
    assert.equal(convertRate(NaN), undefined);
    assert.equal(convertRate(Infinity), undefined);
});

test('endpoint 4 dispatches to rate converter', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 4},
        data: {presentValue: 25.0},
    });
    assert.deepEqual(result, {water_level_rate: 25.0});
});

test('endpoint 4 with falling rate reports negative', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 4},
        data: {presentValue: -42.5},
    });
    assert.deepEqual(result, {water_level_rate: -42.5});
});

test('missing presentValue returns undefined', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 1},
        data: {},
    });
    assert.equal(result, undefined);
});

test('unknown endpoint returns undefined', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 99},
        data: {presentValue: 1.0},
    });
    assert.equal(result, undefined);
});

test('endpoint 3 (temperature cluster) is not handled by convertAnalogInput', () => {
    /* EP3 uses ZCL cluster 0x0402 decoded by Z2M itself, not a custom AnalogInput path.
     * convertAnalogInput must leave it alone and return undefined. */
    const result = convertAnalogInput({
        endpoint: {ID: 3},
        data: {presentValue: 25.0},
    });
    assert.equal(result, undefined);
});

/* convertFails ------------------------------------------------------------- */

test('convertFails truncates float to integer', () => {
    assert.equal(convertFails(3.9), 3);
    assert.equal(convertFails(0.0), 0);
});

test('convertFails clamps to [0, 255]', () => {
    assert.equal(convertFails(-1), 0);
    assert.equal(convertFails(300), 255);
});

test('convertFails returns undefined for null/NaN/Infinity', () => {
    assert.equal(convertFails(null), undefined);
    assert.equal(convertFails(NaN), undefined);
    assert.equal(convertFails(Infinity), undefined);
});

test('endpoint 5 dispatches to failure counter', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 5},
        data: {presentValue: 3.0},
    });
    assert.deepEqual(result, {zb_fails: 3});
});

test('endpoint 5 with zero failures reports 0', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 5},
        data: {presentValue: 0.0},
    });
    assert.deepEqual(result, {zb_fails: 0});
});

/* convertLqi --------------------------------------------------------------- */

test('convertLqi rounds float to integer', () => {
    assert.equal(convertLqi(200.7), 201);
    assert.equal(convertLqi(1.0), 1);
});

test('convertLqi clamps to [1, 255]; 0 and below-zero are unknown', () => {
    assert.equal(convertLqi(300), 255);
    /* 0 = "unknown / not measured" (current firmware stub) — never published,
       so HA cannot show a permanent dead-link sensor. Negative clamps to 0
       and is likewise suppressed. */
    assert.equal(convertLqi(0.0), undefined);
    assert.equal(convertLqi(-10), undefined);
    assert.equal(convertLqi(0.4), undefined);
});

test('endpoint 6 with stub zero LQI is not published', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 6},
        data: {presentValue: 0.0},
    });
    assert.equal(result, undefined);
});

test('endpoint 6 dispatches to device-side LQI', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 6},
        data: {presentValue: 200.0},
    });
    assert.deepEqual(result, {device_lqi: 200});
});

test('endpoint 6 must not publish under the linkquality key (Z2M shadows it)', () => {
    /* Zigbee2MQTT overwrites `linkquality` on every message with the
       coordinator-side radio LQI, so the device-side value would be
       permanently shadowed if published under that key. */
    const result = convertAnalogInput({
        endpoint: {ID: 6},
        data: {presentValue: 180.0},
    });
    assert.ok(!('linkquality' in result));
    assert.equal(result.device_lqi, 180);
});

/* convertSolar ------------------------------------------------------------- */

test('convertSolar returns boolean', () => {
    assert.equal(convertSolar(1.0), true);
    assert.equal(convertSolar(0.0), false);
    assert.equal(convertSolar(0.5), true);
    assert.equal(convertSolar(0.4), false);
    assert.equal(convertSolar(-1.0), false);
});

test('endpoint 7 dispatches to solar charging', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 7},
        data: {presentValue: 1.0},
    });
    assert.deepEqual(result, {solar_charging: true});
});

test('endpoint 7 with zero reports solar_charging false', () => {
    const result = convertAnalogInput({
        endpoint: {ID: 7},
        data: {presentValue: 0.0},
    });
    assert.deepEqual(result, {solar_charging: false});
});

/* convertSoc / endpoint 8 (MAX17048 state of charge) ---------------------- */

test('convertSoc rounds to an integer percentage and clamps to 100', () => {
    assert.equal(convertSoc(57.4), 57);
    assert.equal(convertSoc(57.5), 58);
    assert.equal(convertSoc(0), 0);
    assert.equal(convertSoc(100), 100);
    assert.equal(convertSoc(100.9), 100);
});

test('convertSoc: negative (firmware "unknown") and non-finite are not published', () => {
    assert.equal(convertSoc(-1), undefined);
    assert.equal(convertSoc(-0.01), undefined);
    assert.equal(convertSoc(NaN), undefined);
    assert.equal(convertSoc(Infinity), undefined);
    assert.equal(convertSoc(null), undefined);
});

test('endpoint 8 dispatches to battery (state of charge)', () => {
    const result = convertAnalogInput({endpoint: {ID: 8}, data: {presentValue: 81.3}});
    assert.deepEqual(result, {battery: 81});
});

test('endpoint 8 unknown (-1) publishes nothing', () => {
    const result = convertAnalogInput({endpoint: {ID: 8}, data: {presentValue: -1}});
    assert.equal(result, undefined);
});

/* Battery source arbitration: gauge SoC (EP8) vs voltage-derived % (EP2) --- */

function wake(socSeen, deviceKey, now, socPv, voltPv) {
    /* The firmware sends EP8 then EP2 back to back each wakeup. */
    return [
        convertAnalogInput({endpoint: {ID: 8}, data: {presentValue: socPv}, socSeen, deviceKey, now}),
        convertAnalogInput({endpoint: {ID: 2}, data: {presentValue: voltPv}, socSeen, deviceKey, now: now + 40}),
    ];
}

test('gauge SoC wins: the EP2 that follows publishes the voltage alone', () => {
    const socSeen = new Map();
    const [soc, volt] = wake(socSeen, '0xA', 1000000, 62.0, 3.70);
    assert.deepEqual(soc, {battery: 62});
    /* Not the linear 50 % from 3.70 V — battery is published once per wakeup. */
    assert.deepEqual(volt, {battery_voltage: 3.7});
});

test('no gauge (EP8 = -1): EP2 publishes the voltage-derived percentage', () => {
    const socSeen = new Map();
    const [soc, volt] = wake(socSeen, '0xA', 1000000, -1, 3.70);
    assert.equal(soc, undefined);
    assert.deepEqual(volt, {battery_voltage: 3.7, battery: 50});
});

test('a gauge that drops out mid-life falls back to the voltage-derived percentage', () => {
    const socSeen = new Map();
    wake(socSeen, '0xA', 1000000, 62.0, 3.70);
    /* next wakeup, gauge read failed: firmware sends EP8 = -1 */
    const [soc, volt] = wake(socSeen, '0xA', 1000000 + 300000, -1, 3.69);
    assert.equal(soc, undefined);
    assert.equal(volt.battery, 49);
});

test('older firmware without EP8 keeps the voltage-derived percentage', () => {
    const socSeen = new Map();
    const result = convertAnalogInput({endpoint: {ID: 2}, data: {presentValue: 3.70}, socSeen, deviceKey: '0xA', now: 5});
    assert.deepEqual(result, {battery_voltage: 3.7, battery: 50});
});

test('a stale SoC (previous wakeup) does not suppress the voltage-derived percentage', () => {
    const socSeen = new Map();
    convertAnalogInput({endpoint: {ID: 8}, data: {presentValue: 62}, socSeen, deviceKey: '0xA', now: 0});
    const result = convertAnalogInput({endpoint: {ID: 2}, data: {presentValue: 3.70}, socSeen, deviceKey: '0xA',
        now: GAUGE_SOC_FRESH_MS});
    assert.equal(result.battery, 50);
});

test('the arbitration is per device', () => {
    const socSeen = new Map();
    convertAnalogInput({endpoint: {ID: 8}, data: {presentValue: 62}, socSeen, deviceKey: '0xA', now: 0});
    const other = convertAnalogInput({endpoint: {ID: 2}, data: {presentValue: 3.70}, socSeen, deviceKey: '0xB', now: 10});
    assert.equal(other.battery, 50);
});

test('battery unknown on EP2 is still published as null after a fresh SoC', () => {
    const socSeen = new Map();
    const [, volt] = wake(socSeen, '0xA', 1000, 62.0, -1);
    assert.deepEqual(volt, {battery_voltage: null, battery: null});
});

test('without a socSeen map (unit callers) EP2 behaves as before', () => {
    convertAnalogInput({endpoint: {ID: 8}, data: {presentValue: 62}});
    const result = convertAnalogInput({endpoint: {ID: 2}, data: {presentValue: 3.70}});
    assert.deepEqual(result, {battery_voltage: 3.7, battery: 50});
});

/* Malformed message shapes — must never throw ----------------------------- */

test('non-numeric presentValue types are rejected without throwing', () => {
    /* The global isFinite() coerces ("2.5", true, "" all pass it); a naive
       implementation then throws in .toFixed(). Guard against regressions. */
    for (const bad of ['2.5', '', true, false, {}, [], [1]]) {
        assert.equal(convertLevel(bad), undefined);
        assert.equal(convertBattery(bad), undefined);
        assert.equal(convertRate(bad), undefined);
        assert.equal(convertFails(bad), undefined);
        assert.equal(convertLqi(bad), undefined);
        assert.equal(convertSolar(bad), undefined);
        assert.equal(convertSoc(bad), undefined);
    }
});

test('convertAnalogInput tolerates malformed message shapes', () => {
    assert.equal(convertAnalogInput(undefined), undefined);
    assert.equal(convertAnalogInput(null), undefined);
    assert.equal(convertAnalogInput({}), undefined);
    assert.equal(convertAnalogInput({data: null}), undefined);
    assert.equal(convertAnalogInput({endpoint: {ID: 1}}), undefined);
    /* presentValue present but endpoint missing / malformed */
    assert.equal(convertAnalogInput({data: {presentValue: 1.0}}), undefined);
    assert.equal(convertAnalogInput({endpoint: {}, data: {presentValue: 1.0}}), undefined);
    assert.equal(convertAnalogInput({endpoint: null, data: {presentValue: 1.0}}), undefined);
});

test('convertAnalogInput rejects string presentValue without throwing', () => {
    assert.equal(convertAnalogInput({endpoint: {ID: 1}, data: {presentValue: '2.5'}}), undefined);
    assert.equal(convertAnalogInput({endpoint: {ID: 2}, data: {presentValue: '7.2'}}), undefined);
});

test('endpoint ID as string does not dispatch (strict endpoint matching)', () => {
    const result = convertAnalogInput({
        endpoint: {ID: '1'},
        data: {presentValue: 2.5},
    });
    assert.equal(result, undefined);
});

/* Store-and-forward burst -------------------------------------------------- */

test('store-and-forward burst: sequential EP1 reports convert independently', () => {
    /* After a send failure the firmware burst-reports up to 8 buffered
       readings, oldest first, as separate attribute reports on the same EP.
       Each report must convert on its own, including a -1 open-loop reading
       buffered mid-outage. */
    const burst = [3.10, 3.05, -1.0, 2.95];
    const results = burst.map((presentValue) => convertAnalogInput({
        endpoint: {ID: 1},
        data: {presentValue},
    }));
    assert.deepEqual(results, [
        {water_level: 3.1},
        {water_level: 3.05},
        {water_level: null},
        {water_level: 2.95},
    ]);
});

test('store-and-forward burst: mixed-endpoint reports stay isolated', () => {
    /* A full wakeup report is one frame per EP; converting them in sequence
       must not leak state between endpoints. */
    const frames = [
        {endpoint: {ID: 1}, data: {presentValue: 2.5}},
        {endpoint: {ID: 2}, data: {presentValue: 3.7}},
        {endpoint: {ID: 4}, data: {presentValue: -3.2}},
        {endpoint: {ID: 5}, data: {presentValue: 1.0}},
        {endpoint: {ID: 6}, data: {presentValue: 180.0}},
        {endpoint: {ID: 7}, data: {presentValue: 0.0}},
        {endpoint: {ID: 8}, data: {presentValue: 49.6}},
    ];
    const results = frames.map(convertAnalogInput);
    assert.deepEqual(results, [
        {water_level: 2.5},
        {battery_voltage: 3.7, battery: 50},
        {water_level_rate: -3.2},
        {zb_fails: 1},
        {device_lqi: 180},
        {solar_charging: false},
        {battery: 50},
    ]);
});
