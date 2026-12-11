/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/path_project/path_project.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/look_at.hpp"
#include "unbound/common/types.hpp"

namespace unbound::path_project {
namespace {

std::vector<FeetSample> samplesOf(std::string_view text) {
    auto result = parseTraceFeet(text);
    EXPECT_TRUE(std::holds_alternative<std::vector<FeetSample>>(result))
        << std::get<std::string>(result);
    return std::holds_alternative<std::vector<FeetSample>>(result)
               ? std::get<std::vector<FeetSample>>(result)
               : std::vector<FeetSample>{};
}

std::string traceErrorOf(std::string_view text) {
    auto result = parseTraceFeet(text);
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
    return std::holds_alternative<std::string>(result) ? std::get<std::string>(result) : "";
}

render3d::Camera3D cameraOf(std::string_view track, int w, int h) {
    auto result = pathShotCamera(track, w, h);
    EXPECT_TRUE(std::holds_alternative<render3d::Camera3D>(result))
        << std::get<std::string>(result);
    return std::holds_alternative<render3d::Camera3D>(result) ? std::get<render3d::Camera3D>(result)
                                                              : render3d::Camera3D{};
}

std::string trackErrorOf(std::string_view track) {
    auto result = pathShotCamera(track, 1536, 1080);
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
    return std::holds_alternative<std::string>(result) ? std::get<std::string>(result) : "";
}

std::vector<std::string> linesOf(std::string const& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}

struct PointLine {
    double x = 0.0;
    double y = 0.0;
    int front = -1;
};

PointLine pointLine(std::string const& line) {
    std::istringstream in(line);
    std::string p;
    long long ms = 0;
    unsigned long long id = 0;
    PointLine out;
    in >> p >> ms >> id >> out.x >> out.y >> out.front;
    EXPECT_EQ(p, "p");
    return out;
}

constexpr char k_one_pose_error[] =
    "the track must be one pose key at @0 with fov and no speed keys";

constexpr char k_tilted_track[] =
    "pose @0 eye -179000,-436000,153036 at -169000,-436000,113036 fov 60\n";

constexpr char k_straight_down_track[] =
    "pose @0 eye -169000,-436000,153036 at -169000,-436000,113036 fov 60\n";

// --- parseTraceFeet -------------------------------------------------------------------------

TEST(ParseTraceFeet, ThreeBlocksOfTwoAgentsGiveSixSamplesAtTenMsSteps) {
    auto const samples = samplesOf(
        "tick 100\n"
        "agent 1 a 10 20 30 x\n"
        "agent 2 b 40 50 60 x\n"
        "tick 101\n"
        "agent 1 a 11 21 31 x\n"
        "agent 2 b 41 51 61 x\n"
        "tick 102\n"
        "agent 1 a 12 22 32 x\n"
        "agent 2 b 42 52 62 x\n");
    std::vector<FeetSample> const expected{
        {0, 1, {10, 20, 30}},  {0, 2, {40, 50, 60}},  {10, 1, {11, 21, 31}},
        {10, 2, {41, 51, 61}}, {20, 1, {12, 22, 32}}, {20, 2, {42, 52, 62}},
    };
    EXPECT_EQ(samples, expected);
}

TEST(ParseTraceFeet, IgnoresProjectileEventFlagAndEmptyLines) {
    auto const samples = samplesOf(
        "tick 0\n"
        "projectile 7 1 2 3 4 5\n"
        "\n"
        "event kill 1 2\n"
        "agent 3 a 1 2 3 x\n"
        "flag 0 1 2 3\n");
    std::vector<FeetSample> const expected{{0, 3, {1, 2, 3}}};
    EXPECT_EQ(samples, expected);
}

TEST(ParseTraceFeet, TickValueDoesNotChangeRecordingTimes) {
    auto const samples = samplesOf(
        "tick 5000000000\n"
        "agent 1 a 0 0 0 x\n"
        "tick 7\n"
        "agent 1 a 0 0 0 x\n");
    ASSERT_EQ(samples.size(), 2u);
    EXPECT_EQ(samples[0].recording_ms, 0);
    EXPECT_EQ(samples[1].recording_ms, 10);
}

TEST(ParseTraceFeet, NegativeCoordinatesParse) {
    auto const samples = samplesOf("tick 0\nagent 9 a -169000 -436000 -5 x\n");
    std::vector<FeetSample> const expected{{0, 9, {-169000, -436000, -5}}};
    EXPECT_EQ(samples, expected);
}

TEST(ParseTraceFeet, AgentBeforeFirstTickIsAnErrorWithItsLine) {
    EXPECT_EQ(traceErrorOf("\nagent 1 a 0 0 0 x\ntick 0\n"),
              "trace line 2: agent before the first tick");
}

TEST(ParseTraceFeet, AgentLineWithFiveFieldsIsABadAgentLine) {
    EXPECT_EQ(traceErrorOf("tick 0\nagent 1 a 0 0 0 x\nagent 1 a 0 0\n"),
              "trace line 3: bad agent line");
}

TEST(ParseTraceFeet, NonNumericXIsABadAgentLine) {
    EXPECT_EQ(traceErrorOf("tick 0\nagent 1 a zero 0 0 x\n"), "trace line 2: bad agent line");
}

TEST(ParseTraceFeet, TextWithoutTickIsAnError) {
    EXPECT_EQ(traceErrorOf("projectile 1 2 3\n\n"), "trace has no tick");
    EXPECT_EQ(traceErrorOf(""), "trace has no tick");
}

// --- pathShotCamera -------------------------------------------------------------------------

TEST(PathShotCamera, ParseErrorIsPrefixedWithItsTrackLine) {
    std::string const error = trackErrorOf("# comment\nbogus @0\n");
    EXPECT_EQ(error.rfind("track line 2: ", 0), 0u) << error;
}

TEST(PathShotCamera, RefusesTracksThatAreNotOnePoseAtZeroWithFov) {
    EXPECT_EQ(trackErrorOf("pose @0 eye 0,0,1000 at 1000,0,0 fov 60\n"
                           "pose @100 eye 0,0,1000 at 1000,0,0 fov 60\n"),
              k_one_pose_error);
    EXPECT_EQ(trackErrorOf("follow @0 1 eye 0,-1000,500 at 0,0,0 fov 60\n"), k_one_pose_error);
    EXPECT_EQ(trackErrorOf("pose @100 eye 0,0,1000 at 1000,0,0 fov 60\n"), k_one_pose_error);
    EXPECT_EQ(trackErrorOf("pose @0 eye 0,0,1000 at 1000,0,0\n"), k_one_pose_error);
    EXPECT_EQ(trackErrorOf("pose @0 eye 0,0,1000 at 1000,0,0 fov 60\nspeed @0 50\n"),
              k_one_pose_error);
}

TEST(PathShotCamera, EyeEqualToAtIsAnError) {
    EXPECT_EQ(trackErrorOf("pose @0 eye 5,5,5 at 5,5,5 fov 60\n"),
              "the track's eye and at are less than 1 mm apart");
}

TEST(PathShotCamera, MatchesLookAtPoseAndRendererFovRule) {
    Vec3d const eye{-179000, -436000, 153036};
    Vec3d const at{-169000, -436000, 113036};
    auto const pose = render::lookAtCameraPose(eye, at);
    ASSERT_TRUE(pose.has_value());
    for (auto [w, h] : {std::pair{1536, 1080}, std::pair{1024, 720}, std::pair{640, 640}}) {
        auto const camera = cameraOf(k_tilted_track, w, h);
        EXPECT_DOUBLE_EQ(camera.yaw, pose->yaw_rad);
        EXPECT_DOUBLE_EQ(camera.pitch, pose->pitch_rad);
        EXPECT_DOUBLE_EQ(camera.roll, 0.0);
        EXPECT_DOUBLE_EQ(camera.position.x, eye.x);
        EXPECT_DOUBLE_EQ(camera.position.y, eye.y);
        EXPECT_DOUBLE_EQ(camera.position.z, eye.z);
        EXPECT_DOUBLE_EQ(camera.vertical_fov,
                         render::verticalFovRad(60.0, static_cast<double>(w) / h));
        EXPECT_FALSE(camera.orthographic);
    }
}

TEST(PathShotCamera, AtPointProjectsToFrameCentreAtEitherAspect) {
    for (auto [w, h] : {std::pair{1536, 1080}, std::pair{1024, 720}}) {
        auto const camera = cameraOf(k_tilted_track, w, h);
        auto const p = render3d::worldToScreen(camera, w, h, {-169000, -436000, 113036});
        EXPECT_FALSE(p.behind);
        EXPECT_NEAR(p.x, w / 2.0, 0.01) << w << "x" << h;
        EXPECT_NEAR(p.y, h / 2.0, 0.01) << w << "x" << h;
    }
}

TEST(PathShotCamera, StraightDownAtPointProjectsSlightlyBelowCentre) {
    // A straight-down camera is tilted from vertical by the pitch limit (PATHS.md), so `at`
    // projects on the vertical centre line, below the centre.
    int const w = 1536;
    int const h = 1080;
    auto const camera = cameraOf(k_straight_down_track, w, h);
    auto const p = render3d::worldToScreen(camera, w, h, {-169000, -436000, 113036});
    EXPECT_FALSE(p.behind);
    EXPECT_NEAR(p.x, w / 2.0, 0.01);
    EXPECT_GT(p.y, h / 2.0);
    EXPECT_LT(p.y, h * 0.75);
}

// --- formatPoints ---------------------------------------------------------------------------

TEST(FormatPoints, StraightDownCameraPutsPlusXUpAndPlusYLeft) {
    int const w = 1536;
    int const h = 1080;
    auto const camera = cameraOf(k_straight_down_track, w, h);
    Vec3d const below{-169000, -436000, 113036};
    std::vector<FeetSample> const samples{
        {0, 1, below},
        {0, 2, {below.x + 5000, below.y, below.z}},
        {0, 3, {below.x, below.y + 5000, below.z}},
    };
    auto const lines = linesOf(formatPoints(samples, camera, w, h));
    ASSERT_EQ(lines.size(), 4u);
    auto const centre = pointLine(lines[1]);
    auto const plus_x = pointLine(lines[2]);
    auto const plus_y = pointLine(lines[3]);
    EXPECT_LT(plus_x.y, centre.y);
    EXPECT_LT(plus_y.x, centre.x);
    EXPECT_EQ(centre.front, 1);
    EXPECT_EQ(plus_x.front, 1);
    EXPECT_EQ(plus_y.front, 1);
}

TEST(FormatPoints, PointBehindTheCameraPrintsFrontZero) {
    auto const camera = cameraOf(k_straight_down_track, 320, 240);
    std::vector<FeetSample> const samples{{0, 1, {-169000, -436000, 200000}}};
    auto const lines = linesOf(formatPoints(samples, camera, 320, 240));
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(pointLine(lines[1]).front, 0);
}

TEST(FormatPoints, SizeLineFirstThenOneLinePerSampleInOrder) {
    auto const camera = cameraOf(k_tilted_track, 320, 240);
    std::vector<FeetSample> samples;
    for (int i = 0; i < 5; ++i) {
        samples.push_back({i * 10, static_cast<std::uint64_t>(7 + i), {-169000, -436000, 113036}});
    }
    auto const lines = linesOf(formatPoints(samples, camera, 320, 240));
    ASSERT_EQ(lines.size(), samples.size() + 1);
    EXPECT_EQ(lines[0], "size 320 240");
    for (std::size_t i = 0; i < samples.size(); ++i) {
        EXPECT_EQ(lines[i + 1].rfind(
                      "p " + std::to_string(i * 10) + " " + std::to_string(7 + i) + " ", 0),
                  0u)
            << lines[i + 1];
    }
    EXPECT_EQ(linesOf(formatPoints({}, camera, 320, 240)).size(), 1u);
}

TEST(FormatPoints, PrintsWorldToScreenWithTwoDecimals) {
    auto const camera = cameraOf(k_tilted_track, 320, 240);
    Vec3d const feet{-170000, -435000, 113036};
    auto const p = render3d::worldToScreen(camera, 320, 240, {feet.x, feet.y, feet.z});
    char expected[96];
    std::snprintf(expected, sizeof expected, "p 0 1 %.2f %.2f 1", p.x, p.y);
    auto const lines = linesOf(formatPoints({{0, 1, feet}}, camera, 320, 240));
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[1], expected);
}

}  // namespace
}  // namespace unbound::path_project
