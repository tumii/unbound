#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// One horizontal map face a body resolves against: its height and the baked
// unit normal, oriented to point at the body (so a ceiling's baked up normal
// arrives negated). Normals are the baked values, never recomputed.
struct LayerPlane {
    MilliMeterF64 height_mm = 0.0 * mm;
    Vec3<double> normal{0.0, 0.0, 1.0};
};

// The horizontal faces bounding the world column a body occupies, classified
// from the map's stacked layers -- the sim-side half of the geometry/
// classification split sampleColumn draws.
//
// `ground` is the stand/ski surface: sampleColumn's bearing face, so a slab top
// is standable, a hole punched through a slab drops the body to the next surface
// down, and a body under everything resolves up against the face it is
// penetrating from below.
//
// `ceiling` blocks, never supports: under the layer doctrine it is the
// underside of a slab, so a body bonks its head on it and cannot stand on it.
// Horizontal faces only -- a shaft's vertical wall is a different kind of
// support and no part of this pair. It is the face closing over `ground`, not
// over the body, so a cavern ceiling that has descended onto its floor keeps
// blocking rather than vanishing where the two meet.
//
// A single-layer map presents at most one face per column, so `ground`
// reproduces sampleGround's height and normal bit for bit and `ceiling` is
// never set: terrain-only behavior is unchanged by construction.
//
// Pure -- a function of (map, position) only, so step() stays deterministic.
struct LayerContact {
    LayerPlane ground;
    std::optional<LayerPlane> ceiling;
    std::size_t ground_layer = 0;  // which map layer `ground` came from
};

// `z_mm` is the body's own reference point -- a capsule's feet, a sphere's
// centre; the caller applies its own clearance to the returned faces.
//
// `bearing_layer` (see sampleColumn) is the layer already bearing the body. A
// caller that classifies a DESTINATION column against the body's start-of-tick
// z must pass it, or a body carried onto higher ground reads as being under the
// slab it is walking on and gets pushed through it.
LayerContact classifyLayerContact(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                  MilliMeterF64 z_mm,
                                  std::optional<std::size_t> bearing_layer = std::nullopt);

// The vertical cylinder a body presents to a shaft's walls: `radius` about its
// position, spanning [position.z - drop, position.z + rise]. A capsule passes
// drop 0 and rise its height (position is at the feet); a round passes its own
// radius for both.
struct WallFootprint {
    Length radius{};
    Length drop{};
    Length rise{};
};

// One shaft-wall face a footprint is in contact with: the baked outward normal
// (horizontal, pointing into the opening the wall lines) and how far the
// footprint must move along it to separate.
struct WallContact {
    Vec3<double> normal;
    Length penetration{};
};

// Sweeps `footprint` from `start` to `end` against the map's shaft walls and
// returns the faces it is in contact with at the FIRST crossing, with `*hit_t`
// the fraction of the sweep where that happens (0 when already in contact at
// the start). Empty, and `*hit_t` untouched, when nothing is met.
//
// Contact geometry comes from a wall cell's grid column plus its baked normal:
// the face is the tightest plane carrying that normal that still contains the
// column's own square of world space (half a cell each way, the square
// sampleFootprintWalls's footprint rule gives it). An axis-aligned rim cell's
// face therefore lies exactly on the shaft boundary, and a diagonal corner
// cell chamfers the corner it rims. The plane is unbounded; which columns are
// looked at is what bounds a face laterally.
//
// The face is solid ONLY from the opening it lines -- the format stores a face,
// not a slab with thickness -- so a footprint whose centre starts behind the
// plane is left alone rather than shoved into the shaft.
//
// Exact, not substepped: a wall is a plane and the crossing solves in closed
// form, so a body at any speed is caught. At most one contact per outward
// direction (the deepest), so a run of coplanar rim cells pushes out once.
// Pure -- a function of (map, sweep) only.
std::vector<WallContact> sweepWallContacts(GameMap const& map, Vec3<Length> const& start,
                                           Vec3<Length> const& end, WallFootprint const& footprint,
                                           double* hit_t);

// A shaft wall classified as skiable SUPPORT this tick: the outward unit normal
// of the face ridden and the footprint-to-face gap (0 in contact or deeper).
// `normal` is meaningless when `supported` is false.
struct WallSupport {
    bool supported = false;
    Vec3<double> normal{1.0, 0.0, 0.0};
    double gap_mm = 0.0;
};

// Whether a shaft wall supports the footprint, by the rules and constants
// classifyStructureSupport (surface_contact.hpp) already applies to structure
// faces -- geometry only, so whether the attachment can HOLD stays step()'s
// dynamics job:
//  * walking (no ski key): a wall's baked normal is horizontal, so it is never
//    within k_walk_support_cos of +z and never standable.
//  * skiing (`ski_held`): the angle cap is dropped and the face supports while
//    the footprint is inside the attach/detach band.
//  * distance hysteresis: a fresh attach needs k_support_attach_mm, an
//    already-attached one (`was_attached`) holds out to k_support_detach_mm.
//    The horizontal faces in LayerContact need no such band because they are
//    disjoint in z, so "which one bears the body" is a discrete question;
//    whether a body is ON a wall is a continuous one, and would flicker.
//  * a fresh attach refuses an overhang (k_attach_overhang_slack), the same
//    gate a fresh structure grab applies.
// Faces the footprint's centre is behind are skipped, as in sweepWallContacts;
// the nearest qualifying face wins. Pure -- a function of (map, footprint).
WallSupport classifyWallSupport(GameMap const& map, Vec3<Length> const& position,
                                WallFootprint const& footprint, bool ski_held, bool was_attached);

}  // namespace fpsz
