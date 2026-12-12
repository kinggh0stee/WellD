"""Field-readable silkscreen for WellD (front side).

Adds what a technician needs at the wellhead, then tidies every label:
  - each cable terminal's name and pin names, in the strip between its
    gas-discharge tube and the terminal body;
  - the earth lug's name;
  - pin names at the I2C, GPIO and PROG headers;
  - battery polarity marks outside both ends of the 18650 holder;
  - the cell type (Li-ion only: the chargers would overcharge LiFePO4);
  - the board's name, revision and date (from the title block, filled in
    when empty) and a box for a hand-written serial number.
Then it runs silk_labels.tidy(): reference labels, plus the net or function
name beside each test point, button and solder jumper.

Run it in KiCad's PCB editor (Tools > Scripting Console), then save:

    exec(open(r"C:/Users/mrlit/Documents/GitHub/WellD/hardware/pcb/silk_field.py").read())

Re-running it is safe: everything it adds lives in the group "field_silk",
which it deletes and rebuilds. Edit > Undo does not cover it, so save first
and use File > Revert to back out. Standalone test on a copy:

    "C:/Program Files/KiCad/10.0/bin/python.exe" silk_field.py copy.kicad_pcb

Positions follow the parts' pads, so small moves carry the text along.
"""
import importlib.util
import os
import sys

import pcbnew

GROUP = "field_silk"
MM = pcbnew.FromMM

# Cable terminals: reference, terminal name, pin names in pin order.
TERMINALS = [
    ("J12", "SOLAR", ["+", "-"]),
    ("J7", "SPARE", ["3V3", "SIG", "GND"]),
    ("J6", "TEMP PROBE", ["3V3", "DQ", "GND"]),
    ("J4", "4-20mA IN 1", ["+V", "SIG", "GND"]),
    ("J5", "4-20mA IN 2", ["+V", "SIG", "GND"]),
]
# Above the pad row: the strip between the gas tubes' outline and the
# terminal body's outline (pads 157.5, tube silk ends 151.5, body 154.8).
TITLE_DY, PIN_DY = -5.15, -3.55

# Pin headers: reference, name, pin names, where the pin names go, where the name goes.
HEADERS = [
    ("J8", "I2C", ["3V3", "GND", "SDA", "SCL"], "above", "left"),
    ("J9", "GPIO", ["3V3", "GND", "0", "1", "2", "3", "20", "21"], "above", "right"),
    ("J10", "PROG", ["TX", "RX", "GND", "3V3", "BOOT", "EN"], "left", "above"),
]

BRAND = "gh0stee.com"
ID_BLOCK = (138.0, 126.3)  # left edge and first-line centre, mm (free board, checked 2026-12-06)

TITLE_BLOCK = {"title": "WellD Well-Level Monitor", "rev": "A", "date": "2026-12-06",
               "company": "WellD Project"}


def build(board):
    old = [g for g in board.Groups() if g.GetName() == GROUP]
    for g in old:
        items = list(g.GetItems())
        # Ungroup first: removing an item that still belongs to a group leaves
        # the board in a state where FindFootprintByReference() returns an
        # unusable object (seen on KiCad 10.0.8 when re-running this script).
        for it in items:
            g.RemoveItem(it)
        for it in items:
            board.Remove(it)
        board.Remove(g)
    # The brand text was first placed by hand outside the group (2026-12-12):
    # drop any loose copy so a re-run does not print it twice.
    for d in list(board.GetDrawings()):
        if d.GetClass() == "PCB_TEXT" and d.GetText() == BRAND and d.GetParentGroup() is None:
            board.Remove(d)

    group = pcbnew.PCB_GROUP(board)
    group.SetName(GROUP)
    board.Add(group)
    count = [0]

    def add(item):
        item.SetLayer(pcbnew.F_SilkS)
        board.Add(item)
        group.AddItem(item)
        count[0] += 1

    def text(s, x, y, h=1.0, w=None, th=0.15, hj="c", ang=0):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(s)
        t.SetTextSize(pcbnew.VECTOR2I(MM(w or h), MM(h)))
        t.SetTextThickness(MM(th))
        t.SetHorizJustify({"l": pcbnew.GR_TEXT_H_ALIGN_LEFT, "c": pcbnew.GR_TEXT_H_ALIGN_CENTER,
                           "r": pcbnew.GR_TEXT_H_ALIGN_RIGHT}[hj])
        t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
        t.SetTextAngleDegrees(ang)
        t.SetPosition(pcbnew.VECTOR2I(MM(x), MM(y)))
        add(t)

    def seg(x0, y0, x1, y1, w=0.15):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pcbnew.VECTOR2I(MM(x0), MM(y0)))
        s.SetEnd(pcbnew.VECTOR2I(MM(x1), MM(y1)))
        s.SetWidth(MM(w))
        add(s)

    def pads(ref):
        f = board.FindFootprintByReference(ref)
        ps = sorted(f.Pads(), key=lambda p: int(p.GetNumber()) if p.GetNumber().isdigit() else 0)
        return [(pcbnew.ToMM(p.GetPosition().x), pcbnew.ToMM(p.GetPosition().y)) for p in ps
                if p.GetNumber().isdigit()]

    # Cable terminals.
    for ref, name, pins in TERMINALS:
        pp = pads(ref)
        y = pp[0][1]
        text(name, (pp[0][0] + pp[-1][0]) / 2, y + TITLE_DY, th=0.18)
        for (x, _), pin in zip(pp, pins):
            text(pin, x, y + PIN_DY, w=0.85)
    h5 = board.FindFootprintByReference("H5")
    ty = pads("J6")[0][1] + PIN_DY  # the lug's pad reaches into the title line
    text("EARTH", pcbnew.ToMM(h5.GetPosition().x), ty, th=0.18)

    # Pin headers.
    for ref, name, pins, where, title in HEADERS:
        pp = pads(ref)
        for (x, y), pin in zip(pp, pins):
            if where == "above":
                text(pin, x, y - 2.2, w=0.75)
            else:  # left of a 1.27 mm pitch row
                text(pin, x - 1.7, y, h=0.8, w=0.7, hj="r")
        (x0, y0), (x1, y1) = pp[0], pp[-1]
        if title == "left":
            text(name, x0 - 1.8, y0, th=0.18, hj="r")
        elif title == "right":
            text(name, x1 + 1.8, y1, th=0.18, hj="l")
        else:
            text(name, x0, y0 - 2.0, w=0.8, th=0.18)

    # Battery polarity, outside both ends of the holder (its own marks are under the cell).
    (bx1, by1), (bx2, by2) = pads("BT1")[:2]
    px, py = bx1 - 2.4, by1 - 7.0
    seg(px - 1.0, py, px + 1.0, py, 0.3)
    seg(px, py - 1.0, px, py + 1.0, 0.3)
    mx, my = bx2 + 2.3, by2 - 7.0
    seg(mx - 1.0, my, mx + 1.0, my, 0.3)

    # The cell warning, under the holder where the cell goes in: both chargers
    # stop at 4.2 V, which would overcharge a 3.2 V LiFePO4 cell.
    holder = board.FindFootprintByReference("BT1").GetCourtyard(pcbnew.F_Cu).BBox()
    text("18650 Li-ion 3.7 V only - not LiFePO4", pcbnew.ToMM(holder.GetLeft()) + 1.0,
         pcbnew.ToMM(holder.GetBottom()) + 1.55, th=0.18, hj="l")

    # Identification block in the free area left of the 1-Wire stage:
    # name, revision, brand and date (KiCad fills them from the title block), serial box.
    tb = board.GetTitleBlock()
    if not tb.GetTitle():
        tb.SetTitle(TITLE_BLOCK["title"])
        tb.SetRevision(TITLE_BLOCK["rev"])
        tb.SetDate(TITLE_BLOCK["date"])
        tb.SetCompany(TITLE_BLOCK["company"])
    ix, iy = ID_BLOCK
    text("WellD", ix, iy, h=2.0, th=0.3, hj="l")
    text("rev ${REVISION}", ix + 9.0, iy + 0.4, th=0.18, hj="l")
    text(BRAND, ix + 21.2, iy + 0.4, h=1.2, th=0.18)
    text("well-level monitor", ix, iy + 2.3, hj="l")
    text("${ISSUE_DATE}", ix, iy + 4.0, hj="l")
    sy = iy + 6.9
    text("S/N", ix, sy, th=0.18, hj="l")
    box = pcbnew.PCB_SHAPE(board)
    box.SetShape(pcbnew.SHAPE_T_RECT)
    box.SetStart(pcbnew.VECTOR2I(MM(ix + 3.5), MM(sy - 1.2)))
    box.SetEnd(pcbnew.VECTOR2I(MM(ix + 16.5), MM(sy + 1.2)))
    box.SetWidth(MM(0.15))
    box.SetFilled(False)
    add(box)
    return count[0]


def _labels_module(board):
    here = os.path.dirname(board.GetFileName())
    spec = importlib.util.spec_from_file_location("silk_labels", os.path.join(here, "silk_labels.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run(board):
    n = build(board)
    removed, placed, hidden = _labels_module(board).tidy(board)
    print("field texts: %d; labels placed: %d, hidden: %d" % (n, placed, hidden))


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1].endswith(".kicad_pcb"):
        b = pcbnew.LoadBoard(sys.argv[1])
        run(b)
        b.Save(sys.argv[1])
    else:  # KiCad's scripting console
        run(pcbnew.GetBoard())
        pcbnew.Refresh()
