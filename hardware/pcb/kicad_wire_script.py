#!/usr/bin/env python3
"""WellD intended-net table, checked against the schematic by netlist_check.py.

NETS and NC_PINS give, sheet by sheet, every symbol pin's intended net and every
pin left unconnected on purpose. They are derived net by net from
schematic_connections.md, the design's wiring reference. netlist_check.py
rebuilds the connectivity of the .kicad_sch files from their geometry and diffs
it against this table; it shares the low-level s-expression, transform and
point-on-segment helpers below.

The schematic is maintained in KiCad. This file first generated its stub + label
wiring (2026-07-13 wiring pass). That generator was removed on 2026-12-12 so it
can no longer overwrite edits made in KiCad: it stripped and rebuilt every wire,
label, no_connect, junction and power symbol on the sheets. It stays in git
history.

Connectivity scheme the table follows
-------------------------------------
* Power rails -> global labels (GLOBAL_NETS)
* Cross-sheet signals -> hierarchical labels plus matching sheet pins on
  welld.kicad_sch (any non-global net used on more than one sheet)
* Sheet-local nets -> local labels
* Unused pins -> explicit (no_connect) markers (NC_PINS)
* Pins whose electrical type is no_connect (e.g. the module's NC pads, USB-C
  SBU) need nothing
* Stacked pins (several pin numbers at one point, e.g. the module's GND pads
  or the USB-C B-row mirror pins) share that point

When a schematic change made in KiCad adds, removes or moves a connection,
update NETS / NC_PINS (and schematic_connections.md) to match, then run
    python3 hardware/pcb/netlist_check.py
"""

import math
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
SHEETS = ["power", "mcu", "sensors", "interfaces"]
TOP = "welld"

# ---------------------------------------------------------------------------
# NET TABLE  (sheet -> net -> ["REF.PIN", ...])  — from schematic_connections.md
# ---------------------------------------------------------------------------

GLOBAL_NETS = {
    "GND", "+3V3", "+3V3_ADS", "VBAT", "VBAT_RAW", "VLOOP",
    "VUSB", "VUSB_IN", "VSOLAR", "VSOLAR_IN",
}

NETS = {
    # =====================================================================
    "power": {
        "GND": [
            "U1.2",                # RT9080 GND (TSOT-23-5: 1=VIN 2=GND 3=EN 4=NC 5=VOUT)
            "U7.2", "U8.2", "U12.3", "U12.9",
            "U7.4",                # CN3791 /DONE, unused: datasheet says tie it to ground (#36)
            "RT1.2", "R65.2", "R60.2", "RT2.2", "R_NT3.2", "U14.4", "C39.2", "Q7.2",
            "R68.2", "Q15.2",   # solar hot cutoff (2026-12-06)
            "D21.2",           # catch Schottky anode
            "R24.2", "R21.2", "R27.2", "R31.2",
            "R50.2", "R51.2",
            "C9.2", "C10.2", "C16.2", "C11.2", "C12.2", "C41.2",
            "C17.2", "C21.2", "C18.2", "C19.2", "C20.2", "C22.2",
            "C27.2", "C28.2", "C29.2",
            "D11.2", "D13.2", "D14.2", "D8.2",
            "Q4.2", "Q6.6", "Q6.7", "R58.2", "J12.2", "J13.A1", "U11.2",
            "J13.A12", "J13.B1", "J13.B12", "J13.SH",   # USB-C GND + shell (stacked hidden pins)
            "Q13.2", "R56.2",      # charger interlock (design change #24)
            "C44.2",               # U11 VBUS bypass (2026-12-06 pre-production review)
        ],
        "+3V3": [
            "U1.5",                # RT9080-33GJ5 VOUT
            "C41.1", "C11.1", "C12.1",
            "R25.1", "R38.1", "R22.1",
            "Q12.2",               # interlock P-FET source: no +3V3 (flat cell) = no inhibit
        ],
        "VBAT": [
            "U1.1", "U1.3",        # RT9080 VIN + EN (always enabled)
            "C9.1", "C10.1", "C16.1",
            "U7.7", "R19.2", "C18.1",
            "U8.5", "C19.1",
            "Q3.2", "Q5.2", "R29.1", "R16.1",
            "Q16.2", "C47.1",      # loop supply soft start (#32)
            "U12.5", "C29.1",
            "D5.2",
        ],
        "VBAT_RAW": ["BT1.1", "D13.1", "D5.3", "R_DW1.1"],
        # --- 1S protection (DW01A + FS8205A) between cell- and system GND ---
        "BATT_N": ["BT1.2", "Q6.2", "Q6.3", "U13.6", "C38.2"],
        "DW_VCC": ["R_DW1.2", "U13.5", "C38.1"],
        "DW_OD": ["U13.1", "Q6.4"],
        "DW_OC": ["U13.3", "Q6.5"],
        "DW_CS": ["U13.2", "R58.1"],
        "DW_D": ["Q6.1", "Q6.8"],
        "D5_GATE": ["D5.1", "R31.1"],
        # --- MT3608B boost + Q3/Q4 disconnect, soft start Q16/R78/R79/C47 (#32) ---
        "VLOOP_L": ["Q3.3", "L1.1", "R78.2"],
        "LOOP_PRE": ["Q16.3", "R78.1"],
        "LOOP_ON_N": ["Q4.3", "R29.2", "Q16.1", "R79.1"],
        "Q3_GATE": ["Q3.1", "R79.2", "C47.2"],
        "VBOOST_EN": ["U8.4", "Q4.1", "R27.1"],
        "VLOOP_SW": ["U8.1", "L1.2", "D15.2"],
        "MT_FB": ["U8.3", "R23.2", "R24.1"],
        "VLOOP": ["D15.1", "C20.1", "C22.1", "R23.1", "D11.1"],
        # --- CN3791 solar charger (integrated buck switch, 1S 4.2 V CV) ---
        "VSOLAR_IN": ["J12.1", "D14.1", "D6.2"],
        "VSOLAR": [
            "D6.1", "D8.1", "U7.9", "C17.1", "C21.1", "R20.1",
            "C40.2", "Q14.2", "R62.1",
            "R_NT1.1", "R_NT2.1", "R59.1", "U14.8", "C39.1",
            "R66.1", "R67.1",   # hot-cutoff pull-up / reference top
        ],
        "MPPT_REF": ["R20.2", "R21.1", "U7.6", "Q7.3", "Q15.3"],   # Q7 cold clamp, Q15 hot clamp
        # --- solar cold-charge cutoff (LM2903, solar-powered, zero night draw) ---
        "NTC_T": ["R_NT1.2", "RT2.1", "U14.3", "R63.2", "U14.6"],   # IN1+ cold, IN2- hot
        "NTC_REF": ["R_NT2.2", "R_NT3.1", "U14.2"],
        "NTC_OUT": ["U14.1", "R59.2", "R63.1", "Q7.1"],
        # Solar hot-charge cutoff (2026-12-06): comparator B trips at +44.2 C and
        # releases at +41.5 C (R69 hysteresis); Q15 clamps MPPT_REF like Q7.
        "NTC_HOT": ["U14.5", "R67.2", "R68.1", "R69.2"],
        "NTC_HOT_OUT": ["U14.7", "R66.2", "R69.1", "Q15.1"],
        "CN_VG": ["U7.1", "C40.1"],
        "CN_DRV": ["U7.10", "Q14.1", "R62.2"],
        "SOLAR_SW": ["Q14.3", "D16.2"],
        "SOLAR_FW": ["D16.1", "D21.1", "L4.1"],
        "CN_CS": ["L4.2", "R19.1", "U7.8"],
        "CN_COM": ["U7.5", "C42.1"],
        "COM_RC": ["C42.2", "R60.1"],
        "/CHRG_SOLAR": ["U7.3", "R25.2", "D7.1", "Q12.1"],
        "D7_A": ["D7.2", "R22.2"],
        # --- USB input + TP4056 linear charger ---
        "VUSB_IN": ["J13.A4", "J13.A9", "J13.B4", "J13.B9", "U11.5", "F2.1",
                    "C44.1"],      # 100 nF at U11 VBUS (ST DS4260 fig. 17)
        "USB_DP": ["J13.A6", "J13.B6", "U11.3", "U11.4"],   # device side (U11.4) crosses to ESP32 on the mcu sheet
        "USB_DM": ["J13.A7", "J13.B7", "U11.1", "U11.6"],   # device side (U11.6) crosses to ESP32 on the mcu sheet
        "CC1": ["J13.A5", "R50.1"],
        "CC2": ["J13.B5", "R51.1"],
        "VUSB_F": ["F2.2", "R81.1"],   # 0.47 ohm damps the USB plug-in spike (#33)
        "VUSB": ["R81.2", "C27.1", "C28.1", "U12.4", "R64.1",
                 "R57.1"],          # TP4056 CE pull-up
        # --- charger interlock (design change #24): solar charging disables the
        # TP4056. /CHRG_SOLAR low -> Q12 (P-FET from +3V3) on -> CHG_INH high ->
        # Q13 on -> CE low -> TP4056 shut down. With the cell flat (+3V3 absent)
        # Q12 cannot turn on, so USB charging always works.
        "CHG_INH": ["Q12.3", "Q13.1", "R56.1"],
        "USB_CE": ["U12.8", "Q13.3", "R57.2"],
        "USB_NTC": ["U12.1", "RT1.1", "R64.2"],
        "USB_PROG": ["U12.2", "R65.1"],
        "/CHRG_USB": ["U12.7", "R38.2"],
        # --- battery divider high-side switch (rest of chain in sensors) ---
        "Q5_GATE": ["Q5.1", "R16.2"],
        "VBAT_SW": ["Q5.3"],
    },
    # =====================================================================
    "mcu": {
        "GND": [
            # module GND pads (official symbol: 1 visible + stacked hidden pins, 49 = EPAD)
            "U6.1", "U6.2", "U6.11", "U6.14", "U6.36", "U6.37", "U6.38", "U6.39", "U6.40", "U6.41", "U6.42", "U6.43", "U6.44", "U6.45", "U6.46", "U6.47", "U6.48", "U6.49", "U6.50", "U6.51", "U6.52", "U6.53",
            "C13.2", "C15.2",
            "C36.2", "SW1.2", "SW2.2",
        ],
        "+3V3": [
            "U6.3",
            "C13.1", "C15.1",
            "R12.1", "R13.1", "R15.1",
        ],
        "EN": ["U6.8", "R15.2", "C36.1", "SW1.1"],
        "BOOT": ["U6.23", "R12.2", "SW2.1"],
        "GPIO8": ["U6.22", "R13.2"],
        "GPIO0": ["U6.12"],
        "GPIO1": ["U6.13"],
        "GPIO2": ["U6.5"],
        "GPIO3": ["U6.6"],
        "GPIO20": ["U6.26"],
        "GPIO21": ["U6.27"],
        "VBOOST_EN": ["U6.10"],
        "/CHRG_SOLAR": ["U6.15"],
        "1WIRE": ["U6.16"],
        "I2C_SDA": ["U6.24"],   # GPIO18 (GPIO10/11 are not bonded out on the MINI-1)
        "I2C_SCL": ["U6.25"],   # GPIO19
        "ADS_DRDY": ["U6.28"],   # GPIO22
        "USB_DM": ["U6.17"],    # GPIO12 = native USB D− ← U11.6 (power sheet)
        "USB_DP": ["U6.18"],    # GPIO13 = native USB D+ ← U11.4 (power sheet)
        "BATT_DIV_EN": ["U6.20"],
        "UART_TX": ["U6.31"],
        "UART_RX": ["U6.30"],
        "FACTORY_RESET": ["U6.29", "TP13.1"],   # GPIO23
        "GPIO14_LED": ["U6.19", "R14.1"],
        "LED_A": ["R14.2", "D4.2"],
        "LED_K": ["D4.1"],
    },
    # =====================================================================
    "sensors": {
        "GND": [
            "U9.3", "U9.1",        # ADDR -> GND = I2C addr 0x48
            "C23.2", "C24.2",
            "C3.2", "C4.2", "C5.2", "C6.2", "C8.2",
            "C34.2", "C35.2",
            "D1.1", "D12.1",
            "D9.2", "D10.2",
            "R2.2", "R4.2", "R8.2", "R26.2",
            "Q2.2", "J4.3", "J5.3", "J6.3", "J7.3",
            "R74.1",              # GND-EARTH bond (0R, fitted; remove to float the board)
            "R53.2", "R55.2", "D18.2", "D20.2",   # loop limiters (design change #21)
            "U10.1", "U10.4", "U10.6", "U10.9", "C37.2",   # MAX17048 CTG, GND, QSTRT, EP
            "C45.2", "C46.2",     # D1 / D12 VCC bypass (2026-12-06 pre-production review)
        ],
        "+3V3": [
            "FB1.1", "R61.1", "R6.1", "R28.1",
            "D1.4", "D12.4",
            "C45.1", "C46.1",     # 100 nF at the PRTR5V0U2X VCC pins (D1, D12)
            "R76.2",              # J7 spare-terminal supply feed (via R76 100R pulse-proof)
        ],
        "+3V3_ADS": ["FB1.2", "U9.8", "C23.1", "C24.1"],
        "I2C_SDA": ["U9.9", "U10.8"],
        "I2C_SCL": ["U9.10", "U10.7"],
        # MAX17048 fuel gauge (design change #24): VDD powers it and senses the
        # cell; CELL is not internally connected on the MAX17048 (tied to VBAT
        # as in the datasheet application), C37 = the 0.1 uF VDD bypass.
        "VBAT": ["U10.3", "U10.2", "C37.1"],
        "ADS_DRDY": ["U9.2", "R61.2"],
        # Loop current limiters (design change #21): per channel a PNP pass
        # transistor (BCP53-16, SOT-223 1=B 2=C 3=E 4=C tab — Nexperia and
        # onsemi confirmed; SOT-89 BCX53 pinouts vary by vendor) with a 22R
        # sense resistor and
        # a PNP clamp (MMBT3906, SOT-23 1=B 2=E 3=C) limit LOOP+ to ~27-35 mA.
        # D17/D19 (MBRA340T3G) steer LOOP+ surges into VLOOP / VLOOP_CH2 (D19 sits
        # after SJ2 so an open SJ2 still isolates J5); D18/D20 (SMAJ18A) clamp
        # each terminal now that D11 no longer sits on LOOP+.
        "VLOOP": ["R52.1", "Q9.2", "D17.1"],
        "LIM_E_CH1": ["R52.2", "Q8.3", "Q9.1"],
        "LIM_B_CH1": ["Q8.1", "Q9.3", "R53.1"],
        "LOOP_PWR_CH1": ["R70.2", "Q8.2", "D17.2", "D18.1"],
        "LIM_E_CH2": ["R54.2", "Q10.3", "Q11.1"],
        "LIM_B_CH2": ["Q10.1", "Q11.3", "R55.1"],
        "LOOP_PWR_CH2": ["R72.2", "Q10.2", "D19.2", "D20.1"],
        # CH1 4-20 mA chain (LOOP+ via the CH1 limiter above)
        "LOOP_TERM_CH1": ["R71.2", "D9.1", "R2.1", "C34.1", "R3.1"],
        "ADC_CH0": ["U9.4", "R3.2", "C3.1", "C4.1", "D1.2"],
        # CH2 4-20 mA chain (loop power gated by SJ2 on interfaces sheet, then
        # the CH2 limiter above)
        "VLOOP_CH2": ["R54.1", "Q11.2", "D19.1"],   # D19 after SJ2: open SJ2 still isolates J5
        "LOOP_TERM_CH2": ["R73.2", "D10.1", "R4.1", "C35.1", "R5.1"],
        "ADC_CH1": ["U9.5", "R5.2", "C5.1", "C6.1", "D1.3"],
        # Coordinated surge stage (2026-12-06): field terminal -> 3-electrode
        # GDT to EARTH -> 10R pulse-proof series resistor -> the TVS on the
        # inner net. The resistor lets the voltage at the terminal rise to the
        # GDT spark-over while the TVS clamps; without it the TVS takes all.
        "FIELD_PWR_CH1": ["J4.1", "R70.1", "GDT1.1"],
        "FIELD_SIG_CH1": ["J4.2", "R71.1", "GDT1.3"],
        "FIELD_PWR_CH2": ["J5.1", "R72.1", "GDT2.1"],
        "FIELD_SIG_CH2": ["J5.2", "R73.1", "GDT2.3"],
        "EARTH": ["GDT1.2", "GDT2.2", "GDT3.2", "GDT4.2", "H5.1", "R74.2"],   # H5 = M4 earth lug (bond to a steel well casing)
        # battery divider (high-side switch Q5/R16 on power sheet)
        "VBAT_SW": ["R7.1"],
        "ADC_CH2": ["U9.6", "R7.2", "R8.1", "C8.1"],
        "Q5_GATE": ["Q2.3"],
        "BATT_DIV_EN": ["Q2.1", "R26.1"],
        # DS18B20
        # DS18B20 probe cable (up to 5 m down the well, 2026-12-06): 3-pole GDT3 to EARTH at
        # the terminal; VCC fed through R28 (100R pulse-proof) straight from +3V3, whose
        # bulk caps absorb the pre-sparkover current; DQ through R75 (220R pulse-proof)
        # so the D12 clamp sees <= 2.7 A before the GDT fires.
        "FIELD_1W_VCC": ["J6.1", "R28.2", "GDT3.1"],
        "FIELD_1W_DQ": ["J6.2", "R75.1", "GDT3.3"],
        "1WIRE_TERM": ["R75.2", "D12.2", "R6.2", "R32.1"],
        "1WIRE": ["R32.2"],
        # J7 spare terminal (2026-12-06): same protection as the DS18B20 cable -
        # 3-pole GDT4 to EARTH at the terminal, supply fed through R76 (100R
        # pulse-proof) from +3V3, signal through R77 (220R pulse-proof) to GPIO3,
        # clamped by D12's spare IO2 channel on the board side of R77.
        "FIELD_SPARE_VCC": ["J7.1", "R76.1", "GDT4.1"],
        "FIELD_SPARE_SIG": ["J7.2", "R77.1", "GDT4.3"],
        "GPIO3": ["R77.2", "D12.3"],
    },
    # =====================================================================
    "interfaces": {
        "GND": ["J10.3", "J8.2", "J9.2", "SJ3.2", "TP4.1"],
        "+3V3": ["J10.4", "J8.1", "J9.1", "R9.1", "R10.1", "TP3.1"],
        "VBAT": ["TP1.1", "R80.2"],
        "SJ1_FEED": ["SJ1.2", "R80.1"],   # 30 k: a bridged SJ1 stays below GPIO5's limit (#32)
        "VLOOP": ["TP2.1", "SJ2.1"],
        "VLOOP_CH2": ["SJ2.2"],
        "VBAT_RAW": ["TP11.1"],
        "VSOLAR_IN": ["TP10.1"],
        "UART_TX": ["SJ4.1"],
        "UART_TX_HDR": ["SJ4.2", "J10.1"],
        "UART_RX": ["SJ5.1"],
        "UART_RX_HDR": ["SJ5.2", "J10.2"],
        "BOOT": ["J10.5"],
        "EN": ["J10.6"],
        "I2C_SDA": ["R9.2", "J8.3", "TP8.1"],
        "I2C_SCL": ["R10.2", "J8.4", "TP9.1"],
        "1WIRE": ["TP7.1"],
        "ADS_DRDY": ["TP12.1"],
        "VBOOST_EN": ["SJ1.1"],
        "LED_K": ["SJ3.1"],
        "LOOP_TERM_CH1": ["TP5.1"],
        "LOOP_TERM_CH2": ["TP6.1"],
        "/CHRG_SOLAR": ["TP14.1"],
        "/CHRG_USB": ["TP15.1"],
        "GPIO0": ["J9.3"],
        "GPIO1": ["J9.4"],
        "GPIO2": ["J9.5"],
        "GPIO3": ["J9.6"],
        "GPIO20": ["J9.7"],
        "GPIO21": ["J9.8"],
    },
}

# Explicit no-connects (see schematic_connections.md + wiring-pass decisions)
NC_PINS = {
    "power": [
        "U12.6",   # TP4056 /STDBY — unused (only /CHRG is monitored)
        "U13.4",   # DW01A TD (test/delay pin — float per every reference design)
        "U8.6",    # MT3608B pin 6 is NC (datasheet); its DNF cap C43 was removed 2026-12-06
    ],
    "mcu": [
        "U6.9",    # GPIO4 — spare (the charger interlock is in hardware: Q12/Q13 on the power sheet)
    ],
    "sensors": [
        "U9.7",    # ADS1115 AIN3 unused
        "U10.5",   # MAX17048 ALRT unused (firmware polls SOC/VCELL each wake)
    ],
    "interfaces": [
    ],
}


# ---------------------------------------------------------------------------
# s-expression helpers (self-contained, quote-aware)
# ---------------------------------------------------------------------------


def scan_children(text, start, end):
    """Yield (tag, s, e) spans of the direct children of the element whose
    opening '(' is at `start` (span exclusive of the outer parens)."""
    i = start + 1
    depth = 0
    in_str = False
    child_start = None
    while i < end:
        c = text[i]
        if in_str:
            if c == "\\":
                i += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str = True
        elif c == "(":
            if depth == 0:
                child_start = i
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0 and child_start is not None:
                m = re.match(r"\(\s*([A-Za-z_0-9]+)", text[child_start:i + 1])
                yield (m.group(1) if m else "", child_start, i + 1)
                child_start = None
        i += 1


def root_span(text):
    s = text.index("(")
    e = text.rindex(")")
    return s, e + 1


def balanced(text):
    depth = 0
    in_str = False
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if in_str:
            if c == "\\":
                i += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str = True
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth < 0:
                return False
        i += 1
    return depth == 0 and not in_str


def get_str(chunk, key):
    m = re.search(r'\(%s\s+"((?:[^"\\]|\\.)*)"' % key, chunk)
    return m.group(1) if m else None


def get_at(chunk):
    m = re.search(r"\(at\s+([-\d.]+)\s+([-\d.]+)(?:\s+([-\d.]+))?\)", chunk)
    if not m:
        return None
    return float(m.group(1)), float(m.group(2)), int(float(m.group(3) or 0))


# ---------------------------------------------------------------------------
# geometry
# ---------------------------------------------------------------------------

ROT = {0: (1, 0, 0, -1), 90: (0, -1, -1, 0), 180: (-1, 0, 0, 1), 270: (0, 1, 1, 0)}


def xform(ax, ay, rot, px, py):
    a, b, c, d = ROT[rot % 360]
    return (round(ax + a * px + b * py, 4), round(ay + c * px + d * py, 4))


def out_dir(rot, pin_angle):
    """Unit vector pointing away from the symbol body, in schematic coords."""
    ang = (pin_angle + 180) % 360
    vx = round(math.cos(math.radians(ang)))
    vy = round(math.sin(math.radians(ang)))
    a, b, c, d = ROT[rot % 360]
    return (a * vx + b * vy, c * vx + d * vy)


# ---------------------------------------------------------------------------
# sheet model
# ---------------------------------------------------------------------------


class Sheet:
    def __init__(self, name):
        self.name = name
        self.path = os.path.join(HERE, f"{name}.kicad_sch")
        with open(self.path) as f:
            self.text = f.read()
        self.libs = {}       # lib_id -> [ {num,name,x,y,angle,etype} ]
        self.pins = {}       # "REF.PIN" -> dict(x, y, dir, etype)
        self._parse()

    def _parse(self):
        text = self.text
        rs, re_ = root_span(text)
        self.symbol_spans = []
        for tag, s, e in scan_children(text, rs, re_ - 1):
            chunk = text[s:e]
            if tag == "lib_symbols":
                self._parse_libs(chunk, s)
            elif tag == "symbol":
                lib_id = get_str(chunk, "lib_id")
                if lib_id and lib_id.startswith("power:"):
                    continue  # power symbols (#PWR) are not in the net table
                self.symbol_spans.append((s, e))

    def _parse_libs(self, chunk, offs):
        rs, re_ = root_span(chunk)
        for tag, s, e in scan_children(chunk, rs, re_ - 1):
            if tag != "symbol":
                continue
            sub = chunk[s:e]
            m = re.match(r'\(symbol\s+"((?:[^"\\]|\\.)*)"', sub)
            name = m.group(1)
            pins = []
            srs, sre = root_span(sub)
            for t2, s2, e2 in scan_children(sub, srs, sre - 1):
                if t2 != "symbol":
                    continue
                unit = sub[s2:e2]
                urs, ure = root_span(unit)
                for t3, s3, e3 in scan_children(unit, urs, ure - 1):
                    if t3 != "pin":
                        continue
                    p = unit[s3:e3]
                    at = get_at(p)
                    num = get_str(p, "number")
                    etype = re.match(r"\(pin\s+(\w+)", p).group(1)
                    pins.append(dict(num=num, x=at[0], y=at[1],
                                     angle=at[2], etype=etype))
            self.libs[name] = pins

    def resolve_pins(self):
        for s, e in self.symbol_spans:
            chunk = self.text[s:e]
            lib_id = get_str(chunk, "lib_id")
            m = re.search(r'\(property\s+"Reference"\s+"((?:[^"\\]|\\.)*)"', chunk)
            ref = m.group(1)
            at = get_at(chunk)
            ax, ay, rot = at
            for p in self.libs[lib_id]:
                x, y = xform(ax, ay, rot, p["x"], p["y"])
                d = out_dir(rot, p["angle"])
                self.pins[f"{ref}.{p['num']}"] = dict(x=x, y=y, dir=d,
                                                      etype=p["etype"])


# ---------------------------------------------------------------------------
# point on segment: KiCad connects a wire end, label anchor or pin end that
# lies on a wire
# ---------------------------------------------------------------------------


def seg_contains(p, a, b):
    (px, py), (ax, ay), (bx, by) = p, a, b
    if min(ax, bx) - 1e-6 <= px <= max(ax, bx) + 1e-6 and \
       min(ay, by) - 1e-6 <= py <= max(ay, by) + 1e-6:
        cross = (bx - ax) * (py - ay) - (by - ay) * (px - ax)
        return abs(cross) < 1e-6
    return False


if __name__ == "__main__":
    raise SystemExit(
        "kicad_wire_script.py no longer writes the schematic: the sheets are maintained\n"
        "in KiCad. This file is the intended-net table; check the schematic against it with\n"
        "    python3 hardware/pcb/netlist_check.py")
