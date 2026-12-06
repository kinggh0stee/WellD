"""Tidy WellD's silkscreen reference labels.

Run inside KiCad's PCB editor (Tools > Scripting Console):

    exec(open(r"C:/Users/mrlit/Documents/GitHub/WellD/hardware/pcb/silk_labels.py").read())

It works on the open board through KiCad's own Python API, so the result
shows at once and Edit > Undo is not available for it: save first, and use
File > Revert if you don't like the result. It can also be run standalone
on a copy for testing:

    "C:/Program Files/KiCad/10.0/bin/python.exe" silk_labels.py copy.kicad_pcb

What it does, front-side footprints only:
  1. Deletes stray user texts reading "REF**" on the silkscreen (left on
     the DEGSON headers by the schematic import; the library footprints
     are correct).
  2. Sets every reference label to 1.0 mm high, 0.15 mm stroke, so it reads
     easily during diagnosis; a label with no room at 1.0 mm drops to 0.8 mm
     (PCBWay's minimum) before it is hidden.
  3. Moves each label to the nearest spot around its part where it touches
     no pad, no silkscreen line, no other label, stays clear of the board
     edge and has no other part nearer to it than its own (so it can't be
     read as a neighbour's); spots that sit over another part's body are used only if nothing
     else fits. Larger parts are placed first.
  4. Hides a label that has no free spot. It stays on the fabrication layer
     and in the assembly drawing; PCBWay places parts from the position
     file, not the silkscreen.
"""
import math
import sys

import pcbnew

MM = pcbnew.FromMM
TEXT_H = 1.0          # mm
TEXT_W_STROKE = 0.15  # mm
PAD_CLR = 0.15        # silk to exposed copper
SILK_CLR = 0.1        # silk to silk
EDGE_CLR = 0.4        # silk to board edge
STEP = 0.25           # candidate search step, mm
MAX_OFF = 2.5         # how far from the part's outline to look, mm
OWN_TOL = 0.15        # a label may be at most this much nearer another part (mm)
OWN_TOL_LOOSE = 0.6   # fallback before hiding a label (still beside its own part)
TEXT_H_MIN = 0.8      # last resort before hiding: PCBWay's minimum legible text
STAGES = ((TEXT_H, OWN_TOL), (TEXT_H, OWN_TOL_LOOSE), (TEXT_H_MIN, OWN_TOL), (TEXT_H_MIN, OWN_TOL_LOOSE))


def _body(f):
    """Pads plus fabrication outline: the part as a person sees it, without
    keep-out areas (U6's antenna keep-out would claim half the board)."""
    xs, ys = [], []
    for p in f.Pads():
        bb = p.GetBoundingBox()
        xs += [bb.GetLeft(), bb.GetRight()]; ys += [bb.GetTop(), bb.GetBottom()]
    for g in f.GraphicalItems():
        if g.GetLayer() == pcbnew.F_Fab and g.GetClass() == "PCB_SHAPE":
            bb = g.GetBoundingBox()
            xs += [bb.GetLeft(), bb.GetRight()]; ys += [bb.GetTop(), bb.GetBottom()]
    if not xs:
        return f.GetBoundingBox(False)
    return pcbnew.BOX2I(pcbnew.VECTOR2I(min(xs), min(ys)), pcbnew.VECTOR2L(max(xs) - min(xs), max(ys) - min(ys)))


def _dist(p, box):
    """Distance from point p to a box (0 inside)."""
    dx = max(box.GetLeft() - p.x, 0, p.x - box.GetRight())
    dy = max(box.GetTop() - p.y, 0, p.y - box.GetBottom())
    return math.hypot(dx, dy)


def _rect(box, grow=0.0):
    g = MM(grow)
    return pcbnew.SHAPE_RECT(box.GetX() - g, box.GetY() - g,
                             box.GetWidth() + 2 * g, box.GetHeight() + 2 * g)


def tidy(board):
    F = pcbnew.F_Cu
    S = pcbnew.F_SilkS
    edge = board.GetBoardEdgesBoundingBox()
    fps = [f for f in board.GetFootprints() if f.GetLayer() == F]

    stray = []
    for f in fps:
        for it in f.GraphicalItems():
            if it.GetClass() == "PCB_TEXT" and it.GetText() == "REF**" \
                    and it.GetLayer() in (pcbnew.F_SilkS, pcbnew.B_SilkS):
                stray.append((f, it))
    for f, it in stray:
        f.Remove(it)
    removed = len(stray)

    # Fixed obstacles: exposed front copper, and footprint silkscreen artwork.
    pads = [p for f in fps for p in f.Pads() if p.IsOnLayer(F)]
    pad_shapes = [(p.GetBoundingBox(), p.GetEffectiveShape(F)) for p in pads]
    art = []
    for f in board.GetFootprints():
        for it in f.GraphicalItems():
            if it.GetLayer() == S and it.GetClass() != "PCB_TEXT":
                art.append((it.GetBoundingBox(), it.GetEffectiveShape(S)))
    for it in board.GetDrawings():
        if it.GetLayer() == S:
            art.append((it.GetBoundingBox(), it.GetEffectiveShape(S)))
    # Physical outline (body and pads, no texts, no keep-out areas): labels
    # avoid sitting on another part, and no other part may be nearer.
    outline = {f.GetReference(): _body(f) for f in fps}
    bodies = outline
    placed = []  # bounding boxes of labels already placed

    tol = [OWN_TOL]

    def free(ref, box):
        if box.GetLeft() < edge.GetLeft() + MM(EDGE_CLR) or \
                box.GetRight() > edge.GetRight() - MM(EDGE_CLR) or \
                box.GetTop() < edge.GetTop() + MM(EDGE_CLR) or \
                box.GetBottom() > edge.GetBottom() - MM(EDGE_CLR):
            return False
        r_pad = _rect(box)
        for bb, sh in pad_shapes:
            if bb.Intersects(box.GetInflated(MM(PAD_CLR))) and sh.Collide(r_pad, MM(PAD_CLR)):
                return False
        for bb, sh in art:
            if bb.Intersects(box.GetInflated(MM(SILK_CLR))) and sh.Collide(r_pad, MM(SILK_CLR)):
                return False
        grown = box.GetInflated(MM(SILK_CLR))
        if any(grown.Intersects(o) for o in placed):
            return False
        # A label must read as its own part's: no other part may be nearer to it.
        c = box.GetCenter()
        own = _dist(c, outline[ref])
        return all(own <= _dist(c, o) + MM(tol[0]) for r, o in outline.items() if r != ref)

    def over_body(ref, box):
        return any(r != ref and b.Intersects(box) for r, b in bodies.items())

    def area(f):
        b = f.GetCourtyard(F).BBox() if f.GetCourtyard(F).OutlineCount() else f.GetBoundingBox(False)
        return b.GetWidth() * b.GetHeight()

    moved = hidden = 0
    for f in sorted(fps, key=area, reverse=True):
        ref = f.Reference()
        if ref.GetLayer() != S:
            continue
        ref.SetVisible(True)  # a previous run may have hidden it; reconsider every label
        ref.SetTextSize(pcbnew.VECTOR2I(MM(TEXT_H), MM(TEXT_H)))
        ref.SetTextThickness(MM(TEXT_W_STROKE))
        ref.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
        ref.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
        ref.SetKeepUpright(True)
        name = f.GetReference()
        body = bodies.get(name, f.GetBoundingBox(False))
        cx, cy = body.GetCenter().x, body.GetCenter().y
        best = None
        for size, tol[0] in STAGES:  # 1.0 mm strict, looser, then 0.8 mm
            ref.SetTextSize(pcbnew.VECTOR2I(MM(size), MM(size)))
            for ang in (0, 90):
                ref.SetTextAngleDegrees(ang)
                ref.SetPosition(pcbnew.VECTOR2I(cx, cy))
                tb = ref.GetBoundingBox()
                hw, hh = tb.GetWidth() / 2, tb.GetHeight() / 2
                n = int(MAX_OFF / STEP)
                for k in range(n + 1):
                    off = MM(k * STEP)
                    ring = []
                    # just outside each side of the part's outline, sliding along it
                    for side in ("top", "bottom", "left", "right"):
                        if side in ("top", "bottom"):
                            y = body.GetTop() - off - hh if side == "top" else body.GetBottom() + off + hh
                            span = max(0, (body.GetWidth() // 2) + MM(1))
                            xs = range(int(cx - span), int(cx + span) + 1, MM(STEP))
                            ring += [(x, y) for x in xs]
                        else:
                            x = body.GetLeft() - off - hw if side == "left" else body.GetRight() + off + hw
                            span = max(0, (body.GetHeight() // 2) + MM(1))
                            ys = range(int(cy - span), int(cy + span) + 1, MM(STEP))
                            ring += [(x, y) for y in ys]
                    for x, y in ring:
                        box = pcbnew.BOX2I(pcbnew.VECTOR2I(int(x - hw), int(y - hh)),
                                           pcbnew.VECTOR2L(int(2 * hw), int(2 * hh)))
                        if not free(name, box):
                            continue
                        d = math.hypot(x - cx, y - cy) + (MM(0.5) if ang == 90 else 0)
                        cost = d + (MM(50) if over_body(name, box) else 0)
                        if best is None or cost < best[0]:
                            best = (cost, ang, x, y, box)
                    if best and best[0] < MM(50):
                        break  # nearest ring with a clean spot wins
                if best and best[0] < MM(50) and ang == 0:
                    break  # horizontal fits: don't try vertical
            if best:
                break
        if best:
            _, ang, x, y, box = best
            ref.SetTextAngleDegrees(ang)
            ref.SetPosition(pcbnew.VECTOR2I(int(x), int(y)))
            placed.append(ref.GetBoundingBox())
            moved += 1
        else:
            ref.SetVisible(False)
            hidden += 1
    return removed, moved, hidden


if __name__ == "__main__" and len(sys.argv) > 1:
    b = pcbnew.LoadBoard(sys.argv[1])
    print("removed REF**: %d, placed: %d, hidden: %d" % tidy(b))
    b.Save(sys.argv[1])
else:
    b = pcbnew.GetBoard()
    print("removed REF**: %d, placed: %d, hidden: %d" % tidy(b))
    pcbnew.Refresh()
