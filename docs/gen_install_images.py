#!/usr/bin/env python3
"""Render the pictures of the installation guide (docs/installation.md).

KiCad draws the board (kicad-cli pcb render); this script adds the labels.
Every label is anchored to a footprint or pad position read from the board
with pcbnew, so the pictures follow the layout when parts move.

Run it with KiCad's own Python, which has both pcbnew and Pillow:

    "C:/Program Files/KiCad/10.0/bin/python.exe" docs/gen_install_images.py

Options:
    --board PATH   board to render (default hardware/pcb/welld.kicad_pcb)
    --out DIR      output folder (default docs/install)
    --fast         basic render quality (for a quick look)

The board, its project files and hardware/pcb/3dmodels are copied to a
temporary folder first, so nothing in the repository is touched. Writes:

    hero.png        3D view of the assembled board
    overview.png    top view, every user-facing part named
    wiring.png      field cables to the bottom-edge terminals
    cables_3d.png   3D close-up of the terminals and surge parts
    battery.png     18650 holder polarity
    corner.png      ESP32 corner: antenna socket, buttons, PROG header, jumpers
    testpoints.png  where the 15 test pads are
    mounting.png    outline, mounting holes and cable/antenna positions (mm)
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

import pcbnew
from PIL import Image, ImageDraw, ImageFont

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB_DIR = os.path.join(REPO, "hardware", "pcb")

# ---------------------------------------------------------------- styling
INK = (25, 42, 86)          # labels and leader lines
ACCENT = (226, 110, 20)     # target rings
PAPER = (255, 255, 255)
FAINT = (120, 128, 140)
WIRE = {"red": (210, 35, 35), "black": (25, 25, 25), "yellow": (235, 185, 0),
        "white": (250, 250, 250), "blue": (40, 90, 200), "grey": (150, 150, 150),
        "earth": (40, 150, 60)}


def font(size, bold=False):
    names = (["segoeuib.ttf", "arialbd.ttf", "DejaVuSans-Bold.ttf"] if bold
             else ["segoeui.ttf", "arial.ttf", "DejaVuSans.ttf"])
    for n in names:
        for d in ("C:/Windows/Fonts", "/usr/share/fonts/truetype/dejavu", "/Library/Fonts"):
            p = os.path.join(d, n)
            if os.path.exists(p):
                return ImageFont.truetype(p, size)
    return ImageFont.load_default(size)


# ---------------------------------------------------------------- KiCad
def kicad_cli():
    exe = "kicad-cli.exe" if os.name == "nt" else "kicad-cli"
    cand = [os.environ.get("KICAD_CLI", ""), os.path.join(os.path.dirname(sys.executable), exe),
            shutil.which("kicad-cli") or ""]
    for c in cand:
        if c and os.path.exists(c):
            return c
    sys.exit("kicad-cli not found: set KICAD_CLI")


def stage(board_path, tmp):
    """Copy the board, its project files and the project 3D models to tmp."""
    src = os.path.dirname(os.path.abspath(board_path))
    stem = os.path.splitext(os.path.basename(board_path))[0]
    for ext in (".kicad_pcb", ".kicad_pro", ".kicad_dru"):
        p = os.path.join(src, stem + ext)
        if os.path.exists(p):
            shutil.copy(p, os.path.join(tmp, "welld" + ext))
    models = os.path.join(src, "3dmodels")
    if not os.path.isdir(models):
        models = os.path.join(PCB_DIR, "3dmodels")
    shutil.copytree(models, os.path.join(tmp, "3dmodels"))
    return os.path.join(tmp, "welld.kicad_pcb")


def render(cli, board, out, w, h, quality, **kw):
    cmd = [cli, "pcb", "render", board, "-o", out, "--width", str(w), "--height", str(h),
           "--quality", quality, "--background", "transparent"]
    for k, v in kw.items():
        if v is True:
            cmd.append("--" + k)
        else:
            cmd += ["--" + k, str(v)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode or not os.path.exists(out):
        sys.exit("render failed: %s\n%s%s" % (" ".join(cmd), r.stdout, r.stderr))
    return Image.open(out).convert("RGBA")


def on_paper(img, bg=PAPER):
    base = Image.new("RGBA", img.size, bg + (255,))
    base.alpha_composite(img)
    return base.convert("RGB")


def alpha_bbox(img):
    return img.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox()


class Board:
    """Positions (mm) read from the board."""

    def __init__(self, path):
        b = pcbnew.LoadBoard(path)
        T = pcbnew.ToMM
        e = b.GetBoardEdgesBoundingBox()
        self.edge = (T(e.GetLeft()), T(e.GetTop()), T(e.GetRight()), T(e.GetBottom()))
        self.fp, self.pads, self.crt, self.val = {}, {}, {}, {}
        for f in b.GetFootprints():
            r = f.GetReference()
            self.fp[r] = (T(f.GetPosition().x), T(f.GetPosition().y))
            self.val[r] = f.GetValue()
            self.pads[r] = {p.GetNumber(): (T(p.GetPosition().x), T(p.GetPosition().y))
                            for p in f.Pads() if p.GetNumber()}
            c = f.GetCourtyard(pcbnew.F_CrtYd)
            if c.OutlineCount():
                bb = c.BBox()
                self.crt[r] = (T(bb.GetLeft()), T(bb.GetTop()), T(bb.GetRight()), T(bb.GetBottom()))
        # the bare board (no 3D models) gives the render's mm -> pixel scale
        for f in b.GetFootprints():
            f.Models().clear()
        self.bare = path.replace(".kicad_pcb", "_bare.kicad_pcb")
        b.Save(self.bare)

    @property
    def size(self):
        l, t, r, b = self.edge
        return r - l, b - t


class View:
    """A picture of (part of) the board with a mm -> pixel map."""

    def __init__(self, img, ox, oy, s, x0, y0):
        self.img, self.ox, self.oy, self.s, self.x0, self.y0 = img, ox, oy, s, x0, y0

    def px(self, x, y):
        return (self.ox + (x - self.x0) * self.s, self.oy + (y - self.y0) * self.s)

    def crop(self, x0, y0, x1, y1, scale=None):
        a, b = self.px(x0, y0)
        c, d = self.px(x1, y1)
        im = self.img.crop((round(a), round(b), round(c), round(d)))
        s = self.s
        if scale:
            im = im.resize((round(im.width * scale / s), round(im.height * scale / s)), Image.LANCZOS)
            s = scale
        return View(im, 0, 0, s, x0, y0)

    def scaled(self, s):
        k = s / self.s
        im = self.img.resize((round(self.img.width * k), round(self.img.height * k)), Image.LANCZOS)
        return View(im, self.ox * k, self.oy * k, s, self.x0, self.y0)

    def padded(self, left=0, top=0, right=0, bottom=0, bg=PAPER):
        im = Image.new("RGB", (self.img.width + left + right, self.img.height + top + bottom), bg)
        im.paste(self.img, (left, top))
        return View(im, self.ox + left, self.oy + top, self.s, self.x0, self.y0)


# ---------------------------------------------------------------- drawing
def text_size(d, s, f):
    l, t, r, b = d.textbbox((0, 0), s, font=f)
    return r - l, b - t


def label_box(d, x, y, lines, align, f_title, f_body, pad=14):
    """Draw a label box; (x, y) is the anchor: left/right edge middle. Returns box."""
    fonts = [f_title] + [f_body] * (len(lines) - 1)
    sizes = [text_size(d, s, f) for s, f in zip(lines, fonts)]
    w = max(sw for sw, _ in sizes) + 2 * pad
    lh = [max(sh, f.size) + 6 for (_, sh), f in zip(sizes, fonts)]
    h = sum(lh) + 2 * pad - 6
    x0 = x if align == "l" else x - w
    y0 = y - h / 2
    d.rounded_rectangle((x0, y0, x0 + w, y0 + h), radius=10, fill=PAPER, outline=INK, width=3)
    yy = y0 + pad
    for s, f, hh in zip(lines, fonts, lh):
        d.text((x0 + pad, yy), s, font=f, fill=INK if f is f_title else (40, 40, 40))
        yy += hh
    return (x0, y0, x0 + w, y0 + h)


def ring(d, p, r=16, color=ACCENT, width=5):
    d.ellipse((p[0] - r, p[1] - r, p[0] + r, p[1] + r), outline=color, width=width)


def callouts(view, items, left_x, right_x, f_title, f_body, gap=18, top=20, bottom_row=None):
    """items: (mm point, side 'l'|'r'|'b', [title, line...]). Side labels stack
    in the margins at their target's height, pushed apart so none overlap;
    'b' labels share one row below the board, in target order, so the
    leader lines fan out without crossing. bottom_row = (y_px, x_min, x_max)."""
    d = ImageDraw.Draw(view.img)
    H = view.img.height

    def height(lines):
        fonts = [f_title] + [f_body] * (len(lines) - 1)
        return sum(max(text_size(d, s, f)[1], f.size) + 6 for s, f in zip(lines, fonts)) + 22

    for side in ("l", "r"):
        # a target further out gets the higher label, so leaders don't cross
        key = (lambda it: (view.px(*it[0])[1], view.px(*it[0])[0] * (1 if side == "l" else -1)))
        group = sorted([it for it in items if it[1] == side], key=key)
        heights = [height(lines) for _, _, lines in group]
        ys = [view.px(*it[0])[1] for it in group]
        # push down to clear the previous label, then back up from the bottom
        for i in range(len(ys)):
            lo = top + heights[i] / 2 if i == 0 else ys[i - 1] + heights[i - 1] / 2 + gap + heights[i] / 2
            ys[i] = max(ys[i], lo)
        for i in reversed(range(len(ys))):
            hi = H - 20 - heights[i] / 2 if i == len(ys) - 1 else ys[i + 1] - heights[i + 1] / 2 - gap - heights[i] / 2
            ys[i] = min(ys[i], hi)
        for (pt, _, lines), y in zip(group, ys):
            p = view.px(*pt)
            ax = left_x if side == "l" else right_x
            d.line([(ax, y), (ax + (30 if side == "l" else -30), y), p], fill=INK, width=4)
            ring(d, p)
            label_box(d, ax, y, lines, "r" if side == "l" else "l", f_title, f_body)

    group = sorted([it for it in items if it[1] == "b"], key=lambda it: view.px(*it[0])[0])
    if group:
        y_row, x_min, x_max = bottom_row
        n = len(group)
        slot = (x_max - x_min) / n
        for i, (pt, _, lines) in enumerate(group):
            p = view.px(*pt)
            cx = x_min + slot * (i + 0.5)
            w = max(text_size(d, s, f)[0] for s, f in zip(lines, [f_title] + [f_body] * 3)) + 28
            elbow = y_row - 70
            d.line([p, (p[0], elbow), (cx, y_row)], fill=INK, width=4, joint="curve")
            ring(d, p)
            label_box(d, cx - w / 2, y_row + height(lines) / 2, lines, "l", f_title, f_body)


# ---------------------------------------------------------------- pictures
def overview(top, B, out):
    v = top.scaled(18.0).padded(left=900, right=900, top=40, bottom=420)
    ft, fb = font(44, True), font(34)
    p = B.pads
    items = [
        (B.fp["J13"], "l", ["USB-C (J13)", "charging + firmware / console"]),
        ((150.0, B.fp["J8"][1]), "l", ["I2C / GPIO headers (J8, J9)", "not fitted - expansion only"]),
        (B.fp["H3"], "l", ["Mounting holes, M3", "4 places (orange rings)"]),
        (B.fp["TP11"], "l", ["Test pads (TPx)", "see the test-point table"]),
        (p["BT1"]["1"], "l", ["18650 cell: + end", "positive cap here"]),
        ((194.2, 55.6), "r", ["Antenna socket (W.FL)", "pigtail to the SMA on the case"]),
        (B.fp["TP13"], "r", ["FACTORY_RESET pad (TP13)", "see Factory reset"]),
        (B.fp["J10"], "r", ["PROG header (J10)", "UART: TX RX GND 3V3 BOOT EN"]),
        (B.fp["SW2"], "r", ["BOOT button (SW2)"]),
        (B.fp["SW1"], "r", ["RESET button (SW1)"]),
        (B.fp["D4"], "r", ["Status LED (D4)", "flashes at each wakeup"]),
        (p["BT1"]["2"], "r", ["18650 cell: - end", "flat end here"]),
        (B.pads["J12"]["1"], "b", ["SOLAR (J12)", "+ / -"]),
        (B.pads["J7"]["2"], "b", ["SPARE (J7)", "optional sensor"]),
        (B.pads["J6"]["2"], "b", ["TEMP PROBE (J6)", "DS18B20"]),
        (B.fp["H5"], "b", ["EARTH (H5)", "M4 lug"]),
        (B.pads["J4"]["2"], "b", ["4-20mA IN 1 (J4)", "transducer"]),
        (B.pads["J5"]["2"], "b", ["4-20mA IN 2 (J5)", "optional: enable LOOP2"]),
    ]
    l0 = v.px(B.edge[0], 0)[0] - 60
    r0 = v.px(B.edge[2], 0)[0] + 60
    yb = v.px(0, B.edge[3])[1]
    callouts(v, items, l0, r0, ft, fb, bottom_row=(yb + 170, l0 - 340, r0 + 340))
    d = ImageDraw.Draw(v.img)
    for h in ("H1", "H2", "H4"):
        ring(d, v.px(*B.fp[h]))
    v.img.save(out, optimize=True)


def wiring(top, B, out):
    l, t, r, b = B.edge
    v = top.crop(l, 133.0, r, b, scale=22.0)
    plug_mm, fan_px, box_h = 9.0, 110, 330
    v = v.padded(top=10, bottom=round(plug_mm * v.s) + fan_px + 110 + box_h + 30)
    d = ImageDraw.Draw(v.img)
    ft, fb, fs = font(34, True), font(28), font(26)
    edge_y = v.px(0, b)[1]
    plug_y = edge_y + plug_mm * v.s
    # mating plugs (not modelled): a block below each header
    for ref in ("J12", "J7", "J6", "J4", "J5"):
        x0, _, x1, _ = B.crt[ref]
        a = v.px(x0 + 0.6, b)[0]
        c = v.px(x1 - 0.6, b)[0]
        d.rectangle((a, edge_y - 4, c, plug_y), fill=(170, 225, 185), outline=(60, 140, 90), width=3)
    gx = v.px(B.crt["J12"][2], 0)[0] + 12
    for k, s in enumerate(("mating plugs:", "Phoenix", "FMC 1,5")):
        d.text((gx, edge_y + 20 + k * 32), s, font=fs, fill=FAINT)

    W = v.img.width
    n, gap = 6, 20
    bw = (W - 40 - gap * (n - 1)) / n
    box_top = plug_y + fan_px + 110
    boxes = [
        ("J12", "Solar panel", ["6 V nominal", "Voc max 10 V"],
         [("+ (red)", "red", "1"), ("- (black)", "black", "2")]),
        ("J7", "Spare (optional)", ["max 5 mA at 3V3"],
         [("3V3: supply", "red", "1"), ("SIG: to GPIO3", "blue", "2"), ("GND", "black", "3")]),
        ("J6", "DS18B20 probe", ["optional, colours vary"],
         [("3V3: red", "red", "1"), ("DQ: yellow/white", "yellow", "2"), ("GND: black", "black", "3")]),
        ("H5", "Earth", ["steel casing only,", "4 mm2 / 12 AWG+"], [("green/yellow", "earth", None)]),
        ("J4", "Transducer 1", ["2-wire 4-20 mA"],
         [("+V: supply +", "red", "1"), ("SIG: signal -", "black", "2"), ("GND: shield", "grey", "3")]),
        ("J5", "Transducer 2", ["optional, as J4", "(firmware: LOOP2 option)"],
         [("+V: supply +", "red", "1"), ("SIG: signal -", "black", "2"), ("GND: shield", "grey", "3")]),
    ]
    for i, (ref, title, lines, wires) in enumerate(boxes):
        bx0 = 20 + i * (bw + gap)
        optional = ref in ("J7", "J6", "H5", "J5")
        k = len(wires)
        for j, (name, col, pad) in enumerate(wires):
            ex = bx0 + bw * (j + 1) / (k + 1)
            if pad is None:  # earth: from the lug straight down past the headers
                sx, sy = v.px(*B.fp[ref])
                pts = [(sx, sy), (sx, plug_y + fan_px), (ex, box_top)]
            else:
                sx = v.px(*B.pads[ref][pad])[0]
                pts = [(sx, plug_y), (sx, plug_y + fan_px), (ex, box_top)]
            if col in ("yellow", "grey", "earth"):
                d.line(pts, fill=(60, 60, 60), width=13, joint="curve")
            d.line(pts, fill=WIRE[col], width=9, joint="curve")
            if col == "earth":  # yellow stripes on green
                a, c = pts[-2], pts[-1]
                for q in range(1, 24, 2):
                    t0, t1 = q / 24, (q + 1) / 24
                    d.line([(a[0] + (c[0] - a[0]) * t0, a[1] + (c[1] - a[1]) * t0),
                            (a[0] + (c[0] - a[0]) * t1, a[1] + (c[1] - a[1]) * t1)],
                           fill=WIRE["yellow"], width=9)
        d.rounded_rectangle((bx0, box_top, bx0 + bw, box_top + box_h), radius=12, fill=PAPER,
                            outline=FAINT if optional else INK, width=4)
        yy = box_top + 16
        d.text((bx0 + 16, yy), title, font=ft, fill=INK)
        yy += ft.size + 12
        for s in lines:
            d.text((bx0 + 16, yy), s, font=fb, fill=(40, 40, 40))
            yy += fb.size + 8
        yy += 6
        for name, col, _ in wires:
            d.rectangle((bx0 + 16, yy + 6, bx0 + 46, yy + 26), fill=WIRE[col], outline=(60, 60, 60), width=2)
            d.text((bx0 + 56, yy), name, font=fb, fill=(40, 40, 40))
            yy += fb.size + 8
    v.img.save(out, optimize=True)


def battery(top, B, out):
    l, _, r, _ = B.edge
    cy = B.fp["BT1"][1]
    v = top.crop(l, cy - 16, r, cy + 16, scale=20.0).padded(top=150, bottom=150)
    d = ImageDraw.Draw(v.img)
    ft, fb = font(44, True), font(34)
    plus, minus = B.pads["BT1"]["1"], B.pads["BT1"]["2"]
    for pt, lines, side in ((plus, ["+ end: positive cap", "(button top of the cell)"], "l"),
                            (minus, ["- end: flat base", "of the cell"], "r")):
        p = v.px(*pt)
        ring(d, p, r=26)
        x = p[0] + (40 if side == "l" else -40)
        box = label_box(d, x, 75, lines, "l" if side == "l" else "r", ft, fb)
        d.line([((box[0] + box[2]) / 2, box[3]), p], fill=INK, width=4)
        ring(d, p, r=26)
    msg = "Li-ion 18650 only (3.6-3.7 V). Never LiFePO4 (3.2 V): both chargers charge to 4.2 V."
    tw, _ = text_size(d, msg, fb)
    d.text(((v.img.width - tw) / 2, v.img.height - 100), msg, font=fb, fill=(170, 30, 30))
    v.img.save(out, optimize=True)


def corner(top, B, out):
    x0, y0 = 183.0, B.edge[1]
    v = top.crop(x0, y0, B.edge[2], 84.0, scale=34.0).padded(left=900, right=820, top=30, bottom=30)
    ft, fb = font(42, True), font(32)
    items = [
        ((194.2, 55.6), "l", ["W.FL antenna socket", "push the pigtail on straight"]),
        ((B.fp["U6"][0], 61.5), "l", ["ESP32-C6 module (U6)"]),
        (B.fp["SW1"], "l", ["RESET (SW1)"]),
        (B.fp["D4"], "l", ["Status LED (D4)"]),
        (B.fp["SJ3"], "l", ["SJ3 LED_DIS", "cut the trace: LED stays off"]),
        (B.fp["SJ4"], "r", ["SJ4 / SJ5 UART links", "bridged: UART on PROG header"]),
        (B.fp["TP13"], "r", ["TP13 FACTORY_RESET", "short to GND during reset"]),
        (B.fp["J10"], "r", ["PROG header (J10)", "TX RX GND 3V3 BOOT EN", "1.27 mm pitch"]),
        (B.fp["SW2"], "r", ["BOOT (SW2)", "hold + RESET = download mode"]),
        (B.fp["TP4"], "r", ["TP4 GND"]),
    ]
    callouts(v, items, v.px(x0, 0)[0] - 40, v.px(B.edge[2], 0)[0] + 40, ft, fb)
    v.img.save(out, optimize=True)


def testpoints(top, B, out):
    v = top.scaled(16.0).padded(left=40, right=40, top=40, bottom=40)
    im = v.img.convert("RGBA")
    veil = Image.new("RGBA", im.size, (255, 255, 255, 110))
    im.alpha_composite(veil)
    v.img = im.convert("RGB")
    d = ImageDraw.Draw(v.img)
    f = font(36, True)
    for i in range(1, 16):
        ref = "TP%d" % i
        p = v.px(*B.fp[ref])
        ring(d, p, r=24, width=6)
        tw, th = text_size(d, ref, f)
        x, y = p[0] + 30, p[1] - 22
        if ref == "TP8" or x + tw > v.img.width - 10:
            x = p[0] - 30 - tw - 16
        d.rounded_rectangle((x - 6, y - 4, x + tw + 10, y + th + 14), radius=8, fill=ACCENT)
        d.text((x + 2, y), ref, font=f, fill=PAPER)
    v.img.save(out, optimize=True)


def mounting(top, B, out):
    l, t, r, b = B.edge
    v = top.scaled(14.0).padded(left=260, right=300, top=200, bottom=330)
    im = v.img.convert("RGBA")
    a, c = v.px(l, t), v.px(r, b)
    veil = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(veil).rectangle((a[0], a[1], c[0], c[1]), fill=(255, 255, 255, 150))
    im.alpha_composite(veil)
    v.img = im.convert("RGB")
    d = ImageDraw.Draw(v.img)
    f, fb = font(30), font(34, True)
    ox, oy = round(l), round(b)  # origin: bottom-left corner (the fab origin)

    def X(x):
        return x - ox

    def Y(y):
        return oy - y

    def dim_h(x0, x1, y_px, txt):
        p0, p1 = (v.px(x0, 0)[0], y_px), (v.px(x1, 0)[0], y_px)
        d.line([p0, p1], fill=INK, width=3)
        for p in (p0, p1):
            d.line([(p[0], p[1] - 14), (p[0], p[1] + 14)], fill=INK, width=3)
        tw, th = text_size(d, txt, f)
        d.rectangle(((p0[0] + p1[0]) / 2 - tw / 2 - 6, y_px - th - 18, (p0[0] + p1[0]) / 2 + tw / 2 + 6, y_px - 8),
                    fill=PAPER)
        d.text(((p0[0] + p1[0]) / 2 - tw / 2, y_px - th - 16), txt, font=f, fill=INK)

    def dim_v(y0, y1, x_px, txt):
        p0, p1 = (x_px, v.px(0, y0)[1]), (x_px, v.px(0, y1)[1])
        d.line([p0, p1], fill=INK, width=3)
        for p in (p0, p1):
            d.line([(p[0] - 14, p[1]), (p[0] + 14, p[1])], fill=INK, width=3)
        tw, th = text_size(d, txt, f)
        d.rectangle((x_px - tw - 26, (p0[1] + p1[1]) / 2 - th / 2 - 6, x_px - 10, (p0[1] + p1[1]) / 2 + th / 2 + 8),
                    fill=PAPER)
        d.text((x_px - tw - 20, (p0[1] + p1[1]) / 2 - th / 2), txt, font=f, fill=INK)

    dim_h(l, r, v.px(0, t)[1] - 110, "%.0f mm" % (r - l))
    dim_v(t, b, v.px(l, 0)[0] - 40, "%.0f mm" % (b - t))

    def mark(pt, txt, dx=26, dy=-20):
        p = v.px(*pt)
        ring(d, p, r=20, width=5)
        tw, th = text_size(d, txt, f)
        x = p[0] + dx if dx > 0 else p[0] + dx - tw
        d.rectangle((x - 6, p[1] + dy - 4, x + tw + 6, p[1] + dy + th + 10), fill=PAPER, outline=ACCENT, width=2)
        d.text((x, p[1] + dy), txt, font=f, fill=INK)

    for h in ("H1", "H2", "H3", "H4"):
        x, y = B.fp[h]
        mark((x, y), "%s M3 (%.1f, %.1f)" % (h, X(x), Y(y)), dx=26 if x < (l + r) / 2 else -26)
    x, y = B.fp["H5"]
    mark((x, y), "H5 earth lug M4 (%.1f, %.1f)" % (X(x), Y(y)), dy=-60)
    x, y = B.fp["J13"]
    mark((l, y), "USB-C centre: %.1f mm up" % Y(y), dx=40)
    mark((194.2, 55.6), "W.FL (%.1f, %.1f)" % (X(194.2), Y(55.6)), dx=-26, dy=26)
    # terminal centres along the bottom edge
    yb = v.px(0, b)[1]
    for ref in ("J12", "J7", "J6", "J4", "J5"):
        x0, _, x1, _ = B.crt[ref]
        xc = (B.pads[ref]["1"][0] + B.pads[ref][sorted(B.pads[ref])[-1]][0]) / 2
        p = v.px(xc, b)
        d.line([(p[0], yb + 10), (p[0], yb + 60)], fill=INK, width=3)
        s = "%s %.1f" % (ref, X(xc))
        tw, th = text_size(d, s, f)
        d.text((p[0] - tw / 2, yb + 66), s, font=f, fill=INK)
    notes = ["Origin (0, 0) = bottom-left board corner, x right, y up; positions are hole / part centres (mm).",
             "Cable plugs leave the bottom edge, USB-C the left edge. All parts on the top side;",
             "tallest: the 18650 holder with its cell, about 21 mm. Board 1.6 mm thick."]
    for k, s in enumerate(notes):
        d.text((v.px(l, 0)[0] - 200, yb + 140 + k * 42), s, font=font(28), fill=(40, 40, 40))
    v.img.save(out, optimize=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--board", default=os.path.join(PCB_DIR, "welld.kicad_pcb"))
    ap.add_argument("--out", default=os.path.join(REPO, "docs", "install"))
    ap.add_argument("--fast", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    cli = kicad_cli()
    q = "basic" if a.fast else "high"
    tmp = tempfile.mkdtemp(prefix="welld_install_")
    try:
        board = stage(a.board, tmp)
        B = Board(board)
        N = 4000
        bare = render(cli, B.bare, os.path.join(tmp, "bare.png"), N, N, "basic", side="top")
        full = render(cli, board, os.path.join(tmp, "top.png"), N, N, q, side="top")
        bl, bt, br, bb = alpha_bbox(bare)
        w, h = B.size
        s = ((br - bl) / w + (bb - bt) / h) / 2
        top = View(on_paper(full), bl, bt, s, B.edge[0], B.edge[1])
        print("top view: %.2f px/mm" % s)

        overview(top, B, os.path.join(a.out, "overview.png"))
        wiring(top, B, os.path.join(a.out, "wiring.png"))
        battery(top, B, os.path.join(a.out, "battery.png"))
        corner(top, B, os.path.join(a.out, "corner.png"))
        testpoints(top, B, os.path.join(a.out, "testpoints.png"))
        mounting(top, B, os.path.join(a.out, "mounting.png"))

        # 3D views: KiCad's own renders, cropped to their content
        views = {
            "hero.png": dict(rotate="-50,0,-25", zoom=0.8, perspective=True),
            "cables_3d.png": dict(rotate="-55,0,0", pivot="0,-4.2,0", zoom=1.7, perspective=True),
        }
        for name, kw in views.items():
            im = render(cli, board, os.path.join(tmp, name), 2400, 1500, q, **kw)
            box = alpha_bbox(im)
            if box:
                im = im.crop((max(0, box[0] - 30), max(0, box[1] - 30),
                              min(im.width, box[2] + 30), min(im.height, box[3] + 30)))
            on_paper(im).save(os.path.join(a.out, name), optimize=True)
        print("wrote", ", ".join(sorted(os.listdir(a.out))))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
