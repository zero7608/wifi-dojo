// ESP32-C6 WiFi Practice Range -- Case
// Print body and lid separately in black PETG.
// Print button_cap separately in orange PETG.
// Lid translucent window: pause print at lid_window_z, swap to natural PETG,
// resume for 2 layers, then swap back to black.
//
// Hardware: 8x M2 screws total
//   4x M2x6mm  -- lid to body
//   4x M2x4mm  -- perfboard to PCB bosses

/* ── Parameters ─────────────────────────────────────── */
// Sized for Nano ESP32-C6 v1.0 (approx 18mm x 45mm footprint)
wall        = 2.0;
ext_w       = 55.0;   // external length
ext_d       = 30.0;   // external width (narrowed for Nano form factor)
ext_h       = 20.0;   // external height (extra height for pin clearance)
int_w       = ext_w - wall * 2;
int_d       = ext_d - wall * 2;
int_h       = ext_h - wall * 2;

pcb_w       = 45.0;   // Nano ESP32-C6 v1.0 length
pcb_d       = 18.0;   // Nano ESP32-C6 v1.0 width
boss_h      = 3.0;    // PCB standoff height
boss_od     = 5.0;
boss_id     = 1.7;    // M2 self-tap pilot

corner_r    = 2.5;

lid_h       = 2.0;
screw_boss_od = 6.0;
screw_boss_id = 1.7;

// LED strip channel
led_ch_w    = 32.0;
led_ch_d    = 8.0;
led_ch_h    = 1.0;

// Button boss
btn_od      = 10.0;
btn_hole    = 6.5;
btn_x       = 18.0;   // from center, toward +x end

// USB-C cutout
usb_w       = 10.0;
usb_h       = 4.0;

/* ── Helpers ─────────────────────────────────────────── */
module rounded_box(w, d, h, r) {
    hull() {
        for (dx = [-w/2+r, w/2-r])
        for (dy = [-d/2+r, d/2-r])
            translate([dx, dy, 0]) cylinder(r=r, h=h, $fn=32);
    }
}

/* ── Body ────────────────────────────────────────────── */
module body() {
    difference() {
        // outer shell
        rounded_box(ext_w, ext_d, ext_h, corner_r);

        // interior cavity (open top)
        translate([0, 0, wall])
            rounded_box(int_w, int_d, ext_h, corner_r - wall + 0.5);

        // Two USB-C cutouts on -x face (CH343 + native ESP32-C6 USB)
        translate([-ext_w/2 - 0.1, -6, wall + 4])
            cube([wall + 0.2, usb_w, usb_h], center=true);
        translate([-ext_w/2 - 0.1, 6, wall + 4])
            cube([wall + 0.2, usb_w, usb_h], center=true);
    }

    // PCB bosses (4 corners of pcb area, centered)
    for (bx = [-pcb_w/2 + 3, pcb_w/2 - 3])
    for (by = [-pcb_d/2 + 3, pcb_d/2 - 3])
        translate([bx, by, wall])
            difference() {
                cylinder(d=boss_od, h=boss_h, $fn=24);
                cylinder(d=boss_id, h=boss_h + 0.1, $fn=16);
            }

    // Lid screw bosses (4 body corners, inset from edge)
    for (cx = [-(ext_w/2 - wall - screw_boss_od/2),
                 ext_w/2 - wall - screw_boss_od/2])
    for (cy = [-(ext_d/2 - wall - screw_boss_od/2),
                 ext_d/2 - wall - screw_boss_od/2])
        translate([cx, cy, wall])
            difference() {
                cylinder(d=screw_boss_od, h=int_h, $fn=24);
                cylinder(d=screw_boss_id, h=int_h + 0.1, $fn=16);
            }

    // LED strip channel (recessed into floor)
    // Raised rim so strip sits in a slot
    translate([0, -4, wall - led_ch_h])
        difference() {
            cube([led_ch_w + 2, led_ch_d + 2, led_ch_h + 0.01], center=true);
            cube([led_ch_w,     led_ch_d,     led_ch_h + 0.5],  center=true);
        }

    // Button boss
    translate([btn_x, 0, wall])
        difference() {
            cylinder(d=btn_od, h=int_h - 1, $fn=32);
            cylinder(d=btn_hole, h=int_h,   $fn=32);
        }
}

/* ── Lid ─────────────────────────────────────────────── */
// Window inset position (over LED strip)
led_win_w   = 25.0;
led_win_d   = 8.0;
led_win_x   = -3.0;
led_win_y   = -4.0;
lid_window_z = lid_h - 0.4;  // swap filament here (2 layers before top)

module lid() {
    difference() {
        rounded_box(ext_w, ext_d, lid_h, corner_r);

        // M2 countersunk screw holes
        for (cx = [-(ext_w/2 - wall - screw_boss_od/2),
                     ext_w/2 - wall - screw_boss_od/2])
        for (cy = [-(ext_d/2 - wall - screw_boss_od/2),
                     ext_d/2 - wall - screw_boss_od/2])
            translate([cx, cy, -0.1]) {
                cylinder(d=screw_boss_id + 0.4, h=lid_h + 0.2, $fn=16);
                // countersink
                cylinder(d1=4.5, d2=screw_boss_id + 0.4, h=1.2, $fn=16);
            }

        // Button hole
        translate([btn_x, 0, -0.1])
            cylinder(d=btn_hole, h=lid_h + 0.2, $fn=32);

        // LED window pocket (leave 0.4mm skin at top for translucent swap)
        translate([led_win_x, led_win_y, 0])
            cube([led_win_w, led_win_d, lid_window_z + 0.01], center=true);
    }
}

/* ── Button Cap ──────────────────────────────────────── */
module button_cap() {
    cap_od  = btn_hole - 0.3;  // press fit
    cap_h   = 4.0;
    skirt_t = 1.2;
    difference() {
        union() {
            cylinder(d=cap_od, h=cap_h, $fn=32);
            // skirt sits on lid surface
            translate([0, 0, cap_h - skirt_t])
                cylinder(d=cap_od + 3, h=skirt_t, $fn=32);
        }
        // hollow for tactile switch stem
        translate([0, 0, -0.1])
            cylinder(d=3.0, h=cap_h - 1.0, $fn=16);
    }
}

/* ── Render ──────────────────────────────────────────── */
// Comment out parts you don't need to slice

// Body -- print in black PETG
body();

// Lid -- print in black PETG with filament swap at lid_window_z
translate([0, ext_d + 5, 0])
    lid();

// Button cap -- print in orange PETG
translate([ext_w/2 + 15, 0, 0])
    button_cap();
