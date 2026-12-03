#!/usr/bin/env python3
"""WellD schematic checks — run after every schematic change.

KiCad's own engine does the work (kicad-cli, KiCad 10); this script only
decides what counts as a pass:

  1. ERC        `kicad-cli sch erc --severity-all` must report 0 violations.
  2. Netlist    KiCad's netlist export, normalised, must equal the reviewed
                netlist_golden.txt: every net with its pins and net class
                (welld.kicad_pro), every unconnected pin, every component with
                its value / footprint / DNP flag.
                A deliberate change is accepted by re-running with
                --update-netlist and committing the golden diff with the
                schematic change; review that diff like code.
  3. Footprints every symbol pin has a pad of the same number in its footprint
                (an unmatched pin silently loses its net at "Update PCB from
                Schematic"), and every named pad has a pin. Pins of type
                no_connect may lack a pad.

kicad-cli is found via $KICAD_CLI, PATH, or the default install location.
Footprints come from WellD.pretty (project) and the KiCad install's library
(override with $KICAD_FOOTPRINT_DIR); failing both, the pinned KiCad
footprint tag is downloaded once into ~/.cache/welld-kicad-footprints/.

Run:  python3 hardware/pcb/check.py [--update-netlist]
Exit code 0 = all three checks pass.
"""

import argparse
import difflib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT_SCH = os.path.join(HERE, "welld.kicad_sch")
GOLDEN = os.path.join(HERE, "netlist_golden.txt")
PROJECT_FP_LIB = ("WellD", os.path.join(HERE, "WellD.pretty"))

KICAD_TAG = "10.0.0"  # footprint-library tag for the download fallback
RAW = "https://gitlab.com/kicad/libraries/kicad-footprints/-/raw/{tag}/{lib}.pretty/{name}.kicad_mod"
CACHE = os.path.join(os.path.expanduser("~"), ".cache", "welld-kicad-footprints", KICAD_TAG)

KICAD_CLI_CANDIDATES = [
    r"C:\Program Files\KiCad\10.0\bin\kicad-cli.exe",
    "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli",
    "/usr/bin/kicad-cli",
]


# ---------------------------------------------------------------------------
# KiCad discovery
# ---------------------------------------------------------------------------

def find_kicad_cli():
    for cand in (os.environ.get("KICAD_CLI"), shutil.which("kicad-cli"), *KICAD_CLI_CANDIDATES):
        if cand and os.path.isfile(cand):
            return cand
    sys.exit("kicad-cli not found: install KiCad 10 or set $KICAD_CLI")


def find_footprint_dir(cli):
    env = os.environ.get("KICAD_FOOTPRINT_DIR") or os.environ.get("KICAD10_FOOTPRINT_DIR")
    bindir = os.path.dirname(os.path.realpath(cli))
    for cand in (env,
                 os.path.join(bindir, "..", "share", "kicad", "footprints"),         # Windows
                 os.path.join(bindir, "..", "SharedSupport", "footprints"),          # macOS
                 "/usr/share/kicad/footprints", "/usr/local/share/kicad/footprints"):  # Linux
        if cand and os.path.isdir(cand):
            return os.path.normpath(cand)
    return None  # -> download fallback


def run(cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


# ---------------------------------------------------------------------------
# 1. ERC
# ---------------------------------------------------------------------------

def check_erc(cli, tmp):
    out = os.path.join(tmp, "erc.json")
    _, log = run([cli, "sch", "erc", "--severity-all", "--format", "json", "-o", out, ROOT_SCH])
    if not os.path.exists(out):
        return [f"ERC did not run:\n{log}"]
    with open(out, encoding="utf-8") as f:
        report = json.load(f)
    problems = []
    for sheet in report.get("sheets", []):
        for v in sheet.get("violations", []):
            items = "; ".join(i.get("description", "") for i in v.get("items", []))
            problems.append(f"{sheet.get('path', '?')} {v['severity']} {v['type']}: "
                            f"{v['description']} [{items}]")
    return problems


# ---------------------------------------------------------------------------
# 2. Netlist vs golden
# ---------------------------------------------------------------------------

def natural(s):
    return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", s)]


def export_netlist(cli, tmp):
    out = os.path.join(tmp, "welld.xml")
    _, log = run([cli, "sch", "export", "netlist", "--format", "kicadxml", "-o", out, ROOT_SCH])
    if not os.path.exists(out):
        sys.exit(f"netlist export failed:\n{log}")
    warnings = [ln for ln in log.splitlines() if "warning" in ln.lower() or "error" in ln.lower()]
    return ET.parse(out).getroot(), warnings


def libpart_pins(root):
    """(lib, part) -> {pin number: (name, electrical type)}"""
    out = {}
    for lp in root.iter("libpart"):
        out[(lp.get("lib"), lp.get("part"))] = {
            p.get("num"): (p.get("name") or "", p.get("type") or "") for p in lp.iter("pin")}
    return out


def comp_libpart(comp):
    src = comp.find("libsource")
    return (src.get("lib"), src.get("part"))


def normalise(root):
    pins = libpart_pins(root)
    comps = {c.get("ref"): c for c in root.iter("comp")}

    def label(ref, num):
        name = pins.get(comp_libpart(comps[ref]), {}).get(num, ("", ""))[0]
        return f"{ref}.{num}" if name in ("", "~", num) else f"{ref}.{num}({name})"

    lines = ["# WellD reviewed netlist — the intended connectivity of the board.",
             "# Generated from KiCad's netlist export by `check.py --update-netlist`;",
             "# never hand-edit. Review every diff to this file like a code change.",
             ""]
    for ref in sorted(comps, key=natural):
        c = comps[ref]
        dnp = any(p.get("name") == "dnp" for p in c.iter("property"))
        lines.append(f"COMP {ref} | {c.findtext('value', '')} | {c.findtext('footprint', '')}"
                     + (" | DNP" if dnp else ""))
    lines.append("")
    nets, unconnected = [], []
    for n in root.iter("net"):
        nodes = sorted(((x.get("ref"), x.get("pin")) for x in n.iter("node")),
                       key=lambda rp: (natural(rp[0]), natural(rp[1])))
        if n.get("name").startswith("unconnected-"):
            unconnected += [label(*rp) for rp in nodes]
        else:
            cls = n.get("class") or "Default"
            nets.append(f"NET {n.get('name')}" + ("" if cls == "Default" else f" [{cls}]")
                        + " | " + " ".join(label(*rp) for rp in nodes))
    lines += sorted(nets, key=natural)
    lines.append("")
    lines += [f"NC {p}" for p in sorted(unconnected, key=natural)]
    return "\n".join(lines) + "\n"


def check_netlist(root, warnings, update):
    problems = [f"kicad-cli: {w}" for w in warnings]
    text = normalise(root)
    if update:
        with open(GOLDEN, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"  wrote {os.path.relpath(GOLDEN)} - review and commit the diff")
        return problems
    if not os.path.exists(GOLDEN):
        return problems + [f"{os.path.relpath(GOLDEN)} missing — run with --update-netlist"]
    with open(GOLDEN, encoding="utf-8") as f:
        golden = f.read()
    if golden != text:
        diff = difflib.unified_diff(golden.splitlines(), text.splitlines(),
                                    "netlist_golden.txt", "schematic", lineterm="", n=0)
        problems.append("schematic differs from netlist_golden.txt "
                        "(intended? re-run with --update-netlist):\n    "
                        + "\n    ".join(diff))
    return problems


# ---------------------------------------------------------------------------
# 3. Symbol pins vs footprint pads
# ---------------------------------------------------------------------------

def footprint_file(fp, fp_dir):
    lib, name = fp.split(":", 1)
    if lib == PROJECT_FP_LIB[0]:
        return os.path.join(PROJECT_FP_LIB[1], name + ".kicad_mod")
    if fp_dir:
        return os.path.join(fp_dir, lib + ".pretty", name + ".kicad_mod")
    path = os.path.join(CACHE, lib + ".pretty", name + ".kicad_mod")
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        url = RAW.format(tag=KICAD_TAG, lib=urllib.parse.quote(lib),
                         name=urllib.parse.quote(name, safe=",.-_"))
        try:
            with urllib.request.urlopen(url, timeout=30) as r:
                data = r.read()
        except Exception:  # 404 = not in the library
            return path
        with open(path, "wb") as f:
            f.write(data)
    return path


def check_footprints(root, fp_dir):
    pins = libpart_pins(root)
    problems, checked = [], 0
    for c in root.iter("comp"):
        ref, fp = c.get("ref"), c.findtext("footprint", "")
        if not fp:
            problems.append(f"{ref}: no footprint assigned")
            continue
        path = footprint_file(fp, fp_dir)
        if not os.path.exists(path):
            problems.append(f"{ref}: footprint {fp} not found")
            continue
        with open(path, encoding="utf-8") as f:
            pads = set(re.findall(r'\(pad\s+"([^"]*)"', f.read())) - {""}
        sym = pins[comp_libpart(c)]
        no_pad = sorted((p for p, (_, t) in sym.items() if p not in pads and t != "no_connect"), key=natural)
        no_pin = sorted(pads - set(sym), key=natural)
        checked += 1
        if no_pad:
            problems.append(f"{ref} ({fp}): symbol pins without a pad: {no_pad}")
        if no_pin:
            problems.append(f"{ref} ({fp}): pads without a symbol pin: {no_pin}")
    return problems, checked


# ---------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--update-netlist", action="store_true",
                    help="rewrite netlist_golden.txt from the schematic (after a reviewed change)")
    args = ap.parse_args()

    cli = find_kicad_cli()
    fp_dir = find_footprint_dir(cli)
    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        root, warnings = export_netlist(cli, tmp)
        nets = sum(1 for n in root.iter("net") if not n.get("name").startswith("unconnected-"))
        comps = sum(1 for _ in root.iter("comp"))
        fp_problems, checked = check_footprints(root, fp_dir)
        results = [
            ("ERC", check_erc(cli, tmp), "0 violations"),
            ("netlist", check_netlist(root, warnings, args.update_netlist),
             f"{comps} components / {nets} nets match netlist_golden.txt"),
            ("footprints", fp_problems, f"{checked} symbols, every pin has its pad"),
        ]
    for name, problems, ok in results:
        if problems:
            failed = True
            print(f"FAIL {name}: {len(problems)} problem(s)")
            for p in problems:
                print("  -", p)
        else:
            print(f"ok   {name}: {ok}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
