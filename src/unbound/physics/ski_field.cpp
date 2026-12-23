/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ski_field.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/floor_under.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief One ski field candidate surface with its tie-break keys.
struct SkiCandidate {
    SkiSurface surface;
    /// \brief The distance before the floor at 0, negative inside the surface.
    Length distance{};
    std::size_t index = 0;
};

/// \brief Whether `a` beats `b` under skiSurface's order: less distance before the floor at 0, then
///   greater `dot(normal, up)`, then the lower kind, then the lower index.
bool beats(SkiCandidate const& a, SkiCandidate const& b, Vec3<double> const& up) {
    if (a.distance != b.distance) return a.distance < b.distance;
    double const a_up = dot(a.surface.normal, up);
    double const b_up = dot(b.surface.normal, up);
    if (a_up != b_up) return a_up > b_up;
    if (a.surface.kind != b.surface.kind) return a.surface.kind < b.surface.kind;
    return a.index < b.index;
}

/// \brief `v` minus its component along unit `normal`.
Vec3<double> inPlane(Vec3<double> const& v, Vec3<double> const& normal) {
    return v - normal * dot(v, normal);
}

}  // namespace

Vec3<double> skiUp(PlayerState const&) { return Vec3<double>{0.0, 0.0, 1.0}; }

Length skiLockMinHeight(Length radius) { return radius * std::sin(k_ski_lock_board_lean); }

Length skiLockBoardClearance(GameMap const& map, Vec3<Length> const& feet,
                             Vec3<double> const& normal, Length radius) {
    if (map.layers.empty()) return Length{std::numeric_limits<double>::infinity() * mm};
    double const horizontal = std::hypot(normal.x, normal.y);
    Vec3<double> const out_of_face{normal.x / horizontal, normal.y / horizontal, 0.0};
    Vec3<Length> const edge = feet + out_of_face * (radius * std::cos(k_ski_lock_board_lean)) -
                              Vec3<Length>{0.0 * mm, 0.0 * mm, skiLockMinHeight(radius)};
    std::optional<IntervalBound> const floor = floorUnder(map, edge.x, edge.y, feet.z);
    if (!floor.has_value()) return Length{std::numeric_limits<double>::infinity() * mm};
    return edge.z - floor->height_mm;
}

SkiSurface skiSurface(GameMap const& map, SolidSet solids, Vec3<Length> const& feet,
                      Capsule const& volume, Vec3<double> const& up) {
    return skiSurfaceWithin(map, solids, feet, volume, up, k_ski_range);
}

SkiSurface skiSurfaceWithin(GameMap const& map, SolidSet solids, Vec3<Length> const& feet,
                            Capsule const& volume, Vec3<double> const& up, Length range) {
    std::vector<SkiCandidate> candidates;
    auto const consider = [&](SkiSurfaceKind kind, Vec3<double> const& normal, Length distance,
                              std::size_t index) {
        if (distance > range) return;
        if (dot(normal, up) < -k_ski_overhang_slack) return;
        bool const structure = kind == SkiSurfaceKind::k_structure;
        StructureSurface const surface =
            structure ? solids[index].surface : StructureSurface::k_structured;
        bool const sloped_arc =
            structure && solids[index].kind == StructureKind::k_arc && solids[index].slope != 0.0;
        candidates.push_back(SkiCandidate{
            SkiSurface{true, kind, normal, std::max(distance, Length{}), surface, !sloped_arc},
            distance, index});
    };

    Length const radius = volume.radiusMm();
    VolumeContact const terrain =
        classifyVolumeContact(map, FootprintDisc{feet.x, feet.y, radius}, feet.z);
    if (terrain.ground) {
        Length const height_above = std::max(Length{}, Length{feet.z - terrain.ground->height_mm});
        consider(SkiSurfaceKind::k_terrain, terrain.ground->normal,
                 height_above * terrain.ground->normal.z, 0);
    }

    if (!solids.empty()) {
        Vec3<Length> bottom{};
        Vec3<Length> top{};
        capsuleAxisEndpoints(feet + Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5},
                             volume, bottom, top);
        // ISSUE 26-12-22-62 Ski distance to a sloped pipe reads too long
        for (SurfaceContact const& contact :
             queryStructureContacts(solids, bottom, top, radius + range)) {
            consider(SkiSurfaceKind::k_structure,
                     ledgeAwareNormal(solids[contact.solid_index], contact, feet, radius,
                                      volume.heightMm()),
                     range - contact.penetration, contact.solid_index);
        }
    }

    if (mapHasRegionBoundaries(map)) {
        std::vector<BoundaryPush> const pushes =
            boundaryPushOuts(map, bodyCylinder(feet, radius + range, volume.heightMm()));
        for (std::size_t i = 0; i < pushes.size(); ++i) {
            consider(SkiSurfaceKind::k_region, pushes[i].normal, range - pushes[i].penetration, i);
        }
    }

    if (candidates.empty()) return SkiSurface{};
    return std::ranges::min_element(
               candidates,
               [&up](SkiCandidate const& a, SkiCandidate const& b) { return beats(a, b, up); })
        ->surface;
}

bool isSkiLockFace(Vec3<double> const& normal, Vec3<double> const& up) {
    double const up_cos = dot(normal, up);
    return up_cos >= -k_ski_overhang_slack && up_cos < k_ski_lock_max_up_cos;
}

bool skiSurfaceTakesLock(SkiSurface const& surface, Vec3<double> const& up) {
    return surface.found && isSkiLockFace(surface.normal, up) &&
           surface.solid_surface != StructureSurface::k_unstructured;
}

Acceleration skiLayerAccel(Length distance, Speed normal_speed) {
    auto const stiffness = k_ski_layer_max_accel / k_ski_layer_ramp;
    Acceleration const raw =
        stiffness * (k_ski_layer - distance) - k_ski_layer_damping * normal_speed;
    return std::clamp<Acceleration>(raw, -k_ski_layer_max_accel, k_ski_layer_max_accel);
}

Vec3<double> stepSkiHeading(Vec3<double> const& heading, Vec3<double> const& command,
                            Vec3<double> const& normal) {
    return stepSkiHeadingAt(heading, command, normal, k_ski_heading_gain, k_ski_heading_max_rate);
}

Vec3<double> stepSkiHeadingAt(Vec3<double> const& heading, Vec3<double> const& command,
                              Vec3<double> const& normal, PerSecondF64 gain,
                              PerSecondF64 max_rate) {
    Vec3<double> const current = normalized(inPlane(heading, normal));
    Vec3<double> const target_raw = inPlane(command, normal);
    if (dot(target_raw, target_raw) < 1e-18) return current;
    Vec3<double> const target = normalized(target_raw);

    double const sin_offset = dot(cross(current, target), normal);
    double const cos_offset = dot(current, target);
    double const offset = std::abs(sin_offset) < 1e-12 && cos_offset < 0.0
                              ? std::numbers::pi
                              : std::atan2(sin_offset, cos_offset);
    double const max_step = (max_rate * k_physics_tick).numerical_value_in(mp_units::one);
    double const gained_step = (gain * k_physics_tick).numerical_value_in(mp_units::one) * offset;
    double const limited = std::clamp(gained_step, -max_step, max_step);
    double const turn = std::abs(limited) > std::abs(offset) ? offset : limited;
    return normalized(current * std::cos(turn) + cross(normal, current) * std::sin(turn));
}

Acceleration skiEdgeCap(Speed speed) {
    return k_ski_edge_base *
           (1.0 + 2.0 * (speed / k_ski_edge_speed_ref).numerical_value_in(mp_units::one));
}

Vec3<Speed> applySkiEdge(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                         Vec3<double> const& heading, Vec3<double> const& up, bool one_sided) {
    Speed const normal_speed = dot(velocity, normal);
    Vec3<Speed> const tangential = velocity - normal * normal_speed;
    Speed const along = dot(tangential, heading);
    Vec3<Speed> const lateral = tangential - heading * along;
    if (one_sided && dot(lateral, up) >= 0.0 * mm / s) return velocity;
    Speed const lateral_speed = magnitude(lateral);
    Speed const removable = skiEdgeCap(magnitude(tangential)) * k_physics_tick;
    if (lateral_speed <= removable) return velocity - lateral;
    return velocity - normalized(lateral) * removable;
}

Vec3<double> skiLockLine(Vec3<double> const& normal, Vec3<double> const& up,
                         Vec3<double> const& view_forward, Vec3<double> const& heading,
                         bool reverse) {
    Vec3<double> const line = normalized(cross(up, normal));
    double const view_along = dot(inPlane(view_forward, normal), line);
    if (std::abs(view_along) >= 0.25) {
        bool const positive = (view_along > 0.0) != reverse;
        return positive ? line : -line;
    }
    return dot(line, heading) >= 0.0 ? line : -line;
}

bool skiLockViewOpens(Vec3<double> const& normal, Vec3<double> const& up,
                      Vec3<double> const& view_forward) {
    Vec3<double> const line = normalized(cross(up, normal));
    return std::abs(dot(view_forward, line)) >= k_ski_lock_entry_view_cos;
}

double skiLockSteer(Vec3<double> const& normal, Vec3<double> const& side_walk) {
    Vec3<double> const out = normalized(Vec3<double>{normal.x, normal.y, 0.0});
    return std::clamp(-dot(side_walk, out), -1.0, 1.0);
}

Vec3<double> skiLockSteeredLine(Vec3<double> const& level, Vec3<double> const& normal,
                                Vec3<double> const& up, double steer, Vec3<Speed> const& velocity) {
    if (steer == 0.0) return level;
    Vec3<double> const face_up = normalized(up - normal * dot(up, normal));
    Speed const along = dot(velocity, level);
    if (steer > 0.0) {
        double const share =
            std::clamp((along / k_ski_min_speed).numerical_value_in(mp_units::one), -1.0, 1.0);
        double const tilt = steer * k_ski_lock_steer_angle * share;
        return level * std::cos(tilt) + face_up * std::sin(tilt);
    }
    double const angle = steer * k_ski_lock_steer_angle;
    double const rise = along <= -k_ski_min_speed ? -std::sin(angle) : std::sin(angle);
    return level * std::cos(angle) + face_up * rise;
}

SkiLockAssist skiLockAssist(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                            Vec3<double> const& heading, Vec3<double> const& up,
                            Acceleration thrust, double funded) {
    Vec3<double> up_line = normalized(cross(normal, heading));
    if (dot(up_line, up) < 0.0) up_line = -up_line;
    Speed const drift = dot(velocity, up_line);
    if (drift >= 0.0 * mm / s) return SkiLockAssist{velocity, 0.0 * mm / s};
    Speed const added = std::min(-drift, thrust * k_physics_tick * funded);
    if (added <= 0.0 * mm / s) return SkiLockAssist{velocity, 0.0 * mm / s};
    return SkiLockAssist{velocity + up_line * added, added};
}

std::optional<Vec3<double>> skiLockFaceNear(PlayerState const& state, GameMap const& map,
                                            SolidSet solids) {
    Vec3<double> const up = skiUp(state);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    SkiSurface const surface =
        skiSurface(map, solids, feet, suitCapsule(state.spawn.suit_type), up);
    if (!skiSurfaceTakesLock(surface, up)) return std::nullopt;
    return surface.normal;
}

}  // namespace unbound
