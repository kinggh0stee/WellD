#!/usr/bin/env python3
"""Write a simplified STEP model of the TDK (EPCOS) T83-A90X 3-electrode gas
discharge tube, as fitted on the WellD board (GDT1-GDT4).

KiCad's library has no model for it. Dimensions from the footprint, which was
drawn from TDK datasheet B88069X8300 (version 09, 2019-08-23): ceramic body
Ø8 x 10 mm lying along X, end-cap electrodes, a centre ring electrode, Ø1.0 mm
leads 4.4 mm apart; the end leads leave the caps axially, bend down and run
back under the body to their holes (13.4 mm over the bends).

Model origin = footprint origin = pad 2 (centre electrode), Z up from the
board's top surface. Body underside 1.2 mm above the board (it rests on the
bent leads), top 9.2 mm. Faceted solids (24-sided cylinders) with colours, so
both KiCad's 3D viewer and the STEP board export show it.

    python3 make_gdt_step.py            # writes TDK_T83-A90X.step beside this file
"""
import math
import os

N = 24  # facets around a cylinder

ents = []


def add(text):
    ents.append(text)
    return "#%d" % len(ents)


def pt(p):
    return add("CARTESIAN_POINT('',(%.4f,%.4f,%.4f))" % p)


def dirn(v):
    return add("DIRECTION('',(%.6f,%.6f,%.6f))" % v)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(v):
    n = math.sqrt(sum(c * c for c in v))
    return (v[0] / n, v[1] / n, v[2] / n)


def face(poly):
    """Planar face from a CCW (seen from outside) list of 3-D points."""
    nrm = unit(cross(sub(poly[1], poly[0]), sub(poly[2], poly[0])))
    ref = unit(sub(poly[1], poly[0]))
    ax = add("AXIS2_PLACEMENT_3D('',%s,%s,%s)" % (pt(poly[0]), dirn(nrm), dirn(ref)))
    plane = add("PLANE('',%s)" % ax)
    loop = add("POLY_LOOP('',(%s))" % ",".join(pt(p) for p in poly))
    bound = add("FACE_OUTER_BOUND('',%s,.T.)" % loop)
    return add("FACE_SURFACE('',(%s),%s,.T.)" % (bound, plane))


def cylinder(a, b, r):
    """Closed faceted cylinder from point a to point b."""
    axis = unit(sub(b, a))
    tmp = (0.0, 0.0, 1.0) if abs(axis[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = unit(cross(axis, tmp))
    v = cross(axis, u)
    ring = lambda c: [tuple(c[k] + r * (math.cos(2 * math.pi * i / N) * u[k] +
                                        math.sin(2 * math.pi * i / N) * v[k]) for k in range(3))
                      for i in range(N)]
    ra, rb = ring(a), ring(b)
    faces = []
    for i in range(N):
        j = (i + 1) % N
        faces.append(face([ra[i], ra[j], rb[j], rb[i]]))
    faces.append(face(list(reversed(ra))))  # end cap at a, normal -axis
    faces.append(face(rb))                  # end cap at b, normal +axis
    shell = add("CLOSED_SHELL('',(%s))" % ",".join(faces))
    return add("FACETED_BREP('',%s)" % shell)


ZC, R = 5.2, 4.0  # body axis height, body radius
ZL = 0.6           # height of the lead run under the body
ZB = -2.0          # lead ends below the board
LR = 0.5           # lead radius

parts = []  # (brep, colour)
CERAMIC, METAL, LEAD = (0.92, 0.91, 0.86), (0.72, 0.72, 0.74), (0.80, 0.80, 0.82)
parts.append((cylinder((-4.4, 0, ZC), (-0.6, 0, ZC), R), CERAMIC))
parts.append((cylinder((0.6, 0, ZC), (4.4, 0, ZC), R), CERAMIC))
parts.append((cylinder((-0.6, 0, ZC), (0.6, 0, ZC), R + 0.1), METAL))   # centre electrode
parts.append((cylinder((-5.0, 0, ZC), (-4.4, 0, ZC), R), METAL))        # end caps
parts.append((cylinder((4.4, 0, ZC), (5.0, 0, ZC), R), METAL))
for s in (-1, 1):
    x_out = s * 6.2
    parts.append((cylinder((s * 5.0, 0, ZC), (x_out, 0, ZC), LR), LEAD))     # axial stub
    parts.append((cylinder((x_out, 0, ZC + LR), (x_out, 0, ZL - LR), LR), LEAD))  # down
    parts.append((cylinder((x_out, 0, ZL), (s * 4.4, 0, ZL), LR), LEAD))     # back under
    parts.append((cylinder((s * 4.4, 0, ZL + LR), (s * 4.4, 0, ZB), LR), LEAD))   # into hole
parts.append((cylinder((0, 0, ZC - R), (0, 0, ZB), LR), LEAD))               # centre lead

# Product structure, units, colours.
ctx = add("APPLICATION_CONTEXT('automotive design')")
add("APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000,%s)" % ctx)
pctx = add("PRODUCT_CONTEXT('',%s,'mechanical')" % ctx)
prod = add("PRODUCT('TDK_T83-A90X','TDK T83-A90X 3-electrode GDT (simplified)','',(%s))" % pctx)
pdf = add("PRODUCT_DEFINITION_FORMATION('','',%s)" % prod)
pdc = add("PRODUCT_DEFINITION_CONTEXT('part definition',%s,'design')" % ctx)
pd = add("PRODUCT_DEFINITION('design','',%s,%s)" % (pdf, pdc))
pds = add("PRODUCT_DEFINITION_SHAPE('','',%s)" % pd)
lu = add("(LENGTH_UNIT()NAMED_UNIT(*)SI_UNIT(.MILLI.,.METRE.))")
au = add("(NAMED_UNIT(*)PLANE_ANGLE_UNIT()SI_UNIT($,.RADIAN.))")
su = add("(NAMED_UNIT(*)SI_UNIT($,.STERADIAN.)SOLID_ANGLE_UNIT())")
unc = add("UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-07),%s,'distance_accuracy_value','')" % lu)
gctx = add("(GEOMETRIC_REPRESENTATION_CONTEXT(3)GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((%s))"
           "GLOBAL_UNIT_ASSIGNED_CONTEXT((%s,%s,%s))REPRESENTATION_CONTEXT('',''))" % (unc, lu, au, su))
origin = add("AXIS2_PLACEMENT_3D('',%s,%s,%s)" % (pt((0, 0, 0)), dirn((0, 0, 1)), dirn((1, 0, 0))))
rep = add("FACETED_BREP_SHAPE_REPRESENTATION('TDK_T83-A90X',(%s,%s),%s)" % (
    origin, ",".join(b for b, _ in parts), gctx))
add("SHAPE_DEFINITION_REPRESENTATION(%s,%s)" % (pds, rep))
styled = []
for brep, (r, g, b) in parts:
    col = add("COLOUR_RGB('',%.3f,%.3f,%.3f)" % (r, g, b))
    fasc = add("FILL_AREA_STYLE_COLOUR('',%s)" % col)
    fas = add("FILL_AREA_STYLE('',(%s))" % fasc)
    ssfa = add("SURFACE_STYLE_FILL_AREA(%s)" % fas)
    sss = add("SURFACE_SIDE_STYLE('',(%s))" % ssfa)
    ssu = add("SURFACE_STYLE_USAGE(.BOTH.,%s)" % sss)
    psa = add("PRESENTATION_STYLE_ASSIGNMENT((%s))" % ssu)
    styled.append(add("STYLED_ITEM('color',(%s),%s)" % (psa, brep)))
add("MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',(%s),%s)" % (",".join(styled), gctx))

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "TDK_T83-A90X.step")
with open(out, "w", encoding="ascii", newline="\n") as f:
    f.write("ISO-10303-21;\nHEADER;\n")
    f.write("FILE_DESCRIPTION(('TDK T83-A90X 3-electrode GDT, simplified faceted model'),'2;1');\n")
    f.write("FILE_NAME('TDK_T83-A90X.step','2026-12-06T00:00:00',('WellD'),(''),'make_gdt_step.py','','');\n")
    f.write("FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n")
    for i, e in enumerate(ents, 1):
        f.write("#%d=%s;\n" % (i, e))
    f.write("ENDSEC;\nEND-ISO-10303-21;\n")
print("wrote %s: %d entities, %d solids" % (out, len(ents), len(parts)))
