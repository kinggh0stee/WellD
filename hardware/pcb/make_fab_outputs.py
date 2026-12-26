#!/usr/bin/env python3
"""Build the PCBWay order package from the saved board and schematic.

Usage:  python3 make_fab_outputs.py [--kicad-cli PATH] [--out DIR]

Writes a fresh pcbway_production/ (gitignored; the folder is emptied first):
  welld-gerbers.zip   copper F/In1/In2/B, mask, paste, silkscreen, outline,
                      plated and non-plated Excellon drills with drill maps,
                      job file; all on the board's drill/place origin
  welld-pos.csv       placement (CPL), both sides, mm, DNP parts and the
                      mounting/earth holes (H*) excluded
  pcbway_bom.csv      turnkey BOM from make_pcbway_bom.py
  welld-drc.json      the DRC report the package was checked against

It refuses to finish when KiCad DRC reports an error or an unconnected item,
when a required file is missing or empty, when the BOM and the position file
disagree (fiducials excepted: they are placed-for-reference only), or when a
DNP part, test point or solder jumper reaches the BOM or the position file.
Run fab_prep.py on the board (once) before the first package.
"""
import argparse
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
BOARD = os.path.join(HERE, "welld.kicad_pcb")
DNP = ("C4", "C6", "C20", "R22", "J8", "J9")
LAYERS = ("F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,"
          "F.Mask,B.Mask,Edge.Cuts")
DEFAULT_CLI = r"C:/Program Files/KiCad/10.0/bin/kicad-cli.exe"


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("FAILED: %s\n%s%s" % (" ".join(cmd), r.stdout, r.stderr))


def fail(msg):
    sys.exit("REFUSED: " + msg)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kicad-cli", default=shutil.which("kicad-cli") or DEFAULT_CLI)
    ap.add_argument("--out", default=os.path.join(HERE, "pcbway_production"))
    ap.add_argument("--board", default=BOARD, help="board file (default: the saved welld.kicad_pcb)")
    a = ap.parse_args()
    cli, out, board = a.kicad_cli, a.out, a.board

    if os.path.isdir(out):
        shutil.rmtree(out)
    gdir = os.path.join(out, "gerbers")
    os.makedirs(gdir)

    # 1. DRC on the board with its zones refilled, and the refilled board saved:
    # the Gerber export plots the fills stored in the file, so a pour that is
    # older than a track or part next to it would otherwise short to it.
    drc = os.path.join(out, "welld-drc.json")
    run([cli, "pcb", "drc", board, "--format", "json", "--refill-zones",
         "--save-board", "--severity-all", "-o", drc])
    d = json.load(open(drc, encoding="utf-8"))
    errors = [v for v in d["violations"] if v["severity"] == "error"]
    if errors or d.get("unconnected_items"):
        fail("DRC: %d errors, %d unconnected (see %s)" % (
            len(errors), len(d.get("unconnected_items", [])), drc))
    warns = {}
    for v in d["violations"]:
        warns[v["type"]] = warns.get(v["type"], 0) + 1

    # 2. Gerbers and drills on the drill/place origin.
    run([cli, "pcb", "export", "gerbers", board, "-o", gdir + os.sep, "--layers", LAYERS,
         "--subtract-soldermask", "--use-drill-file-origin"])
    run([cli, "pcb", "export", "drill", board, "-o", gdir + os.sep, "--format", "excellon",
         "--excellon-separate-th", "--excellon-units", "mm", "--drill-origin", "plot",
         "--generate-map", "--map-format", "gerberx2"])

    # 3. Placement file and BOM.
    pos = os.path.join(out, "welld-pos.csv")
    run([cli, "pcb", "export", "pos", board, "-o", pos, "--format", "csv", "--units", "mm",
         "--side", "both", "--exclude-dnp", "--use-drill-file-origin"])
    bom = os.path.join(out, "pcbway_bom.csv")
    run([sys.executable, "-I", os.path.join(HERE, "make_pcbway_bom.py"),
         "--kicad-cli", cli, "-o", bom])

    # 4. Checks.
    expected = ["welld-%s" % n for n in (
        "F_Cu.gtl", "In1_Cu.g1", "In2_Cu.g2", "B_Cu.gbl", "F_Mask.gts", "B_Mask.gbs",
        "F_Paste.gtp", "F_Silkscreen.gto", "B_Silkscreen.gbo", "Edge_Cuts.gm1",
        "PTH.drl", "NPTH.drl", "job.gbrjob")]
    for f in expected:
        p = os.path.join(gdir, f)
        if not os.path.isfile(p) or os.path.getsize(p) == 0:
            fail("missing or empty: " + f)
    for p in (pos, bom):
        if os.path.getsize(p) == 0:
            fail("empty: " + p)

    # Mounting holes and the M4 earth lug (H*) are plated holes with nothing to
    # place. fab_prep.py flags H5 "exclude from position files", but Update PCB
    # from Schematic (F8) clears that flag again (the symbol has no such
    # setting), so the hole lines are dropped here by reference instead of
    # trusting the board attribute. Raw lines are kept as kicad-cli wrote them.
    with open(pos, encoding="utf-8", newline="") as f:
        lines = f.read().splitlines(keepends=True)
    kept = [l for l in lines if not re.match(r'^"?H\d+"?,', l)]
    if len(kept) != len(lines):
        with open(pos, "w", encoding="utf-8", newline="") as f:
            f.writelines(kept)
    with open(pos, encoding="utf-8") as f:
        prow = list(csv.DictReader(f))
    placed = {r["Ref"] for r in prow}
    if any(float(r["PosX"]) < 0 or float(r["PosY"]) < 0 for r in prow):
        fail("negative placement coordinates: run fab_prep.py (drill/place origin)")
    with open(bom, encoding="utf-8") as f:
        brow = list(csv.DictReader(f))
    in_bom = set()
    loose = [r for r in brow if r["Type"] == "Loose"]
    for r in brow:
        if r["Type"] == "Loose":
            continue   # shipped with the boards, never placed
        in_bom.update(x for x in re.split(r"[,\s]+", r["Designator"].strip()) if x)
    fid = {r for r in placed if r.startswith("FID")}
    if placed - fid != in_bom:
        fail("BOM and position file disagree: only in POS %s, only in BOM %s" % (
            sorted(placed - fid - in_bom), sorted(in_bom - placed)))
    leaked = sorted(r for r in placed | in_bom
                    if r in DNP or re.match(r"^(TP|SJ|H)\d+$", r))
    if leaked:
        fail("DNP / test point / jumper / hole in the outputs: %s" % leaked)

    # 5. Zip the fab files.
    zpath = os.path.join(out, "welld-gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gdir)):
            z.write(os.path.join(gdir, f), f)
    shutil.rmtree(gdir)

    sides = {}
    for r in prow:
        sides[r["Side"]] = sides.get(r["Side"], 0) + 1
    print("package: %s" % out)
    print("  welld-gerbers.zip  %d files" % len(zipfile.ZipFile(zpath).namelist()))
    print("  welld-pos.csv      %d placements %s (incl. %d fiducials)" % (
        len(prow), sides, len(fid)))
    print("  pcbway_bom.csv     %d lines, %d parts + %d loose items (%d lines, not assembled)" % (
        len(brow), len(in_bom), sum(int(r["Qty"]) for r in loose), len(loose)))
    print("  DRC: 0 errors, 0 unconnected; warnings %s" % (warns or "none"))


if __name__ == "__main__":
    main()
