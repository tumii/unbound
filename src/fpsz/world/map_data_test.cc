#include "src/fpsz/world/map_data.hpp"

#include <cmath>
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
    arc.sweep_start_rad = 0.75;
    arc.sweep_rad = 3.0;
    arc.length_mm = 8000.0;
    arc.arc_concave = false;
    arc.thickness_mm = 450.0;
    arc.arc_edge = ArcEdge::k_rounded;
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
    EXPECT_DOUBLE_EQ(a.thickness_mm, arc.thickness_mm);
    EXPECT_EQ(a.arc_edge, ArcEdge::k_rounded);
    EXPECT_DOUBLE_EQ(a.sweep_start_rad, arc.sweep_start_rad);

    // The box kept the pipe-only defaults it never set.
    EXPECT_DOUBLE_EQ(b.thickness_mm, 300.0);
    EXPECT_EQ(b.arc_edge, ArcEdge::k_straight);
    EXPECT_DOUBLE_EQ(b.sweep_start_rad, 0.0);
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

// Writes a v2 file (FPSZMAP2: structures, but no per-pipe thickness/edge) for a
// single arc, exercising the loader's v2-compat path.
void writeV2FileWithArc(GameMap const& map, std::string const& path) {
    std::ofstream out(path, std::ios::binary);
    char const magic[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '2'};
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
    raw(static_cast<std::uint32_t>(1));  // one structure
    raw(static_cast<std::uint8_t>(StructureKind::k_arc));
    for (double v : {2000.0, 0.0, 6000.0, 0.0, 0.0, 0.0, 0.0, 3000.0, 1.5, 8000.0}) raw(v);
    raw(static_cast<std::uint8_t>(1));  // arc_concave
}

TEST(MapDataTest, LoadsV2FilePipeWithDefaultThicknessAndStraightEdge) {
    GameMap const map = makeMap();
    std::string const path = tempPath("legacy_v2.fpsmap");
    writeV2FileWithArc(map, path);

    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), 1u);
    StructurePrimitive const& a = loaded.structures[0];
    EXPECT_EQ(a.kind, StructureKind::k_arc);
    EXPECT_DOUBLE_EQ(a.radius_mm, 3000.0);
    EXPECT_TRUE(a.arc_concave);
    EXPECT_DOUBLE_EQ(a.thickness_mm, 300.0);  // v2 default
    EXPECT_EQ(a.arc_edge, ArcEdge::k_straight);
    EXPECT_DOUBLE_EQ(a.sweep_start_rad, 0.0);  // v2 default
}

// Writes a v3 file (FPSZMAP3: structures with thickness/edge, but no sweep
// start) for a single arc, exercising the loader's v3-compat path.
void writeV3FileWithArc(GameMap const& map, std::string const& path) {
    std::ofstream out(path, std::ios::binary);
    char const magic[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '3'};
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
    raw(static_cast<std::uint32_t>(1));  // one structure
    raw(static_cast<std::uint8_t>(StructureKind::k_arc));
    for (double v : {2000.0, 0.0, 6000.0, 0.0, 0.0, 0.0, 0.0, 3000.0, 1.5, 8000.0}) raw(v);
    raw(static_cast<std::uint8_t>(1));  // arc_concave
    raw(450.0);                         // thickness_mm
    raw(static_cast<std::uint8_t>(ArcEdge::k_rounded));
}

TEST(MapDataTest, LoadsV3FilePipeWithDefaultSweepStart) {
    GameMap const map = makeMap();
    std::string const path = tempPath("legacy_v3.fpsmap");
    writeV3FileWithArc(map, path);

    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), 1u);
    StructurePrimitive const& a = loaded.structures[0];
    EXPECT_EQ(a.kind, StructureKind::k_arc);
    EXPECT_DOUBLE_EQ(a.radius_mm, 3000.0);
    EXPECT_DOUBLE_EQ(a.thickness_mm, 450.0);  // v3 carried
    EXPECT_EQ(a.arc_edge, ArcEdge::k_rounded);
    EXPECT_DOUBLE_EQ(a.sweep_start_rad, 0.0);  // v3 default
}

// makeMap()'s heightfield at the sampled points below is ~0..5 m; structure
// tops sit far above it, so "structure wins" is unambiguous.

TEST(SpawnSurfaceHeightTest, NoStructureCoverReturnsTerrain) {
    GameMap const map = makeMap();
    MilliMeterF64 const terrain = sampleGround(map, 0.0 * mm, 0.0 * mm).height_mm;
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm),
                     terrain.numerical_value_in(mm));
}

TEST(SpawnSurfaceHeightTest, BoxTopWinsOverTerrainAndFootprintIsYawed) {
    GameMap map = makeMap();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_z_mm = 50'000.0;
    box.half_x_mm = 4000.0;
    box.half_y_mm = 1000.0;
    box.half_z_mm = 1000.0;
    box.yaw_rad = 1.57079632679489662;  // 90 deg: long side now spans y
    map.structures.push_back(box);

    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 0.0 * mm, 3000.0 * mm).numerical_value_in(mm),
                     51'000.0);  // inside the yawed footprint
    // Unyawed, (0, 3000) would be inside; yawed, (3000, 0) is outside.
    MilliMeterF64 const terrain = sampleGround(map, 3000.0 * mm, 0.0 * mm).height_mm;
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 3000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                     terrain.numerical_value_in(mm));
}

TEST(SpawnSurfaceHeightTest, WedgeTopSlopesAlongLocalX) {
    GameMap map = makeMap();
    StructurePrimitive ramp;
    ramp.kind = StructureKind::k_wedge;
    ramp.center_z_mm = 50'000.0;
    ramp.half_x_mm = 5000.0;
    ramp.half_y_mm = 2000.0;
    ramp.half_z_mm = 3000.0;
    map.structures.push_back(ramp);

    // Slope: -half_z at local -x, +half_z at +x, center height at x = 0.
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, -5000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                     47'000.0);
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm), 50'000.0);
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 5000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                     53'000.0);
}

TEST(SpawnSurfaceHeightTest, ArcOuterRingTopAndAxialBounds) {
    GameMap map = makeMap();
    StructurePrimitive pipe;
    pipe.kind = StructureKind::k_arc;
    pipe.center_z_mm = 50'000.0;
    pipe.radius_mm = 3000.0;
    pipe.thickness_mm = 300.0;
    pipe.sweep_rad = 6.28318530717958648;
    pipe.length_mm = 10'000.0;  // axis along local y: covered for |y| <= 5000
    pipe.arc_concave = true;
    map.structures.push_back(pipe);

    // Directly over the axis: top of the outer shell (radius + thickness).
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm), 53'300.0);
    // Off-axis: the ring's top curve, sqrt(r_out^2 - lx^2) above the axis.
    double const expected = 50'000.0 + std::sqrt(3300.0 * 3300.0 - 3000.0 * 3000.0);
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 3000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                     expected);
    // Past the extrusion length: terrain again.
    MilliMeterF64 const terrain = sampleGround(map, 0.0 * mm, 6000.0 * mm).height_mm;
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, 0.0 * mm, 6000.0 * mm).numerical_value_in(mm),
                     terrain.numerical_value_in(mm));
}

}  // namespace
}  // namespace fpsz
