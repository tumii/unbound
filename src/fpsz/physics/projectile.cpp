#include "src/fpsz/physics/projectile.hpp"

#include <cmath>
#include <cstdlib>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/physics_world.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

}  // namespace

ProjectileState stepProjectile(const ProjectileState& prev, const GameMap& map,
                               const Slice& slice) {
    const Vec3d prev_pos{static_cast<double>(prev.m_position.m_x),
                         static_cast<double>(prev.m_position.m_y),
                         static_cast<double>(prev.m_position.m_z)};
    const Vec3d prev_v{static_cast<double>(prev.m_velocity.m_x),
                       static_cast<double>(prev.m_velocity.m_y),
                       static_cast<double>(prev.m_velocity.m_z)};
    const double speed = std::sqrt(dot(prev_v, prev_v));

    const Vec3d gravity_accel{0.0, 0.0, -k_gravity_mm_per_second2};
    const Vec3d air_drag_accel = prev_v * (-k_projectile_drag_coeff * speed);
    const Vec3d accel = gravity_accel + air_drag_accel;

    Vec3d new_v = prev_v + accel * k_physics_tick_seconds;
    Vec3d new_pos = prev_pos + new_v * k_physics_tick_seconds;

    // Map edges are solid walls, same as the ego -- but a ball's
    // *surface*, not its center, is what should touch the wall.
    const double half_width_mm = map.m_width_m * 1000.0 / 2.0;
    const double half_depth_mm = map.m_depth_m * 1000.0 / 2.0;
    if (new_pos.m_x < -half_width_mm + k_projectile_radius_mm) {
        new_pos.m_x = -half_width_mm + k_projectile_radius_mm;
        new_v = resolveWallImpact(new_v, Vec3d{1.0, 0.0, 0.0}, k_projectile_restitution);
    } else if (new_pos.m_x > half_width_mm - k_projectile_radius_mm) {
        new_pos.m_x = half_width_mm - k_projectile_radius_mm;
        new_v = resolveWallImpact(new_v, Vec3d{-1.0, 0.0, 0.0}, k_projectile_restitution);
    }
    if (new_pos.m_y < -half_depth_mm + k_projectile_radius_mm) {
        new_pos.m_y = -half_depth_mm + k_projectile_radius_mm;
        new_v = resolveWallImpact(new_v, Vec3d{0.0, 1.0, 0.0}, k_projectile_restitution);
    } else if (new_pos.m_y > half_depth_mm - k_projectile_radius_mm) {
        new_pos.m_y = half_depth_mm - k_projectile_radius_mm;
        new_v = resolveWallImpact(new_v, Vec3d{0.0, -1.0, 0.0}, k_projectile_restitution);
    }

    const GroundSample ground = sampleGround(map, new_pos.m_x, new_pos.m_y);
    if (new_pos.m_z < ground.m_height_mm + k_projectile_radius_mm) {
        new_pos.m_z = ground.m_height_mm + k_projectile_radius_mm;
        const Vec3d normal{ground.m_normal_x, ground.m_normal_y, ground.m_normal_z};
        new_v = resolveImpactVelocity(new_v, normal, k_projectile_restitution);
    }

    projectOntoSlice(slice, &new_pos, &new_v);

    if (dot(new_v, new_v) <
        k_zero_velocity_threshold_mm_per_second * k_zero_velocity_threshold_mm_per_second) {
        new_v = Vec3d{};
    }

    ProjectileState out;
    out.m_spawn_timestamp_ns = prev.m_spawn_timestamp_ns;
    out.m_position = Vec3i{roundToMm(new_pos.m_x), roundToMm(new_pos.m_y), roundToMm(new_pos.m_z)};
    out.m_velocity = Vec3iVel{roundToMm(new_v.m_x), roundToMm(new_v.m_y), roundToMm(new_v.m_z)};
    return out;
}

bool isProjectileExpired(const ProjectileState& projectile, std::int64_t now_ns) {
    return now_ns - projectile.m_spawn_timestamp_ns >= k_projectile_lifetime_ns;
}

void resolveProjectileCollisions(PlayerState* ego, std::vector<ProjectileState>* projectiles) {
    const double ego_x = static_cast<double>(ego->m_position.m_x);
    const double ego_y = static_cast<double>(ego->m_position.m_y);
    const double ego_z = static_cast<double>(ego->m_position.m_z);
    // The capsule's central segment is inset from the visual top/bottom
    // by k_ego_radius_mm -- the hemispherical caps live beyond these
    // endpoints, exactly matching DrawCapsule's geometry.
    const Vec3d capsule_bottom{ego_x, ego_y, ego_z + k_ego_radius_mm};
    const Vec3d capsule_top{ego_x, ego_y, ego_z + k_ego_height_mm - k_ego_radius_mm};
    Vec3d ego_v{static_cast<double>(ego->m_velocity.m_x), static_cast<double>(ego->m_velocity.m_y),
                static_cast<double>(ego->m_velocity.m_z)};

    const std::size_t count = projectiles->size();
    std::vector<Vec3d> positions(count);
    std::vector<Vec3d> velocities(count);
    for (std::size_t i = 0; i < count; ++i) {
        const ProjectileState& p = (*projectiles)[i];
        positions[i] =
            Vec3d{static_cast<double>(p.m_position.m_x), static_cast<double>(p.m_position.m_y),
                  static_cast<double>(p.m_position.m_z)};
        velocities[i] =
            Vec3d{static_cast<double>(p.m_velocity.m_x), static_cast<double>(p.m_velocity.m_y),
                  static_cast<double>(p.m_velocity.m_z)};
    }

    // Ball vs ego: the ego is ~20x heavier (k_ego_mass_kg vs
    // k_projectile_mass_kg), so it absorbs only a small velocity change and
    // none of the positional correction -- pushing the ball out fully is
    // visually indistinguishable from a mass-weighted split at this mass
    // ratio, and avoids nudging the ego off the slice/ground constraints
    // step() otherwise maintains.
    for (std::size_t i = 0; i < count; ++i) {
        Vec3d normal{};
        double penetration_mm = 0.0;
        if (sphereCapsuleOverlap(positions[i], k_projectile_radius_mm, capsule_bottom, capsule_top,
                                 k_ego_radius_mm, &normal, &penetration_mm)) {
            resolveBodyCollision(&velocities[i], k_projectile_mass_kg, &ego_v, k_ego_mass_kg,
                                 normal, k_projectile_restitution);
            positions[i] = positions[i] + normal * penetration_mm;
        }
    }

    // Ball vs ball: equal masses, so split the positional correction
    // evenly.
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            Vec3d normal{};
            double penetration_mm = 0.0;
            if (sphereSphereOverlap(positions[i], k_projectile_radius_mm, positions[j],
                                    k_projectile_radius_mm, &normal, &penetration_mm)) {
                resolveBodyCollision(&velocities[i], k_projectile_mass_kg, &velocities[j],
                                     k_projectile_mass_kg, normal, k_projectile_restitution);
                positions[i] = positions[i] + normal * (penetration_mm * 0.5);
                positions[j] = positions[j] - normal * (penetration_mm * 0.5);
            }
        }
    }

    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].m_position = Vec3i{
            roundToMm(positions[i].m_x), roundToMm(positions[i].m_y), roundToMm(positions[i].m_z)};
        (*projectiles)[i].m_velocity =
            Vec3iVel{roundToMm(velocities[i].m_x), roundToMm(velocities[i].m_y),
                     roundToMm(velocities[i].m_z)};
    }
    ego->m_velocity = Vec3iVel{roundToMm(ego_v.m_x), roundToMm(ego_v.m_y), roundToMm(ego_v.m_z)};
}

}  // namespace fpsz
