#include "src/fpsz/physics/projectile.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

GameMap makeFlatGroundMap() {
    GameMap map;
    map.m_width_m = 200.0;
    map.m_depth_m = 200.0;
    map.m_cell_size_m = 100.0;
    MapLayer layer;
    layer.m_grid_width = 2;
    layer.m_grid_height = 2;
    layer.m_heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.m_normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.m_layers.push_back(layer);
    return map;
}

double speed(const Vec3iVel& v) {
    return std::sqrt(static_cast<double>(v.m_x) * v.m_x + static_cast<double>(v.m_y) * v.m_y +
                     static_cast<double>(v.m_z) * v.m_z);
}

}  // namespace

// --- stepProjectile ---

TEST(StepProjectileTest, FreeFallAcceleratesFromRest) {
    const GameMap map = makeFlatGroundMap();
    ProjectileState state;
    state.m_position = Vec3i{0, 0, 5000};  // 5m up, clear of the ground

    for (int i = 0; i < 5; ++i) {
        state = stepProjectile(state, map);
    }

    // 5 ticks of ~-98.1 mm/s each ~= -490 mm/s; generous margin for drag.
    EXPECT_LT(state.m_velocity.m_z, -300);
}

TEST(StepProjectileTest, RestsCloseToGroundHeightPlusRadius) {
    // Starting already at rest exactly on the surface: a bouncy ball
    // never perfectly stops on perfectly flat ground (each tick's
    // gravity nudge re-triggers a tiny bounce -- a real, if oddly
    // perpetual, consequence of high restitution + discrete ticks, not
    // a bug), but it should stay within a small band of the resting
    // height throughout, never sinking through the floor or flying away.
    const GameMap map = makeFlatGroundMap();
    ProjectileState state;
    state.m_position = Vec3i{0, 0, static_cast<Millimeters>(k_projectile_radius_mm)};

    for (int i = 0; i < 50; ++i) {
        state = stepProjectile(state, map);
        EXPECT_NEAR(static_cast<double>(state.m_position.m_z), k_projectile_radius_mm, 50.0)
            << "tick " << i;
    }
}

TEST(StepProjectileTest, GroundBounceMatchesRestitutionForHeadOnImpact) {
    const GameMap map = makeFlatGroundMap();
    ProjectileState state;
    state.m_position = Vec3i{0, 0, 5000};

    for (int i = 0; i < 200; ++i) {
        const ProjectileState next = stepProjectile(state, map);
        if (state.m_velocity.m_z < 0 && next.m_velocity.m_z > 0) {
            // This tick's clamp+bounce just fired: a purely vertical
            // drop on flat ground is a head-on hit (no tangential
            // component to redirect into), so the formula reduces to an
            // exact reflection scaled by k_projectile_restitution.
            const double ratio = static_cast<double>(next.m_velocity.m_z) /
                                 -static_cast<double>(state.m_velocity.m_z);
            EXPECT_NEAR(ratio, k_projectile_restitution, 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the ground";
}

TEST(StepProjectileTest, WallBounceMatchesRestitution) {
    const GameMap map = makeFlatGroundMap();  // 200m wide: wall at x=+-100000mm
    ProjectileState state;
    state.m_position = Vec3i{99000, 0, static_cast<Millimeters>(k_projectile_radius_mm)};
    state.m_velocity = Vec3iVel{5000, 0, 0};  // heading toward the +x wall

    for (int i = 0; i < 50; ++i) {
        const ProjectileState next = stepProjectile(state, map);
        if (state.m_velocity.m_x > 0 && next.m_velocity.m_x < 0) {
            const double ratio = static_cast<double>(next.m_velocity.m_x) /
                                 -static_cast<double>(state.m_velocity.m_x);
            EXPECT_NEAR(ratio, k_projectile_restitution, 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the wall";
}

// --- isProjectileExpired ---

TEST(IsProjectileExpiredTest, FalseBeforeLifetimeElapsed) {
    ProjectileState p;
    p.m_spawn_timestamp_ns = 1'000'000'000;
    EXPECT_FALSE(isProjectileExpired(p, p.m_spawn_timestamp_ns + k_projectile_lifetime_ns - 1));
}

TEST(IsProjectileExpiredTest, TrueAfterLifetimeElapsed) {
    ProjectileState p;
    p.m_spawn_timestamp_ns = 1'000'000'000;
    EXPECT_TRUE(isProjectileExpired(p, p.m_spawn_timestamp_ns + k_projectile_lifetime_ns));
}

// --- resolveProjectileCollisions ---

TEST(ResolveProjectileCollisionsTest, BallVsBallConservesMomentumAndSeparatesThem) {
    std::vector<ProjectileState> balls(2);
    balls[0].m_position = Vec3i{-100, 0, 1000};
    balls[0].m_velocity = Vec3iVel{3000, 0, 0};  // approaching +x
    balls[1].m_position = Vec3i{100, 0, 1000};
    balls[1].m_velocity = Vec3iVel{-1000, 0, 0};  // approaching -x

    PlayerState ego;
    ego.m_position = Vec3i{1'000'000, 0, 0};  // far away, uninvolved

    const double momentum_before =
        static_cast<double>(balls[0].m_velocity.m_x) + static_cast<double>(balls[1].m_velocity.m_x);

    resolveProjectileCollisions(&ego, &balls);

    const double momentum_after =
        static_cast<double>(balls[0].m_velocity.m_x) + static_cast<double>(balls[1].m_velocity.m_x);
    EXPECT_NEAR(momentum_before, momentum_after, 5.0);  // mm/s, rounding tolerance
    // No longer approaching: ball 0 should now be moving slower/away in
    // +x than ball 1, i.e. they're separating along the contact normal.
    EXPECT_GT(
        static_cast<double>(balls[1].m_velocity.m_x) - static_cast<double>(balls[0].m_velocity.m_x),
        -1.0);
}

TEST(ResolveProjectileCollisionsTest, BallHittingEgoBarelyMovesTheHeavierEgo) {
    std::vector<ProjectileState> balls(1);
    // Ego capsule spans z=[0, k_ego_height_mm]; place the ball overlapping
    // its midsection, approaching from +x.
    balls[0].m_position =
        Vec3i{static_cast<Millimeters>(k_ego_radius_mm + k_projectile_radius_mm - 50.0), 0,
              static_cast<Millimeters>(k_ego_height_mm / 2.0)};
    balls[0].m_velocity = Vec3iVel{-10000, 0, 0};

    PlayerState ego;
    ego.m_position = Vec3i{0, 0, 0};
    ego.m_velocity = Vec3iVel{0, 0, 0};

    resolveProjectileCollisions(&ego, &balls);

    EXPECT_LT(speed(ego.m_velocity), speed(Vec3iVel{10000, 0, 0}) * 0.2);
    EXPECT_GT(speed(ego.m_velocity), 0.0);
    EXPECT_LT(speed(balls[0].m_velocity), 10000.0);  // ball slowed/reversed by the impact
}

TEST(ResolveProjectileCollisionsTest, NoOverlapLeavesEverythingUnchanged) {
    std::vector<ProjectileState> balls(1);
    balls[0].m_position = Vec3i{50'000, 0, 1000};
    balls[0].m_velocity = Vec3iVel{1000, 0, 0};
    const ProjectileState ball_before = balls[0];

    PlayerState ego;
    ego.m_position = Vec3i{0, 0, 0};
    ego.m_velocity = Vec3iVel{500, 0, 0};
    const Vec3iVel ego_velocity_before = ego.m_velocity;

    resolveProjectileCollisions(&ego, &balls);

    EXPECT_EQ(balls[0].m_position.m_x, ball_before.m_position.m_x);
    EXPECT_EQ(balls[0].m_velocity.m_x, ball_before.m_velocity.m_x);
    EXPECT_EQ(ego.m_velocity.m_x, ego_velocity_before.m_x);
}

}  // namespace fpsz
