/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/camera_track.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr double k_tol = 1e-6;
constexpr double k_default_fov = 90.0;
constexpr std::uint64_t k_agent = 4;
constexpr std::uint16_t k_quarter_turn = 16384;

CameraTrack track(std::string const& text) {
    CameraTrackParse const p = parseCameraTrack(text);
    EXPECT_TRUE(p.error.empty()) << p.line << ": " << p.error;
    EXPECT_TRUE(p.track.has_value());
    return p.track.value_or(CameraTrack{});
}

// Parses a one-key file and returns its key.
CameraKey onlyKey(std::string const& line) {
    CameraTrack const t = track(line);
    EXPECT_EQ(t.keys.size(), 1U) << line;
    return t.keys.empty() ? CameraKey{} : t.keys.front();
}

void expectError(std::string const& text, int line, std::string const& error) {
    CameraTrackParse const p = parseCameraTrack(text);
    EXPECT_FALSE(p.track.has_value()) << text;
    EXPECT_EQ(p.line, line) << text;
    EXPECT_EQ(p.error, error) << text;
}

void expectAccepted(std::string const& text) {
    CameraTrackParse const p = parseCameraTrack(text);
    EXPECT_TRUE(p.error.empty()) << text << " -> " << p.line << ": " << p.error;
    EXPECT_TRUE(p.track.has_value()) << text;
}

void expectRejected(std::string const& text) {
    CameraTrackParse const p = parseCameraTrack(text);
    EXPECT_FALSE(p.error.empty()) << text;
    EXPECT_FALSE(p.track.has_value()) << text;
}

void expectVecNear(Vec3d a, Vec3d b, double tol = k_tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectPoseNear(CameraPose const& a, CameraPose const& b) {
    expectVecNear(a.position_mm, b.position_mm);
    EXPECT_NEAR(a.yaw_rad, b.yaw_rad, k_tol);
    EXPECT_NEAR(a.pitch_rad, b.pitch_rad, k_tol);
}

Vec3d toMm(Vec3Point<ExactLength> const& p) {
    return Vec3d{static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
                 static_cast<double>(toMillimeters(p.z))};
}

PlayerState movingAgent(std::uint64_t id, std::uint16_t yaw) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.spawn.suit_type = suit::SuitType::k_heavy;
    a.live.body.prev_position = Vec3Point<ExactLength>{
        exactLengthFromMm(1000), exactLengthFromMm(2000), exactLengthFromMm(300)};
    a.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(1600), exactLengthFromMm(1200),
                                                  exactLengthFromMm(500)};
    a.live.look.view_yaw = yaw;
    return a;
}

Vec3d anchorOf(PlayerState const& a, double frac) {
    return toMm(lerpPoint(a.live.body.prev_position, a.live.body.position, frac));
}

Vec3d centreOf(PlayerState const& a, double frac) {
    double const half = suitCapsule(a.spawn.suit_type).heightMm().numerical_value_in(mm) / 2.0;
    return anchorOf(a, frac) + Vec3d{0.0, 0.0, half};
}

// --- parseCameraTrack: the five forms, each field as written.

TEST(ParseCameraTrackTest, PoseKeyReturnsEachFieldAsWritten) {
    CameraKey const k = onlyKey("pose @120 eye 1,-2.5,3 at -4,5,-6.25 fov 60");
    EXPECT_EQ(k.rig, TrackRig::k_pose);
    EXPECT_EQ(k.at_ns, 120 * k_ms);
    EXPECT_EQ(k.blend, TrackBlend::k_cut);
    EXPECT_EQ(k.blend_ns, 0);
    expectVecNear(k.eye_mm, Vec3d{1.0, -2.5, 3.0}, 0.0);
    expectVecNear(k.at_mm, Vec3d{-4.0, 5.0, -6.25}, 0.0);
    EXPECT_EQ(k.fov_deg, std::optional<double>{60.0});
    EXPECT_EQ(k.line, 1);
}

TEST(ParseCameraTrackTest, FollowKeyReturnsItsAgentAndBodyFrameOffsets) {
    CameraKey const k = onlyKey("follow @0 18446744073709551615 eye 0,-3500,1800 at 0,3000,1000");
    EXPECT_EQ(k.rig, TrackRig::k_follow);
    EXPECT_EQ(k.agent_id, 18446744073709551615ULL);
    expectVecNear(k.eye_mm, Vec3d{0.0, -3500.0, 1800.0}, 0.0);
    expectVecNear(k.at_mm, Vec3d{0.0, 3000.0, 1000.0}, 0.0);
    EXPECT_FALSE(k.fov_deg.has_value());
}

TEST(ParseCameraTrackTest, OrbitKeyReturnsItsParametersWithPhaseDefaultingToZero) {
    CameraKey const a = onlyKey("orbit @10 7 radius 4000 height -100 rate -45.5");
    EXPECT_EQ(a.rig, TrackRig::k_orbit);
    EXPECT_EQ(a.agent_id, 7U);
    EXPECT_DOUBLE_EQ(a.radius_mm, 4000.0);
    EXPECT_DOUBLE_EQ(a.height_mm, -100.0);
    EXPECT_DOUBLE_EQ(a.rate_deg_s, -45.5);
    EXPECT_DOUBLE_EQ(a.phase_deg, 0.0);
    EXPECT_FALSE(a.fov_deg.has_value());
    CameraKey const b = onlyKey("orbit @10 7 radius 4000 height 1000 rate 45 phase 180 fov 75");
    EXPECT_DOUBLE_EQ(b.phase_deg, 180.0);
    EXPECT_EQ(b.fov_deg, std::optional<double>{75.0});
}

TEST(ParseCameraTrackTest, LookAtKeyReturnsItsAgentAndWorldEye) {
    CameraKey const k = onlyKey("look_at @2500 3 eye -184553,-469373,102036 fov 70");
    EXPECT_EQ(k.rig, TrackRig::k_look_at);
    EXPECT_EQ(k.agent_id, 3U);
    expectVecNear(k.eye_mm, Vec3d{-184553.0, -469373.0, 102036.0}, 0.0);
    EXPECT_EQ(k.fov_deg, std::optional<double>{70.0});
}

TEST(ParseCameraTrackTest, PovKeyIsJustATime) {
    CameraKey const k = onlyKey("pov @3500");
    EXPECT_EQ(k.rig, TrackRig::k_pov);
    EXPECT_EQ(k.at_ns, 3500 * k_ms);
    EXPECT_EQ(k.blend, TrackBlend::k_cut);
}

TEST(ParseCameraTrackTest, EachBlendIsReadWithItsDuration) {
    CameraTrack const t = track(
        "pose @0 eye 0,0,0 at 1,0,0\n"
        "pose @100 cut eye 0,0,0 at 1,0,0\n"
        "pose @200 linear 50 eye 0,0,0 at 1,0,0\n"
        "pose @300 smooth 70 eye 0,0,0 at 1,0,0\n");
    ASSERT_EQ(t.keys.size(), 4U);
    EXPECT_EQ(t.keys[0].blend, TrackBlend::k_cut);
    EXPECT_EQ(t.keys[0].blend_ns, 0);
    EXPECT_EQ(t.keys[1].blend, TrackBlend::k_cut);
    EXPECT_EQ(t.keys[1].blend_ns, 0);
    EXPECT_EQ(t.keys[2].blend, TrackBlend::k_linear);
    EXPECT_EQ(t.keys[2].blend_ns, 50 * k_ms);
    EXPECT_EQ(t.keys[3].blend, TrackBlend::k_smooth);
    EXPECT_EQ(t.keys[3].blend_ns, 70 * k_ms);
}

TEST(ParseCameraTrackTest, CommentsBlankLinesTabsAndCrlfAreSkippedButCounted) {
    CameraTrack const t = track(
        "# a header comment\r\n"
        "\r\n"
        "pose\t@0  eye 1,2,3\tat 4,5,6   # trailing comment\r\n"
        "   \t\n"
        "# another\n"
        "pov @100\r\n");
    ASSERT_EQ(t.keys.size(), 2U);
    EXPECT_EQ(t.keys[0].line, 3);
    expectVecNear(t.keys[0].at_mm, Vec3d{4.0, 5.0, 6.0}, 0.0);
    EXPECT_EQ(t.keys[1].line, 6);
    EXPECT_EQ(t.keys[1].rig, TrackRig::k_pov);
}

// --- parseCameraTrack: boundaries.

TEST(ParseCameraTrackTest, TimeMustBeANonNegativeMultipleOfTenWholeToken) {
    expectAccepted("pov @0");
    expectAccepted("pov @10");
    expectRejected("pov @5");
    expectRejected("pov @-10");
    expectRejected("pov @");
    expectRejected("pov @1e3");
    expectRejected("pov @+10");
}

TEST(ParseCameraTrackTest, BlendDurationMustBeAPositiveMultipleOfTen) {
    std::string const first = "pose @0 eye 0,0,0 at 1,0,0\n";
    expectAccepted(first + "pose @100 linear 10 eye 0,0,0 at 1,0,0");
    expectRejected(first + "pose @100 linear 0 eye 0,0,0 at 1,0,0");
    expectRejected(first + "pose @100 smooth 15 eye 0,0,0 at 1,0,0");
}

TEST(ParseCameraTrackTest, FovMustLieInTheHardFovRange) {
    std::string const base = "pose @0 eye 0,0,0 at 1,0,0 fov ";
    expectAccepted(base + std::to_string(render::k_fov_hard_min_deg));
    expectAccepted(base + std::to_string(render::k_fov_hard_max_deg));
    expectRejected(base + std::to_string(render::k_fov_hard_min_deg - 0.01));
    expectRejected(base + std::to_string(render::k_fov_hard_max_deg + 0.01));
    expectRejected(base + "nan");
}

TEST(ParseCameraTrackTest, RadiusMustBePositive) {
    expectAccepted("orbit @0 1 radius 0.01 height 0 rate 0");
    expectRejected("orbit @0 1 radius 0 height 0 rate 0");
    expectRejected("orbit @0 1 radius -1 height 0 rate 0");
    expectRejected("orbit @0 1 radius inf height 0 rate 0");
}

TEST(ParseCameraTrackTest, PointsNeedThreeFiniteParts) {
    expectAccepted("pose @0 eye -1,-2,-3 at 1,0,0");
    expectRejected("pose @0 eye 1,2 at 1,0,0");
    expectRejected("pose @0 eye 1,2,3,4 at 1,0,0");
    expectRejected("pose @0 eye nan,0,0 at 1,0,0");
    expectRejected("pose @0 eye 0,inf,0 at 1,0,0");
}

TEST(ParseCameraTrackTest, ABlendMayEndExactlyAtTheNextKeyButNotAfterIt) {
    std::string const head =
        "pose @0 eye 0,0,0 at 1,0,0\n"
        "pose @100 linear 100 eye 0,0,0 at 1,0,0\n";
    expectAccepted(head + "pov @200");
    expectRejected(head + "pov @190");
}

TEST(ParseCameraTrackTest, EqualKeyTimesAreRejected) { expectRejected("pov @100\npov @100"); }

// --- parseCameraTrack: one case per documented message.

TEST(ParseCameraTrackTest, AnEmptyOrCommentOnlyFileHasNoCameraKeyAtLineZero) {
    expectError("", 0, "the track has no camera key");
    expectError("# only a comment\n\n   \n", 0, "the track has no camera key");
}

TEST(ParseCameraTrackTest, ErrorMessagesNameTheirLine) {
    std::string const ok = "pose @0 eye 0,0,0 at 1,0,0\n";
    expectError("# c\ncamera @0", 2, "unknown key 'camera'");
    expectError("pose eye 0,0,0 at 1,0,0", 1, "pose needs @<ms>");
    expectError("pov", 1, "pov needs @<ms>");
    expectError(ok + "pose @100 linear", 2, "linear needs a duration");
    expectError(ok + "pose @100 smooth 15 eye 0,0,0 at 1,0,0", 2, "invalid smooth duration '15'");
    expectError("follow @0", 1, "follow needs an agent id");
    expectError("orbit @0 x7 radius 1 height 1 rate 1", 1, "invalid agent id 'x7'");
    expectError("pose @0 at 1,0,0", 1, "pose needs 'eye'");
    expectError("pose @0 eye 0,0,0", 1, "pose needs 'at'");
    expectError("pose @0 eye", 1, "pose needs 'eye'");
    expectError("orbit @0 1 height 1 rate 1", 1, "orbit needs 'radius'");
    expectError("orbit @0 1 radius 1 rate 1", 1, "orbit needs 'height'");
    expectError("orbit @0 1 radius 1 height 1", 1, "orbit needs 'rate'");
    expectError("pose @0 eye 1,2 at 1,0,0", 1, "invalid point '1,2'");
    expectError("orbit @0 1 radius 0 height 1 rate 1", 1, "invalid radius '0'");
    expectError("orbit @0 1 radius 1 height x rate 1", 1, "invalid height 'x'");
    expectError("orbit @0 1 radius 1 height 1 rate y", 1, "invalid rate 'y'");
    expectError("orbit @0 1 radius 1 height 1 rate 1 phase z", 1, "invalid phase 'z'");
    expectError("pose @0 eye 0,0,0 at 1,0,0 fov 9.99", 1, "invalid fov '9.99'");
    expectError("pose @0 eye 0,0,0 at 1,0,0 extra", 1, "unexpected 'extra'");
    expectError("pov @0 7 fov", 1, "unexpected 'fov'");
    expectError("pov @0 cut", 1, "invalid agent id 'cut'");
    expectError(ok + "\npov @0", 3, "time 0 is not after the previous key's 0");
    expectError(ok + "pose @100 linear 100 eye 0,0,0 at 1,0,0\npov @150", 3,
                "key at 150 starts before the blend of line 2 ends at 200");
    expectError("pov @0\npose @100 linear 50 eye 0,0,0 at 1,0,0", 2,
                "a blend cannot start from pov");
}

TEST(ParseCameraTrackTest, ABadTimeNamesItsWholeTokenWithTheAt) {
    expectError("pov @5", 1, "invalid time '@5'");
    expectError("pov @-10", 1, "invalid time '@-10'");
    expectError("pov @", 1, "invalid time '@'");
}

TEST(ParseCameraTrackTest, ATrailingPhaseOrFovWithoutAValueNeedsIt) {
    expectError("orbit @0 1 radius 1 height 1 rate 1 phase", 1, "orbit needs 'phase'");
    expectError("pose @0 eye 0,0,0 at 1,0,0 fov", 1, "pose needs 'fov'");
}

TEST(ParseCameraTrackTest, TimesAndBlendEndsBeyondTheInt64NsRangeAreInvalid) {
    // INT64_MAX ns is 9223372036854.775807 ms.
    expectAccepted("pov @9223372036850");
    expectError("pov @9223372036860", 1, "invalid time '@9223372036860'");
    std::string const first = "pose @0 eye 0,0,0 at 1,0,0\n";
    expectAccepted(first + "pose @9223372036840 linear 10 eye 0,0,0 at 1,0,0");
    expectError(first + "pose @9223372036850 linear 10 eye 0,0,0 at 1,0,0", 2,
                "invalid linear duration '10'");
    expectError(first + "pose @1000 smooth 9223372036850 eye 0,0,0 at 1,0,0", 2,
                "invalid smooth duration '9223372036850'");
}

TEST(ParseCameraTrackTest, TheFirstFailureTopToBottomWins) {
    expectError("pose @0 eye 1,2 at x\nnope @0", 1, "invalid point '1,2'");
}

// --- cameraTrackShot.

TEST(CameraTrackShotTest, BeforeTheFirstKeyThereIsNoShot) {
    CameraTrack const t = track("pose @100 eye 0,0,0 at 1000,0,0");
    EXPECT_FALSE(cameraTrackShot(t, 100 * k_ms - 1, {}, {}, tickFromNanos(0), 0.0, k_default_fov)
                     .has_value());
    EXPECT_TRUE(
        cameraTrackShot(t, 100 * k_ms, {}, {}, tickFromNanos(0), 0.0, k_default_fov).has_value());
}

TEST(CameraTrackShotTest, PoseLooksFromEyeAtTargetWithTheDefaultFovWhenUnset) {
    CameraTrack const t = track("pose @0 eye 100,-200,300 at 4000,5000,-600");
    auto const shot = cameraTrackShot(t, 0, {}, {}, tickFromNanos(0), 0.0, 77.0);
    ASSERT_TRUE(shot.has_value());
    auto const want = render::lookAtCameraPose({100.0, -200.0, 300.0}, {4000.0, 5000.0, -600.0});
    ASSERT_TRUE(want.has_value());
    expectPoseNear(shot->pose, *want);
    EXPECT_DOUBLE_EQ(shot->fov_deg, 77.0);
}

TEST(CameraTrackShotTest, AKeyFovOverridesTheDefault) {
    CameraTrack const t = track("pose @0 eye 0,0,0 at 1000,0,0 fov 55");
    auto const shot = cameraTrackShot(t, 0, {}, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(shot.has_value());
    EXPECT_DOUBLE_EQ(shot->fov_deg, 55.0);
}

TEST(CameraTrackShotTest, FollowMovesWithTheInterpolatedAnchorAndTheViewYaw) {
    CameraTrack const t = track("follow @0 4 eye 300,-3500,1800 at 0,3000,1000");
    for (std::uint16_t const yaw : {std::uint16_t{0}, k_quarter_turn}) {
        PlayerState const agent = movingAgent(k_agent, yaw);
        std::vector<PlayerState> const agents{movingAgent(9, 0), agent};
        for (double const frac : {0.0, 0.5, 1.0}) {
            auto const shot =
                cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), frac, k_default_fov);
            ASSERT_TRUE(shot.has_value());
            Vec3d const anchor = anchorOf(agent, frac);
            double const y = yawFromQuantum(yaw);
            Vec3d const eye = render::bodyFramePoint(anchor, y, {300.0, -3500.0, 1800.0});
            Vec3d const at = render::bodyFramePoint(anchor, y, {0.0, 3000.0, 1000.0});
            auto const want = render::lookAtCameraPose(eye, at);
            ASSERT_TRUE(want.has_value());
            expectPoseNear(shot->pose, *want);
        }
    }
    // The anchor really moves between frac 0 and 1.
    std::vector<PlayerState> const agents{movingAgent(k_agent, 0)};
    auto const a = cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), 0.0, k_default_fov);
    auto const b = cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), 1.0, k_default_fov);
    ASSERT_TRUE(a && b);
    EXPECT_GT(std::abs(a->pose.position_mm.x - b->pose.position_mm.x), 1.0);
}

struct OrbitSample {
    Vec3d eye;
    Vec3d centre;
    CameraPose pose;
};

OrbitSample orbitAt(CameraTrack const& t, std::int64_t ns, double frac) {
    PlayerState const agent = movingAgent(k_agent, k_quarter_turn);
    auto const shot = cameraTrackShot(t, ns, {agent}, {}, tickFromNanos(0), frac, k_default_fov);
    EXPECT_TRUE(shot.has_value());
    CameraPose const pose = shot.value_or(CameraTrackShot{}).pose;
    return {pose.position_mm, centreOf(agent, frac), pose};
}

double horizontalAngleDeg(OrbitSample const& s) {
    return std::atan2(s.eye.y - s.centre.y, s.eye.x - s.centre.x) * 180.0 / std::numbers::pi;
}

double wrapDeg(double d) { return std::remainder(d, 360.0); }

TEST(CameraTrackShotTest, OrbitCirclesTheCentreAtItsRadiusHeightAndRate) {
    CameraTrack const t = track("orbit @100 4 radius 4000 height 1000 rate 45");
    OrbitSample const s0 = orbitAt(t, 100 * k_ms, 0.5);
    OrbitSample const s1 = orbitAt(t, 1100 * k_ms, 0.5);
    for (OrbitSample const& s : {s0, s1}) {
        EXPECT_NEAR(std::hypot(s.eye.x - s.centre.x, s.eye.y - s.centre.y), 4000.0, 1e-6);
        EXPECT_NEAR(s.eye.z - s.centre.z, 1000.0, 1e-6);
        auto const want = render::lookAtCameraPose(s.eye, s.centre);
        ASSERT_TRUE(want.has_value());
        expectPoseNear(s.pose, *want);
    }
    EXPECT_NEAR(wrapDeg(horizontalAngleDeg(s1) - horizontalAngleDeg(s0)), 45.0, 1e-6);
}

TEST(CameraTrackShotTest, OrbitPhaseRotatesTheStart) {
    CameraTrack const a = track("orbit @0 4 radius 4000 height 0 rate 30");
    CameraTrack const b = track("orbit @0 4 radius 4000 height 0 rate 30 phase 90");
    for (std::int64_t const ns : {std::int64_t{0}, 700 * k_ms}) {
        EXPECT_NEAR(wrapDeg(horizontalAngleDeg(orbitAt(b, ns, 0.0)) -
                            horizontalAngleDeg(orbitAt(a, ns, 0.0))),
                    90.0, 1e-6);
    }
}

TEST(CameraTrackShotTest, LookAtLooksFromItsEyeAtTheAgentsCentre) {
    CameraTrack const t = track("look_at @0 4 eye -5000,7000,9000");
    PlayerState const agent = movingAgent(k_agent, 0);
    for (double const frac : {0.0, 0.5, 1.0}) {
        auto const shot = cameraTrackShot(t, 0, {agent}, {}, tickFromNanos(0), frac, k_default_fov);
        ASSERT_TRUE(shot.has_value());
        auto const want =
            render::lookAtCameraPose({-5000.0, 7000.0, 9000.0}, centreOf(agent, frac));
        ASSERT_TRUE(want.has_value());
        expectPoseNear(shot->pose, *want);
    }
}

// Two pose keys: A (eye 0,0,0 -> 0,1000,0, fov 60) then B at 1000 ms blending over 1000 ms.
CameraTrack blendTrack(std::string const& blend) {
    return track(
        "pose @0 eye 0,0,0 at 0,1000,0 fov 60\n"
        "pose @1000 " +
        blend + " eye 2000,0,400 at 2000,1000,800 fov 100\n");
}

CameraTrackShot shotAt(CameraTrack const& t, std::int64_t ns) {
    auto const s = cameraTrackShot(t, ns, {}, {}, tickFromNanos(0), 0.0, k_default_fov);
    EXPECT_TRUE(s.has_value()) << ns;
    return s.value_or(CameraTrackShot{});
}

CameraPose lookAt(Vec3d eye, Vec3d at) {
    return render::lookAtCameraPose(eye, at).value_or(CameraPose{});
}

TEST(CameraTrackShotTest, ABlendStartsOnThePreviousShotAndEndsOnTheCurrentOne) {
    for (std::string const blend : {"linear 1000", "smooth 1000"}) {
        CameraTrack const t = blendTrack(blend);
        CameraTrackShot const start = shotAt(t, 1000 * k_ms);
        expectPoseNear(start.pose, lookAt({0, 0, 0}, {0, 1000, 0}));
        EXPECT_NEAR(start.fov_deg, 60.0, k_tol);
        for (std::int64_t const ns : {2000 * k_ms, 2500 * k_ms}) {
            CameraTrackShot const end = shotAt(t, ns);
            expectPoseNear(end.pose, lookAt({2000, 0, 400}, {2000, 1000, 800}));
            EXPECT_NEAR(end.fov_deg, 100.0, k_tol);
        }
    }
}

TEST(CameraTrackShotTest, LinearBlendAtHalfwayIsTheMidpoint) {
    CameraTrackShot const mid = shotAt(blendTrack("linear 1000"), 1500 * k_ms);
    expectPoseNear(mid.pose, lookAt({1000, 0, 200}, {1000, 1000, 400}));
    EXPECT_NEAR(mid.fov_deg, 80.0, k_tol);
}

TEST(CameraTrackShotTest, SmoothBlendMatchesLinearAtHalfwayAndUsesSmoothstepElsewhere) {
    CameraTrack const smooth = blendTrack("smooth 1000");
    CameraTrackShot const mid_s = shotAt(smooth, 1500 * k_ms);
    CameraTrackShot const mid_l = shotAt(blendTrack("linear 1000"), 1500 * k_ms);
    expectPoseNear(mid_s.pose, mid_l.pose);
    EXPECT_NEAR(mid_s.fov_deg, mid_l.fov_deg, k_tol);

    double const w = 0.25 * 0.25 * (3.0 - 2.0 * 0.25);
    CameraTrackShot const q = shotAt(smooth, 1250 * k_ms);
    expectPoseNear(q.pose,
                   lookAt(Vec3d{2000, 0, 400} * w, Vec3d{0, 1000, 0} + Vec3d{2000, 0, 800} * w));
    EXPECT_NEAR(q.fov_deg, 60.0 + 40.0 * w, k_tol);
}

TEST(CameraTrackShotTest, ACutSwitchesExactlyAtItsTime) {
    CameraTrack const t = blendTrack("cut");
    CameraTrackShot const before = shotAt(t, 1000 * k_ms - 1);
    CameraTrackShot const at = shotAt(t, 1000 * k_ms);
    expectPoseNear(before.pose, lookAt({0, 0, 0}, {0, 1000, 0}));
    EXPECT_DOUBLE_EQ(before.fov_deg, 60.0);
    expectPoseNear(at.pose, lookAt({2000, 0, 400}, {2000, 1000, 800}));
    EXPECT_DOUBLE_EQ(at.fov_deg, 100.0);
}

TEST(CameraTrackShotTest, AnUnsetFovBlendsFromTheDefault) {
    CameraTrack const t = track(
        "pose @0 eye 0,0,0 at 0,1000,0\n"
        "pose @1000 linear 1000 eye 0,0,0 at 0,1000,0 fov 50\n");
    auto const s = cameraTrackShot(t, 1500 * k_ms, {}, {}, tickFromNanos(0), 0.0, 90.0);
    ASSERT_TRUE(s.has_value());
    EXPECT_NEAR(s->fov_deg, 70.0, k_tol);
}

TEST(CameraTrackShotTest, AnAbsentAgentDuringABlendGivesThePreviousShot) {
    CameraTrack const t = track(
        "pose @0 eye 0,0,0 at 0,1000,0 fov 60\n"
        "look_at @1000 smooth 1000 99 eye 5000,0,0 fov 100\n");
    std::vector<PlayerState> const agents{movingAgent(k_agent, 0)};
    auto const s =
        cameraTrackShot(t, 1300 * k_ms, agents, {}, tickFromNanos(0), 0.5, k_default_fov);
    ASSERT_TRUE(s.has_value());
    expectPoseNear(s->pose, lookAt({0, 0, 0}, {0, 1000, 0}));
    EXPECT_NEAR(s->fov_deg, 60.0, k_tol);
}

TEST(CameraTrackShotTest, AnAbsentAgentWithoutABlendGivesNoShot) {
    CameraTrack const t = track("follow @0 99 eye 0,-1000,0 at 0,1000,0");
    std::vector<PlayerState> const agents{movingAgent(k_agent, 0)};
    EXPECT_FALSE(
        cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), 0.5, k_default_fov).has_value());
    EXPECT_FALSE(cameraTrackShot(t, 0, {}, {}, tickFromNanos(0), 0.5, k_default_fov).has_value());
}

TEST(CameraTrackShotTest, PovGivesNoShot) {
    CameraTrack const t = track("pose @0 eye 0,0,0 at 1000,0,0\npov @1000");
    EXPECT_TRUE(cameraTrackShot(t, 1000 * k_ms - 1, {}, {}, tickFromNanos(0), 0.0, k_default_fov)
                    .has_value());
    EXPECT_FALSE(
        cameraTrackShot(t, 1000 * k_ms, {}, {}, tickFromNanos(0), 0.0, k_default_fov).has_value());
    EXPECT_FALSE(
        cameraTrackShot(t, 9000 * k_ms, {}, {}, tickFromNanos(0), 0.0, k_default_fov).has_value());
}

TEST(CameraTrackShotTest, AnEyeUnderOneMillimetreFromItsTargetGivesNoShot) {
    CameraTrack const t = track("pose @0 eye 10,10,10 at 10.5,10,10");
    EXPECT_FALSE(cameraTrackShot(t, 0, {}, {}, tickFromNanos(0), 0.0, k_default_fov).has_value());
}

// --- displayedRecordingNs.

TEST(DisplayedRecordingNsTest, IsThePositionLessOneTickPlusTheRoundedFraction) {
    PlaybackView pb;
    pb.active = true;
    pb.position_ns = 5'000'000'000;
    for (double const frac : {0.0, 0.5, 1.0}) {
        EXPECT_EQ(displayedRecordingNs(pb, frac),
                  pb.position_ns - k_physics_tick_ns +
                      std::llround(frac * static_cast<double>(k_physics_tick_ns)))
            << frac;
    }
    EXPECT_EQ(displayedRecordingNs(pb, 1.0), pb.position_ns);
}

// --- speed lines.

TEST(CameraTrackSpeedTest, SpeedLinesFillSpeedKeysInFileOrderBetweenCameraKeys) {
    CameraTrack const t = track(
        "speed @0 50\n"
        "pov @0\n"
        "speed @100 25 ramp 300\n"
        "pov @200\n"
        "speed @500 100\n");
    ASSERT_EQ(t.speed_keys.size(), 3U);
    EXPECT_EQ(t.speed_keys[0], (replay::SpeedKey{0, 50, 0}));
    EXPECT_EQ(t.speed_keys[1], (replay::SpeedKey{100 * k_ms, 25, 300 * k_ms}));
    EXPECT_EQ(t.speed_keys[2], (replay::SpeedKey{500 * k_ms, 100, 0}));
    EXPECT_EQ(t.keys.size(), 2U);
}

TEST(CameraTrackSpeedTest, ATrackWithoutSpeedLinesHasNoSpeedKeys) {
    EXPECT_TRUE(track("pov @0\n").speed_keys.empty());
}

TEST(CameraTrackSpeedTest, PercentAtTheRangeEndsIsAccepted) {
    std::string const step = std::to_string(k_playback_speed_step_percent);
    std::string const max = std::to_string(k_playback_speed_max_percent);
    EXPECT_EQ(track("pov @0\nspeed @0 " + step + "\n").speed_keys.at(0).percent,
              k_playback_speed_step_percent);
    EXPECT_EQ(track("pov @0\nspeed @0 " + max + "\n").speed_keys.at(0).percent,
              k_playback_speed_max_percent);
}

TEST(CameraTrackSpeedTest, PercentOutsideTheRangeOffTheStepOrSignedIsRejected) {
    for (std::string const bad : {"0", "3", "405", "-5", "+5", "50x", "5.0"}) {
        expectError("pov @0\nspeed @0 " + bad + "\n", 2, "invalid percent '" + bad + "'");
    }
}

TEST(CameraTrackSpeedTest, RampOfTenMsIsAcceptedAndZeroOrOffGridRejected) {
    EXPECT_EQ(track("pov @0\nspeed @0 50 ramp 10\n").speed_keys.at(0).ramp_ns, 10 * k_ms);
    expectError("pov @0\nspeed @0 50 ramp 0\n", 2, "invalid ramp duration '0'");
    expectError("pov @0\nspeed @0 50 ramp 15\n", 2, "invalid ramp duration '15'");
}

TEST(CameraTrackSpeedTest, ARampEndingExactlyAtTheNextSpeedKeyIsAcceptedLaterIsRejected) {
    expectAccepted("pov @0\nspeed @100 25 ramp 300\nspeed @400 100\n");
    expectError("pov @0\nspeed @100 25 ramp 310\nspeed @400 100\n", 3,
                "speed key at 400 starts before the ramp of line 2 ends at 410");
}

TEST(CameraTrackSpeedTest, EqualSpeedTimesAreRejected) {
    expectError("pov @0\nspeed @100 25\nspeed @100 50\n", 3,
                "speed time 100 is not after the previous speed key's 100");
}

TEST(CameraTrackSpeedTest, ASpeedKeyAtACameraKeysTimeIsAccepted) {
    expectAccepted("pov @0\nspeed @0 50\npov @100\nspeed @100 25\n");
}

TEST(CameraTrackSpeedTest, CameraAndSpeedKeysAreOrderedIndependently) {
    // A speed key later than a following camera key, and vice versa.
    expectAccepted("pov @0\nspeed @500 50\npov @100\nspeed @600 25\n");
    // The camera ordering message is unchanged and ignores speed keys.
    expectError("pov @100\nspeed @50 50\npov @100\n", 3,
                "time 100 is not after the previous key's 100");
}

TEST(CameraTrackSpeedTest, ASpeedOnlyFileHasNoCameraKey) {
    expectError("speed @0 50\nspeed @100 25 ramp 100\n", 0, "the track has no camera key");
}

TEST(CameraTrackSpeedTest, EachSpeedMessageOnItsLine) {
    expectError("pov @0\nspeed\n", 2, "speed needs @<ms>");
    expectError("pov @0\nspeed 100 50\n", 2, "speed needs @<ms>");
    expectError("pov @0\nspeed @5 50\n", 2, "invalid time '@5'");
    expectError("pov @0\n\nspeed @100\n", 3, "speed needs a percent");
    expectError("pov @0\nspeed @100 fast\n", 2, "invalid percent 'fast'");
    expectError("pov @0\nspeed @100 50 ramp\n", 2, "ramp needs a duration");
    expectError("pov @0\nspeed @100 50 ramp x\n", 2, "invalid ramp duration 'x'");
    expectError("pov @0\nspeed @100 50 slow\n", 2, "unexpected 'slow'");
    expectError("pov @0\nspeed @100 50 ramp 10 more\n", 2, "unexpected 'more'");
    expectError("pov @0\nspeed @200 50\nspeed @100 25\n", 3,
                "speed time 100 is not after the previous speed key's 200");
    expectError("pov @0\nspeed @0 50 ramp 200\npov @50\nspeed @100 25\n", 4,
                "speed key at 100 starts before the ramp of line 2 ends at 200");
}

TEST(CameraTrackSpeedTest, ARampWhoseEndOverflowsIsAnInvalidRampDuration) {
    expectError("pov @0\nspeed @9223372036000 50 ramp 1000\n", 2, "invalid ramp duration '1000'");
}

TEST(CameraTrackSpeedTest, ARampAtTheMaximumIsAcceptedAndOneStepLongerIsRejected) {
    std::int64_t const max_ms = k_max_speed_ramp_ns / k_ms;
    std::string const at_max = std::to_string(max_ms);
    EXPECT_EQ(track("pov @0\nspeed @0 50 ramp " + at_max + "\n").speed_keys.at(0).ramp_ns,
              k_max_speed_ramp_ns);
    // The smallest longer ramp the grammar can write is 10 ms over (durations are multiples of 10):
    // on the grid, so only the bound rejects it.
    std::string const over = std::to_string(max_ms + 10);
    ASSERT_EQ((max_ms + 10) % 10, 0);
    expectError("pov @0\nspeed @0 50 ramp " + over + "\n", 2,
                "invalid ramp duration '" + over + "'");
    // 1 ms over is off the 10 ms grid as well, so the grid alone rejects it.
    std::string const one_ms_over = std::to_string(max_ms + 1);
    expectError("pov @0\nspeed @0 50 ramp " + one_ms_over + "\n", 2,
                "invalid ramp duration '" + one_ms_over + "'");
}

TEST(ParseCameraTrackTest, ACameraBlendLongerThanTheSpeedRampBoundIsAccepted) {
    std::string const over = std::to_string((k_max_speed_ramp_ns / k_ms) + 10);
    for (std::string const blend : {"linear", "smooth"}) {
        CameraTrack const t = track("pose @0 eye 0,0,0 at 1,0,0\npose @1000 " + blend + " " + over +
                                    " eye 0,0,0 at 1,0,0\n");
        ASSERT_EQ(t.keys.size(), 2U) << blend;
        EXPECT_EQ(t.keys[1].blend_ns, k_max_speed_ramp_ns + (10 * k_ms)) << blend;
    }
}

// trackSpeedPercent

CameraTrack speedTrack(std::string const& speed_lines) {
    CameraTrackParse const p = parseCameraTrack("pose @0 eye 0,0,0 at 1000,0,0\n" + speed_lines);
    EXPECT_TRUE(p.track.has_value()) << p.error;
    return p.track.value_or(CameraTrack{});
}

TEST(TrackSpeedPercentTest, ATrackWithoutSpeedKeysAsksForNoSpeed) {
    CameraTrack const t = speedTrack("");
    for (std::int64_t const ms : {0, 500, 5000}) {
        EXPECT_EQ(trackSpeedPercent(t, ms * 1'000'000), std::nullopt) << ms;
    }
}

TEST(TrackSpeedPercentTest, BeforeTheFirstSpeedKeyTheSpeedIsAHundred) {
    CameraTrack const t = speedTrack("speed @1000 25\n");
    EXPECT_EQ(trackSpeedPercent(t, 0), std::optional<int>{100});
    EXPECT_EQ(trackSpeedPercent(t, 999'000'000), std::optional<int>{100});
}

TEST(TrackSpeedPercentTest, AConstantStretchIsExactlyTheKeysPercent) {
    CameraTrack const t = speedTrack("speed @1000 25\nspeed @3000 150\n");
    EXPECT_EQ(trackSpeedPercent(t, 1'000'000'000), std::optional<int>{25});
    EXPECT_EQ(trackSpeedPercent(t, 2'500'000'000), std::optional<int>{25});
    EXPECT_EQ(trackSpeedPercent(t, 3'000'000'000), std::optional<int>{150});
    EXPECT_EQ(trackSpeedPercent(t, 60'000'000'000), std::optional<int>{150});
}

TEST(TrackSpeedPercentTest, InsideARampTheSpeedIsAPlaybackStepBetweenItsEnds) {
    // 100 (the default) down to 25 over [1000, 1400] ms, then 25 up to 200 over [2000, 2500] ms.
    CameraTrack const t = speedTrack("speed @1000 25 ramp 400\nspeed @2000 200 ramp 500\n");
    struct Ramp {
        std::int64_t from_ms, to_ms;
        int lo, hi;
    };
    for (Ramp const r : {Ramp{1000, 1400, 25, 100}, Ramp{2000, 2500, 25, 200}}) {
        for (std::int64_t ms = r.from_ms + 10; ms < r.to_ms; ms += 10) {
            std::optional<int> const w = trackSpeedPercent(t, ms * 1'000'000);
            ASSERT_TRUE(w.has_value()) << ms;
            EXPECT_GE(*w, r.lo) << ms;
            EXPECT_LE(*w, r.hi) << ms;
            EXPECT_EQ(*w % k_playback_speed_step_percent, 0) << ms;
        }
    }
    EXPECT_EQ(trackSpeedPercent(t, 1'700'000'000), std::optional<int>{25});
}

// --- close_summary keys: parsing and trackSummaryCloses.

TEST(CloseSummaryKeyTest, LinesFillCloseSummaryNsInFileOrderAndAreNoCameraKeys) {
    CameraTrack const t = track(
        "close_summary @100\n"
        "pose @0 eye 0,0,0 at 1000,0,0\n"
        "close_summary @2500\n"
        "pose @3000 eye 0,0,0 at 0,1000,0\n");
    EXPECT_EQ(t.close_summary_ns, (std::vector<std::int64_t>{100 * k_ms, 2500 * k_ms}));
    ASSERT_EQ(t.keys.size(), 2U);
    EXPECT_EQ(t.keys[0].at_ns, 0);
    EXPECT_EQ(t.keys[1].at_ns, 3000 * k_ms);
    EXPECT_TRUE(t.speed_keys.empty());
}

TEST(CloseSummaryKeyTest, ATrackWithoutCloseSummaryLinesHasNone) {
    EXPECT_TRUE(track("pose @0 eye 0,0,0 at 1000,0,0\n").close_summary_ns.empty());
}

TEST(CloseSummaryKeyTest, CloseSummaryTimeIgnoresCameraKeyOrder) {
    // A close_summary time earlier than the camera key above it is no ordering error.
    expectAccepted("pose @5000 eye 0,0,0 at 1000,0,0\nclose_summary @10\n");
}

TEST(CloseSummaryKeyTest, TimeFollowsTheKeyTimeRules) {
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary\n", 2, "close_summary needs @<ms>");
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary 100\n", 2, "close_summary needs @<ms>");
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary @5\n", 2, "invalid time '@5'");
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary @-10\n", 2, "invalid time '@-10'");
    expectAccepted("pose @0 eye 0,0,0 at 1,0,0\nclose_summary @0\n");
}

TEST(CloseSummaryKeyTest, ATokenAfterTheTimeIsUnexpected) {
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary @100 cut\n", 2, "unexpected 'cut'");
}

TEST(CloseSummaryKeyTest, ATimeNotAfterThePreviousCloseSummaryIsAnError) {
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary @200\n\nclose_summary @200\n", 4,
                "close_summary time 200 is not after the previous close_summary key's 200");
    expectError("pose @0 eye 0,0,0 at 1,0,0\nclose_summary @200\nclose_summary @100\n", 3,
                "close_summary time 100 is not after the previous close_summary key's 200");
}

TEST(CloseSummaryKeyTest, CloseSummaryLinesAloneHaveNoCameraKey) {
    expectError("close_summary @100\n", 0, "the track has no camera key");
    expectError("close_summary @100\nspeed @200 50\n", 0, "the track has no camera key");
}

TEST(TrackSummaryClosesTest, ATrackWithoutCloseSummaryKeysCountsZero) {
    CameraTrack const t = track("pose @0 eye 0,0,0 at 1000,0,0\n");
    for (std::int64_t const ms : {0, 500, 60000}) {
        EXPECT_EQ(trackSummaryCloses(t, ms * k_ms), 0U) << ms;
    }
}

TEST(TrackSummaryClosesTest, CountsTheKeysAtOrBeforeTheRecordingTime) {
    CameraTrack const t =
        track("pose @0 eye 0,0,0 at 1000,0,0\nclose_summary @1000\nclose_summary @3000\n");
    EXPECT_EQ(trackSummaryCloses(t, 0), 0U);
    EXPECT_EQ(trackSummaryCloses(t, 1000 * k_ms - 1), 0U);
    EXPECT_EQ(trackSummaryCloses(t, 1000 * k_ms), 1U);
    EXPECT_EQ(trackSummaryCloses(t, 2999 * k_ms), 1U);
    EXPECT_EQ(trackSummaryCloses(t, 3000 * k_ms), 2U);
    EXPECT_EQ(trackSummaryCloses(t, 600'000 * k_ms), 2U);
}

TEST(TrackSummaryClosesTest, CountIsMonotonicInRecordingTime) {
    CameraTrack const t = track(
        "pose @0 eye 0,0,0 at 1000,0,0\nclose_summary @10\nclose_summary @20\nclose_summary "
        "@990\n");
    std::size_t prev = 0;
    for (std::int64_t ms = 0; ms <= 1000; ms += 5) {
        std::size_t const n = trackSummaryCloses(t, ms * k_ms);
        EXPECT_GE(n, prev) << ms;
        EXPECT_LE(n, t.close_summary_ns.size()) << ms;
        prev = n;
    }
    EXPECT_EQ(prev, 3U);
}

// --- scoreboard keys: parsing and trackScoreboardShown.

constexpr char const* k_pose = "pose @0 eye 0,0,0 at 1,0,0\n";

TEST(ScoreboardKeyTest, ATrackWithoutScoreboardLinesHasNone) {
    EXPECT_TRUE(track(k_pose).scoreboard_keys.empty());
}

TEST(ScoreboardKeyTest, OneLineGivesOneKeyAndNoCameraKey) {
    CameraTrack const t = track(std::string(k_pose) + "scoreboard @500 on\n");
    EXPECT_EQ(t.scoreboard_keys, (std::vector<ScoreboardKey>{{500 * k_ms, true}}));
    EXPECT_EQ(t.keys.size(), 1U);
    EXPECT_TRUE(t.speed_keys.empty());
    EXPECT_TRUE(t.close_summary_ns.empty());
}

TEST(ScoreboardKeyTest, AlternatingLinesFillTheKeysInFileOrderBetweenCameraKeys) {
    CameraTrack const t = track(
        "scoreboard @100 on\n"
        "pose @0 eye 0,0,0 at 1000,0,0\n"
        "scoreboard @2500 off\n"
        "pose @3000 eye 0,0,0 at 0,1000,0\n"
        "scoreboard @4000 on\n");
    EXPECT_EQ(t.scoreboard_keys,
              (std::vector<ScoreboardKey>{
                  {100 * k_ms, true}, {2500 * k_ms, false}, {4000 * k_ms, true}}));
    ASSERT_EQ(t.keys.size(), 2U);
}

TEST(ScoreboardKeyTest, TwoOnKeysInARowAreAccepted) {
    CameraTrack const t = track(std::string(k_pose) + "scoreboard @100 on\nscoreboard @200 on\n");
    EXPECT_EQ(t.scoreboard_keys,
              (std::vector<ScoreboardKey>{{100 * k_ms, true}, {200 * k_ms, true}}));
}

TEST(ScoreboardKeyTest, AMissingStateIsAnError) {
    expectError(std::string(k_pose) + "scoreboard @100\n", 2, "scoreboard needs 'on' or 'off'");
}

TEST(ScoreboardKeyTest, TheStateIsCaseSensitive) {
    expectError(std::string(k_pose) + "scoreboard @100 ON\n", 2, "invalid scoreboard state 'ON'");
    expectError(std::string(k_pose) + "scoreboard @100 yes\n", 2, "invalid scoreboard state 'yes'");
}

TEST(ScoreboardKeyTest, ATokenAfterTheStateIsUnexpected) {
    expectError(std::string(k_pose) + "scoreboard @100 on cut\n", 2, "unexpected 'cut'");
}

TEST(ScoreboardKeyTest, ATimeNotAfterThePreviousScoreboardKeyIsAnError) {
    expectError(std::string(k_pose) + "scoreboard @200 on\n\nscoreboard @200 off\n", 4,
                "scoreboard time 200 is not after the previous scoreboard key's 200");
    expectError(std::string(k_pose) + "scoreboard @200 on\nscoreboard @100 off\n", 3,
                "scoreboard time 100 is not after the previous scoreboard key's 200");
}

TEST(ScoreboardKeyTest, ScoreboardTimesIgnoreOtherKeys) {
    expectAccepted("pose @5000 eye 0,0,0 at 1,0,0\nclose_summary @300\nscoreboard @10 on\n");
}

TEST(ScoreboardKeyTest, TimeFollowsTheKeyTimeRules) {
    expectError(std::string(k_pose) + "scoreboard @5 on\n", 2, "invalid time '@5'");
    expectError(std::string(k_pose) + "scoreboard @-10 on\n", 2, "invalid time '@-10'");
    expectAccepted(std::string(k_pose) + "scoreboard @0 on\n");
}

TEST(ScoreboardKeyTest, ScoreboardLinesAloneHaveNoCameraKey) {
    expectError("scoreboard @100 on\n", 0, "the track has no camera key");
    expectError("scoreboard @100 on\nscoreboard @200 off\n", 0, "the track has no camera key");
}

TEST(TrackScoreboardShownTest, ATrackWithoutScoreboardKeysNeverShowsIt) {
    CameraTrack const t = track(k_pose);
    for (std::int64_t const ms : {0, 500, 60000}) {
        EXPECT_FALSE(trackScoreboardShown(t, ms * k_ms)) << ms;
    }
}

TEST(TrackScoreboardShownTest, FollowsTheLastKeyAtOrBeforeTheRecordingTime) {
    CameraTrack const t = track(std::string(k_pose) +
                                "scoreboard @1000 on\nscoreboard @3000 off\nscoreboard @5000 on\n");
    EXPECT_FALSE(trackScoreboardShown(t, 0));
    EXPECT_FALSE(trackScoreboardShown(t, 1000 * k_ms - 1));
    EXPECT_TRUE(trackScoreboardShown(t, 1000 * k_ms));
    EXPECT_TRUE(trackScoreboardShown(t, 2000 * k_ms));
    EXPECT_TRUE(trackScoreboardShown(t, 3000 * k_ms - 1));
    EXPECT_FALSE(trackScoreboardShown(t, 3000 * k_ms));
    EXPECT_FALSE(trackScoreboardShown(t, 4000 * k_ms));
    EXPECT_TRUE(trackScoreboardShown(t, 5000 * k_ms));
    EXPECT_TRUE(trackScoreboardShown(t, 600'000 * k_ms));
}

TEST(TrackScoreboardShownTest, AnOffFirstKeyKeepsItHidden) {
    CameraTrack const t = track(std::string(k_pose) + "scoreboard @1000 off\n");
    EXPECT_FALSE(trackScoreboardShown(t, 0));
    EXPECT_FALSE(trackScoreboardShown(t, 2000 * k_ms));
}

TEST(CameraTrackStateTest, ADefaultStateHasClosedNoSummaryKeys) {
    EXPECT_EQ(CameraTrackState{}.closed_summary_keys, 0U);
}

// --- pov with an agent and chase: parsing.

TEST(ParseCameraTrackTest, PovTakesAnOptionalAgentId) {
    CameraKey const bare = onlyKey("pov @100");
    EXPECT_EQ(bare.rig, TrackRig::k_pov);
    EXPECT_FALSE(bare.pov_agent_id.has_value());
    CameraKey const with = onlyKey("pov @100 7");
    EXPECT_EQ(with.rig, TrackRig::k_pov);
    EXPECT_EQ(with.at_ns, 100 * k_ms);
    EXPECT_EQ(with.pov_agent_id, std::optional<std::uint64_t>{7});
    EXPECT_EQ(onlyKey("pov @0 18446744073709551615").pov_agent_id,
              std::optional<std::uint64_t>{18446744073709551615ULL});
    EXPECT_EQ(onlyKey("pov @0 0").pov_agent_id, std::optional<std::uint64_t>{0});
}

TEST(ParseCameraTrackTest, ABadPovAgentIdOrABlendWordAfterPovIsAnInvalidAgentId) {
    for (std::string const bad :
         {"+7", "-7", "7x", "x", "18446744073709551616", "linear", "smooth", "cut"}) {
        expectError("pov @0 " + bad, 1, "invalid agent id '" + bad + "'");
    }
}

TEST(ParseCameraTrackTest, ATokenAfterThePovAgentIdIsUnexpected) {
    expectError("pov @0 7 8", 1, "unexpected '8'");
    expectError("pov @0 7 linear 100", 1, "unexpected 'linear'");
}

TEST(ParseCameraTrackTest, ChaseKeyReturnsItsAgentAndOffsets) {
    CameraKey const k = onlyKey("chase @20 18446744073709551615 eye 0,-800,200 at 0,4000,0");
    EXPECT_EQ(k.rig, TrackRig::k_chase);
    EXPECT_EQ(k.at_ns, 20 * k_ms);
    EXPECT_EQ(k.agent_id, 18446744073709551615ULL);
    expectVecNear(k.eye_mm, Vec3d{0.0, -800.0, 200.0}, 0.0);
    expectVecNear(k.at_mm, Vec3d{0.0, 4000.0, 0.0}, 0.0);
    EXPECT_FALSE(k.fov_deg.has_value());
    EXPECT_FALSE(k.pov_agent_id.has_value());
    EXPECT_EQ(onlyKey("chase @0 1 eye 0,0,0 at 0,1,0 fov 70").fov_deg, std::optional<double>{70.0});
}

TEST(ParseCameraTrackTest, ChaseReadsEachBlend) {
    CameraTrack const t = track(
        "pose @0 eye 0,0,0 at 1,0,0\n"
        "chase @100 cut 1 eye 0,0,0 at 0,1,0\n"
        "chase @200 linear 50 1 eye 0,0,0 at 0,1,0\n"
        "chase @300 smooth 70 1 eye 0,0,0 at 0,1,0 fov 60\n");
    ASSERT_EQ(t.keys.size(), 4U);
    EXPECT_EQ(t.keys[1].rig, TrackRig::k_chase);
    EXPECT_EQ(t.keys[1].blend, TrackBlend::k_cut);
    EXPECT_EQ(t.keys[2].blend, TrackBlend::k_linear);
    EXPECT_EQ(t.keys[2].blend_ns, 50 * k_ms);
    EXPECT_EQ(t.keys[3].blend, TrackBlend::k_smooth);
    EXPECT_EQ(t.keys[3].blend_ns, 70 * k_ms);
    EXPECT_EQ(t.keys[3].fov_deg, std::optional<double>{60.0});
}

TEST(ParseCameraTrackTest, ChaseUsesFollowsMessagesWithChaseAsTheKey) {
    expectError("chase 1 eye 0,0,0 at 0,1,0", 1, "chase needs @<ms>");
    expectError("chase @0", 1, "chase needs an agent id");
    expectError("chase @0 x eye 0,0,0 at 0,1,0", 1, "invalid agent id 'x'");
    expectError("chase @0 1 at 0,1,0", 1, "chase needs 'eye'");
    expectError("chase @0 1 eye", 1, "chase needs 'eye'");
    expectError("chase @0 1 eye 0,0,0", 1, "chase needs 'at'");
    expectError("chase @0 1 eye 0,0,0 at", 1, "chase needs 'at'");
    expectError("chase @0 1 eye 0,0 at 0,1,0", 1, "invalid point '0,0'");
    expectError("chase @0 1 eye 0,0,0 at 0,nan,0", 1, "invalid point '0,nan,0'");
    expectError("chase @0 1 eye 0,0,0 at 0,1,0 fov", 1, "chase needs 'fov'");
    expectError("chase @0 1 eye 0,0,0 at 0,1,0 fov 1000", 1, "invalid fov '1000'");
    expectError("chase @0 1 eye 0,0,0 at 0,1,0 more", 1, "unexpected 'more'");
    std::string const ok = "pose @0 eye 0,0,0 at 1,0,0\n";
    expectError(ok + "chase @100 linear 1 eye 0,0,0 at 0,1,0", 2, "invalid linear duration '1'");
    expectError(ok + "chase @100 smooth", 2, "smooth needs a duration");
}

TEST(ParseCameraTrackTest, OrderRulesHoldForPovWithAnAgentAndChase) {
    expectError("pov @0 3\npose @100 linear 50 eye 0,0,0 at 1,0,0", 2,
                "a blend cannot start from pov");
    expectError("pov @0 3\nchase @100 smooth 50 1 eye 0,0,0 at 0,1,0", 2,
                "a blend cannot start from pov");
    expectAccepted("pov @0 3\nchase @100 1 eye 0,0,0 at 0,1,0");
    expectError("chase @100 1 eye 0,0,0 at 0,1,0\npov @100 3", 2,
                "time 100 is not after the previous key's 100");
    expectError(
        "pose @0 eye 0,0,0 at 1,0,0\nchase @100 linear 100 1 eye 0,0,0 at 0,1,0\npov @150 2", 3,
        "key at 150 starts before the blend of line 2 ends at 200");
}

// --- the shipped example tracks.

TEST(ExampleTrackTest, EveryShippedExampleParses) {
    for (char const* path : {"tools/capture/examples/demo_a_chase.track.ubd",
                             "tools/capture/examples/demo_b.track.ubd",
                             "tools/capture/examples/demo_b_slowmo.track.ubd"}) {
        std::ifstream in(path, std::ios::binary);
        ASSERT_TRUE(in.good()) << path;
        std::string const text{std::istreambuf_iterator<char>(in),
                               std::istreambuf_iterator<char>()};
        CameraTrackParse const p = parseCameraTrack(text);
        EXPECT_TRUE(p.track.has_value()) << path << ":" << p.line << ": " << p.error;
    }
}

// --- trackPovAgent.

TEST(TrackPovAgentTest, NamesThePovAgentOfTheActiveKeyOnly) {
    CameraTrack const t = track(
        "pov @100 5\n"
        "pov @200\n"
        "pose @300 eye 0,0,0 at 1000,0,0\n"
        "pov @400 9\n"
        "chase @500 9 eye 0,0,0 at 0,1000,0\n");
    EXPECT_EQ(trackPovAgent(t, 0), std::nullopt);
    EXPECT_EQ(trackPovAgent(t, (100 * k_ms) - 1), std::nullopt);
    EXPECT_EQ(trackPovAgent(t, 100 * k_ms), std::optional<std::uint64_t>{5});
    EXPECT_EQ(trackPovAgent(t, (200 * k_ms) - 1), std::optional<std::uint64_t>{5});
    EXPECT_EQ(trackPovAgent(t, 200 * k_ms), std::nullopt);
    EXPECT_EQ(trackPovAgent(t, 300 * k_ms), std::nullopt);
    EXPECT_EQ(trackPovAgent(t, 400 * k_ms), std::optional<std::uint64_t>{9});
    EXPECT_EQ(trackPovAgent(t, 500 * k_ms), std::nullopt);
    EXPECT_EQ(trackPovAgent(t, 90'000 * k_ms), std::nullopt);
}

TEST(TrackPovAgentTest, APovKeyWithAnAgentStillGivesNoShot) {
    CameraTrack const t = track("pov @0 5");
    std::vector<PlayerState> const agents{movingAgent(5, 0)};
    EXPECT_FALSE(
        cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), 0.5, k_default_fov).has_value());
}

// --- cameraTrackShot: chase.

constexpr std::uint64_t k_owner = 4;

ProjectileState makeRound(std::uint64_t owner, std::uint64_t id, TickPoint spawned, Vec3d prev_mm,
                          Vec3d pos_mm, Vec3d vel_mm_s) {
    auto len = [](double v) { return exactLengthFromMm(std::llround(v)); };
    auto spd = [](double v) { return ExactSpeed{std::llround(v) * mm / s}; };
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.spawn_timestamp = spawned;
    p.live.prev_position = Vec3Point<ExactLength>{len(prev_mm.x), len(prev_mm.y), len(prev_mm.z)};
    p.live.position = Vec3Point<ExactLength>{len(pos_mm.x), len(pos_mm.y), len(pos_mm.z)};
    p.live.velocity = Vec3<ExactSpeed>{spd(vel_mm_s.x), spd(vel_mm_s.y), spd(vel_mm_s.z)};
    return p;
}

// A round flying along +y at 200 m/s, its last tick's move 3000 mm long.
ProjectileState flyingRound(std::uint64_t owner, std::uint64_t id, TickPoint spawned, Vec3d base) {
    return makeRound(owner, id, spawned, base, base + Vec3d{0, 3000, 0}, Vec3d{0, 200'000, 0});
}

double dotD(Vec3d a, Vec3d b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }
Vec3d crossD(Vec3d a, Vec3d b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}

Vec3d roundAnchor(ProjectileState const& p, double frac) {
    return toMm(lerpPoint(p.live.prev_position, p.live.position, frac));
}

// The documented chase eye and target for a round whose unit forward is `forward`.
std::pair<Vec3d, Vec3d> chaseEyeTarget(ProjectileState const& p, double frac, Vec3d forward,
                                       Vec3d eye_rfu, Vec3d at_rfu) {
    Vec3d const anchor = roundAnchor(p, frac);
    Vec3d const c = crossD(forward, Vec3d{0, 0, 1});
    double const c_len = std::sqrt(dotD(c, c));
    Vec3d const right = c_len < 1e-6 ? Vec3d{1, 0, 0} : c * (1.0 / c_len);
    Vec3d const up = crossD(right, forward);
    auto place = [&](Vec3d o) { return anchor + right * o.x + forward * o.y + up * o.z; };
    return {place(eye_rfu), place(at_rfu)};
}

void expectChaseShot(std::optional<CameraTrackShot> const& shot, ProjectileState const& p,
                     double frac, Vec3d forward, Vec3d eye_rfu, Vec3d at_rfu) {
    ASSERT_TRUE(shot.has_value());
    auto const [eye, at] = chaseEyeTarget(p, frac, forward, eye_rfu, at_rfu);
    expectPoseNear(shot->pose, lookAt(eye, at));
}

constexpr Vec3d k_eye_rfu{300, -1000, 200};
constexpr Vec3d k_at_rfu{0, 4000, 0};
constexpr std::int64_t k_shown_ns = 10 * k_physics_tick_ns;  // with the shot 3 ticks past the key,
                                                             // the key tick is tick 7

// The chase shot 3 ticks past its key at @0, `k_shown_ns` being the tick shown.
std::optional<CameraTrackShot> chaseShotAt(std::vector<ProjectileState> const& rounds,
                                           double frac = 0.5) {
    CameraTrack const t = track("chase @0 4 eye 300,-1000,200 at 0,4000,0 fov 70");
    return cameraTrackShot(t, 3 * k_physics_tick_ns, {}, rounds, tickFromNanos(k_shown_ns), frac,
                           k_default_fov);
}

TEST(CameraTrackShotChaseTest, ASingleRoundIsRiddenInItsFlightFrame) {
    ProjectileState const r = flyingRound(k_owner, 1, tickFromNanos(0), {1000, 2000, 3000});
    for (double const frac : {0.0, 0.5, 1.0}) {
        auto const shot = chaseShotAt({r}, frac);
        expectChaseShot(shot, r, frac, {0, 1, 0}, k_eye_rfu, k_at_rfu);
        ASSERT_TRUE(shot.has_value());
        EXPECT_DOUBLE_EQ(shot->fov_deg, 70.0);
    }
}

TEST(CameraTrackShotChaseTest, AnEyeStraightBehindSitsThatFarBackAlongTheFlight) {
    CameraTrack const t = track("chase @0 4 eye 0,-1000,0 at 0,1000,0");
    ProjectileState const r = flyingRound(k_owner, 1, tickFromNanos(0), {1000, 2000, 3000});
    auto const shot = cameraTrackShot(t, 0, {}, {r}, tickFromNanos(0), 0.5, k_default_fov);
    ASSERT_TRUE(shot.has_value());
    expectVecNear(shot->pose.position_mm, roundAnchor(r, 0.5) + Vec3d{0, -1000, 0});
    EXPECT_DOUBLE_EQ(shot->fov_deg, k_default_fov);
}

TEST(CameraTrackShotChaseTest, TheNewestOwnRoundSpawnedByTheKeyTickIsChosen) {
    ProjectileState const older = flyingRound(k_owner, 1, tickFromNanos(0), {0, 0, 0});
    ProjectileState const newer_before =
        flyingRound(k_owner, 2, tickFromNanos(5 * k_physics_tick_ns), {50'000, 0, 0});
    ProjectileState const newer_after =
        flyingRound(k_owner, 2, tickFromNanos(9 * k_physics_tick_ns), {50'000, 0, 0});
    expectChaseShot(chaseShotAt({newer_before, older}), newer_before, 0.5, {0, 1, 0}, k_eye_rfu,
                    k_at_rfu);
    expectChaseShot(chaseShotAt({older, newer_after}), older, 0.5, {0, 1, 0}, k_eye_rfu, k_at_rfu);
}

TEST(CameraTrackShotChaseTest, AnotherOwnersRoundIsIgnoredAndNoOwnRoundGivesNoShot) {
    ProjectileState const mine = flyingRound(k_owner, 1, tickFromNanos(0), {0, 0, 0});
    ProjectileState const theirs = flyingRound(9, 99, tickFromNanos(0), {50'000, 0, 0});
    expectChaseShot(chaseShotAt({theirs, mine}), mine, 0.5, {0, 1, 0}, k_eye_rfu, k_at_rfu);
    EXPECT_FALSE(chaseShotAt({theirs}).has_value());
    EXPECT_FALSE(chaseShotAt({}).has_value());
}

TEST(CameraTrackShotChaseTest, ARoundSpawnedAtTheKeyTickCountsOneTickLaterDoesNot) {
    ProjectileState const at_key =
        flyingRound(k_owner, 1, tickFromNanos(7 * k_physics_tick_ns), {0, 0, 0});
    ProjectileState const after_key =
        flyingRound(k_owner, 1, tickFromNanos(8 * k_physics_tick_ns), {0, 0, 0});
    expectChaseShot(chaseShotAt({at_key}), at_key, 0.5, {0, 1, 0}, k_eye_rfu, k_at_rfu);
    EXPECT_FALSE(chaseShotAt({after_key}).has_value());
}

TEST(CameraTrackShotChaseTest, AVerticalFlightTakesWorldXAsRight) {
    ProjectileState const r =
        makeRound(k_owner, 1, tickFromNanos(0), {0, 0, 0}, {0, 0, 3000}, {0, 0, 200'000});
    auto const shot = chaseShotAt({r});
    expectChaseShot(shot, r, 0.5, {0, 0, 1}, k_eye_rfu, k_at_rfu);
    ASSERT_TRUE(shot.has_value());
    EXPECT_NEAR(shot->pose.position_mm.x - roundAnchor(r, 0.5).x, k_eye_rfu.x, k_tol);
}

TEST(CameraTrackShotChaseTest, BelowTheMinimumSpeedTheFrameComesFromTheLastMove) {
    auto const slow = static_cast<double>(std::llround(std::ceil(k_chase_min_speed_mm_s)) - 1);
    // The velocity points along +y, the last move along +x: the move wins.
    ProjectileState const r =
        makeRound(k_owner, 1, tickFromNanos(0), {0, 0, 0}, {2000, 0, 0}, {0, slow, 0});
    expectChaseShot(chaseShotAt({r}), r, 0.5, {1, 0, 0}, k_eye_rfu, k_at_rfu);
}

TEST(CameraTrackShotChaseTest, AtTheMinimumSpeedTheFrameComesFromTheVelocity) {
    auto const fast = static_cast<double>(std::llround(std::ceil(k_chase_min_speed_mm_s)));
    ProjectileState const r =
        makeRound(k_owner, 1, tickFromNanos(0), {0, 0, 0}, {2000, 0, 0}, {0, fast, 0});
    expectChaseShot(chaseShotAt({r}), r, 0.5, {0, 1, 0}, k_eye_rfu, k_at_rfu);
}

TEST(CameraTrackShotChaseTest, ASlowRoundThatDidNotMoveGivesNoShot) {
    auto const slow = static_cast<double>(std::llround(std::ceil(k_chase_min_speed_mm_s)) - 1);
    ProjectileState const r =
        makeRound(k_owner, 1, tickFromNanos(0), {500, 500, 500}, {500, 500, 500}, {0, slow, 0});
    EXPECT_FALSE(chaseShotAt({r}).has_value());
}

TEST(CameraTrackShotChaseTest, AChaseToPoseBlendMixesWithTheRoundAndIsThePoseWithoutIt) {
    CameraTrack const t = track(
        "chase @0 4 eye 0,-1000,0 at 0,1000,0 fov 60\n"
        "pose @1000 linear 1000 eye 9000,9000,2000 at 9000,12000,2000 fov 100\n");
    std::int64_t const now = 1500 * k_ms;
    TickPoint const shown = tickFromNanos(5000 * k_ms);  // the chase key's tick lies after 0
    ProjectileState const r = flyingRound(k_owner, 1, tickFromNanos(0), {1000, 2000, 3000});
    auto const [chase_eye, chase_at] =
        chaseEyeTarget(r, 0.5, {0, 1, 0}, {0, -1000, 0}, {0, 1000, 0});
    Vec3d const pose_eye{9000, 9000, 2000};
    Vec3d const pose_at{9000, 12000, 2000};
    auto const mixed = cameraTrackShot(t, now, {}, {r}, shown, 0.5, k_default_fov);
    ASSERT_TRUE(mixed.has_value());
    expectPoseNear(mixed->pose, lookAt(chase_eye + ((pose_eye - chase_eye) * 0.5),
                                       chase_at + ((pose_at - chase_at) * 0.5)));
    EXPECT_NEAR(mixed->fov_deg, 80.0, k_tol);
    auto const alone = cameraTrackShot(t, now, {}, {}, shown, 0.5, k_default_fov);
    ASSERT_TRUE(alone.has_value());
    expectPoseNear(alone->pose, lookAt(pose_eye, pose_at));
    EXPECT_NEAR(alone->fov_deg, 100.0, k_tol);
}

// --- cameraTrackShot with a map: follow, orbit and chase eyes are clipped, pose eyes are not.

// halfHeightDivider: a 400 mm wall along y = 0, z = [0, 2500], in a 5 m cavern; the agent
// stands in the open south of it, facing +y (toward the wall).
PlayerState agentSouthOfTheWall() {
    PlayerState a;
    a.spawn.agent_id = k_agent;
    a.spawn.suit_type = suit::SuitType::k_heavy;
    a.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(-3000),
                                                  exactLengthFromMm(0)};
    a.live.body.prev_position = a.live.body.position;
    a.live.look.view_yaw = k_quarter_turn;
    return a;
}

bool clear(GameMap const& map, Vec3d const& p) {
    return render3d::cameraPointClear(map, render3d::Vec3{p.x, p.y, p.z},
                                      ui::k_free_fly_clearance_mm);
}

bool onSegment(Vec3d const& p, Vec3d const& a, Vec3d const& b) {
    Vec3d const ab = b - a;
    double const t = std::clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
    Vec3d const d = p - (a + ab * t);
    return std::sqrt(dot(d, d)) <= k_tol;
}

// A follow key whose eye sits 3 m ahead of the agent (in the wall) looking back at its chest.
std::string const k_follow_into_wall = "follow @0 4 eye 0,3000,1200 at 0,0,1200\n";

Vec3d followPoint(PlayerState const& agent, Vec3d const& offset) {
    return render::bodyFramePoint(anchorOf(agent, 0.0), yawFromQuantum(agent.live.look.view_yaw),
                                  offset);
}

TEST(CameraTrackShotMapTest, AFollowEyeInsideASolidIsClippedOntoItsLineWithAMap) {
    GameMap const map = halfHeightDivider();
    PlayerState const agent = agentSouthOfTheWall();
    Vec3d const eye = followPoint(agent, {0.0, 3000.0, 1200.0});
    Vec3d const target = followPoint(agent, {0.0, 0.0, 1200.0});
    ASSERT_FALSE(clear(map, eye));
    ASSERT_TRUE(clear(map, target));
    CameraTrack const t = track(k_follow_into_wall);

    auto const clipped =
        cameraTrackShot(t, 0, {agent}, {}, tickFromNanos(0), 0.0, k_default_fov, &map);
    ASSERT_TRUE(clipped.has_value());
    EXPECT_TRUE(clear(map, clipped->pose.position_mm));
    EXPECT_TRUE(onSegment(clipped->pose.position_mm, target, eye));

    auto const raw = cameraTrackShot(t, 0, {agent}, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(raw.has_value());
    expectPoseNear(raw->pose, lookAt(eye, target));
}

TEST(CameraTrackShotMapTest, AClearFollowShotIsTheSameWithOrWithoutAMap) {
    GameMap const map = halfHeightDivider();
    CameraTrack const t = track("follow @0 4 eye 500,-1500,1500 at 0,0,1200\n");
    std::vector<PlayerState> const agents{agentSouthOfTheWall()};
    auto const with = cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), 0.0, k_default_fov, &map);
    auto const without = cameraTrackShot(t, 0, agents, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(with.has_value());
    ASSERT_TRUE(without.has_value());
    ASSERT_TRUE(clear(map, without->pose.position_mm));
    expectPoseNear(with->pose, without->pose);
}

TEST(CameraTrackShotMapTest, AnOrbitEyeBehindTheWallIsPulledToTheAgentsSide) {
    GameMap const map = halfHeightDivider();
    // Phase 90: the orbit starts on +y of the centre, across the wall from the agent.
    CameraTrack const t = track("orbit @0 4 radius 6000 height 0 rate 0 phase 90\n");
    PlayerState const agent = agentSouthOfTheWall();
    Vec3d const centre = centreOf(agent, 0.0);
    ASSERT_TRUE(clear(map, centre));
    auto const raw = cameraTrackShot(t, 0, {agent}, {}, tickFromNanos(0), 0.0, k_default_fov);
    ASSERT_TRUE(raw.has_value());
    // the authored eye stands north of the wall
    ASSERT_GT(raw->pose.position_mm.y, 0.0);
    ASSERT_TRUE(clear(map, raw->pose.position_mm));
    auto const shot =
        cameraTrackShot(t, 0, {agent}, {}, tickFromNanos(0), 0.0, k_default_fov, &map);
    ASSERT_TRUE(shot.has_value());
    EXPECT_TRUE(clear(map, shot->pose.position_mm));
    EXPECT_TRUE(onSegment(shot->pose.position_mm, centre, raw->pose.position_mm));
    EXPECT_LT(shot->pose.position_mm.y, 0.0);
}

TEST(CameraTrackShotMapTest, AChaseEyeInsideASolidIsClipped) {
    GameMap const map = halfHeightDivider();
    // A round flying +y toward the wall from the south; the chase eye sits 3 m ahead of it.
    ProjectileState round;
    round.spawn.id = 1;
    round.spawn.owner = k_agent;
    round.live.prev_position = Vec3Point<ExactLength>{
        exactLengthFromMm(0), exactLengthFromMm(-3100), exactLengthFromMm(1200)};
    round.live.position = Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(-3000),
                                                 exactLengthFromMm(1200)};
    CameraTrack const t = track("chase @0 4 eye 0,3000,0 at 0,0,0\n");
    std::vector<ProjectileState> const rounds{round};
    auto const raw = cameraTrackShot(t, 0, {}, rounds, tickFromNanos(0), 1.0, k_default_fov);
    ASSERT_TRUE(raw.has_value());
    Vec3d const target = toMm(round.live.position);
    ASSERT_FALSE(clear(map, raw->pose.position_mm));
    ASSERT_TRUE(clear(map, target));
    auto const shot = cameraTrackShot(t, 0, {}, rounds, tickFromNanos(0), 1.0, k_default_fov, &map);
    ASSERT_TRUE(shot.has_value());
    EXPECT_TRUE(clear(map, shot->pose.position_mm));
    EXPECT_TRUE(onSegment(shot->pose.position_mm, target, raw->pose.position_mm));
}

TEST(CameraTrackShotMapTest, APoseEyeInsideASolidIsNotClipped) {
    GameMap const map = halfHeightDivider();
    Vec3d const eye{0.0, 0.0, 1200.0};
    Vec3d const at{0.0, -3000.0, 1200.0};
    ASSERT_FALSE(clear(map, eye));
    CameraTrack const t = track("pose @0 eye 0,0,1200 at 0,-3000,1200\n");
    auto const shot = cameraTrackShot(t, 0, {}, {}, tickFromNanos(0), 0.0, k_default_fov, &map);
    ASSERT_TRUE(shot.has_value());
    expectPoseNear(shot->pose, lookAt(eye, at));
}

TEST(CameraTrackShotMapTest, ABlendFromAClippedFollowStartsOnTheClippedEye) {
    GameMap const map = halfHeightDivider();
    std::vector<PlayerState> const agents{agentSouthOfTheWall()};
    auto const follow_shot = cameraTrackShot(track(k_follow_into_wall), 0, agents, {},
                                             tickFromNanos(0), 0.0, k_default_fov, &map);
    ASSERT_TRUE(follow_shot.has_value());
    Vec3d const clipped_eye = follow_shot->pose.position_mm;
    Vec3d const eye = followPoint(agents.front(), {0.0, 3000.0, 1200.0});
    // it was clipped
    ASSERT_GT(std::sqrt(dot(clipped_eye - eye, clipped_eye - eye)), 1.0);
    Vec3d const target = followPoint(agents.front(), {0.0, 0.0, 1200.0});

    Vec3d const pose_eye{4000.0, -6000.0, 2000.0};
    Vec3d const pose_at{4000.0, -2000.0, 1000.0};
    CameraTrack const t = track(k_follow_into_wall +
                                "pose @1000 linear 1000 eye 4000,-6000,2000 at 4000,-2000,1000\n");
    auto const shot_at = [&](std::int64_t ns) {
        auto const s =
            cameraTrackShot(t, ns, agents, {}, tickFromNanos(0), 0.0, k_default_fov, &map);
        EXPECT_TRUE(s.has_value()) << ns;
        return s.value_or(CameraTrackShot{});
    };
    expectVecNear(shot_at(1000 * k_ms).pose.position_mm, clipped_eye);
    Vec3d const mid_eye = clipped_eye + ((pose_eye - clipped_eye) * 0.5);
    Vec3d const mid_at = target + ((pose_at - target) * 0.5);
    expectPoseNear(shot_at(1500 * k_ms).pose, lookAt(mid_eye, mid_at));
    expectVecNear(shot_at(2000 * k_ms).pose.position_mm, pose_eye);
}

}  // namespace
}  // namespace unbound::shell
