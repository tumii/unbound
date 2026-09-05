#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/world/structure_primitive.hpp"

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
///   contacts are returned in ascending index order). A cheap per-solid bounding-sphere reject
///   prunes the exact test; solid counts are tiny, so nothing fancier. Pure: a function of
///   (solids, geometry) only -- a `std::vector<StructurePrimitive>` (e.g. `map.structures`)
///   converts implicitly, so every existing call site is unaffected -- structures/deployables are
///   static-for-the-tick data, so this keeps step() a pure function of (state, input, map).
std::vector<SurfaceContact> queryStructureContacts(std::span<StructurePrimitive const> solids,
                                                   Vec3<Length> const& capsule_bottom,
                                                   Vec3<Length> const& capsule_top, Length radius);

/// \brief A structure face classified as skiable SUPPORT this tick: the surface the body stands or
///   skis on (outward unit normal), whether one was found, the support surface height
///   (contact-point z) used to break the nearest-below competition against terrain ground, and the
///   capsule-to-face gap (0 when in contact or deeper; step()'s gap-tracking spring closes it).
/// \detail `normal` is +z and `supported` false when nothing qualifies.
struct StructureSupport {
    bool supported = false;
    Vec3<double> normal{0.0, 0.0, 1.0};
    double height_mm = 0.0;
    double gap_mm = 0.0;
};

/// \brief Whether any structure face supports the UPRIGHT capsule this tick (the stand/ski
/// surface).
/// \detail Answers "is there a face here, in band, on the ridable side, and -- for a fresh attach
/// -- heading
///   into it, not too fast, and not an overhang". Whether an attachment can actually HOLD the body
///   once attached is dynamics and belongs to step(): the adhesion budget (k_attach_adhesion_max)
///   drops a ride whose face curves away faster than the attachment can pull, and the grip
///   brake/cost live there too.
///
///    * walking (not actively skiing): a face supports only if its outward normal is within
///    k_walk_support_cos
///      of +z AND the capsule is in true contact (within k_ground_epsilon_mm) -- terrain-tight, so
///      a body never hovers with gravity cancelled above a roof. `velocity` plays no part here.
///    * actively skiing (`ski_held`): the angle cap is dropped -- ANY contacted face is support, so
///    a vertical
///      pipe wall becomes ridable. There is no minimum SPEED requirement, but a fresh attach does
///      need a heading-in velocity (see below); proximity + the ski key + a non-overhanging,
///      heading-in approach is what attaches. Here the distance uses the wider attach/detach band
///      below (gravity runs tangentially down the face, so it can't float).
///    * distance hysteresis (skiing): a fresh attach needs the capsule within k_support_attach_mm
///    of the
///      face; once attached (`was_attached`) it stays within the wider k_support_detach_mm band.
///    * fresh-grab gating: a fresh attach (`!was_attached`) needs the face normal within 90 deg of
///    vertical
///      (normal.z >= -k_attach_overhang_slack) AND `judgeFreshGrab(velocity, face_normal) ==
///      k_grab` (heading in, not too fast) for the candidate face. An already-attached body has no
///      angle cap and ignores `velocity` entirely.
///   Both shells of a thick pipe are supportable (ride the trough or the outer/top shell of a full
///   pipe); the deepest-penetration winner picks the nearer shell, and step()'s adhesion budget
///   judges convex rides on merit. When several faces qualify the deepest (greatest penetration)
///   wins. Pure -- `solids` are static-for-the-tick data.
StructureSupport classifyStructureSupport(std::span<StructurePrimitive const> solids,
                                          Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius,
                                          bool ski_held, bool was_attached,
                                          Vec3<Speed> const& velocity);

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
///   Read-only UI preview only (the attach-indicator arrow); it never feeds authoritative state.
///   Brute force over every solid (counts are tiny). Pure -- a function of (solids, point) only.
NearestSurface nearestStructureSurface(std::span<StructurePrimitive const> solids,
                                       Vec3<Length> const& query_point, Length max_distance);

// Face-affordance predicates on an outward unit normal, so the GUI can label a
// surface the way the sim classifies it without reading the sim's private
// thresholds. Both are pure functions of the normal's tilt (its z component).

/// \brief Whether the body stands/walks on this face rather than wall-riding it -- the normal is
///   within the sim's walk-support cutoff of +z (a roof, bridge, or floor).
/// \detail classifyStructureSupport's walking gate uses the same cutoff.
bool isWalkableFace(Vec3<double> const& outward_normal);

/// \brief Whether a fresh ski grab can take this face -- it is not an overhang (the sim's
///   fresh-attach angle gate).
/// \detail Matches classifyStructureSupport's fresh-attach gate. Combine with !isWalkableFace for
///   the wall-ride-only affordance (steep enough to grab, not flat enough to walk).
bool isFreshGrabbableFace(Vec3<double> const& outward_normal);

/// \brief Verdict of the fresh-grab rule for a body about to latch onto a face it is not yet
/// attached to.
enum class FreshGrabVerdict : std::uint8_t {
    k_grab,            ///< heading into the face at or below the head-on cap
    k_not_heading_in,  ///< moving parallel to, away from, or at rest against the face
    k_too_fast,        ///< heading in faster than k_attach_grab_max_normal_speed
};

/// \brief Whether a FRESH ski grab may take a face, from the pre-impact velocity alone.
/// \pre `outward_normal` is a unit vector pointing from the face toward the body.
/// \detail Checked in this order: (1) heading in, i.e. `-dot(velocity, outward_normal) >=
/// k_zero_velocity_threshold`,
///   else `k_not_heading_in` (a body travelling past or away from a face, or at rest against it,
///   never latches -- the angle is irrelevant, only the sign and rest threshold matter); (2)
///   `-dot(velocity, outward_normal) <= k_attach_grab_max_normal_speed`, else `k_too_fast`; (3)
///   `k_grab`. The overhang angle gate is NOT part of this verdict (see isFreshGrabbableFace); an
///   already-attached body is never judged by it. Pure.
[[nodiscard]] FreshGrabVerdict judgeFreshGrab(Vec3<Speed> const& velocity,
                                              Vec3<double> const& outward_normal);

/// \brief Swept variant guarding against tunneling: sweeps the upright capsule from a start pose
///   to an end pose (both axis endpoints translate together, no rotation) in linear substeps and
///   returns the contacts at the FIRST substep that touches any solid, with `*hit_t` set to
///   that substep fraction in [0, 1] (0 if already overlapping at the start).
/// \detail Empty, and `*hit_t` untouched, when the swept path never touches a solid.
std::vector<SurfaceContact> sweptStructureContacts(std::span<StructurePrimitive const> solids,
                                                   Vec3<Length> const& bottom_start,
                                                   Vec3<Length> const& top_start,
                                                   Vec3<Length> const& bottom_end,
                                                   Vec3<Length> const& top_end, Length radius,
                                                   double* hit_t);

}  // namespace unbound
