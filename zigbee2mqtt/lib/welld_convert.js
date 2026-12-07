/* Pure conversion helpers used by welld.js. Kept dependency-free so they can
   be unit-tested with `node --test` without installing zigbee-herdsman. */

const DEFAULT_BATTERY_FULL_MV  = 4200;   /* 1S 18650 */
const DEFAULT_BATTERY_EMPTY_MV = 3200;   /* keeps the LDO-fed 3.3 V rail ≈3.0 V under TX */

/* How long a fuel-gauge state of charge (EP8) stays "fresh" for the EP2
   report that follows it in the same wakeup. The firmware queues EP8 and
   EP2 back to back, milliseconds apart (seconds with MAC/APS retries); 10 s
   covers that while staying well below the shortest wakeup-to-wakeup
   interval (CONFIG_WELLD_SLEEP_* minimum 30 s plus the active time), so an
   earlier wakeup's SoC can never suppress this wakeup's voltage-derived
   percentage. */
const GAUGE_SOC_FRESH_MS = 10000;

/* ZCL AnalogInput presentValue must decode to a plain finite number. Anything
   else (strings, booleans, NaN, ±Infinity, missing) is a malformed report —
   reject it instead of letting `.toFixed()` throw inside the fromZigbee
   handler. Note the global `isFinite()` is NOT safe here: it coerces
   (isFinite("2.5") === true), so use Number.isFinite on the raw value. */
function finitePresentValue(presentValue) {
    if (typeof presentValue !== 'number' || !Number.isFinite(presentValue)) return undefined;
    return presentValue;
}

/* Device options may arrive from YAML as strings ("4200"); coerce, and fall
   back to the default for anything missing or non-finite. */
function optionMv(value, fallback) {
    const n = Number(value);
    return Number.isFinite(n) ? n : fallback;
}

/* Endpoints 1 and 9: water level in metres (EP9 = the second 4-20 mA input,
   J5, firmware >= 1.4.0 built with CONFIG_WELLD_LOOP2_ENABLED). Negative
   present_value means no reading (open loop, short or failed read) — surface
   this to HA as null so the entity goes unavailable rather than reading
   "0 m". */
function convertLevel(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    if (value < 0) return null;
    return parseFloat(value.toFixed(2));
}

/* Endpoint 2: battery voltage + percentage. Percentage is linear between the
   user-configured full/empty thresholds and clamped to [0, 100]. A
   misconfigured threshold pair (full <= empty) makes the percentage
   incomputable, but the voltage reading is still valid — report it alone.
   A negative present_value is the firmware's "battery unknown" sentinel (read
   failed or implausible — its low-battery guard is blind): publish both as
   null so HA shows them unavailable instead of a stale or 0 % value. */
function convertBattery(presentValue, options = {}) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    if (value < 0) return {battery_voltage: null, battery: null};
    const voltage = parseFloat(value.toFixed(2));
    const fullMv  = optionMv(options.battery_full_mv,  DEFAULT_BATTERY_FULL_MV);
    const emptyMv = optionMv(options.battery_empty_mv, DEFAULT_BATTERY_EMPTY_MV);
    if (fullMv <= emptyMv) return {battery_voltage: voltage};
    const pct = Math.min(100, Math.max(0,
        Math.round((voltage * 1000 - emptyMv) / (fullMv - emptyMv) * 100)));
    return {battery_voltage: voltage, battery: pct};
}

/* Endpoint 4: water-level rate of change in cm/hour, signed. Positive =
   level rising (well recovering), negative = level falling (draw-down).
   Rounded to one decimal for readability. */
function convertRate(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    return parseFloat(value.toFixed(1));
}

/* Endpoint 5: Zigbee failure counter (0–255 float). Truncated to integer. */
function convertFails(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    return Math.min(255, Math.max(0, Math.floor(value)));
}

/* Endpoint 6: device-side Link Quality (LQI), 1–255 integer — the device's
   own view of its link, reported as an AnalogInput attribute. Published as
   `device_lqi`, NOT `linkquality`: Zigbee2MQTT overwrites `linkquality` on
   every message with the coordinator-side radio LQI, so publishing under
   that key would be permanently shadowed.

   0 means "unknown / not measured" and is NOT published: the firmware sends
   0 when no parent entry is found in its neighbor table (and firmware
   <= 1.0.2 always sent 0), and a genuine LQI of 0 cannot coexist with a
   successfully delivered report frame. Skipping 0 keeps HA from showing a
   permanent dead-link sensor; real values 1-255 flow through unchanged. */
function convertLqi(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    const lqi = Math.min(255, Math.max(0, Math.round(value)));
    if (lqi === 0) return undefined;
    return lqi;
}

/* Endpoint 7: Solar charging state, 0/1 boolean. */
function convertSolar(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    return value >= 0.5;
}

/* Endpoint 10: contact on the spare terminal J7 (firmware >= 1.5.0 built with
   CONFIG_WELLD_SPARE_INPUT_ENABLED), 0/1 → boolean, true = active. */
function convertSpare(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined) return undefined;
    return value >= 0.5;
}

/* Endpoint 8: battery state of charge (%) from the MAX17048 fuel gauge
   (firmware >= 1.3.0). Negative = unknown (no gauge fitted, or no valid gauge
   reading this wakeup) and is not published — the EP2 voltage-derived
   percentage stands instead. Rounded to an integer and clamped to 0–100. */
function convertSoc(presentValue) {
    const value = finitePresentValue(presentValue);
    if (value === undefined || value < 0) return undefined;
    return Math.min(100, Math.max(0, Math.round(value)));
}

/* `battery` source arbitration. A device with a working fuel gauge reports
   EP8 (state of charge) immediately before EP2 (voltage) every wakeup; the
   gauge's percentage wins and EP2 then publishes the voltage alone, so
   `battery` is published once per wakeup instead of flipping between the
   two estimates. Without a fresh SoC — older firmware, no gauge, or EP8 = -1
   — EP2 publishes its voltage-derived percentage as before. `socSeen` is a
   Map owned by the caller (one per converter instance, keyed by device). */
function gaugeSocFresh(socSeen, deviceKey, now) {
    if (!socSeen || deviceKey === undefined) return false;
    const t = socSeen.get(deviceKey);
    return typeof t === 'number' && now - t >= 0 && now - t < GAUGE_SOC_FRESH_MS;
}

/* Mirrors the inline `convert` function in welld.js. Returns undefined when
   the message has no presentValue (early return) or the endpoint is unknown.
   Optional fields for the battery arbitration above: msg.socSeen (Map),
   msg.deviceKey (e.g. the IEEE address) and msg.now (ms, default Date.now()). */
function convertAnalogInput(msg) {
    if (!msg || !msg.data || !Object.prototype.hasOwnProperty.call(msg.data, 'presentValue')) {
        return undefined;
    }
    const ep = msg.endpoint && msg.endpoint.ID;
    if (ep === 1) {
        const level = convertLevel(msg.data.presentValue);
        if (level === undefined) return undefined;
        return {water_level: level};
    }
    if (ep === 9) {
        const level = convertLevel(msg.data.presentValue);
        if (level === undefined) return undefined;
        return {water_level_2: level};
    }
    const now = typeof msg.now === 'number' ? msg.now : Date.now();
    if (ep === 2) {
        const out = convertBattery(msg.data.presentValue, msg.options || {});
        if (out && typeof out.battery === 'number' && gaugeSocFresh(msg.socSeen, msg.deviceKey, now)) {
            delete out.battery;
        }
        return out;
    }
    if (ep === 4) {
        const rate = convertRate(msg.data.presentValue);
        if (rate === undefined) return undefined;
        return {water_level_rate: rate};
    }
    if (ep === 5) {
        const fails = convertFails(msg.data.presentValue);
        if (fails === undefined) return undefined;
        return {zb_fails: fails};
    }
    if (ep === 6) {
        const lqi = convertLqi(msg.data.presentValue);
        if (lqi === undefined) return undefined;
        return {device_lqi: lqi};
    }
    if (ep === 7) {
        const solar = convertSolar(msg.data.presentValue);
        if (solar === undefined) return undefined;
        return {solar_charging: solar};
    }
    if (ep === 10) {
        const spare = convertSpare(msg.data.presentValue);
        if (spare === undefined) return undefined;
        return {spare_input: spare};
    }
    if (ep === 8) {
        const soc = convertSoc(msg.data.presentValue);
        if (soc === undefined) {
            if (msg.socSeen && msg.deviceKey !== undefined) msg.socSeen.delete(msg.deviceKey);
            return undefined;
        }
        if (msg.socSeen && msg.deviceKey !== undefined) msg.socSeen.set(msg.deviceKey, now);
        return {battery: soc};
    }
    return undefined;
}

/* Settings over Zigbee (firmware >= 1.5.0) ----------------------------------
   Writable attributes of the device's cluster 0xFC10 on endpoint 1; the
   attribute ID matches welld_setting_t in the firmware's welld_core.h and the
   ranges its Kconfig ranges. The device reports the values in effect every
   wakeup. A write only reaches a sleeping device while it is awake, so
   welld.js keeps a requested value pending and sends it when the device's
   next report arrives; the device saves it and reports it from the next
   wakeup on, which settles the pending entry. */
const SETTINGS_CLUSTER_ID = 0xFC10;
const ZCL_UINT16 = 0x21;
const ZCL_INT16  = 0x29;

/* key → attribute ID, ZCL type, device range (device units) and unit scale
   (published value × scale = device value). */
const SETTINGS = {
    transducer_range:   {id: 0, type: ZCL_UINT16, min: 10,   max: 50000, scale: 100},  /* m → cm */
    level_offset:       {id: 1, type: ZCL_INT16,  min: -600, max: 600,   scale: 1},    /* cm */
    report_interval:    {id: 2, type: ZCL_UINT16, min: 30,   max: 3600,  scale: 1},    /* s */
    transducer_range_2: {id: 3, type: ZCL_UINT16, min: 10,   max: 50000, scale: 100},  /* m → cm */
    level_offset_2:     {id: 4, type: ZCL_INT16,  min: -600, max: 600,   scale: 1},    /* cm */
};
const SETTING_KEYS = Object.keys(SETTINGS);

/* After this long without the device confirming a sent value, send it again
   (one wakeup is at least 30 s; a cycle's reports arrive within seconds). */
const SETTING_RETRY_MS = 20000;
/* Give up on a setting the device refused this many times (e.g. loop 2's
   settings on a device built without loop 2). */
const SETTING_MAX_FAILS = 3;

/* Device value for a requested setting, or throws with a message for the
   user. Accepts numbers and numeric strings. */
function encodeSetting(key, value) {
    const def = SETTINGS[key];
    if (!def) throw new Error(`unknown setting '${key}'`);
    const n = typeof value === 'string' && value.trim() !== '' ? Number(value) : value;
    if (typeof n !== 'number' || !Number.isFinite(n)) {
        throw new Error(`${key} must be a number`);
    }
    const dev = Math.round(n * def.scale);
    if (dev < def.min || dev > def.max) {
        throw new Error(`${key} must be between ${def.min / def.scale} and ${def.max / def.scale}`);
    }
    return {id: def.id, type: def.type, value: dev};
}

/* Published value for a device value of setting `key`. */
function decodeSetting(key, deviceValue) {
    const def = SETTINGS[key];
    if (!def || typeof deviceValue !== 'number' || !Number.isFinite(deviceValue)) return undefined;
    return def.scale === 1 ? deviceValue : parseFloat((deviceValue / def.scale).toFixed(2));
}

/* A report (or read response) of cluster 0xFC10: herdsman names unknown
   attributes by their numeric ID, so data looks like {0: 600, 2: 300}. */
function convertSettingsReport(data) {
    if (!data || typeof data !== 'object') return undefined;
    const out = {};
    for (const key of SETTING_KEYS) {
        const id = SETTINGS[key].id;
        if (!Object.prototype.hasOwnProperty.call(data, id)) continue;
        const v = decodeSetting(key, data[id]);
        if (v !== undefined) out[key] = v;
    }
    return Object.keys(out).length ? out : undefined;
}

/* Pending writes, per device: pending is a Map owned by the caller
   (deviceKey → Map(key → entry)). */
function queueSetting(pending, deviceKey, key, value) {
    const enc = encodeSetting(key, value);
    if (!pending.has(deviceKey)) pending.set(deviceKey, new Map());
    pending.get(deviceKey).set(key, {...enc, state: 'pending', lastTry: -Infinity, fails: 0});
    return enc;
}

/* Settings to write now (the device just reported, so it is awake): every
   entry not yet written whose last attempt is older than SETTING_RETRY_MS.
   Marks them as being sent at `now`. */
function settingsToWrite(pending, deviceKey, now) {
    const forDevice = pending.get(deviceKey);
    if (!forDevice) return [];
    const out = [];
    for (const [key, e] of forDevice) {
        if (e.state === 'written' && now - e.lastTry < SETTING_RETRY_MS * 3) continue;
        if (now - e.lastTry < SETTING_RETRY_MS) continue;
        e.state = 'sending';
        e.lastTry = now;
        out.push({key, id: e.id, value: e.value, attr: {[e.id]: {value: e.value, type: e.type}}});
    }
    return out;
}

/* Outcome of one write: accepted (wait for the device to report it) or
   refused / timed out (retry next wakeup, up to SETTING_MAX_FAILS refusals).
   `value` is the device value that was sent: a result for a request that has
   since been replaced is ignored. Returns true when the entry was dropped. */
function settingWriteResult(pending, deviceKey, key, ok, value) {
    const forDevice = pending.get(deviceKey);
    const e = forDevice && forDevice.get(key);
    if (!e || (value !== undefined && e.value !== value)) return false;
    if (ok) {
        e.state = 'written';
        return false;
    }
    e.state = 'pending';
    e.fails += 1;
    if (e.fails >= SETTING_MAX_FAILS) {
        forDevice.delete(key);
        return true;
    }
    return false;
}

/* The device reported its settings: drop every pending entry it now uses. */
function settleSettings(pending, deviceKey, data) {
    const forDevice = pending.get(deviceKey);
    if (!forDevice || !data) return;
    for (const [key, e] of forDevice) {
        if (Object.prototype.hasOwnProperty.call(data, e.id) && data[e.id] === e.value) {
            forDevice.delete(key);
        }
    }
    if (forDevice.size === 0) pending.delete(deviceKey);
}

module.exports = {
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
};
