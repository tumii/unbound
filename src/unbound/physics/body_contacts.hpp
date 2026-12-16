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
    /// The sum of the upward lifts this tick's step contacts applied (resolveBodyContacts step
    /// (4): the mid-sweep pass-through lift and the deferred step lift). 0 when no step contact
    /// lifted the body. >= 0. Never includes the ground or ceiling clamps of step (6).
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
///   `solids`: a swept capsule stops at its first contact and resolves each contact by its ledge
///   kind (below), one already overlapping at the start resolves the contacts of its end pose;
///   (5) the layer
///   pinch clip (only while `start_face` is a layer face); (6) the ceiling, then the ground, of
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
///   Structure ledges (step 4): every structure contact is classified by classifyLedgeContact
///   (step_up.hpp) against `volume`, with base feet = the pose the contacts were found at (the
///   hit pose, else the end pose) with z raised to max(that z, the sweep's start z). The first
///   sweep runs from `start_feet` to the integrated feet; at most one more sweep follows a
///   mid-sweep floor slide (b), and every start touch (b) sweeps again without counting.
///   Terms: a sweep's hit pose is `sweep start + (sweep end - sweep start) * hit_t`, with
///   `hit_t` from sweptStructureContacts (0 when the capsule touches a solid at the sweep's
///   start). A floor face is a k_face contact with `normal.z >= k_walk_support_cos`. A set of
///   contacts is floor-only when each is k_step or a floor face and at least one is a floor face.
///   A sweep whose contacts at `hit_t == 0` are floor-only and whose floor faces all belong to
///   convex solids (box, wedge, frustum, sphere, capsule; not arc or bend) is a start touch, not
///   an overlap; any other contact at `hit_t == 0` is an overlap.
///   (a) A mid-sweep hit (`hit_t > 0`) whose contacts are all k_step, and for which
///   `steppedSweepLift(solids, sweep start, sweep end, volume)` has a value, keeps the whole move
///   (no stop at the hit), lifts the feet by that value and resolves a contact along (0, 0, 1)
///   when it is > 0.
///   (b) Floor slide: a start touch, or a floor-only mid-sweep hit that is not (a) on the first
///   mid-sweep slide of the tick, does not stop the body. From the hit pose, each k_face contact
///   in contact order pushes the feet along its normal by its penetration and resolves along
///   that normal; the rest of the move, `(1 - hit_t)` of it, loses its component into each of
///   those normals (only where `dot(rest, normal) < 0`). The next sweep runs from the pushed pose
///   over that rest and no longer tests the convex solids of those k_face contacts (a body
///   moving along or away from a convex solid's face cannot enter it); a later mid-sweep hit
///   follows (a), (b) when no mid-sweep slide happened yet, else (c). So a body pressed onto or
///   resting on a walkable top keeps its whole move along it, at any speed and for every suit,
///   while a wall, a too-high edge or a steeper face met later in the same tick still stops it
///   and a step met later still lifts it.
///   (c) Otherwise the body stops at the hit pose (or, after an overlap, stays at the end pose
///   and takes the contacts queryStructureContacts finds there) and the contacts resolve in
///   `solids` order by kind:
///   k_face pushes along the contact normal by its penetration and resolves along that normal;
///   k_wall pushes along the unit horizontal part `out` of the normal by
///   `wallSeparation(solid, feet, volume, out)` and resolves along `out`; k_step is deferred.
///   After them, when any k_step contact was seen, the feet are lifted by
///   `stepLift(solids, feet, volume, k_step_height_mm + max(sweep start z - feet.z, 0))` with a
///   contact along (0, 0, 1) when the lift is > 0; when stepLift gives std::nullopt (no
///   headroom), every k_step contact resolves as a k_wall instead. A step contact's response is
///   `resolveContactVelocity(velocity, (0, 0, 1), k_impact_bounce_fraction)`: a body moving down
///   at `w = -velocity.z > 0` leaves with `velocity.z = k_impact_bounce_fraction * w` (the small
///   rebound of every contact) and adds `w` to `removed_normal_speed` and its contactHitpoints to
///   `impact_demand` like any contact; a body with `velocity.z >= 0` keeps its velocity and adds
///   nothing. A rubber patch takes the reflection instead, as for every contact (below). A wall
///   contact's response is along the horizontal unit normal. Horizontal velocity is unchanged by
///   a step.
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
[[nodiscard]] BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet,
                                               Vec3<Speed> const& velocity, Capsule const& volume,
                                               KilogramF64 mass, std::optional<FaceId> start_face,
                                               TickPoint now, GameMap const& map,
                                               MovementConstraint const& constraint,
                                               SolidSet solids,
                                               std::span<RubberPatch const> rubber_patches);

}  // namespace unbound
