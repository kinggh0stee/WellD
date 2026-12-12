"""
WellD PCB: retired KiCad Scripting Console placement script.

It gave the first layout (a ~100 x 60 mm, 2-layer outline) a rough starting
spread: one place("REF", x, y, rotation) call per footprint. The board has since
been re-laid out by hand on 4 layers (115 x 116 mm) and routed, so pasting the
old script would move every part off its routed position. Its moves were removed
on 2026-12-12: this file only prints a notice, so pasting or running it changes
nothing. The old positions are in git history:
    git log -p -- hardware/pcb/kicad_place_script.py

The placement lives in welld.kicad_pcb; placement_constraints.md holds the
groupings and rules it follows.
"""

print("kicad_place_script.py is retired: the board is laid out and routed, so it "
      "no longer moves anything. The placement lives in welld.kicad_pcb.")
