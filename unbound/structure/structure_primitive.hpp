/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/structure/structure_style.hpp"

namespace unbound {

/// \brief Which shape a StructurePrimitive is.
/// \detail A closed set: buildings/blocks, ramps, pipes, towers/cones, balls, pipe
/// corners/bowls and capsules (rocks, crystals). Serialized as the record's leading tag byte.
enum class StructureKind : std::uint8_t {
    k_box = 0,      ///< Oriented block, yawed about +z and tilted by pitch_rad and roll_rad;
                    ///< its top face may be inset per side (a tapered tower).
    k_wedge = 1,    ///< Wedge: a box with one face sloped (a ramp), yawed and tilted like the
                    ///< box.
    k_arc = 2,      ///< ArcSegment: an extruded, thick-walled circular pipe.
    k_frustum = 3,  ///< Vertical truncated cone about the +z axis through (center_x, center_y):
                    ///< radius_mm at z = center_z - half_z, top_radius_mm at center_z + half_z;
                    ///< equal radii = cylinder, top_radius_mm 0 = cone. Ignores yaw_rad,
                    ///< pitch_rad and roll_rad.
    k_sphere = 4,   ///< Sphere of radius_mm about the centre. Ignores yaw_rad, pitch_rad and
                    ///< roll_rad.
    k_bend = 5,     ///< A pipe cross-section (the arc's: ride radius, thickness, sweep, concave,
                    ///< edge) revolved about the vertical axis through (center_x, center_y) by
                    ///< bend_rad, its centreline a horizontal circle of radius bend_radius_mm at
                    ///< z = center_z. At revolution angle phi (0 at the yaw direction,
                    ///< counter-clockwise seen from +z) the cross-section lies in the vertical
                    ///< plane along u(phi) = (cos(yaw+phi), sin(yaw+phi)), with the arc's local
                    ///< +x = u(phi) and local +z = up, centred bend_radius_mm out along u.
                    ///< bend_radius_mm > 0: a corner. bend_radius_mm = 0: a bowl, whose
                    ///< cross-section lies on one side of the axis (angles within [0, pi]: the
                    ///< u side; within [-pi, 0]: the -u side).
    k_capsule = 6,  ///< Capsule: every point within radius_mm of the segment from
                    ///< centre - half_z_mm * a to centre + half_z_mm * a, where
                    ///< a = (cos(yaw_rad) sin(pitch_rad), sin(yaw_rad) sin(pitch_rad),
                    ///< cos(pitch_rad)) is structureAxes(s).z (world/structure_frame.hpp):
                    ///< pitch_rad 0 stands it upright, a positive pitch_rad leans its upper end
                    ///< toward the yaw direction. Ignores roll_rad. half_z_mm 0 is the sphere of
                    ///< radius_mm. A baked capsule has radius_mm > 0 and half_z_mm >= 0.
};

/// \brief Whether a structure is built (a structure) or natural terrain (unstructured: rocks,
///   cliffs, crystals).
/// \detail Serialized as one byte after the kind. Every kind takes either value; deployable solids
///   are k_structured. In a loaded map the unstructured structures are exactly the runs
///   GameMap::features names (mapFeaturesError, world/map_data.hpp).
enum class StructureSurface : std::uint8_t {
    k_structured = 0,    ///< A built structure.
    k_unstructured = 1,  ///< Natural terrain, part of one MapFeature.
};

/// \brief How a pipe's sweep ENDS are finished, where the inner and outer
/// shells of a thick-walled arc meet.
/// \detail Serialized as one byte after the arc fields.
enum class ArcEdge : std::uint8_t {
    k_straight = 0,  ///< Flat radial cut joining the inner shell to the outer.
    k_rounded = 1,   ///< Semicircular lip (radius = half the wall thickness)
                     ///< blending the outer shell smoothly back to the inner one.
};

/// \brief A single map structure the heightfield cannot express (vertical
/// faces, overhangs, multi-valued height).
/// \detail Plain data only -- the mesh builders and the contact query
/// name this without pulling in any algorithm. All lengths are doubles in
/// millimetres, matching the heightfield's stored units; orientation is
/// a yaw about world +z for every kind, plus pitch and roll for a box or wedge
/// and pitch for a capsule (see pitch_rad). Fields are shared across
/// kinds; each kind reads only the subset documented below.
/// \todo ISSUE 26-07-20-01 Structure primitives: 3-axis orientation and prefabs
struct StructurePrimitive {
    StructureKind kind = StructureKind::k_box;

    // Built structure or natural terrain; read the same way for every kind.
    StructureSurface surface = StructureSurface::k_structured;

    // Center in world millimetres (x, y horizontal, z up). Common to all kinds;
    // for the arc it is the point the horizontal axis passes through.
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double center_z_mm = 0.0;

    // Rotation about world +z, radians. Every kind reads it (frustum and sphere excepted, see
    // StructureKind); for a box, wedge or capsule it is applied after the tilt.
    double yaw_rad = 0.0;

    // The tilt, radians: box and wedge read both, the capsule reads pitch_rad only (its roll_rad is
    // ignored), every other kind ignores both. The local-to-world
    // rotation is R = Rz(yaw_rad) * Ry(pitch_rad) * Rx(roll_rad), right-handed about the local
    // axes: roll turns local +y toward local +z, pitch turns local +z toward local +x (a positive
    // pitch lowers the local +x end), then yaw turns about world +z. Both 0 = upright. Authored
    // ranges: pitch in [-pi/2, pi/2], roll in [-pi, pi]. structureAxes (world/structure_frame.hpp)
    // is the one implementation.
    double pitch_rad = 0.0;
    double roll_rad = 0.0;

    // Box, wedge: local half-extents. Frustum: half_z_mm is its half height (center_z_mm is the
    // mid-height); half_x/half_y are unused. The wedge's top face slopes from
    // z = -half_z_mm at local -x up to z = +half_z_mm at local +x (a ramp
    // rising along local +x); half_x/half_y are its footprint. Capsule: half_z_mm is the half
    // length of its axis segment.
    double half_x_mm = 0.0;
    double half_y_mm = 0.0;
    double half_z_mm = 0.0;

    // Frustum: radius_mm is the bottom face's radius. Sphere and capsule: radius_mm is its radius.
    // Arc: circular arc about the local-y (horizontal) axis, extruded by
    // length_mm along that axis. sweep_rad is the arc span (pi/2 quarter-pipe,
    // pi half-pipe, 3*pi/2 three-quarter, 2*pi a closed pipe). The covered
    // angles run [sweep_start_rad, sweep_start_rad + sweep_rad], measured from
    // the zero directly below the axis, sweeping toward local +x/+z. radius_mm
    // is the RIDE surface's radius; the wall's other shell sits thickness_mm
    // away on the non-ride side (see thickness_mm). A sweep_rad >= 2*pi is a
    // closed ring: no sweep ends, no lips, every angle in-sweep.
    double radius_mm = 0.0;
    double sweep_start_rad = 0.0;
    double sweep_rad = 0.0;
    double length_mm = 0.0;

    // Arc: true = the concave (inner) face is the ride surface; its outward
    // normal points toward the axis.
    bool arc_concave = true;

    // Arc: pipe wall thickness. The ride surface stays at radius_mm; the wall
    // extends thickness_mm to the NON-ride side -- outward (to radius_mm +
    // thickness_mm) for a concave ride, inward (to radius_mm - thickness_mm)
    // for a convex one. Default 300mm.
    double thickness_mm = 300.0;

    // Arc and bend: how each sweep end is finished (flat cut vs rounded lip).
    ArcEdge arc_edge = ArcEdge::k_straight;

    // Frustum: the top face's radius (radius_mm is the bottom's). Default 0.
    double top_radius_mm = 0.0;

    // Box: how far each side of the top face sits inward of the bottom face's side, measured
    // horizontally in the yaw-local frame (negative = outward, the top overhangs). The side face at
    // local -x runs from x = -half_x_mm at z = -half_z_mm to x = -half_x_mm + top_inset_neg_x_mm at
    // z = +half_z_mm; likewise +x (x = half_x_mm - top_inset_pos_x_mm at the top), -y and +y. All
    // four 0 = a plain box. Read only for k_box.
    double top_inset_neg_x_mm = 0.0;
    double top_inset_pos_x_mm = 0.0;
    double top_inset_neg_y_mm = 0.0;
    double top_inset_pos_y_mm = 0.0;

    // Render only: added to a box's or wedge's local grid coordinate (structure_mesh's
    // local_position), so the pieces a cut splits one host into keep the host's 1 m grid phase.
    // The bake adds it on cut pieces (piece centre minus host centre, in the shared local frame,
    // plus the host's own offset). An arc or bend reads only grid_offset_y_mm, added to its along
    // coordinate; the bake's join pass (markJoinedPipeEnds) sets it so a joined pipe's grid
    // continues. Any other structure keeps the value it was given (0 by default). Round-trips
    // through the .map.ubd (saveMap/loadMap). The sim never reads it.
    double grid_offset_x_mm = 0.0;
    double grid_offset_y_mm = 0.0;
    double grid_offset_z_mm = 0.0;

    // Arc: the axis rises `slope` mm per mm along local +y (a sheared pipe: every cross-section
    // stays vertical, in its plane local y = const, lifted by slope * local y). 0 = level.
    double slope = 0.0;

    // Bend: centreline radius (0 = a bowl) and revolution angle in (0, 2*pi]. Its cross-section is
    // read from radius_mm, sweep_start_rad, sweep_rad, arc_concave, thickness_mm and arc_edge
    // exactly as an arc's; length_mm and slope are unused.
    double bend_radius_mm = 0.0;
    double bend_rad = 0.0;

    // Arc and bend, render only: whether the start / end cross-section (arc: local y = -length/2 /
    // +length/2; bend: phi = 0 / phi = bend_rad) is joined to another pipe's end (set by the
    // bake): no end ring there and no outline on the rims at that end.
    bool start_joined = false;
    bool end_joined = false;

    // Effective draw style; bakeMap resolves the manifest's per-structure
    // colour keys against GameMap::structure_style. Read by render only; the
    // sim never reads this field.
    StructureStyle style;
};

}  // namespace unbound
