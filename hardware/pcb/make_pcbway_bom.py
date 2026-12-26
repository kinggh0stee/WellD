#!/usr/bin/env python3
"""Generate the PCBWay turnkey BOM (pcbway_bom.csv) from the schematic.

Usage:  python3 make_pcbway_bom.py [--kicad-cli PATH] [--db PATH]

1. kicad-cli exports a BOM grouped by Value / Footprint / LCSC, DNP parts excluded.
2. A line whose schematic LCSC field is set is resolved to manufacturer + MPN
   through the JLCPCB parts snapshot (Konnect's `download_jlcpcb_database`).
3. A "generic" line (no LCSC field) takes the part chosen in GENERIC below.
4. Parts LCSC does not carry come from OFF_LCSC (PCBWay global sourcing).
5. LOOSE adds the parts that are bought with the order but not soldered (field
   plugs, antenna parts, M12 glands): Type "Loose", designators SHIP1..n, a
   "DO NOT ASSEMBLE - ship loose with the boards" note. They are per board.

PCBWay prices and buys by manufacturer part number; the LCSC number is given
as the distributor part number so they can source from LCSC directly.
The script refuses to write a BOM with an unresolved line.
"""
import argparse
import csv
import io
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

# (Value, Footprint) -> LCSC for parts the schematic leaves generic.
# Samsung / Murata / TDK / Taiyo Yuden MLCCs (CCTC where they make no equal) and
# UNI-ROYAL 1 % thick film. Reviewed 2026-12-25 for a small, long-life run
# (design change #30): name-brand parts, live LCSC stock. Voltage ratings cover the worst
# rail the part sits on (100 nF: 50 V so the VSOLAR-side caps behind the
# 17 V SMAJ10CA clamp are covered by the same line).
GENERIC = {
    ("100nF", "Capacitor_SMD:C_0402_1005Metric"): "C307331",      # CL05B104KB54PNC 50 V X7R
    ("1nF", "Capacitor_SMD:C_0402_1005Metric"): "C77018",         # Murata GRM155R71H102KA01D 50 V X7R
    ("10nF", "Capacitor_SMD:C_0402_1005Metric"): "C15195",        # CL05B103KB5NNNC 50 V X7R
    ("220nF", "Capacitor_SMD:C_0402_1005Metric"): "C16772",       # CL05B224KO5NNNC 16 V X7R
    # 2026-12-06: every bulk MLCC is X7R (-55..+125 C) for an outdoor box in the sun.
    ("1uF", "Capacitor_SMD:C_0402_1005Metric"): "C53426846",      # CCTC TCC0402X7R105K250AT 25 V X7R
    ("4.7uF", "Capacitor_SMD:C_0805_2012Metric"): "C163186",      # Taiyo Yuden TMK212AB7475KG-T 25 V X7R
    ("10uF", "Capacitor_SMD:C_0805_2012Metric"): "C237493",       # Murata GRM21BZ71E106KE15L 25 V X7R
    # C28/C29 sit on VUSB / VBAT (5 V max).
    ("10uF 25V", "Capacitor_SMD:C_0805_2012Metric"): "C237493",   # Murata GRM21BZ71E106KE15L 25 V X7R
    # C17 (VSOLAR, 17 V clamp) and C22 (16.7 V VLOOP): 1206 50 V keeps most of its
    # capacitance at 16 V bias. AEC-Q200 part.
    ("10uF 50V", "Capacitor_SMD:C_1206_3216Metric"): "C531431",   # TDK CGA5L1X7R1H106KT0Y0N 50 V X7R
    ("10uF 50V", "Capacitor_SMD:C_1210_3225Metric"): "C77102",    # C20: Murata GRM32ER71H106KA12L 50 V X7R
    ("1k", "Resistor_SMD:R_0402_1005Metric"): "C11702",
    ("2k", "Resistor_SMD:R_0402_1005Metric"): "C4109",
    ("4k7", "Resistor_SMD:R_0402_1005Metric"): "C25900",
    ("4.7k", "Resistor_SMD:R_0402_1005Metric"): "C25900",
    ("5k1", "Resistor_SMD:R_0402_1005Metric"): "C25905",
    ("5k6", "Resistor_SMD:R_0402_1005Metric"): "C25908",
    ("10k", "Resistor_SMD:R_0402_1005Metric"): "C25744",
    ("15k", "Resistor_SMD:R_0402_1005Metric"): "C25756",
    ("30k", "Resistor_SMD:R_0402_1005Metric"): "C25776",
    ("75k", "Resistor_SMD:R_0402_1005Metric"): "C25798",
    ("82k", "Resistor_SMD:R_0402_1005Metric"): "C4142",          # R_NT3 solar cold cutoff, 0402WGF8202TCE 1 %
    ("100k", "Resistor_SMD:R_0402_1005Metric"): "C25741",
    ("150k", "Resistor_SMD:R_0402_1005Metric"): "C25755",       # R79 soft-start delay, 0402WGF1503TCE 1 %
    ("300k", "Resistor_SMD:R_0402_1005Metric"): "C25774",
    ("316k", "Resistor_SMD:R_0402_1005Metric"): "C25777",
    ("330k", "Resistor_SMD:R_0402_1005Metric"): "C25778",
    ("1M", "Resistor_SMD:R_0402_1005Metric"): "C26083",          # R69 solar hot-cutoff hysteresis
    ("1.91M", "Resistor_SMD:R_0402_1005Metric"): "C477599",      # Yageo RC0402FR-071M91L
    ("33R", "Resistor_SMD:R_0402_1005Metric"): "C25105",
    ("100R", "Resistor_SMD:R_0402_1005Metric"): "C25076",
    ("120R", "Resistor_SMD:R_0402_1005Metric"): "C25079",
    ("20R", "Resistor_SMD:R_0603_1608Metric"): "C22950",
    # Yellow-green (574 nm, Vf ≈ 2 V): a true-green InGaN LED (Vf ≈ 2.9 V)
    # would barely light from +3V3 through 1 kΩ.
    ("Green", "LED_SMD:LED_0603_1608Metric"): "C125098",          # Lite-On LTST-C191KGKT, -55..+85 C
    ("LED", "LED_SMD:LED_0603_1608Metric"): "C125098",
}

# Parts LCSC does not stock: (Value, Footprint) -> (Manufacturer, MPN, note)
OFF_LCSC = {
    ("18650 holder", "WellD:BatteryHolder_MYOUNG_BH-18650-B1BA002_1x18650"):
        ("MYOUNG", "BH-18650-B1BA002", "C2988620"),
}

# Bought with the order, not soldered: (designator, qty per board, LCSC, what it is for).
# Everything else the case needs is not in LCSC's catalogue (M16 glands, the
# M20 split gland, the breather vent, inserts, seal cord) or cannot ship with
# the boards (the 18650 cell) - see hardware/case/README.md.
LOOSE = [
    ("SHIP1", 4, "C6656826", "Field plug, 3-pos, push-in spring (Phoenix FMC 1,5/3-ST-3,5), for J4-J7 "
                             "(push onto the headers or ship loose)"),
    ("SHIP2", 1, "C5489831", "Field plug, 2-pos, push-in spring (Phoenix FMC 1,5/2-ST-3,5), for J12 "
                             "(push onto the header or ship loose)"),
    # U6's socket is the 3rd-generation size (W.FL / I-PEX MHF3); a U.FL / IPEX 1 plug does not fit it.
    ("SHIP3", 1, "C709347", "Antenna pigtail, IPEX 3 (W.FL / MHF3) to SMA-female BULKHEAD with nut, standard "
                            "polarity, 15 cm. No substitute with a U.FL / IPEX 1 or IPEX 4 plug or an RP-SMA end"),
    ("SHIP4", 1, "C54321736", "2.4 GHz antenna, 5 dBi, 195 mm, SMA-male standard polarity (inner pin): mates "
                              "with SHIP3. No RP-SMA substitute"),
    ("SHIP5", 3, "C128868", "Cable gland M12x1.5, nylon IP68, for the case's SPARE / PROBE / EARTH holes "
                            "(with lock nut)"),
]
LOOSE_NOTE = "DO NOT ASSEMBLE - ship loose with the boards. "

# LCSC -> note for the buyer or assembler.
PART_NOTES = {
    # The project footprint is named after the DEGSON clone; its pin pitch and pin size are Phoenix's.
    "C3580576": "Phoenix MC 1,5/3-G-3,5. Fits the footprint as drawn (3.5 mm pitch, 0.8 mm square pins)",
    "C3584780": "Phoenix MC 1,5/2-G-3,5. Fits the footprint as drawn (3.5 mm pitch, 0.8 mm square pins)",
}

THT_PREFIXES = ("Battery:", "Connector_Phoenix_MC:", "Connector_PinHeader", "WellD:DEGSON_",
                "WellD:GDT_")

COLUMNS = ["Item", "Designator", "Qty", "Manufacturer", "Manufacturer Part Number",
           "Description", "Value", "Package/Footprint", "Type", "LCSC Part Number", "Note"]


def find_kicad_cli(explicit):
    for cand in [explicit, shutil.which("kicad-cli"),
                 r"C:\Program Files\KiCad\10.0\bin\kicad-cli.exe",
                 "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli",
                 "/usr/bin/kicad-cli"]:
        if cand and os.path.exists(cand):
            return cand
    sys.exit("kicad-cli not found - pass --kicad-cli")


def default_db():
    base = os.environ.get("APPDATA") or os.path.expanduser("~/.local/share")
    return os.path.join(base, "konnect", "jlcpcb.db")


def export_bom(cli):
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "bom.csv")
        subprocess.run([cli, "sch", "export", "bom", os.path.join(HERE, "welld.kicad_sch"),
                        "-o", out, "--fields", "Reference,Value,Footprint,LCSC,${QUANTITY}",
                        "--group-by", "Value,Footprint,LCSC", "--ref-range-delimiter", "",
                        "--exclude-dnp"], check=True, capture_output=True)
        with open(out, encoding="utf-8") as f:
            return list(csv.DictReader(f))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--kicad-cli")
    ap.add_argument("--db", default=default_db())
    ap.add_argument("-o", "--output", default=os.path.join(HERE, "pcbway_bom.csv"))
    args = ap.parse_args()

    db = sqlite3.connect(f"file:{args.db}?mode=ro", uri=True)
    rows, errors = [], []
    for line in export_bom(find_kicad_cli(args.kicad_cli)):
        value, fp, lcsc = line["Value"], line["Footprint"], line["LCSC"].strip()
        refs = line["Reference"].replace("?", "")
        qty = int(line["QUANTITY"])
        if fp.startswith("MountingHole:"):
            continue   # H5 earth lug: plated pad of the bare board, nothing to assemble
        kind = "THT" if fp.startswith(THT_PREFIXES) else "SMD"
        note = ""
        if not lcsc and (value, fp) in OFF_LCSC:
            mfr, mpn, note = OFF_LCSC[(value, fp)]
            rows.append([refs, qty, mfr, mpn, "", value, fp.split(":")[1], kind, "", note])
            continue
        if not lcsc:
            lcsc = GENERIC.get((value, fp), "")
            note = "Generic in schematic - specific part chosen for PCBWay"
            if not lcsc:
                errors.append(f"{refs}: no part for generic ({value}, {fp})")
                continue
        r = db.execute("select Manufacturer, MFR_Part, Description, Stock from components "
                       "where LCSC=?", (lcsc,)).fetchone()
        if not r:
            errors.append(f"{refs}: {lcsc} not in the parts snapshot")
            continue
        mfr, mpn, desc, stock = r
        if stock < qty * 10:
            note = (note + "; " if note else "") + f"LCSC stock {stock} at snapshot time"
        rows.append([refs, qty, mfr, mpn, desc[:120], value, fp.split(":")[1], kind, lcsc, note])

    if errors:
        sys.exit("refusing to write an incomplete BOM:\n  " + "\n  ".join(errors))

    # One line per MPN: the schematic groups by Value text, so parts like J4-J7
    # ("4-20mA_1", "DS18B20", ...) arrive as separate lines.
    merged = {}
    for r in rows:
        key = (r[2], r[3])
        if key not in merged:
            merged[key] = r
            continue
        m = merged[key]
        m[0] = f"{m[0]},{r[0]}"
        m[1] += r[1]
        if r[5] not in m[5].split(" / "):
            m[5] = f"{m[5]} / {r[5]}"
        if r[9] and r[9] not in m[9]:
            m[9] = f"{m[9]}; {r[9]}" if m[9] else r[9]
    rows = list(merged.values())
    for r in rows:   # re-check stock against the merged quantity
        if r[8]:
            stock = db.execute("select Stock from components where LCSC=?", (r[8],)).fetchone()[0]
            r[9] = "; ".join(n for n in r[9].split("; ") if n and not n.startswith("LCSC stock"))
            if r[8] in PART_NOTES:
                r[9] = (r[9] + "; " if r[9] else "") + PART_NOTES[r[8]]
            if stock < r[1] * 10:
                r[9] = (r[9] + "; " if r[9] else "") + f"LCSC stock {stock} at snapshot time"
    rows.sort(key=lambda r: (r[7] != "SMD", r[0]))

    for ref, qty, lcsc, what in LOOSE:
        r = db.execute("select Manufacturer, MFR_Part, Description, Stock from components "
                       "where LCSC=?", (lcsc,)).fetchone()
        if not r:
            sys.exit(f"loose part {ref}: {lcsc} not in the parts snapshot")
        mfr, mpn, desc, stock = r
        note = LOOSE_NOTE + what
        if stock < qty * 10:
            note += f"; LCSC stock {stock} at snapshot time"
        rows.append([ref, qty, mfr, mpn, desc[:120], mpn, "-", "Loose", lcsc, note])

    cost = 0.0
    for r in rows:
        if r[8]:
            cost += r[1] * db.execute("select Price from components where LCSC=?", (r[8],)).fetchone()[0]
    print(f"LCSC unit-price parts cost per board (excluding off-LCSC parts): ${cost:.2f}")
    buf = io.StringIO()
    w = csv.writer(buf, lineterminator="\n")
    w.writerow(COLUMNS)
    for i, r in enumerate(rows, 1):
        w.writerow([i] + r)
    with open(args.output, "w", encoding="utf-8", newline="") as f:
        f.write(buf.getvalue())
    print(f"{args.output}: {len(rows)} lines, {sum(r[1] for r in rows if r[7] != 'Loose')} parts "
          f"({sum(r[1] for r in rows if r[7] == 'THT')} THT) + "
          f"{sum(r[1] for r in rows if r[7] == 'Loose')} loose")


if __name__ == "__main__":
    main()
