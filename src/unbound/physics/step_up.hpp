/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The step-up rule for structure and deployable contacts: which contact of an upright capsule's
// bottom hemisphere is a face, a step edge the body is lifted onto, or a wall edge, and the lift,
// clearance and wall-separation queries the contact resolution uses; and the capsule as a moving
// body.

#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Height (mm) of the highest structure ledge a body is lifted onto instead of being
/// stopped,
///   the same for every suit.
inline constexpr double k_step_height_mm = 150.0;
/// \brief Horizontal inset (mm) into a solid at which classifyLedgeContact reads the top above a
///   contact.
inline constexpr double k_ledge_probe_inset_mm = 0.001;
/// \brief Least distance between a contact normal and the top's normal for the contact to count as
///   an edge.
inline constexpr double k_ledge_normal_gap = 1e-4;

/// \todo ISSUE 26-11-18-15 Low round solids still launch a walking suit
/// \brief How one structure contact of an upright capsule resolves.
/// \detail `k_face`: on a face of the solid (wedge slope, box top, curved pipe side) or not in the
///   bottom hemisphere: the ordinary contact rule. `k_step`: on an edge or side whose walkable top
///   lies at most k_step_height_mm above the feet: the body is lifted onto it. `k_wall`: on an edge
///   or side whose top is higher: a vertical wall.
enum class LedgeContact : std::uint8_t { k_face, k_step, k_wall };

/// \brief Classifies `contact` (a contact of the upright capsule of `radius` and total `height`
///   whose feet are at `feet` against `solid`).
/// \pre `contact` is a contact with `solid` (unit outward normal, point on the solid's surface), as
///   queryStructureContacts, touchedSolids or firstHit gives it; its penetration is not read;
///   radius > 0; height > 2 * radius.
/// \detail With n = contact.normal and p = contact.point:
///   k_face when p.z >= feet.z + radius, or hypot(n.x, n.y) < 1e-6.
///   q = p moved k_ledge_probe_inset_mm along -(n.x, n.y, 0)/hypot(n.x, n.y). k_face when q is not
///   inside `solid` (structureContainsPoint). k_wall when (q.x, q.y, feet.z + height) is inside
///   `solid`. Otherwise t = the top of `solid` in q's column, bisected between p.z and feet.z +
///   height; m = the normal of nearestStructureSurface({solid}, (q.x, q.y, t +
///   k_ledge_probe_inset_mm), 10 * k_ledge_probe_inset_mm). k_face when none is found, when |m - n|
///   < k_ledge_normal_gap, or when m.z < k_walk_support_cos. Else k_step when t <= feet.z +
///   k_step_height_mm, k_wall otherwise.
///   Examples: a box edge whose top is feet + 149 mm is k_step, at feet + 151 mm k_wall; a box side
///   touched by the cylinder part is k_face; a wedge's slope face is k_face; a lying round pipe's
///   side is k_face. Pure.
[[nodiscard]] LedgeContact classifyLedgeContact(StructurePrimitive const& solid,
                                                SurfaceContact const& contact,
                                                Vec3<Length> const& feet, Length radius,
                                                Length height);

/// \brief classifyLedgeContact with `volume`'s radius and height.
/// \pre as classifyLedgeContact.
[[nodiscard]] LedgeContact classifyLedgeContact(StructurePrimitive const& solid,
                                                SurfaceContact const& contact,
                                                Vec3<Length> const& feet, Capsule const& volume);

/// \brief The normal a support or ski query uses for `contact`: (0, 0, 1) for k_step, the unit
///   horizontal part of contact.normal for k_wall, contact.normal for k_face
///   (classifyLedgeContact with the same arguments). Pure.
/// \pre as classifyLedgeContact.
[[nodiscard]] Vec3<double> ledgeAwareNormal(StructurePrimitive const& solid,
                                            SurfaceContact const& contact, Vec3<Length> const& feet,
                                            Length radius, Length height);

/// \brief Whether the upright capsule `volume` with feet at `feet` touches none of `solids`
///   (queryStructureContacts is empty). An empty span is always clear. Pure.
[[nodiscard]] bool capsuleClearOf(SolidSet solids, Vec3<Length> const& feet, Capsule const& volume);

/// \brief The least upward lift in [0, max_lift] after which the capsule is clear of every solid.
/// \pre max_lift >= 0.
/// \detail 0 when the capsule at `feet` is already clear. std::nullopt when it is not clear even at
///   feet + max_lift (no headroom). Otherwise the result L is bisected (30 iterations) such that
///   capsuleClearOf at feet + L holds and L lies within max_lift / 2^30 of the least such lift.
///   Pure.
[[nodiscard]] std::optional<Length> stepLift(SolidSet solids, Vec3<Length> const& feet,
                                             Capsule const& volume, Length max_lift);

/// \brief The capsule `volume` with its feet at `feet`, moving by `motion`, as firstHit takes it.
///   Pure.
[[nodiscard]] MovingBody uprightBody(Vec3<Length> const& feet, Capsule const& volume,
                                     Vec3<Length> const& motion);

/// \brief How far the walkable top of `solid` behind `contact` lies above the feet.
/// \pre classifyLedgeContact with the same arguments is k_step.
/// \detail The top classifyLedgeContact compares with k_step_height_mm, less feet.z: at most
///   k_step_height_mm, and negative when the top lies below the feet. Pure.
[[nodiscard]] Length stepRise(StructurePrimitive const& solid, SurfaceContact const& contact,
                              Vec3<Length> const& feet, Capsule const& volume);

/// \brief How far the capsule at `feet` gets straight up (`height` > 0) or down (< 0), with the
///   sign of `height`.
/// \detail `height` when nothing is in the way, its part up to the first solid otherwise, 0 when a
///   solid the capsule touches is in the way (touchedSolids shortens the motion). A solid it
///   touches and moves along or away from is not in the way. Pure.
[[nodiscard]] Length verticalWay(SolidSet const& solids, Vec3<Length> const& feet,
                                 Capsule const& volume, Length height);

/// \brief The step lift at `end_feet` for a body that moves from `start_feet` to `end_feet`, or
///   std::nullopt when the path raised by k_step_height_mm is not free.
/// \detail std::nullopt when the capsule, raised by k_step_height_mm, does not get from start to
///   end: a solid it touches there is in its way (touchedSolids shortens its motion), or it meets
///   one (sweepPastTouched has a hit). A solid the raised capsule touches and moves along or away
///   from is not in its way. Otherwise stepLift(solids, end_feet, volume, k_step_height_mm +
///   max(start_feet.z - end_feet.z, 0)), which has no value without headroom at the end. Pure.
[[nodiscard]] std::optional<Length> steppedSweepLift(SolidSet solids,
                                                     Vec3<Length> const& start_feet,
                                                     Vec3<Length> const& end_feet,
                                                     Capsule const& volume);

/// \brief The least shift along the unit horizontal `direction` after which the capsule no longer
///   touches `solid`.
/// \pre direction is a unit vector with direction.z == 0.
/// \detail 0 when it is already clear. 2 * radius when it is still not clear at 2 * radius.
///   Otherwise the shift S is bisected (30 iterations) such that the capsule at feet + direction *
///   S is clear of `solid`, within 2 * radius / 2^30 of the least such shift. Pure.
[[nodiscard]] Length wallSeparation(StructurePrimitive const& solid, Vec3<Length> const& feet,
                                    Capsule const& volume, Vec3<double> const& direction);

}  // namespace unbound
