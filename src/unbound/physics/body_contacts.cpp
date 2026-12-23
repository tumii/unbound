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
#include "src/unbound/physics/touched_solids.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "unbound/game/contact.hpp"

namespace unbound {

namespace {

/// \brief How many straight legs a body moves in at most among solids in one tick: enough for a
///   floor, two walls and one solid more.
constexpr int k_body_legs = 4;

/// \brief How many times a body is lifted at most at the start of one leg: a guard against a loop.
constexpr int k_leg_rises = 3;

/// \brief How far above the feet a step's top still counts as the floor the body stands on, in mm.
constexpr double k_level_top_mm = 0.01;

/// \brief The least length of a normal's part in the slice plane for the face to count there.
constexpr double k_least_slice_share = 1e-6;

/// \brief The least speed into a face, in mm/s, that a body is not left with.
constexpr double k_speed_noise_mm_s = 1e-3;

/// \brief The depth below which a solid a body only came upon at its end takes none of its speed,
///   in mm: k_sweep_clearance_mm for every leg.
constexpr double k_grazing_depth_mm = k_body_legs * k_sweep_clearance_mm;

constexpr Vec3<double> k_up{0.0, 0.0, 1.0};

/// \brief A contact of depth 0 with the solid `solid_index`.
SurfaceContact touchingContact(std::size_t solid_index, Vec3<double> const& normal,
                               Vec3<Length> const& point) {
    return {.normal = normal, .penetration = Length{}, .point = point, .solid_index = solid_index};
}

/// \brief A contact at the end of the last leg.
struct EndContact {
    SurfaceContact contact;
    LedgeContact kind = LedgeContact::k_face;
    /// \brief Whether the contact moves the body and leaves its velocity.
    bool grazing = false;
};

/// \brief The contacts of the capsule at `feet`, where the last leg ended with `hit`:
///   capsuleContacts', and the solid it hit unless that is among them or is a step, in solid order.
/// \detail A face or wall contact less than k_grazing_depth_mm deep is grazing when its solid is
/// neither in
///   `touched`, the solids the last leg started at, nor the one it hit. The sweep keeps the body
///   clear of such a solid by its lift; without the lift the body stands a little in the wall it
///   slides along, and the edge of the next, flush block answers there with a normal that leans
///   back.
std::vector<EndContact> endContacts(SolidSet const& solids, Vec3<Length> const& feet,
                                    Capsule const& volume, std::span<std::size_t const> touched,
                                    std::optional<SolidHit> const& hit) {
    std::vector<EndContact> contacts;
    bool hit_found = false;
    for (SurfaceContact const& c : capsuleContacts(solids, feet, volume)) {
        bool const is_hit = hit.has_value() && c.solid_index == hit->solid_index;
        hit_found = hit_found || is_hit;
        bool const known = is_hit || std::ranges::find(touched, c.solid_index) != touched.end();
        LedgeContact const kind = classifyLedgeContact(solids[c.solid_index], c, feet, volume);
        bool const grazing =
            !known && kind != LedgeContact::k_step && c.penetration < k_grazing_depth_mm * mm;
        contacts.push_back({.contact = c, .kind = kind, .grazing = grazing});
    }
    if (!hit.has_value() || hit_found) return contacts;
    SurfaceContact const met =
        touchingContact(hit->solid_index, hit->hit.normal, hit->hit.point_mm * (1.0 * mm));
    LedgeContact const kind = classifyLedgeContact(solids[met.solid_index], met, feet, volume);
    if (kind == LedgeContact::k_step) return contacts;
    auto const at = std::ranges::lower_bound(
        contacts, met.solid_index, {}, [](EndContact const& c) { return c.contact.solid_index; });
    contacts.insert(at, {.contact = met, .kind = kind});
    return contacts;
}

/// \brief The normal a face has for a body held to `constraint`: `normal`; in a clamped session its
///   part in the slice plane as a unit vector, nullopt when that is shorter than
///   k_least_slice_share.
std::optional<Vec3<double>> heldNormal(Vec3<double> const& normal,
                                       MovementConstraint const& constraint) {
    if (!constraint.clamped()) return normal;
    Vec3d const& along = constraint.slice().direction;
    double const along_length = std::hypot(along.x, along.y);
    Vec3<double> const line{along.x / along_length, along.y / along_length, 0.0};
    Vec3<double> const part = line * dot(normal, line) + k_up * normal.z;
    double const length = std::sqrt(dot(part, part));
    if (length < k_least_slice_share) return std::nullopt;
    return part * (1.0 / length);
}

/// \brief A step edge in a body's way, and how far its top lies above the feet.
struct StepAhead {
    SolidSlide edge;
    Length rise{};
};

/// \brief What a body touches at the start of a leg.
struct LegStart {
    /// \brief The faces the motion must not lead into, with the normals they resolve along: those
    ///   the motion leads into, then the other touched ones.
    std::vector<SolidSlide> faces;
    /// \brief The step edges the motion slid along `faces` leads into.
    std::vector<StepAhead> steps;
    /// \brief The motion slid along `faces`, in mm.
    Vec3<double> motion_mm;
};

/// \brief Sorts what the capsule `volume` at `feet` touches (`touched`) by ledge kind and slides
///   `motion_mm` along the faces.
/// \detail A step edge is a step when its top lies more than k_level_top_mm above the feet and its
///   solid is not in `refused`; a lower top is a floor with the normal +z, a refused step a wall. A
///   wall counts with its horizontal normal, and every normal is heldNormal's.
LegStart legStart(SolidSet const& solids, TouchedSolids const& touched,
                  Vec3<double> const& motion_mm, Vec3<Length> const& feet, Capsule const& volume,
                  MovementConstraint const& constraint, std::span<std::size_t const> refused) {
    LegStart start;
    auto const sort_in = [&](SolidSlide face) {
        StructurePrimitive const& solid = solids[face.solid_index];
        SurfaceContact const contact = touchingContact(face.solid_index, face.normal, face.point);
        LedgeContact const kind = classifyLedgeContact(solid, contact, feet, volume);
        bool const climbable = kind == LedgeContact::k_step &&
                               std::ranges::find(refused, face.solid_index) == refused.end();
        if (climbable) {
            Length const rise = stepRise(solid, contact, feet, volume);
            if (rise > k_level_top_mm * mm) {
                start.steps.push_back({face, rise});
                return;
            }
            face.normal = k_up;
        } else if (kind != LedgeContact::k_face) {
            face.normal = horizontalUnit(face.normal);
        }
        std::optional<Vec3<double>> const held = heldNormal(face.normal, constraint);
        if (!held.has_value()) return;
        face.normal = *held;
        start.faces.push_back(face);
    };
    for (SolidSlide const& slide : touched.slides) sort_in(slide);
    for (SolidSlide const& rest : touched.rests) sort_in(rest);
    start.motion_mm = slideAlong(motion_mm, start.faces);
    std::erase_if(start.steps, [&](StepAhead const& step) {
        return dot(start.motion_mm, step.edge.normal) >= -k_touch_noise_mm;
    });
    return start;
}

/// \brief `velocity`, or its slideAlong part when it leads into one of `faces` by more than
///   k_speed_noise_mm_s.
Vec3<Speed> velocityAlong(Vec3<Speed> const& velocity, std::span<SolidSlide const> faces) {
    Vec3<double> const v{velocity.x.numerical_value_in(mm / s),
                         velocity.y.numerical_value_in(mm / s),
                         velocity.z.numerical_value_in(mm / s)};
    bool const leads_into_one = std::ranges::any_of(
        faces, [&](SolidSlide const& face) { return dot(v, face.normal) < -k_speed_noise_mm_s; });
    if (!leads_into_one) return velocity;
    return slideAlong(v, faces) * (1.0 * mm / s);
}

}  // namespace

BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet, Vec3<Speed> const& velocity,
                                 Capsule const& volume, KilogramF64 mass,
                                 std::optional<FaceId> start_face, TickPoint now,
                                 GameMap const& map, MovementConstraint const& constraint,
                                 SolidSet solids, std::span<RubberPatch const> rubber_patches) {
    Length const cap_radius = volume.radiusMm();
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

    // Solid structures/deployables: move the capsule from its pre-step feet toward new_pos in
    // straight legs. A leg goes along every face the body touches at its start, once the body is up
    // on the steps in its way, and ends at the first solid on its path; that solid is touched at
    // the start of the next leg. After a climb the sweep keeps clear of the top the feet are level
    // with, whose edge would end the leg again.
    if (!solids.empty()) {
        Vec3<Length> from = start_feet;
        Vec3<Length> rest = new_pos - start_feet;
        Length climb{};
        std::vector<EndContact> contacts;
        std::vector<std::size_t> refused;
        int leg = 1;
        int rises = 0;
        while (true) {
            MovingBody body = uprightBody(from, volume, rest);
            TouchedSolids touched = touchedSolids(solids, body, std::nullopt);
            LegStart const start =
                legStart(solids, touched, body.motion_mm, from, volume, constraint, refused);
            new_pos = from;
            for (SolidSlide const& face : start.faces) resolve_contact(face.normal);
            new_v = velocityAlong(new_v, start.faces);
            body.motion_mm = start.motion_mm;
            Vec3<Length> const motion = body.motion_mm * (1.0 * mm);

            if (!start.steps.empty()) {
                Length const rise = std::ranges::max(start.steps, {}, &StepAhead::rise).rise;
                if (rises < k_leg_rises && verticalWay(solids, from, volume, rise) >= rise) {
                    resolve_contact(k_up);
                    from.z += rise;
                    climb += rise;
                    ++rises;
                    rest = {motion.x, motion.y, std::max(motion.z, Length{})};
                } else {
                    for (StepAhead const& step : start.steps) {
                        refused.push_back(step.edge.solid_index);
                    }
                }
                continue;
            }

            if (climb > Length{}) {
                touched.lift_mm.z = std::max(touched.lift_mm.z, k_sweep_clearance_mm);
            }
            SweepEnd const end = sweepPastTouched(solids, body, touched, 0.0);
            bool const free = !end.hit.has_value() && touched.indices.empty();
            if (free && climb <= Length{}) {
                new_pos = from + rest;
                break;
            }
            new_pos = from + (end.bottom_mm - body.bottom_mm) * (1.0 * mm);
            if (end.hit.has_value() && leg < k_body_legs) {
                rest = from + motion - new_pos;
                from = new_pos;
                refused.clear();
                ++leg;
                rises = 0;
                continue;
            }
            if (climb > Length{}) {
                Length const down = verticalWay(solids, new_pos, volume, -climb);
                new_pos.z += down;
                step_lift += climb + down;
            }
            contacts = endContacts(solids, new_pos, volume, touched.indices, end.hit);
            break;
        }

        auto const resolve_all = [&](LedgeContact kind, auto const& resolve) {
            for (EndContact const& c : contacts) {
                if (c.kind == kind) resolve(c);
            }
        };
        auto const resolve_wall = [&](EndContact const& c) {
            Vec3<double> const out = horizontalUnit(c.contact.normal);
            StructurePrimitive const& solid = solids[c.contact.solid_index];
            new_pos = new_pos + out * wallSeparation(solid, new_pos, volume, out);
            if (!c.grazing) resolve_contact(out);
        };
        resolve_all(LedgeContact::k_face, [&](EndContact const& c) {
            new_pos = new_pos + c.contact.normal * c.contact.penetration;
            if (!c.grazing) resolve_contact(c.contact.normal);
        });
        resolve_all(LedgeContact::k_wall, resolve_wall);
        if (std::ranges::find(contacts, LedgeContact::k_step, &EndContact::kind) !=
            contacts.end()) {
            std::optional<Length> const lift =
                stepLift(solids, new_pos, volume, k_step_height_mm * mm);
            if (!lift.has_value()) {
                resolve_all(LedgeContact::k_step, resolve_wall);
            } else if (*lift > Length{}) {
                new_pos.z += *lift;
                step_lift += *lift;
                resolve_contact(k_up);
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
    // ISSUE 26-12-22-54 Ground or ceiling presses a body into a solid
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
