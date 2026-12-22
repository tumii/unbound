/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/projectile.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/buckler_block.hpp"
#include "src/unbound/physics/buckler_dome_hit.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/free_flight.hpp"
#include "src/unbound/physics/midair.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/buckler_dome.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

// Read the stored authoritative state (mm-int64 affine point / mm-int64
// velocity) as the integrator/collision kernel's typed length/speed
// vectors, and round typed results back to those stored forms -- the only
// state<->math boundary conversions.
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm)) * mm, roundToMm(v.y.numerical_value_in(mm)) * mm,
            roundToMm(v.z.numerical_value_in(mm)) * mm};
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.y.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.z.numerical_value_in(mm / s)) * (mm / s)};
}

/// \brief One vertical-face crossing point found by findGroundCrossing: the swept segment's
///   position there and the ground/ceiling plane (height + normal) it crossed.
struct GroundCrossing {
    Vec3<Length> position;
    VolumePlane plane;
};

/// \brief findGroundCrossing's bisection iteration count.
/// \detail Each iteration halves the remaining segment, so after N iterations the reported point
///   is within segment_length / 2^N of the true crossing; 20 keeps even the chaingun round's
///   ~8.3 m/tick (the fastest kind) well under a micrometre of it -- far inside the millimetre
///   stepProjectile's own fixed-point rounding keeps anyway -- for 20 bounded
///   classifyVolumeContact calls per crossing search (plus the one to test seg_end up front),
///   independent of map complexity.
constexpr int k_ground_crossing_bisection_iterations = 20;

/// \brief Bisects `seg_start` -> `seg_end` for where it first penetrates the ground (`is_ceiling ==
///   false`) or ceiling (`true`) face classifyVolumeContact reports at `seg_start.z`/`prev_face`,
///   to `k_ground_crossing_bisection_iterations` bounded iterations.
/// \detail A slope's height varies with (x, y), so the naive component-wise end-of-tick z clamp
///   (still what stopAtFaces falls back to without a crossing) leaves the wrong x/y
///   at the clamped z -- whatever the tick's END x/y happened to be, not where the sphere's surface
///   actually first touched the slope -- visibly off-target for an exploding kind's blast, and
///   skips any agent between the tick's start and the true crossing in
///   resolveProjectileCollisions's swept capsule test, since that test reads exactly this
///   function's (or the clamp's) x/y. `seg_start`/`seg_end` are the tick's segment as the edge
///   walls, solids, regions and pinch left it, so only the vertical face is left; every candidate
///   column is queried at the fixed `seg_start.z` height with the same `prev_face`
///   classifyVolumeContact was already given for `seg_end`'s own contact, so the search stays on
///   the one bearing face throughout -- exactly the convention the single-point clamp uses (see
///   stopAtFaces).
///   `is_ceiling` selects VolumeContact::ceiling over ::ground and flips the penetration test's
///   sign.
/// \pre `seg_end`'s own column is expected to already penetrate that face (every call site has just
///   established this from its own classifyVolumeContact query); returns std::nullopt if it turns
///   out not to (defensive only) so the caller can fall back to the plain end-of-segment clamp.
/// \pre `seg_start` does not penetrate the face: stopAtFaces only searches for a round that starts
///   farther than `k_ground_epsilon_mm` from it, which is what guarantees this.
std::optional<GroundCrossing> findGroundCrossing(GameMap const& map, Vec3<Length> const& seg_start,
                                                 Vec3<Length> const& seg_end,
                                                 std::optional<FaceId> prev_face, Length radius,
                                                 bool is_ceiling) {
    auto const plane_at = [&](Vec3<Length> const& p) -> std::optional<VolumePlane> {
        VolumeContact const c =
            classifyVolumeContact(map, FootprintDisc{p.x, p.y, 0.0 * mm}, seg_start.z, prev_face);
        return is_ceiling ? c.ceiling : c.ground;
    };
    auto const penetration_of = [&](Vec3<Length> const& p, VolumePlane const& plane) -> Length {
        return is_ceiling ? p.z - (plane.height_mm - radius) : (plane.height_mm + radius) - p.z;
    };

    std::optional<VolumePlane> const end_plane = plane_at(seg_end);
    if (!end_plane.has_value() || penetration_of(seg_end, *end_plane) <= 0.0 * mm) {
        return std::nullopt;
    }

    Vec3<Length> lo = seg_start;
    Vec3<Length> hi = seg_end;
    VolumePlane hi_plane = *end_plane;
    for (int i = 0; i < k_ground_crossing_bisection_iterations; ++i) {
        Vec3<Length> const mid = lo + (hi - lo) * 0.5;
        std::optional<VolumePlane> const mid_plane = plane_at(mid);
        if (mid_plane.has_value() && penetration_of(mid, *mid_plane) > 0.0 * mm) {
            hi = mid;
            hi_plane = *mid_plane;
        } else {
            lo = mid;
        }
    }
    return GroundCrossing{hi, hi_plane};
}

/// \brief Whether two lengths hold the same double, bit for bit (so +0 and -0 differ).
bool sameBits(Length a, Length b) {
    return std::bit_cast<std::uint64_t>(a.numerical_value_in(m)) ==
           std::bit_cast<std::uint64_t>(b.numerical_value_in(m));
}

/// \brief Whether `p`'s body is the flag's (`k_flag`).
bool isFlagRound(ProjectileState const& p) {
    return projectileBody(p) == weapon::ProjectileType::k_flag;
}

/// \brief The pole base of a flag round centred at `centre` with body radius `radius`.
Vec3<Length> flagRoundBase(Vec3<Length> const& centre, Length radius) {
    return centre - Vec3<Length>{0.0 * mm, 0.0 * mm, radius};
}

/// \brief A box enclosing the flag hit volume at both pole bases `base_start` and `base_end`.
Aabb flagVolumeSweptAabb(Vec3<Length> const& base_start, Vec3<Length> const& base_end) {
    Length const half_x = std::max(k_flag_patch_mm / 2.0, k_flag_pole_radius_mm);
    Length const half_y = std::max(k_flag_patch_half_thickness_mm, k_flag_pole_radius_mm);
    Length const below = k_flag_pole_radius_mm;
    Length const above = k_flag_pole_height_mm + k_flag_pole_radius_mm;
    Vec3<Length> const lo{std::min(base_start.x, base_end.x) - half_x,
                          std::min(base_start.y, base_end.y) - half_y,
                          std::min(base_start.z, base_end.z) - below};
    Vec3<Length> const hi{std::max(base_start.x, base_end.x) + half_x,
                          std::max(base_start.y, base_end.y) + half_y,
                          std::max(base_start.z, base_end.z) + above};
    return Aabb{lo, hi};
}

/// \brief `before` plus `k_flag_impulse_scale` times the change from `before` to `computed`.
Vec3<Speed> scaledFlagVelocity(Vec3<Speed> const& before, Vec3<Speed> const& computed) {
    return before + (computed - before) * k_flag_impulse_scale;
}

/// \brief The fraction of the segment `from -> to` at which the centre first leaves the map
///   rectangle `|x| <= half_width`, `|y| <= half_depth`, or empty while `to` is inside it.
/// \detail Each axis `to` exceeds contributes its own crossing fraction; the least one wins,
///   clamped to [0, 1] (0 for a `from` already outside on that axis).
std::optional<double> mapExitFraction(Vec3<Length> const& from, Vec3<Length> const& to,
                                      Length half_width, Length half_depth) {
    bool const outside_x = to.x > half_width || to.x < -half_width;
    bool const outside_y = to.y > half_depth || to.y < -half_depth;
    if (!outside_x && !outside_y) return std::nullopt;
    auto const axis_t = [](Length start, Length end, Length bound) {
        if (end == start) return 0.0;
        return static_cast<double>(
            ((bound - start) / (end - start)).numerical_value_in(mp_units::one));
    };
    double t = 1.0;
    if (outside_x)
        t = std::min(t, axis_t(from.x, to.x, to.x > 0.0 * mm ? half_width : -half_width));
    if (outside_y)
        t = std::min(t, axis_t(from.y, to.y, to.y > 0.0 * mm ? half_depth : -half_depth));
    return std::clamp(t, 0.0, 1.0);
}

/// \brief `prev` flown one contact-free tick to `pos`/`vel` outside the map, stamped `left_map_at`.
/// \detail Motion stays `k_free`, `armed_remaining_ns` is kept, `should_despawn` false,
///   `impact_solid` -1, `stuck_this_tick` false; a clamped session projects onto its slice and a
///   near-zero velocity snaps to zero, as for every free round.
ProjectileState flownOutOfMap(ProjectileState const& prev, Vec3<Length> pos, Vec3<Speed> vel,
                              MovementConstraint const& constraint, TickPoint left_map_at) {
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &pos, &vel);
    if (dot(vel, vel) < k_zero_velocity_threshold * k_zero_velocity_threshold) vel = Vec3<Speed>{};
    ProjectileState out = prev;
    out.live.prev_position = prev.live.position;
    out.live.position = toExactLengthPoint(pos);
    out.live.velocity = toExactSpeedVec(vel);
    out.live.motion = ProjectileMotion::k_free;
    out.live.should_despawn = false;
    out.scratch.impact_solid = -1;
    out.scratch.stuck_this_tick = false;
    out.scratch.rest_normal = Vec3<double>{};
    out.live.left_map_at = left_map_at;
    return out;
}

/// \brief `v` in plain millimetres.
Vec3<double> inMillimetres(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The straight line a round's centre moves along in one tick, as far as the contacts found
///   so far let it.
struct RoundPath {
    Vec3<Length> start;
    Vec3<Length> end;
};

/// \brief The path's displacement in mm.
Vec3<double> motionOf(RoundPath const& path) { return inMillimetres(path.end - path.start); }

/// \brief The point of `path` at fraction `t`.
Vec3<Length> pointAt(RoundPath const& path, double t) {
    return path.start + (path.end - path.start) * t;
}

/// \brief The contact a round's path ends at: its outward normals and the solid's index, -1 for a
///   map face.
struct PathStop {
    std::vector<Vec3<double>> normals;
    std::int32_t solid = -1;
};

/// \brief Every contact of a free round's tick, gathered before its velocity answers any of them.
/// \detail A stop is a face the round reaches on its path; each stage only looks at the path up to
///   the stop so far, so a later find lies earlier and replaces it. A slide is a face the round
///   already touches at its start, or is pushed out of at its end; it does not end the path.
struct TickContacts {
    std::optional<PathStop> stop;
    std::vector<Vec3<double>> solid_slides;
    /// \brief The solid of the first entry of solid_slides, -1 without one.
    std::int32_t sliding_solid = -1;
    /// \brief Region boundaries and pinches.
    std::vector<Vec3<double>> lateral_slides;
    /// \brief Ceiling and ground.
    std::vector<Vec3<double>> vertical_slides;
    /// \brief The round does not fit where it starts and does not move sideways: a contact without
    ///   a normal.
    bool pinched_at_rest = false;
    /// \brief The round is held at its start, inside rock; there is no other contact then.
    bool held = false;
};

/// \brief Whether `contacts` holds a contact with the map: terrain, layers, regions or edge walls.
bool touchesMap(TickContacts const& contacts) {
    return contacts.held || contacts.pinched_at_rest || !contacts.lateral_slides.empty() ||
           !contacts.vertical_slides.empty() ||
           (contacts.stop.has_value() && contacts.stop->solid < 0);
}

/// \brief Whether `contacts` holds any contact.
bool touchesAnything(TickContacts const& contacts) {
    return contacts.stop.has_value() || !contacts.solid_slides.empty() || touchesMap(contacts);
}

/// \brief Notes a slide on the solid at `index` with outward normal `normal`.
void addSolidSlide(std::size_t index, Vec3<double> const& normal, TickContacts* contacts) {
    contacts->solid_slides.push_back(normal);
    if (contacts->sliding_solid < 0) contacts->sliding_solid = static_cast<std::int32_t>(index);
}

/// \brief Shortens `path` to its fraction `t` and makes `stop` the contact it ends at.
void stopPath(double t, PathStop stop, RoundPath* path, TickContacts* contacts) {
    path->end = pointAt(*path, t);
    contacts->stop = std::move(stop);
}

/// \brief Holds the round at its start, dropping every contact.
void holdAtStart(RoundPath* path, TickContacts* contacts) {
    path->end = path->start;
    *contacts = TickContacts{};
    contacts->held = true;
}

/// \brief How far behind the start, along the path, a bouncing round's touched solids are judged,
///   in mm: on the surface itself an overlap normal is a stand-in.
constexpr double k_touch_judge_back_mm = 0.01;

/// \brief A distance or depth below this counts as none when touched solids are judged, in mm.
constexpr double k_touch_noise_mm = 1e-6;

/// \brief The clearance at which a bouncing round's path is swept past the faces it touches, in mm.
/// \detail Positions are whole millimetres, so a round rolling on a face sits up to one inside or
///   above it. Swept from there it would meet the end edge of the next, flush solid, whose normal
///   leans back. It is also the depth up to which an overlap is left to rounding.
constexpr double k_sweep_clearance_mm = 1.0;

/// \brief How near a solid must still be to a round already lifted off another face to count as
///   touched, in mm. Less than k_sweep_clearance_mm, so a flush neighbour is out of reach.
constexpr double k_lifted_touch_mm = 0.25;

/// \brief How steeply a round may leave a touched face and still run along it: the part of its path
///   along the face's normal, over the path's length.
constexpr double k_along_face_slope = 0.01;

/// \brief Where a solid is judged whose surface the centre lies on, from the centre, in mm: off the
///   surface its overlap normal is the face's own, unless the offset lies in the face's plane.
constexpr Vec3<double> k_off_surface_mm{0.5, 0.4, 0.3};

/// \brief The solids a round touches at the start of its tick.
struct TouchedSolids {
    /// \brief Their indices, which the tick's sweeps leave out.
    std::vector<std::size_t> indices;
    /// \brief How far from its start the round is swept against the other solids, in mm.
    Vec3<double> lift{};
};

/// \brief The longest part of `motion` that leads into none of `faces` (outward unit normals):
///   itself, else without its part along one face, else along the crease of two, else zero.
Vec3<double> slideAlong(Vec3<double> const& motion, std::span<Vec3<double> const> faces) {
    auto const leads_into_none = [&](Vec3<double> const& part) {
        return std::ranges::none_of(
            faces, [&](Vec3<double> const& n) { return dot(part, n) < -k_touch_noise_mm; });
    };
    if (leads_into_none(motion)) return motion;
    Vec3<double> longest{};
    auto const consider = [&](Vec3<double> const& part) {
        if (dot(part, part) > dot(longest, longest) && leads_into_none(part)) longest = part;
    };
    for (Vec3<double> const& n : faces) consider(motion - n * std::min(0.0, dot(motion, n)));
    if (dot(longest, longest) > 0.0) return longest;
    for (std::size_t i = 0; i < faces.size(); ++i) {
        for (std::size_t j = i + 1; j < faces.size(); ++j) {
            Vec3<double> const crease = cross(faces[i], faces[j]);
            double const length_sq = dot(crease, crease);
            if (length_sq > 1e-12) consider(crease * (dot(motion, crease) / length_sq));
        }
    }
    return longest;
}

/// \brief Stops a round that does not bounce at the start of `path` when it overlaps a solid there.
void stopAtStart(SolidSet const& solids, Length radius, RoundPath* path, TickContacts* contacts) {
    PathStop stop;
    for (SurfaceContact const& c :
         queryStructureContacts(solids, path->start, path->start, radius)) {
        if (stop.solid < 0) stop.solid = static_cast<std::int32_t>(c.solid_index);
        stop.normals.push_back(c.normal);
    }
    if (stop.solid >= 0) stopPath(0.0, std::move(stop), path, contacts);
}

// ISSUE 26-12-22-41 Odd first ticks of a round that touches a solid
/// \brief Resolves the solids a bouncing round of contact radius `radius` touches at the start of
///   `path`: the path loses its part into them, each one it led into is a slide, and the returned
///   lift clears the round off those faces.
/// \param ground_gap_mm the round's height over the ground when it starts on it; it then is lifted
///   off the ground first.
/// \detail The solids within k_ground_epsilon_mm of the round, judged k_touch_judge_back_mm behind
///   the start, are candidates. One the path does not lead into, or whose surface the judged
///   centre lies on, is touched and no slide, but lifts the round off its face. The others are
///   taken from the least to the most opposed, each judged again from the lift so far. Once the
///   round is lifted off a face it stays on (the ground, a face the path runs along, one whose
///   surface the centre lies on, or an earlier slide), only a solid within k_lifted_touch_mm is
///   touched: the end edge of a flush neighbour is farther and left to the sweep. A face the round
///   leaves more steeply than k_along_face_slope does not narrow that reach, so the solid ahead of
///   it is still found. The path becomes slideAlong the faces of the slides.
TouchedSolids resolveTouchedSolids(SolidSet const& solids, Length radius,
                                   std::optional<double> ground_gap_mm, RoundPath* path,
                                   TickContacts* contacts) {
    TouchedSolids touched;
    Vec3<double> const motion = motionOf(*path);
    double const length_mm = std::sqrt(dot(motion, motion));
    Vec3<Length> const judged =
        length_mm > 0.0 ? pointAt(*path, -k_touch_judge_back_mm / length_mm) : path->start;
    Vec3<Length> const off_surface = judged + k_off_surface_mm * (1.0 * mm);
    Length const reach = radius + k_ground_epsilon_mm * mm;
    auto const lift_off = [&](Vec3<double> const& normal, double clearance_mm) {
        double const missing_mm = std::max(0.0, k_sweep_clearance_mm - clearance_mm);
        touched.lift = touched.lift + normal * missing_mm;
    };
    if (ground_gap_mm.has_value()) lift_off(Vec3<double>{0.0, 0.0, 1.0}, *ground_gap_mm);

    bool lifted = ground_gap_mm.has_value();
    std::vector<SurfaceContact> opposed;
    for (SurfaceContact const& c : queryStructureContacts(solids, judged, judged, reach)) {
        bool const centre_on_surface =
            std::abs((reach - c.penetration).numerical_value_in(mm)) < k_touch_noise_mm;
        double const along_normal = dot(motion, c.normal);
        if (!centre_on_surface && along_normal < 0.0) {
            opposed.push_back(c);
            continue;
        }
        touched.indices.push_back(c.solid_index);
        if (centre_on_surface) {
            for (SurfaceContact const& beside : queryStructureContacts(
                     solids.single(c.solid_index), off_surface, off_surface, reach)) {
                lift_off(beside.normal, dot(touched.lift, beside.normal));
            }
        } else {
            double const clearance_mm = (reach - c.penetration - radius).numerical_value_in(mm);
            lift_off(c.normal, clearance_mm + dot(touched.lift, c.normal));
        }
        lifted = lifted || centre_on_surface || along_normal <= k_along_face_slope * length_mm;
    }
    std::ranges::stable_sort(opposed, std::ranges::greater{},
                             [&](SurfaceContact const& c) { return dot(motion, c.normal); });

    std::vector<Vec3<double>> faces;
    for (SurfaceContact const& candidate : opposed) {
        Vec3<Length> const at = judged + touched.lift * (1.0 * mm);
        Length const near = lifted ? Length{radius + k_lifted_touch_mm * mm} : reach;
        std::vector<SurfaceContact> const again =
            queryStructureContacts(solids.single(candidate.solid_index), at, at, near);
        if (again.empty()) continue;
        lifted = true;
        touched.indices.push_back(candidate.solid_index);
        Vec3<double> const& normal = again.front().normal;
        if (dot(motion, normal) >= 0.0) continue;
        faces.push_back(normal);
        lift_off(normal, (near - again.front().penetration - radius).numerical_value_in(mm));
        addSolidSlide(candidate.solid_index, normal, contacts);
    }
    if (!faces.empty()) path->end = path->start + slideAlong(motion, faces) * (1.0 * mm);
    return touched;
}

/// \brief Stops a round of radius `radius` where its surface first crosses the edge of `map`.
/// \detail The whole path is scaled back to the crossing, never one axis alone: that would bend it
///   off the line the round flies, and every later stage searches along it. The final clamp
///   removes the interpolation's sub-millimetre residual, and holds both axes at a corner.
void stopAtEdgeWalls(GameMap const& map, Length radius, RoundPath* path, TickContacts* contacts) {
    Length const max_x = map.width_m * 1000.0 / 2.0 * mm - radius;
    Length const max_y = map.depth_m * 1000.0 / 2.0 * mm - radius;
    Length const min_x = -max_x;
    Length const min_y = -max_y;
    double t = 1.0;
    Vec3<double> normal{};
    bool crossed = false;
    auto const consider = [&](Length from, Length to, Length bound, Vec3<double> const& wall) {
        double const axis_t =
            static_cast<double>(((bound - from) / (to - from)).numerical_value_in(mp_units::one));
        if (axis_t < t) {
            t = axis_t;
            normal = wall;
        }
        crossed = true;
    };
    if (path->end.x < min_x) {
        consider(path->start.x, path->end.x, min_x, Vec3<double>{1.0, 0.0, 0.0});
    } else if (path->end.x > max_x) {
        consider(path->start.x, path->end.x, max_x, Vec3<double>{-1.0, 0.0, 0.0});
    }
    if (path->end.y < min_y) {
        consider(path->start.y, path->end.y, min_y, Vec3<double>{0.0, 1.0, 0.0});
    } else if (path->end.y > max_y) {
        consider(path->start.y, path->end.y, max_y, Vec3<double>{0.0, -1.0, 0.0});
    }
    if (!crossed) return;
    stopPath(std::clamp(t, 0.0, 1.0), PathStop{.normals = {normal}}, path, contacts);
    path->end.x = std::clamp(path->end.x, min_x, max_x);
    path->end.y = std::clamp(path->end.y, min_y, max_y);
}

// ISSUE 26-12-22-40 A solid just under or at the foot of a hill meets rounds wrongly
/// \brief How far the end of `path` lies below the ground a round of contact radius `radius` rolls
///   on, in mm; 0 when it does not.
/// \pre `start_contact.ground` is set: the round starts on it.
/// \detail The ground is the one of the column the path ends in, classified at the start's height.
///   When another face bears that column it can be the top of a region wall the path has not been
///   cut at yet, and a sweep raised to it would pass over whatever stands before the wall. Then the
///   ground is no higher than the start's ground plane continued to the path's end.
double groundRiseMm(GameMap const& map, VolumeContact const& start_contact, Length radius,
                    RoundPath const& path) {
    VolumeContact const end_contact = classifyVolumeContact(
        map, FootprintDisc{path.end.x, path.end.y, 0.0 * mm}, path.start.z, start_contact.face);
    if (!end_contact.ground.has_value()) return 0.0;
    Length ground = end_contact.ground->height_mm;
    if (end_contact.face != start_contact.face) {
        Vec3<double> const& up = start_contact.ground->normal;
        Vec3<Length> const run = path.end - path.start;
        Length const plane = start_contact.ground->height_mm - (run.x * up.x + run.y * up.y) / up.z;
        ground = std::min(ground, plane);
    }
    return std::max(0.0, (ground + radius - path.end.z).numerical_value_in(mm));
}

/// \brief Stops a round of contact radius `radius` at the first solid on `path` that it does not
///   touch at the start. A path that already stopped at its start is left as it is.
/// \detail The round is swept from its start plus `touched.lift`; the fraction found applies to the
///   path itself.
/// \param ground_rise_mm how far the swept motion's end is raised (groundRiseMm).
void stopAtSolid(SolidSet const& solids, Length radius, TouchedSolids const& touched,
                 double ground_rise_mm, RoundPath* path, TickContacts* contacts) {
    if (solids.empty()) return;
    Vec3<double> const motion = motionOf(*path);
    if (contacts->stop.has_value() && dot(motion, motion) == 0.0) return;
    MovingBody const body{.bottom_mm = inMillimetres(path->start) + touched.lift,
                          .motion_mm = motion + Vec3<double>{0.0, 0.0, ground_rise_mm},
                          .radius_mm = radius.numerical_value_in(mm)};
    std::optional<SolidHit> const hit = firstSolidHit(solids, body, touched.indices);
    if (!hit.has_value()) return;
    stopPath(hit->hit.t,
             PathStop{.normals = {hit->hit.normal},
                      .solid = static_cast<std::int32_t>(hit->solid_index)},
             path, contacts);
}

// ISSUE 26-12-22-38 A round can miss or meet the wrong region boundary
/// \brief Stops a round at the first region boundary its path runs into, else pushes it out of the
///   ones it touches at the path's end, as slides.
/// \detail The sweep is horizontal, over the path's whole height, so a crossing counts only when a
///   boundary at the round's own height there opposes the path; otherwise that region is left out
///   and the sweep runs again. So is a region touched at the start. A point (radius 0) is swept
///   with 1 mm sideways, so that a face has a horizontal normal.
void stopAtRegions(GameMap const& map, Length radius, RoundPath* path, TickContacts* contacts) {
    if (!mapHasRegionBoundaries(map)) return;
    Length const lateral_radius = std::max(radius, Length{1.0 * mm});
    auto const cylinder = [&](Vec3<Length> const& at, Length z_low, Length z_high) {
        return FootprintCylinder{.x_mm = at.x,
                                 .y_mm = at.y,
                                 .radius_mm = lateral_radius,
                                 .z_bottom_mm = z_low - radius,
                                 .z_top_mm = z_high + radius};
    };
    FootprintCylinder const start = cylinder(path->start, std::min(path->start.z, path->end.z),
                                             std::max(path->start.z, path->end.z));
    Vec3<double> const motion = motionOf(*path);
    std::vector<std::uint32_t> passed;
    while (true) {
        BoundarySweep const sweep = sweepBoundaries(map, start, path->end.x, path->end.y, passed);
        if (!sweep.hit) break;
        if (sweep.travel > 0.0) {
            Vec3<Length> const at = pointAt(*path, sweep.travel);
            std::vector<BoundaryPush> const pushes =
                boundaryPushOuts(map, cylinder(at, at.z, at.z));
            if (std::ranges::any_of(pushes, [&](BoundaryPush const& push) {
                    return dot(push.normal, motion) < 0.0;
                })) {
                PathStop stop;
                for (BoundaryPush const& push : pushes) stop.normals.push_back(push.normal);
                stopPath(sweep.travel, std::move(stop), path, contacts);
                for (BoundaryPush const& push : pushes) {
                    path->end = path->end + push.normal * push.penetration;
                }
                return;
            }
        }
        passed.push_back(sweep.region);
    }
    for (BoundaryPush const& push :
         boundaryPushOuts(map, cylinder(path->end, path->end.z, path->end.z))) {
        path->end = path->end + push.normal * push.penetration;
        contacts->lateral_slides.push_back(push.normal);
    }
}

/// \brief Stops a round where the void above its bearing face `start_contact.face` closes to less
///   than its diameter; one that does not fit at its start keeps its x and y, as a slide.
/// \detail A cavern converging shut is a wedge, and a wedge has no push-out: the rule
///   resolveBodyContacts applies to the capsule, read against the round's own height.
void stopAtPinch(GameMap const& map, VolumeContact const& start_contact, Length radius,
                 RoundPath* path, TickContacts* contacts) {
    if (!start_contact.face.has_value() || start_contact.face->origin != FaceOrigin::k_layer) {
        return;
    }
    auto const depth_at = [&](Vec3<Length> const& at) {
        return pinchDepth(map, start_contact.face->index, at.x, at.y, radius * 2.0,
                          path->start.z - radius);
    };
    PinchClip const clip = clipPinch(depth_at(path->start), depth_at(path->end));
    if (!clip.blocked) return;
    Vec3<double> const motion = motionOf(*path);
    double const lateral_mm = std::hypot(motion.x, motion.y);
    if (lateral_mm == 0.0) {
        contacts->pinched_at_rest = true;
        return;
    }
    Vec3<double> const normal{-motion.x / lateral_mm, -motion.y / lateral_mm, 0.0};
    if (clip.travel > 0.0) {
        stopPath(clip.travel, PathStop{.normals = {normal}}, path, contacts);
        return;
    }
    path->end.x = path->start.x;
    path->end.y = path->start.y;
    contacts->lateral_slides.push_back(normal);
}

// ISSUE 26-12-22-37 A fast round passes ground between two open end points
/// \brief Stops a round at the ceiling, then at the ground, of the column its path ends in, and
///   returns whether its centre is inside solid afterwards.
/// \detail The column is classified at the start's height and against the face that already bore
///   the round, so a fast round is judged by the gap it flew in and one carried over higher ground
///   is not read as under the slab above it. An airborne round that ends beyond a face stops where
///   its path crosses it (findGroundCrossing); its region and pinch slides belong to the longer
///   path and are dropped. A round within k_ground_epsilon_mm of the face at its start only has its
///   z clamped, as a slide: a crossing search would end its path at the start and freeze a rolling
///   round in place. So does one for which no crossing is found.
bool stopAtFaces(GameMap const& map, VolumeContact const& start_contact, Length radius,
                 RoundPath* path, TickContacts* contacts) {
    thread_local std::vector<SolidInterval> column;
    Vec3<Length> const column_at = path->end;
    VolumeContact const contact =
        classifyVolumeContact(map, FootprintDisc{column_at.x, column_at.y, 0.0 * mm}, path->start.z,
                              start_contact.face, &column);
    Length const reach = radius + k_ground_epsilon_mm * mm;
    bool const on_ceiling = start_contact.ceiling.has_value() &&
                            path->start.z >= start_contact.ceiling->height_mm - reach;
    bool const on_ground = start_contact.ground.has_value() &&
                           path->start.z <= start_contact.ground->height_mm + reach;
    auto const stop_at = [&](VolumePlane const& end_plane, bool is_ceiling, bool on_face) {
        std::optional<GroundCrossing> const crossing =
            on_face ? std::nullopt
                    : findGroundCrossing(map, path->start, path->end, start_contact.face, radius,
                                         is_ceiling);
        VolumePlane const plane = crossing.has_value() ? crossing->plane : end_plane;
        if (crossing.has_value()) {
            path->end = crossing->position;
            contacts->stop = PathStop{.normals = {plane.normal}};
            contacts->lateral_slides.clear();
            contacts->pinched_at_rest = false;
        } else {
            contacts->vertical_slides.push_back(plane.normal);
        }
        path->end.z = is_ceiling ? plane.height_mm - radius : plane.height_mm + radius;
    };
    if (contact.ceiling && path->end.z > contact.ceiling->height_mm - radius) {
        stop_at(*contact.ceiling, true, on_ceiling);
    }
    if (contact.ground && path->end.z < contact.ground->height_mm + radius) {
        stop_at(*contact.ground, false, on_ground);
    }
    bool const on_column = sameBits(path->end.x, column_at.x) && sameBits(path->end.y, column_at.y);
    Length const tolerance = k_ground_epsilon_mm * mm;
    return on_column ? insideSolid(column, path->end.z, tolerance)
                     : insideSolid(map, path->end.x, path->end.y, path->end.z, tolerance);
}

/// \brief stepProjectile's path rule: a tick whose map contacts moved the round farther than
///   `radius` + k_impact_off_path_mm off `swept` is resolved along `swept` instead.
/// \detail Drops the map contacts and the stop, keeps the solid slides, and sweeps the re-taken
///   path, lifted by `touched.lift`, against the solids the round does not touch at the start.
/// \param swept the path as the solids touched at the start left it, before any stop.
void retakeOffPath(GameMap const& map, SolidSet const& solids, Length radius,
                   TouchedSolids const& touched, RoundPath const& swept, RoundPath* path,
                   TickContacts* contacts) {
    if (!touchesMap(*contacts)) return;
    Vec3<double> const seg = motionOf(swept);
    Vec3<double> const off = inMillimetres(path->end - swept.start);
    double const seg_len_sq = dot(seg, seg);
    double const along = seg_len_sq > 0.0 ? std::clamp(dot(off, seg) / seg_len_sq, 0.0, 1.0) : 0.0;
    Vec3<double> const beside = off - seg * along;
    if (std::hypot(beside.x, beside.y, beside.z) <=
        radius.numerical_value_in(mm) + k_impact_off_path_mm) {
        return;
    }

    auto const solid_at = [&](double t) {
        Vec3<Length> const q = pointAt(swept, t);
        return insideSolid(map, q.x, q.y, q.z, 0.0 * mm);
    };
    if (insideSolid(map, swept.start.x, swept.start.y, swept.start.z, k_ground_epsilon_mm * mm) ||
        (seg_len_sq == 0.0 && solid_at(0.0))) {
        holdAtStart(path, contacts);
        return;
    }
    *path = swept;
    contacts->stop.reset();
    contacts->lateral_slides.clear();
    contacts->vertical_slides.clear();
    contacts->pinched_at_rest = false;

    double const seg_len = std::sqrt(seg_len_sq);
    double const step_mm = std::max(radius.numerical_value_in(mm), 10.0);
    int const steps = std::max(1, static_cast<int>(std::ceil(seg_len / step_mm)));
    double clear_t = 0.0;
    std::optional<double> solid_t;
    for (int i = 1; i <= steps && !solid_t; ++i) {
        double const t = static_cast<double>(i) / steps;
        if (solid_at(t)) {
            solid_t = t;
        } else {
            clear_t = t;
        }
    }
    if (solid_t.has_value()) {
        double hi = *solid_t;
        while ((hi - clear_t) * seg_len > 1.0) {
            double const mid = (clear_t + hi) / 2.0;
            if (solid_at(mid)) {
                hi = mid;
            } else {
                clear_t = mid;
            }
        }
        auto const stored_buried = [&](double t) {
            Vec3<Length> const q = toLengthVec(toExactLengthPoint(pointAt(swept, t)));
            return insideSolid(map, q.x, q.y, q.z, k_ground_epsilon_mm * mm);
        };
        while (clear_t > 0.0 && stored_buried(clear_t)) {
            clear_t = std::max(0.0, clear_t - 1.0 / seg_len);
        }
        stopPath(clear_t, PathStop{.normals = {seg * (-1.0 / seg_len)}}, path, contacts);
    }
    stopAtSolid(solids, radius, touched, 0.0, path, contacts);
}

// ISSUE 26-12-22-39 Rounds work their way between two close solids
/// \brief Pushes a round of contact radius `radius` out of the `touched` solids it penetrates at
///   the path's end, then keeps it between the ground and the ceiling of its column.
/// \detail A push from deeper than k_sweep_clearance_mm is a slide, a lesser one only corrects the
///   position. A depth within k_touch_noise_mm is no penetration: a centre on the surface has a
///   stand-in normal. When a push moved the round beyond a map face, its z is clamped to that
///   face, as a slide; if it then still overlaps a touched solid by more than
///   k_sweep_clearance_mm, the gap is too small for it and it stays at the path's start.
void leaveTouchedSolids(GameMap const& map, VolumeContact const& start_contact,
                        SolidSet const& solids, Length radius, std::span<std::size_t const> touched,
                        RoundPath* path, TickContacts* contacts) {
    bool pushed = false;
    for (std::size_t const i : touched) {
        for (SurfaceContact const& c :
             queryStructureContacts(solids.single(i), path->end, path->end, radius)) {
            double const depth_mm = c.penetration.numerical_value_in(mm);
            if (depth_mm <= k_touch_noise_mm) continue;
            path->end = path->end + c.normal * c.penetration;
            pushed = true;
            if (depth_mm > k_sweep_clearance_mm) addSolidSlide(i, c.normal, contacts);
        }
    }
    if (!pushed) return;

    VolumeContact const contact = classifyVolumeContact(
        map, FootprintDisc{path->end.x, path->end.y, 0.0 * mm}, path->start.z, start_contact.face);
    bool clamped = false;
    if (contact.ceiling && path->end.z > contact.ceiling->height_mm - radius) {
        path->end.z = contact.ceiling->height_mm - radius;
        contacts->vertical_slides.push_back(contact.ceiling->normal);
        clamped = true;
    }
    if (contact.ground && path->end.z < contact.ground->height_mm + radius) {
        path->end.z = contact.ground->height_mm + radius;
        contacts->vertical_slides.push_back(contact.ground->normal);
        clamped = true;
    }
    if (!clamped) return;
    bool const too_tight = std::ranges::any_of(touched, [&](std::size_t i) {
        return std::ranges::any_of(
            queryStructureContacts(solids.single(i), path->end, path->end, radius),
            [](SurfaceContact const& c) { return c.penetration > k_sweep_clearance_mm * mm; });
    });
    if (too_tight) path->end = path->start;
}

}  // namespace

ContactRule contactRule(ProjectileState const& p, TickPoint now) {
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(p.spawn.weapon);
    NanosecondI64 const age = now - p.spawn.spawn_timestamp;
    weapon::ImpactBehavior const behavior = projectileBehavior(p);
    ContactRule rule;
    switch (behavior) {
        case weapon::ImpactBehavior::k_bouncy: {
            bool const window_open = fuse == nullptr || age < fuse->bounce_window;
            rule.bounces = window_open;
            if (!window_open) rule.proximity_radius = fuse->proximity_radius;
            break;
        }
        case weapon::ImpactBehavior::k_sticky:
            rule.sticks = true;
            break;
        case weapon::ImpactBehavior::k_hover:
            rule.bounces = true;
            rule.hovers = true;
            break;
        case weapon::ImpactBehavior::k_landing:
            rule.bounces = true;
            rule.lands = true;
            break;
        default:
            break;
    }
    rule.hard_fuse_due = fuse != nullptr && fuse->hard_fuse > 0 * ns && age >= fuse->hard_fuse &&
                         p.live.motion == ProjectileMotion::k_free &&
                         p.live.armed_remaining_ns <= 0 * ns &&
                         behavior != weapon::ImpactBehavior::k_hover;
    rule.armed = fuse == nullptr || age >= fuse->arm_delay;
    if (!rule.armed) {
        rule.proximity_radius = 0.0 * mm;
        rule.hard_fuse_due = false;
        if (behavior == weapon::ImpactBehavior::k_bouncy) rule.bounces = true;
    }
    return rule;
}

bool triggersOnProjectileContact(ProjectileState const& p, TickPoint now) {
    return !contactRule(p, now).bounces;
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint) {
    return stepProjectile(prev, map, now, constraint, SolidSet{map});
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint, SolidSet solids,
                               std::span<RubberPatch const> rubber_patches) {
    NanosecondI64 const tick = k_physics_tick_ns * ns;
    bool const countdown_running = prev.live.armed_remaining_ns > 0 * ns;
    NanosecondI64 const counted_down =
        countdown_running ? std::max<NanosecondI64>(0 * ns, prev.live.armed_remaining_ns - tick)
                          : prev.live.armed_remaining_ns;
    if (prev.live.motion != ProjectileMotion::k_free) {
        ProjectileState out = prev;
        out.live.prev_position = prev.live.position;
        if (prev.live.motion != ProjectileMotion::k_attached)
            out.live.velocity = Vec3<ExactSpeed>{};
        out.scratch.stuck_this_tick = false;
        out.scratch.impact_solid = -1;
        out.scratch.rest_normal = Vec3<double>{};
        out.live.should_despawn = false;
        bool const rests_landed = prev.live.motion == ProjectileMotion::k_stuck &&
                                  projectileBehavior(prev) == weapon::ImpactBehavior::k_landing;
        if (prev.live.motion != ProjectileMotion::k_hover && !rests_landed) {
            out.live.armed_remaining_ns = counted_down;
            out.live.should_despawn = counted_down <= 0 * ns;
        }
        return out;
    }

    ContactRule const rule = contactRule(prev, now);
    weapon::ProjectileDescription const physics = weapon::describe(projectileBody(prev));
    bool const shockwave = projectileBody(prev) == weapon::ProjectileType::k_shockwave;
    Length const radius = shockwave ? Length{physics.radius * 0.0} : Length{physics.radius};
    Vec3<Length> new_pos;
    /// \brief The rubber reflection of `v` off `n` when the round, at the current `new_pos`, is on
    ///   an active rubber patch and fast enough to bounce; nullopt otherwise and for shockwave
    ///   parts.
    auto const rubber_response = [&](Vec3<Speed> const& v,
                                     Vec3<double> const& n) -> std::optional<Vec3<Speed>> {
        if (shockwave || rubber_patches.empty()) return std::nullopt;
        if (!touchesRubberPatch(rubber_patches, now, new_pos, new_pos, radius, n)) {
            return std::nullopt;
        }
        return rubberBounce(v, n);
    };
    auto const bounced = [&](Vec3<Speed> const& v, Vec3<double> const& n) {
        if (shockwave) {
            Speed const into = v.x * n.x + v.y * n.y + v.z * n.z;
            if (into >= 0.0 * mm / s) return v;
            return v - n * (into * 2.0);
        }
        if (std::optional<Vec3<Speed>> const rubber = rubber_response(v, n)) return *rubber;
        return resolveContactVelocity(v, n, physics.restitution);
    };

    Vec3<Length> const prev_pos = toLengthVec(prev.live.position);
    Vec3<Speed> const prev_v = prev.live.velocity;

    FlightPoint const flown = freeFlightStep(prev_pos, prev_v, physics);
    Vec3<Speed> new_v = flown.velocity;
    new_pos = flown.position;

    bool const walled_by_edge = projectileBehavior(prev) == weapon::ImpactBehavior::k_landing;
    if (!walled_by_edge && prev.live.left_map_at.has_value()) {
        return flownOutOfMap(prev, new_pos, new_v, constraint, *prev.live.left_map_at);
    }
    Length const half_width = map.width_m * 1000.0 / 2.0 * mm;
    Length const half_depth = map.depth_m * 1000.0 / 2.0 * mm;
    std::optional<double> const exit_t =
        walled_by_edge ? std::nullopt : mapExitFraction(prev_pos, new_pos, half_width, half_depth);
    Vec3<Length> const free_pos = new_pos;
    Vec3<Speed> const free_v = new_v;
    if (exit_t.has_value()) new_pos = prev_pos + (new_pos - prev_pos) * *exit_t;
    Vec3<Length> const crossing_pos = new_pos;

    bool const should_bounce = rule.bounces;
    RoundPath path{prev_pos, new_pos};
    TickContacts contacts;
    VolumeContact const start_contact =
        classifyVolumeContact(map, FootprintDisc{prev_pos.x, prev_pos.y, 0.0 * mm}, prev_pos.z);
    std::optional<double> ground_gap_mm;
    TouchedSolids touched;
    if (!solids.empty() && should_bounce) {
        if (start_contact.ground.has_value()) {
            double const gap_mm =
                (prev_pos.z - radius - start_contact.ground->height_mm).numerical_value_in(mm);
            if (std::abs(gap_mm) <= k_ground_epsilon_mm) ground_gap_mm = gap_mm;
        }
        touched = resolveTouchedSolids(solids, radius, ground_gap_mm, &path, &contacts);
    } else if (!solids.empty()) {
        stopAtStart(solids, radius, &path, &contacts);
    }
    RoundPath const swept = path;
    if (walled_by_edge) stopAtEdgeWalls(map, radius, &path, &contacts);
    double const ground_rise_mm =
        ground_gap_mm.has_value() ? groundRiseMm(map, start_contact, radius, path) : 0.0;
    stopAtSolid(solids, radius, touched, ground_rise_mm, &path, &contacts);
    stopAtRegions(map, radius, &path, &contacts);
    stopAtPinch(map, start_contact, radius, &path, &contacts);
    if (stopAtFaces(map, start_contact, radius, &path, &contacts)) holdAtStart(&path, &contacts);
    if (!prev.live.left_map_at.has_value()) {
        retakeOffPath(map, solids, radius, touched, swept, &path, &contacts);
    }
    if (!contacts.held) {
        leaveTouchedSolids(map, start_contact, solids, radius, touched.indices, &path, &contacts);
    }
    new_pos = path.end;

    bool const hit_something = touchesAnything(contacts);
    bool landed = false;
    Vec3<double> rest_normal{};
    Speed max_into_face_speed = 0.0 * mm / s;
    auto const answer = [&](Vec3<double> const& normal) {
        if (rule.lands && normal.z >= k_walk_support_cos &&
            !(should_bounce && rubber_response(new_v, normal))) {
            if (!landed || normal.z > rest_normal.z) rest_normal = normal;
            landed = true;
        }
        if (!should_bounce) return;
        Speed const into = -(new_v.x * normal.x + new_v.y * normal.y + new_v.z * normal.z);
        max_into_face_speed = std::max(max_into_face_speed, into);
        new_v = bounced(new_v, normal);
    };
    for (Vec3<double> const& normal : contacts.solid_slides) answer(normal);
    for (Vec3<double> const& normal : contacts.lateral_slides) answer(normal);
    for (Vec3<double> const& normal : contacts.vertical_slides) answer(normal);
    if (contacts.stop.has_value()) {
        for (Vec3<double> const& normal : contacts.stop->normals) answer(normal);
    }
    if (contacts.held) {
        landed = rule.lands;
        rest_normal = Vec3<double>{0.0, 0.0, 1.0};
        if (should_bounce) new_v = Vec3<Speed>{};
    }
    std::int32_t const impact_solid =
        contacts.stop.has_value() ? contacts.stop->solid : contacts.sliding_solid;

    if (exit_t.has_value()) {
        Length const held_x = new_pos.x - crossing_pos.x;
        Length const held_y = new_pos.y - crossing_pos.y;
        bool const reached_crossing = held_x * held_x + held_y * held_y <=
                                      (k_ground_epsilon_mm * mm) * (k_ground_epsilon_mm * mm);
        Length const out_x = free_pos.x - prev_pos.x;
        Length const out_y = free_pos.y - prev_pos.y;
        bool const still_outward = new_v.x * out_x + new_v.y * out_y > 0.0 * (mm * mm / s);
        if (!hit_something || (reached_crossing && still_outward)) {
            return flownOutOfMap(prev, free_pos, free_v, constraint, now);
        }
    }

    bool should_despawn =
        (hit_something && !should_bounce) || (countdown_running && counted_down <= 0 * ns);

    ProjectileMotion motion_out = prev.live.motion;
    bool landed_to_rest = false;
    NanosecondI64 armed_remaining_out = counted_down;
    if (rule.sticks && hit_something) {
        motion_out = ProjectileMotion::k_stuck;
        new_v = Vec3<Speed>{};
        if (!countdown_running) {
            weapon::Fuse const* const fuse = extension<weapon::Fuse>(prev.spawn.weapon);
            armed_remaining_out = fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
        }
        should_despawn = armed_remaining_out <= 0 * ns;
    } else if (rule.hovers && (magnitude(new_v).numerical_value_in(mm / s) <
                                   static_cast<double>(k_mine_settle_speed_mm_s) ||
                               now - prev.spawn.spawn_timestamp >= k_mine_settle_max_ns)) {
        should_despawn = false;
        motion_out = ProjectileMotion::k_hover;
        new_v = Vec3<Speed>{};
    } else if (landed) {
        landed_to_rest = true;
        should_despawn = false;
        motion_out = ProjectileMotion::k_stuck;
        new_v = Vec3<Speed>{};
        armed_remaining_out = 0 * ns;
    }

    if (rule.hard_fuse_due && motion_out == ProjectileMotion::k_free) should_despawn = true;

    // Clamped sessions keep projectiles on the playable plane; unclamped
    // (free-heading) rounds fly their true 3D trajectory.
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &new_pos, &new_v);

    if (dot(new_v, new_v) < k_zero_velocity_threshold * k_zero_velocity_threshold) {
        new_v = Vec3<Speed>{};
    }

    ProjectileState out;
    // The whole spawn record is immutable after spawn and must survive every tick's rebuild: a
    // dropped owner silently reads as the ego's id 0 (breaking the owner self-collision grace), a
    // dropped weapon resets the round's identity on its very first step.
    out.spawn = prev.spawn;
    out.live.prev_position = prev.live.position;
    out.live.position = toExactLengthPoint(new_pos);
    out.live.velocity = toExactSpeedVec(new_v);
    out.live.should_despawn = should_despawn;
    out.live.motion = motion_out;
    out.live.armed_remaining_ns = armed_remaining_out;
    out.live.attached_agent = prev.live.attached_agent;
    out.live.attach_offset = prev.live.attach_offset;
    out.live.shockwave_hits = prev.live.shockwave_hits;
    if (shockwave && hit_something && out.live.shockwave_hits.bounces < 255) {
        ++out.live.shockwave_hits.bounces;
    }
    out.scratch.impact_solid = impact_solid;
    out.scratch.stuck_this_tick = motion_out == ProjectileMotion::k_stuck && !countdown_running;
    out.scratch.rest_normal = landed_to_rest ? rest_normal : Vec3<double>{};
    out.scratch.bounced_this_tick =
        !shockwave && should_bounce && !should_despawn && motion_out == ProjectileMotion::k_free &&
        max_into_face_speed >= static_cast<double>(k_bounce_event_min_speed_mm_s) * mm / s;
    return out;
}

void carryAttachedProjectiles(std::vector<PlayerState> const& agents,
                              std::vector<ProjectileState>* projectiles) {
    for (ProjectileState& p : *projectiles) {
        if (p.live.motion != ProjectileMotion::k_attached) continue;
        auto const carrier = std::ranges::find_if(agents, [&](PlayerState const& agent) {
            return agent.spawn.agent_id == p.live.attached_agent;
        });
        bool const rides = carrier != agents.end() && carrier->live.vitals.armor > 0 &&
                           carrier->live.vitals.spawn_hold_remaining_ns == 0 * ns;
        if (rides) {
            p.live.prev_position = p.live.position;
            p.live.position = carrier->live.body.position + p.live.attach_offset;
            p.live.velocity = carrier->live.body.velocity;
        } else {
            p.live.motion = ProjectileMotion::k_free;
            p.live.attached_agent = 0;
            p.live.attach_offset = Vec3<ExactLength>{};
        }
    }
}

bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now) {
    if (projectile_state.live.left_map_at.has_value() &&
        now - *projectile_state.live.left_map_at >= k_out_of_map_fade) {
        return true;
    }
    if (projectile_state.live.motion != ProjectileMotion::k_free) return false;
    if (projectile_state.live.armed_remaining_ns > 0 * ns) return false;
    NanosecondI64 const lifetime = weapon::describe(projectile_state.spawn.weapon).lifetime;
    if (lifetime == weapon::k_infinite_lifetime) return false;  // stays until removed (a mine)
    return now - projectile_state.spawn.spawn_timestamp >= lifetime;
}

void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out, bool friendly_fire,
                                 std::vector<AttachEvent>* attach_out,
                                 std::span<FlagState const> flags,
                                 std::vector<BucklerBlockEvent>* block_out) {
    std::size_t const count = projectiles->size();
    std::vector<Vec3<Length>> prev_positions(count);
    std::vector<Vec3<Length>> positions(count);
    std::vector<Vec3<Speed>> velocities(count);
    std::vector<weapon::ProjectileDescription> properties(count);
    std::vector<bool> should_despawn(count);
    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].scratch.struck_agent.reset();
        ProjectileState const& p = (*projectiles)[i];
        positions[i] = toLengthVec(p.live.position);
        velocities[i] = p.live.velocity;
        prev_positions[i] = toLengthVec(p.live.prev_position);
        properties[i] = weapon::describe(projectileBody(p));
        // a round's mass is its weapon's
        properties[i].mass = weapon::roundMass(p.spawn.weapon);
        // Carries forward stepProjectile's own despawn decision (e.g. a
        // grenade's hard fuse already firing this tick) -- a projectile
        // already marked for removal doesn't get a second chance to
        // bounce off an agent or another projectile below.
        should_despawn[i] = p.live.should_despawn;
    }

    // Every agent (ego at index 0, then the bots) is a projectile target.
    // An agent is far heavier than any projectile, so it absorbs only a
    // small velocity change and none of the positional correction when a
    // bouncing ball hits it -- pushing the ball out fully is visually
    // indistinguishable from a mass-weighted split at this ratio, and avoids
    // nudging the agent off the slice/ground constraints step() maintains.
    // Non-bouncing weapon kinds despawn or stick on contact and push the agent by their
    // directImpactImpulse instead of bouncing. Each agent's
    // own swept capsule (prev_position -> position, both set by step() this
    // tick) is checked, so a fast agent walking into a shot is caught too.
    //
    // Precompute every agent's collision geometry up front, then iterate
    // projectile-outer / agent-inner and resolve each projectile against the
    // NEAREST agent it hits (smallest hit_t along its own trajectory) rather
    // than the first by vector index. A fast round can sweep through a near
    // capsule *and* a farther one in a single tick; picking by vector index
    // let it "hit the capsule behind" the nearer one whenever the far agent
    // happened to sit earlier in the (randomly ordered) agents vector.
    std::size_t const agent_count = agents->size();
    std::vector<Capsule> agent_volumes(agent_count);
    std::vector<KilogramF64> agent_masses(agent_count);
    std::vector<Length> agent_radii(agent_count);
    std::vector<Vec3<Length>> capsule_bottom_prev(agent_count);
    std::vector<Vec3<Length>> capsule_top_prev(agent_count);
    std::vector<Vec3<Length>> capsule_bottom_now(agent_count);
    std::vector<Vec3<Length>> capsule_top_now(agent_count);
    std::vector<Vec3<Speed>> agent_velocities(agent_count);
    std::vector<bool> dome_up(agent_count);
    std::vector<Vec3<Length>> dome_centre_prev(agent_count);
    std::vector<Vec3<Length>> dome_centre_now(agent_count);
    std::vector<Length> dome_radii(agent_count);
    std::vector<Vec3<double>> dome_poles(agent_count);
    // Each agent's swept capsule box: a round whose own swept box (grown by k_sweep_box_pad_mm)
    // misses it cannot touch the capsule at any sample (aabbsMeet), so its sweep is skipped.
    std::vector<Aabb> capsule_boxes(agent_count);
    for (std::size_t a = 0; a < agent_count; ++a) {
        PlayerState const& agent = (*agents)[a];
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        agent_volumes[a] = volume;
        agent_masses[a] = suit::describe(agent.spawn.suit_type).mass;
        agent_radii[a] = volume.radius_mm;
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        capsuleAxisEndpoints(toLengthVec(agent.live.body.prev_position) + center_offset, volume,
                             capsule_bottom_prev[a], capsule_top_prev[a]);
        capsuleAxisEndpoints(toLengthVec(agent.live.body.position) + center_offset, volume,
                             capsule_bottom_now[a], capsule_top_now[a]);
        agent_velocities[a] = agent.live.body.velocity;
        dome_up[a] = bucklerBlocking(agent, now);
        dome_centre_prev[a] = toLengthVec(agent.live.body.prev_position) + center_offset;
        dome_centre_now[a] = toLengthVec(agent.live.body.position) + center_offset;
        dome_radii[a] = bucklerDomeRadius(agent.spawn.suit_type);
        dome_poles[a] = aimDirFromViewAngles(agent);
        capsule_boxes[a] =
            sweptCapsuleAabb(capsule_bottom_prev[a], capsule_bottom_now[a], capsule_top_prev[a],
                             capsule_top_now[a], agent_radii[a]);
    }

    for (std::size_t i = 0; i < count; ++i) {
        ProjectileState const& projectile = (*projectiles)[i];
        if (projectileBehavior(projectile) == weapon::ImpactBehavior::k_landing) continue;
        if (projectileBody(projectile) == weapon::ProjectileType::k_shockwave) continue;
        bool const left_this_tick =
            projectile.live.left_map_at.has_value() && *projectile.live.left_map_at == now;
        if (projectile.live.left_map_at.has_value() && !left_this_tick) continue;
        bool const fresh_stick = projectile.live.motion == ProjectileMotion::k_stuck &&
                                 projectile.scratch.stuck_this_tick;
        if (projectile.live.motion != ProjectileMotion::k_free && !fresh_stick) continue;
        Vec3<Speed> const flight_velocity =
            fresh_stick ? (positions[i] - prev_positions[i]) / k_physics_tick : velocities[i];
        weapon::ProjectileType const kind = projectileBody(projectile);
        NanosecondI64 const age = now - projectile.spawn.spawn_timestamp;

        // Proximity detonation: order-independent (close to ANY agent, owner included,
        // detonates it), so it doesn't need the nearest-hit logic the direct pass below does.
        // Only a bouncy fused round past its bounce window has a radius (contactRule) -- a fresh
        // one spawns within the spawn-clearance margin of its firer, so checking from spawn would
        // detonate every one on its first tick. Skipped once should_despawn[i] is already true
        // (stepProjectile's own contact or fuse this tick); the direct hit sweep just below still
        // runs for it.
        ContactRule const rule = contactRule(projectile, now);
        if (!should_despawn[i] && !fresh_stick && !left_this_tick) {
            MilliMeterF64 const proximity_radius_mm = rule.proximity_radius;
            if (proximity_radius_mm > 0.0 * mm) {
                bool detonated = false;
                Aabb const proximity_box = sweptSphereAabb(
                    prev_positions[i], positions[i], proximity_radius_mm + k_sweep_box_pad_mm * mm);
                for (std::size_t a = 0; a < agent_count && !detonated; ++a) {
                    if (!aabbsMeet(proximity_box, capsule_boxes[a])) continue;
                    Vec3<double> proximity_normal{};
                    Length proximity_penetration{};
                    double proximity_hit_t = 0.0;
                    detonated = sweptSphereCapsuleOverlap(
                        prev_positions[i], positions[i], 0.0 * mm, capsule_bottom_prev[a],
                        capsule_bottom_now[a], capsule_top_prev[a], capsule_top_now[a],
                        agent_radii[a] + proximity_radius_mm, &proximity_hit_t, &proximity_normal,
                        &proximity_penetration);
                }
                if (detonated) {
                    should_despawn[i] = true;
                    continue;
                }
            }
        }
        bool const came_loose =
            !fresh_stick && rule.sticks && projectile.live.armed_remaining_ns > 0 * ns;
        if (came_loose) continue;

        // Direct hit: scan every agent, keep the one this projectile's swept
        // sphere touches earliest (smallest hit_t), and resolve against only
        // that nearest agent. Ties (equal hit_t) resolve to the lower vector
        // index -- deterministic, and irrelevant in practice for two agents at
        // literally the same distance. A blocking buckler's dome cap is a second surface of
        // its wielder; it wins a tie with a capsule.
        std::size_t best_agent = agent_count;
        double best_hit_t = 0.0;
        Vec3<double> best_normal{};
        Length best_penetration{};
        bool best_is_dome = false;
        Aabb const round_box = sweptSphereAabb(prev_positions[i], positions[i],
                                               properties[i].radius + k_sweep_box_pad_mm * mm);
        for (std::size_t a = 0; a < agent_count; ++a) {
            // Owner self-collision grace: a freshly-fired projectile ignores
            // the agent that fired it (owner == agent_id) for the first
            // k_owner_collision_grace -- it passes through (not even counted as
            // a candidate hit here). EVERY OTHER agent's capsule is hit
            // immediately (no grace). test_ball isn't weapon-fired (no owner)
            // so it's exempt and always resolves.
            bool const is_owner = (*projectiles)[i].spawn.owner == (*agents)[a].spawn.agent_id;
            if (kind != weapon::ProjectileType::k_ball && is_owner &&
                age < k_owner_collision_grace) {
                continue;
            }
            Vec3<double> normal{};
            Length penetration{};
            double hit_t = 0.0;
            if (aabbsMeet(round_box, capsule_boxes[a]) &&
                sweptSphereCapsuleOverlap(prev_positions[i], positions[i], properties[i].radius,
                                          capsule_bottom_prev[a], capsule_bottom_now[a],
                                          capsule_top_prev[a], capsule_top_now[a], agent_radii[a],
                                          &hit_t, &normal, &penetration) &&
                (best_agent == agent_count || hit_t < best_hit_t)) {
                best_agent = a;
                best_hit_t = hit_t;
                best_normal = normal;
                best_penetration = penetration;
                best_is_dome = false;
            }
            if (!dome_up[a]) continue;
            std::optional<DomeEntry> const dome = sweptSphereDomeEntry(
                prev_positions[i], positions[i], properties[i].radius, dome_centre_prev[a],
                dome_centre_now[a], dome_radii[a], dome_poles[a]);
            if (dome.has_value() && (best_agent == agent_count || dome->t < best_hit_t ||
                                     (dome->t == best_hit_t && !best_is_dome))) {
                best_agent = a;
                best_hit_t = dome->t;
                best_normal = dome->normal;
                best_penetration = 0.0 * mm;
                best_is_dome = true;
            }
        }
        if (best_agent == agent_count) continue;
        (*projectiles)[i].live.left_map_at.reset();

        PlayerState& agent = (*agents)[best_agent];
        // Stop the ball where it actually first touched the agent this tick,
        // not at its original end-of-tick position -- a fast ball can have
        // already swept through and past the agent by then, so resolving
        // against the end position alone would leave it clipped through (or
        // back outside) the wrong side.
        positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * best_hit_t;
        Vec3<Speed> const impact_velocity = flight_velocity - agent_velocities[best_agent];
        weapon::PayloadType const grenade_payload = projectilePayload((*projectiles)[i]);
        bool const is_shock_grenade = grenade_payload == weapon::PayloadType::k_shock;
        bool const bounces = alwaysBouncesOffAgents((*projectiles)[i].spawn.weapon) || !rule.armed;
        weapon::WeaponType const round_weapon = (*projectiles)[i].spawn.weapon;
        KilogramF64 const agent_mass = agent_masses[best_agent];
        Speed const closing_speed{-dot(best_normal, impact_velocity)};
        std::int32_t direct_hit_damage = 0;
        if (bounces) {
            resolveBodyCollision(&velocities[i], properties[i].mass, &agent_velocities[best_agent],
                                 agent_mass, best_normal, properties[i].restitution);
            positions[i] = positions[i] + best_normal * best_penetration;
            direct_hit_damage = bounceContactHitpoints(round_weapon, agent_mass, closing_speed);
        } else {
            double const delta_v_m_s =
                (directImpactImpulse(round_weapon, agent_mass, closing_speed) / agent_mass)
                    .numerical_value_in(m / s);
            agent_velocities[best_agent] =
                agent_velocities[best_agent] - Vec3<Speed>{best_normal * (delta_v_m_s * m / s)};
            direct_hit_damage = directImpactHitpoints(round_weapon, agent_mass, closing_speed);
        }
        if (is_shock_grenade) {
            direct_hit_damage += shockHitpoints(agent.live.vitals.energy, 1.0);
        }
        std::uint64_t const owner = (*projectiles)[i].spawn.owner;
        if (damageLands(owner, (*projectiles)[i].spawn.owner_team, agent, friendly_fire)) {
            if (is_shock_grenade) {
                agent.live.vitals.overcharge_remaining_ns =
                    std::max(agent.live.vitals.overcharge_remaining_ns, k_overcharge_ns);
            }
            std::int32_t const shield_before = agent.live.vitals.shield;
            Vec3<double> const toward_shooter_mm =
                best_is_dome ? best_normal * 1000.0
                             : Vec3<double>{-impact_velocity.x.numerical_value_in(mm / s),
                                            -impact_velocity.y.numerical_value_in(mm / s),
                                            -impact_velocity.z.numerical_value_in(mm / s)};
            FrontalDamage const frontal =
                applyFrontalDamage(agent, direct_hit_damage, toward_shooter_mm, now);
            std::int32_t const removed = frontal.removed;
            if (block_out != nullptr && frontal.absorbed > 0) {
                Vec3<double> const centre = bucklerCentreMm(agent);
                block_out->push_back(BucklerBlockEvent{
                    owner, agent.spawn.agent_id, frontal.absorbed,
                    Vec3Point<ExactLength>{std::llround(centre.x) * mm, std::llround(centre.y) * mm,
                                           std::llround(centre.z) * mm},
                    (*projectiles)[i].spawn.weapon, frontal.dropped});
            }
            bool const shield_blocked = agent.live.vitals.shield < shield_before;
            // A direct grenade hit on someone OTHER than the shooter, not currently spawn-held
            // (invulnerable, materialising), forces a carried flag out of their arm -- k_conc for
            // a kinetic payload, k_in_place for shock; see FlagDropKind's own doc and
            // physics/flag_step.hpp's applyForcedFlagDrops. Computed regardless of `removed`: a
            // zero-energy shock target still has its flag dropped (shockHitpoints(0, 1.0) == 0,
            // but a direct hit on a carrier drops the flag in place
            // and carries no energy floor). A forced flag drop is
            // exclusive to a THROWN grenade (the arm's own throw, weapon::isArmThrowable(weapon))
            // -- a fired kinetic round (the thumper, any grenade launcher) never forces a drop,
            // only the thrown kinetic/shock grenades still do.
            FlagDropKind flag_drop = FlagDropKind::k_none;
            if (owner != agent.spawn.agent_id &&
                agent.live.vitals.spawn_hold_remaining_ns <= 0 * ns &&
                weapon::isArmThrowable((*projectiles)[i].spawn.weapon)) {
                if (grenade_payload == weapon::PayloadType::k_impulse) {
                    flag_drop = FlagDropKind::k_conc;
                } else if (grenade_payload == weapon::PayloadType::k_shock) {
                    flag_drop = FlagDropKind::k_in_place;
                }
            }
            // The event itself still needs EITHER real damage OR a forced drop to be worth
            // recording -- a landing hit that does neither (a slow hit whose demand rounds to 0)
            // stays unreported.
            if (damage_out != nullptr && (removed > 0 || flag_drop != FlagDropKind::k_none)) {
                damage_out->push_back(DamageEvent{
                    owner, agent.spawn.agent_id, removed, toExactLengthPoint(positions[i]),
                    toExactSpeedVec(flight_velocity), DamageSource::k_projectile,
                    (*projectiles)[i].spawn.weapon, flag_drop,
                    removed > 0 &&
                        isMidairHit(HitDelivery::k_direct, (*projectiles)[i].spawn.weapon, owner,
                                    (*projectiles)[i].spawn.owner_team, agent),
                    shield_blocked,
                    removed > 0 ? damageYawToward(Vec3<double>{
                                      -flight_velocity.x.numerical_value_in(mm / s),
                                      -flight_velocity.y.numerical_value_in(mm / s), 0.0})
                                : std::nullopt,
                    (*projectiles)[i].spawn.id});
            }
        }
        if (bounces) continue;
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(projectile.spawn.weapon);
        NanosecondI64 const attach_fuse =
            fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
        if (!rule.sticks || attach_fuse <= 0 * ns) {
            (*projectiles)[i].scratch.struck_agent = agent.spawn.agent_id;
            should_despawn[i] = true;
            continue;
        }
        Vec3Point<ExactLength> const hit_point = toExactLengthPoint(positions[i]);
        Vec3<ExactLength> const offset = hit_point - agent.live.body.position;
        std::uint64_t const projectile_id = projectile.spawn.id;
        ProjectileState& attached = (*projectiles)[i];
        attached.live.motion = ProjectileMotion::k_attached;
        attached.scratch.stuck_this_tick = false;
        attached.live.attached_agent = agent.spawn.agent_id;
        attached.live.attach_offset = offset;
        attached.live.armed_remaining_ns = attach_fuse;
        positions[i] = toLengthVec(hit_point);
        velocities[i] = agent_velocities[best_agent];
        if (attach_out != nullptr) {
            attach_out->push_back(
                AttachEvent{now, owner, projectile_id, agent.spawn.agent_id, offset});
        }
    }

    for (std::size_t a = 0; a < agent_count; ++a) {
        (*agents)[a].live.body.velocity = toExactSpeedVec(agent_velocities[a]);
    }

    // Ball vs ball: each pair looks up its own radius/round mass/restitution
    // independently (rather than a single shared value), since the vector can
    // hold a live mix of every weapon::ProjectileType at once. Combined restitution is
    // the lesser of the two (the less bouncy material dominates the contact); a
    // despawning projectile is skipped here too, same as the ball-vs-agent loop.
    //
    // Broad phase first: only pairs whose swept AABBs overlap can possibly hit,
    // and they come back in ascending (i, j) order -- so this resolves
    // identically to a brute-force i<j double loop, just without its O(n^2)
    // scan (see collision.hpp's sweptAabbOverlapPairs).
    std::vector<bool> is_flag(count);
    std::vector<Aabb> boxes(count);
    for (std::size_t i = 0; i < count; ++i) {
        is_flag[i] = isFlagRound((*projectiles)[i]);
        boxes[i] = is_flag[i]
                       ? flagVolumeSweptAabb(flagRoundBase(prev_positions[i], properties[i].radius),
                                             flagRoundBase(positions[i], properties[i].radius))
                       : sweptSphereAabb(prev_positions[i], positions[i], properties[i].radius);
    }
    for (auto const& [i, j] : sweptAabbOverlapPairs(boxes)) {
        if (should_despawn[i] || should_despawn[j]) continue;
        if (projectileBody((*projectiles)[i]) == weapon::ProjectileType::k_shockwave ||
            projectileBody((*projectiles)[j]) == weapon::ProjectileType::k_shockwave) {
            continue;
        }
        if ((*projectiles)[i].live.left_map_at.has_value() ||
            (*projectiles)[j].live.left_map_at.has_value()) {
            continue;
        }
        if (isSmall(projectileBody((*projectiles)[i])) &&
            isSmall(projectileBody((*projectiles)[j]))) {
            continue;
        }
        if (is_flag[i] && is_flag[j]) continue;
        bool const has_flag = is_flag[i] || is_flag[j];
        Vec3<double> normal{};
        Length penetration{};
        double hit_t = 0.0;
        bool hit = false;
        if (has_flag) {
            std::size_t const flag = is_flag[i] ? i : j;
            std::size_t const other = is_flag[i] ? j : i;
            std::optional<FlagContact> const contact = sweptSphereFlagHit(
                prev_positions[other], positions[other], properties[other].radius,
                flagRoundBase(prev_positions[flag], properties[flag].radius),
                flagRoundBase(positions[flag], properties[flag].radius));
            if (contact.has_value()) {
                hit = true;
                hit_t = contact->hit_t;
                normal = flag == j ? contact->normal : contact->normal * -1.0;
            }
        } else {
            hit = sweptSphereSphereOverlap(prev_positions[i], positions[i], properties[i].radius,
                                           prev_positions[j], positions[j], properties[j].radius,
                                           &hit_t, &normal, &penetration);
        }
        if (hit) {
            // A bullet (isSmall) striking an explosive projectile detonates it: both despawn at
            // the hit point (the explosion pass then spawns the blast, world_step.cpp), no
            // velocity exchange -- this is a general rule (a hand chaingun round gets it too, not
            // just the protector's rounds). Exactly one of the pair must be small; two smalls
            // never reach here (skipped above).
            bool const i_small = isSmall(projectileBody((*projectiles)[i]));
            bool const j_small = isSmall(projectileBody((*projectiles)[j]));
            bool const i_explosive =
                hasExtension<weapon::Explosion>((*projectiles)[i].spawn.weapon);
            bool const j_explosive =
                hasExtension<weapon::Explosion>((*projectiles)[j].spawn.weapon);
            if ((i_small && j_explosive) || (j_small && i_explosive)) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
                should_despawn[i] = true;
                should_despawn[j] = true;
                continue;
            }
            auto const exchanges_momentum = [](ProjectileState const& p) {
                return p.live.motion == ProjectileMotion::k_free &&
                       p.live.armed_remaining_ns <= 0 * ns;
            };
            if (!exchanges_momentum((*projectiles)[i]) || !exchanges_momentum((*projectiles)[j])) {
                continue;
            }
            Vec3<double> const up{0.0, 0.0, 1.0};
            if (dot(normal, normal) <= 0.0) normal = up;
            bool const i_triggers = triggersOnProjectileContact((*projectiles)[i], now);
            bool const j_triggers = triggersOnProjectileContact((*projectiles)[j], now);
            if (i_triggers) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                should_despawn[i] = true;
            }
            if (j_triggers) {
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
                should_despawn[j] = true;
            }
            if (i_triggers && j_triggers) continue;
            Vec3<Speed> const before_i = velocities[i];
            Vec3<Speed> const before_j = velocities[j];
            if (i_triggers || j_triggers) {
                Vec3<Speed> velocity_i = velocities[i];
                Vec3<Speed> velocity_j = velocities[j];
                resolveBodyCollision(&velocity_i, properties[i].mass, &velocity_j,
                                     properties[j].mass, normal, 0.0);
                if (i_triggers) {
                    velocities[j] =
                        is_flag[j] ? scaledFlagVelocity(before_j, velocity_j) : velocity_j;
                } else {
                    velocities[i] =
                        is_flag[i] ? scaledFlagVelocity(before_i, velocity_i) : velocity_i;
                }
                continue;
            }
            double const combined_restitution =
                has_flag ? properties[is_flag[i] ? j : i].restitution
                         : std::min(properties[i].restitution, properties[j].restitution);
            resolveBodyCollision(&velocities[i], properties[i].mass, &velocities[j],
                                 properties[j].mass, normal, combined_restitution);
            if (is_flag[i]) velocities[i] = scaledFlagVelocity(before_i, velocities[i]);
            if (is_flag[j]) velocities[j] = scaledFlagVelocity(before_j, velocities[j]);
            if (hit_t > 0.0) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
            }
            if (has_flag) continue;
            Vec3<Length> const offset = positions[i] - positions[j];
            Length const distance = magnitude(offset);
            Length const overlap = properties[i].radius + properties[j].radius - distance;
            if (overlap > 0.0 * mm) {
                Vec3<double> const push_normal = distance < 1e-6 * mm ? up : normalized(offset);
                positions[i] = positions[i] + push_normal * (overlap * 0.5);
                positions[j] = positions[j] - push_normal * (overlap * 0.5);
            }
        }
    }

    for (std::size_t i = 0; i < count && !flags.empty(); ++i) {
        ProjectileState const& round = (*projectiles)[i];
        if (round.live.motion != ProjectileMotion::k_free || should_despawn[i] || is_flag[i] ||
            round.live.armed_remaining_ns > 0 * ns || round.live.left_map_at.has_value() ||
            projectileBody(round) == weapon::ProjectileType::k_shockwave) {
            continue;
        }
        std::optional<FlagContact> earliest;
        for (FlagState const& flag : flags) {
            if (flag.live.phase != FlagPhase::k_dropped) continue;
            Vec3<Length> const base = toLengthVec(flag.live.position);
            std::optional<FlagContact> const contact = sweptSphereFlagHit(
                prev_positions[i], positions[i], properties[i].radius, base, base);
            if (contact.has_value() &&
                (!earliest.has_value() || contact->hit_t < earliest->hit_t)) {
                earliest = contact;
            }
        }
        if (!earliest.has_value()) continue;
        Vec3<Length> const contact_position =
            prev_positions[i] + (positions[i] - prev_positions[i]) * earliest->hit_t;
        if (triggersOnProjectileContact(round, now)) {
            positions[i] = contact_position;
            should_despawn[i] = true;
            continue;
        }
        Speed const into = dot(earliest->normal, velocities[i]);
        if (into >= 0.0 * (mm / s)) continue;
        positions[i] = contact_position;
        velocities[i] =
            velocities[i] - earliest->normal * (into * (1.0 + properties[i].restitution));
    }

    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].live.position = toExactLengthPoint(positions[i]);
        (*projectiles)[i].live.velocity = toExactSpeedVec(velocities[i]);
        (*projectiles)[i].live.should_despawn = should_despawn[i];
    }
}

namespace {

/// \brief The projectile `basis` launches for `weapon` along `target_direction`: position =
///   `basis.origin`, velocity = `basis.shooter_velocity` + `launch_speed` along `target_direction`
///   rotated by `pellet_mix`, `spawn_timestamp` = `spawn_tick`.
/// \detail `pellet_mix` (weapon_table.hpp's `pelletMix`) turns the direction to
///   `normalize(f + right_mix * right + up_mix * up)` with `f = target_direction`, right =
///   normalize(f x world_up) and up = right x f; for a near-vertical `f` (|f.z| > 0.999) right =
///   world +x and up = world +y. A {0, 0} mix (every pellet of a single-pellet weapon, the
///   shotgun's and the boom blaster's centre) leaves `f` unchanged.
ProjectileState projectileFromBasis(LaunchBasis const& basis, Vec3<double> const& target_direction,
                                    double launch_speed_mm_per_second,
                                    ShotgunPelletMix const& pellet_mix, weapon::WeaponType weapon,
                                    TickPoint spawn_tick) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    bool const near_vertical = std::abs(target_direction.z) > 0.999;
    Vec3<double> const right =
        near_vertical ? Vec3<double>{1.0, 0.0, 0.0} : normalized(cross(target_direction, world_up));
    Vec3<double> const up =
        near_vertical ? Vec3<double>{0.0, 1.0, 0.0} : cross(right, target_direction);
    Vec3<double> const direction =
        (pellet_mix.right_mix == 0.0 && pellet_mix.up_mix == 0.0)
            ? target_direction
            : normalized(Vec3<double>{
                  target_direction.x + right.x * pellet_mix.right_mix + up.x * pellet_mix.up_mix,
                  target_direction.y + right.y * pellet_mix.right_mix + up.y * pellet_mix.up_mix,
                  target_direction.z + right.z * pellet_mix.right_mix + up.z * pellet_mix.up_mix});

    Vec3<Speed> const launch_velocity =
        Vec3<Speed>{basis.shooter_velocity} + direction * (launch_speed_mm_per_second * mm / s);

    ProjectileState out;
    out.spawn.spawn_timestamp = spawn_tick;
    out.live.position = basis.origin;
    out.live.prev_position = out.live.position;
    out.live.velocity = toExactSpeedVec(launch_velocity);
    out.spawn.origin = basis.origin;
    out.spawn.weapon = weapon;
    return out;
}

/// \brief The basis a spawn of `state` toward `aim_target` leaves from `origin`: the author's
///   velocity and view, `origin` rounded to mm.
LaunchBasis basisAt(PlayerState const& state, Vec3<Length> const& origin,
                    Vec3Point<ExactLength> aim_target) {
    LaunchBasis basis;
    basis.origin = toExactLengthPoint(origin);
    basis.aim_target = aim_target;
    basis.shooter_velocity = state.live.body.velocity;
    basis.yaw = state.live.look.view_yaw;
    basis.pitch = state.live.look.view_pitch;
    return basis;
}

}  // namespace

LaunchBasis fireLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                            std::uint64_t first_projectile_id, std::optional<Slice> const& clamp) {
    WeaponAim const aim =
        weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp);
    return basisAt(author, muzzlePoint(author, aim, first_projectile_id & 0xFFFF'FFFFULL),
                   aim_target);
}

LaunchBasis throwLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                             std::optional<Slice> const& clamp) {
    WeaponAim const aim =
        weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp);
    return basisAt(author, throwOrigin(author, aim.frame), aim_target);
}

ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                               std::size_t pellet_index, std::optional<Slice> const& clamp) {
    bool const thrown = action.kind == ActionKind::k_arm_throw;
    weapon::WeaponType const weapon =
        thrown ? author.spawn.arm_weapon : author.spawn.loadout.weapons[action.slot];
    ShotgunPelletMix const mix = pelletMix(weapon, pellet_index);
    WeaponAim const aim = weaponAim(
        author, toLength(action.basis.aim_target),
        aimDirFromYawPitch(yawFromQuantum(action.basis.yaw), pitchFromQuantum(action.basis.pitch)),
        clamp);
    Vec3<double> const direction = roundDirection(toLength(action.basis.origin), aim);
    ProjectileState out = projectileFromBasis(
        action.basis, direction, launchSpeedMmPerSecond(weapon), mix, weapon, action.tick);
    out.spawn.id = action.first_projectile_id + pellet_index;
    out.spawn.owner = author.spawn.agent_id;
    out.spawn.owner_team = author.spawn.team_id;
    return out;
}

ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     TickPoint spawn_tick, std::size_t pellet_index) {
    PlayerState author = state;
    author.live.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    AgentAction action;
    action.kind = ActionKind::k_fire;
    action.tick = spawn_tick;
    action.slot = author.live.slots.current;
    action.first_projectile_id = (author.spawn.agent_id << 32) | author.live.projectiles_spawned;
    action.basis = fireLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target),
                                   action.first_projectile_id);
    return spawnFromBasis(author, action, pellet_index);
}

ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      TickPoint spawn_tick) {
    PlayerState author = state;
    author.live.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    AgentAction action;
    action.kind = ActionKind::k_arm_throw;
    action.tick = spawn_tick;
    action.first_projectile_id = (author.spawn.agent_id << 32) | author.live.projectiles_spawned;
    action.basis = throwLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target));
    return spawnFromBasis(author, action, 0);
}

}  // namespace unbound
