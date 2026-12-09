/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped demo_b example track through the app's loader and the shell's shot evaluator.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/app/replay_capture.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::app {
namespace {

constexpr char const* k_track_path = "tools/capture/examples/demo_b.track.ubd";
constexpr std::int64_t k_ms = 1'000'000;
constexpr double k_default_fov = 90.0;
constexpr double k_tol = 1e-6;

// Agent 0 standing still (prev == position) facing a quarter turn.
PlayerState standingAgent() {
    PlayerState a;
    a.spawn.agent_id = 0;
    a.spawn.suit_type = suit::SuitType::k_medium;
    Vec3Point<ExactLength> const p{exactLengthFromMm(-12000), exactLengthFromMm(34000),
                                   exactLengthFromMm(5000)};
    a.live.body.prev_position = p;
    a.live.body.position = p;
    a.live.look.view_yaw = 16384;
    return a;
}

Vec3d anchorOf(PlayerState const& a) {
    return Vec3d{static_cast<double>(toMillimeters(a.live.body.position.x)),
                 static_cast<double>(toMillimeters(a.live.body.position.y)),
                 static_cast<double>(toMillimeters(a.live.body.position.z))};
}

Vec3d centreOf(PlayerState const& a) {
    return anchorOf(a) +
           Vec3d{0.0, 0.0, suitCapsule(a.spawn.suit_type).heightMm().numerical_value_in(mm) / 2.0};
}

shell::CameraTrack loadExample() {
    CaptureTrackLoad const l = loadCaptureTrack(k_track_path);
    EXPECT_TRUE(l.error.empty()) << l.error;
    EXPECT_NE(l.track, nullptr);
    return l.track ? *l.track : shell::CameraTrack{};
}

TEST(DemoBTrackSmokeTest, TheExampleParsesToFollowOrbitLookAtAndPov) {
    shell::CameraTrack const t = loadExample();
    ASSERT_EQ(t.keys.size(), 4U);
    EXPECT_EQ(t.keys[0].rig, shell::TrackRig::k_follow);
    EXPECT_EQ(t.keys[1].rig, shell::TrackRig::k_orbit);
    EXPECT_EQ(t.keys[1].blend, shell::TrackBlend::k_smooth);
    EXPECT_EQ(t.keys[1].blend_ns, 500 * k_ms);
    EXPECT_EQ(t.keys[2].rig, shell::TrackRig::k_look_at);
    EXPECT_EQ(t.keys[2].fov_deg, std::optional<double>{70.0});
    EXPECT_EQ(t.keys[3].rig, shell::TrackRig::k_pov);
}

TEST(DemoBTrackSmokeTest, ItsShotsChaseSwingLookAtAndHandBackToThePov) {
    shell::CameraTrack const t = loadExample();
    ASSERT_EQ(t.keys.size(), 4U);
    PlayerState const agent = standingAgent();
    std::vector<PlayerState> const agents{agent};
    Vec3d const anchor = anchorOf(agent);
    Vec3d const centre = centreOf(agent);
    double const yaw = yawFromQuantum(agent.live.look.view_yaw);

    // 500 ms: the chase shot sits behind the agent.
    auto const chase =
        shell::cameraTrackShot(t, 500 * k_ms, agents, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(chase.has_value());
    Vec3d const off = chase->pose.position_mm - anchor;
    EXPECT_LT(off.x * std::cos(yaw) + off.y * std::sin(yaw), 0.0);

    // 1250 ms: halfway through the smooth swing, the eye is midway between follow and orbit eyes.
    shell::CameraKey const& follow = t.keys[0];
    shell::CameraKey const& orbit = t.keys[1];
    Vec3d const follow_eye = render::bodyFramePoint(anchor, yaw, follow.eye_mm);
    double const theta = (orbit.phase_deg + orbit.rate_deg_s * 0.25) * std::numbers::pi / 180.0;
    Vec3d const orbit_eye = centre + Vec3d{orbit.radius_mm * std::cos(theta),
                                           orbit.radius_mm * std::sin(theta), orbit.height_mm};
    auto const swing =
        shell::cameraTrackShot(t, 1250 * k_ms, agents, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(swing.has_value());
    Vec3d const mid = follow_eye + (orbit_eye - follow_eye) * 0.5;
    EXPECT_NEAR(swing->pose.position_mm.x, mid.x, k_tol);
    EXPECT_NEAR(swing->pose.position_mm.y, mid.y, k_tol);
    EXPECT_NEAR(swing->pose.position_mm.z, mid.z, k_tol);

    // 3000 ms: the wide shot looks at the agent's centre with fov 70.
    auto const wide =
        shell::cameraTrackShot(t, 3000 * k_ms, agents, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(wide.has_value());
    auto const want = render::lookAtCameraPose(t.keys[2].eye_mm, centre);
    ASSERT_TRUE(want.has_value());
    EXPECT_NEAR(wide->pose.yaw_rad, want->yaw_rad, k_tol);
    EXPECT_NEAR(wide->pose.pitch_rad, want->pitch_rad, k_tol);
    EXPECT_DOUBLE_EQ(wide->fov_deg, 70.0);

    // 3600 ms: pov, no shot.
    EXPECT_FALSE(
        shell::cameraTrackShot(t, 3600 * k_ms, agents, {}, tickFromNanos(0), 0.0, k_default_fov)
            .has_value());
}

}  // namespace
}  // namespace unbound::app
