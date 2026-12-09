/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_map.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <stdexcept>
#include <string>

#include "src/unbound/platform/paths.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/viewer_stage.hpp"

// resolveSceneMap's four cases, told apart by the extent and the structure count.
namespace unbound::tools {
namespace {

void expectSameShape(GameMap const& want, GameMap const& got) {
    EXPECT_DOUBLE_EQ(got.width_m, want.width_m);
    EXPECT_DOUBLE_EQ(got.depth_m, want.depth_m);
    EXPECT_EQ(got.structures.size(), want.structures.size());
    EXPECT_EQ(got.layers.size(), want.layers.size());
    EXPECT_EQ(got.sky_color.has_value(), want.sky_color.has_value());
}

std::string tempPath(char const* name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

TEST(ResolveSceneMapTest, NoNameIsTheViewersStage) {
    expectSameShape(viewerStageMap(), resolveSceneMap(""));
}

TEST(ResolveSceneMapTest, FlatIsTheFlatFixture) {
    GameMap const flat = flatGroundMap(k_scene_flat_half_cells);
    expectSameShape(flat, resolveSceneMap("flat"));
    EXPECT_FALSE(resolveSceneMap("flat").sky_color.has_value());
}

TEST(ResolveSceneMapTest, FlatSpansAtLeastFourHundredMetres) {
    GameMap const flat = resolveSceneMap("flat");
    EXPECT_GE(flat.width_m, 400.0);
    EXPECT_GE(flat.depth_m, 400.0);
}

TEST(ResolveSceneMapTest, AnUbdmapPathIsLoadedAsIs) {
    GameMap map = flatFloor();
    map.width_m = 123.0;
    StructurePrimitive box;
    box.half_x_mm = box.half_y_mm = box.half_z_mm = 500.0;
    map.structures.push_back(box);
    map.structures.push_back(box);
    std::string const path = tempPath("scene_map_test.map.ubd");
    saveMap(map, path);
    GameMap const got = resolveSceneMap(path);
    EXPECT_DOUBLE_EQ(got.width_m, 123.0);
    EXPECT_EQ(got.structures.size(), 2U);
}

TEST(ResolveSceneMapTest, AnyOtherNameIsTheShippedMap) {
    GameMap const want = loadMap(platform::resolveRuntimePath("maps/ubdev_testbed.map.ubd"));
    expectSameShape(want, resolveSceneMap("ubdev_testbed"));
    EXPECT_FALSE(resolveSceneMap("ubdev_testbed").sky_color.has_value());
}

TEST(ResolveSceneMapTest, AMissingFileThrows) {
    EXPECT_THROW((void)resolveSceneMap("no_such_map_anywhere"), std::runtime_error);
    EXPECT_THROW((void)resolveSceneMap(tempPath("absent.map.ubd")), std::runtime_error);
}

}  // namespace
}  // namespace unbound::tools
