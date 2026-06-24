#include "src/fpsz/physics/projectile.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {
namespace {

GameMap makeFlatGroundMap() {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

double speed(Vec3iVel const& v) {
    return std::sqrt(static_cast<double>(v.x) * v.x + static_cast<double>(v.y) * v.y +
                     static_cast<double>(v.z) * v.z);
}

}  // namespace

// --- stepProjectile ---
// Most of these exercise k_test_ball (the default ProjectileState::kind),
// whose behavior doesn't depend on now_ns at all, so 0 is used throughout
// unless a test is specifically about time-gated weapon behavior below.

TEST(StepProjectileTest, FreeFallAcceleratesFromRest) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.position = Vec3i{0, 0, 5000};  // 5m up, clear of the ground

    for (int i = 0; i < 5; ++i) {
        state = stepProjectile(state, map, 0);
    }

    // 5 ticks of ~-98.1 mm/s each ~= -490 mm/s; generous margin for drag.
    EXPECT_LT(state.velocity.z, -300);
}

// Regression test: id is the projectile's stable identity across ticks
// (e.g. for per-ball trail rendering) -- it must survive repeated
// stepProjectile calls, not silently reset to the default-constructed
// 0 after the first tick.
TEST(StepProjectileTest, PreservesIdAcrossTicks) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.id = 42;
    state.position = Vec3i{0, 0, 5000};

    for (int i = 0; i < 3; ++i) {
        state = stepProjectile(state, map, 0);
        EXPECT_EQ(state.id, 42u) << "tick " << i;
    }
}

// Regression test: prev_position must track where the ball *was*
// before this tick (the other end of this tick's swept path), not its
// spawn point or its own post-step position.
TEST(StepProjectileTest, PrevPositionTracksWhereItWasBeforeThisTick) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.position = Vec3i{0, 0, 5000};

    ProjectileState const after_first_tick = stepProjectile(state, map, 0);
    EXPECT_EQ(after_first_tick.prev_position.x, state.position.x);
    EXPECT_EQ(after_first_tick.prev_position.y, state.position.y);
    EXPECT_EQ(after_first_tick.prev_position.z, state.position.z);

    ProjectileState const after_second_tick = stepProjectile(after_first_tick, map, 0);
    EXPECT_EQ(after_second_tick.prev_position.z, after_first_tick.position.z);
}

TEST(StepProjectileTest, RestsCloseToGroundHeightPlusRadius) {
    // Starting already at rest exactly on the surface: a bouncy ball
    // never perfectly stops on perfectly flat ground (each tick's
    // gravity nudge re-triggers a tiny bounce -- a real, if oddly
    // perpetual, consequence of high restitution + discrete ticks, not
    // a bug), but it should stay within a small band of the resting
    // height throughout, never sinking through the floor or flying away.
    GameMap const map = makeFlatGroundMap();
    TestBall const ball;
    double const radius_mm = ball.collisionVolume().radius_mm;
    ProjectileState state;
    state.position = Vec3i{0, 0, static_cast<Millimeters>(radius_mm)};

    for (int i = 0; i < 50; ++i) {
        state = stepProjectile(state, map, 0);
        EXPECT_NEAR(static_cast<double>(state.position.z), radius_mm, 50.0) << "tick " << i;
    }
}

TEST(StepProjectileTest, GroundBounceMatchesRestitutionForHeadOnImpact) {
    GameMap const map = makeFlatGroundMap();
    TestBall const ball;
    ProjectileState state;
    state.position = Vec3i{0, 0, 5000};

    for (int i = 0; i < 200; ++i) {
        ProjectileState const next = stepProjectile(state, map, 0);
        if (state.velocity.z < 0 && next.velocity.z > 0) {
            // This tick's clamp+bounce just fired: a purely vertical
            // drop on flat ground is a head-on hit (no tangential
            // component to redirect into), so the formula reduces to an
            // exact reflection scaled by the ball's restitution.
            double const ratio =
                static_cast<double>(next.velocity.z) / -static_cast<double>(state.velocity.z);
            EXPECT_NEAR(ratio, ball.restitution(), 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the ground";
}

TEST(StepProjectileTest, WallBounceMatchesRestitution) {
    GameMap const map = makeFlatGroundMap();  // 200m wide: wall at x=+-100000mm
    TestBall const ball;
    ProjectileState state;
    state.position = Vec3i{99000, 0, static_cast<Millimeters>(ball.collisionVolume().radius_mm)};
    state.velocity = Vec3iVel{5000, 0, 0};  // heading toward the +x wall

    for (int i = 0; i < 50; ++i) {
        ProjectileState const next = stepProjectile(state, map, 0);
        if (state.velocity.x > 0 && next.velocity.x < 0) {
            double const ratio =
                static_cast<double>(next.velocity.x) / -static_cast<double>(state.velocity.x);
            EXPECT_NEAR(ratio, ball.restitution(), 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the wall";
}

// --- stepProjectile: non-bouncing weapons despawn on impact instead ---

TEST(StepProjectileTest, ChaingunRoundDespawnsWithoutBouncingOnGroundImpact) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.kind = WeaponType::k_chaingun;
    state.position = Vec3i{0, 0, 100};  // about to hit the ground next tick
    state.velocity = Vec3iVel{0, 0, -50'000};

    ProjectileState const next = stepProjectile(state, map, 0);

    EXPECT_TRUE(next.should_despawn);
    // Unlike a bouncing weapon, velocity isn't reflected -- it's left as
    // whatever the gravity/drag integration produced (don't care about
    // its exact sign, just that it wasn't bounced back positive the way
    // GroundBounceMatchesRestitutionForHeadOnImpact's TestBall is).
    EXPECT_LE(next.velocity.z, 0);
}

TEST(StepProjectileTest, DiscLauncherDespawnsOnFirstImpact) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.kind = WeaponType::k_disc_launcher;
    state.position = Vec3i{0, 0, 100};
    state.velocity = Vec3iVel{0, 0, -50'000};

    ProjectileState const next = stepProjectile(state, map, 0);

    EXPECT_TRUE(next.should_despawn);
}

// --- stepProjectile: grenade fuse/bounce-window ---

TEST(StepProjectileTest, GrenadeBouncesNormallyBeforeBounceWindowElapses) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.kind = WeaponType::k_grenade_launcher;
    state.spawn_timestamp_ns = 0;
    state.position = Vec3i{0, 0, 100};
    state.velocity = Vec3iVel{0, 0, -50'000};

    std::int64_t const now_ns = 500'000'000;  // 0.5s -- still within the 1s bounce window
    ProjectileState const next = stepProjectile(state, map, now_ns);

    EXPECT_FALSE(next.should_despawn);
    EXPECT_GT(next.velocity.z, 0);  // bounced back up
}

TEST(StepProjectileTest, GrenadeDespawnsWithoutBouncingOnImpactAfterBounceWindow) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.kind = WeaponType::k_grenade_launcher;
    state.spawn_timestamp_ns = 0;
    state.position = Vec3i{0, 0, 100};
    state.velocity = Vec3iVel{0, 0, -50'000};

    std::int64_t const now_ns = 1'500'000'000;  // 1.5s -- past the 1s bounce window
    ProjectileState const next = stepProjectile(state, map, now_ns);

    EXPECT_TRUE(next.should_despawn);
}

TEST(StepProjectileTest, GrenadeHardFuseFiresMidAirWithNoImpactAtAll) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.kind = WeaponType::k_grenade_launcher;
    state.spawn_timestamp_ns = 0;
    state.position = Vec3i{0, 0, 50'000};  // high in the air, nowhere near the ground
    state.velocity = Vec3iVel{1000, 0, 0};

    std::int64_t const now_ns = 2'000'000'000;  // exactly the 2s hard fuse
    ProjectileState const next = stepProjectile(state, map, now_ns);

    EXPECT_TRUE(next.should_despawn);
}

// --- isProjectileExpired ---

TEST(IsProjectileExpiredTest, FalseBeforeLifetimeElapsed) {
    TestBall const ball;
    ProjectileState p;
    p.spawn_timestamp_ns = 1'000'000'000;
    EXPECT_FALSE(isProjectileExpired(p, p.spawn_timestamp_ns + ball.lifetimeNs() - 1));
}

TEST(IsProjectileExpiredTest, TrueAfterLifetimeElapsed) {
    TestBall const ball;
    ProjectileState p;
    p.spawn_timestamp_ns = 1'000'000'000;
    EXPECT_TRUE(isProjectileExpired(p, p.spawn_timestamp_ns + ball.lifetimeNs()));
}

// --- resolveProjectileCollisions ---

TEST(ResolveProjectileCollisionsTest, BallVsBallConservesMomentumAndSeparatesThem) {
    std::vector<ProjectileState> balls(2);
    balls[0].position = Vec3i{-100, 0, 1000};
    balls[0].prev_position = balls[0].position;  // already overlapping at the start
    balls[0].velocity = Vec3iVel{3000, 0, 0};    // approaching +x
    balls[1].position = Vec3i{100, 0, 1000};
    balls[1].prev_position = balls[1].position;
    balls[1].velocity = Vec3iVel{-1000, 0, 0};  // approaching -x

    PlayerState ego;
    ego.position = Vec3i{1'000'000, 0, 0};  // far away, uninvolved

    double const momentum_before =
        static_cast<double>(balls[0].velocity.x) + static_cast<double>(balls[1].velocity.x);

    // Same position for "prev" and "current" -- already overlapping at
    // both ends of a zero-length sweep, exactly like the un-swept case.
    PlayerState const ego_prev = ego;
    resolveProjectileCollisions(&ego, ego_prev, LightSuit{}, 0, &balls);

    double const momentum_after =
        static_cast<double>(balls[0].velocity.x) + static_cast<double>(balls[1].velocity.x);
    EXPECT_NEAR(momentum_before, momentum_after, 5.0);  // mm/s, rounding tolerance
    // No longer approaching: ball 0 should now be moving slower/away in
    // +x than ball 1, i.e. they're separating along the contact normal.
    EXPECT_GT(static_cast<double>(balls[1].velocity.x) - static_cast<double>(balls[0].velocity.x),
              -1.0);
}

// The direct verification that dropping the Projectile template
// parameter actually works per-pair: a chaingun round and a grenade
// (different radius/mass/restitution) overlapping in the *same* vector
// must each use their own properties, not one cached/shared value.
TEST(ResolveProjectileCollisionsTest, BallVsBallLooksUpEachElementsOwnPropertiesIndependently) {
    ChaingunRound const round;
    GrenadeProjectile const grenade;
    double const combined_radius =
        round.collisionVolume().radius_mm + grenade.collisionVolume().radius_mm;

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].kind = WeaponType::k_chaingun;
    projectiles[0].position =
        Vec3i{static_cast<Millimeters>(-combined_radius / 2.0 + 5.0), 0, 1000};
    projectiles[0].prev_position = projectiles[0].position;
    projectiles[0].velocity = Vec3iVel{2000, 0, 0};
    projectiles[1].kind = WeaponType::k_grenade_launcher;
    projectiles[1].position = Vec3i{static_cast<Millimeters>(combined_radius / 2.0 - 5.0), 0, 1000};
    projectiles[1].prev_position = projectiles[1].position;
    projectiles[1].velocity = Vec3iVel{-2000, 0, 0};

    PlayerState ego;
    ego.position = Vec3i{1'000'000, 0, 0};  // far away, uninvolved
    PlayerState const ego_prev = ego;

    resolveProjectileCollisions(&ego, ego_prev, LightSuit{}, 0, &projectiles);

    // They were approaching; after resolution they must be separating
    // (or at least not still closing), proving the overlap was actually
    // detected and resolved using each one's own (different) radius --
    // using either one's radius for both would still detect *some*
    // overlap here, so the real check is in the next assertion: the
    // masses used must be each weapon's own (chaingun 1.0kg, grenade
    // 1.2kg), not a single shared value, which the momentum split below
    // confirms.
    EXPECT_GE(static_cast<double>(projectiles[1].velocity.x) -
                  static_cast<double>(projectiles[0].velocity.x),
              -1.0);
    // Lighter chaingun round (1.0kg) should come away with a larger
    // *signed* velocity change than the heavier grenade (1.2kg) from the
    // same impulse -- only true if each element's own mass was actually
    // used. (Combined restitution here is min(0.0, 0.5) = 0.0, a fully
    // inelastic collision, so both end up at the *same* final velocity
    // -- comparing post-collision speed *magnitude* against a shared
    // baseline would wrongly read as "equal" for both; the actual,
    // mass-dependent difference only shows up in how far each one's own
    // signed velocity moved from where it started.)
    double const round_velocity_change =
        std::abs(static_cast<double>(projectiles[0].velocity.x) - 2000.0);
    double const grenade_velocity_change =
        std::abs(static_cast<double>(projectiles[1].velocity.x) - (-2000.0));
    EXPECT_GT(round_velocity_change, grenade_velocity_change);
}

TEST(ResolveProjectileCollisionsTest, BallHittingEgoBarelyMovesTheHeavierEgo) {
    LightSuit const suit;
    TestBall const ball;
    std::vector<ProjectileState> balls(1);
    // Ego capsule spans z=[0, suit.heightMm()]; place the ball
    // overlapping its midsection, approaching from +x.
    balls[0].position =
        Vec3i{static_cast<Millimeters>(suit.radiusMm() + ball.collisionVolume().radius_mm - 50.0),
              0, static_cast<Millimeters>(suit.heightMm() / 2.0)};
    balls[0].prev_position = balls[0].position;
    balls[0].velocity = Vec3iVel{-10000, 0, 0};

    PlayerState ego;
    ego.position = Vec3i{0, 0, 0};
    ego.velocity = Vec3iVel{0, 0, 0};

    PlayerState const ego_prev = ego;
    resolveProjectileCollisions(&ego, ego_prev, suit, 0, &balls);

    EXPECT_LT(speed(ego.velocity), speed(Vec3iVel{10000, 0, 0}) * 0.2);
    EXPECT_GT(speed(ego.velocity), 0.0);
    EXPECT_LT(speed(balls[0].velocity), 10000.0);  // ball slowed/reversed by the impact
}

// A non-bouncing weapon hitting the ego despawns instead of bouncing
// (and doesn't impart velocity to the ego the way TestBall does above).
TEST(ResolveProjectileCollisionsTest, ChaingunRoundDespawnsOnEgoContactInsteadOfBouncing) {
    LightSuit const suit;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].kind = WeaponType::k_chaingun;
    rounds[0].position =
        Vec3i{static_cast<Millimeters>(suit.radiusMm() + round.collisionVolume().radius_mm - 10.0),
              0, static_cast<Millimeters>(suit.heightMm() / 2.0)};
    rounds[0].prev_position = rounds[0].position;
    rounds[0].velocity = Vec3iVel{-50000, 0, 0};

    PlayerState ego;
    ego.position = Vec3i{0, 0, 0};
    ego.velocity = Vec3iVel{0, 0, 0};
    PlayerState const ego_prev = ego;

    resolveProjectileCollisions(&ego, ego_prev, suit, 0, &rounds);

    EXPECT_TRUE(rounds[0].should_despawn);
    EXPECT_EQ(ego.velocity.x, 0);  // no knockback from the impact itself
}

// A grenade detonates via proximity to the ego even with zero actual
// geometric (contact) overlap -- the soft proximity radius (500mm) and
// the hard contact radius (combined ~370mm for a Light suit) are
// independently exercised, not accidentally the same check. Past the
// bounce window, per the proximity check's gating -- see the next test
// for why it must be gated at all.
TEST(ResolveProjectileCollisionsTest, GrenadeDetonatesViaProximityWithoutActualContact) {
    LightSuit const suit;
    GrenadeProjectile const grenade;
    double const contact_distance = suit.radiusMm() + grenade.collisionVolume().radius_mm;
    double const proximity_distance = suit.radiusMm() + grenade.proximityRadiusMm();
    ASSERT_LT(contact_distance, proximity_distance);  // sanity-check the two radii really differ

    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = WeaponType::k_grenade_launcher;
    projectiles[0].spawn_timestamp_ns = 0;
    // Between the two radii: outside actual contact range, but inside
    // the softer proximity range.
    double const placement_distance = (contact_distance + proximity_distance) / 2.0;
    projectiles[0].position = Vec3i{static_cast<Millimeters>(placement_distance), 0,
                                    static_cast<Millimeters>(suit.heightMm() / 2.0)};
    projectiles[0].prev_position = projectiles[0].position;  // stationary -- not flying into
                                                             // contact, just sitting nearby
    projectiles[0].velocity = Vec3iVel{0, 0, 0};

    PlayerState ego;
    ego.position = Vec3i{0, 0, 0};
    ego.velocity = Vec3iVel{0, 0, 0};
    PlayerState const ego_prev = ego;

    // Confirm there's genuinely no contact-level overlap at this distance.
    Vec3d const ego_capsule_bottom{0, 0, suit.radiusMm()};
    Vec3d const ego_capsule_top{0, 0, suit.heightMm() - suit.radiusMm()};
    Vec3d normal{};
    double penetration = 0.0;
    ASSERT_FALSE(sphereCapsuleOverlap(Vec3d{placement_distance, 0, suit.heightMm() / 2.0},
                                      grenade.collisionVolume().radius_mm, ego_capsule_bottom,
                                      ego_capsule_top, suit.radiusMm(), &normal, &penetration));

    std::int64_t const now_ns = 2'000'000'000;  // well past the 1s bounce window
    resolveProjectileCollisions(&ego, ego_prev, suit, now_ns, &projectiles);

    EXPECT_TRUE(projectiles[0].should_despawn);
}

// Regression test for the "grenade instantly explodes" bug: a grenade
// necessarily spawns close to whoever just fired it (within the
// spawn-clearance margin, a few hundred mm), which is itself well
// inside the proximity radius below (combined ~800mm for a Light suit)
// -- so on its very first tick, with no bounce-window gate, the
// proximity check would immediately detonate every grenade before it
// ever left the firer's vicinity. Confirms a freshly-spawned grenade
// sitting right next to the ego does *not* despawn.
TEST(ResolveProjectileCollisionsTest, FreshlySpawnedGrenadeNextToEgoDoesNotInstantlyDetonate) {
    LightSuit const suit;
    GrenadeProjectile const grenade;
    // The actual spawn-time distance from the ego's capsule surface
    // used by main.cpp's fire handler: just outside the ego's own
    // radius by roughly the grenade's radius plus a small clearance
    // margin -- comfortably inside the ~800mm proximity radius.
    double const spawn_distance_from_ego_surface = grenade.collisionVolume().radius_mm + 20.0;

    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = WeaponType::k_grenade_launcher;
    projectiles[0].spawn_timestamp_ns = 0;
    projectiles[0].position =
        Vec3i{static_cast<Millimeters>(suit.radiusMm() + spawn_distance_from_ego_surface), 0,
              static_cast<Millimeters>(suit.heightMm() / 2.0)};
    projectiles[0].prev_position = projectiles[0].position;  // just spawned, hasn't moved yet
    projectiles[0].velocity = Vec3iVel{1000, 0, 0};          // moving away from the ego

    PlayerState ego;
    ego.position = Vec3i{0, 0, 0};
    ego.velocity = Vec3iVel{0, 0, 0};
    PlayerState const ego_prev = ego;

    std::int64_t const spawn_tick_now_ns = 10'000'000;  // one tick (10ms) after spawn
    resolveProjectileCollisions(&ego, ego_prev, suit, spawn_tick_now_ns, &projectiles);

    EXPECT_FALSE(projectiles[0].should_despawn);
}

TEST(ResolveProjectileCollisionsTest, NoOverlapLeavesEverythingUnchanged) {
    std::vector<ProjectileState> balls(1);
    balls[0].position = Vec3i{50'000, 0, 1000};
    balls[0].prev_position = balls[0].position;
    balls[0].velocity = Vec3iVel{1000, 0, 0};
    ProjectileState const ball_before = balls[0];

    PlayerState ego;
    ego.position = Vec3i{0, 0, 0};
    ego.velocity = Vec3iVel{500, 0, 0};
    Vec3iVel const ego_velocity_before = ego.velocity;

    PlayerState const ego_prev = ego;
    resolveProjectileCollisions(&ego, ego_prev, LightSuit{}, 0, &balls);

    EXPECT_EQ(balls[0].position.x, ball_before.position.x);
    EXPECT_EQ(balls[0].velocity.x, ball_before.velocity.x);
    EXPECT_EQ(ego.velocity.x, ego_velocity_before.x);
}

// The tunneling regression: a ball moving at a realistic launch speed
// (~130 m/s, i.e. ~1300mm per 10ms tick) can cross from clearly in front
// of the ego to clearly behind it without the two ever overlapping at
// either the start-of-tick or end-of-tick position alone -- exactly the
// bug this is guarding against. Without resolveProjectileCollisions
// sweeping the path between prev and current, the ball would pass
// straight through untouched.
TEST(ResolveProjectileCollisionsTest, FastBallDoesNotTunnelThroughEgo) {
    LightSuit const suit;
    TestBall const ball;
    PlayerState ego;
    ego.position = Vec3i{0, 0, 0};  // capsule spans z=[0, suit.heightMm()]
    ego.velocity = Vec3iVel{0, 0, 0};
    PlayerState const ego_prev = ego;

    std::vector<ProjectileState> balls(1);
    Millimeters const ego_mid_height = static_cast<Millimeters>(suit.heightMm() / 2.0);
    balls[0].prev_position = Vec3i{-700, 0, ego_mid_height};  // started clear on -x
    balls[0].position = Vec3i{700, 0, ego_mid_height};        // already past the ego on +x
    balls[0].velocity = Vec3iVel{140'000, 0, 0};              // ~140 m/s

    // Sanity check: confirms the bug would otherwise occur -- a discrete
    // check at either the start or end position alone sees no overlap
    // (700mm > the combined radius), even though the path between them
    // passes directly through the capsule's axis.
    Vec3d const ego_capsule_bottom{0, 0, suit.radiusMm()};
    Vec3d const ego_capsule_top{0, 0, suit.heightMm() - suit.radiusMm()};
    double const ball_radius_mm = ball.collisionVolume().radius_mm;
    Vec3d normal{};
    double penetration = 0.0;
    ASSERT_FALSE(sphereCapsuleOverlap(Vec3d{-700, 0, static_cast<double>(ego_mid_height)},
                                      ball_radius_mm, ego_capsule_bottom, ego_capsule_top,
                                      suit.radiusMm(), &normal, &penetration));
    ASSERT_FALSE(sphereCapsuleOverlap(Vec3d{700, 0, static_cast<double>(ego_mid_height)},
                                      ball_radius_mm, ego_capsule_bottom, ego_capsule_top,
                                      suit.radiusMm(), &normal, &penetration));

    resolveProjectileCollisions(&ego, ego_prev, suit, 0, &balls);

    // Caught: the ball bounced (velocity changed sign/magnitude
    // substantially) instead of sailing through at ~140 m/s, and it
    // ends this tick on the near (-x) side of the ego, not clipped
    // through to where its original, untouched end position was (+x).
    EXPECT_LT(static_cast<double>(balls[0].velocity.x), 0.0);
    EXPECT_LT(static_cast<double>(balls[0].position.x), 0.0);
}

}  // namespace fpsz
