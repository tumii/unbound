#pragma once

#include <cstdint>

namespace fpsz {

// Which shape a StructurePrimitive is. A closed set: buildings/blocks,
// ramps, and pipes. Serialized as the record's leading tag byte.
enum class StructureKind : std::uint8_t {
    k_box = 0,    // OrientedBox: axis-aligned block, yawed about +z.
    k_wedge = 1,  // Wedge: a box with one face sloped (a ramp).
    k_arc = 2,    // ArcSegment: an extruded circular arc (pipe).
};

// A single map structure the heightfield cannot express (vertical faces,
// overhangs, multi-valued height). Plain data only -- the mesh builders and
// the (later) contact query name this without pulling in any algorithm.
//
// All lengths are doubles in millimetres, matching the heightfield's stored
// units; orientation is yaw-only (rotation about world +z, radians). Fields
// are shared across kinds; each kind reads only the subset documented below.
struct StructurePrimitive {
    StructureKind kind = StructureKind::k_box;

    // Center in world millimetres (x, y horizontal, z up). Common to all kinds;
    // for the arc it is the point the horizontal axis passes through.
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double center_z_mm = 0.0;

    // Rotation about world +z, radians. The only orientation freedom.
    double yaw_rad = 0.0;

    // Box, wedge: local half-extents. The wedge's top face slopes from
    // z = -half_z_mm at local -x up to z = +half_z_mm at local +x (a ramp
    // rising along local +x); half_x/half_y are its footprint.
    double half_x_mm = 0.0;
    double half_y_mm = 0.0;
    double half_z_mm = 0.0;

    // Arc: circular arc about the local-y (horizontal) axis, extruded by
    // length_mm along that axis. sweep_rad is the arc span (pi/2 quarter-pipe,
    // pi half-pipe, 3*pi/2 three-quarter). angle 0 sits directly below the
    // axis and sweeps toward local +x/+z.
    double radius_mm = 0.0;
    double sweep_rad = 0.0;
    double length_mm = 0.0;

    // Arc: true = the concave (inner) face is the ride surface; its outward
    // normal points toward the axis.
    bool arc_concave = true;
};

}  // namespace fpsz
