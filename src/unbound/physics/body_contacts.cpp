/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/body_contacts.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "unbound/game/contact.hpp"

namespace unbound {

namespace {

/// \brief Whether `solid` is convex: a box (tapered or not), a wedge, a frustum, a sphere or a
///   capsule; false for arcs and bends (pipe cross-sections).
/// \detail A capsule touching a face of a convex solid and moving along that face or away from
///   it never enters the solid, so a sweep along that face need not test it again.
// ISSUE 26-12-22-52 A crowd in a pipe or cave can still push an agent through a solid
/// \todo ISSUE 26-12-16-06 a body resting on an arc or bend top tunnels through a wall later in the
/// tick
bool isConvexSolid(StructurePrimitive const& solid) {
    switch (solid.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
        case StructureKind::k_frustum:
        case StructureKind::k_sphere:
        case StructureKind::k_capsule:
            return true;
        case StructureKind::k_arc:
        case StructureKind::k_bend:
            return false;
    }
    return false;
}

}  // namespace

BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet, Vec3<Speed> const& velocity,
                                 Capsule const& volume, KilogramF64 mass,
                                 std::optional<FaceId> start_face, TickPoint now,
                                 GameMap const& map, MovementConstraint const& constraint,
                                 SolidSet solids, std::span<RubberPatch const> rubber_patches) {
    Length const cap_radius = volume.radiusMm();
    Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    Vec3<Speed> new_v = velocity;
    Vec3<Length> new_pos = start_feet + new_v * k_physics_tick;
    double impact_demand = 0.0;
    Speed removed_normal_speed{};
    Length step_lift{};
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
    /// \brief resolveContactVelocity on `new_v` against `n` with `k_impact_bounce_fraction`; a
    ///   contact closing at `w > 0` adds `w` to `removed_normal_speed` and
    ///   `contactHitpoints(mass, k_impact_bounce_fraction, w)` to `impact_demand`. A rubber
    ///   contact reflects instead and adds nothing. A velocity along or away from `n` is left
    ///   unchanged, so a resting body keeps whatever jet/slide/blast velocity carries it off.
    auto const resolve_contact = [&](Vec3<double> const& n) {
        if (rubber_contact(n)) return;
        Speed const w = -dot(new_v, n);
        if (w <= 0.0 * (m / s)) return;
        new_v = resolveContactVelocity(new_v, n, k_impact_bounce_fraction);
        removed_normal_speed += w;
        impact_demand += game::contactHitpoints(mass, k_impact_bounce_fraction, w);
    };

    // Map edges are solid walls: clamp position and resolve the contact; their normals are
    // horizontal, so vertical (falling) motion is untouched. The confining area is the map's
    // authored play_bounds when set, else its own extent (effectivePlayBounds). A clamped session's
    // body lives on the slice line, so the wall it meets is where that line leaves the play area
    // (the chord end), met head-on along the line; clamping in the plane and projecting back onto
    // the line afterwards would leave the body outside whenever the line is not perpendicular to
    // the crossed wall.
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
            resolve_contact(
                Vec3<double>{inward_sign * dir_x / dir_len, inward_sign * dir_y / dir_len, 0.0});
        }
    } else if (bounds.shape == PlayBoundsShape::k_circle) {
        double const x_mm = new_pos.x.numerical_value_in(mm);
        double const y_mm = new_pos.y.numerical_value_in(mm);
        BoundsPointMm const clamped = clampToBounds(bounds, x_mm, y_mm);
        if (clamped.x_mm != x_mm || clamped.y_mm != y_mm) {
            new_pos.x = clamped.x_mm * mm;
            new_pos.y = clamped.y_mm * mm;
            resolve_contact(Vec3<double>{(bounds.center_x_mm - clamped.x_mm) / bounds.radius_mm,
                                         (bounds.center_y_mm - clamped.y_mm) / bounds.radius_mm,
                                         0.0});
        }
    } else {
        Length const min_x = bounds.min_x_mm * mm;
        Length const max_x = bounds.max_x_mm * mm;
        Length const min_y = bounds.min_y_mm * mm;
        Length const max_y = bounds.max_y_mm * mm;
        if (new_pos.x < min_x) {
            new_pos.x = min_x;
            resolve_contact(Vec3<double>{1.0, 0.0, 0.0});
        } else if (new_pos.x > max_x) {
            new_pos.x = max_x;
            resolve_contact(Vec3<double>{-1.0, 0.0, 0.0});
        }
        if (new_pos.y < min_y) {
            new_pos.y = min_y;
            resolve_contact(Vec3<double>{0.0, 1.0, 0.0});
        } else if (new_pos.y > max_y) {
            new_pos.y = max_y;
            resolve_contact(Vec3<double>{0.0, -1.0, 0.0});
        }
    }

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
            resolve_contact(push.normal);
        }
    }

    // Solid structures/deployables: sweep the capsule from its pre-step feet to new_pos, stop at
    // the first one it touches, and resolve each contact by its ledge kind (solids order). A hit
    // on floor faces only (walkable tops and steps) slides: the floor faces resolve at the hit
    // pose, the rest of the move loses its into-floor part and is swept again without the convex
    // floor solids it now rests on. A start that only touches floor faces slides the same way.
    if (!solids.empty()) {
        Vec3<Length> sweep_from = start_feet;
        std::vector<std::size_t> rested_solids;
        // ISSUE 26-12-16-04 a second flush seam in one tick can stop a body sliding along structure
        // tops
        bool mid_slide_left = true;
        while (true) {
            Vec3<Length> bottom_start{};
            Vec3<Length> top_start{};
            Vec3<Length> bottom_end{};
            Vec3<Length> top_end{};
            capsuleAxisEndpoints(sweep_from + center_offset, volume, bottom_start, top_start);
            capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_end, top_end);

            double hit_t = 0.0;
            std::vector<SurfaceContact> contacts =
                sweptStructureContacts(solids, bottom_start, top_start, bottom_end, top_end,
                                       cap_radius, &hit_t, rested_solids);
            if (contacts.empty()) break;
            bool const mid_sweep = hit_t > 0.0;
            Vec3<Length> contact_pos = sweep_from + (new_pos - sweep_from) * hit_t;
            auto const classify = [&](Vec3<Length> const& at) {
                Vec3<Length> const base_feet{at.x, at.y, std::max(at.z, sweep_from.z)};
                std::vector<LedgeContact> out;
                out.reserve(contacts.size());
                for (SurfaceContact const& c : contacts) {
                    out.push_back(
                        classifyLedgeContact(solids[c.solid_index], c, base_feet, volume));
                }
                return out;
            };
            std::vector<LedgeContact> kinds = classify(contact_pos);
            auto const floor_face = [&](std::size_t i) {
                return kinds[i] == LedgeContact::k_face &&
                       contacts[i].normal.z >= k_walk_support_cos;
            };
            auto const floor_only = [&](bool convex_faces) {
                bool any_face = false;
                for (std::size_t i = 0; i < contacts.size(); ++i) {
                    if (kinds[i] == LedgeContact::k_step) continue;
                    if (!floor_face(i)) return false;
                    if (convex_faces && !isConvexSolid(solids[contacts[i].solid_index])) {
                        return false;
                    }
                    any_face = true;
                }
                return any_face;
            };
            bool const start_touch = !mid_sweep && floor_only(true);
            if (!mid_sweep && !start_touch) {
                contact_pos = new_pos;
                Vec3<Length> bottom_now{};
                Vec3<Length> top_now{};
                capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_now, top_now);
                contacts = queryStructureContacts(solids, bottom_now, top_now, cap_radius);
                kinds = classify(contact_pos);
            }
            Vec3<double> const up{0.0, 0.0, 1.0};
            bool const all_steps = std::ranges::all_of(
                kinds, [](LedgeContact kind) { return kind == LedgeContact::k_step; });
            std::optional<Length> const pass_lift =
                mid_sweep && all_steps ? steppedSweepLift(solids, sweep_from, new_pos, volume)
                                       : std::nullopt;
            bool const floor_slide =
                start_touch || (mid_slide_left && mid_sweep && !all_steps && floor_only(false));
            if (pass_lift.has_value()) {
                new_pos.z += *pass_lift;
                step_lift += *pass_lift;
                if (*pass_lift > Length{}) resolve_contact(up);
            } else if (floor_slide) {
                if (mid_sweep) mid_slide_left = false;
                Vec3<Length> rest = (new_pos - sweep_from) * (1.0 - hit_t);
                Vec3<Length> slide_from = contact_pos;
                for (std::size_t i = 0; i < contacts.size(); ++i) {
                    if (kinds[i] != LedgeContact::k_face) continue;
                    Vec3<double> const n = contacts[i].normal;
                    slide_from = slide_from + n * contacts[i].penetration;
                    new_pos = slide_from;
                    resolve_contact(n);
                    // ISSUE 26-12-16-05 a floor slide against two faces can leave the move pointing
                    // into a skipped solid
                    Length const into = dot(rest, n);
                    if (into < Length{}) rest = rest - n * into;
                    if (isConvexSolid(solids[contacts[i].solid_index])) {
                        rested_solids.push_back(contacts[i].solid_index);
                    }
                }
                sweep_from = slide_from;
                new_pos = slide_from + rest;
                continue;
            } else if (!contacts.empty()) {
                new_pos = contact_pos;
                auto const resolve_wall = [&](SurfaceContact const& c) {
                    double const share = std::hypot(c.normal.x, c.normal.y);
                    Vec3<double> const out{c.normal.x / share, c.normal.y / share, 0.0};
                    new_pos =
                        new_pos + out * wallSeparation(solids[c.solid_index], new_pos, volume, out);
                    resolve_contact(out);
                };
                bool step_seen = false;
                for (std::size_t i = 0; i < contacts.size(); ++i) {
                    SurfaceContact const& c = contacts[i];
                    switch (kinds[i]) {
                        case LedgeContact::k_face:
                            new_pos = new_pos + c.normal * c.penetration;
                            resolve_contact(c.normal);
                            break;
                        case LedgeContact::k_wall:
                            resolve_wall(c);
                            break;
                        case LedgeContact::k_step:
                            step_seen = true;
                            break;
                    }
                }
                if (step_seen) {
                    Length const dip = std::max(Length{sweep_from.z - new_pos.z}, Length{});
                    std::optional<Length> const lift =
                        stepLift(solids, new_pos, volume, k_step_height_mm * mm + dip);
                    if (lift.has_value()) {
                        new_pos.z += *lift;
                        step_lift += *lift;
                        if (*lift > Length{}) resolve_contact(up);
                    } else {
                        for (std::size_t i = 0; i < contacts.size(); ++i) {
                            if (kinds[i] == LedgeContact::k_step) resolve_wall(contacts[i]);
                        }
                    }
                }
            }
            break;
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
    // never engages. Nor does a pair that encloses nothing: where the upper layer
    // is carved away by a region or merged into the rock under it, and that rock
    // tops out within the body's height above its feet, the pair is ground to
    // walk onto, not a wedge.
    if (start_face.has_value() && start_face->origin == FaceOrigin::k_layer) {
        MilliMeterF64 const depth_start = pinchDepth(map, start_face->index, start_feet.x,
                                                     start_feet.y, volume.heightMm(), start_feet.z);
        MilliMeterF64 const depth_end = pinchDepth(map, start_face->index, new_pos.x, new_pos.y,
                                                   volume.heightMm(), start_feet.z);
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
                resolve_contact(Vec3<double>{-lateral_x.numerical_value_in(mm) / lateral_mm,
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
            resolve_contact(contact1.ceiling->normal);
        }
    }
    if (contact1.ground && new_pos.z < contact1.ground->height_mm) {
        new_pos.z = contact1.ground->height_mm;
        resolve_contact(contact1.ground->normal);
    }

    if (std::optional<MilliMeterF64> const open = nearestOpenFeetZ(
            map, new_pos.x, new_pos.y, new_pos.z, volume.heightMm(), k_ground_epsilon_mm * mm)) {
        bool const up = *open > new_pos.z;
        new_pos.z = *open;
        if (up ? new_v.z < 0.0 * (m / s) : new_v.z > 0.0 * (m / s)) new_v.z = 0.0 * (m / s);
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

    return BodyContacts{new_pos,  new_v,  impact_demand, removed_normal_speed,
                        contact1, bounds, step_lift};
}

}  // namespace unbound
