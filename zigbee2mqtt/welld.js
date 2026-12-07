const fz = require('zigbee-herdsman-converters/converters/fromZigbee');
const {numeric, binary, access: ea} = require('zigbee-herdsman-converters/lib/exposes');
const {convertAnalogInput} = require('./lib/welld_convert');

/* When each device last reported a valid fuel-gauge state of charge (EP8):
   lets the EP2 report that follows publish the voltage without overwriting
   the gauge's `battery` percentage. In memory only — see welld_convert.js. */
const socSeen = new Map();

const definition = {
    zigbeeModel: ['WellD-v1'],
    model: 'WellD-v1',
    vendor: 'WellD',
    description: 'ESP32-C6 well level monitor',
    fromZigbee: [
        {
            cluster: 'genAnalogInput',
            type: ['attributeReport', 'readResponse'],
            convert: (model, msg, publish, options, meta) =>
                convertAnalogInput({
                    ...msg,
                    options,
                    socSeen,
                    deviceKey: msg.device && msg.device.ieeeAddr,
                    now: Date.now(),
                }),
        },
        fz.temperature,
    ],
    toZigbee: [],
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
