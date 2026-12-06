"""Extend U6's antenna keep-out to the inner layers (WellD, 4-layer board).

KiCad's ESP32-C6-MINI-1 footprint keeps tracks, vias and pours out of the
antenna region on F.Cu and B.Cu only. On this 4-layer board the In1 GND and
In2 VBAT planes would still run under the antenna, which detunes the
internal-antenna MINI-1 (the MINI-1U's antenna is off-board, but the board
keeps the MINI-1 as a drop-in option). This adds a board rule area with the
same outline on In1.Cu and In2.Cu (no pours, tracks or vias), then refills
the zones.

Run it in KiCad's PCB editor (Tools > Scripting Console), then save:

    exec(open(r"C:/Users/mrlit/Documents/GitHub/WellD/hardware/pcb/antenna_keepout.py").read())

Re-running it replaces the rule area it made before. Standalone test on a
copy: "C:/Program Files/KiCad/10.0/bin/python.exe" antenna_keepout.py copy.kicad_pcb
"""
import sys

import pcbnew

NAME = "Antenna keep-out (inner layers)"


def add(board):
    for z in list(board.Zones()):
        if z.GetIsRuleArea() and z.GetZoneName() == NAME:
            board.Remove(z)
    u6 = board.FindFootprintByReference("U6")
    src = [z for z in u6.Zones() if z.GetIsRuleArea()]
    if not src:
        raise RuntimeError("U6 has no antenna rule area")
    outline = src[0].Outline()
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
    z.Outline().Append(outline)
    board.Add(z)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    bb = z.GetBoundingBox()
    print("rule area on In1/In2: %.1f,%.1f to %.1f,%.1f mm; zones refilled" % (
        pcbnew.ToMM(bb.GetLeft()), pcbnew.ToMM(bb.GetTop()),
        pcbnew.ToMM(bb.GetRight()), pcbnew.ToMM(bb.GetBottom())))


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1].endswith(".kicad_pcb"):
        b = pcbnew.LoadBoard(sys.argv[1])
        add(b)
        b.Save(sys.argv[1])
    else:  # KiCad's scripting console
        add(pcbnew.GetBoard())
        pcbnew.Refresh()
