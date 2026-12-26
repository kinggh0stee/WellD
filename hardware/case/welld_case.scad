// WellD enclosure: a sealed base and lid for the 115 x 116 mm WellD board.
// OpenSCAD 2026.12 or newer (Manifold backend). Units: mm. Print in ASA.
//
// Axes (the interior frame): X to the right, Y up the mounted case (cable
// glands in the Y = 0 wall at the bottom, antenna in the top wall), Z out of
// the back plate toward the lid. Origin: the interior's bottom-left corner on
// the back plate's inner face. Everything below is modelled in place; the
// export views move the parts onto the print bed.
//
// Parts (see README.md for print settings and the hardware list):
//   openscad -D 'part="base"' -o stl/welld_case_base.stl welld_case.scad
//   openscad -D 'part="lid"'  -o stl/welld_case_lid.stl  welld_case.scad
// Views: part = "assembly" | "exploded" | "fitcheck" (needs board.stl).

/* [View] */
part = "assembly"; // [assembly, exploded, open, section, base, lid, testfit, fitcheck]
show_board = true;
board_stl = "board.stl";   // made by kicad-cli, see README.md (not committed)
$fn = 72;

/* [Board, from hardware/pcb/welld.kicad_pcb] */
board_w = 115.05;
board_h = 116.05;
board_t = 1.6;
// H1-H4, M3 mounting holes, from the board's bottom-left corner
board_holes = [[4.03, 4.03], [111.03, 4.03], [4.03, 112.03], [111.03, 64.03]];
earth_lug = [66.03, 18.72];   // H5, plated M4 earth lug
usbc_y = 102.0;               // J13 USB-C opening on the board's left edge
usbc_z = 3.2;                 // its centre above the board's bottom face
cell_top = 21.0;              // top of the 18650 cell above the board's top face
cell_x = [24.4, 89.7];        // the cell's ends in BT1, board X
cell_y = 75.05;               // the cell's axis, board Y
cell_d = 18.8;
// Field headers J12, J7, J6, J4, J5: [pin 1 X, poles]; they face the bottom edge
headers = [[12.03, 2], [36.03, 3], [51.88, 3], [76.68, 3], [95.68, 3]];

/* [Case] */
gap_left = 40;      // J13 to the left wall: 34 mm for the USB-C plug past the gland nut
gap_right = 5;
gap_bottom = 40;    // cable chamber: plugs, wire bends, gland nuts
gap_top = 10;
standoff_h = 8;     // back plate to the board's underside
in_d = 34;          // back plate's inner face to the rim
wall = 3.5;
back = 3.5;
r_in = 2;           // interior corner radius

/* [Seal: 2 mm silicone cord in the lid groove, pressed by a tongue on the rim] */
groove_w = 2.6;
groove_d = 2.4;
tongue_w = 1.2;
tongue_h = 0.8;     // cord 2.0 -> 1.6 mm: 20 % compression
band_w = 6.4;
band_h = 2.5;

/* [Lid] */
lid_t = 4;
lid_margin = 1.5;   // lid overhang beyond the base: a drip edge
rib_h = 3.5;
rib_t = 2;
cell_gap = 1.5;     // retainer pads above the cell top

/* [Fasteners] */
insert_d = 4.0;     // M3 x 5.7 heat-set insert (OD 4.6)
insert_depth = 6.5;
boss_d = 9;
boss_out = 2.5;     // boss centre beyond the wall's outer face
screw_clear = 3.4;
m4_nut_af = 7.3;    // captive M4 nut under the earth lug
m4_nut_h = 3.6;

/* [Glands and wall openings] */
// Bottom wall, left to right: [X, metric thread, label]
// Spaced so lock-nut corners (worst case) stay 1 mm apart and clear the
// interior corners; the cables fan out to their plugs in the cable chamber.
glands = [[30.5, 16, "SOLAR"], [54, 12, "SPARE"], [74.5, 12, "PROBE"],
          [95, 12, "EARTH"], [118.5, 16, "LOOP 1"], [145, 16, "LOOP 2"]];
gland_z = 17;
hole_extra = 0.4;   // clearance over the thread diameter
usb_gland_m = 20;   // left wall: a split gland (e.g. PFLITSCH UNI Split Gland M20) closes around the plugged-in cable
usb_rise = 4;       // gland centre above J13's line, so its dome nut clears the left ear
vent_m = 12;        // ePTFE breather vent, right wall, in the cable chamber
vent_y = 20;
vent_z = 17;
sma_d = 6.5;        // SMA bulkhead, top wall
sma_flat = 5.9;     // across the D-flat
sma_z = 23;

/* [Zip-tie bars in the left column, for a silica-gel pack] */
tie_bars = [[20, 70], [20, 110]];

/* [Mounting ears: screws for a wall or a backing board (holes 197 x 87 mm apart); hose-clamp slots, not recommended] */
ear_y = [28, 115];
ear_len = 22;
ear_w = 24;
ear_t = 6;
ear_hole = 5.5;
ear_hole_at = 15;   // from the wall's outer face
slot = [4, 14];     // hose-clamp band slot, X by Y
slot_at = 6;

// ---- derived --------------------------------------------------------------
in_w = gap_left + board_w + gap_right;
in_h = gap_bottom + board_h + gap_top;
board_x = gap_left;
board_y = gap_bottom;
board_z = standoff_h;
usb_z = board_z + usbc_z;
usb_gy = board_y + usbc_y + usb_rise; usb_gz = gland_z;   // USB gland centre
sma_x = in_w / 2;
cell_z = board_z + board_t + cell_top - cell_d / 2;   // the cell's axis

s_off = wall + boss_out;
c_off = (r_in + wall + boss_out) / sqrt(2);
screws = [
    [r_in - c_off, r_in - c_off], [in_w - r_in + c_off, r_in - c_off],
    [r_in - c_off, in_h - r_in + c_off], [in_w - r_in + c_off, in_h - r_in + c_off],
    [-s_off, in_h / 2], [in_w + s_off, in_h / 2],
    [in_w * 0.25, in_h + s_off], [in_w * 0.75, in_h + s_off]];

function nut_r(m) = (m == 20 ? 27 : m == 16 ? 22 : 17) / sqrt(3);   // nylon gland lock nut, corner radius

// ---- 2D helpers -----------------------------------------------------------
// The interior outline grown by o (negative shrinks), corners stay rounded.
module irect(o = 0) offset(r = r_in + o) offset(delta = -r_in) square([in_w, in_h]);
module ring(o1, o2) difference() { irect(o2); irect(o1); }

// A hole that prints without support in a vertical wall: a circle with a
// 45-degree roof, cut flat just above the circle. The roof points to local +Y.
module tear2d(d) {
    r = d / 2;
    intersection() {
        hull() { circle(r = r); translate([0, r * sqrt(2)]) square(0.01, center = true); }
        translate([-r - 1, -r - 1]) square([2 * r + 2, 2 * r + 1.6]);
    }
}
module dflat2d(d, flat) intersection() {
    circle(d = d);
    translate([-d, -d]) square([2 * d, d + flat - d / 2]);
}
// Hole along world Y (bottom/top walls) or X (side walls), roof toward +Z.
module hole_y(d, len = 3 * wall) rotate([-90, 0, 0]) linear_extrude(len, center = true) tear2d(d);
module hole_x(d, len = 3 * wall) rotate([0, 0, 90]) rotate([-90, 0, 0]) linear_extrude(len, center = true) tear2d(d);

// ---- base -----------------------------------------------------------------
module ear2d(side) {
    // side = -1: left wall, +1: right wall
    x0 = side < 0 ? -wall - ear_len : in_w + wall - 3;
    for (y = ear_y)
        translate([x0, y - ear_w / 2]) offset(r = 3) offset(delta = -3) square([ear_len + 3, ear_w]);
}

module base() {
    difference() {
        union() {
            difference() {
                union() {
                    translate([0, 0, -back]) linear_extrude(back + in_d) irect(wall);
                    for (s = screws) translate([s.x, s.y, -back]) cylinder(d = boss_d, h = back + in_d);
                    translate([0, 0, -back]) linear_extrude(ear_t) { ear2d(-1); ear2d(1); }
                }
                linear_extrude(in_d + 1) irect();
            }
            // the tongue that presses the cord
            translate([0, 0, in_d - 0.01]) linear_extrude(tongue_h + 0.01)
                ring(wall / 2 - tongue_w / 2, wall / 2 + tongue_w / 2);
            // board standoffs
            for (h = board_holes) translate([board_x + h.x, board_y + h.y, -0.01])
                cylinder(d = 8, h = standoff_h + 0.01);
            // zip-tie bars: an arch with a 4 x 2.2 mm tunnel
            for (t = tie_bars) translate([t.x - 4, t.y - 3, -0.01]) difference() {
                cube([8, 6, 4.2]);
                translate([-1, 1, 0]) cube([10, 4, 2.2]);
            }
            // earth-lug pillar with a captive M4 nut
            translate([board_x + earth_lug.x, board_y + earth_lug.y, -0.01])
                cylinder(d = 11, h = standoff_h + 0.01);
        }
        // lid inserts
        for (s = screws) translate([s.x, s.y, in_d - insert_depth]) cylinder(d = insert_d, h = insert_depth + 1);
        // board inserts
        for (h = board_holes) translate([board_x + h.x, board_y + h.y, standoff_h - insert_depth])
            cylinder(d = insert_d, h = insert_depth + 1);
        // earth lug: nut pocket at the pillar top, screw clearance below
        translate([board_x + earth_lug.x, board_y + earth_lug.y, 0]) {
            translate([0, 0, standoff_h - m4_nut_h]) rotate(30) cylinder(d = m4_nut_af / cos(30), h = m4_nut_h + 1, $fn = 6);
            translate([0, 0, -1]) cylinder(d = 4.5, h = standoff_h + 2);
        }
        // cable glands in the bottom wall
        for (g = glands) translate([g[0], -wall / 2, gland_z]) hole_y(g[1] + hole_extra);
        // USB-C cable gland in the left wall, in line with J13
        translate([-wall / 2, usb_gy, usb_gz]) hole_x(usb_gland_m + hole_extra);
        // breather vent in the right wall
        translate([in_w + wall / 2, vent_y, vent_z]) hole_x(vent_m + hole_extra);
        // SMA bulkhead in the top wall
        translate([sma_x, in_h + wall / 2, sma_z]) rotate([-90, 0, 0])
            linear_extrude(3 * wall, center = true) dflat2d(sma_d, sma_flat);
        // ear screw holes and hose-clamp slots
        for (side = [-1, 1], y = ear_y) {
            xf = side < 0 ? -wall : in_w + wall;
            translate([xf + side * ear_hole_at, y, -back - 1]) cylinder(d = ear_hole, h = ear_t + 2);
            translate([xf + side * slot_at - slot[0] / 2, y - slot[1] / 2, -back - 1]) cube([slot[0], slot[1], ear_t + 2]);
        }
    }
}

// ---- test-fit print -------------------------------------------------------
// About an hour of printing, cut from the real base so it can't drift from it:
// the four board standoffs and the earth pillar on bars of back plate, plus two
// pieces of wall with the SOLAR (M16), SPARE (M12) and USB (M20) holes. Checks
// the board's hole spacing (and the ASA shrinkage setting), the inserts, the
// M4 nut pocket and the gland threads before the full base goes on the printer.
module testfit() {
    pts = concat([for (h = board_holes) [board_x + h.x, board_y + h.y]],
                 [[board_x + earth_lug.x, board_y + earth_lug.y]]);
    bars = [[0, 1], [0, 2], [1, 3], [2, 3], [4, 0], [4, 1]];
    top = in_d + tongue_h + 1;
    intersection() {
        base();
        union() {
            for (p = pts) translate([p.x, p.y, -back - 1]) cylinder(d = 14, h = back + standoff_h + 2);
            translate([0, 0, -back - 1]) linear_extrude(back + 1)
                for (b = bars) hull() { translate(pts[b[0]]) circle(d = 6); translate(pts[b[1]]) circle(d = 6); }
            // bottom wall around SOLAR and SPARE, on a 10 mm foot of back plate
            translate([glands[0][0] - 13, -wall - 1, -back - 1]) cube([glands[1][0] - glands[0][0] + 26, wall + 1.5, top + back + 1]);
            translate([glands[0][0] - 13, -wall - 1, -back - 1]) cube([glands[1][0] - glands[0][0] + 26, wall + 11, back + 1]);
            // left wall around the USB hole, on the same kind of foot
            translate([-wall - 1, usb_gy - 16, -back - 1]) cube([wall + 1.5, 32, top + back + 1]);
            translate([-wall - 1, usb_gy - 16, -back - 1]) cube([wall + 11, 32, back + 1]);
        }
    }
}

// ---- lid ------------------------------------------------------------------
module lid2d() offset(r = lid_margin) hull() {
    irect(wall);
    for (s = screws) translate(s) circle(d = boss_d);
}

module lid_text() {
    f = "Liberation Sans:style=Bold";
    translate([in_w / 2, in_h * 0.60]) text("WellD", size = 16, font = f, halign = "center", valign = "center");
    translate([in_w / 2, in_h * 0.60 - 15]) text("well-level monitor", size = 5, font = f, halign = "center", valign = "center");
    translate([in_w / 2, in_h * 0.60 - 25]) text("gh0stee.com", size = 4.5, font = f, halign = "center", valign = "center");
    for (g = glands) translate([g[0], 7]) text(g[2], size = 3.6, font = f, halign = "center", valign = "center");
    translate([8, usb_gy]) text("USB", size = 4, font = f, halign = "left", valign = "center");
    translate([sma_x, in_h - 6]) text("ANTENNA", size = 3.6, font = f, halign = "center", valign = "center");
    translate([in_w - 8, vent_y]) text("VENT", size = 3.6, font = f, halign = "right", valign = "center");
}

module lid() {
    top = in_d + band_h + lid_t;
    difference() {
        union() {
            translate([0, 0, in_d + band_h]) linear_extrude(lid_t) lid2d();
            // sealing band with the cord groove, and pads over the inserts
            translate([0, 0, in_d]) linear_extrude(band_h + 0.01) ring(wall / 2 - band_w / 2, wall / 2 + band_w / 2);
            for (s = screws) translate([s.x, s.y, in_d]) cylinder(d = boss_d + 1, h = band_h + 0.01);
            // stiffening ribs inside the band
            translate([0, 0, in_d + band_h - rib_h]) linear_extrude(rib_h + 0.01) intersection() {
                irect(-2);
                union() {
                    for (f = [0.25, 0.5, 0.75]) translate([in_w * f - rib_t / 2, 0]) square([rib_t, in_h]);
                    for (f = [1 / 3, 2 / 3]) translate([0, in_h * f - rib_t / 2]) square([in_w, rib_t]);
                }
            }
            // pads that keep the cell in its holder
            z0 = board_z + board_t + cell_top + cell_gap;
            for (f = [0.15, 0.5, 0.85])
                translate([board_x + cell_x[0] + f * (cell_x[1] - cell_x[0]) - 5, board_y + cell_y - 4, z0])
                    cube([10, 8, in_d + band_h - z0 + 0.01]);
        }
        translate([0, 0, in_d - 0.01]) linear_extrude(groove_d + 0.01) ring(wall / 2 - groove_w / 2, wall / 2 + groove_w / 2);
        for (s = screws) translate([s.x, s.y, in_d - 1]) cylinder(d = screw_clear, h = band_h + lid_t + 2);
        translate([0, 0, top - 0.6]) linear_extrude(1) lid_text();
    }
}

// ---- things the case must clear (fit check only) ---------------------------
module board_model() translate([board_x, board_y, board_z]) import(board_stl);

module keepouts() {
    // 18650 cell
    translate([board_x + cell_x[0], board_y + cell_y, cell_z]) rotate([0, 90, 0])
        cylinder(d = cell_d, h = cell_x[1] - cell_x[0]);
    // field plugs: up to 18 mm past the board edge, 12.5 mm tall
    for (h = headers) translate([board_x + h[0] - 3, board_y - 18, board_z + board_t])
        cube([(h[1] - 1) * 3.5 + 6, 19, 12.5]);
    // USB-C plug (30 mm straight out of J13) and the cable up to the gland
    usb_path();
    // gland, vent and USB gland lock nuts (6 mm thick, inside the walls)
    for (g = glands) translate([g[0], 0.05, gland_z]) rotate([-90, 0, 0]) cylinder(r = nut_r(g[1]), h = 6, $fn = 6);
    translate([0.05, usb_gy, usb_gz]) rotate([0, 90, 0]) cylinder(r = nut_r(usb_gland_m), h = 6, $fn = 6);
    translate([in_w - 6.05, vent_y, vent_z]) rotate([0, 90, 0]) cylinder(r = nut_r(12), h = 6, $fn = 6);
    // SMA bulkhead nut and body inside the top wall
    translate([sma_x, in_h - 0.05, sma_z]) rotate([90, 0, 0]) cylinder(d = 9.6, h = 16);
}

// ---- views ----------------------------------------------------------------
if (part == "base") {
    translate([0, 0, back]) base();
} else if (part == "testfit") {
    color("DimGray") translate([0, 0, back]) testfit();
} else if (part == "lid") {
    translate([0, in_h, in_d + band_h + lid_t]) rotate([180, 0, 0]) lid();   // outer face on the bed
} else if (part == "exploded") {
    color("DimGray") base();
    color("SteelBlue") translate([0, 0, 45]) lid();
    if (show_board) color("SeaGreen") board_model();
} else if (part == "open") {
    color("DimGray") base();
    if (show_board) color("SeaGreen") board_model();
} else if (part == "section") {
    // cut through the cell's axis, looking from the bottom wall
    intersection() {
        union() { color("DimGray") base(); color("SteelBlue") lid(); if (show_board) color("SeaGreen") board_model(); }
        translate([-60, board_y + cell_y, -20]) cube([in_w + 120, in_h, 80]);
    }
} else if (part == "fitcheck") {
    // Anything left in this view is a collision: the case against the board,
    // the cell, the plugs, the nuts and the SMA body; and the nuts and SMA
    // body against the board. An empty result renders nothing.
    intersection() { union() { base(); lid(); } union() { translate([0, 0, 0.05]) board_model(); keepouts(); } }
    intersection() { translate([0, 0, 0.05]) board_model(); keepouts_hardware(); }
} else {
    color("DimGray") base();
    color("SteelBlue") lid();
    if (show_board) color("SeaGreen") board_model();
}

module usb_path() {
    translate([board_x - 30, board_y + usbc_y - 6.5, usb_z - 4]) cube([29.9, 13, 8]);
    hull() {
        translate([6.1, usb_gy, usb_gz]) sphere(d = 7);
        translate([board_x - 30, board_y + usbc_y, usb_z]) sphere(d = 7);
    }
}

module keepouts_hardware() {
    usb_path();
    for (g = glands) translate([g[0], 0.05, gland_z]) rotate([-90, 0, 0]) cylinder(r = nut_r(g[1]), h = 6, $fn = 6);
    translate([0.05, usb_gy, usb_gz]) rotate([0, 90, 0]) cylinder(r = nut_r(usb_gland_m), h = 6, $fn = 6);
    translate([in_w - 6.05, vent_y, vent_z]) rotate([0, 90, 0]) cylinder(r = nut_r(12), h = 6, $fn = 6);
    translate([sma_x, in_h - 0.05, sma_z]) rotate([90, 0, 0]) cylinder(d = 9.6, h = 16);
}
