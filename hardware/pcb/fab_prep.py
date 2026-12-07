"""Board-level preparation for the fab outputs (WellD, 4-layer board).

Three changes that live in the board file and that the Konnect tools cannot make:

1. Antenna keep-out on the inner layers. U6's placed copy had arrived while
   the board was 2-layer, so its antenna keep-out covered F.Cu and B.Cu only
   and the In1 GND / In2 VBAT planes ran under the antenna (which detunes the
   internal-antenna MINI-1; the fitted MINI-1U's antenna is off-board, but the
   board keeps the MINI-1 as a drop-in option). A board rule area with the
   same outline on In1.Cu/In2.Cu fixed that. Since U6 was refreshed from the
   library (2026-12-06) its own keep-out spans every copper layer again, so
   this rule area is now a harmless duplicate.
2. Drill/place file origin at the board's bottom-left corner, so the Gerbers,
   drill files and the placement (CPL) file share one origin with positive
   coordinates, which is what PCBWay's assembly import expects.
3. H5 (the M4 earth lug, a plated hole with no part to place) excluded from the
   position file; it is already absent from the BOM.

Run it in KiCad's PCB editor (Tools > Scripting Console), then save:

    exec(open(r"C:/Users/mrlit/Documents/GitHub/WellD/hardware/pcb/fab_prep.py").read())

Re-running it is safe: the rule area it made before is replaced. Standalone
test on a copy: "C:/Program Files/KiCad/10.0/bin/python.exe" fab_prep.py copy.kicad_pcb
"""
import sys

import pcbnew

NAME = "Antenna keep-out (inner layers)"


def antenna_keepout(board):
    for z in list(board.Zones()):
        if z.GetIsRuleArea() and z.GetZoneName() == NAME:
            board.Remove(z)
    u6 = board.FindFootprintByReference("U6")
    src = [z for z in u6.Zones() if z.GetIsRuleArea()]
    if not src:
        raise RuntimeError("U6 has no antenna rule area")
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    z.SetZoneName(NAME)
    layers = pcbnew.LSET()
    layers.AddLayer(pcbnew.In1_Cu)
    layers.AddLayer(pcbnew.In2_Cu)
    z.SetLayerSet(layers)
    z.SetDoNotAllowZoneFills(True)
    z.SetDoNotAllowTracks(True)
    z.SetDoNotAllowVias(True)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    z.Outline().Append(src[0].Outline())
    board.Add(z)
    bb = z.GetBoundingBox()
    return "antenna keep-out on In1/In2: %.1f,%.1f to %.1f,%.1f mm" % (
        pcbnew.ToMM(bb.GetLeft()), pcbnew.ToMM(bb.GetTop()),
        pcbnew.ToMM(bb.GetRight()), pcbnew.ToMM(bb.GetBottom()))


def fab_origin(board):
    # The outline's bounding box includes half the line width: snap to 0.1 mm.
    edge = board.GetBoardEdgesBoundingBox()
    snap = pcbnew.FromMM(0.1)
    origin = pcbnew.VECTOR2I(round(edge.GetLeft() / snap) * snap,
                             round(edge.GetBottom() / snap) * snap)
    board.GetDesignSettings().SetAuxOrigin(origin)
    return "drill/place origin: %.2f, %.2f mm (board bottom-left)" % (
        pcbnew.ToMM(origin.x), pcbnew.ToMM(origin.y))


def earth_lug(board):
    h5 = board.FindFootprintByReference("H5")
    h5.SetExcludedFromPosFiles(True)
    return "H5 excluded from the position file"


def run(board):
    msgs = [antenna_keepout(board), fab_origin(board), earth_lug(board)]
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    msgs.append("zones refilled")
    print("; ".join(msgs))


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1].endswith(".kicad_pcb"):
        b = pcbnew.LoadBoard(sys.argv[1])
        run(b)
        b.Save(sys.argv[1])
    else:  # KiCad's scripting console
        run(pcbnew.GetBoard())
        pcbnew.Refresh()
