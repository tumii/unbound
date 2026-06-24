#include "src/fpsz/physics/projectile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

Vec3d toVec3d(Vec3i const& v) {
    return Vec3d{static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
}

Vec3d toVec3d(Vec3iVel const& v) {
    return Vec3d{static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
}

}  // namespace

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, std::int64_t now_ns,
                               Slice const& slice) {
    ProjectilePhysicsProperties const physics = physicsPropertiesForWeapon(prev.kind);
    double const radius_mm = physics.radius_mm;

    Vec3d const prev_pos = toVec3d(prev.position);
    Vec3d const prev_v = toVec3d(prev.velocity);
    double const prev_speed = std::sqrt(dot(prev_v, prev_v));

    Vec3d const gravity_accel{0.0, 0.0, -k_gravity_mm_per_second2};
    Vec3d const air_drag_accel = prev_v * (-physics.air_drag_coeff * prev_speed);
    Vec3d const accel = gravity_accel + air_drag_accel;

    Vec3d new_v = prev_v + accel * k_physics_tick_seconds;
    Vec3d new_pos = prev_pos + new_v * k_physics_tick_seconds;

    // Decide bounce-vs-despawn for this weapon kind once, then apply it
    // uniformly to whichever surface(s) it hits this tick. Test ball
    // always bounces; chaingun/disc launcher always despawn on first
    // impact (chaingun silently, disc flagged for an explosion by
    // explosionPropertiesForWeapon -- decided by the caller, not here);
    // a grenade bounces normally until its bounce window elapses, then
    // despawns (and explodes) on its next impact instead.
    bool should_bounce = true;
    if (prev.kind == WeaponType::k_chaingun || prev.kind == WeaponType::k_disc_launcher) {
        should_bounce = false;
    } else if (prev.kind == WeaponType::k_grenade_launcher) {
        GrenadeFuseProperties const fuse = grenadeFuseProperties();
        if (now_ns - prev.spawn_timestamp_ns >= fuse.bounce_window_ns) {
            should_bounce = false;
        }
    }

    // Map edges are solid walls, same as the ego -- but a ball's
    // *surface*, not its center, is what should touch the wall.
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    bool hit_something = false;
    if (new_pos.x < -half_width_mm + radius_mm) {
        new_pos.x = -half_width_mm + radius_mm;
        hit_something = true;
        if (should_bounce)
            new_v = resolveWallImpact(new_v, Vec3d{1.0, 0.0, 0.0}, physics.restitution);
    } else if (new_pos.x > half_width_mm - radius_mm) {
        new_pos.x = half_width_mm - radius_mm;
        hit_something = true;
        if (should_bounce) {
            new_v = resolveWallImpact(new_v, Vec3d{-1.0, 0.0, 0.0}, physics.restitution);
        }
    }
    if (new_pos.y < -half_depth_mm + radius_mm) {
        new_pos.y = -half_depth_mm + radius_mm;
        hit_something = true;
        if (should_bounce)
            new_v = resolveWallImpact(new_v, Vec3d{0.0, 1.0, 0.0}, physics.restitution);
    } else if (new_pos.y > half_depth_mm - radius_mm) {
        new_pos.y = half_depth_mm - radius_mm;
        hit_something = true;
        if (should_bounce) {
            new_v = resolveWallImpact(new_v, Vec3d{0.0, -1.0, 0.0}, physics.restitution);
        }
    }

    GroundSample const ground = sampleGround(map, new_pos.x, new_pos.y);
    if (new_pos.z < ground.height_mm + radius_mm) {
        new_pos.z = ground.height_mm + radius_mm;
        hit_something = true;
        if (should_bounce) {
            Vec3d const normal{ground.normal_x, ground.normal_y, ground.normal_z};
            new_v = resolveImpactVelocity(new_v, normal, physics.restitution);
        }
    }

    bool should_despawn = hit_something && !should_bounce;

    // Grenade's hard fuse: detonates regardless of any impact this tick,
    // even mid-air.
    if (prev.kind == WeaponType::k_grenade_launcher) {
        GrenadeFuseProperties const fuse = grenadeFuseProperties();
        if (now_ns - prev.spawn_timestamp_ns >= fuse.fuse_ns) {
            should_despawn = true;
        }
    }

    projectOntoSlice(slice, &new_pos, &new_v);

    if (dot(new_v, new_v) <
        k_zero_velocity_threshold_mm_per_second * k_zero_velocity_threshold_mm_per_second) {
        new_v = Vec3d{};
    }

    ProjectileState out;
    out.id = prev.id;
    out.spawn_timestamp_ns = prev.spawn_timestamp_ns;
    out.kind = prev.kind;
    out.prev_position = prev.position;
    out.position = Vec3i{roundToMm(new_pos.x), roundToMm(new_pos.y), roundToMm(new_pos.z)};
    out.velocity = Vec3iVel{roundToMm(new_v.x), roundToMm(new_v.y), roundToMm(new_v.z)};
    out.should_despawn = should_despawn;
    return out;
}

bool isProjectileExpired(ProjectileState const& projectile_state, std::int64_t now_ns) {
    return now_ns - projectile_state.spawn_timestamp_ns >=
           firingPropertiesForWeapon(projectile_state.kind).lifetime_ns;
}

template <typename Suit>
void resolveProjectileCollisions(PlayerState* ego, PlayerState const& ego_prev, Suit const& suit,
                                 std::int64_t now_ns, std::vector<ProjectileState>* projectiles) {
    Vec3d capsule_bottom_prev{};
    Vec3d capsule_top_prev{};
    capsuleAxisEndpoints(toVec3d(ego_prev.position) + Vec3d{0.0, 0.0, suit.heightMm() * 0.5},
                         suit.collisionVolume(), &capsule_bottom_prev, &capsule_top_prev);
    Vec3d capsule_bottom_now{};
    Vec3d capsule_top_now{};
    capsuleAxisEndpoints(toVec3d(ego->position) + Vec3d{0.0, 0.0, suit.heightMm() * 0.5},
                         suit.collisionVolume(), &capsule_bottom_now, &capsule_top_now);
    Vec3d ego_v = toVec3d(ego->velocity);
    double const ego_radius_mm = suit.collisionVolume().radius_mm;

    std::size_t const count = projectiles->size();
    std::vector<Vec3d> prev_positions(count);
    std::vector<Vec3d> positions(count);
    std::vector<Vec3d> velocities(count);
    std::vector<ProjectilePhysicsProperties> properties(count);
    std::vector<bool> should_despawn(count);
    for (std::size_t i = 0; i < count; ++i) {
        ProjectileState const& p = (*projectiles)[i];
        positions[i] = toVec3d(p.position);
        velocities[i] = toVec3d(p.velocity);
        prev_positions[i] = toVec3d(p.prev_position);
        properties[i] = physicsPropertiesForWeapon(p.kind);
        // Carries forward stepProjectile's own despawn decision (e.g. a
        // grenade's hard fuse already firing this tick) -- a projectile
        // already marked for removal doesn't get a second chance to
        // bounce off the ego or another projectile below.
        should_despawn[i] = p.should_despawn;
    }

    // Ball vs ego: the ego is far heavier than any projectile, so it
    // absorbs only a small velocity change and none of the positional
    // correction when bouncing -- pushing the ball out fully is visually
    // indistinguishable from a mass-weighted split at this mass ratio,
    // and avoids nudging the ego off the slice/ground constraints step()
    // otherwise maintains. Non-bouncing weapon kinds despawn on contact
    // instead of bouncing (no velocity change to the ego from the impact
    // itself -- only an explosion, applied separately, knocks anything
    // back).
    for (std::size_t i = 0; i < count; ++i) {
        if (should_despawn[i]) continue;
        WeaponType const kind = (*projectiles)[i].kind;

        if (kind == WeaponType::k_grenade_launcher) {
            GrenadeFuseProperties const fuse = grenadeFuseProperties();
            std::int64_t const age_ns = now_ns - (*projectiles)[i].spawn_timestamp_ns;
            // Gated by the same bounce window stepProjectile uses for
            // ground/wall impacts -- a grenade necessarily spawns close
            // to whoever just fired it (within the spawn-clearance
            // margin), which is itself inside the proximity radius
            // below, so checking this from spawn would detonate every
            // grenade on its very first tick (the bug this guards
            // against). The grenade is treated as a point, and the
            // ego's capsule radius is inflated by the proximity margin;
            // since that margin is comfortably larger than any actual
            // ego-contact distance, this naturally also covers "the
            // grenade directly hit the ego" as the maximal case of "got
            // close", once past the bounce window -- see
            // projectile.hpp's doc comment. If this triggers, skip the
            // normal contact check below entirely for this grenade.
            if (age_ns >= fuse.bounce_window_ns) {
                Vec3d proximity_normal{};
                double proximity_penetration_mm = 0.0;
                double proximity_hit_t = 0.0;
                if (sweptSphereCapsuleOverlap(
                        prev_positions[i], positions[i], 0.0, capsule_bottom_prev,
                        capsule_bottom_now, capsule_top_prev, capsule_top_now,
                        ego_radius_mm + fuse.proximity_radius_mm, &proximity_hit_t,
                        &proximity_normal, &proximity_penetration_mm)) {
                    should_despawn[i] = true;
                    continue;
                }
            }
        }

        Vec3d normal{};
        double penetration_mm = 0.0;
        double hit_t = 0.0;
        if (sweptSphereCapsuleOverlap(prev_positions[i], positions[i], properties[i].radius_mm,
                                      capsule_bottom_prev, capsule_bottom_now, capsule_top_prev,
                                      capsule_top_now, ego_radius_mm, &hit_t, &normal,
                                      &penetration_mm)) {
            // Stop the ball where it actually first touched the ego this
            // tick, not at its original end-of-tick position -- a fast
            // ball can have already swept *through and past* the ego by
            // then, so resolving against the end position alone would
            // leave it clipped through (or even back outside) the wrong
            // side.
            positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
            if (kind == WeaponType::k_test_ball) {
                resolveBodyCollision(&velocities[i], properties[i].mass_kg, &ego_v, suit.massKg(),
                                     normal, properties[i].restitution);
                positions[i] = positions[i] + normal * penetration_mm;
            } else {
                should_despawn[i] = true;
            }
        }
    }

    // Ball vs ball: each pair looks up its own radius/mass/restitution
    // independently (rather than a single shared value), since the
    // vector can hold a live mix of every WeaponType at once -- the
    // direct point where dropping the Projectile template parameter
    // matters. Combined restitution is the lesser of the two (the less
    // bouncy material dominates the contact); a despawning projectile is
    // skipped here too, same reasoning as the ball-vs-ego loop above.
    for (std::size_t i = 0; i < count; ++i) {
        if (should_despawn[i]) continue;
        for (std::size_t j = i + 1; j < count; ++j) {
            if (should_despawn[j]) continue;
            Vec3d normal{};
            double penetration_mm = 0.0;
            double hit_t = 0.0;
            if (sweptSphereSphereOverlap(prev_positions[i], positions[i], properties[i].radius_mm,
                                         prev_positions[j], positions[j], properties[j].radius_mm,
                                         &hit_t, &normal, &penetration_mm)) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
                double const combined_restitution =
                    std::min(properties[i].restitution, properties[j].restitution);
                resolveBodyCollision(&velocities[i], properties[i].mass_kg, &velocities[j],
                                     properties[j].mass_kg, normal, combined_restitution);
                positions[i] = positions[i] + normal * (penetration_mm * 0.5);
                positions[j] = positions[j] - normal * (penetration_mm * 0.5);
            }
        }
    }

    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].position =
            Vec3i{roundToMm(positions[i].x), roundToMm(positions[i].y), roundToMm(positions[i].z)};
        (*projectiles)[i].velocity = Vec3iVel{
            roundToMm(velocities[i].x), roundToMm(velocities[i].y), roundToMm(velocities[i].z)};
        (*projectiles)[i].should_despawn = should_despawn[i];
    }
    ego->velocity = Vec3iVel{roundToMm(ego_v.x), roundToMm(ego_v.y), roundToMm(ego_v.z)};
}

template void resolveProjectileCollisions<LightSuit>(PlayerState*, PlayerState const&,
                                                     LightSuit const&, std::int64_t,
                                                     std::vector<ProjectileState>*);
template void resolveProjectileCollisions<MediumSuit>(PlayerState*, PlayerState const&,
                                                      MediumSuit const&, std::int64_t,
                                                      std::vector<ProjectileState>*);
template void resolveProjectileCollisions<HeavySuit>(PlayerState*, PlayerState const&,
                                                     HeavySuit const&, std::int64_t,
                                                     std::vector<ProjectileState>*);

}  // namespace fpsz
