#pragma once

// One tick of a body's motion against the world's surfaces: the position integration, the play
// area, region boundaries, structures and deployables, the layer pinch, ceiling and ground, and
// the slice projection, with the landing energy every contact removed.

#include <optional>
#include <span>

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
    /// The tick sum `E` of `|before|^2 - |after|^2` over every landing resolution (the wall
    /// variant: horizontal parts only); a rubber bounce adds nothing. >= 0.
    SpeedSquaredF64 removed_speed_squared{};
    /// `classifyVolumeContact` at the end feet's column, judged at the START z and with the start
    /// face, after the region, structure and pinch steps (the support the ceiling and ground
    /// clamps used).
    VolumeContact end_contact;
    /// `effectivePlayBounds(map)`.
    PlayBoundsMm bounds;
};

/// \brief Moves a body from `start_feet` by `velocity` for one tick and resolves every surface it
///   meets, in a fixed order.
/// \pre `volume` is the body's capsule; `start_face` is `classifyVolumeContact(map, footprint at
///   start_feet, start_feet.z).face` (the face bearing the body at tick start).
/// \detail Order: (1) `feet = start_feet + velocity * k_physics_tick`; (2) the play area;
///   (3) region boundaries: a swept footprint stops at the first boundary crossing, a footprint
///   already touching one slides in pieces, then push-outs; (4) structures and deployables in
///   `solids`: a swept capsule stops at its first contact and is pushed out of each contacted
///   face, one already overlapping at the start is pushed out at the end pose; (5) the layer
///   pinch clip (only while `start_face` is a layer face); (6) the ceiling, then the ground, of
///   `end_contact`; (7) in a clamped session, `projectOntoSlice`.
///   Landings: every surface contact this tick (the map-edge walls, a structure, deployable or
///   region-boundary face, the pinch clip, the ceiling and the ground) resolves with
///   `resolveLandingWallVelocity` (a wall: `|normal.z| < k_structure_wall_max_normal_z`, and the
///   map edge and the pinch clip) or `resolveLandingVelocity` (everything else), and only removes
///   velocity heading into the face. It adds `|before|^2 - |after|^2` (the wall variant:
///   horizontal parts) to `removed_speed_squared`; a tick with no contact leaves it 0. Nothing
///   else (the ski field's layer spring, edge or lock assist, friction, drag) contributes.
///   Region boundaries: a body whose footprint already touches a region boundary at tick start
///   (the boundary sweep's `travel == 0`) moves its lateral displacement in equal pieces no longer
///   than half its capsule radius, each followed by the push-outs of every region boundary the
///   footprint then touches (positions only), so it slides along a curved boundary instead of
///   ending the tick embedded in it.
///   Play area: the body centre is confined to effectivePlayBounds(map) after integration. A
///   rectangle clamps each axis and gives a crossed face the resolveLandingWallVelocity response
///   along that face's inward axis normal. A circle confines the body centre to the disc: a body
///   crossing it is placed on the circle along its ray from the centre (clampToBounds) and its
///   velocity gets the same wall response, once, along the inward radial normal at the clamped
///   point. A clamped (slice) session whose line crosses the play area (boundsLineCrossings returns
///   both ends) instead clamps the body's along-line coordinate into [s_enter, s_exit], places it
///   on the line at the chord end it crossed, and gives the wall response once along the line's
///   own horizontal direction pointing inward (+direction at s_enter, -direction at s_exit), for
///   rectangles and circles alike. That chord-end response takes the body's full along-line speed
///   as head-on wall impact (impact energy included), even where the line meets the wall
///   obliquely. Vertical velocity is never touched. A structure push-out resolved after the clamp
///   in the same tick is not re-clamped: the body can end outside the play area by that
///   push-out's horizontal correction. No bound on that correction is part of this contract: a
///   single contact pushes along its normal by its penetration (the capsule radius minus the gap,
///   or the capsule radius plus the depth when the capsule axis is already inside the solid), and
///   several contacts in one tick add up. A slice through a point inside the play area always
///   crosses it, with that point on the chord. A caller-supplied clamped line that misses the
///   play area entirely first gets the free-heading clamp above, but the slice projection then
///   wins: the body ends on the line, outside the play area (a slice at y = 30 m over a 20 m
///   circle leaves it at y = 30000 mm), so containment is NOT guaranteed for such a line.
///   `rubber_patches`: every surface contact (map edge, region wall, structure or deployable face,
///   floor, ceiling) for which `touchesRubberPatch(rubber_patches, now, capsule axis at the
///   resolved pose, capsule radius, n)` (physics/rubber_patch.hpp) holds and
///   `rubberBounce(velocity, n)` has a value takes that reflection instead of the ordinary
///   resolution and removes no speed. The capsule axis runs from `capsule radius` to `capsule
///   height - capsule radius` above the feet position the contact resolved the body to. Every
///   other contact resolves as before. An empty span gives exactly the result without patches.
///   Pure.
/// \todo ISSUE 26-08-03-02 Capsule and projectile map-collision backstop and ordering
[[nodiscard]] BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet,
                                               Vec3<Speed> const& velocity, Capsule const& volume,
                                               std::optional<FaceId> start_face, TickPoint now,
                                               GameMap const& map,
                                               MovementConstraint const& constraint,
                                               std::span<StructurePrimitive const> solids,
                                               std::span<RubberPatch const> rubber_patches);

}  // namespace unbound
