/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/camera_track.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/time_remap.hpp"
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
    expectError("pose @0 eye 0,0,0 at 1,0,0 fov 19.99", 1, "invalid fov '19.99'");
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

}  // namespace
}  // namespace unbound::shell
