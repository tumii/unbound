/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Unstructured terrain features and the capsule structure kind through the map compiler:
// parseManifest, bakeMap, serializeManifest and exportMap, plus the rock_garden map smoke.
namespace unbound {
namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_deg = k_pi / 180.0;

std::string manifestWith(std::string const& tail) {
    return std::string(R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ], )json") +
           tail + " }";
}

std::string withFeatures(std::string const& entries) {
    return manifestWith(R"("features": [ )" + entries + " ]");
}

std::string withStructure(std::string const& body) {
    return manifestWith(R"("structures": [ { )" + body + " } ]");
}

void expectParseError(std::string const& text, std::string const& message) {
    try {
        (void)parseManifest(text);
        FAIL() << "expected a rejection containing: " << message;
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
    }
}

LayerImage flatImage(std::uint16_t height) {
    LayerImage image;
    image.width = 2;
    image.height = 2;
    image.samples.assign(4, height);
    return image;
}

GameMap bakeText(std::string const& json, std::uint16_t ground = 0) {
    return bakeMap(parseManifest(json), {flatImage(ground)});
}

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

// Points on a lattice around `s`'s centre, reaching `reach_mm` out on every axis.
std::vector<Vec3<double>> samplesAround(StructurePrimitive const& s, double reach_mm) {
    std::vector<Vec3<double>> out;
    int const n = 7;
    for (int i = -n; i <= n; ++i) {
        for (int j = -n; j <= n; ++j) {
            for (int k = -n; k <= n; ++k) {
                out.push_back({s.center_x_mm + reach_mm * i / n + 0.37,
                               s.center_y_mm + reach_mm * j / n - 0.21,
                               s.center_z_mm + reach_mm * k / n + 0.13});
            }
        }
    }
    return out;
}

bool anyContains(std::vector<StructurePrimitive> const& blocks, Vec3<double> const& p) {
    return std::any_of(blocks.begin(), blocks.end(),
                       [&](StructurePrimitive const& b) { return structureContainsPoint(b, p); });
}

void expectSameSolid(StructurePrimitive const& a, StructurePrimitive const& b) {
    EXPECT_EQ(a.kind, b.kind);
    EXPECT_NEAR(a.center_x_mm, b.center_x_mm, 1e-6);
    EXPECT_NEAR(a.center_y_mm, b.center_y_mm, 1e-6);
    EXPECT_NEAR(a.center_z_mm, b.center_z_mm, 1e-6);
    EXPECT_NEAR(a.half_x_mm, b.half_x_mm, 1e-6);
    EXPECT_NEAR(a.half_y_mm, b.half_y_mm, 1e-6);
    EXPECT_NEAR(a.half_z_mm, b.half_z_mm, 1e-6);
    EXPECT_NEAR(a.radius_mm, b.radius_mm, 1e-6);
    EXPECT_NEAR(a.top_radius_mm, b.top_radius_mm, 1e-6);
    EXPECT_NEAR(std::remainder(a.yaw_rad - b.yaw_rad, 2.0 * k_pi), 0.0, 1e-12);
    EXPECT_NEAR(a.pitch_rad, b.pitch_rad, 1e-12);
    EXPECT_NEAR(a.roll_rad, b.roll_rad, 1e-12);
}

// --- parseManifest: the capsule kind -------------------------------------------------------

TEST(MapCompileCapsule, OmittedOptionalKeysDefaultToAnUprightSphere) {
    ManifestSpec const spec = parseManifest(
        withStructure(R"("kind": "capsule", "center_mm": [1, 2, 3], "radius_mm": 5)"));
    ASSERT_EQ(spec.structures.size(), 1u);
    StructurePrimitive const& s = spec.structures[0];
    EXPECT_EQ(s.kind, StructureKind::k_capsule);
    EXPECT_EQ(s.half_z_mm, 0.0);
    EXPECT_EQ(s.pitch_rad, 0.0);
    EXPECT_EQ(s.yaw_rad, 0.0);
}

TEST(MapCompileCapsule, EachKeyMapsToItsField) {
    ManifestSpec const spec = parseManifest(
        withStructure(R"("kind": "capsule", "center_mm": [100, -200, 300], "radius_mm": 450,)"
                      R"( "half_length_mm": 700, "tilt_deg": 30, "tilt_toward_deg": -135)"));
    ASSERT_EQ(spec.structures.size(), 1u);
    StructurePrimitive const& s = spec.structures[0];
    EXPECT_EQ(s.center_x_mm, 100.0);
    EXPECT_EQ(s.center_y_mm, -200.0);
    EXPECT_EQ(s.center_z_mm, 300.0);
    EXPECT_EQ(s.radius_mm, 450.0);
    EXPECT_EQ(s.half_z_mm, 700.0);
    EXPECT_NEAR(s.pitch_rad, 30.0 * k_deg, 1e-12);
    EXPECT_NEAR(std::remainder(s.yaw_rad + 135.0 * k_deg, 2.0 * k_pi), 0.0, 1e-12);
}

TEST(MapCompileCapsule, TiltIsAcceptedOnExactlyTheClosedRangeZeroToNinety) {
    auto capsule = [](std::string const& tilt) {
        return withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1, )"
                             R"("tilt_deg": )" +
                             tilt);
    };
    EXPECT_NEAR(parseManifest(capsule("0")).structures.at(0).pitch_rad, 0.0, 1e-15);
    EXPECT_NEAR(parseManifest(capsule("90")).structures.at(0).pitch_rad, k_pi / 2.0, 1e-12);
    expectParseError(capsule("-1e-9"), "structure.tilt_deg must be in [0, 90]");
    expectParseError(capsule("90.000001"), "structure.tilt_deg must be in [0, 90]");
}

TEST(MapCompileCapsule, HalfLengthAcceptsZeroAndRejectsNegative) {
    auto capsule = [](std::string const& half) {
        return withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1, )"
                             R"("half_length_mm": )" +
                             half);
    };
    EXPECT_EQ(parseManifest(capsule("0")).structures.at(0).half_z_mm, 0.0);
    expectParseError(capsule("-1e-9"), "structure.half_length_mm must be >= 0");
}

TEST(MapCompileCapsule, RadiusMustBePositive) {
    auto capsule = [](std::string const& r) {
        return withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": )" + r);
    };
    EXPECT_EQ(parseManifest(capsule("1e-9")).structures.at(0).radius_mm, 1e-9);
    expectParseError(capsule("0"), "structure.radius_mm must be > 0");
    expectParseError(withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0])"),
                     R"(structure: missing required field "radius_mm")");
}

TEST(MapCompileCapsule, RejectsKeysOfOtherKindsWithTheirMessages) {
    expectParseError(withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1,)"
                                   R"( "yaw_deg": 10)"),
                     "structure.yaw_deg: a capsule takes tilt_toward_deg");
    expectParseError(withStructure(R"("kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],)"
                                   R"( "tilt_deg": 10)"),
                     "structure.tilt_deg and structure.tilt_toward_deg apply only to a capsule");
    expectParseError(withStructure(R"("kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],)"
                                   R"( "tilt_toward_deg": 10)"),
                     "structure.tilt_deg and structure.tilt_toward_deg apply only to a capsule");
    expectParseError(withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1,)"
                                   R"( "pitch_deg": 10)"),
                     "structure.pitch_deg and structure.roll_deg apply only to a box or wedge");
    expectParseError(withStructure(R"("kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1,)"
                                   R"( "carve_terrain": true)"),
                     "structure.carve_terrain: not supported for a capsule");
}

TEST(MapCompileCapsule, TopLevelCapsuleBakesStructuredAndOutsideEveryRun) {
    GameMap const map = bakeText(withStructure(
        R"("kind": "capsule", "center_mm": [2000, 0, 1000], "radius_mm": 300, "tilt_deg": 20)"));
    ASSERT_EQ(map.structures.size(), 1u);
    EXPECT_EQ(map.structures[0].kind, StructureKind::k_capsule);
    EXPECT_EQ(map.structures[0].surface, StructureSurface::k_structured);
    EXPECT_TRUE(map.features.empty());
    EXPECT_EQ(mapFeaturesError(map), std::nullopt);
}

// --- parseManifest: features -----------------------------------------------------------------

TEST(MapCompileFeatures, BlocksFormKeepsItsBlocksInOrder) {
    ManifestSpec const spec = parseManifest(withFeatures(
        R"({ "look": "rock", "blocks": [)"
        R"( { "kind": "box", "center_mm": [1, 2, 3], "half_mm": [4, 5, 6] },)"
        R"( { "kind": "sphere", "center_mm": [7, 8, 9], "radius_mm": 10, "ground_relative": true },)"
        R"( { "kind": "frustum", "center_mm": [0, 0, 0], "bottom_radius_mm": 2, "top_radius_mm": 1,)"
        R"(   "half_height_mm": 3 } ] })"));
    ASSERT_EQ(spec.features.size(), 1u);
    FeatureSource const& f = spec.features[0];
    EXPECT_EQ(f.look, FeatureLook::k_rock);
    ASSERT_EQ(f.blocks.size(), 3u);
    ASSERT_EQ(f.block_placements.size(), 3u);
    EXPECT_EQ(f.blocks[0].kind, StructureKind::k_box);
    EXPECT_EQ(f.blocks[0].half_y_mm, 5.0);
    EXPECT_EQ(f.blocks[1].kind, StructureKind::k_sphere);
    EXPECT_EQ(f.blocks[1].radius_mm, 10.0);
    EXPECT_EQ(f.blocks[2].kind, StructureKind::k_frustum);
    EXPECT_FALSE(f.block_placements[0].ground_relative);
    EXPECT_TRUE(f.block_placements[1].ground_relative);
}

TEST(MapCompileFeatures, CapsuleFormIsOneCapsuleBlock) {
    ManifestSpec const spec = parseManifest(withFeatures(
        R"({ "look": "crystal", "center_mm": [10, 20, 30], "radius_mm": 40, "half_length_mm": 50,)"
        R"( "tilt_deg": 60, "tilt_toward_deg": 90, "ground_relative": true })"));
    ASSERT_EQ(spec.features.size(), 1u);
    FeatureSource const& f = spec.features[0];
    EXPECT_EQ(f.look, FeatureLook::k_crystal);
    ASSERT_EQ(f.blocks.size(), 1u);
    ASSERT_EQ(f.block_placements.size(), 1u);
    StructurePrimitive const& b = f.blocks[0];
    EXPECT_EQ(b.kind, StructureKind::k_capsule);
    EXPECT_EQ(b.center_x_mm, 10.0);
    EXPECT_EQ(b.center_y_mm, 20.0);
    EXPECT_EQ(b.center_z_mm, 30.0);
    EXPECT_EQ(b.radius_mm, 40.0);
    EXPECT_EQ(b.half_z_mm, 50.0);
    EXPECT_NEAR(b.pitch_rad, 60.0 * k_deg, 1e-12);
    EXPECT_NEAR(b.yaw_rad, 90.0 * k_deg, 1e-12);
    EXPECT_TRUE(f.block_placements[0].ground_relative);
}

void expectCliffBlocks(std::vector<std::array<double, 2>> const& pts, double hw, double bottom,
                       double top) {
    std::string points;
    for (auto const& p : pts) {
        points += (points.empty() ? "" : ", ") + std::string("[") + std::to_string(p[0]) + ", " +
                  std::to_string(p[1]) + "]";
    }
    ManifestSpec const spec = parseManifest(
        withFeatures(R"({ "look": "cliff", "points_mm": [)" + points + R"(], "half_width_mm": )" +
                     std::to_string(hw) + R"(, "z_mm": [)" + std::to_string(bottom) + ", " +
                     std::to_string(top) + "] }"));
    ASSERT_EQ(spec.features.size(), 1u);
    FeatureSource const& f = spec.features[0];
    EXPECT_EQ(f.look, FeatureLook::k_cliff);
    std::size_t const n = pts.size();
    ASSERT_EQ(f.blocks.size(), 2 * n - 1);
    EXPECT_EQ(f.block_placements.size(), 2 * n - 1);
    double const mid_z = (bottom + top) / 2.0;
    double const half_z = (top - bottom) / 2.0;
    for (std::size_t i = 0; i < n; ++i) {
        SCOPED_TRACE(i);
        StructurePrimitive const& post = f.blocks[2 * i];
        EXPECT_EQ(post.kind, StructureKind::k_frustum);
        EXPECT_NEAR(post.center_x_mm, pts[i][0], 1e-9);
        EXPECT_NEAR(post.center_y_mm, pts[i][1], 1e-9);
        EXPECT_NEAR(post.center_z_mm, mid_z, 1e-9);
        EXPECT_NEAR(post.radius_mm, hw, 1e-9);
        EXPECT_NEAR(post.top_radius_mm, hw, 1e-9);
        EXPECT_NEAR(post.half_z_mm, half_z, 1e-9);
        if (i + 1 == n) break;
        StructurePrimitive const& wall = f.blocks[2 * i + 1];
        double const dx = pts[i + 1][0] - pts[i][0];
        double const dy = pts[i + 1][1] - pts[i][1];
        EXPECT_EQ(wall.kind, StructureKind::k_box);
        EXPECT_NEAR(wall.center_x_mm, pts[i][0] + dx / 2.0, 1e-9);
        EXPECT_NEAR(wall.center_y_mm, pts[i][1] + dy / 2.0, 1e-9);
        EXPECT_NEAR(wall.center_z_mm, mid_z, 1e-9);
        EXPECT_NEAR(std::remainder(wall.yaw_rad - std::atan2(dy, dx), 2.0 * k_pi), 0.0, 1e-12);
        EXPECT_NEAR(wall.half_x_mm, std::hypot(dx, dy) / 2.0, 1e-9);
        EXPECT_NEAR(wall.half_y_mm, hw, 1e-9);
        EXPECT_NEAR(wall.half_z_mm, half_z, 1e-9);
    }
}

TEST(MapCompileFeatures, CliffOfTwoPointsIsPostWallPost) {
    expectCliffBlocks({{{0.0, 0.0}}, {{3000.0, 4000.0}}}, 500.0, -100.0, 2000.0);
}

TEST(MapCompileFeatures, CliffOfFourPointsAlternatesPostsAndWalls) {
    expectCliffBlocks({{{0.0, 0.0}}, {{4000.0, 0.0}}, {{4000.0, 3000.0}}, {{-2000.0, 6000.0}}},
                      700.0, 0.0, 5000.0);
}

TEST(MapCompileFeatures, SeedDefaultsToTheEntryIndexAndSpansUint32) {
    ManifestSpec const spec = parseManifest(withFeatures(
        R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 },)"
        R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 },)"
        R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1, "seed": 0 },)"
        R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1, "seed": 4294967295 })"));
    ASSERT_EQ(spec.features.size(), 4u);
    EXPECT_EQ(spec.features[0].seed, 0u);
    EXPECT_EQ(spec.features[1].seed, 1u);
    EXPECT_EQ(spec.features[2].seed, 0u);
    EXPECT_EQ(spec.features[3].seed, 4294967295u);
    for (char const* bad : {"-1", "4294967296", "1.5"}) {
        expectParseError(withFeatures(R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1,)"
                                      R"( "seed": )" +
                                      std::string(bad) + " }"),
                         "manifest.features[0]: seed must be an integer in [0, 4294967295]");
    }
}

TEST(MapCompileFeatures, MirrorDefaultsToTrueAndCanOptOut) {
    ManifestSpec const spec = parseManifest(withFeatures(
        R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 },)"
        R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1, "mirror": false })"));
    ASSERT_EQ(spec.features.size(), 2u);
    EXPECT_TRUE(spec.features[0].mirror);
    EXPECT_FALSE(spec.features[1].mirror);
}

TEST(MapCompileFeatures, FeatureColourFillsEveryBlockLackingItAndABlockColourWins) {
    ManifestSpec const spec = parseManifest(withFeatures(
        R"({ "look": "rock", "fill_color": [0.1, 0.2, 0.3, 1], "blocks": [)"
        R"( { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] },)"
        R"( { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],)"
        R"(   "fill_color": [0.9, 0.8, 0.7, 1], "grid_color": [0.5, 0.5, 0.5, 1] } ] })"));
    ASSERT_EQ(spec.features.size(), 1u);
    std::vector<StructurePlacement> const& p = spec.features[0].block_placements;
    ASSERT_EQ(p.size(), 2u);
    ASSERT_TRUE(p[0].fill_color.has_value());
    ASSERT_TRUE(p[1].fill_color.has_value());
    EXPECT_NE(*p[0].fill_color, *p[1].fill_color);
    EXPECT_FALSE(p[0].grid_color.has_value());
    EXPECT_TRUE(p[1].grid_color.has_value());

    // The feature colour is the same value a block authored with it gets.
    ManifestSpec const same = parseManifest(
        withFeatures(R"({ "look": "rock", "blocks": [ { "kind": "box", "center_mm": [0, 0, 0],)"
                     R"( "half_mm": [1, 1, 1], "fill_color": [0.1, 0.2, 0.3, 1] } ] })"));
    EXPECT_EQ(*p[0].fill_color, *same.features.at(0).block_placements.at(0).fill_color);
}

TEST(MapCompileFeatures, RejectsMalformedEntriesWithTheirMessages) {
    expectParseError(manifestWith(R"("features": { })"), "manifest.features must be an array");
    expectParseError(withFeatures("3"), "manifest.features[0]: expected an object");
    expectParseError(withFeatures(R"({ "look": "moss", "center_mm": [0, 0, 0], "radius_mm": 1 })"),
                     "manifest.features[0]: look must be rock, cliff or crystal");
    expectParseError(withFeatures(R"({ "center_mm": [0, 0, 0], "radius_mm": 1 })"),
                     "manifest.features[0]: look must be rock, cliff or crystal");
    expectParseError(withFeatures(R"({ "look": "rock", "blocks": [] })"),
                     "manifest.features[0]: blocks must be a non-empty array");
    expectParseError(withFeatures(R"({ "look": "rock", "blocks": 1 })"),
                     "manifest.features[0]: blocks must be a non-empty array");
}

TEST(MapCompileFeatures, RejectsKeysOutsideTheForm) {
    // A capsule-form key on a cliff.
    expectParseError(withFeatures(R"({ "look": "cliff", "points_mm": [[0, 0], [1, 0]],)"
                                  R"( "half_width_mm": 1, "z_mm": [0, 1], "radius_mm": 1 })"),
                     R"(manifest.features[0]: unknown field "radius_mm")");
    // A cliff key on a rock.
    expectParseError(withFeatures(R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1,)"
                                  R"( "points_mm": [[0, 0], [1, 0]] })"),
                     R"(manifest.features[0]: unknown field "points_mm")");
    // A capsule key beside blocks.
    expectParseError(
        withFeatures(R"({ "look": "rock", "radius_mm": 1, "blocks": [)"
                     R"( { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] } ] })"),
        R"(manifest.features[0]: unknown field "radius_mm")");
}

TEST(MapCompileFeatures, RejectsBadBlocksNamingTheBlock) {
    std::string const good = R"({ "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] })";
    expectParseError(withFeatures(R"({ "look": "rock", "blocks": [ )" + good +
                                  R"(, { "kind": "arc", "center_mm": [0, 0, 0], "radius_mm": 1000,)"
                                  R"( "sweep_deg": 90, "length_mm": 1000 } ] })"),
                     "manifest.features[0].blocks[1]: kind arc cannot be a feature block");
    expectParseError(
        withFeatures(R"({ "look": "rock", "blocks": [ { "kind": "box", "center_mm": [0, 0, 0],)"
                     R"( "half_mm": [1, 1, 1], "cuts": [] } ] })"),
        R"(manifest.features[0].blocks[0]: "cuts" is not supported in a feature block)");
    expectParseError(
        withFeatures(R"({ "look": "rock", "blocks": [ { "kind": "box", "center_mm": [0, 0, 0],)"
                     R"( "half_mm": [1, 1, 1], "mirror": false } ] })"),
        R"(manifest.features[0].blocks[0]: "mirror" is not supported in a feature block)");
    expectParseError(
        withFeatures(R"({ "look": "rock", "blocks": [ )" + good + ", " + good +
                     R"(, { "kind": "sphere", "center_mm": [0, 0, 0], "radius_mm": 0 } ] })"),
        "manifest.features[0].blocks[2]: structure.radius_mm must be > 0");
}

TEST(MapCompileFeatures, CapsuleFormFailuresCarryTheStructureMessage) {
    expectParseError(withFeatures(R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 0 })"),
                     "manifest.features[0]: structure.radius_mm must be > 0");
    expectParseError(
        withFeatures(
            R"({ "look": "crystal", "center_mm": [0, 0, 0], "radius_mm": 1, "tilt_deg": 91 })"),
        "manifest.features[0]: structure.tilt_deg must be in [0, 90]");
}

TEST(MapCompileFeatures, BadFeatureColourOrMirrorCarriesTheStructureMessage) {
    std::string const capsule = R"("look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1)";
    expectParseError(withFeatures("{ " + capsule + R"(, "fill_color": [2, 0, 0, 1] })"),
                     "manifest.features[0]: structure.fill_color: expected [r, g, b, a] in [0, 1]");
    expectParseError(withFeatures("{ " + capsule + R"(, "grid_color": "red" })"),
                     "manifest.features[0]: structure.grid_color: expected [r, g, b, a] in [0, 1]");
    expectParseError(
        withFeatures("{ " + capsule + R"(, "outline_color": [0, 0, 0] })"),
        "manifest.features[0]: structure.outline_color: expected [r, g, b, a] in [0, 1]");
    expectParseError(withFeatures("{ " + capsule + R"(, "mirror": 1 })"),
                     "manifest.features[0]: structure.mirror: expected a boolean");
}

TEST(MapCompileFeatures, RejectsABendBlock) {
    expectParseError(
        withFeatures(R"({ "look": "rock", "blocks": [ { "kind": "bend", "center_mm": [0, 0, 0],)"
                     R"( "radius_mm": 1000, "sweep_deg": 90, "bend_radius_mm": 3000,)"
                     R"( "bend_deg": 90 } ] })"),
        "manifest.features[0].blocks[0]: kind bend cannot be a feature block");
}

std::string cliff(std::string const& points, std::string const& hw, std::string const& z) {
    std::string out = R"({ "look": "cliff")";
    if (!points.empty()) out += R"(, "points_mm": )" + points;
    if (!hw.empty()) out += R"(, "half_width_mm": )" + hw;
    if (!z.empty()) out += R"(, "z_mm": )" + z;
    return withFeatures(out + " }");
}

TEST(MapCompileFeatures, RejectsBadCliffsWithTheirMessages) {
    std::string const two = "[[0, 0], [1000, 0]]";
    std::string sixty_five = "[";
    for (int i = 0; i < 65; ++i) sixty_five += (i ? ", [" : "[") + std::to_string(i * 100) + ", 0]";
    sixty_five += "]";
    std::string const count = "manifest.features[0]: cliff needs 2 to 64 points";
    expectParseError(cliff("[[0, 0]]", "1", "[0, 1]"), count);
    expectParseError(cliff(sixty_five, "1", "[0, 1]"), count);
    expectParseError(cliff("", "1", "[0, 1]"), count);
    expectParseError(cliff("[[0, 0], [1, \"a\"]]", "1", "[0, 1]"), count);
    std::string const width = "manifest.features[0]: half_width_mm must be > 0";
    expectParseError(cliff(two, "0", "[0, 1]"), width);
    expectParseError(cliff(two, "", "[0, 1]"), width);
    std::string const z = "manifest.features[0]: z_mm must be [bottom, top] with bottom < top";
    expectParseError(cliff(two, "1", "[5, 5]"), z);
    expectParseError(cliff(two, "1", "[6, 5]"), z);
    expectParseError(cliff(two, "1", ""), z);
    expectParseError(cliff("[[0, 0], [1000, 0], [1000, 0], [0, 50]]", "1", "[0, 1]"),
                     "manifest.features[0]: cliff points 1 and 2 coincide");
}

TEST(MapCompileFeatures, CliffWithSixtyFourPointsIsAccepted) {
    std::string pts = "[";
    for (int i = 0; i < 64; ++i) pts += (i ? ", [" : "[") + std::to_string(i * 100) + ", 0]";
    pts += "]";
    EXPECT_EQ(parseManifest(cliff(pts, "10", "[0, 1]")).features.at(0).blocks.size(), 127u);
}

TEST(MapCompileFeatures, ReportsTheFirstApplicableFailure) {
    // An unknown field comes before a bad seed, a bad seed before a bad cliff shape.
    expectParseError(withFeatures(R"({ "look": "cliff", "seed": -1, "radius_mm": 1 })"),
                     R"(manifest.features[0]: unknown field "radius_mm")");
    expectParseError(withFeatures(R"({ "look": "cliff", "seed": -1, "points_mm": [] })"),
                     "manifest.features[0]: seed must be an integer in [0, 4294967295]");
    // The failing entry is named by its index.
    expectParseError(withFeatures(R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 },)"
                                  R"({ "look": "moss" })"),
                     "manifest.features[1]: look must be rock, cliff or crystal");
}

// --- cliff expansion: the solid ---------------------------------------------------------------

double distanceToPolyline(std::vector<std::array<double, 2>> const& pts, double x, double y) {
    double best = 1e300;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        double const ax = pts[i][0];
        double const ay = pts[i][1];
        double const dx = pts[i + 1][0] - ax;
        double const dy = pts[i + 1][1] - ay;
        double t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy);
        t = std::clamp(t, 0.0, 1.0);
        best = std::min(best, std::hypot(x - (ax + t * dx), y - (ay + t * dy)));
    }
    return best;
}

TEST(MapCompileFeatures, CliffSolidIsThePolylineThickenedByHalfWidth) {
    std::vector<std::array<double, 2>> const pts = {
        {{0.0, 0.0}}, {{4000.0, 0.0}}, {{4000.0, 3000.0}}, {{-1000.0, 5000.0}}};
    double const hw = 600.0;
    double const bottom = -500.0;
    double const top = 2500.0;
    std::vector<StructurePrimitive> const blocks =
        parseManifest(withFeatures(R"({ "look": "cliff", "points_mm": [[0, 0], [4000, 0],)"
                                   R"( [4000, 3000], [-1000, 5000]], "half_width_mm": 600,)"
                                   R"( "z_mm": [-500, 2500] })"))
            .features.at(0)
            .blocks;

    // Probes at exactly hw - 1 and hw + 1: around each end and outer corner (round), and
    // perpendicular to each segment at several stations.
    std::vector<std::pair<std::array<double, 2>, std::array<double, 2>>> probes;  // (base, dir)
    for (std::size_t i = 0; i < pts.size(); ++i) {
        for (int a = 0; a < 32; ++a) {
            double const th = 2.0 * k_pi * a / 32.0;
            probes.push_back({pts[i], {{std::cos(th), std::sin(th)}}});
        }
    }
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        double const dx = pts[i + 1][0] - pts[i][0];
        double const dy = pts[i + 1][1] - pts[i][1];
        double const len = std::hypot(dx, dy);
        for (double t : {0.1, 0.3, 0.5, 0.7, 0.9}) {
            std::array<double, 2> const base = {pts[i][0] + t * dx, pts[i][1] + t * dy};
            probes.push_back({base, {{-dy / len, dx / len}}});
            probes.push_back({base, {{dy / len, -dx / len}}});
        }
    }
    int inside_checked = 0;
    int outside_checked = 0;
    for (auto const& [base, dir] : probes) {
        for (double z : {bottom + 1.0, (bottom + top) / 2.0, top - 1.0}) {
            double const xi = base[0] + (hw - 1.0) * dir[0];
            double const yi = base[1] + (hw - 1.0) * dir[1];
            EXPECT_TRUE(anyContains(blocks, {xi, yi, z})) << xi << ", " << yi << ", " << z;
            ++inside_checked;
            double const xo = base[0] + (hw + 1.0) * dir[0];
            double const yo = base[1] + (hw + 1.0) * dir[1];
            if (distanceToPolyline(pts, xo, yo) >= hw + 1.0 - 1e-6) {
                EXPECT_FALSE(anyContains(blocks, {xo, yo, z})) << xo << ", " << yo << ", " << z;
                ++outside_checked;
            }
        }
    }
    EXPECT_GT(outside_checked, inside_checked / 3);

    // Below the bottom and above the top nothing is solid, even on the polyline itself.
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        for (double t : {0.0, 0.5}) {
            double const x = pts[i][0] + t * (pts[i + 1][0] - pts[i][0]);
            double const y = pts[i][1] + t * (pts[i + 1][1] - pts[i][1]);
            EXPECT_TRUE(anyContains(blocks, {x, y, bottom + 1.0}));
            EXPECT_FALSE(anyContains(blocks, {x, y, bottom - 1.0}));
            EXPECT_FALSE(anyContains(blocks, {x, y, top + 1.0}));
        }
    }
}

// --- bakeMap: features ------------------------------------------------------------------------

std::string const k_two_structures =
    R"("structures": [)"
    R"( { "kind": "box", "center_mm": [3000, 0, 500], "half_mm": [100, 100, 100] },)"
    R"( { "kind": "sphere", "center_mm": [-3000, 0, 500], "radius_mm": 200 } ])";

TEST(MapCompileFeatureBake, RunsFollowEveryStructureInFeatureOrder) {
    GameMap const map = bakeText(manifestWith(
        k_two_structures +
        R"(, "features": [)"
        R"( { "look": "cliff", "seed": 7, "points_mm": [[0, 3000], [2000, 3000]],)"
        R"(   "half_width_mm": 300, "z_mm": [0, 1000] },)"
        R"( { "look": "crystal", "center_mm": [0, -3000, 500], "radius_mm": 100 } ])"));
    ASSERT_EQ(map.structures.size(), 6u);
    EXPECT_EQ(map.structures[0].kind, StructureKind::k_box);
    EXPECT_EQ(map.structures[1].kind, StructureKind::k_sphere);
    EXPECT_EQ(map.structures[2].kind, StructureKind::k_frustum);
    EXPECT_EQ(map.structures[3].kind, StructureKind::k_box);
    EXPECT_EQ(map.structures[4].kind, StructureKind::k_frustum);
    EXPECT_EQ(map.structures[5].kind, StructureKind::k_capsule);
    for (std::size_t i = 0; i < 6; ++i) {
        EXPECT_EQ(map.structures[i].surface,
                  i < 2 ? StructureSurface::k_structured : StructureSurface::k_unstructured)
            << i;
    }
    ASSERT_EQ(map.features.size(), 2u);
    EXPECT_EQ(map.features[0], (MapFeature{FeatureLook::k_cliff, 2, 3, 7}));
    EXPECT_EQ(map.features[1], (MapFeature{FeatureLook::k_crystal, 5, 1, 1}));
    EXPECT_EQ(mapFeaturesError(map), std::nullopt);
}

TEST(MapCompileFeatureBake, EdgeMirrorAddsAReflectedRunWithTheSameLookAndSeed) {
    GameMap const map = bakeText(manifestWith(
        R"("mirror": "e", "features": [)"
        R"( { "look": "rock", "seed": 11, "blocks": [)"
        R"(   { "kind": "box", "center_mm": [2500, 800, 400], "half_mm": [300, 200, 400],)"
        R"(     "yaw_deg": 25 },)"
        R"(   { "kind": "capsule", "center_mm": [3000, -600, 700], "radius_mm": 250,)"
        R"(     "half_length_mm": 600, "tilt_deg": 40, "tilt_toward_deg": 70 } ] } ])"));
    ASSERT_EQ(map.features.size(), 2u);
    MapFeature const& orig = map.features[0];
    MapFeature const& copy = map.features[1];
    EXPECT_EQ(copy.look, orig.look);
    EXPECT_EQ(copy.seed, orig.seed);
    ASSERT_EQ(orig.structure_count, 2u);
    ASSERT_EQ(copy.structure_count, orig.structure_count);
    EXPECT_EQ(mapFeaturesError(map), std::nullopt);
    for (std::uint32_t j = 0; j < orig.structure_count; ++j) {
        StructurePrimitive const& a = map.structures.at(orig.first_structure + j);
        StructurePrimitive const& b = map.structures.at(copy.first_structure + j);
        EXPECT_EQ(b.surface, StructureSurface::k_unstructured);
        int hits = 0;
        for (Vec3<double> const& p : samplesAround(a, 1200.0)) {
            bool const in = structureContainsPoint(a, p);
            hits += in ? 1 : 0;
            EXPECT_EQ(structureContainsPoint(b, {-p.x, p.y, p.z}), in) << j;
        }
        EXPECT_GT(hits, 0) << j;
    }
}

TEST(MapCompileFeatureBake, CornerMirrorAddsRunsInXThenYThenBothOrder) {
    GameMap const map = bakeText(
        manifestWith(R"("mirror": "ne", "features": [)"
                     R"( { "look": "rock", "center_mm": [2000, 1500, 300], "radius_mm": 200 } ])"));
    ASSERT_EQ(map.features.size(), 4u);
    EXPECT_EQ(mapFeaturesError(map), std::nullopt);
    std::vector<StructurePrimitive> centres;
    for (MapFeature const& f : map.features) {
        ASSERT_EQ(f.structure_count, 1u);
        EXPECT_EQ(f.look, map.features[0].look);
        EXPECT_EQ(f.seed, map.features[0].seed);
        centres.push_back(map.structures.at(f.first_structure));
    }
    StructurePrimitive const& o = centres[0];
    EXPECT_DOUBLE_EQ(centres[1].center_x_mm, -o.center_x_mm);
    EXPECT_DOUBLE_EQ(centres[1].center_y_mm, o.center_y_mm);
    EXPECT_DOUBLE_EQ(centres[2].center_x_mm, o.center_x_mm);
    EXPECT_DOUBLE_EQ(centres[2].center_y_mm, -o.center_y_mm);
    EXPECT_DOUBLE_EQ(centres[3].center_x_mm, -o.center_x_mm);
    EXPECT_DOUBLE_EQ(centres[3].center_y_mm, -o.center_y_mm);
}

TEST(MapCompileFeatureBake, MirrorFalseBakesOneRun) {
    GameMap const map = bakeText(manifestWith(
        R"("mirror": "e", "features": [)"
        R"( { "look": "rock", "mirror": false, "center_mm": [2000, 0, 300], "radius_mm": 200 } ])"));
    EXPECT_EQ(map.features.size(), 1u);
    EXPECT_EQ(map.structures.size(), 1u);
}

TEST(MapCompileFeatureBake, GroundRelativeBlockIsRaisedByTheGroundUnderIt) {
    std::string const features =
        R"("features": [ { "look": "rock", "blocks": [)"
        R"( { "kind": "box", "center_mm": [0, 0, 250], "half_mm": [100, 100, 100],)"
        R"(   "ground_relative": true },)"
        R"( { "kind": "box", "center_mm": [0, 0, 250], "half_mm": [100, 100, 100] } ] } ])";
    GameMap const low = bakeText(manifestWith(features), 0);
    GameMap const high = bakeText(manifestWith(features), 1700);
    ASSERT_EQ(high.structures.size(), 2u);
    EXPECT_NEAR(low.structures[0].center_z_mm, 250.0, 1e-6);
    // The layer stores heights as float metres: compare against the baked ground itself.
    double const ground_mm = static_cast<double>(high.layers.at(0).heights_m.at(0)) * 1000.0;
    EXPECT_NEAR(ground_mm, 1700.0, 1e-3);
    EXPECT_NEAR(high.structures[0].center_z_mm, 250.0 + ground_mm, 1e-3);
    EXPECT_NEAR(high.structures[1].center_z_mm, 250.0, 1e-6);
}

TEST(MapCompileFeatureBake, BlockStyleIsTheMapDefaultOverlaidWithItsColours) {
    GameMap const map = bakeText(
        manifestWith(R"("structure_fill_color": [0.2, 0.2, 0.2, 1], "features": [)"
                     R"( { "look": "rock", "grid_color": [0.6, 0.1, 0.1, 1], "blocks": [)"
                     R"(   { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] },)"
                     R"(   { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],)"
                     R"(     "fill_color": [0.7, 0.7, 0.1, 1] } ] } ])"));
    ASSERT_EQ(map.structures.size(), 2u);
    StructureStyle const& a = map.structures[0].style;
    StructureStyle const& b = map.structures[1].style;
    EXPECT_EQ(a.fill_color, map.structure_style.fill_color);
    EXPECT_NE(a.grid_color, map.structure_style.grid_color);
    EXPECT_EQ(a.outline_color, map.structure_style.outline_color);
    EXPECT_EQ(b.grid_color, a.grid_color);
    EXPECT_NE(b.fill_color, map.structure_style.fill_color);
    EXPECT_EQ(b.outline_color, map.structure_style.outline_color);
}

TEST(MapCompileFeatureBake, OrientationTransformsBlocksAsStructuresAndKeepsRunsValid) {
    std::string const body =
        R"( { "kind": "box", "center_mm": [2500, 900, 400], "half_mm": [300, 200, 400], "yaw_deg": 25 },)"
        R"( { "kind": "capsule", "center_mm": [-1500, 600, 700], "radius_mm": 250,)"
        R"(   "half_length_mm": 600, "tilt_deg": 40, "tilt_toward_deg": 70 })";
    for (std::string const orient :
         {std::string(R"("flip_x": true, )"), std::string(R"("rotate_quarter_turns": 1, )"),
          std::string(R"("flip_x": true, "rotate_quarter_turns": 3, )")}) {
        SCOPED_TRACE(orient);
        GameMap const as_feature = bakeText(manifestWith(
            orient + R"("features": [ { "look": "rock", "blocks": [)" + body + "] } ]"));
        GameMap const as_structures =
            bakeText(manifestWith(orient + R"("structures": [)" + body + "]"));
        EXPECT_EQ(mapFeaturesError(as_feature), std::nullopt);
        ASSERT_EQ(as_feature.features.size(), 1u);
        ASSERT_EQ(as_feature.structures.size(), 2u);
        ASSERT_EQ(as_structures.structures.size(), 2u);
        for (std::size_t i = 0; i < 2; ++i) {
            SCOPED_TRACE(i);
            expectSameSolid(as_feature.structures[i], as_structures.structures[i]);
        }
    }
}

TEST(MapCompileFeatureBake, RejectsAFeatureWithoutOnePlacementPerBlock) {
    ManifestSpec spec = parseManifest(
        withFeatures(R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 },)"
                     R"({ "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 })"));
    spec.features[1].block_placements.clear();
    try {
        (void)bakeMap(spec, {flatImage(0)});
        FAIL() << "expected a rejection";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(
            std::string(e.what()).find("bake: features[1]: needs one block placement per block"),
            std::string::npos)
            << e.what();
    }
}

TEST(MapCompileFeatureBake, RejectsADegenerateCapsuleBuiltOutsideTheParser) {
    auto expect_bake_error = [](ManifestSpec const& spec, std::string const& message) {
        try {
            (void)bakeMap(spec, {flatImage(0)});
            FAIL() << "expected a rejection containing: " << message;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
        }
    };
    std::string const reason = "a capsule needs radius_mm > 0 and half_z_mm >= 0";
    ManifestSpec spec = parseManifest(manifestWith(
        R"("structures": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] },)"
        R"( { "kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1 } ], )"
        R"("features": [ { "look": "rock", "center_mm": [0, 0, 0], "radius_mm": 1 },)"
        R"( { "look": "rock", "blocks": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] },)"
        R"( { "kind": "capsule", "center_mm": [0, 0, 0], "radius_mm": 1 } ] } ])"));
    ManifestSpec bad = spec;
    bad.structures[1].radius_mm = 0.0;
    expect_bake_error(bad, "bake: structure 1: " + reason);
    bad = spec;
    bad.structures[1].half_z_mm = -1.0;
    expect_bake_error(bad, "bake: structure 1: " + reason);
    bad = spec;
    bad.features[1].blocks[1].radius_mm = 0.0;
    expect_bake_error(bad, "bake: features[1].blocks[1]: " + reason);
    bad = spec;
    bad.features[1].blocks[1].half_z_mm = -1.0;
    expect_bake_error(bad, "bake: features[1].blocks[1]: " + reason);
}

// --- serializeManifest / exportMap ------------------------------------------------------------

std::string const k_round_trip_manifest = manifestWith(
    R"("structures": [ { "kind": "capsule", "center_mm": [3000, 100, 900], "radius_mm": 300,)"
    R"(   "half_length_mm": 500, "tilt_deg": 33, "tilt_toward_deg": -120 },)"
    R"( { "kind": "capsule", "center_mm": [3000, -900, 900], "radius_mm": 200 } ],)"
    R"( "features": [)"
    R"( { "look": "cliff", "seed": 9, "fill_color": [0.3, 0.2, 0.1, 1],)"
    R"(   "points_mm": [[-4000, 0], [-2000, 1500], [-1000, 0]], "half_width_mm": 400,)"
    R"(   "z_mm": [-200, 3000] },)"
    R"( { "look": "crystal", "mirror": false, "center_mm": [0, 2000, 600], "radius_mm": 150,)"
    R"(   "half_length_mm": 700, "tilt_deg": 55, "tilt_toward_deg": 200, "ground_relative": true },)"
    R"( { "look": "rock", "blocks": [ { "kind": "box", "center_mm": [0, -2000, 400],)"
    R"(   "half_mm": [500, 300, 400], "yaw_deg": 10, "pitch_deg": 5, "outline_color": [1, 0, 0, 1] },)"
    R"(   { "kind": "wedge", "center_mm": [800, -2000, 200], "half_mm": [300, 300, 200] } ] } ])");

void expectSamePlacementColours(StructurePlacement const& a, StructurePlacement const& b) {
    EXPECT_EQ(a.fill_color, b.fill_color);
    EXPECT_EQ(a.grid_color, b.grid_color);
    EXPECT_EQ(a.outline_color, b.outline_color);
    EXPECT_EQ(a.ground_relative, b.ground_relative);
}

TEST(MapCompileFeatureSerialize, RoundTripsCapsulesAndFeatures) {
    ManifestSpec const spec = parseManifest(k_round_trip_manifest);
    ManifestSpec const back = parseManifest(serializeManifest(spec));
    ASSERT_EQ(back.structures.size(), spec.structures.size());
    for (std::size_t i = 0; i < spec.structures.size(); ++i) {
        SCOPED_TRACE(i);
        expectSameSolid(back.structures[i], spec.structures[i]);
    }
    ASSERT_EQ(back.features.size(), spec.features.size());
    for (std::size_t i = 0; i < spec.features.size(); ++i) {
        SCOPED_TRACE(i);
        FeatureSource const& a = spec.features[i];
        FeatureSource const& b = back.features[i];
        EXPECT_EQ(b.look, a.look);
        EXPECT_EQ(b.seed, a.seed);
        EXPECT_EQ(b.mirror, a.mirror);
        ASSERT_EQ(b.blocks.size(), a.blocks.size());
        ASSERT_EQ(b.block_placements.size(), a.block_placements.size());
        for (std::size_t j = 0; j < a.blocks.size(); ++j) {
            SCOPED_TRACE(j);
            expectSameSolid(b.blocks[j], a.blocks[j]);
            expectSamePlacementColours(b.block_placements[j], a.block_placements[j]);
        }
    }
}

TEST(MapCompileFeatureSerialize, ExportThenRebakeGivesEqualStructuresAndFeatures) {
    GameMap const map = bakeText(k_round_trip_manifest, 40);
    ASSERT_FALSE(map.features.empty());
    std::string const dir = tempDir();
    exportMap(map, dir, "features_rt");
    GameMap const back = compileMap(dir + "/features_rt.json");
    EXPECT_EQ(back.features, map.features);
    EXPECT_EQ(mapFeaturesError(back), std::nullopt);
    ASSERT_EQ(back.structures.size(), map.structures.size());
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        SCOPED_TRACE(i);
        expectSameSolid(back.structures[i], map.structures[i]);
        EXPECT_EQ(back.structures[i].surface, map.structures[i].surface);
        EXPECT_EQ(back.structures[i].style, map.structures[i].style);
    }
    EXPECT_EQ(back.structures[0].surface, StructureSurface::k_structured);
    EXPECT_EQ(back.structures[1].surface, StructureSurface::k_structured);
}

// --- smoke: the rock_garden map as the game loads it ------------------------------------------

Vec3<double> capsuleEnd(StructurePrimitive const& s, double sign) {
    double const ax = std::cos(s.yaw_rad) * std::sin(s.pitch_rad);
    double const ay = std::sin(s.yaw_rad) * std::sin(s.pitch_rad);
    double const az = std::cos(s.pitch_rad);
    return {s.center_x_mm + sign * s.half_z_mm * ax, s.center_y_mm + sign * s.half_z_mm * ay,
            s.center_z_mm + sign * s.half_z_mm * az};
}

TEST(MapCompileSmoke, RockGardenBakesItsFeaturesAsTheGameLoadsIt) {
    GameMap const map = loadMap("maps/ubdev_rock_garden.map.ubd");
    EXPECT_EQ(mapFeaturesError(map), std::nullopt);
    ASSERT_EQ(map.structures.size(), 28u);
    for (StructurePrimitive const& s : map.structures) {
        EXPECT_EQ(s.surface, StructureSurface::k_unstructured);
    }

    std::vector<MapFeature> rocks;
    std::vector<MapFeature> cliffs;
    std::vector<MapFeature> crystals;
    for (MapFeature const& f : map.features) {
        (f.look == FeatureLook::k_rock    ? rocks
         : f.look == FeatureLook::k_cliff ? cliffs
                                          : crystals)
            .push_back(f);
    }
    ASSERT_EQ(rocks.size(), 10u);
    ASSERT_EQ(cliffs.size(), 1u);
    ASSERT_EQ(crystals.size(), 1u);

    auto blocks_of = [&](MapFeature const& f) {
        return std::vector<StructurePrimitive>(
            map.structures.begin() + f.first_structure,
            map.structures.begin() + f.first_structure + f.structure_count);
    };
    std::vector<std::vector<StructurePrimitive>> capsule_rocks;
    std::vector<std::vector<StructurePrimitive>> trilithons;
    int altars = 0;
    for (MapFeature const& f : rocks) {
        std::vector<StructurePrimitive> const b = blocks_of(f);
        if (b.size() == 1 && b[0].kind == StructureKind::k_capsule)
            capsule_rocks.push_back(b);
        else if (b.size() == 3)
            trilithons.push_back(b);
        else if (b.size() == 1 && b[0].kind == StructureKind::k_box)
            ++altars;
    }
    EXPECT_EQ(capsule_rocks.size(), 4u);
    EXPECT_EQ(trilithons.size(), 5u);
    EXPECT_EQ(altars, 1);

    // The crystal juts out of the cliff: its lower axis end is inside, its upper end is not.
    std::vector<StructurePrimitive> const cliff = blocks_of(cliffs[0]);
    std::vector<StructurePrimitive> const crystal = blocks_of(crystals[0]);
    ASSERT_EQ(crystal.size(), 1u);
    ASSERT_EQ(crystal[0].kind, StructureKind::k_capsule);
    EXPECT_TRUE(anyContains(cliff, capsuleEnd(crystal[0], -1.0)));
    EXPECT_FALSE(anyContains(cliff, capsuleEnd(crystal[0], +1.0)));

    // Team 1 spawns on the dome: the surface at its zone's anchor is the top of a capsule rock.
    auto const zone = std::find_if(map.spawn_zones.begin(), map.spawn_zones.end(),
                                   [](SpawnZone const& z) { return z.team_id == 1; });
    ASSERT_NE(zone, map.spawn_zones.end());
    double const x = zone->footprint.center_x_mm;
    double const y = zone->footprint.center_y_mm;
    std::optional<double> dome_top;
    for (auto const& rock : capsule_rocks) {
        if (auto const span = structureColumnSpan(rock[0], x, y)) {
            dome_top = std::max(dome_top.value_or(-1e300), span->top_mm);
        }
    }
    ASSERT_TRUE(dome_top.has_value());
    MilliMeterF64 const surface = spawnSurfaceHeight(map, x * mm, y * mm);
    EXPECT_GT(surface, 1000.0 * mm);
    EXPECT_QUANTITY_NEAR(*dome_top * mm, surface, 1e-3 * mm);

    // Each trilithon's uprights (its two lower blocks) leave a gap a heavy suit passes through.
    MilliMeterF64 const heavy_diameter =
        2.0 * MilliMeterF64{suit::describe(suit::SuitType::k_heavy).radius};
    for (auto tri : trilithons) {
        std::sort(tri.begin(), tri.end(),
                  [](auto const& a, auto const& b) { return a.center_z_mm < b.center_z_mm; });
        StructurePrimitive const& u0 = tri[0];
        StructurePrimitive const& u1 = tri[1];
        double const z = (u0.center_z_mm + u1.center_z_mm) / 2.0;
        double const dx = u1.center_x_mm - u0.center_x_mm;
        double const dy = u1.center_y_mm - u0.center_y_mm;
        int const steps = 4000;
        int free_steps = 0;
        for (int i = 0; i <= steps; ++i) {
            double const t = static_cast<double>(i) / steps;
            Vec3<double> const p{u0.center_x_mm + t * dx, u0.center_y_mm + t * dy, z};
            if (!structureContainsPoint(u0, p) && !structureContainsPoint(u1, p)) ++free_steps;
        }
        double const gap_mm = std::hypot(dx, dy) * free_steps / steps;
        EXPECT_GT(gap_mm * mm, heavy_diameter);
    }
}

}  // namespace
}  // namespace unbound
