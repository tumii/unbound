#include "src/unbound/physics/body_contacts.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/surface_contact.hpp"

namespace unbound {

BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet, Vec3<Speed> const& velocity,
                                 Capsule const& volume, std::optional<FaceId> start_face,
                                 TickPoint now, GameMap const& map,
                                 MovementConstraint const& constraint,
                                 std::span<StructurePrimitive const> solids,
                                 std::span<RubberPatch const> rubber_patches) {
    Length const cap_radius = volume.radiusMm();
    Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    Vec3<Speed> new_v = velocity;
    Vec3<Length> new_pos = start_feet + new_v * k_physics_tick;
    SpeedSquaredF64 removed_speed_squared{};
    /// \brief Reflects `new_v` off `n` and returns true when the contact at the current `new_pos`
    ///   lies on an active rubber patch and is fast enough to bounce; false otherwise.
    auto const rubber_contact = [&](Vec3<double> const& n) {
        if (rubber_patches.empty()) return false;
        Length const body_radius{volume.radiusMm()};
        Vec3<Length> const axis_a{new_pos.x, new_pos.y, new_pos.z + body_radius};
        Vec3<Length> const axis_b{new_pos.x, new_pos.y,
                                  new_pos.z + Length{volume.heightMm()} - body_radius};
        if (!touchesRubberPatch(rubber_patches, now, axis_a, axis_b, body_radius, n)) return false;
        std::optional<Vec3<Speed>> const bounce = rubberBounce(new_v, n);
        if (!bounce) return false;
        new_v = *bounce;
        return true;
    };
    /// \brief resolveLandingWallVelocity on `new_v` against `n`, adding the squared horizontal
    ///   speed it removed to `removed_speed_squared`; a rubber contact reflects instead.
    auto const resolve_wall = [&](Vec3<double> const& n) {
        if (rubber_contact(n)) return;
        Vec3<Speed> const before{new_v.x, new_v.y, 0.0 * mm / s};
        new_v = resolveLandingWallVelocity(new_v, n);
        Vec3<Speed> const after{new_v.x, new_v.y, 0.0 * mm / s};
        removed_speed_squared += dot(before, before) - dot(after, after);
    };
    /// \brief resolveLandingVelocity on `new_v` against `n`, adding the squared speed it removed
    ///   to `removed_speed_squared`; a rubber contact reflects instead.
    auto const resolve_impact = [&](Vec3<double> const& n) {
        if (rubber_contact(n)) return;
        Vec3<Speed> const before = new_v;
        new_v = resolveLandingVelocity(new_v, n);
        removed_speed_squared += dot(before, before) - dot(new_v, new_v);
    };

    // Map edges are solid walls: clamp position and resolve the impact,
    // but never let it touch vertical (falling) motion -- see
    // resolveLandingWallVelocity. The confining area is the map's authored
    // play_bounds when set, else its own extent (effectivePlayBounds).
    // A clamped session's body lives on the slice line, so the wall it meets is where that line
    // leaves the play area (the chord end), met head-on along the line; clamping in the plane and
    // projecting back onto the line afterwards would leave the body outside whenever the line is
    // not perpendicular to the crossed wall.
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::array<std::optional<double>, 2> const chord =
        constraint.clamped() ? boundsLineCrossings(bounds, constraint.slice())
                             : std::array<std::optional<double>, 2>{};
    if (chord[0].has_value() && chord[1].has_value()) {
        Slice const& slice = constraint.slice();
        double const dir_x = slice.direction.x;
        double const dir_y = slice.direction.y;
        double const dir_sq = dir_x * dir_x + dir_y * dir_y;
        double const along = ((new_pos.x.numerical_value_in(mm) - slice.origin.x) * dir_x +
                              (new_pos.y.numerical_value_in(mm) - slice.origin.y) * dir_y) /
                             dir_sq;
        double const clamped_along = std::clamp(along, *chord[0], *chord[1]);
        if (clamped_along != along) {
            new_pos.x = (slice.origin.x + dir_x * clamped_along) * mm;
            new_pos.y = (slice.origin.y + dir_y * clamped_along) * mm;
            double const inward_sign = clamped_along > along ? 1.0 : -1.0;
            double const dir_len = std::sqrt(dir_sq);
            resolve_wall(
                Vec3<double>{inward_sign * dir_x / dir_len, inward_sign * dir_y / dir_len, 0.0});
        }
    } else if (bounds.shape == PlayBoundsShape::k_circle) {
        double const x_mm = new_pos.x.numerical_value_in(mm);
        double const y_mm = new_pos.y.numerical_value_in(mm);
        BoundsPointMm const clamped = clampToBounds(bounds, x_mm, y_mm);
        if (clamped.x_mm != x_mm || clamped.y_mm != y_mm) {
            new_pos.x = clamped.x_mm * mm;
            new_pos.y = clamped.y_mm * mm;
            resolve_wall(Vec3<double>{(bounds.center_x_mm - clamped.x_mm) / bounds.radius_mm,
                                      (bounds.center_y_mm - clamped.y_mm) / bounds.radius_mm, 0.0});
        }
    } else {
        Length const min_x = bounds.min_x_mm * mm;
        Length const max_x = bounds.max_x_mm * mm;
        Length const min_y = bounds.min_y_mm * mm;
        Length const max_y = bounds.max_y_mm * mm;
        if (new_pos.x < min_x) {
            new_pos.x = min_x;
            resolve_wall(Vec3<double>{1.0, 0.0, 0.0});
        } else if (new_pos.x > max_x) {
            new_pos.x = max_x;
            resolve_wall(Vec3<double>{-1.0, 0.0, 0.0});
        }
        if (new_pos.y < min_y) {
            new_pos.y = min_y;
            resolve_wall(Vec3<double>{0.0, 1.0, 0.0});
        } else if (new_pos.y > max_y) {
            new_pos.y = max_y;
            resolve_wall(Vec3<double>{0.0, -1.0, 0.0});
        }
    }

    // A contacted face only decelerates motion heading INTO it (every helper no-ops when the
    // velocity is along or away from the normal), so a resting body keeps whatever
    // jet/slide/blast velocity carries it off.
    auto const resolve_against_face = [&](Vec3<double> const& n) {
        if (std::abs(n.z) < k_structure_wall_max_normal_z) {
            resolve_wall(n);
        } else {
            resolve_impact(n);
        }
    };

    // Region boundaries are the map's own analytic vertical faces: sweep the
    // footprint from its pre-step feet to new_pos and stop where it first
    // reaches one, so lateral motion into a slab's interior is blocked where it
    // crosses rather than resolved vertically by the ground/ceiling clamps
    // below. Closed form rather than substepped, so ski speed cannot tunnel it.
    if (mapHasRegionBoundaries(map)) {
        // The boundary probe must cover every z the footprint occupies during
        // the sweep, not just its start pose.
        Length const climb = new_pos.z - start_feet.z;
        Length const drop = std::min(climb, Length{});
        Length const rise = std::max(climb, Length{});
        FootprintCylinder const swept =
            bodyCylinder(Vec3<Length>{start_feet.x, start_feet.y, start_feet.z + drop}, cap_radius,
                         volume.heightMm() + rise - drop);
        BoundarySweep const sweep = sweepBoundaries(map, swept, new_pos.x, new_pos.y);
        // A vertical face constrains horizontal motion only, so the crossing
        // clips x/y and leaves z to the clamps below -- clipping the fall too
        // would stall a body sliding down the boundary.
        if (sweep.hit && sweep.travel > 0.0) {
            new_pos.x = start_feet.x + (new_pos.x - start_feet.x) * sweep.travel;
            new_pos.y = start_feet.y + (new_pos.y - start_feet.y) * sweep.travel;
        } else if (sweep.hit) {
            Length const lateral_x = new_pos.x - start_feet.x;
            Length const lateral_y = new_pos.y - start_feet.y;
            double const lateral_mm =
                std::hypot(lateral_x.numerical_value_in(mm), lateral_y.numerical_value_in(mm));
            int const pieces =
                static_cast<int>(std::ceil(lateral_mm / (0.5 * cap_radius.numerical_value_in(mm))));
            if (pieces > 1) {
                Vec3<Length> slide{start_feet.x, start_feet.y, new_pos.z};
                for (int piece = 0; piece < pieces; ++piece) {
                    slide.x = slide.x + lateral_x / static_cast<double>(pieces);
                    slide.y = slide.y + lateral_y / static_cast<double>(pieces);
                    for (BoundaryPush const& push : boundaryPushOuts(
                             map, bodyCylinder(slide, cap_radius, volume.heightMm()))) {
                        slide = slide + push.normal * push.penetration;
                    }
                }
                new_pos.x = slide.x;
                new_pos.y = slide.y;
            }
        }
        for (BoundaryPush const& push :
             boundaryPushOuts(map, bodyCylinder(new_pos, cap_radius, volume.heightMm()))) {
            new_pos = new_pos + push.normal * push.penetration;
            resolve_against_face(push.normal);
        }
    }

    // Solid structures/deployables (boxes/wedges/pipes the heightfield can't express, plus any
    // placed deployable box) are push-out obstacles: sweep the capsule from its pre-step feet to
    // new_pos, stop at the first one it touches, and resolve out of each contacted face (solids
    // order, deterministic). Swept, not a single end-of-tick overlap, so a ski-speed body can't
    // tunnel a thin wall. No solids => the sweep never runs and terrain behavior is unchanged.
    if (!solids.empty()) {
        Vec3<Length> bottom_start{};
        Vec3<Length> top_start{};
        Vec3<Length> bottom_end{};
        Vec3<Length> top_end{};
        capsuleAxisEndpoints(start_feet + center_offset, volume, bottom_start, top_start);
        capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_end, top_end);

        double hit_t = 0.0;
        std::vector<SurfaceContact> const contacts = sweptStructureContacts(
            solids, bottom_start, top_start, bottom_end, top_end, cap_radius, &hit_t);
        if (!contacts.empty() && hit_t > 0.0) {
            // Genuine mid-sweep hit: the body was clear at tick start and ran
            // into a face. Stop at first contact (no tunnelling), push out of
            // each contacted face, and cancel the into-face velocity.
            new_pos = start_feet + (new_pos - start_feet) * hit_t;
            for (SurfaceContact const& c : contacts) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        } else if (!contacts.empty()) {
            // Already overlapping at tick start (resting on a top, wedged on an
            // edge): snapping back to the start pose would trap the body every
            // tick. Let the tick's motion proceed, then de-penetrate at the END
            // pose and cancel only into-face velocity -- jets, explosions, and
            // tangential motion all carry it off. One-tick approximation: a face
            // first entered later this same tick is caught on the next.
            Vec3<Length> bottom_now{};
            Vec3<Length> top_now{};
            capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_now, top_now);
            for (SurfaceContact const& c :
                 queryStructureContacts(solids, bottom_now, top_now, cap_radius)) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        }
    }

    // A cavern that closes by its own layers converging is a wedge, and a wedge
    // has no push-out: resolving it along a face normal still leaves the
    // tangential slide that carried the body in. So where the void between the
    // bearing layer and the one above it closes to less than the body, the
    // tick's lateral motion is clipped at that crossing and the motion the body
    // cannot spend is cancelled -- ahead of the vertical clamps below, which
    // therefore only ever run on a column the body fits in as well as it did at
    // tick start. A void bounded by a REGION needs none of this: a region's
    // boundary is a vertical face the sweep above already blocks. A single-layer
    // map has no layer above the bearing one, so both depths are zero and this
    // never engages.
    if (start_face.has_value() && start_face->origin == FaceOrigin::k_layer) {
        // ISSUE 26-10-27-02 pinchDepth treats a zero gap to the next layer as a wall at any height
        MilliMeterF64 const depth_start =
            pinchDepth(map, start_face->index, start_feet.x, start_feet.y, volume.heightMm());
        MilliMeterF64 const depth_end =
            pinchDepth(map, start_face->index, new_pos.x, new_pos.y, volume.heightMm());
        PinchClip const clip = clipPinch(depth_start, depth_end);
        if (clip.blocked) {
            Length const lateral_x = new_pos.x - start_feet.x;
            Length const lateral_y = new_pos.y - start_feet.y;
            new_pos.x = start_feet.x + lateral_x * clip.travel;
            new_pos.y = start_feet.y + lateral_y * clip.travel;
            // The blocked direction is the lateral motion itself: the pinch grew
            // along it and along nothing else this tick, so that is exactly the
            // component the body may no longer spend.
            double const lateral_mm =
                std::hypot(lateral_x.numerical_value_in(mm), lateral_y.numerical_value_in(mm));
            if (lateral_mm > 0.0) {
                resolve_wall(Vec3<double>{-lateral_x.numerical_value_in(mm) / lateral_mm,
                                          -lateral_y.numerical_value_in(mm) / lateral_mm, 0.0});
            }
        }
    }

    // Classified at the START-of-tick z, so the faces are the ones bounding the
    // gap the body was travelling in: a fast fall then lands on the slab top it
    // crossed instead of resolving against whatever it ended up inside. A column
    // holding a single interval (all terrain) classifies the same either way.
    // The face that bore the body at the start column keeps bearing it here, so
    // that same start-of-tick z cannot read a body carried onto HIGHER ground as
    // being under the slab it is walking on -- which would make the interval
    // beneath the slab its support and push it a body height into the rock.
    VolumeContact const contact1 = classifyVolumeContact(
        map, FootprintDisc{new_pos.x, new_pos.y, cap_radius}, start_feet.z, start_face);
    // A ceiling is the underside of the interval above: it stops the head from
    // below and is never stood on. Resolved before the ground snap, so a gap
    // shorter than the body leaves it standing on the floor rather than pushed
    // under it.
    if (contact1.ceiling) {
        MilliMeterF64 const head_room = contact1.ceiling->height_mm - volume.heightMm();
        if (new_pos.z > head_room) {
            new_pos.z = head_room;
            resolve_impact(contact1.ceiling->normal);
        }
    }
    if (contact1.ground && new_pos.z < contact1.ground->height_mm) {
        new_pos.z = contact1.ground->height_mm;
        resolve_impact(contact1.ground->normal);
    }

    // The wall/ground impact resolution above operates on the real 3D
    // normal, which generally isn't aligned with the slice -- so it (and
    // the slope/gravity interaction further up) can nudge the player
    // slightly off the line. Project back onto it once, here, rather
    // than after every individual step: the drift from a single tick is
    // far too small (sub-mm) to matter for sampling a terrain that only
    // varies over meters, so it's not worth re-sampling ground1 against
    // a "corrected" position just for this tick. Skipped entirely when
    // unclamped -- free heading has no line to hold the player to.
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &new_pos, &new_v);

    return BodyContacts{new_pos, new_v, removed_speed_squared, contact1, bounds};
}

}  // namespace unbound
