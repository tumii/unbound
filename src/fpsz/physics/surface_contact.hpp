#pragma once

#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"
#include "src/fpsz/world/structure_primitive.hpp"

namespace fpsz {

// One push-out contact from the surface query: the outward unit normal (world,
// pointing out of the structure toward the body), the penetration depth to
// separate, and the world contact point.
struct SurfaceContact {
    Vec3<double> normal;
    Length penetration;
    Vec3<Length> point;
};

// Phase 1 surface query against the map's structures. Every structure is an
// obstacle -- support-vs-obstacle classification (standing on a roof, skiing a
// pipe wall) is Phase 2, so this returns only push-out contacts, in structure
// (map) order for deterministic resolution. Tests the UPRIGHT capsule
// (`capsule_bottom`/`capsule_top` its axis endpoints) or a sphere (the
// degenerate bottom == top). A cheap per-structure bounding-sphere reject
// prunes the exact test; structure counts are tiny, so nothing fancier.
//
// Pure: a function of (structures, geometry) only -- structures are static map
// data, so this keeps step() a pure function of (state, input, map).
std::vector<SurfaceContact> queryStructureContacts(
    std::vector<StructurePrimitive> const& structures, Vec3<Length> const& capsule_bottom,
    Vec3<Length> const& capsule_top, Length radius);

// A structure face classified as skiable SUPPORT this tick: the surface the
// body stands or skis on (outward unit normal), whether one was found, and the
// support surface height (contact-point z) used to break the nearest-below
// competition against terrain ground. `normal` is +z and `supported` false when
// nothing qualifies.
struct StructureSupport {
    bool supported = false;
    Vec3<double> normal{0.0, 0.0, 1.0};
    double height_mm = 0.0;
};

// Classifies whether any structure face supports the UPRIGHT capsule this tick
// (the stand/ski surface), per the walk-vs-ski stickiness rule and its
// hysteresis:
//  * walking (not actively skiing): a face supports only if its outward normal
//    is within k_walk_support_cos of +z AND the capsule is in true contact
//    (within k_ground_epsilon_mm) -- terrain-tight, so a body never hovers with
//    gravity cancelled above a roof.
//  * actively skiing (`ski_held` AND tangential speed >= k_ski_min_speed): the
//    angle cap is dropped -- ANY contacted face is support, so a vertical pipe
//    wall becomes ridable. Here the distance uses the wider attach/detach band
//    below (gravity runs tangentially down the face, so it can't float).
//  * distance hysteresis (skiing): a fresh attach needs the capsule within
//    k_support_attach_mm of the face; once attached (`was_attached`) it stays
//    within the wider k_support_detach_mm band.
//  * speed hysteresis: while attached and skiing, a face stays support until
//    tangential speed drops below k_ski_detach_speed (< k_ski_min_speed).
//  * angle gating: a fresh attach (`!was_attached`) needs the face normal within
//    90 deg of vertical (normal.z >= -k_attach_overhang_slack), so a wall grips
//    but an overhang does not. An already-attached body (`was_attached`) may ride
//    past vertical only if the new normal stays within k_attach_continue_cos of
//    `prev_attach_normal` AND the face is a curved arc whose radius supplies the
//    centripetal accel gravity needs there -- a flat overhang never qualifies.
// `arc_concave` selects an arc's ride face: only the named (concave/convex)
// side supports; the back face is push-out only. When several faces qualify the
// deepest (greatest penetration) wins. Pure -- structures are static map data.
StructureSupport classifyStructureSupport(std::vector<StructurePrimitive> const& structures,
                                          Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius,
                                          Vec3<Speed> const& velocity, bool ski_held,
                                          bool was_attached,
                                          Vec3<double> const& prev_attach_normal = {0.0, 0.0, 1.0});

// The nearest point on any structure primitive to an arbitrary world point,
// with that face's outward unit normal (pointing from the surface toward the
// point) and the point-to-surface distance. `found` is false when no structure
// lies within `max_distance`.
struct NearestSurface {
    bool found = false;
    Vec3<Length> point{};
    Vec3<double> normal{0.0, 0.0, 1.0};
    Length distance{};
};

// Nearest structure surface to `query_point`, searched out to `max_distance` --
// unlike queryStructureContacts / classifyStructureSupport this needs no overlap
// or contact, so it answers "where is the nearest wall/pipe I could aim at"
// unconditionally. Read-only UI preview only (the attach-indicator arrow); it
// never feeds authoritative state. Brute force over every structure (counts are
// tiny). Pure -- a function of (structures, point) only.
NearestSurface nearestStructureSurface(std::vector<StructurePrimitive> const& structures,
                                       Vec3<Length> const& query_point, Length max_distance);

// Swept variant guarding against tunneling: sweeps the upright capsule from a
// start pose to an end pose (both axis endpoints translate together, no
// rotation) in linear substeps and returns the contacts at the FIRST substep
// that touches any structure, with `*hit_t` set to that substep fraction in
// [0, 1] (0 if already overlapping at the start). Empty, and `*hit_t`
// untouched, when the swept path never touches a structure.
std::vector<SurfaceContact> sweptStructureContacts(
    std::vector<StructurePrimitive> const& structures, Vec3<Length> const& bottom_start,
    Vec3<Length> const& top_start, Vec3<Length> const& bottom_end, Vec3<Length> const& top_end,
    Length radius, double* hit_t);

}  // namespace fpsz
