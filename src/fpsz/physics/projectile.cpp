#include "src/fpsz/physics/projectile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

// Typed authoritative position (mm int64 affine point) -> raw mm doubles
// for the still-untyped integrator/collision math, and back (rounding to
// an int64-mm point). Boundary unwrap pattern, same spirit as velocity.
Vec3d toVec3d(Vec3Point<ExactLength> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm)),
                 static_cast<double>(v.y.numerical_value_in(mm)),
                 static_cast<double>(v.z.numerical_value_in(mm))};
}

Vec3Point<ExactLength> toExactLengthPoint(Vec3d const& v) {
    return {roundToMm(v.x) * mm, roundToMm(v.y) * mm, roundToMm(v.z) * mm};
}

// Typed authoritative velocity (mm/s int64) -> raw mm/s doubles for the
// still-untyped integrator math, and back (rounding to int64 mm/s). The
// boundary unwrap pattern, same spirit as the mass/time conversions.
Vec3d toVec3d(Vec3<ExactSpeed> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm / s)),
                 static_cast<double>(v.y.numerical_value_in(mm / s)),
                 static_cast<double>(v.z.numerical_value_in(mm / s))};
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3d const& v) {
    return {roundToMm(v.x) * (mm / s), roundToMm(v.y) * (mm / s), roundToMm(v.z) * (mm / s)};
}

// Extra clearance beyond the exact tangent point when spawning a
// projectile just outside the ego's capsule (see
// capsuleSurfacePointFromCenter in collision.hpp). Without this, the
// spawn position is mathematically exact (zero gap) but gets rounded to
// the nearest integer millimeter for storage, which can tip it into a
// sub-millimeter overlap depending on the firing angle -- and that
// overlap gets caught as a hit_t~=0 collision on the projectile's very
// first tick, snapping its position back near the spawn point instead
// of letting it travel. This is about the gap between two *different*
// entities' shapes at spawn time, not an intrinsic property of either
// one, so it lives here rather than as a TestBall/suit accessor.
constexpr double k_projectile_spawn_clearance_mm = 20.0;

}  // namespace

ProjectilePhysicsProperties physicsPropertiesForProjectile(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_test_ball: {
            TestBall const ball;
            return {ball.collisionVolume().radius_mm, ball.mass(), ball.restitution(),
                    ball.airDragCoeff()};
        }
        case ProjectileKind::k_chaingun_round: {
            ChaingunRound const round;
            return {round.collisionVolume().radius_mm, round.mass(), round.restitution(),
                    round.airDragCoeff()};
        }
        case ProjectileKind::k_disc: {
            DiscProjectile const disc;
            return {disc.collisionVolume().radius_mm, disc.mass(), disc.restitution(),
                    disc.airDragCoeff()};
        }
        case ProjectileKind::k_grenade: {
            GrenadeProjectile const grenade;
            return {grenade.collisionVolume().radius_mm, grenade.mass(), grenade.restitution(),
                    grenade.airDragCoeff()};
        }
        case ProjectileKind::k_mortar: {
            MortarShell const mortar;
            return {mortar.collisionVolume().radius_mm, mortar.mass(), mortar.restitution(),
                    mortar.airDragCoeff()};
        }
    }
    return physicsPropertiesForProjectile(ProjectileKind::k_test_ball);
}

ProjectileYieldProperties yieldPropertiesForProjectile(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_test_ball: {
            TestBall const ball;
            return {
                ball.lifetime(),          ball.bouncesOnImpact(),      ball.hasExplosion(),
                ball.explosionRadiusMm(), ball.explosionPeakImpulse(), ball.explosionPeakDamage()};
        }
        case ProjectileKind::k_chaingun_round: {
            ChaingunRound const round;
            return {round.lifetime(),
                    round.bouncesOnImpact(),
                    round.hasExplosion(),
                    round.explosionRadiusMm(),
                    round.explosionPeakImpulse(),
                    round.explosionPeakDamage()};
        }
        case ProjectileKind::k_disc: {
            DiscProjectile const disc;
            return {
                disc.lifetime(),          disc.bouncesOnImpact(),      disc.hasExplosion(),
                disc.explosionRadiusMm(), disc.explosionPeakImpulse(), disc.explosionPeakDamage()};
        }
        case ProjectileKind::k_grenade: {
            GrenadeProjectile const grenade;
            return {grenade.lifetime(),
                    grenade.bouncesOnImpact(),
                    grenade.hasExplosion(),
                    grenade.explosionRadiusMm(),
                    grenade.explosionPeakImpulse(),
                    grenade.explosionPeakDamage()};
        }
        case ProjectileKind::k_mortar: {
            MortarShell const mortar;
            return {mortar.lifetime(),
                    mortar.bouncesOnImpact(),
                    mortar.hasExplosion(),
                    mortar.explosionRadiusMm(),
                    mortar.explosionPeakImpulse(),
                    mortar.explosionPeakDamage()};
        }
    }
    return yieldPropertiesForProjectile(ProjectileKind::k_test_ball);
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now_ns,
                               Slice const& slice) {
    ProjectilePhysicsProperties const physics = physicsPropertiesForProjectile(prev.kind);
    double const radius_mm = physics.radius_mm;

    Vec3d const prev_pos = toVec3d(prev.position);
    Vec3d const prev_v = toVec3d(prev.velocity);
    double const prev_speed = std::sqrt(dot(prev_v, prev_v));

    // stepProjectile's integrator is still untyped Vec3d (the ego's step()
    // is the typed one this stage); unwrap the now-typed gravity/drag
    // constants to raw mm-based doubles at this boundary.
    static constexpr Vec3d k_gravity_accel{
        0.0, 0.0, -k_gravity_mm_per_second2.numerical_value_in(mm / (s * s))};
    Vec3d const air_drag_accel =
        prev_v * (-physics.air_drag_coeff.numerical_value_in(mp_units::one / mm) * prev_speed);
    Vec3d const accel = k_gravity_accel + air_drag_accel;

    // Unwrapped to a raw double: velocity/position aren't quantity-typed
    // yet themselves (this pass converts mass and tick-seconds first).
    double const dt_seconds = k_physics_tick_seconds.numerical_value_in(s);
    Vec3d new_v = prev_v + accel * dt_seconds;
    Vec3d new_pos = prev_pos + new_v * dt_seconds;

    // Decide bounce-vs-despawn for this projectile kind once, then apply
    // it uniformly to whichever surface(s) it hits this tick. Test ball
    // always bounces; chaingun round/disc always despawn on first impact
    // (chaingun silently, disc flagged for an explosion by
    // yieldPropertiesForProjectile -- decided by the caller, not here);
    // grenade/mortar bounce normally until their bounce window elapses,
    // then despawn (and explode) on their next impact instead.
    bool should_bounce = yieldPropertiesForProjectile(prev.kind).bounces_on_impact;
    if (prev.kind == ProjectileKind::k_grenade || prev.kind == ProjectileKind::k_mortar) {
        FuseProperties const fuse = fuseProperties(prev.kind);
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

    // Grenade/mortar hard fuse: detonates regardless of any impact this
    // tick, even mid-air.
    if (prev.kind == ProjectileKind::k_grenade || prev.kind == ProjectileKind::k_mortar) {
        FuseProperties const fuse = fuseProperties(prev.kind);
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
    out.position = toExactLengthPoint(new_pos);
    out.velocity = toExactSpeedVec(new_v);
    out.should_despawn = should_despawn;
    return out;
}

bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now_ns) {
    return now_ns - projectile_state.spawn_timestamp_ns >=
           yieldPropertiesForProjectile(projectile_state.kind).lifetime_ns;
}

template <SuitEntityType Suit>
void resolveProjectileCollisions(PlayerState* ego, PlayerState const& ego_prev, Suit const& suit,
                                 TickPoint now_ns, std::vector<ProjectileState>* projectiles) {
    Vec3d capsule_bottom_prev{};
    Vec3d capsule_top_prev{};
    capsuleAxisEndpoints(toVec3d(ego_prev.position) + Vec3d{0.0, 0.0, suit.heightMm() * 0.5},
                         suit.collisionVolume(), capsule_bottom_prev, capsule_top_prev);
    Vec3d capsule_bottom_now{};
    Vec3d capsule_top_now{};
    capsuleAxisEndpoints(toVec3d(ego->position) + Vec3d{0.0, 0.0, suit.heightMm() * 0.5},
                         suit.collisionVolume(), capsule_bottom_now, capsule_top_now);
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
        properties[i] = physicsPropertiesForProjectile(p.kind);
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
        ProjectileKind const kind = (*projectiles)[i].kind;

        if (kind == ProjectileKind::k_grenade || kind == ProjectileKind::k_mortar) {
            FuseProperties const fuse = fuseProperties(kind);
            NanosecondI64 const age_ns = now_ns - (*projectiles)[i].spawn_timestamp_ns;
            // Gated by the same bounce window stepProjectile uses for
            // ground/wall impacts -- a grenade/mortar necessarily spawns
            // close to whoever just fired it (within the spawn-clearance
            // margin), which is itself inside the proximity radius
            // below, so checking this from spawn would detonate every
            // one on its very first tick (the bug this guards against).
            // It's treated as a point, and the ego's capsule radius is
            // inflated by the proximity margin; since that margin is
            // comfortably larger than any actual ego-contact distance,
            // this naturally also covers "it directly hit the ego" as
            // the maximal case of "got close", once past the bounce
            // window -- see projectile.hpp's doc comment. If this
            // triggers, skip the normal contact check below entirely.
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
            // Direct-hit damage: every kind's own mass, in hitpoints, on
            // any resolved contact -- separate from (and, for the 3
            // exploding kinds, in addition to) the larger splash damage
            // applyExplosionForce deals once should_despawn triggers an
            // explosion. Not applied to the proximity-detonation branch
            // above: that's "got close", not an actual hit. Floored at 1
            // (not just rounded) so a sub-1kg mass -- e.g. ChaingunRound's
            // 0.25kg -- can never round down to a no-op 0 damage hit.
            std::int64_t const direct_hit_damage =
                std::max<std::int64_t>(1, std::llround(properties[i].mass.numerical_value_in(kg)));
            applyDamage(*ego, static_cast<std::int32_t>(direct_hit_damage), now_ns);
            if (kind == ProjectileKind::k_test_ball) {
                resolveBodyCollision(&velocities[i], properties[i].mass, &ego_v, suit.mass(),
                                     normal, properties[i].restitution);
                positions[i] = positions[i] + normal * penetration_mm;
            } else {
                should_despawn[i] = true;
            }
        }
    }

    // Ball vs ball: each pair looks up its own radius/mass/restitution
    // independently (rather than a single shared value), since the
    // vector can hold a live mix of every ProjectileKind at once -- the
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
                resolveBodyCollision(&velocities[i], properties[i].mass, &velocities[j],
                                     properties[j].mass, normal, combined_restitution);
                positions[i] = positions[i] + normal * (penetration_mm * 0.5);
                positions[j] = positions[j] - normal * (penetration_mm * 0.5);
            }
        }
    }

    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].position = toExactLengthPoint(positions[i]);
        (*projectiles)[i].velocity = toExactSpeedVec(velocities[i]);
        (*projectiles)[i].should_despawn = should_despawn[i];
    }
    ego->velocity = toExactSpeedVec(ego_v);
}

template void resolveProjectileCollisions<LightSuit>(PlayerState*, PlayerState const&,
                                                     LightSuit const&, TickPoint,
                                                     std::vector<ProjectileState>*);
template void resolveProjectileCollisions<MediumSuit>(PlayerState*, PlayerState const&,
                                                      MediumSuit const&, TickPoint,
                                                      std::vector<ProjectileState>*);
template void resolveProjectileCollisions<HeavySuit>(PlayerState*, PlayerState const&,
                                                     HeavySuit const&, TickPoint,
                                                     std::vector<ProjectileState>*);

// `out.id` is deliberately left at its default (0): a fresh, never-reused
// id is the caller's job (runPhysicsThread owns the one counter for it,
// the same way it already owns next_processed_request_id-style counters),
// not something this otherwise-pure function should mint itself.
template <SuitEntityType Suit>
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     Suit const& suit, Slice const& slice) {
    Vec3d const ego_position = toVec3d(state.position);
    Capsule const ego_volume = suit.collisionVolume();
    double const ego_height_mm = ego_volume.heightMm();
    Vec3d const ego_capsule_center = ego_position + Vec3d{0.0, 0.0, ego_height_mm * 0.5};
    // The capsule's central axis endpoints (inset from the visual
    // top/bottom by the radius -- matches DrawCapsule's geometry).
    Vec3d ego_capsule_bottom{};
    Vec3d ego_capsule_top{};
    capsuleAxisEndpoints(ego_capsule_center, ego_volume, ego_capsule_bottom, ego_capsule_top);

    Vec3d direction = input.aim_world_position - ego_capsule_center;
    double const dir_len = std::sqrt(dot(direction, direction));
    direction = dir_len > 1e-6 ? direction * (1.0 / dir_len) : slice.direction;

    WeaponFiringProperties const firing = firingPropertiesForWeapon(state.current_weapon);
    ProjectileKind const kind = projectileKindForWeapon(state.current_weapon);
    ProjectilePhysicsProperties const physics = physicsPropertiesForProjectile(kind);
    Vec3d const launch_velocity =
        toVec3d(state.velocity) + direction * firing.launch_speed_mm_per_second;
    // Spawn just clear of the capsule's own surface in the firing
    // direction, not at its center -- so the projectile doesn't start out
    // already overlapping (and immediately self-colliding with) the ego.
    // See k_projectile_spawn_clearance_mm's own comment for why the
    // clearance margin is baked into the radius passed to the ray cast
    // rather than applied afterward.
    Vec3d const spawn_position = capsuleSurfacePointFromCenter(
        ego_capsule_bottom, ego_capsule_top,
        ego_volume.radiusMm() + physics.radius_mm + k_projectile_spawn_clearance_mm, direction);

    ProjectileState out;
    out.spawn_timestamp_ns = state.timestamp_ns;
    out.position = toExactLengthPoint(spawn_position);
    out.prev_position = out.position;
    out.velocity = toExactSpeedVec(launch_velocity);
    out.kind = kind;
    return out;
}

template ProjectileState spawnFiredProjectile<LightSuit>(PlayerState const&,
                                                         PlayerInputState const&, LightSuit const&,
                                                         Slice const&);
template ProjectileState spawnFiredProjectile<MediumSuit>(PlayerState const&,
                                                          PlayerInputState const&,
                                                          MediumSuit const&, Slice const&);
template ProjectileState spawnFiredProjectile<HeavySuit>(PlayerState const&,
                                                         PlayerInputState const&, HeavySuit const&,
                                                         Slice const&);

}  // namespace fpsz
