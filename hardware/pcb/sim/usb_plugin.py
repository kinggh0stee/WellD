#!/usr/bin/env python3
"""USB plug-in spike on the TP4056's supply (design change #33), in ngspice.

Usage:  python3 usb_plugin.py     (needs ngspice on the PATH; a few seconds)

Plugging in a live USB cable makes its inductance ring with C27 and C28, which
are empty and lose about half their capacitance with DC bias. The TP4056's
absolute maximum supply voltage is 8 V. R81 (0.47 ohm) damps the ringing.
"""
import os
import re
import subprocess
import tempfile

DECK = """* USB plug-in
Vbus src 0 PWL(0 0 1u 0 {edge} {v})
Lcab src c1 {l}
Rcab c1 j {rcab}
C44 j 0 90n
RF2 j f 0.05
R81 f vusb {r81}
R27 vusb a 5m
C27 a 0 Q='{k}*4.7e-6*{v0}*atan(V(a)/{v0})'
R28 vusb b 4m
C28 b 0 Q='{k}*10e-6*{v0}*atan(V(b)/{v0})'
Bchg vusb 0 I=0.58*min(max((V(vusb)-4)*5,0),1)
.options reltol=1e-4 method=gear
.tran 20n 200u 0 20n uic
.control
run
meas tran pk MAX v(vusb)
meas tran fin FIND v(vusb) at=195u
quit
.endc
.end
"""


def peak(**k):
    with open("d.cir", "w") as f:
        f.write(DECK.format(edge="%.3gu" % (1 + k.pop("rise")), **k))
    o = subprocess.run(["ngspice", "-b", "d.cir"], capture_output=True, text=True).stdout
    m = dict(re.findall(r"^(pk|fin)\s*=\s*([-+0-9.eE]+)", o, re.M))
    return float(m["pk"]), float(m["fin"])


os.chdir(tempfile.mkdtemp())
for r81, label in ((0.001, "without R81"), (0.47, "with R81 0.47 ohm")):
    r = [(peak(v=v, l=l, rcab=rc, r81=r81, k=k, v0=9, rise=0.2), v, l, rc, k)
         for v in (5.0, 5.5) for l in ("0.3u", "0.6u", "1u", "2u")
         for rc in (0.05, 0.15) for k in (0.8, 1.0)]
    w = max(r)
    print("%-18s highest VUSB %.2f V (%.1f V supply, %sH cable, %.2f ohm); %d of %d cases above 8 V;"
          " VUSB while charging %.2f V from 5.0 V" % (
              label, w[0][0], w[1], w[2], w[3], sum(x[0][0] > 8 for x in r), len(r), r[0][0][1]))
