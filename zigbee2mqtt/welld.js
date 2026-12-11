const fz = require('zigbee-herdsman-converters/converters/fromZigbee');
const {numeric, binary, access: ea} = require('zigbee-herdsman-converters/lib/exposes');
const {
    convertAnalogInput,
    convertSettingsReport,
    queueSetting,
    settingsToWrite,
    settingWriteResult,
    settleSettings,
    SETTING_KEYS,
    SETTINGS_CLUSTER_ID,
} = require('./lib/welld_convert');

/* When each device last reported a valid fuel-gauge state of charge (EP8):
   lets the EP2 report that follows publish the voltage without overwriting
   the gauge's `battery` percentage. In memory only — see welld_convert.js. */
const socSeen = new Map();

/* Settings waiting for each device (firmware >= 1.5.0). In memory: a
   Zigbee2MQTT restart drops a setting the device has not received yet. */
const pendingSettings = new Map();

/* The device just reported, so it is awake for a few seconds: send the
   settings waiting for it, one write per setting, without blocking the
   report. Herdsman sends straight away — the device polls its parent every
   second while awake and collects the write. */
function sendPendingSettings(device) {
    if (!device || pendingSettings.size === 0) return;
    const key = device.ieeeAddr;
    const ep = device.getEndpoint && device.getEndpoint(1);
    if (!ep) return;
    for (const w of settingsToWrite(pendingSettings, key, Date.now())) {
        ep.write(SETTINGS_CLUSTER_ID, w.attr)
            .then(() => settingWriteResult(pendingSettings, key, w.key, true, w.value))
            .catch(() => settingWriteResult(pendingSettings, key, w.key, false, w.value));
    }
}

const settingExposes = [
    numeric('transducer_range', ea.STATE_SET)
        .withUnit('m').withValueMin(0.1).withValueMax(500).withValueStep(0.01)
        .withDescription('Water column at 20 mA of the transducer on J4 (its full scale, e.g. 5 for a 0-5 m sensor). Firmware >= 1.5.0. A new value is sent when the device next wakes and used from the reading after that; it appears here once the device reports it.'),
    numeric('level_offset', ea.STATE_SET)
        .withUnit('cm').withValueMin(-600).withValueMax(600).withValueStep(1)
        .withDescription('Added to the J4 water level, e.g. the height of the transducer above the well bottom. Firmware >= 1.5.0; applied like transducer_range.'),
    numeric('report_interval', ea.STATE_SET)
        .withUnit('s').withValueMin(30).withValueMax(3600).withValueStep(1)
        .withDescription('Time between reports. With adaptive sleep (the default) this is the interval while the level moves 5-10 cm/h; the device still stays between its minimum and maximum interval. Firmware >= 1.5.0; used from the next sleep after the device receives it.'),
    numeric('transducer_range_2', ea.STATE_SET)
        .withUnit('m').withValueMin(0.1).withValueMax(500).withValueStep(0.01)
        .withDescription('Like transducer_range, for the second input (J5). Only on devices built with CONFIG_WELLD_LOOP2_ENABLED.'),
    numeric('level_offset_2', ea.STATE_SET)
        .withUnit('cm').withValueMin(-600).withValueMax(600).withValueStep(1)
        .withDescription('Like level_offset, for the second input (J5). Only on devices built with CONFIG_WELLD_LOOP2_ENABLED.'),
];

const definition = {
    zigbeeModel: ['WellD-v1'],
    model: 'WellD-v1',
    vendor: 'WellD',
    description: 'ESP32-C6 well level monitor',
    fromZigbee: [
        {
            cluster: 'genAnalogInput',
            type: ['attributeReport', 'readResponse'],
            convert: (model, msg, publish, options, meta) => {
                if (msg.type === 'attributeReport') sendPendingSettings(msg.device);
                return convertAnalogInput({
                    ...msg,
                    options,
                    socSeen,
                    deviceKey: msg.device && msg.device.ieeeAddr,
                    now: Date.now(),
                });
            },
        },
        {
            /* Settings cluster 0xFC10: herdsman has no definition for it and
               names it by its decimal ID. */
            cluster: String(SETTINGS_CLUSTER_ID),
            type: ['attributeReport', 'readResponse'],
            convert: (model, msg, publish, options, meta) => {
                settleSettings(pendingSettings, msg.device && msg.device.ieeeAddr, msg.data);
                return convertSettingsReport(msg.data);
            },
        },
        fz.temperature,
    ],
    toZigbee: [
        {
            key: SETTING_KEYS,
            convertSet: async (entity, key, value, meta) => {
                /* Throws a readable error for a bad value. */
                queueSetting(pendingSettings, meta.device.ieeeAddr, key, value);
                /* No state yet: the device reports the value once it uses it. */
                return {};
            },
        },
    ],
    ota: true,
    exposes: [
        numeric('water_level', ea.STATE)
            .withUnit('m')
            .withDescription('Water level in metres'),
        numeric('water_level_2', ea.STATE)
            .withUnit('m')
            .withDescription('Water level from the second 4-20 mA input (J5), in metres. Only on devices built with CONFIG_WELLD_LOOP2_ENABLED (firmware >= 1.4.0); null when that input has no valid reading.'),
        numeric('battery_voltage', ea.STATE)
            .withUnit('V')
            .withDescription('Battery voltage: the MAX17048 fuel gauge\'s cell voltage when it has a valid reading, otherwise the board\'s battery divider'),
        numeric('battery', ea.STATE)
            .withUnit('%')
            .withDescription('Battery level: the MAX17048 fuel gauge\'s state of charge (firmware >= 1.3.0 on a board with the gauge); otherwise derived linearly from battery_voltage between the battery_full_mv and battery_empty_mv options'),
        numeric('temperature', ea.STATE)
            .withUnit('°C')
            .withDescription('Water temperature'),
        numeric('water_level_rate', ea.STATE)
            .withUnit('cm/h')
            .withDescription('Water level rate of change. Positive = rising (recovering), negative = falling (draw-down). Only reported once two valid readings are in.'),
        numeric('zb_fails', ea.STATE)
            .withValueMin(0).withValueMax(255)
            .withDescription('Failed report attempts that preceded this report (consecutive, since the last success). 0 = healthy. From 3 the device backs off to its maximum sleep interval until a send succeeds.'),
        numeric('device_lqi', ea.STATE)
            .withValueMin(1).withValueMax(255)
            .withDescription('Device-side Zigbee link quality (LQI), 1-255: the LQI of the device\'s parent link as seen from the device (firmware >= 1.0.3). Distinct from the built-in linkquality, which is the coordinator-side radio LQI. Higher is better. 0 = unknown and is not published.'),
        binary('solar_charging', ea.STATE, true, false)
            .withDescription('Solar charging active. true = charging, false = not charging.'),
        binary('spare_input', ea.STATE, true, false)
            .withDescription('Contact on the spare terminal J7 (e.g. a float switch or a pump relay), read every wakeup. true = active (closed, by default). Only on devices built with CONFIG_WELLD_SPARE_INPUT_ENABLED (firmware >= 1.5.0).'),
        ...settingExposes,
    ],
    options: [
        numeric('battery_full_mv', ea.SET)
            .withValueMin(2500).withValueMax(4500)
            .withDescription('Voltage (mV) at 100 % battery for the voltage-derived percentage (used when the device reports no fuel-gauge state of charge). Default 4200 (18650 Li-ion full charge).'),
        numeric('battery_empty_mv', ea.SET)
            .withValueMin(2500).withValueMax(4500)
            .withDescription('Voltage (mV) at 0 % battery for the voltage-derived percentage (used when the device reports no fuel-gauge state of charge). Default 3200 — the firmware stops reporting at/below this (CONFIG_WELLD_BATT_EMPTY_MV) to keep the 3.3 V rail in spec.'),
    ],
};

module.exports = definition;
