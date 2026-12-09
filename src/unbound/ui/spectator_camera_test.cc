/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/spectator_camera.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound::ui {
namespace {

constexpr double k_pi = std::numbers::pi_v<double>;
constexpr double k_eps = 1e-9;

double distanceMm(Vec3d const& a, Vec3d const& b) {
    Vec3d const d = a - b;
    return std::sqrt(dot(d, d));
}

PlayerState makeAgent(std::uint64_t id, std::uint8_t team, std::int32_t armor = 500) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.live.vitals.armor = armor;
    return agent;
}

PlayerState agentAt(std::uint64_t id, std::int64_t x, std::int64_t y, std::int64_t z) {
    PlayerState agent = makeAgent(id, 1);
    agent.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
    agent.live.body.prev_position = agent.live.body.position;
    return agent;
}

// ---------------------------------------------------------------- FreeFly

TEST(FreeFlyTest, ZeroInputKeepsThePose) {
    FreeFly fly;
    CameraPose const start{{100.0, 200.0, 300.0}, 0.5, 0.25};
    CameraPose const pose = fly.step(start, FlyInput{}, CameraTuning{}, 0.1);
    EXPECT_DOUBLE_EQ(pose.position_mm.x, start.position_mm.x);
    EXPECT_DOUBLE_EQ(pose.position_mm.y, start.position_mm.y);
    EXPECT_DOUBLE_EQ(pose.position_mm.z, start.position_mm.z);
    EXPECT_DOUBLE_EQ(pose.yaw_rad, start.yaw_rad);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, start.pitch_rad);
}

TEST(FreeFlyTest, VelocityReachesTheTargetSpeedAfterTheRampAndNotBefore) {
    FreeFly fly;
    CameraTuning const tuning;
    FlyInput input;
    input.forward = 1;
    CameraPose pose;
    pose = fly.step(pose, input, tuning, k_fly_ramp_s / 2.0);
    double const target = fly.baseSpeedMps();
    EXPECT_GT(fly.velocityMps().x, 0.0);
    EXPECT_LT(fly.velocityMps().x, target - 1e-6);
    pose = fly.step(pose, input, tuning, k_fly_ramp_s / 2.0);
    EXPECT_NEAR(fly.velocityMps().x, target, k_eps);
    pose = fly.step(pose, input, tuning, k_fly_ramp_s);
    EXPECT_NEAR(fly.velocityMps().x, target, k_eps);  // holds, never overshoots
}

TEST(FreeFlyTest, ReleaseDecaysToZeroWithinTheRampEvenAfterBoost) {
    FreeFly fly;
    CameraTuning const tuning;
    FlyInput input;
    input.forward = 1;
    input.boost = true;
    CameraPose pose;
    for (int i = 0; i < 10; ++i) pose = fly.step(pose, input, tuning, k_fly_ramp_s / 5.0);
    ASSERT_GT(fly.velocityMps().x, 0.0);
    int const steps = 120;
    for (int i = 0; i < steps / 2; ++i) {
        pose = fly.step(pose, FlyInput{}, tuning, k_fly_ramp_s / steps);
    }
    EXPECT_GT(fly.velocityMps().x, 0.0);
    for (int i = 0; i < steps / 2; ++i) {
        pose = fly.step(pose, FlyInput{}, tuning, k_fly_ramp_s / steps);
    }
    EXPECT_NEAR(fly.velocityMps().x, 0.0, 1e-6);
    CameraPose const rest = fly.step(pose, FlyInput{}, tuning, 1.0);
    EXPECT_DOUBLE_EQ(rest.position_mm.x, pose.position_mm.x);
}

TEST(FreeFlyTest, BoostMultipliesTheTargetSpeed) {
    FreeFly fly;
    CameraTuning const tuning;
    FlyInput input;
    input.right = 1;
    input.boost = true;
    CameraPose pose;
    for (int i = 0; i < 20; ++i) pose = fly.step(pose, input, tuning, k_fly_ramp_s / 4.0);
    EXPECT_NEAR(fly.velocityMps().y, fly.baseSpeedMps() * tuning.fly_boost, 1e-6);
}

TEST(FreeFlyTest, ForwardFollowsYawHorizontallyAndUpIsWorldZWhateverThePitch) {
    FreeFly fly;
    FlyInput input;
    input.up = 1;
    CameraPose const start{{0.0, 0.0, 0.0}, 0.7, 1.0};
    CameraPose const up = fly.step(start, input, CameraTuning{}, 0.1);
    EXPECT_NEAR(up.position_mm.x, 0.0, k_eps);
    EXPECT_NEAR(up.position_mm.y, 0.0, k_eps);
    EXPECT_GT(up.position_mm.z, 0.0);

    FreeFly forward_fly;
    FlyInput forward;
    forward.forward = 1;
    CameraPose const moved = forward_fly.step(CameraPose{{0.0, 0.0, 0.0}, k_pi / 2.0, 1.0}, forward,
                                              CameraTuning{}, 0.1);
    EXPECT_NEAR(moved.position_mm.x, 0.0, 1e-6);
    EXPECT_GT(moved.position_mm.y, 0.0);  // yaw pi/2 looks along +y
    EXPECT_NEAR(moved.position_mm.z, 0.0, k_eps);
}

TEST(FreeFlyTest, LookTurnsAndPitchIsClampedBothWays) {
    FreeFly fly;
    FlyInput input;
    input.look_yaw_rad = 0.3;
    input.look_pitch_rad = 10.0;
    CameraPose pose = fly.step(CameraPose{}, input, CameraTuning{}, 0.0);
    EXPECT_DOUBLE_EQ(pose.yaw_rad, 0.3);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, k_camera_pitch_limit_rad);
    input.look_pitch_rad = -20.0;
    pose = fly.step(pose, input, CameraTuning{}, 0.0);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, -k_camera_pitch_limit_rad);
}

TEST(FreeFlyTest, WheelRaisesAndLowersTheBaseAndClampsAtBothEnds) {
    FreeFly fly;
    CameraTuning const tuning;
    FlyInput input;
    CameraPose pose = fly.step(CameraPose{}, input, tuning, 0.0);
    double const before = fly.baseSpeedMps();
    input.wheel_notches = 1.0;
    pose = fly.step(pose, input, tuning, 0.0);
    EXPECT_GT(fly.baseSpeedMps(), before);
    input.wheel_notches = 100.0;
    pose = fly.step(pose, input, tuning, 0.0);
    EXPECT_DOUBLE_EQ(fly.baseSpeedMps(), k_fly_base_max_mps);
    input.wheel_notches = -100.0;
    pose = fly.step(pose, input, tuning, 0.0);
    EXPECT_DOUBLE_EQ(fly.baseSpeedMps(), k_fly_base_min_mps);
    input.wheel_notches = 0.0;
    pose = fly.step(pose, input, tuning, 0.1);
    EXPECT_DOUBLE_EQ(fly.baseSpeedMps(), k_fly_base_min_mps);  // persists while tuning unchanged
}

TEST(FreeFlyTest, StopZeroesVelocityAndKeepsTheBase) {
    FreeFly fly;
    FlyInput input;
    input.forward = 1;
    input.wheel_notches = 2.0;
    (void)fly.step(CameraPose{}, input, CameraTuning{}, 0.2);
    double const base = fly.baseSpeedMps();
    ASSERT_GT(fly.velocityMps().x, 0.0);
    fly.stop();
    EXPECT_DOUBLE_EQ(fly.velocityMps().x, 0.0);
    EXPECT_DOUBLE_EQ(fly.velocityMps().y, 0.0);
    EXPECT_DOUBLE_EQ(fly.velocityMps().z, 0.0);
    EXPECT_DOUBLE_EQ(fly.baseSpeedMps(), base);
}

TEST(FreeFlyTest, ZeroDtChangesNeitherVelocityNorPosition) {
    FreeFly fly;
    FlyInput input;
    input.forward = 1;
    input.up = 1;
    CameraPose pose = fly.step(CameraPose{}, input, CameraTuning{}, 0.1);
    Vec3d const velocity = fly.velocityMps();
    CameraPose const same = fly.step(pose, input, CameraTuning{}, 0.0);
    EXPECT_DOUBLE_EQ(fly.velocityMps().x, velocity.x);
    EXPECT_DOUBLE_EQ(fly.velocityMps().z, velocity.z);
    EXPECT_DOUBLE_EQ(same.position_mm.x, pose.position_mm.x);
    EXPECT_DOUBLE_EQ(same.position_mm.z, pose.position_mm.z);
}

// Holds `input` for `seconds` in `steps` equal steps.
CameraPose holdFor(FreeFly& fly, CameraPose pose, FlyInput const& input, double seconds,
                   int steps = 60) {
    for (int i = 0; i < steps; ++i) {
        pose = fly.step(pose, input, CameraTuning{}, seconds / steps);
    }
    return pose;
}

TEST(FreeFlyTest, BoostReleaseRampsLinearlyFromTheLatchedSpeed) {
    FreeFly fly;
    CameraTuning const tuning;
    FlyInput input;
    input.forward = 1;
    input.boost = true;
    CameraPose pose = holdFor(fly, CameraPose{}, input, 2.0 * k_fly_ramp_s);
    double const latched = fly.velocityMps().x;
    ASSERT_NEAR(latched, fly.baseSpeedMps() * tuning.fly_boost, 1e-6);
    ASSERT_LT(fly.baseSpeedMps(), latched / 2.0);  // the half-way point is above the new target

    input.boost = false;
    pose = holdFor(fly, pose, input, k_fly_ramp_s / 2.0);
    EXPECT_NEAR(fly.velocityMps().x, latched / 2.0, 1e-6);
    pose = holdFor(fly, pose, input, k_fly_ramp_s / 2.0);
    EXPECT_NEAR(fly.velocityMps().x, fly.baseSpeedMps(), 1e-6);
}

TEST(FreeFlyTest, ReleaseRampsLinearlyToZero) {
    FreeFly fly;
    FlyInput input;
    input.right = 1;
    CameraPose pose = holdFor(fly, CameraPose{}, input, 2.0 * k_fly_ramp_s);
    double const latched = fly.velocityMps().y;
    pose = holdFor(fly, pose, FlyInput{}, k_fly_ramp_s / 4.0);
    EXPECT_NEAR(fly.velocityMps().y, 0.75 * latched, 1e-6);
    pose = holdFor(fly, pose, FlyInput{}, k_fly_ramp_s / 4.0);
    EXPECT_NEAR(fly.velocityMps().y, 0.5 * latched, 1e-6);
}

TEST(FreeFlyTest, ADirectionChangeMidRampRelatchesTheCurrentSpeed) {
    FreeFly fly;
    FlyInput input;
    input.forward = 1;
    input.boost = true;
    CameraPose pose = holdFor(fly, CameraPose{}, input, 2.0 * k_fly_ramp_s);
    double const boosted = fly.velocityMps().x;
    input.boost = false;  // latches `boosted`
    pose = holdFor(fly, pose, input, k_fly_ramp_s / 4.0);
    double const mid = fly.velocityMps().x;
    ASSERT_NEAR(mid, 0.75 * boosted, 1e-6);
    ASSERT_GT(mid, fly.baseSpeedMps());

    // Reversing now latches `mid`, so the ramp rate becomes mid / k_fly_ramp_s, not the
    // boosted rate the previous latch gave.
    input.forward = -1;
    double const dt = k_fly_ramp_s / 10.0;
    (void)fly.step(pose, input, CameraTuning{}, dt);
    EXPECT_NEAR(fly.velocityMps().x, mid - mid / k_fly_ramp_s * dt, 1e-6);
}

// ---------------------------------------------------------------- FlyTo

TEST(FlyToTest, SpeedNeverExceedsMaxNorTheBrakingBound) {
    FlyTo fly_to;
    CameraTuning const tuning;
    CameraPose current;
    CameraPose const target{{200'000.0, 0.0, 0.0}, 0.0, 0.0};
    bool arrived = false;
    for (int i = 0; i < 6000 && !arrived; ++i) {
        double const d = distanceMm(current.position_mm, target.position_mm);
        FlyTo::Step const s = fly_to.step(current, target, tuning, 1.0 / 60.0);
        EXPECT_LE(fly_to.speedMps(), tuning.flyto_max_speed_mps + k_eps);
        EXPECT_LE(fly_to.speedMps(), std::sqrt(2.0 * tuning.flyto_accel_mps2 * d / 1000.0) + k_eps);
        EXPECT_LE(distanceMm(current.position_mm, s.pose.position_mm), d + k_eps);
        current = s.pose;
        arrived = s.arrived;
    }
    EXPECT_TRUE(arrived);
}

TEST(FlyToTest, NeverPassesTheTarget) {
    FlyTo fly_to;
    CameraTuning const tuning;
    CameraPose current;
    CameraPose const target{{100.0, 0.0, 0.0}, 0.0, 0.0};
    for (int i = 0; i < 5; ++i) (void)fly_to.step(current, target, tuning, 1.0);  // gain speed
    FlyTo::Step const s = fly_to.step(current, target, tuning, 10.0);
    EXPECT_LE(s.pose.position_mm.x, target.position_mm.x + k_eps);
    EXPECT_NEAR(distanceMm(s.pose.position_mm, target.position_mm), 0.0, 1e-6);
}

TEST(FlyToTest, TurnIsRateLimitedAlongTheShorterArcAcrossPi) {
    FlyTo fly_to;
    CameraTuning const tuning;
    double const dt = 0.01;
    double const max_turn = tuning.flyto_turn_dps * k_pi / 180.0 * dt;
    CameraPose const current{{0.0, 0.0, 0.0}, 3.0, 0.0};
    CameraPose const target{{0.0, 0.0, 0.0}, -3.0, 1.0};
    FlyTo::Step const s = fly_to.step(current, target, tuning, dt);
    EXPECT_GT(s.pose.yaw_rad, current.yaw_rad);  // +0.28 across pi, not -6.0 the long way
    EXPECT_LE(s.pose.yaw_rad - current.yaw_rad, max_turn + k_eps);
    EXPECT_GT(s.pose.pitch_rad, 0.0);
    EXPECT_LE(s.pose.pitch_rad, max_turn + k_eps);
}

TEST(FlyToTest, ArrivedExactlyAtTheDistanceTolerance) {
    CameraTuning const tuning;
    CameraPose const target{{0.0, 0.0, 0.0}, 0.0, 0.0};
    FlyTo inside;
    EXPECT_TRUE(
        inside.step(CameraPose{{k_flyto_arrive_mm - 1.0, 0.0, 0.0}, 0.0, 0.0}, target, tuning, 0.0)
            .arrived);
    FlyTo outside;
    EXPECT_FALSE(
        outside.step(CameraPose{{k_flyto_arrive_mm + 1.0, 0.0, 0.0}, 0.0, 0.0}, target, tuning, 0.0)
            .arrived);
}

TEST(FlyToTest, ArrivedExactlyAtTheAngleTolerances) {
    CameraTuning const tuning;
    CameraPose const target{{0.0, 0.0, 0.0}, k_pi, 0.0};
    FlyTo fly_to;
    // Yaw differences measured wrapped: -pi + small is just short of pi.
    EXPECT_TRUE(
        fly_to.step(CameraPose{{}, -k_pi + 0.99 * k_flyto_arrive_rad, 0.0}, target, tuning, 0.0)
            .arrived);
    EXPECT_FALSE(
        fly_to.step(CameraPose{{}, k_pi - 1.01 * k_flyto_arrive_rad, 0.0}, target, tuning, 0.0)
            .arrived);
    EXPECT_TRUE(
        fly_to.step(CameraPose{{}, k_pi, 0.99 * k_flyto_arrive_rad}, target, tuning, 0.0).arrived);
    EXPECT_FALSE(
        fly_to.step(CameraPose{{}, k_pi, -1.01 * k_flyto_arrive_rad}, target, tuning, 0.0).arrived);
}

void expectMovingTargetReached(double target_speed_mps) {
    FlyTo fly_to;
    CameraTuning const tuning;
    double const dt = 1.0 / 60.0;
    CameraPose current;
    CameraPose target{{50'000.0, 0.0, 0.0}, 0.5, 0.2};
    bool arrived = false;
    for (int i = 0; i < 60 * 120 && !arrived; ++i) {
        target.position_mm.x += target_speed_mps * 1000.0 * dt;
        FlyTo::Step const s = fly_to.step(current, target, tuning, dt);
        current = s.pose;
        arrived = s.arrived;
    }
    EXPECT_TRUE(arrived) << "target at " << target_speed_mps << " m/s";
}

TEST(FlyToTest, AMovingTargetSlowerThanMaxSpeedIsReached) {
    CameraTuning const tuning;
    expectMovingTargetReached(5.0);  // a running agent
    expectMovingTargetReached(tuning.flyto_max_speed_mps / 2.0);
}

TEST(FlyToTest, ResetZeroesTheSpeed) {
    FlyTo fly_to;
    EXPECT_DOUBLE_EQ(fly_to.speedMps(), 0.0);
    (void)fly_to.step(CameraPose{}, CameraPose{{100'000.0, 0.0, 0.0}, 0.0, 0.0}, CameraTuning{},
                      0.5);
    ASSERT_GT(fly_to.speedMps(), 0.0);
    fly_to.reset();
    EXPECT_DOUBLE_EQ(fly_to.speedMps(), 0.0);
}

TEST(FlyToTest, AMovingTargetFasterThanMaxSpeedIsNotReached) {
    FlyTo fly_to;
    CameraTuning const tuning;
    double const dt = 1.0 / 60.0;
    CameraPose current;
    CameraPose target{{50'000.0, 0.0, 0.0}, 0.0, 0.0};
    double const target_speed = tuning.flyto_max_speed_mps * 1.5;
    bool arrived = false;
    for (int i = 0; i < 60 * 30 && !arrived; ++i) {
        target.position_mm.x += target_speed * 1000.0 * dt;
        FlyTo::Step const s = fly_to.step(current, target, tuning, dt);
        EXPECT_LE(fly_to.speedMps(), tuning.flyto_max_speed_mps + k_eps);
        current = s.pose;
        arrived = s.arrived;
    }
    EXPECT_FALSE(arrived);
    EXPECT_GT(distanceMm(current.position_mm, target.position_mm), 50'000.0);
}

// Near a stationary target the brake cap binds (a tiny d); a target that just jumped away
// along the line adds its closing speed on top.
TEST(FlyToTest, AClosingTargetLiftsTheBrakeCap) {
    CameraTuning const tuning;
    double const dt = 1.0;  // accel × dt well above the brake cap at d = 10 mm
    double const d = 10.0;
    double const brake = std::sqrt(2.0 * tuning.flyto_accel_mps2 * d / 1000.0);
    CameraPose const near_target{{d, 0.0, 0.0}, 0.0, 0.0};

    FlyTo still;
    (void)still.step(CameraPose{}, near_target, tuning, dt);
    EXPECT_LE(still.speedMps(), brake + k_eps);

    FlyTo chasing;
    (void)chasing.step(CameraPose{{-100'000.0, 0.0, 0.0}, 0.0, 0.0},
                       CameraPose{{-100'000.0 + 5.0, 0.0, 0.0}, 0.0, 0.0}, tuning, dt);
    (void)chasing.step(CameraPose{}, near_target, tuning, dt);
    EXPECT_GT(chasing.speedMps(), brake + 1.0);
}

TEST(FlyToTest, ResetForgetsThePreviousTargetsMotion) {
    CameraTuning const tuning;
    double const dt = 1.0;
    double const d = 10.0;
    double const brake = std::sqrt(2.0 * tuning.flyto_accel_mps2 * d / 1000.0);
    FlyTo fly_to;
    (void)fly_to.step(CameraPose{{-100'000.0, 0.0, 0.0}, 0.0, 0.0},
                      CameraPose{{-100'000.0 + 5.0, 0.0, 0.0}, 0.0, 0.0}, tuning, dt);
    fly_to.reset();
    (void)fly_to.step(CameraPose{}, CameraPose{{d, 0.0, 0.0}, 0.0, 0.0}, tuning, dt);
    EXPECT_LE(fly_to.speedMps(), brake + k_eps);  // no closing speed from the old target
}

// ---------------------------------------------------------------- SpectatorCamera

CameraPose const k_start{{0.0, 0.0, 10'000.0}, 0.0, 0.0};
CameraPose const k_top_pose{{0.0, -1'000.0, 80'000.0}, k_pi / 2.0, -k_camera_pitch_limit_rad};
CameraPose const k_agent_dest{{30'000.0, 20'000.0, 2'000.0}, 1.0, 0.1};

SpectatorFrame stepCam(SpectatorCamera& cam, std::vector<PlayerState> const& agents,
                       FlyInput const& input = {}, double dt = 1.0 / 60.0) {
    return cam.step(agents, k_agent_dest, k_top_pose, input, CameraTuning{}, dt);
}

// Steps until `done` or a generous budget runs out; returns the last frame.
template <typename Done>
SpectatorFrame stepUntil(SpectatorCamera& cam, std::vector<PlayerState> const& agents, Done done) {
    SpectatorFrame frame = stepCam(cam, agents);
    for (int i = 0; i < 60 * 120 && !done(cam); ++i) frame = stepCam(cam, agents);
    return frame;
}

TEST(SpectatorCameraTest, StartsInFreeFlyWithoutTarget) {
    SpectatorCamera const cam(k_start);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_free_fly);
    EXPECT_FALSE(cam.target().has_value());
    EXPECT_EQ(cam.followView(), FollowView::k_first);
    EXPECT_FALSE(cam.awaiting());
    EXPECT_DOUBLE_EQ(cam.pose().position_mm.z, k_start.position_mm.z);
}

TEST(SpectatorCameraTest, EachOperationSetsItsModeAndTarget) {
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_third);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);
    EXPECT_EQ(cam.target(), 3U);
    EXPECT_EQ(cam.followView(), FollowView::k_third);

    cam.flyToAgent(4, FollowView::k_freelook);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);
    EXPECT_EQ(cam.target(), 4U);
    EXPECT_TRUE(cam.flyingToAgent());
    EXPECT_EQ(cam.followView(), FollowView::k_freelook);

    cam.topView();
    EXPECT_EQ(cam.mode(), SpectatorMode::k_top);
    EXPECT_FALSE(cam.target().has_value());
    EXPECT_FALSE(cam.flyingToAgent());
    EXPECT_EQ(cam.followView(), FollowView::k_freelook);  // kept through top view

    cam.flyToTop();
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);
    EXPECT_FALSE(cam.target().has_value());
    EXPECT_FALSE(cam.flyingToAgent());

    cam.freeFly();
    EXPECT_EQ(cam.mode(), SpectatorMode::k_free_fly);
    EXPECT_FALSE(cam.target().has_value());
    EXPECT_EQ(cam.followView(), FollowView::k_freelook);  // kept through free fly
}

TEST(SpectatorCameraTest, SetFollowViewSwitchesOnlyWhileFollowingOrFlyingToAnAgent) {
    SpectatorCamera cam(k_start);
    cam.setFollowView(FollowView::k_third);
    EXPECT_EQ(cam.followView(), FollowView::k_first);  // free fly: ignored
    cam.topView();
    cam.setFollowView(FollowView::k_third);
    EXPECT_EQ(cam.followView(), FollowView::k_first);  // top view: ignored
    cam.flyToTop();
    cam.setFollowView(FollowView::k_third);
    EXPECT_EQ(cam.followView(), FollowView::k_first);  // flight to the top: ignored
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);

    cam.followInstant(2, FollowView::k_first);
    cam.setFollowView(FollowView::k_third);
    EXPECT_EQ(cam.followView(), FollowView::k_third);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);

    cam.flyToAgent(2, FollowView::k_first);
    cam.setFollowView(FollowView::k_freelook);
    EXPECT_EQ(cam.followView(), FollowView::k_freelook);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);
}

TEST(SpectatorCameraTest, CycleNextFollowsInIdOrderKeepingTheView) {
    std::vector<PlayerState> const agents{makeAgent(5, 1), makeAgent(2, 2)};
    SpectatorCamera cam(k_start);
    cam.cycleNext(agents);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);
    EXPECT_EQ(cam.target(), 2U);
    EXPECT_EQ(cam.followView(), FollowView::k_first);

    cam.followInstant(2, FollowView::k_third);
    cam.cycleNext(agents);
    EXPECT_EQ(cam.target(), 5U);
    EXPECT_EQ(cam.followView(), FollowView::k_third);
    cam.cycleNext(agents);
    EXPECT_EQ(cam.target(), 2U);  // wraps
}

TEST(SpectatorCameraTest, CycleNextWithNobodySpectatableChangesNothing) {
    SpectatorCamera cam(k_start);
    cam.topView();
    cam.cycleNext({makeAgent(1, 1, 0)});
    EXPECT_EQ(cam.mode(), SpectatorMode::k_top);
    EXPECT_FALSE(cam.target().has_value());
}

TEST(SpectatorCameraTest, FirstPersonFrameCarriesTheAgentsOwnLook) {
    PlayerState agent = makeAgent(7, 1);
    agent.live.look.view_yaw = 16384;
    agent.live.look.view_pitch = 3000;
    SpectatorCamera cam(k_start);
    cam.followInstant(7, FollowView::k_first);
    SpectatorFrame const frame = stepCam(cam, {agent});
    EXPECT_FALSE(frame.camera_override.has_value());
    EXPECT_EQ(frame.follow_id, 7U);
    EXPECT_EQ(frame.view, FollowView::k_first);
    EXPECT_DOUBLE_EQ(frame.look_yaw_rad, yawFromQuantum(agent.live.look.view_yaw));
    EXPECT_DOUBLE_EQ(frame.look_pitch_rad, pitchFromQuantum(agent.live.look.view_pitch));
}

TEST(SpectatorCameraTest, ThirdPersonFrameCarriesTheAgentsLookWithOrbitPitchClamp) {
    PlayerState agent = makeAgent(7, 1);
    agent.live.look.view_yaw = 8192;
    agent.live.look.view_pitch = 16000;  // ~88 degrees, past the orbit bound
    SpectatorCamera cam(k_start);
    cam.followInstant(7, FollowView::k_third);
    SpectatorFrame const frame = stepCam(cam, {agent});
    EXPECT_EQ(frame.follow_id, 7U);
    EXPECT_EQ(frame.view, FollowView::k_third);
    EXPECT_DOUBLE_EQ(frame.look_yaw_rad, yawFromQuantum(agent.live.look.view_yaw));
    EXPECT_DOUBLE_EQ(frame.look_pitch_rad, k_orbit_pitch_limit_rad);
    FollowLook const look = cam.followLook(agent);
    EXPECT_DOUBLE_EQ(look.pitch_rad, k_orbit_pitch_limit_rad);
}

TEST(SpectatorCameraTest, FreelookSeedsFromTheThirdPersonLookThenTurnsByTheDeltas) {
    PlayerState agent = makeAgent(7, 1);
    agent.live.look.view_yaw = 8192;
    agent.live.look.view_pitch = 1000;
    SpectatorCamera cam(k_start);
    cam.followInstant(7, FollowView::k_freelook);
    SpectatorFrame const seeded = stepCam(cam, {agent});
    EXPECT_EQ(seeded.view, FollowView::k_freelook);
    EXPECT_DOUBLE_EQ(seeded.look_yaw_rad, yawFromQuantum(agent.live.look.view_yaw));
    EXPECT_DOUBLE_EQ(seeded.look_pitch_rad, pitchFromQuantum(agent.live.look.view_pitch));

    FlyInput input;
    input.look_yaw_rad = 0.2;
    input.look_pitch_rad = 0.1;
    SpectatorFrame const turned = stepCam(cam, {agent}, input);
    EXPECT_NEAR(turned.look_yaw_rad, seeded.look_yaw_rad + 0.2, k_eps);
    EXPECT_NEAR(turned.look_pitch_rad, seeded.look_pitch_rad + 0.1, k_eps);

    agent.live.look.view_yaw = 0;  // the agent's own look does not drive the orbit
    input.look_yaw_rad = 0.0;
    input.look_pitch_rad = 10.0;
    SpectatorFrame const clamped = stepCam(cam, {agent}, input);
    EXPECT_NEAR(clamped.look_yaw_rad, turned.look_yaw_rad, k_eps);
    EXPECT_DOUBLE_EQ(clamped.look_pitch_rad, k_orbit_pitch_limit_rad);
}

TEST(SpectatorCameraTest, FreeModesReturnACameraOverride) {
    SpectatorCamera cam(k_start);
    SpectatorFrame const fly = stepCam(cam, {});
    ASSERT_TRUE(fly.camera_override.has_value());
    EXPECT_FALSE(fly.follow_id.has_value());
    EXPECT_DOUBLE_EQ(fly.camera_override->position_mm.z, k_start.position_mm.z);

    cam.topView();
    SpectatorFrame const top = stepCam(cam, {});
    ASSERT_TRUE(top.camera_override.has_value());
    EXPECT_FALSE(top.follow_id.has_value());
    EXPECT_DOUBLE_EQ(top.camera_override->position_mm.z, k_top_pose.position_mm.z);
    EXPECT_DOUBLE_EQ(top.camera_override->pitch_rad, k_top_pose.pitch_rad);

    cam.flyToTop();
    SpectatorFrame const flying = stepCam(cam, {});
    EXPECT_TRUE(flying.camera_override.has_value());
    EXPECT_FALSE(flying.follow_id.has_value());
}

TEST(SpectatorCameraTest, FlyingToAnAgentArrivesInFollowWithTheRequestedView) {
    std::vector<PlayerState> const agents{makeAgent(3, 1)};
    SpectatorCamera cam(k_start);
    cam.flyToAgent(3, FollowView::k_third);
    SpectatorFrame const frame = stepUntil(cam, agents, [](SpectatorCamera const& c) {
        return c.mode() != SpectatorMode::k_flying_to;
    });
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);
    EXPECT_EQ(cam.target(), 3U);
    EXPECT_EQ(cam.followView(), FollowView::k_third);
    EXPECT_EQ(frame.follow_id, 3U);  // the arrival frame is already a follow frame
    EXPECT_FALSE(frame.camera_override.has_value());
}

TEST(SpectatorCameraTest, FlyToTopArrivesInTopView) {
    SpectatorCamera cam(k_start);
    cam.flyToTop();
    (void)stepUntil(
        cam, {}, [](SpectatorCamera const& c) { return c.mode() != SpectatorMode::k_flying_to; });
    EXPECT_EQ(cam.mode(), SpectatorMode::k_top);
    EXPECT_LE(distanceMm(cam.pose().position_mm, k_top_pose.position_mm), k_flyto_arrive_mm);
}

TEST(SpectatorCameraTest, ADeadTargetIsAwaitedAtTheTopAndFollowedAgainOnReturn) {
    std::vector<PlayerState> const alive{makeAgent(3, 1)};
    std::vector<PlayerState> const dead{makeAgent(3, 1, 0)};
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_third);
    (void)stepCam(cam, alive);

    (void)stepCam(cam, dead);
    EXPECT_TRUE(cam.awaiting());
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);
    EXPECT_FALSE(cam.flyingToAgent());
    EXPECT_EQ(cam.target(), 3U);
    (void)stepUntil(
        cam, dead, [](SpectatorCamera const& c) { return c.mode() != SpectatorMode::k_flying_to; });
    EXPECT_EQ(cam.mode(), SpectatorMode::k_top);
    EXPECT_TRUE(cam.awaiting());

    (void)stepCam(cam, alive);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);
    EXPECT_TRUE(cam.flyingToAgent());
    EXPECT_TRUE(cam.awaiting());
    (void)stepUntil(cam, alive, [](SpectatorCamera const& c) {
        return c.mode() != SpectatorMode::k_flying_to;
    });
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);
    EXPECT_EQ(cam.target(), 3U);
    EXPECT_EQ(cam.followView(), FollowView::k_third);
    EXPECT_FALSE(cam.awaiting());
}

TEST(SpectatorCameraTest, ADepartedTargetIsAwaitedLikeADeadOne) {
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_first);
    (void)stepCam(cam, {makeAgent(4, 1)});
    EXPECT_TRUE(cam.awaiting());
    EXPECT_EQ(cam.target(), 3U);
    EXPECT_FALSE(cam.flyingToAgent());
}

TEST(SpectatorCameraTest, DeathDuringTheFlightBackReturnsToTheTopFlight) {
    std::vector<PlayerState> const alive{makeAgent(3, 1)};
    std::vector<PlayerState> const dead{makeAgent(3, 1, 0)};
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_first);
    (void)stepCam(cam, dead);
    (void)stepCam(cam, alive);
    ASSERT_TRUE(cam.flyingToAgent());
    (void)stepCam(cam, dead);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_flying_to);
    EXPECT_FALSE(cam.flyingToAgent());
    EXPECT_TRUE(cam.awaiting());
    EXPECT_EQ(cam.target(), 3U);
}

TEST(SpectatorCameraTest, AnExplicitOperationWhileAwaitingClearsTheWait) {
    std::vector<PlayerState> const alive{makeAgent(3, 1)};
    std::vector<PlayerState> const dead{makeAgent(3, 1, 0)};
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_first);
    (void)stepCam(cam, dead);
    ASSERT_TRUE(cam.awaiting());
    cam.topView();
    EXPECT_FALSE(cam.awaiting());
    (void)stepCam(cam, alive);
    EXPECT_EQ(cam.mode(), SpectatorMode::k_top);
    EXPECT_FALSE(cam.target().has_value());
}

TEST(SpectatorCameraTest, SetFollowViewWhileAwaitingChangesTheRememberedView) {
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_third);
    (void)stepCam(cam, {makeAgent(3, 1, 0)});
    ASSERT_TRUE(cam.awaiting());
    cam.setFollowView(FollowView::k_first);
    EXPECT_EQ(cam.followView(), FollowView::k_first);
    EXPECT_TRUE(cam.awaiting());
    EXPECT_EQ(cam.target(), 3U);
}

// A seeded, turned freelook orbit on agent 7; returns the agent.
PlayerState turnedFreelook(SpectatorCamera& cam) {
    PlayerState agent = makeAgent(7, 1);
    agent.live.look.view_yaw = 8192;
    agent.live.look.view_pitch = 1000;
    cam.followInstant(7, FollowView::k_freelook);
    (void)stepCam(cam, {agent});
    FlyInput input;
    input.look_yaw_rad = 0.4;
    (void)stepCam(cam, {agent}, input);
    return agent;
}

void expectThirdLook(FollowLook const& look, PlayerState const& agent) {
    EXPECT_DOUBLE_EQ(look.yaw_rad, yawFromQuantum(agent.live.look.view_yaw));
    EXPECT_DOUBLE_EQ(look.pitch_rad, pitchFromQuantum(agent.live.look.view_pitch));
}

TEST(SpectatorCameraTest, FollowInstantUnseedsTheOrbit) {
    SpectatorCamera cam(k_start);
    PlayerState const agent = turnedFreelook(cam);
    ASSERT_NE(cam.followLook(agent).yaw_rad, yawFromQuantum(agent.live.look.view_yaw));
    cam.followInstant(7, FollowView::k_freelook);
    expectThirdLook(cam.followLook(agent), agent);
    SpectatorFrame const frame = stepCam(cam, {agent});
    EXPECT_DOUBLE_EQ(frame.look_yaw_rad, yawFromQuantum(agent.live.look.view_yaw));
}

TEST(SpectatorCameraTest, SetFollowViewUnseedsTheOrbit) {
    SpectatorCamera cam(k_start);
    PlayerState const agent = turnedFreelook(cam);
    cam.setFollowView(FollowView::k_third);
    cam.setFollowView(FollowView::k_freelook);
    expectThirdLook(cam.followLook(agent), agent);
}

TEST(SpectatorCameraTest, AFlightToAnAgentUnseedsTheOrbit) {
    SpectatorCamera cam(k_start);
    PlayerState const agent = turnedFreelook(cam);
    cam.flyToAgent(7, FollowView::k_freelook);
    (void)stepCam(cam, {agent});
    expectThirdLook(cam.followLook(agent), agent);
}

TEST(SpectatorCameraTest, CycleNextWhileAwaitingKeepsTheViewAndEndsTheWait) {
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_freelook);
    (void)stepCam(cam, {makeAgent(3, 1, 0), makeAgent(5, 1)});
    ASSERT_TRUE(cam.awaiting());
    cam.cycleNext({makeAgent(3, 1, 0), makeAgent(5, 1)});
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);
    EXPECT_EQ(cam.target(), 5U);
    EXPECT_EQ(cam.followView(), FollowView::k_freelook);
    EXPECT_FALSE(cam.awaiting());
}

TEST(SpectatorCameraTest, CycleNextWhileFlyingToAnAgentKeepsTheView) {
    SpectatorCamera cam(k_start);
    cam.flyToAgent(3, FollowView::k_third);
    cam.cycleNext({makeAgent(3, 1), makeAgent(5, 1)});
    EXPECT_EQ(cam.mode(), SpectatorMode::k_follow);
    EXPECT_EQ(cam.target(), 5U);
    EXPECT_EQ(cam.followView(), FollowView::k_third);
}

TEST(SpectatorCameraTest, CycleNextFromTopViewUsesFirstPerson) {
    SpectatorCamera cam(k_start);
    cam.followInstant(3, FollowView::k_third);
    cam.topView();
    cam.cycleNext({makeAgent(5, 1)});
    EXPECT_EQ(cam.target(), 5U);
    EXPECT_EQ(cam.followView(), FollowView::k_first);
}

void expectLookIsOverride(SpectatorFrame const& frame) {
    ASSERT_TRUE(frame.camera_override.has_value());
    EXPECT_DOUBLE_EQ(frame.look_yaw_rad, frame.camera_override->yaw_rad);
    EXPECT_DOUBLE_EQ(frame.look_pitch_rad, frame.camera_override->pitch_rad);
}

TEST(SpectatorCameraTest, OutsideFollowTheFrameLookIsTheOverridePoses) {
    SpectatorCamera cam(CameraPose{{0.0, 0.0, 10'000.0}, 0.3, -0.2});
    FlyInput input;
    input.look_yaw_rad = 0.1;
    input.look_pitch_rad = 0.05;
    expectLookIsOverride(stepCam(cam, {}, input));
    cam.topView();
    expectLookIsOverride(stepCam(cam, {}));
    cam.flyToTop();
    expectLookIsOverride(stepCam(cam, {}));
    cam.flyToAgent(3, FollowView::k_first);
    expectLookIsOverride(stepCam(cam, {makeAgent(3, 1)}));
}

// ---------------------------------------------------------------- nextInTeam

std::vector<PlayerState> teamRoster() {
    return {makeAgent(9, 1),    makeAgent(3, 2), makeAgent(1, 1),
            makeAgent(6, 1, 0), makeAgent(4, 1), makeAgent(7, k_spectator_team)};
}

TEST(NextInTeamTest, ForwardWalksTheTeamInIdOrderAndWraps) {
    auto const agents = teamRoster();
    EXPECT_EQ(nextInTeam(agents, 1, false, std::nullopt, +1), 1U);
    EXPECT_EQ(nextInTeam(agents, 1, false, 1U, +1), 4U);
    EXPECT_EQ(nextInTeam(agents, 1, false, 4U, +1), 9U);  // 6 is dead
    EXPECT_EQ(nextInTeam(agents, 1, false, 9U, +1), 1U);
}

TEST(NextInTeamTest, BackwardWalksTheTeamInReverseAndWraps) {
    auto const agents = teamRoster();
    EXPECT_EQ(nextInTeam(agents, 1, false, std::nullopt, -1), 9U);
    EXPECT_EQ(nextInTeam(agents, 1, false, 9U, -1), 4U);
    EXPECT_EQ(nextInTeam(agents, 1, false, 1U, -1), 9U);
}

TEST(NextInTeamTest, AnUnqualifiedCurrentStartsAtTheEnd) {
    auto const agents = teamRoster();
    EXPECT_EQ(nextInTeam(agents, 1, false, 3U, +1), 1U);   // other team
    EXPECT_EQ(nextInTeam(agents, 1, false, 99U, -1), 9U);  // absent
}

TEST(NextInTeamTest, ADeadCurrentOnTheTeamWalksOnFromItsOwnId) {
    auto const agents = teamRoster();
    EXPECT_EQ(nextInTeam(agents, 1, false, 6U, +1), 9U);
    EXPECT_EQ(nextInTeam(agents, 1, false, 6U, -1), 4U);
}

TEST(NextInTeamTest, TeamlessCyclesEverySpectatableAgent) {
    auto const agents = teamRoster();
    EXPECT_EQ(nextInTeam(agents, 1, true, 1U, +1), 3U);
    EXPECT_EQ(nextInTeam(agents, 2, true, 4U, +1), 9U);  // team ignored; spectator 7 skipped
    EXPECT_EQ(nextInTeam(agents, 1, true, 9U, +1), 1U);
}

TEST(NextInTeamTest, TheOnlyQualifierReturnsItselfAndNobodyIsNullopt) {
    auto const agents = teamRoster();
    EXPECT_EQ(nextInTeam(agents, 2, false, 3U, +1), 3U);
    EXPECT_EQ(nextInTeam(agents, 2, false, 3U, -1), 3U);
    EXPECT_FALSE(nextInTeam(agents, 5, false, std::nullopt, +1).has_value());
    EXPECT_FALSE(nextInTeam({}, 1, true, 1U, +1).has_value());
}

// ---------------------------------------------------------------- pickAgentAlongRay

// A ray straight down: the distance from its line is horizontal, independent of suit height.
Ray3d const k_down{{0.0, 0.0, 100'000.0}, {0.0, 0.0, -1.0}};

TEST(PickAgentAlongRayTest, NearestAlongTheRayWinsOverNearestToTheRay) {
    std::vector<PlayerState> const agents{agentAt(1, 0, 0, 0), agentAt(2, 1'500, 0, 20'000)};
    EXPECT_EQ(pickAgentAlongRay(k_down, agents, 2'000.0), 2U);
}

TEST(PickAgentAlongRayTest, AgentsBehindTheOriginAreIgnored) {
    std::vector<PlayerState> const agents{agentAt(1, 0, 0, 200'000), agentAt(2, 0, 0, 0)};
    EXPECT_EQ(pickAgentAlongRay(k_down, agents, 2'000.0), 2U);
    EXPECT_FALSE(pickAgentAlongRay(k_down, {agentAt(1, 0, 0, 200'000)}, 2'000.0).has_value());
}

TEST(PickAgentAlongRayTest, OutsideTheRadiusIsNullopt) {
    EXPECT_FALSE(pickAgentAlongRay(k_down, {agentAt(1, 3'000, 0, 0)}, 2'000.0).has_value());
    EXPECT_EQ(pickAgentAlongRay(k_down, {agentAt(1, 1'000, 1'000, 0)}, 2'000.0), 1U);
}

TEST(PickAgentAlongRayTest, DeadAgentsAreIgnored) {
    PlayerState dead = agentAt(2, 0, 0, 20'000);
    dead.live.vitals.armor = 0;
    std::vector<PlayerState> const agents{agentAt(1, 0, 0, 0), dead};
    EXPECT_EQ(pickAgentAlongRay(k_down, agents, 2'000.0), 1U);
}

// ---------------------------------------------------------------- topViewPose

void expectMapInView(double width_mm, double depth_mm, double aspect) {
    double const vfov = 1.0;
    double const max_terrain = 12'000.0;
    CameraPose const pose = topViewPose(width_mm, depth_mm, max_terrain, vfov, aspect);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, -k_camera_pitch_limit_rad);
    EXPECT_DOUBLE_EQ(pose.yaw_rad, k_pi / 2.0);
    render3d::Camera3D camera;
    camera.position = {pose.position_mm.x, pose.position_mm.y, pose.position_mm.z};
    camera.yaw = pose.yaw_rad;
    camera.pitch = pose.pitch_rad;
    camera.vertical_fov = vfov;
    camera.far_mm = 1e9;
    double const h = 900.0;
    double const w = h * aspect;
    for (double const sx : {-0.5, 0.5}) {
        for (double const sy : {-0.5, 0.5}) {
            render3d::ScreenPoint const p = render3d::worldToScreen(
                camera, w, h, render3d::Vec3{sx * width_mm, sy * depth_mm, max_terrain});
            EXPECT_FALSE(p.behind);
            EXPECT_GE(p.x, 0.0) << width_mm << "x" << depth_mm << " @" << aspect;
            EXPECT_LE(p.x, w) << width_mm << "x" << depth_mm << " @" << aspect;
            EXPECT_GE(p.y, 0.0) << width_mm << "x" << depth_mm << " @" << aspect;
            EXPECT_LE(p.y, h) << width_mm << "x" << depth_mm << " @" << aspect;
        }
    }
}

TEST(TopViewPoseTest, TheWholeMapProjectsInsideTheViewForEveryShapeAndAspect) {
    for (double const aspect : {16.0 / 9.0, 4.0 / 3.0}) {
        expectMapInView(400'000.0, 400'000.0, aspect);  // square
        expectMapInView(800'000.0, 200'000.0, aspect);  // wide
        expectMapInView(200'000.0, 800'000.0, aspect);  // tall
    }
}

TEST(TopViewPoseTest, TheCameraSitsAboveTheHighestTerrain) {
    CameraPose const low = topViewPose(400'000.0, 400'000.0, 0.0, 1.0, 16.0 / 9.0);
    CameraPose const high = topViewPose(400'000.0, 400'000.0, 30'000.0, 1.0, 16.0 / 9.0);
    EXPECT_GT(low.position_mm.z, 0.0);
    EXPECT_NEAR(high.position_mm.z - low.position_mm.z, 30'000.0, 1e-6);
}

// ---------------------------------------------------------------- clippedFlyMove

constexpr double k_clear = k_free_fly_clearance_mm;

bool clear(GameMap const& map, Vec3d const& p) {
    return render3d::cameraPointClear(map, render3d::Vec3{p.x, p.y, p.z}, k_clear);
}

void expectSamePoint(Vec3d const& a, Vec3d const& b) {
    EXPECT_DOUBLE_EQ(a.x, b.x);
    EXPECT_DOUBLE_EQ(a.y, b.y);
    EXPECT_DOUBLE_EQ(a.z, b.z);
}

TEST(ClippedFlyMoveTest, AClearMoveReturnsTheTargetExactly) {
    GameMap const map = flatFloor();
    Vec3d const from{-2000.0, -1000.0, 2000.0};
    Vec3d const to{3000.0, 1500.0, 4000.0};
    ASSERT_TRUE(clear(map, from));
    expectSamePoint(clippedFlyMove(map, from, to, k_clear), to);
}

TEST(ClippedFlyMoveTest, AZeroMoveReturnsTheStart) {
    GameMap const map = flatFloor();
    Vec3d const from{500.0, -700.0, 1500.0};
    expectSamePoint(clippedFlyMove(map, from, from, k_clear), from);
}

TEST(ClippedFlyMoveTest, AVerticalDiveIntoTheFloorStopsClearAboveIt) {
    GameMap const map = flatFloor();
    Vec3d const from{0.0, 0.0, 3000.0};
    Vec3d const result = clippedFlyMove(map, from, Vec3d{0.0, 0.0, -1000.0}, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_LT(result.z, from.z);
    EXPECT_GE(result.z, k_clear);
    EXPECT_NEAR(result.x, 0.0, 1e-9);
    EXPECT_NEAR(result.y, 0.0, 1e-9);
}

TEST(ClippedFlyMoveTest, ADiagonalDiveIntoTheFloorKeepsItsHorizontalParts) {
    GameMap const map = flatFloor();
    Vec3d const from{-2000.0, -1000.0, 2000.0};
    Vec3d const to{3000.0, 1000.0, -1000.0};
    Vec3d const result = clippedFlyMove(map, from, to, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_GE(result.z, k_clear);
    EXPECT_NEAR(result.x, to.x, 1e-6);
    EXPECT_NEAR(result.y, to.y, 1e-6);
}

TEST(ClippedFlyMoveTest, AHeadOnMoveIntoAWallStopsShortOfIt) {
    // The divider is a solid wall along y = 0 rising from the floor to mid-cavern height.
    GameMap const map = halfHeightDivider();
    Vec3d const from{0.0, -3000.0, 1200.0};
    ASSERT_TRUE(clear(map, from));
    Vec3d const result = clippedFlyMove(map, from, Vec3d{0.0, 0.0, 1200.0}, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_GT(result.y, from.y);
    EXPECT_LT(result.y, 0.0);
    EXPECT_NEAR(result.x, from.x, 1e-9);
    EXPECT_NEAR(result.z, from.z, 1e-9);
}

TEST(ClippedFlyMoveTest, AnObliqueMoveIntoAWallSlidesAlongIt) {
    GameMap const map = halfHeightDivider();
    Vec3d const from{-2000.0, -3000.0, 1200.0};
    Vec3d const to{2000.0, 0.0, 1200.0};
    Vec3d const result = clippedFlyMove(map, from, to, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_LT(result.y, 0.0);
    EXPECT_NEAR(result.x, to.x, 1e-6);
    EXPECT_NEAR(result.z, from.z, 1e-9);
}

TEST(ClippedFlyMoveTest, ARiseIntoASlabUndersideStopsClearBelowIt) {
    // twoStackedGaps: the lower cavern [0, 3000] mm is capped by a solid slab.
    GameMap const map = twoStackedGaps();
    Vec3d const from{0.0, 0.0, 1500.0};
    ASSERT_TRUE(clear(map, from));
    Vec3d const result = clippedFlyMove(map, from, Vec3d{1000.0, 0.0, 3300.0}, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_GT(result.z, from.z);
    EXPECT_LE(result.z, 3000.0 - k_clear);
    EXPECT_NEAR(result.x, 1000.0, 1e-6);
}

TEST(ClippedFlyMoveTest, AStartThatIsNotClearReturnsTheTarget) {
    GameMap const map = flatFloor();
    Vec3d const from{0.0, 0.0, 50.0};
    ASSERT_FALSE(clear(map, from));
    Vec3d const to{0.0, 0.0, -2000.0};
    expectSamePoint(clippedFlyMove(map, from, to, k_clear), to);
}

TEST(ClippedFlyMoveTest, ALongMoveThroughAThinWallStopsAtTheWall) {
    GameMap const map = halfHeightDivider();
    Vec3d const from{0.0, -3000.0, 1200.0};
    Vec3d const to{0.0, 3000.0, 1200.0};
    ASSERT_TRUE(clear(map, to));
    Vec3d const result = clippedFlyMove(map, from, to, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_LT(result.y, 0.0);
}

TEST(ClippedFlyMoveTest, AMoveEndingJustAboveTheClearanceBandReachesItsTarget) {
    GameMap const map = flatFloor();
    Vec3d const from{0.0, 0.0, 2000.0};
    Vec3d const outside{0.0, 0.0, k_clear + 1.0};
    ASSERT_TRUE(clear(map, outside));
    expectSamePoint(clippedFlyMove(map, from, outside, k_clear), outside);

    Vec3d const inside{0.0, 0.0, k_clear - 1.0};
    ASSERT_FALSE(clear(map, inside));
    Vec3d const result = clippedFlyMove(map, from, inside, k_clear);
    EXPECT_TRUE(clear(map, result));
    EXPECT_GT(result.z, inside.z);
}

// ---------------------------------------------------------------- SpectatorCamera with a map

FlyInput diveInput() {
    FlyInput input;
    input.up = -1;
    input.boost = true;
    return input;
}

TEST(SpectatorCameraMapTest, FreeFlyIntoTheFloorStopsClearOfIt) {
    GameMap const map = flatFloor();
    CameraPose const start{{0.0, 0.0, 2000.0}, 0.0, 0.0};
    SpectatorCamera camera(start);
    for (int i = 0; i < 120; ++i) {
        SpectatorFrame const frame = camera.step({}, std::nullopt, CameraPose{}, diveInput(),
                                                 CameraTuning{}, 1.0 / 60.0, &map);
        ASSERT_TRUE(frame.camera_override.has_value());
        EXPECT_TRUE(clear(map, frame.camera_override->position_mm)) << "frame " << i;
    }
    EXPECT_LT(camera.pose().position_mm.z, start.position_mm.z);
    EXPECT_GE(camera.pose().position_mm.z, k_clear);
}

TEST(SpectatorCameraMapTest, WithoutAMapFreeFlyIsUnclipped) {
    CameraPose const start{{0.0, 0.0, 2000.0}, 0.0, 0.0};
    SpectatorCamera defaulted(start);
    SpectatorCamera explicit_null(start);
    for (int i = 0; i < 120; ++i) {
        (void)defaulted.step({}, std::nullopt, CameraPose{}, diveInput(), CameraTuning{},
                             1.0 / 60.0);
        (void)explicit_null.step({}, std::nullopt, CameraPose{}, diveInput(), CameraTuning{},
                                 1.0 / 60.0, nullptr);
    }
    EXPECT_LT(defaulted.pose().position_mm.z, 0.0);
    expectSamePoint(explicit_null.pose().position_mm, defaulted.pose().position_mm);
}

TEST(SpectatorCameraMapTest, TopViewIgnoresTheMap) {
    GameMap const map = flatFloor();
    SpectatorCamera camera(CameraPose{{0.0, 0.0, 2000.0}, 0.0, 0.0});
    camera.topView();
    CameraPose const top{{0.0, 0.0, -500.0}, 0.0, 0.0};
    SpectatorFrame const frame =
        camera.step({}, std::nullopt, top, FlyInput{}, CameraTuning{}, 1.0 / 60.0, &map);
    ASSERT_TRUE(frame.camera_override.has_value());
    expectSamePoint(frame.camera_override->position_mm, top.position_mm);
}

TEST(SpectatorCameraMapTest, FollowIgnoresTheMap) {
    GameMap const map = flatFloor();
    SpectatorCamera camera(CameraPose{{0.0, 0.0, 2000.0}, 0.0, 0.0});
    camera.followInstant(7, FollowView::k_third);
    CameraPose const destination{{0.0, 0.0, -500.0}, 0.0, 0.0};
    SpectatorFrame const frame = camera.step({makeAgent(7, 1)}, destination, CameraPose{},
                                             FlyInput{}, CameraTuning{}, 1.0 / 60.0, &map);
    EXPECT_EQ(frame.follow_id, std::optional<std::uint64_t>{7});
    expectSamePoint(camera.pose().position_mm, destination.position_mm);
}

// ---------------------------------------------------------------- FreeFly::stop and FlyTo closing

TEST(FreeFlyTest, StopForgetsTheBoostLatchSoTheNextPressRampsFromRest) {
    FreeFly fly;
    FlyInput input;
    input.forward = 1;
    input.boost = true;
    CameraPose pose = holdFor(fly, CameraPose{}, input, 2.0 * k_fly_ramp_s);
    input.boost = false;
    pose = holdFor(fly, pose, input, k_fly_ramp_s / 10.0, 6);
    fly.stop();
    pose = holdFor(fly, pose, input, k_fly_ramp_s / 2.0);
    EXPECT_NEAR(fly.velocityMps().x, fly.baseSpeedMps() / 2.0, 1e-6);
    pose = holdFor(fly, pose, input, k_fly_ramp_s / 2.0);
    EXPECT_NEAR(fly.velocityMps().x, fly.baseSpeedMps(), 1e-6);
}

// FlyTo::step's brake term sqrt(2 × accel × d / 1000) for d from `current` to `target`.
double brakeCap(CameraTuning const& tuning, CameraPose const& current, CameraPose const& target) {
    return std::sqrt(2.0 * tuning.flyto_accel_mps2 *
                     distanceMm(current.position_mm, target.position_mm) / 1000.0);
}

TEST(FlyToTest, ATargetThatStopsLowersTheSpeedByAtMostAccelPerStep) {
    CameraTuning const tuning;
    double const dt = 1.0 / 60.0;
    double const target_speed = tuning.flyto_max_speed_mps / 2.0;
    FlyTo fly_to;
    CameraPose current;
    CameraPose target{{1000.0, 0.0, 0.0}, 0.0, 0.0};
    // the brake term at the start of the last step
    double prev_cap = 0.0;
    for (int i = 0; i < 60 * 5; ++i) {
        target.position_mm.x += target_speed * 1000.0 * dt;
        prev_cap = brakeCap(tuning, current, target);
        current = fly_to.step(current, target, tuning, dt).pose;
    }
    // the chase runs at about the target's pace
    ASSERT_GT(fly_to.speedMps(), target_speed / 2.0);

    double prev_speed = fly_to.speedMps();
    for (int i = 0; i < 60 * 5; ++i) {
        double const cap = brakeCap(tuning, current, target);
        current = fly_to.step(current, target, tuning, dt).pose;
        double const allowed = tuning.flyto_accel_mps2 * dt + std::max(0.0, prev_cap - cap) + 1e-9;
        EXPECT_GE(fly_to.speedMps(), prev_speed - allowed) << "step " << i;
        prev_speed = fly_to.speedMps();
        prev_cap = cap;
    }
}

TEST(FlyToTest, AfterResetTheFirstStepHasNoClosingSpeedFromALongChase) {
    CameraTuning const tuning;
    double const dt = 1.0 / 60.0;
    FlyTo fly_to;
    CameraPose current;
    CameraPose target{{1000.0, 0.0, 0.0}, 0.0, 0.0};
    for (int i = 0; i < 60 * 3; ++i) {
        target.position_mm.x += tuning.flyto_max_speed_mps / 2.0 * 1000.0 * dt;
        current = fly_to.step(current, target, tuning, dt).pose;
    }
    fly_to.reset();
    double const d = 10.0;
    // accel × dt well above the brake cap at d
    double const big_dt = 1.0;
    (void)fly_to.step(CameraPose{}, CameraPose{{d, 0.0, 0.0}, 0.0, 0.0}, tuning, big_dt);
    EXPECT_LE(fly_to.speedMps(), std::sqrt(2.0 * tuning.flyto_accel_mps2 * d / 1000.0) + k_eps);
}

// ---------------------------------------------------------------- clippedTrackEye

// Whether `p` lies on the segment from `a` to `b` (within `tol` mm).
bool onSegment(Vec3d const& p, Vec3d const& a, Vec3d const& b, double tol = 1e-6) {
    Vec3d const ab = b - a;
    double const len2 = dot(ab, ab);
    double const t = std::clamp(dot(p - a, ab) / len2, 0.0, 1.0);
    return distanceMm(p, a + ab * t) <= tol;
}

// halfHeightDivider: a 400 mm wall along y = 0, z = [0, 2500], in a 5 m cavern.
Vec3d const k_open_target{0.0, -3000.0, 1200.0};

TEST(ClippedTrackEyeTest, AClearSegmentReturnsTheEyeExactly) {
    GameMap const map = halfHeightDivider();
    Vec3d const eye{2000.0, -5000.0, 2000.0};
    ASSERT_TRUE(clear(map, eye));
    ASSERT_TRUE(clear(map, k_open_target));
    expectSamePoint(clippedTrackEye(map, eye, k_open_target), eye);
}

TEST(ClippedTrackEyeTest, AnEyeInsideAWallIsPulledClearTowardTheTarget) {
    GameMap const map = halfHeightDivider();
    Vec3d const eye{0.0, 0.0, 1200.0};
    ASSERT_FALSE(clear(map, eye));
    Vec3d const result = clippedTrackEye(map, eye, k_open_target);
    EXPECT_TRUE(clear(map, result));
    EXPECT_TRUE(onSegment(result, k_open_target, eye));
    EXPECT_LT(distanceMm(result, k_open_target), distanceMm(eye, k_open_target));
}

TEST(ClippedTrackEyeTest, AnEyeBehindAWallEndsOnTheTargetsSide) {
    GameMap const map = halfHeightDivider();
    Vec3d const eye{0.0, 3000.0, 1200.0};
    ASSERT_TRUE(clear(map, eye));
    Vec3d const result = clippedTrackEye(map, eye, k_open_target);
    EXPECT_TRUE(clear(map, result));
    EXPECT_TRUE(onSegment(result, k_open_target, eye));
    EXPECT_LT(result.y, 0.0);
}

TEST(ClippedTrackEyeTest, ATargetInsideASolidLeavesTheEyeUnchanged) {
    GameMap const map = halfHeightDivider();
    Vec3d const target{0.0, 0.0, 1200.0};
    ASSERT_FALSE(clear(map, target));
    for (Vec3d const eye : {Vec3d{0.0, -3000.0, 1200.0}, Vec3d{0.0, 3000.0, 1200.0}}) {
        expectSamePoint(clippedTrackEye(map, eye, target), eye);
    }
}

}  // namespace
}  // namespace unbound::ui
