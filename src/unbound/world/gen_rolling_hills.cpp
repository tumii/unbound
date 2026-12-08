/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// DEPRECATED, out of the map pipeline. The shipped map is now compiled from
// authorable source (maps/ubdev_rolling_hills_source/ubdev_rolling_hills.json + its PNG)
// by world/map_compile; regenerate with that tool, not this one. Kept only as
// the reference generator the source was exported from (via world/map_export).
#include <cmath>
#include <cstdio>
#include <string>

#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"

namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_pi_half = k_pi / 2.0;
constexpr double k_mm = 1000.0;  // metres -> millimetres

// --- Terrain height ---------------------------------------------------------
// The map is a large radial bowl (lowest at the centre, rim ~k_bowl_depth_m
// higher) with the rolling-hills field layered on top. EVERY term is even in
// y: the bowl via y^2 and the hills via cos(y/L), so h(x,y) == h(x,-y) and
// dh/dy is exactly 0 along the y=0 slice -- the load-bearing invariant for the
// 2D/clamped slice mode and for north/south gameplay symmetry.

// Uniform scale of the hills field only -- scales its gradient identically, so
// the hill shape is unchanged.
constexpr double k_hills_amplitude_scale = 1.5;

// Radial bowl: 0 at the centre, rising to k_bowl_depth_m at a distance of
// k_bowl_radius_m along an axis (the half-extent), so the rim sits ~10 m above
// the centre. Purely x^2/y^2 -- a clean analytic gradient, no sqrt, even in y.
constexpr double k_bowl_depth_m = 100.0;
constexpr double k_bowl_radius_m = 800.0;

double hillsM(double x, double y) {
    return k_hills_amplitude_scale *
           (6.0 * std::sin(2.0 * k_pi * x / 220.0) * std::cos(2.0 * k_pi * y / 300.0) +
            3.0 * std::sin(2.0 * k_pi * x / 90.0) * std::cos(2.0 * k_pi * y / 150.0) +
            2.0 * std::cos(2.0 * k_pi * y / 400.0));
}

double bowlM(double x, double y) {
    return k_bowl_depth_m * (x * x + y * y) / (k_bowl_radius_m * k_bowl_radius_m);
}

double heightM(double x, double y) { return bowlM(x, y) + hillsM(x, y); }

void heightGradient(double x, double y, double* dhdx, double* dhdy) {
    double const bowl_dx = k_bowl_depth_m * 2.0 * x / (k_bowl_radius_m * k_bowl_radius_m);
    double const bowl_dy = k_bowl_depth_m * 2.0 * y / (k_bowl_radius_m * k_bowl_radius_m);
    *dhdx = bowl_dx + k_hills_amplitude_scale *
                          (6.0 * (2.0 * k_pi / 220.0) * std::cos(2.0 * k_pi * x / 220.0) *
                               std::cos(2.0 * k_pi * y / 300.0) +
                           3.0 * (2.0 * k_pi / 90.0) * std::cos(2.0 * k_pi * x / 90.0) *
                               std::cos(2.0 * k_pi * y / 150.0));
    *dhdy = bowl_dy + k_hills_amplitude_scale *
                          (-6.0 * std::sin(2.0 * k_pi * x / 220.0) * (2.0 * k_pi / 300.0) *
                               std::sin(2.0 * k_pi * y / 300.0) -
                           3.0 * std::sin(2.0 * k_pi * x / 90.0) * (2.0 * k_pi / 150.0) *
                               std::sin(2.0 * k_pi * y / 150.0) -
                           2.0 * (2.0 * k_pi / 400.0) * std::sin(2.0 * k_pi * y / 400.0));
}

// A box at an explicit world height (not grounded) -- used by the elevated
// bridge, whose deck is a level slab regardless of the terrain below it.
unbound::StructurePrimitive levelBox(double x_m, double y_m, double z_m, double half_x_m,
                                     double half_y_m, double half_h_m) {
    unbound::StructurePrimitive s;
    s.kind = unbound::StructureKind::k_box;
    s.center_x_mm = x_m * k_mm;
    s.center_y_mm = y_m * k_mm;
    s.center_z_mm = z_m * k_mm;
    s.half_x_mm = half_x_m * k_mm;
    s.half_y_mm = half_y_m * k_mm;
    s.half_z_mm = half_h_m * k_mm;
    return s;
}

// ============================================================================
// House complex -- a modest two-floor, multi-room building. OrientedBox walls/
// floors/roof; an exterior Wedge ramp on one side face rises from ground to roof
// (the interior is reached by jetting up one floor). Built in a local frame
// centered on (cx, cy) and grounded on the terrain under that center, then placed
// as mirrored north/south pairs: y_sign flips only the local y, so the south
// house is the exact y=0 mirror of the north one (the ramp runs along local +x,
// unaffected by the flip -> a true reflection onto the same side face).
// ============================================================================
constexpr double k_house_bridge_gap_m = 20.0;  // clearance from the bridge's y-end to each house
constexpr double k_house_half_fp_m = 7.0;      // 14 m square footprint
constexpr double k_house_wall_t_m = 0.15;      // half wall/slab thickness
constexpr double k_house_floor_h_m = 3.5;      // floor-to-floor height
constexpr double k_house_door_half_m = 1.5;    // doorway half-width
constexpr double k_house_wall_half_h_m = k_house_floor_h_m / 2.0;

// Exterior roof ramp (local frame): a Wedge on the -x wall, high edge flush with
// that wall at roof height, low edge on the ground beyond it.
constexpr double k_house_ramp_run_m = 9.0;     // horizontal run of the roof ramp
constexpr double k_house_ramp_half_w_m = 1.5;  // half width of the roof ramp

struct HouseFrame {
    double cx_m = 0.0;
    double cy_m = 0.0;
    double y_sign = 1.0;
    double ground_z_m = 0.0;

    // Local (lx, ly, lz) -> a grounded box at world coordinates.
    unbound::StructurePrimitive box(double lx, double ly, double lz, double hx, double hy,
                                    double hz) const {
        return levelBox(cx_m + lx, cy_m + y_sign * ly, ground_z_m + lz, hx, hy, hz);
    }
};

// One floor's perimeter: back/left/right solid walls + a front (-y) wall split
// by a central doorway, at local height `cz` (wall center), all half-height wh.
void appendPerimeter(unbound::GameMap& map, HouseFrame const& f, double cz, double wh) {
    double const fp = k_house_half_fp_m;
    double const t = k_house_wall_t_m;
    double const d = k_house_door_half_m;
    map.structures.push_back(f.box(0.0, fp - t, cz, fp, t, wh));     // back (+y)
    map.structures.push_back(f.box(-(fp - t), 0.0, cz, t, fp, wh));  // left (-x)
    map.structures.push_back(f.box(fp - t, 0.0, cz, t, fp, wh));     // right (+x)
    double const seg_half = (fp - d) / 2.0;                          // front (-y), split
    double const seg_cx = (fp + d) / 2.0;
    map.structures.push_back(f.box(-seg_cx, -(fp - t), cz, seg_half, t, wh));
    map.structures.push_back(f.box(seg_cx, -(fp - t), cz, seg_half, t, wh));
    // Interior divider along y=0 with a central doorway -> two rooms per floor.
    double const int_half = (fp - 1.0) / 2.0;
    map.structures.push_back(f.box(-(1.0 + int_half), 0.0, cz, int_half, t, wh));
    map.structures.push_back(f.box(1.0 + int_half, 0.0, cz, int_half, t, wh));
}

void appendHouse(unbound::GameMap& map, double cx_m, double cy_m, double y_sign) {
    HouseFrame const f{cx_m, cy_m, y_sign, heightM(cx_m, cy_m)};
    double const fp = k_house_half_fp_m;
    double const t = k_house_wall_t_m;
    double const wh = k_house_wall_half_h_m;
    double const fh = k_house_floor_h_m;

    // Slabs: ground (top flush with terrain), a solid second floor (top at fh),
    // roof (standable, top just above the walls).
    map.structures.push_back(f.box(0.0, 0.0, -t, fp, fp, t));            // ground slab
    map.structures.push_back(f.box(0.0, 0.0, fh - t, fp, fp, t));        // second-floor slab
    map.structures.push_back(f.box(0.0, 0.0, 2.0 * fh + t, fp, fp, t));  // roof slab

    appendPerimeter(map, f, wh, wh);       // ground floor walls (z in [0, fh])
    appendPerimeter(map, f, fh + wh, wh);  // second floor walls (z in [fh, 2fh])

    // Exterior roof ramp: a Wedge whose slope rises along local +x, its high edge
    // flush against the -x wall (x = -fp) at the roof top, its low edge on the
    // ground beyond it. Placed on the -x face so the y_sign flip mirrors it to
    // the same side on the south house.
    double const roof_top = 2.0 * fh + 2.0 * t;  // top surface of the roof slab
    double const ramp_hx = k_house_ramp_run_m / 2.0;
    unbound::StructurePrimitive ramp =
        f.box(-fp - ramp_hx, 0.0, roof_top / 2.0, ramp_hx, k_house_ramp_half_w_m, roof_top / 2.0);
    ramp.kind = unbound::StructureKind::k_wedge;
    map.structures.push_back(ramp);
}

// ============================================================================
// Bridge -- an elevated level deck spanning the low centre of the bowl along the
// y (north-south) axis, self-mirror-symmetric about y=0. Built as
// k_bridge_unit_count identical units chained contiguously along y (odd count ->
// the middle unit straddles y=0, the rest mirror in pairs), each keeping its own
// gap. Cross-section (along x):
//   vertical wall | quarter-pipe | flat 10 m deck | quarter-pipe | vertical wall
// The quarter-pipes are skiable transitions from the flat up to 3 m walls. In
// the middle third of each unit the deck slab and its pipes are removed (from-
// below access), leaving the two side walls free-standing (wall-grinding) plus a
// thin central divider spanning the gap. The level deck stays below the bowl's
// rising rim only near the centre, so the chain length is bounded to keep it
// elevated end to end.
// ============================================================================
constexpr double k_bridge_deck_z_m = 14.0;           // world height of the deck top
constexpr double k_bridge_half_len_m = 50.0;         // half length of one unit along y
constexpr int k_bridge_unit_count = 5;               // odd -> middle unit straddles y=0
constexpr double k_bridge_gap_fraction = 1.0 / 3.0;  // middle third of each unit is the gap
constexpr double k_bridge_half_width_m = 5.0;        // 10 m flat deck
constexpr double k_bridge_slab_half_h_m = 0.3;
constexpr double k_bridge_qpipe_radius_m = 2.0;
constexpr double k_bridge_wall_half_t_m = 0.2;
constexpr double k_bridge_wall_half_h_m = 1.5;  // 3 m tall vertical walls
constexpr double k_bridge_center_wall_half_t_m = 0.15;
constexpr double k_bridge_center_wall_half_h_m = 2.0;
// Outer wall x-offset from the deck centre.
constexpr double k_bridge_wall_x_m =
    k_bridge_half_width_m + k_bridge_qpipe_radius_m + k_bridge_wall_half_t_m;

// One deck end-section (a flat slab + its two quarter-pipes) centered at
// section_cy with the given half-length along y.
void appendBridgeSection(unbound::GameMap& map, double section_cy, double section_half_len) {
    double const zt = k_bridge_deck_z_m;
    double const hw = k_bridge_half_width_m;
    double const r = k_bridge_qpipe_radius_m;
    // Flat deck slab (top at zt).
    map.structures.push_back(levelBox(0.0, section_cy, zt - k_bridge_slab_half_h_m, hw,
                                      section_half_len, k_bridge_slab_half_h_m));
    // Quarter-pipes: axis a radius above the deck at each flat edge, sweeping up
    // to a vertical face at the wall. +x pipe yaw 0, -x pipe yaw pi (mirrored).
    for (double side : {1.0, -1.0}) {
        unbound::StructurePrimitive pipe;
        pipe.kind = unbound::StructureKind::k_arc;
        pipe.center_x_mm = side * hw * k_mm;
        pipe.center_y_mm = section_cy * k_mm;
        pipe.center_z_mm = (zt + r) * k_mm;
        pipe.yaw_rad = side > 0.0 ? 0.0 : k_pi;
        pipe.radius_mm = r * k_mm;
        pipe.sweep_rad = k_pi_half;
        pipe.length_mm = 2.0 * section_half_len * k_mm;
        pipe.arc_concave = true;
        map.structures.push_back(pipe);
    }
}

// One bridge unit centered at unit_cy along y: two solid end-sections flanking a
// central gap, two full-length side walls (free-standing across the gap), and a
// divider spanning the gap. Internally symmetric about unit_cy.
void appendBridgeUnit(unbound::GameMap& map, double unit_cy) {
    double const half_len = k_bridge_half_len_m;
    double const gap_half = half_len * k_bridge_gap_fraction;
    double const sec_half = (half_len - gap_half) / 2.0;
    double const sec_cy = gap_half + sec_half;
    appendBridgeSection(map, unit_cy + sec_cy, sec_half);
    appendBridgeSection(map, unit_cy - sec_cy, sec_half);

    // Side walls: continuous full length, so they stand free across the gap.
    double const wall_z = k_bridge_deck_z_m + k_bridge_wall_half_h_m;
    for (double side : {1.0, -1.0}) {
        map.structures.push_back(levelBox(side * k_bridge_wall_x_m, unit_cy, wall_z,
                                          k_bridge_wall_half_t_m, half_len,
                                          k_bridge_wall_half_h_m));
    }
    // Central divider spanning the gap along y (wall to grind in open air).
    map.structures.push_back(levelBox(0.0, unit_cy, k_bridge_deck_z_m,
                                      k_bridge_center_wall_half_t_m, gap_half,
                                      k_bridge_center_wall_half_h_m));
}

// Chain the units contiguously (pitch = one unit's full length) about y=0.
void appendBridge(unbound::GameMap& map) {
    double const unit_span = 2.0 * k_bridge_half_len_m;
    int const half = k_bridge_unit_count / 2;
    for (int k = -half; k <= half; ++k) {
        appendBridgeUnit(map, static_cast<double>(k) * unit_span);
    }
}

// ============================================================================
// Circular track -- a ring of alternating half-pipe / three-quarter-pipe arcs,
// centred in x/y on the bowl's low point but held at a fixed world height well
// above the bridge -- a "flying" park reachable only by jetting up to it, not
// grounded on the terrain below. Placed parametrically around a circle; an even
// segment count with type-by-parity and yaw == angle makes the whole ring
// exactly mirror-symmetric about y=0.
// ============================================================================
// Ring radius: doubled so each element's along-track length (seg_len below)
// doubles at the same segment count and gap fraction -- segments still fill 65%
// of their slot, so they cannot overlap.
constexpr double k_track_radius_m = 80.0;
constexpr double k_track_pipe_radius_m = 3.0;
constexpr int k_track_segment_count = 8;       // even -> y=0 symmetric
constexpr double k_track_gap_fraction = 0.35;  // fraction of each slot left open
// Ridge = top of the bridge's 3 m walls, the highest point of the bridge structure.
constexpr double k_bridge_ridge_z_m = k_bridge_deck_z_m + 2.0 * k_bridge_wall_half_h_m;
constexpr double k_track_clearance_above_ridge_m = 2.0;  // gap between the ridge and the track
// Fixed world height of the track's ride surface (not terrain-following).
constexpr double k_track_elevation_z_m = k_bridge_ridge_z_m + k_track_clearance_above_ridge_m;

void appendTrack(unbound::GameMap& map) {
    double const slot_arc = 2.0 * k_pi * k_track_radius_m / k_track_segment_count;
    double const seg_len = (1.0 - k_track_gap_fraction) * slot_arc;
    for (int i = 0; i < k_track_segment_count; ++i) {
        double const theta = 2.0 * k_pi * i / k_track_segment_count;
        double const x = k_track_radius_m * std::cos(theta);
        double const y = k_track_radius_m * std::sin(theta);
        unbound::StructurePrimitive seg;
        seg.kind = unbound::StructureKind::k_arc;
        seg.center_x_mm = x * k_mm;
        seg.center_y_mm = y * k_mm;
        seg.center_z_mm = (k_track_elevation_z_m + k_track_pipe_radius_m) * k_mm;
        seg.yaw_rad = theta;  // extrusion runs tangent to the ring
        seg.radius_mm = k_track_pipe_radius_m * k_mm;
        seg.sweep_rad = (i % 2 == 0) ? k_pi : 3.0 * k_pi_half;  // half / three-quarter
        seg.length_mm = seg_len * k_mm;
        seg.arc_concave = true;
        // Free-floating in the air: both sweep ends are exposed, so round the
        // lips (coping) rather than leaving a raw flat cut.
        seg.arc_edge = unbound::ArcEdge::k_rounded;
        map.structures.push_back(seg);
    }
}

// Total y half-span of the chained bridge (its north/south end position).
constexpr double k_bridge_chain_half_span_m =
    (k_bridge_unit_count / 2) * (2.0 * k_bridge_half_len_m) + k_bridge_half_len_m;
// North/south house center: just past each bridge end, along y. Houses are 14 m
// wide (> the ~14.8 m bridge footprint), so a left/right split at each end has no
// room -- one house per end instead of two side-by-side pairs.
constexpr double k_house_offset_y_m =
    k_bridge_chain_half_span_m + k_house_bridge_gap_m + k_house_half_fp_m;

// ============================================================================
// NW speed park -- a launch ramp feeding parallel attach-target lanes. The ramp
// sits at the NW edge (highest bowl terrain) and drops eastward; eight lanes run
// east from its foot to the map border. The park floats at a fixed working
// elevation above the bowl (like the flying track), reached by jetting to the
// ramp top; the long pipes' eastern ends run into the rising east bowl.
// Lanes, north (far left) to south (right-most): half-pipe, six yawed walls
// (0..90 deg), full pipe + rotating-gap parcours. Travel is east (+x).
//
// A long, steeply-yawed wall necessarily reaches across neighbouring lanes at
// this pitch -- that is inherent to the rotating-wall request; overlapping
// static primitives collide correctly (deepest-penetration push-out), and each
// wall is still met head-on from its own lane.
// ============================================================================
constexpr double k_map_half_m = 800.0;            // east border
constexpr double k_park_entry_x_m = -330.0;       // lanes begin here, run east
constexpr double k_park_z_m = 150.0;              // working ride elevation
constexpr double k_park_lane_y_center_m = 650.0;  // fan centred here in y
constexpr double k_park_lane_pitch_m = 14.0;      // north-south lane spacing
constexpr double k_yaw_east = -k_pi_half;         // extrude an arc along world +x

// Ramp: a wedge whose slope rises along local +x, so yaw pi puts the high edge
// west and the skier runs east downhill. ~400 m run, 120 m drop.
constexpr double k_ramp_run_m = 400.0;
constexpr double k_ramp_drop_m = 120.0;
constexpr double k_ramp_half_w_m = 15.0;  // 30 m wide, comfortable to aim
constexpr double k_ramp_east_x_m = k_park_entry_x_m - 20.0;

// Half-pipe (lane 1): a U opening up -- sweep pi centred on the bottom via a
// -pi/2 sweep start -- with rounded coping on both rims.
constexpr double k_hpipe_radius_m = 4.0;

// Walls (lanes 2-7): six long, high boxes, yaw 0..90 deg in 18 deg steps.
constexpr int k_wall_count = 6;
constexpr double k_wall_half_len_m = 20.0;  // 40 m long
constexpr double k_wall_half_t_m = 0.5;     // 1 m thick
constexpr double k_wall_half_h_m = 5.0;     // 10 m high
constexpr double k_wall_center_x_m = k_park_entry_x_m + k_wall_half_len_m + 10.0;
constexpr double k_wall_yaw_step_rad = k_pi / 10.0;  // 18 deg

// Full pipe + parcours (lane 8): a closed 6 m pipe for ~400 m, then 270-deg
// segments to the border whose opening rotates 45 deg per segment so the missing
// quarter walks around the circumference (top, side, bottom, side, ...).
constexpr double k_fpipe_radius_m = 3.0;
constexpr double k_fpipe_full_len_m = 400.0;
constexpr double k_fpipe_seg_len_m = 10.0;
constexpr double k_pipe_gap_rotation_rad = k_pi / 4.0;  // 45 deg per segment

// The lane-7 wall (yaw 90 deg) runs parallel to world y and crosses the full
// pipe's plane; it is split around a cutout sized to the pipe's outer shell
// (ride radius + wall thickness) plus a clearance margin.
constexpr double k_fpipe_wall_t_m = 0.3;  // matches StructurePrimitive::thickness_mm default
constexpr double k_fpipe_outer_radius_m = k_fpipe_radius_m + k_fpipe_wall_t_m;
constexpr double k_wall_gap_margin_m = 0.5;
constexpr double k_wall_gap_half_m = k_fpipe_outer_radius_m + k_wall_gap_margin_m;

// A concave arc extruded east along +x at the park elevation.
unbound::StructurePrimitive eastPipe(double center_x_m, double lane_y_m, double radius_m,
                                     double length_m, double sweep_rad) {
    unbound::StructurePrimitive s;
    s.kind = unbound::StructureKind::k_arc;
    s.center_x_mm = center_x_m * k_mm;
    s.center_y_mm = lane_y_m * k_mm;
    s.center_z_mm = (k_park_z_m + radius_m) * k_mm;  // trough at k_park_z_m
    s.yaw_rad = k_yaw_east;
    s.radius_mm = radius_m * k_mm;
    s.sweep_rad = sweep_rad;
    s.length_mm = length_m * k_mm;
    s.arc_concave = true;
    return s;
}

void appendSpeedPark(unbound::GameMap& map) {
    auto const lane_y = [](int i) {
        return k_park_lane_y_center_m + (3.5 - static_cast<double>(i)) * k_park_lane_pitch_m;
    };

    // Launch ramp (wedge, yaw pi: high edge west, runs east downhill).
    double const ramp_half_z = k_ramp_drop_m / 2.0;
    unbound::StructurePrimitive ramp =
        levelBox(k_ramp_east_x_m - k_ramp_run_m / 2.0, k_park_lane_y_center_m,
                 k_park_z_m + ramp_half_z, k_ramp_run_m / 2.0, k_ramp_half_w_m, ramp_half_z);
    ramp.kind = unbound::StructureKind::k_wedge;
    ramp.yaw_rad = k_pi;
    map.structures.push_back(ramp);

    // Lane 1: half-pipe (U opening up), rounded coping, to the border.
    double const hpipe_len = k_map_half_m - k_park_entry_x_m;
    unbound::StructurePrimitive hpipe = eastPipe(0.5 * (k_park_entry_x_m + k_map_half_m), lane_y(0),
                                                 k_hpipe_radius_m, hpipe_len, k_pi);
    hpipe.sweep_start_rad = -k_pi_half;  // centre the sweep on the bottom -> opens up
    hpipe.arc_edge = unbound::ArcEdge::k_rounded;
    map.structures.push_back(hpipe);

    // Lanes 2-7: six long, high walls, yaw 0..90 deg. The last (90 deg) one is
    // built separately below with a cutout for the full pipe.
    for (int i = 0; i < k_wall_count - 1; ++i) {
        unbound::StructurePrimitive wall =
            levelBox(k_wall_center_x_m, lane_y(1 + i), k_park_z_m + k_wall_half_h_m,
                     k_wall_half_len_m, k_wall_half_t_m, k_wall_half_h_m);
        wall.yaw_rad = static_cast<double>(i) * k_wall_yaw_step_rad;
        map.structures.push_back(wall);
    }

    // Perpendicular (90 deg) wall: split into left/right pieces framing the
    // pipe-width opening plus a top piece capping it; no bottom piece because
    // the opening already reaches below the wall's own base.
    {
        double const wall_yaw = static_cast<double>(k_wall_count - 1) * k_wall_yaw_step_rad;
        double const wall_cy = lane_y(k_wall_count);
        double const wall_cz = k_park_z_m + k_wall_half_h_m;
        double const gap_cy = lane_y(k_wall_count + 1) - wall_cy;  // lane 8 sits one pitch south
        double const gap_cz = k_fpipe_radius_m - k_wall_half_h_m;  // pipe axis vs wall centre

        double const gap_lo = gap_cy - k_wall_gap_half_m;
        double const gap_hi = gap_cy + k_wall_gap_half_m;
        double const wall_lo = -k_wall_half_len_m;
        double const wall_hi = k_wall_half_len_m;

        auto const wall_piece = [&](double y_off, double y_half, double z_off, double z_half) {
            unbound::StructurePrimitive p =
                levelBox(k_wall_center_x_m, wall_cy + y_off, wall_cz + z_off, y_half,
                         k_wall_half_t_m, z_half);
            p.yaw_rad = wall_yaw;
            map.structures.push_back(p);
        };
        wall_piece((wall_lo + gap_lo) / 2.0, (gap_lo - wall_lo) / 2.0, 0.0, k_wall_half_h_m);
        wall_piece((gap_hi + wall_hi) / 2.0, (wall_hi - gap_hi) / 2.0, 0.0, k_wall_half_h_m);
        double const top_lo = gap_cz + k_wall_gap_half_m;
        wall_piece(gap_cy, k_wall_gap_half_m, (top_lo + k_wall_half_h_m) / 2.0,
                   (k_wall_half_h_m - top_lo) / 2.0);
    }

    // Lane 8: closed full pipe, then rotating 270-deg segments to the border.
    double const lane = lane_y(7);
    double const full_end_x = k_park_entry_x_m + k_fpipe_full_len_m;
    map.structures.push_back(eastPipe(0.5 * (k_park_entry_x_m + full_end_x), lane, k_fpipe_radius_m,
                                      k_fpipe_full_len_m, 2.0 * k_pi));

    int const seg_count = static_cast<int>((k_map_half_m - full_end_x) / k_fpipe_seg_len_m);
    for (int i = 0; i < seg_count; ++i) {
        double const seg_cx = full_end_x + (static_cast<double>(i) + 0.5) * k_fpipe_seg_len_m;
        unbound::StructurePrimitive seg =
            eastPipe(seg_cx, lane, k_fpipe_radius_m, k_fpipe_seg_len_m, 3.0 * k_pi_half);
        seg.sweep_start_rad = static_cast<double>(i) * k_pipe_gap_rotation_rad;
        seg.arc_edge = unbound::ArcEdge::k_rounded;  // exposed gap edges -> coping
        map.structures.push_back(seg);
    }
}

void appendStructures(unbound::GameMap& map) {
    appendBridge(map);
    appendTrack(map);
    appendSpeedPark(map);
    // A mirrored north/south house pair, straddling the deck's x=0 centerline so
    // exiting either end of the bridge leads straight into a house.
    appendHouse(map, 0.0, k_house_offset_y_m, 1.0);    // north
    appendHouse(map, 0.0, -k_house_offset_y_m, -1.0);  // south
}

}  // namespace

int main() {
    constexpr double k_width_m = 1600.0;
    constexpr double k_depth_m = 1600.0;
    constexpr double k_cell_size_m = 4.0;

    unbound::MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(k_width_m / k_cell_size_m) + 1;
    layer.grid_height = static_cast<std::uint32_t>(k_depth_m / k_cell_size_m) + 1;
    layer.heights_m.resize(static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);

    for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
        double const y = -k_depth_m / 2.0 + iy * k_cell_size_m;
        for (std::uint32_t ix = 0; ix < layer.grid_width; ++ix) {
            double const x = -k_width_m / 2.0 + ix * k_cell_size_m;
            std::size_t const idx = static_cast<std::size_t>(iy) * layer.grid_width + ix;

            layer.heights_m[idx] = static_cast<float>(heightM(x, y));

            double dhdx = 0.0, dhdy = 0.0;
            heightGradient(x, y, &dhdx, &dhdy);
            double const nx = -dhdx, ny = -dhdy, nz = 1.0;
            double const len = std::sqrt(nx * nx + ny * ny + nz * nz);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(nx / len);
            layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(ny / len);
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(nz / len);
        }
    }

    unbound::GameMap map;
    map.width_m = k_width_m;
    map.depth_m = k_depth_m;
    map.cell_size_m = k_cell_size_m;
    map.layers.push_back(std::move(layer));

    appendStructures(map);

    std::string const out_path =
        "maps/ubdev_rolling_hills" + std::string(unbound::k_map_file_extension);
    unbound::saveMap(map, out_path);
    std::printf("wrote %s (%u x %u grid, %zu structures)\n", out_path.c_str(),
                map.layers[0].grid_width, map.layers[0].grid_height, map.structures.size());
    return 0;
}
