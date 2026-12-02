/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameMap::features: the agreement rules of mapFeaturesError, the .ubdmap round trip of capsules,
// surfaces and features, loadMap's rejections, and the load path a capsule feature takes into the
// structure grid and containment.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

std::string tempPath(std::string const& name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

StructurePrimitive box(StructureSurface surface) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.surface = surface;
    s.half_x_mm = 500.0;
    s.half_y_mm = 500.0;
    s.half_z_mm = 500.0;
    s.center_z_mm = 500.0;
    return s;
}

// A map whose structures have the given surfaces ('s' structured, 'u' unstructured).
GameMap withSurfaces(std::string const& pattern) {
    GameMap map = flatFloor();
    for (char c : pattern) {
        map.structures.push_back(
            box(c == 'u' ? StructureSurface::k_unstructured : StructureSurface::k_structured));
    }
    return map;
}

MapFeature feature(std::uint32_t first, std::uint32_t count) {
    MapFeature f;
    f.first_structure = first;
    f.structure_count = count;
    return f;
}

void expectBreaks(GameMap const& map, char const* what) {
    std::optional<std::string> const err = mapFeaturesError(map);
    ASSERT_TRUE(err.has_value()) << what;
    EXPECT_FALSE(err->empty()) << what;
}

// --- mapFeaturesError: agreement ---

TEST(MapFeaturesErrorTest, NoFeaturesAndNoUnstructuredAgree) {
    EXPECT_FALSE(mapFeaturesError(withSurfaces("")).has_value());
    EXPECT_FALSE(mapFeaturesError(withSurfaces("sss")).has_value());
}

TEST(MapFeaturesErrorTest, OneFeatureCoveringEveryStructureAgrees) {
    GameMap map = withSurfaces("uuu");
    map.features = {feature(0, 3)};
    EXPECT_FALSE(mapFeaturesError(map).has_value());
}

TEST(MapFeaturesErrorTest, TouchingRunsAgree) {
    GameMap map = withSurfaces("uuuuu");
    map.features = {feature(0, 2), feature(2, 3)};
    EXPECT_FALSE(mapFeaturesError(map).has_value());
}

TEST(MapFeaturesErrorTest, RunsAmongStructuredStructuresAgree) {
    GameMap map = withSurfaces("suusuuss");
    map.features = {feature(1, 2), feature(4, 2)};
    EXPECT_FALSE(mapFeaturesError(map).has_value());
}

TEST(MapFeaturesErrorTest, RunEndingExactlyAtTheLastStructureAgrees) {
    GameMap map = withSurfaces("ssuu");
    map.features = {feature(2, 2)};
    EXPECT_FALSE(mapFeaturesError(map).has_value());
}

// --- mapFeaturesError: one map per broken rule ---

std::vector<std::pair<char const*, GameMap>> brokenMaps() {
    std::vector<std::pair<char const*, GameMap>> out;
    {
        GameMap map = withSurfaces("su");
        map.features = {feature(1, 1), feature(2, 0)};
        out.emplace_back("empty run", map);
    }
    {
        GameMap map = withSurfaces("suu");
        map.features = {feature(1, 3)};
        out.emplace_back("run end one past", map);
    }
    {
        GameMap map = withSurfaces("uu");
        map.features = {feature(std::numeric_limits<std::uint32_t>::max(), 2)};
        out.emplace_back("overflowing run", map);
    }
    {
        GameMap map = withSurfaces("uuuu");
        map.features = {feature(0, 2), feature(1, 3)};
        out.emplace_back("overlapping runs", map);
    }
    {
        GameMap map = withSurfaces("uuuu");
        map.features = {feature(2, 2), feature(0, 2)};
        out.emplace_back("descending runs", map);
    }
    {
        GameMap map = withSurfaces("usu");
        map.features = {feature(0, 3)};
        out.emplace_back("structured inside a run", map);
    }
    {
        GameMap map = withSurfaces("uuu");
        map.features = {feature(0, 2)};
        out.emplace_back("unstructured outside every run", map);
    }
    return out;
}

TEST(MapFeaturesErrorTest, EachBrokenRuleGivesAMessage) {
    for (auto const& [what, map] : brokenMaps()) expectBreaks(map, what);
}

TEST(MapFeaturesErrorTest, ZeroCountBreaksAlone) {
    GameMap map = withSurfaces("u");
    map.features = {feature(0, 1), feature(1, 0)};
    expectBreaks(map, "zero count at end");
}

// --- saveMap / loadMap ---

GameMap roundTrip(GameMap const& map, std::string const& name) {
    std::string const path = tempPath(name);
    saveMap(map, path);
    return loadMap(path);
}

TEST(MapFeaturesRoundTripTest, CapsuleFieldsSurfaceAndFeaturesSurvive) {
    GameMap map = flatFloor();
    StructurePrimitive cap;
    cap.kind = StructureKind::k_capsule;
    cap.surface = StructureSurface::k_unstructured;
    cap.center_x_mm = 1234.5;
    cap.center_y_mm = -2345.25;
    cap.center_z_mm = 678.125;
    cap.radius_mm = 432.5;
    cap.half_z_mm = 876.75;
    cap.yaw_rad = -1.3;
    cap.pitch_rad = 0.45;
    cap.roll_rad = 0.2;
    map.structures.push_back(box(StructureSurface::k_structured));
    for (int i = 0; i < 3; ++i) map.structures.push_back(cap);
    map.features = {
        MapFeature{FeatureLook::k_rock, 1, 1, 0},
        MapFeature{FeatureLook::k_cliff, 2, 1, std::numeric_limits<std::uint32_t>::max()},
        MapFeature{FeatureLook::k_crystal, 3, 1, 77},
    };
    ASSERT_FALSE(mapFeaturesError(map).has_value());

    GameMap const loaded = roundTrip(map, "capsule_round_trip.ubdmap");
    ASSERT_EQ(loaded.structures.size(), map.structures.size());
    EXPECT_EQ(loaded.structures[0].surface, StructureSurface::k_structured);
    for (std::size_t i = 1; i < 4; ++i) {
        StructurePrimitive const& got = loaded.structures[i];
        EXPECT_EQ(got.kind, StructureKind::k_capsule);
        EXPECT_EQ(got.surface, StructureSurface::k_unstructured);
        EXPECT_EQ(got.center_x_mm, cap.center_x_mm);
        EXPECT_EQ(got.center_y_mm, cap.center_y_mm);
        EXPECT_EQ(got.center_z_mm, cap.center_z_mm);
        EXPECT_EQ(got.radius_mm, cap.radius_mm);
        EXPECT_EQ(got.half_z_mm, cap.half_z_mm);
        EXPECT_EQ(got.yaw_rad, cap.yaw_rad);
        EXPECT_EQ(got.pitch_rad, cap.pitch_rad);
        EXPECT_EQ(got.roll_rad, cap.roll_rad);
    }
    EXPECT_EQ(loaded.features, map.features);
    EXPECT_TRUE(structureGridCovers(loaded.structure_grid, loaded.structures.size()));
}

TEST(MapFeaturesRoundTripTest, NoFeaturesLoadsEmpty) {
    GameMap map = withSurfaces("ss");
    GameMap const loaded = roundTrip(map, "no_features.ubdmap");
    EXPECT_TRUE(loaded.features.empty());
    EXPECT_EQ(loaded.structures.size(), 2U);
}

void expectLoadThrows(GameMap const& map, std::string const& name, std::string const& substring) {
    std::string const path = tempPath(name);
    saveMap(map, path);
    try {
        (void)loadMap(path);
        ADD_FAILURE() << name << ": loadMap did not throw";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(substring), std::string::npos)
            << name << ": " << e.what();
    }
}

TEST(MapFeaturesLoadTest, UnknownKindIsRejected) {
    GameMap map = withSurfaces("s");
    map.structures[0].kind = static_cast<StructureKind>(7);
    expectLoadThrows(map, "bad_kind.ubdmap", "unknown structure kind");
}

TEST(MapFeaturesLoadTest, UnknownSurfaceIsRejected) {
    GameMap map = withSurfaces("s");
    map.structures[0].surface = static_cast<StructureSurface>(2);
    expectLoadThrows(map, "bad_surface.ubdmap", "unknown structure surface");
}

TEST(MapFeaturesLoadTest, UnknownLookIsRejected) {
    GameMap map = withSurfaces("u");
    map.features = {MapFeature{static_cast<FeatureLook>(3), 0, 1, 0}};
    expectLoadThrows(map, "bad_look.ubdmap", "unknown feature look");
}

TEST(MapFeaturesLoadTest, MoreFeaturesThanStructuresIsRejected) {
    GameMap map = withSurfaces("u");
    map.features = {feature(0, 1), feature(1, 1)};
    expectLoadThrows(map, "too_many_features.ubdmap", "bad feature");
}

TEST(MapFeaturesLoadTest, EachBrokenRuleIsRejected) {
    int i = 0;
    for (auto const& [what, map] : brokenMaps()) {
        expectLoadThrows(map, "broken_" + std::to_string(i++) + ".ubdmap", "bad feature");
    }
}

// --- the load path: a capsule feature reaches the structure grid and containment ---

TEST(MapFeaturesSmokeTest, CapsuleFeaturesLoadIntoGridAndContainment) {
    GameMap map = flatFloor();
    map.structures.push_back(box(StructureSurface::k_structured));
    StructurePrimitive rock;
    rock.kind = StructureKind::k_capsule;
    rock.surface = StructureSurface::k_unstructured;
    rock.center_x_mm = 3000.0;
    rock.center_y_mm = 1000.0;
    rock.center_z_mm = 800.0;
    rock.radius_mm = 500.0;
    rock.half_z_mm = 700.0;
    rock.yaw_rad = 1.0;
    rock.pitch_rad = 0.6;
    StructurePrimitive crystal = rock;
    crystal.center_x_mm = -3000.0;
    crystal.yaw_rad = 0.0;
    crystal.pitch_rad = 1.2;
    map.structures.push_back(rock);
    map.structures.push_back(crystal);
    map.features = {MapFeature{FeatureLook::k_rock, 1, 1, 5},
                    MapFeature{FeatureLook::k_crystal, 2, 1, 9}};

    GameMap const loaded = roundTrip(map, "capsule_smoke.ubdmap");
    EXPECT_EQ(loaded.features, map.features);
    ASSERT_EQ(loaded.structures.size(), 3U);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(loaded.structures[i].surface, map.structures[i].surface);
    }
    EXPECT_FALSE(mapFeaturesError(loaded).has_value());

    StructurePrimitive const& got = loaded.structures[1];
    Vec3<double> const a = structureAxes(got).z;
    double const k = got.half_z_mm + 0.5 * got.radius_mm;
    Vec3<double> const p{got.center_x_mm + a.x * k, got.center_y_mm + a.y * k,
                         got.center_z_mm + a.z * k};
    StructureBox query{{p.x - 5.0, p.y - 5.0, p.z - 5.0}, {p.x + 5.0, p.y + 5.0, p.z + 5.0}};
    std::vector<std::uint32_t> candidates;
    structureGridCandidates(loaded.structure_grid, query, &candidates);
    EXPECT_NE(std::find(candidates.begin(), candidates.end(), 1U), candidates.end());
    EXPECT_TRUE(structureContainsPoint(got, p));
}

}  // namespace
}  // namespace unbound
