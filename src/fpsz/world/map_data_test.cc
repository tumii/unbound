#include "src/fpsz/world/map_data.hpp"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>

#include "gtest/gtest.h"
#include "src/fpsz/world/structure_primitive.hpp"

namespace fpsz {
namespace {

std::string tempPath(char const* name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

GameMap makeMap() {
    GameMap map;
    map.width_m = 40.0;
    map.depth_m = 20.0;
    map.cell_size_m = 4.0;

    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f};
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
        layer.normals_xyz_m[i * 3 + 0] = 0.0f;
        layer.normals_xyz_m[i * 3 + 1] = 0.0f;
        layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    }
    map.layers.push_back(std::move(layer));
    return map;
}

// Writes a v1 file (FPSZMAP1, no trailing structure section) for the map's
// extent + layer 0, so the loader's v1-compat path can be exercised.
void writeV1File(GameMap const& map, std::string const& path) {
    std::ofstream out(path, std::ios::binary);
    char const magic[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '1'};
    out.write(magic, sizeof(magic));
    auto raw = [&](auto const& v) { out.write(reinterpret_cast<char const*>(&v), sizeof(v)); };
    raw(map.width_m);
    raw(map.depth_m);
    raw(map.cell_size_m);
    raw(static_cast<std::uint32_t>(map.layers.size()));
    for (MapLayer const& layer : map.layers) {
        raw(layer.grid_width);
        raw(layer.grid_height);
        std::size_t const cells = static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
        for (std::size_t i = 0; i < cells; ++i) {
            raw(layer.heights_m[i]);
            raw(layer.normals_xyz_m[i * 3 + 0]);
            raw(layer.normals_xyz_m[i * 3 + 1]);
            raw(layer.normals_xyz_m[i * 3 + 2]);
        }
    }
}

TEST(MapDataTest, RoundTripPreservesStructures) {
    GameMap map = makeMap();

    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 1000.0;
    box.center_y_mm = -2000.0;
    box.center_z_mm = 3000.0;
    box.yaw_rad = 0.5;
    box.half_x_mm = 1500.0;
    box.half_y_mm = 250.0;
    box.half_z_mm = 2500.0;
    map.structures.push_back(box);

    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.center_x_mm = -5000.0;
    arc.center_y_mm = 4000.0;
    arc.center_z_mm = 4000.0;
    arc.yaw_rad = 1.25;
    arc.radius_mm = 4000.0;
    arc.sweep_rad = 3.0;
    arc.length_mm = 8000.0;
    arc.arc_concave = false;
    map.structures.push_back(arc);

    std::string const path = tempPath("roundtrip.fpsmap");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_EQ(loaded.structures.size(), 2u);

    StructurePrimitive const& b = loaded.structures[0];
    EXPECT_EQ(b.kind, StructureKind::k_box);
    EXPECT_DOUBLE_EQ(b.center_x_mm, box.center_x_mm);
    EXPECT_DOUBLE_EQ(b.center_z_mm, box.center_z_mm);
    EXPECT_DOUBLE_EQ(b.yaw_rad, box.yaw_rad);
    EXPECT_DOUBLE_EQ(b.half_z_mm, box.half_z_mm);
    EXPECT_TRUE(b.arc_concave);  // default preserved

    StructurePrimitive const& a = loaded.structures[1];
    EXPECT_EQ(a.kind, StructureKind::k_arc);
    EXPECT_DOUBLE_EQ(a.radius_mm, arc.radius_mm);
    EXPECT_DOUBLE_EQ(a.sweep_rad, arc.sweep_rad);
    EXPECT_DOUBLE_EQ(a.length_mm, arc.length_mm);
    EXPECT_FALSE(a.arc_concave);
}

TEST(MapDataTest, RoundTripWithNoStructures) {
    GameMap const map = makeMap();
    std::string const path = tempPath("empty_structures.fpsmap");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    EXPECT_TRUE(loaded.structures.empty());
    ASSERT_EQ(loaded.layers.size(), 1u);
    EXPECT_EQ(loaded.layers[0].grid_width, 3u);
}

TEST(MapDataTest, LoadsV1FileWithZeroStructures) {
    GameMap const map = makeMap();
    std::string const path = tempPath("legacy_v1.fpsmap");
    writeV1File(map, path);

    GameMap const loaded = loadMap(path);
    EXPECT_TRUE(loaded.structures.empty());
    EXPECT_DOUBLE_EQ(loaded.width_m, map.width_m);
    ASSERT_EQ(loaded.layers.size(), 1u);
    EXPECT_EQ(loaded.layers[0].heights_m.size(), 6u);
    EXPECT_FLOAT_EQ(loaded.layers[0].heights_m[4], 4.0f);
}

}  // namespace
}  // namespace fpsz
