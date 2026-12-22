/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief One push-out contact from the surface query: the outward unit normal (world, pointing
///   out of the structure toward the body), the penetration depth to separate, the world contact
///   point, and `solid_index` -- the element's index in the `solids` span the query was given.
struct SurfaceContact {
    Vec3<double> normal;
    Length penetration;
    Vec3<Length> point;
    std::size_t solid_index = 0;
};

/// \brief Phase 1 surface query against `solids` for the UPRIGHT capsule (`capsule_bottom`/
///   `capsule_top` its axis endpoints) or a sphere (the degenerate bottom == top).
/// \detail Every solid is an obstacle -- support-vs-obstacle classification (standing on a
///   roof, skiing a pipe wall) is Phase 2, so this returns only push-out contacts, in `solids`
///   order for deterministic resolution (`solid_index` is the element's index in `solids`;
///   contacts are returned in ascending index order). A solid is tested exactly only when
///   its bounding sphere meets the body's (centre (capsule_bottom + capsule_top) / 2, reach
///   |capsule_top - capsule_bottom| / 2 + radius). The solids considered are
///   forEachSolidCandidate(solids, centre +- (reach + k_solid_query_pad_mm)): a solid the body
///   touches has a point in that box, and its grid box contains the solid, so every solid with a
///   contact is among them and the result is the same with and without a grid. Pure: a function of
///   (solids, geometry) only -- a `std::vector<StructurePrimitive>` (e.g. `map.structures`)
///   converts implicitly to a SolidSet without a grid -- structures/deployables are
///   static-for-the-tick data, so this keeps step() a pure function of (state, input, map).
std::vector<SurfaceContact> queryStructureContacts(SolidSet solids,
                                                   Vec3<Length> const& capsule_bottom,
                                                   Vec3<Length> const& capsule_top, Length radius);

/// \brief A structure face classified as walking SUPPORT this tick: whether one was found, its
///   outward unit normal and the support surface height (contact-point z) that breaks the
///   nearest-below competition against terrain ground.
/// \detail `normal` is +z and `supported` false when nothing qualifies.
struct StructureSupport {
    bool supported = false;
    Vec3<double> normal{0.0, 0.0, 1.0};
    double height_mm = 0.0;
};

/// \brief Whether any structure face bears the UPRIGHT capsule as walking support this tick (a
///   roof, platform, crate or deployable top stood on).
/// \detail A face supports when `faceSupportsBody(normal, gap_mm)` (volume_contact.hpp) holds for
///   the capsule-to-face gap: its outward normal is within `k_walk_support_cos` of +z and the
///   capsule is within `k_ground_epsilon_mm` of it (or penetrating). The face test and the
///   reported normal use `ledgeAwareNormal(s, contact, feet, radius, capsule_top.z + radius -
///   feet.z)` (step_up.hpp) with feet = `capsule_bottom - radius * z`, where `contact` is the
///   capsule's contact (radius inflated by `k_ground_epsilon_mm`) with the solid: a step edge
///   supports with normal (0, 0, 1), a wall edge never supports, a face is judged on its own
///   normal. When several faces qualify the deepest (greatest penetration) wins, the lower index on
///   a tie. The ski field is not support: it is ski_field.hpp's. Pure -- `solids` are
///   static-for-the-tick data. The body sphere uses radius + k_ground_epsilon_mm; solids are
///   visited as in queryStructureContacts, so the result is the same with and without a grid.
StructureSupport classifyStructureSupport(SolidSet solids, Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius);

/// \brief The nearest point on any structure primitive to an arbitrary world point, with that
///   face's outward unit normal (pointing from the surface toward the point) and the
///   point-to-surface distance.
/// \detail `found` is false when no structure lies within `max_distance`.
struct NearestSurface {
    bool found = false;
    Vec3<Length> point{};
    Vec3<double> normal{0.0, 0.0, 1.0};
    Length distance{};
};

/// \brief Nearest structure surface to `query_point`, searched out to `max_distance`.
/// \detail Unlike queryStructureContacts / classifyStructureSupport this needs no overlap or
///   contact, so it answers "where is the nearest wall/pipe I could aim at" unconditionally.
///   Read by the explosion's distance to a deployable's solid (explosion.hpp).
///   Brute force over every solid (counts are tiny). Pure -- a function of (solids, point) only.
NearestSurface nearestStructureSurface(std::span<StructurePrimitive const> solids,
                                       Vec3<Length> const& query_point, Length max_distance);

/// \brief Swept variant guarding against tunneling: sweeps the upright capsule from a start pose
///   to an end pose (both axis endpoints translate together, no rotation) in linear substeps and
///   returns the contacts at the FIRST substep that touches any solid, with `*hit_t` set to
///   that substep fraction in [0, 1] (0 if already overlapping at the start).
/// \detail Empty, and `*hit_t` untouched, when the swept path never touches a solid. The solids
///   whose indices are in `skipped` are not tested at all: they never touch and never appear in
///   the result.
std::vector<SurfaceContact> sweptStructureContacts(
    SolidSet solids, Vec3<Length> const& bottom_start, Vec3<Length> const& top_start,
    Vec3<Length> const& bottom_end, Vec3<Length> const& top_end, Length radius, double* hit_t,
    std::span<std::size_t const> skipped = {});

}  // namespace unbound
