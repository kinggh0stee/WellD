#!/usr/bin/env python3
"""Render the project footprints (WellD.pretty) to PNG for a visual check.

Usage:  python3 render_footprints.py [-o OUTDIR] [--fp NAME] [--kicad-cli PATH] [--browser PATH]

kicad-cli exports each footprint as SVG (copper, silkscreen, fab, courtyard),
then a headless Chromium browser (Edge or Chrome, already present on most
machines) screenshots it scaled up on a white background. No image-conversion
package is needed. PNGs land in OUTDIR (default: ./footprint_renders).
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LAYERS = "F.Cu,F.SilkS,F.Fab,F.CrtYd"


def first_existing(cands, what):
    for c in cands:
        if c and (os.path.exists(c) or shutil.which(c)):
            return shutil.which(c) or c
    sys.exit(f"{what} not found - pass it explicitly")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("-o", "--outdir", default=os.path.join(HERE, "footprint_renders"))
    ap.add_argument("--fp", help="render only this footprint")
    ap.add_argument("--kicad-cli")
    ap.add_argument("--browser")
    ap.add_argument("--width", type=int, default=1400)
    args = ap.parse_args()

    cli = first_existing([args.kicad_cli, "kicad-cli",
                          r"C:\Program Files\KiCad\10.0\bin\kicad-cli.exe",
                          "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"], "kicad-cli")
    browser = first_existing([args.browser,
                              r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
                              r"C:\Program Files\Google\Chrome\Application\chrome.exe",
                              "google-chrome", "chromium", "chromium-browser", "microsoft-edge",
                              "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"],
                             "Edge/Chrome/Chromium")
    out = os.path.abspath(args.outdir)
    os.makedirs(out, exist_ok=True)

    cmd = [cli, "fp", "export", "svg", os.path.join(HERE, "WellD.pretty"), "-o", out, "--layers", LAYERS]
    if args.fp:
        cmd += ["--fp", args.fp]
    subprocess.run(cmd, check=True, capture_output=True)

    for name in sorted(f[:-4] for f in os.listdir(out) if f.endswith(".svg")):
        html = os.path.join(out, name + ".html")
        with open(html, "w", encoding="utf-8") as f:
            f.write(f'<html><body style="margin:0;background:#fff">'
                    f'<img src="{name}.svg" style="width:{args.width}px"></body></html>')
        png = os.path.join(out, name + ".png")
        subprocess.run([browser, "--headless=new", "--disable-gpu", "--hide-scrollbars",
                        f"--window-size={args.width},{args.width // 2}", f"--screenshot={png}",
                        "file:///" + html.replace(os.sep, "/")], check=True, capture_output=True)
        os.remove(html)
        print(png)


if __name__ == "__main__":
    main()
