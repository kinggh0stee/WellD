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
    convertSpare,
    convertAnalogInput,
    GAUGE_SOC_FRESH_MS,
    DEFAULT_BATTERY_FULL_MV,
    DEFAULT_BATTERY_EMPTY_MV,
    SETTINGS,
    SETTING_KEYS,
    SETTINGS_CLUSTER_ID,
    SETTING_RETRY_MS,
    SETTING_MAX_FAILS,
    encodeSetting,
    decodeSetting,
    convertSettingsReport,
    queueSetting,
    settingsToWrite,
    settingWriteResult,
    settleSettings,
} = require('../lib/welld_convert');

/* Spare input J7 (EP10, firmware >= 1.5.0) -------------------------------- */

test('spare input: 1 = active, 0 = inactive', () => {
    assert.equal(convertSpare(1), true);
    assert.equal(convertSpare(0), false);
    assert.equal(convertSpare(NaN), undefined);
    assert.equal(convertSpare('1'), undefined);
    assert.deepEqual(convertAnalogInput({data: {presentValue: 1}, endpoint: {ID: 10}}), {spare_input: true});
    assert.deepEqual(convertAnalogInput({data: {presentValue: 0}, endpoint: {ID: 10}}), {spare_input: false});
    assert.equal(convertAnalogInput({data: {presentValue: 1}, endpoint: {ID: 11}}), undefined);
});

/* Settings over Zigbee (firmware >= 1.5.0) -------------------------------- */

test('settings cluster and attribute IDs match the firmware', () => {
    assert.equal(SETTINGS_CLUSTER_ID, 0xFC10);
    assert.deepEqual(SETTING_KEYS.map((k) => SETTINGS[k].id), [0, 1, 2, 3, 4]);
    assert.equal(SETTINGS.transducer_range.type, 0x21);   /* uint16 */
    assert.equal(SETTINGS.level_offset.type, 0x29);       /* int16 */
});

test('encodeSetting converts units and checks the firmware ranges', () => {
    assert.deepEqual(encodeSetting('transducer_range', 5), {id: 0, type: 0x21, value: 500});
    assert.deepEqual(encodeSetting('transducer_range', '2.5'), {id: 0, type: 0x21, value: 250});
    assert.deepEqual(encodeSetting('level_offset', -35), {id: 1, type: 0x29, value: -35});
    assert.deepEqual(encodeSetting('report_interval', 600), {id: 2, type: 0x21, value: 600});
    assert.equal(encodeSetting('transducer_range', 0.1).value, 10);
    assert.equal(encodeSetting('transducer_range', 500).value, 50000);
    assert.throws(() => encodeSetting('transducer_range', 0.05), /between 0.1 and 500/);
    assert.throws(() => encodeSetting('transducer_range', 501), /between/);
    assert.throws(() => encodeSetting('level_offset', 601), /between -600 and 600/);
    assert.throws(() => encodeSetting('report_interval', 29), /between 30 and 3600/);
    assert.throws(() => encodeSetting('report_interval', 'abc'), /must be a number/);
    assert.throws(() => encodeSetting('report_interval', null), /must be a number/);
    assert.throws(() => encodeSetting('nope', 1), /unknown setting/);
});

test('decodeSetting scales back to published units', () => {
    assert.equal(decodeSetting('transducer_range', 600), 6);
    assert.equal(decodeSetting('transducer_range_2', 1234), 12.34);
    assert.equal(decodeSetting('level_offset_2', -12), -12);
    assert.equal(decodeSetting('report_interval', NaN), undefined);
    assert.equal(decodeSetting('nope', 1), undefined);
});

test('settings report is keyed by attribute ID', () => {
    assert.deepEqual(convertSettingsReport({0: 600, 1: -20, 2: 300}),
        {transducer_range: 6, level_offset: -20, report_interval: 300});
    assert.deepEqual(convertSettingsReport({'3': 250, '4': 5}),
        {transducer_range_2: 2.5, level_offset_2: 5});
    assert.equal(convertSettingsReport({}), undefined);
    assert.equal(convertSettingsReport(null), undefined);
    assert.equal(convertSettingsReport({0: 'x'}), undefined);
});

test('a queued setting is written once per wakeup until the device reports it', () => {
    const pending = new Map();
    queueSetting(pending, 'dev', 'transducer_range', 4);
    const t0 = 1000000;
    const w = settingsToWrite(pending, 'dev', t0);
    assert.equal(w.length, 1);
    assert.deepEqual(w[0], {key: 'transducer_range', id: 0, value: 400, attr: {0: {value: 400, type: 0x21}}});
    /* further reports in the same wakeup do not send it again */
    assert.equal(settingsToWrite(pending, 'dev', t0 + 500).length, 0);
    settingWriteResult(pending, 'dev', 'transducer_range', true);
    /* accepted: not resent while the device catches up */
    assert.equal(settingsToWrite(pending, 'dev', t0 + SETTING_RETRY_MS + 1).length, 0);
    /* the settings report of the same wakeup still shows the old value */
    settleSettings(pending, 'dev', {0: 600});
    assert.equal(pending.get('dev').size, 1);
    /* next wakeup: the device uses the new value */
    settleSettings(pending, 'dev', {0: 400, 1: 0, 2: 300});
    assert.equal(pending.has('dev'), false);
});

test('an accepted setting the device never reports is sent again', () => {
    const pending = new Map();
    queueSetting(pending, 'dev', 'report_interval', 120);
    settingsToWrite(pending, 'dev', 0);
    settingWriteResult(pending, 'dev', 'report_interval', true);
    assert.equal(settingsToWrite(pending, 'dev', SETTING_RETRY_MS * 3 + 1).length, 1);
});

test('a refused setting is retried, then dropped', () => {
    const pending = new Map();
    queueSetting(pending, 'dev', 'level_offset_2', 10);
    let t = 0;
    for (let i = 1; i < SETTING_MAX_FAILS; i++) {
        assert.equal(settingsToWrite(pending, 'dev', t).length, 1);
        assert.equal(settingWriteResult(pending, 'dev', 'level_offset_2', false), false);
        t += SETTING_RETRY_MS + 1;
    }
    assert.equal(settingsToWrite(pending, 'dev', t).length, 1);
    assert.equal(settingWriteResult(pending, 'dev', 'level_offset_2', false), true);
    assert.equal(settingsToWrite(pending, 'dev', t + SETTING_RETRY_MS + 1).length, 0);
});

test('the result of a write that was superseded by a new request is ignored', () => {
    const pending = new Map();
    queueSetting(pending, 'dev', 'report_interval', 120);
    const [w] = settingsToWrite(pending, 'dev', 0);
    queueSetting(pending, 'dev', 'report_interval', 900);   /* while the first is in flight */
    settingWriteResult(pending, 'dev', 'report_interval', true, w.value);
    assert.equal(settingsToWrite(pending, 'dev', 1).length, 1);   /* 900 still goes out */
});

test('a new request replaces the pending one and devices stay separate', () => {
    const pending = new Map();
    queueSetting(pending, 'a', 'report_interval', 120);
    queueSetting(pending, 'a', 'report_interval', 900);
    queueSetting(pending, 'b', 'level_offset', -5);
    const wa = settingsToWrite(pending, 'a', 0);
    assert.equal(wa.length, 1);
    assert.equal(wa[0].attr[2].value, 900);
    assert.equal(settingsToWrite(pending, 'b', 0)[0].attr[1].value, -5);
    assert.deepEqual(settingsToWrite(pending, 'c', 0), []);
    assert.throws(() => queueSetting(pending, 'a', 'report_interval', 10), /between/);
    assert.equal(pending.get('a').get('report_interval').value, 900);
});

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
