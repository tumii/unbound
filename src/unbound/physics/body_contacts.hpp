/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// One tick of a body's motion against the world's surfaces: the position integration, the play
// area, region boundaries, structures and deployables, the layer pinch, ceiling and ground, and
// the slice projection, with the contact demand and closing speed every contact removed.

#include <optional>
#include <span>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief A body's end-of-tick feet and velocity after its surfaces, and what they took.
struct BodyContacts {
    /// The feet after every contact and the slice projection.
    Vec3<Length> feet;
    /// The velocity after every contact and the slice projection.
    Vec3<Speed> velocity;
    /// Unrounded armor hitpoints of this tick's surface contacts: the sum, over every contact
    /// resolved by resolveContactVelocity (a rubber bounce is not one), of
    /// `contactHitpoints(mass, k_impact_bounce_fraction, w)` with `w` that contact's closing speed
    /// against the velocity at that point of the tick. 0 when no contact closes faster than
    /// `k_contact_safe_speed`. >= 0.
    double impact_demand = 0.0;
    /// The sum of those contacts' closing speeds `w` (> 0 each). >= 0.
    Speed removed_normal_speed{};
    /// `classifyVolumeContact` at the end feet's column, judged at the START z and with the start
    /// face, after the region, structure and pinch steps (the support the ceiling and ground
    /// clamps used).
    VolumeContact end_contact;
    /// `effectivePlayBounds(map)`.
    PlayBoundsMm bounds;
    /// How far step contacts lifted the body this tick (resolveBodyContacts step (4)): the lifts
    /// onto the steps in its way, less the way it went down again after them, plus the step lift at
    /// its end pose. 0 when no step contact lifted the body. >= 0; more than k_step_height_mm when
    /// it climbed several steps. Never includes the ground or ceiling clamps of step (6).
    Length step_lift{};
};

/// \brief Moves a body from `start_feet` by `velocity` for one tick and resolves every surface it
///   meets, in a fixed order.
/// \pre `volume` is the body's capsule; `mass > 0` (the body's suit mass); `start_face` is
///   `classifyVolumeContact(map, footprint at start_feet, start_feet.z).face` (the face bearing
///   the body at tick start).
/// \detail Order: (1) `feet = start_feet + velocity * k_physics_tick`; (2) the play area;
///   (3) region boundaries: a swept footprint stops at the first boundary crossing, a footprint
///   already touching one slides in pieces, then push-outs; (4) structures and deployables in
///   `solids`: the capsule moves to the first solid on its path and slides on along it (below);
///   (5) the layer pinch clip (only while `start_face` is a layer face); (6) the ceiling, then the
///   ground, of
///   `end_contact`; (6b) the solid backstop: when `nearestOpenFeetZ(map, feet.x, feet.y, feet.z,
///   capsule height, k_ground_epsilon_mm)` has a value (the feet still inside rock, which movement
///   never reaches: a body spawned or teleported into a column whose layers crossed, or into
///   unbounded rock), the feet move to it and a velocity component along the move's opposite
///   (`velocity.z < 0` on a move up, `> 0` on a move down) becomes 0; no contact, no impact
///   demand; (7) in a clamped session, `projectOntoSlice`.
///   Contacts: every surface contact this tick (the map-edge walls and chord ends, a structure,
///   deployable or region-boundary face, the pinch clip, the ceiling and the ground) sets the
///   velocity to `resolveContactVelocity(velocity, n, k_impact_bounce_fraction)` and adds to
///   `impact_demand` and `removed_normal_speed` as documented on BodyContacts; a contact the
///   velocity does not close on (`w <= 0`) changes and adds nothing. Contacts apply in the order
///   above, so a later contact in the same tick sees the velocity the earlier ones left; a tick
///   with no contact leaves both sums 0. Nothing else (the ski field's layer spring, edge or lock
///   assist, friction, drag) contributes.
///   Structures and deployables (step 4): the body moves from `start_feet` toward the feet steps
///   (1) to (3) left, in at most four straight legs. No solid on the way is passed through, however
///   thin and at any speed, whether the body touches something at the start or not. A solid the
///   body touches is not looked for on the way; its contact is resolved where the body ends. A leg
///   starts at `from` with the motion `rest` that is left:
///   - Touched: every solid the body touches at `from` (touchedSolids with `rest`) is classified by
///     classifyLedgeContact (step_up.hpp) against `volume` with the feet at `from`, also one `rest`
///     only runs along or leads into within rounding. A k_step edge whose top lies more than 0.01
///     mm above the feet (stepRise) is a step, unless it was refused (below). All others are faces:
///     k_face with its normal, k_wall and a refused step with the unit horizontal part of it, a
///     k_step edge with a lower top with (0, 0, 1). In a clamped session a face's normal loses its
///     part across the slice and is made a unit vector again, so the body stays on the slice line;
///     a face that has none left there does not count.
///   - Faces: each resolves as a contact at `from`. A velocity that still leads into one of them
///     then becomes its longest part that leads into none (slideAlong); that part removed counts in
///     neither sum. The motion becomes the longest part of `rest` that leads into none of the
///     faces, also not into one `rest` itself only ran along. So a body resting on or pressed onto
///     a floor, a wall or a pipe keeps its whole move along it, and one held between two walls has
///     no speed left that it does not move with.
///   - Steps the motion then leads into are climbed: when the capsule can go straight up by the
///     height of the highest such top above the feet (verticalWay), a contact along (0, 0, 1)
///     resolves, the body is lifted by that height, its motion loses its sinking part, and the leg
///     starts again from there. Without the headroom, or after three such lifts in one leg, those
///     steps are refused: the leg starts again with them as walls.
///   - Move: the body goes on past the solids it touches to the first other one (sweepPastTouched).
///     Once it has climbed, it is swept at least 1 mm higher than it is, so that the edge it just
///     climbed is not in its way. The next leg starts at the solid it met, with the motion that is
///     left. That solid is then touched, so the body slides on along it or climbs it in the same
///     tick; one met head-on ends the move. The legs end without such a solid, or with the fourth.
///
///   Every step met on the way takes a leg, so three are climbed in one tick, one less for every
///   other solid the body meets. A body that meets a fourth stands at its edge for the rest of the
///   tick and keeps its horizontal speed.
///   A body that climbed goes straight down again at the end, by at most what it climbed, as far as
///   it is free. A body that touched, met and climbed nothing has no contact. Otherwise the
///   contacts at its place (capsuleContacts, and the solid the last leg met unless that is a step)
///   are classified with the feet there and resolve in this order, each kind in `solids` order:
///   k_face pushes along the contact normal by its penetration and resolves along that normal;
///   k_wall pushes along the unit horizontal part `out` of the normal by `wallSeparation(solid,
///   feet, volume, out)` and resolves along `out`; for the k_step contacts the feet are lifted by
///   `stepLift(solids, feet, volume, k_step_height_mm)`, and when that gives std::nullopt (no
///   headroom) each resolves as a k_wall instead. A k_face or k_wall contact less than 4 mm deep
///   only moves the body and leaves its velocity and both sums, when the last leg neither touched
///   its solid at its start nor met it: such a solid is the next flush block of a wall the body
///   slides along, not one it ran into. These contacts keep their full normals in a clamped session
///   too. A body that starts inside a solid is pushed out of it only here.
///
///   A lift resolves a contact along (0, 0, 1), as `resolveContactVelocity(velocity, (0, 0, 1),
///   k_impact_bounce_fraction)`: a body moving down at `w = -velocity.z > 0` leaves with
///   `velocity.z = k_impact_bounce_fraction * w` (the small rebound of every contact) and adds `w`
///   to `removed_normal_speed` and its contactHitpoints to `impact_demand` like any contact; a body
///   with `velocity.z >= 0` keeps its velocity and adds nothing. A rubber patch takes the
///   reflection instead, as for every contact (below). Horizontal velocity is unchanged by a step.
///   The result is the same with and without a structure grid.
///   Region boundaries: a body whose footprint already touches a region boundary at tick start
///   (the boundary sweep's `travel == 0`) moves its lateral displacement in equal pieces no longer
///   than half its capsule radius, each followed by the push-outs of every region boundary the
///   footprint then touches (positions only), so it slides along a curved boundary instead of
///   ending the tick embedded in it.
///   Play area: the body centre is confined to effectivePlayBounds(map) after integration. A
///   rectangle clamps each axis and gives a crossed face the contact response
///   along that face's inward axis normal. A circle confines the body centre to the disc: a body
///   crossing it is placed on the circle along its ray from the centre (clampToBounds) and its
///   velocity gets the same contact response, once, along the inward radial normal at the clamped
///   point. A clamped (slice) session whose line crosses the play area (boundsLineCrossings returns
///   both ends) instead clamps the body's along-line coordinate into [s_enter, s_exit], places it
///   on the line at the chord end it crossed, and gives the contact response once along the line's
///   own horizontal direction pointing inward (+direction at s_enter, -direction at s_exit), for
///   rectangles and circles alike. That chord-end response takes the body's full along-line speed
///   as a head-on contact (its demand included), even where the line meets the wall obliquely.
///   These normals are horizontal, so vertical velocity is never touched. A structure push-out
///   resolved after the clamp in the same tick is not re-clamped: the body can end outside the play
///   area by that push-out's horizontal correction. No bound on that correction is part of this
///   contract: a single face contact pushes along its normal by its penetration (the capsule
///   radius minus the gap, or the capsule radius plus the depth when the capsule axis is already
///   inside the solid), a wall contact by up to twice the capsule radius, and several contacts in
///   one tick add up. A slice through a point inside the play
///   area always crosses it, with that point on the chord. A caller-supplied clamped line that
///   misses the play area entirely first gets the free-heading clamp above, but the slice
///   projection then wins: the body ends on the line, outside the play area (a slice at y = 30 m
///   over a 20 m circle leaves it at y = 30000 mm), so containment is NOT guaranteed for such a
///   line. `rubber_patches`: every surface contact (map edge, region wall, structure or deployable
///   face, floor, ceiling) for which `touchesRubberPatch(rubber_patches, now, capsule axis at the
///   resolved pose, capsule radius, n)` (physics/rubber_patch.hpp) holds and
///   `rubberBounce(velocity, n)` has a value takes that reflection instead of the ordinary
///   resolution and removes no speed. The capsule axis runs from `capsule radius` to `capsule
///   height - capsule radius` above the feet position the contact resolved the body to. Every
///   other contact resolves as before. An empty span gives exactly the result without patches.
///   Pure.
/// \todo ISSUE 26-08-03-02 Capsule and projectile map-collision ordering
/// \todo ISSUE 26-12-22-55 A wall beside a lifted body is not kept clear of: along flush blocks
///   shorter than 100 mm, or in a corner past a block that stands out by less than 1 mm, the body
///   can be pushed off the wall and lose way.
/// \todo ISSUE 26-12-22-56 A falling body wedges between a wall and a wall edge
/// \todo ISSUE 26-12-22-57 Steps of 149 mm that are only 250 mm deep throw a body back
[[nodiscard]] BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet,
                                               Vec3<Speed> const& velocity, Capsule const& volume,
                                               KilogramF64 mass, std::optional<FaceId> start_face,
                                               TickPoint now, GameMap const& map,
                                               MovementConstraint const& constraint,
                                               SolidSet solids,
                                               std::span<RubberPatch const> rubber_patches);

}  // namespace unbound
