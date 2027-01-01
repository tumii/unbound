/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/map_data.hpp"

#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_sign.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/terrain_square.hpp"
#include "unbound/common/sign_content.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound {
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

    std::string const path = tempPath("roundtrip.map.ubd");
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

// sky_color is render-only and not part of the file format: a load never carries it.
TEST(MapDataTest, LoadLeavesTheSkyColourEmptyEvenWhenTheSavedMapHadOne) {
    GameMap map = makeMap();
    map.sky_color = LayerRgba{0.1f, 0.2f, 0.3f, 1.0f};
    std::string const path = tempPath("sky.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    EXPECT_FALSE(loaded.sky_color.has_value());
}

// skybox.sun keeps its presence and every field exactly, with and without faces, and
// leaves skybox.stars and the face bytes as saved.
TEST(MapDataTest, RoundTripPreservesSkyboxSunWithAndWithoutFaces) {
    SkySun const sun{-2.718281828459045, 0.1234567890123,
                     0.0092502450355,    {0.123456f, 0.654321f, 0.999f},
                     1.2345678f,         0.0076543f};
    for (bool const has_sun : {false, true}) {
        for (std::uint32_t const face_size : {0u, 4u}) {
            for (float const stars : {1.0f, 0.0f, 0.61f}) {
                GameMap map = makeMap();
                map.skybox.stars = stars;
                map.skybox.face_size = face_size;
                map.skybox.rgba.resize(6u * face_size * face_size * 4u);
                for (std::size_t i = 0; i < map.skybox.rgba.size(); ++i) {
                    map.skybox.rgba[i] = static_cast<std::uint8_t>((i * 37 + 11) % 256);
                }
                if (has_sun) map.skybox.sun = sun;
                std::string const path = tempPath("sun.map.ubd");
                saveMap(map, path);
                GameMap const loaded = loadMap(path);
                SCOPED_TRACE(::testing::Message() << "has_sun " << has_sun << " face_size "
                                                  << face_size << " stars " << stars);
                EXPECT_EQ(loaded.skybox.stars, stars);
                EXPECT_EQ(loaded.skybox.face_size, face_size);
                EXPECT_EQ(loaded.skybox.rgba, map.skybox.rgba);
                ASSERT_EQ(loaded.skybox.sun.has_value(), has_sun);
                if (has_sun) {
                    EXPECT_EQ(loaded.skybox.sun->azimuth_rad, sun.azimuth_rad);
                    EXPECT_EQ(loaded.skybox.sun->elevation_rad, sun.elevation_rad);
                    EXPECT_EQ(loaded.skybox.sun->diameter_rad, sun.diameter_rad);
                    EXPECT_EQ(loaded.skybox.sun->color, sun.color);
                    EXPECT_EQ(loaded.skybox.sun->intensity, sun.intensity);
                    EXPECT_EQ(loaded.skybox.sun->ambient, sun.ambient);
                }
            }
        }
    }
}

// LayerStyle's defaults ARE the contract (an unstyled layer renders exactly as the shader's
// built-in
// constants do) -- unlike most values, these numbers are the test's business.
TEST(LayerStyleTest, DefaultsMatchTheDocumentedUnstyledLook) {
    LayerStyle const style;
    LayerStyle const expected{
        LayerRgba{0.0f, 0.0f, 0.0f, 0.0f},
        LayerRgba{0.5f, 0.5f, 0.6f, 0.2f},
        LayerRgba{0.3f, 0.3f, 0.3f, 0.3f},
    };
    EXPECT_EQ(style, expected);
}

TEST(StructureStyleTest, DefaultsFillOpaqueGridOpaqueOutlineOff) {
    StructureStyle const style;
    EXPECT_FLOAT_EQ(style.fill_color.a, 1.0f);
    EXPECT_FLOAT_EQ(style.outline_color.a, 0.0f);
}

TEST(MapDataTest, RoundTripPreservesStructureStyleMapDefaultAndPerStructure) {
    GameMap map = makeMap();
    map.structure_style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    map.structure_style.grid_color = LayerRgba{0.15f, 0.25f, 0.35f, 0.45f};
    map.structure_style.outline_color = LayerRgba{0.75f, 0.0f, 1.0f, 1.0f};

    StructurePrimitive styled;
    styled.kind = StructureKind::k_box;
    styled.half_x_mm = 1000.0;
    styled.style = map.structure_style;
    styled.style.outline_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    map.structures.push_back(styled);

    StructurePrimitive plain;
    plain.kind = StructureKind::k_box;
    plain.half_x_mm = 2000.0;
    map.structures.push_back(plain);  // left at StructureStyle{}, the type default

    std::string const path = tempPath("structure_style.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    EXPECT_EQ(loaded.structure_style, map.structure_style);
    ASSERT_EQ(loaded.structures.size(), 2u);
    EXPECT_EQ(loaded.structures[0].style, styled.style);
    EXPECT_TRUE(loaded.structures[1].style == StructureStyle{});
}

TEST(StructureStyleTest, DefaultHasNoOutlineSpawnZone) {
    EXPECT_EQ(StructureStyle{}.outline_spawn_zone, k_no_outline_spawn_zone);
}

// makeMap with `zone_count` circle spawn zones and one box per entry of `outline_zones`, marked
// with that index.
GameMap outlineZoneMap(std::size_t zone_count, std::vector<std::int32_t> const& outline_zones) {
    GameMap map = makeMap();
    for (std::size_t i = 0; i < zone_count; ++i) {
        SpawnZone zone;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.radius_mm = 300.0;
        map.spawn_zones.push_back(zone);
    }
    for (std::int32_t const index : outline_zones) {
        StructurePrimitive box;
        box.kind = StructureKind::k_box;
        box.half_x_mm = 1000.0;
        box.style.outline_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
        box.style.outline_spawn_zone = index;
        map.structures.push_back(box);
    }
    return map;
}

TEST(MapDataTest, RoundTripPreservesEachStructuresOutlineSpawnZone) {
    GameMap const map = outlineZoneMap(3, {0, k_no_outline_spawn_zone, 2});
    std::string const path = tempPath("outline_zone.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), map.structures.size());
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        EXPECT_EQ(loaded.structures[i].style, map.structures[i].style) << i;
    }
}

TEST(MapDataTest, TheMapDefaultAndARegionsStyleLoadWithoutAnOutlineSpawnZone) {
    GameMap map = outlineZoneMap(1, {});
    map.structure_style.outline_spawn_zone = 0;
    Region region;
    region.shape = RegionShape::k_circle;
    region.radius_mm = 500.0;
    region.style = map.structure_style;
    map.regions.push_back(region);
    std::string const path = tempPath("outline_zone_defaults.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    EXPECT_EQ(loaded.structure_style.outline_spawn_zone, k_no_outline_spawn_zone);
    ASSERT_EQ(loaded.regions.size(), 1u);
    ASSERT_TRUE(loaded.regions[0].style.has_value());
    EXPECT_EQ(loaded.regions[0].style->outline_spawn_zone, k_no_outline_spawn_zone);
}

TEST(MapDataTest, LoadRejectsAnOutlineSpawnZoneOutsideTheSpawnZones) {
    struct Case {
        std::size_t zone_count;
        std::int32_t index;
    };
    for (Case const c : {Case{2, -2}, Case{2, 2}, Case{2, 3}, Case{0, 0},
                         Case{2, std::numeric_limits<std::int32_t>::min()},
                         Case{2, std::numeric_limits<std::int32_t>::max()}}) {
        // The bad index stands behind good ones.
        std::string const path = tempPath("outline_zone_bad.map.ubd");
        saveMap(outlineZoneMap(c.zone_count, {k_no_outline_spawn_zone, c.index}), path);
        std::string message;
        try {
            (void)loadMap(path);
        } catch (std::runtime_error const& e) {
            message = e.what();
        }
        EXPECT_NE(message.find("bad outline spawn zone"), std::string::npos)
            << c.index << " of " << c.zone_count << ": " << message;
    }
}

// GameMap::zones (MapZone) and a linked SpawnZone::zone_index round-trip
// through the binary format, and a corrupt zone kind byte is rejected on read.

TEST(MapDataTest, RoundTripPreservesZonesAndLinkedSpawnZoneIndex) {
    GameMap map = makeMap();

    MapZone west;
    west.footprint.shape = RegionShape::k_circle;
    west.footprint.center_x_mm = -1000.0;
    west.footprint.center_y_mm = 500.0;
    west.footprint.radius_mm = 2000.0;
    west.kind = MapZoneKind::k_capture;
    west.owner_team = 0;
    west.name = "west";
    map.zones.push_back(west);

    MapZone east = west;
    east.footprint.center_x_mm = 1000.0;
    east.owner_team = 2;
    east.name = "east";
    map.zones.push_back(east);

    SpawnZone linked;
    linked.footprint.shape = RegionShape::k_circle;
    linked.footprint.center_x_mm = 1000.0;
    linked.footprint.radius_mm = 300.0;
    linked.team_id = 0;
    linked.zone_index = 1;
    map.spawn_zones.push_back(linked);

    SpawnZone unlinked;
    unlinked.footprint.shape = RegionShape::k_circle;
    unlinked.team_id = 1;
    unlinked.zone_index = k_spawn_zone_unlinked;
    map.spawn_zones.push_back(unlinked);

    std::string const path = tempPath("zones.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_EQ(loaded.zones.size(), 2u);
    EXPECT_EQ(loaded.zones[0].name, "west");
    EXPECT_EQ(loaded.zones[0].owner_team, 0);
    EXPECT_EQ(loaded.zones[0].kind, MapZoneKind::k_capture);
    EXPECT_DOUBLE_EQ(loaded.zones[0].footprint.radius_mm, 2000.0);
    EXPECT_EQ(loaded.zones[1].name, "east");
    EXPECT_EQ(loaded.zones[1].owner_team, 2);
    EXPECT_DOUBLE_EQ(loaded.zones[1].footprint.center_x_mm, 1000.0);

    ASSERT_EQ(loaded.spawn_zones.size(), 2u);
    EXPECT_EQ(loaded.spawn_zones[0].zone_index, 1);
    EXPECT_EQ(loaded.spawn_zones[1].zone_index, k_spawn_zone_unlinked);
}

// The writer never validates (map_data.cpp is a raw format, not a schema check -- that is
// map_compile's job): a MapZone::kind holding a raw value the enum never authors round-trips out
// to disk unexamined, and the READER is what rejects it.
TEST(MapDataTest, LoadRejectsUnknownZoneKindByte) {
    GameMap map = makeMap();
    MapZone bad;
    bad.name = "bad";
    bad.kind = static_cast<MapZoneKind>(k_map_zone_kind_count);  // the first byte past the enum
    map.zones.push_back(bad);

    std::string const path = tempPath("bad_zone_kind.map.ubd");
    saveMap(map, path);
    std::string message;
    try {
        (void)loadMap(path);
    } catch (std::runtime_error const& e) {
        message = e.what();
    }
    EXPECT_NE(message.find("unknown zone kind"), std::string::npos) << message;
}

TEST(MapDataTest, RoundTripPreservesAFlagZoneAndEveryFieldOfLinkedAndUnlinkedObjectives) {
    GameMap map = makeMap();
    for (char const* name : {"side", "other side"}) {
        MapZone zone;
        zone.name = name;
        zone.kind = MapZoneKind::k_flag;
        map.zones.push_back(zone);
    }
    map.objectives = {
        MapObjective{ObjectiveKind::k_flag_stand, 0, 1000.5, -2000.25, 300.125, 1},
        MapObjective{ObjectiveKind::k_flag_stand, 1, -4000.0, 5000.0, -6.5, k_objective_unlinked},
        MapObjective{ObjectiveKind::k_flag_stand, 0, 7000.0, 8000.0, 9.75, 0},
        MapObjective{ObjectiveKind::k_flag_stand, 2, 0.0, -1.0, 2.0, k_objective_unlinked},
    };

    std::string const path = tempPath("objective_links.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_EQ(loaded.zones.size(), 2u);
    EXPECT_EQ(loaded.zones[0].kind, MapZoneKind::k_flag);
    EXPECT_EQ(loaded.zones[1].kind, MapZoneKind::k_flag);
    ASSERT_EQ(loaded.objectives.size(), map.objectives.size());
    for (std::size_t i = 0; i < map.objectives.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(loaded.objectives[i].kind, map.objectives[i].kind);
        EXPECT_EQ(loaded.objectives[i].team_id, map.objectives[i].team_id);
        EXPECT_EQ(loaded.objectives[i].x_mm, map.objectives[i].x_mm);
        EXPECT_EQ(loaded.objectives[i].y_mm, map.objectives[i].y_mm);
        EXPECT_EQ(loaded.objectives[i].z_mm, map.objectives[i].z_mm);
        EXPECT_EQ(loaded.objectives[i].zone_index, map.objectives[i].zone_index);
    }
}

TEST(PlayBoundsTest, BoundsContainInsideAndEdgesAndOutside) {
    PlayBoundsMm const bounds{-1000.0, 1000.0, -500.0, 500.0};
    EXPECT_TRUE(boundsContain(bounds, 0.0, 0.0));
    EXPECT_TRUE(boundsContain(bounds, -1000.0, 0.0));
    EXPECT_TRUE(boundsContain(bounds, 1000.0, 0.0));
    EXPECT_TRUE(boundsContain(bounds, 0.0, -500.0));
    EXPECT_TRUE(boundsContain(bounds, 0.0, 500.0));
    EXPECT_FALSE(boundsContain(bounds, -1000.1, 0.0));
    EXPECT_FALSE(boundsContain(bounds, 1000.1, 0.0));
    EXPECT_FALSE(boundsContain(bounds, 0.0, -500.1));
    EXPECT_FALSE(boundsContain(bounds, 0.0, 500.1));
}

TEST(EffectivePlayBoundsTest, AbsentBoundsIsTheMapExtent) {
    GameMap map = makeMap();
    map.width_m = 100.0;
    map.depth_m = 40.0;
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    EXPECT_DOUBLE_EQ(bounds.min_x_mm, -50000.0);
    EXPECT_DOUBLE_EQ(bounds.max_x_mm, 50000.0);
    EXPECT_DOUBLE_EQ(bounds.min_y_mm, -20000.0);
    EXPECT_DOUBLE_EQ(bounds.max_y_mm, 20000.0);
}

TEST(EffectivePlayBoundsTest, SetBoundsReturnedVerbatim) {
    GameMap map = makeMap();
    map.play_bounds = PlayBoundsMm{-10000.0, 20000.0, -5000.0, 5000.0};
    EXPECT_EQ(effectivePlayBounds(map), *map.play_bounds);
}

TEST(EffectivePlayBoundsTest, DefaultGameMapIsAllZeros) {
    GameMap const map;
    EXPECT_EQ(effectivePlayBounds(map), (PlayBoundsMm{0.0, 0.0, 0.0, 0.0}));
}

TEST(MapDataTest, RoundTripAbsentPlayBoundsAndDefaultStyle) {
    GameMap const map = makeMap();
    std::string const path = tempPath("no_play_bounds.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    EXPECT_FALSE(loaded.play_bounds.has_value());
    EXPECT_TRUE(loaded.bounds_style == BoundsStyle{});
}

TEST(MapDataTest, RoundTripPreservesPlayBoundsAndStyle) {
    GameMap map = makeMap();
    map.play_bounds = PlayBoundsMm{-15000.0, 15000.0, -8000.0, 8000.0};
    map.bounds_style.color = LayerRgba{0.2f, 0.9f, 1.0f, 0.8f};
    map.bounds_style.grid_spacing_mm = 2000.0;

    std::string const path = tempPath("play_bounds.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_TRUE(loaded.play_bounds.has_value());
    EXPECT_EQ(*loaded.play_bounds, *map.play_bounds);
    EXPECT_EQ(loaded.bounds_style, map.bounds_style);
}

TEST(MapDataTest, RoundTripPreservesEverySignField) {
    GameMap map = makeMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 100.0, 200.0, 300.0});
    MapSign text;
    text.content = SignContent{.source = SignSource::k_text, .text = "HELLO\nWORLD"};
    text.x_mm = -1234.5;
    text.y_mm = 678.25;
    text.z_mm = 9000.0;
    text.height_mm = 1500.0;
    text.color = LayerRgba{.r = 0.25F, .g = 0.5F, .b = 0.75F, .a = 0.9F};
    text.max_distance_mm = 40000.0;
    MapSign weapon_stats = text;
    weapon_stats.content = SignContent{.source = SignSource::k_weapon_stats,
                                       .weapon = weapon::WeaponType::k_disc_launcher_m};
    weapon_stats.yaw_rad = 1.25;
    MapSign suit_name = text;
    suit_name.content =
        SignContent{.source = SignSource::k_suit_name, .suit = suit::SuitType::k_heavy};
    suit_name.yaw_rad = -2.5;
    suit_name.max_distance_mm = 0.0;
    map.signs = {text, weapon_stats, suit_name};

    std::string const path = tempPath("signs.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    EXPECT_EQ(loaded.signs, map.signs);
    EXPECT_FALSE(loaded.signs.at(0).yaw_rad.has_value());
    EXPECT_TRUE(loaded.signs.at(1).yaw_rad.has_value());
    EXPECT_EQ(loaded.objectives.size(), 1u);
}

// Smoke: the build bakes the testbed map with its demo sign; loading it gives that sign back.
TEST(MapDataTest, TestbedMapLoadsItsDemoSign) {
    GameMap const map = loadMap("maps/ubdev_testbed.map.ubd");
    ASSERT_EQ(map.signs.size(), 1u);
    MapSign const& sign = map.signs[0];
    EXPECT_EQ(sign.content.source, SignSource::k_text);
    EXPECT_EQ(sign.content.text, "TESTBED");
    EXPECT_FALSE(sign.yaw_rad.has_value());
    EXPECT_GT(sign.height_mm, 0.0);
}

TEST(MapDataTest, RoundTripWithoutSignsLoadsNone) {
    GameMap const map = makeMap();
    std::string const path = tempPath("no_signs.map.ubd");
    saveMap(map, path);
    EXPECT_TRUE(loadMap(path).signs.empty());
}

TEST(MapDataTest, RoundTripWithNoStructures) {
    GameMap const map = makeMap();
    std::string const path = tempPath("empty_structures.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    EXPECT_TRUE(loaded.structures.empty());
    ASSERT_EQ(loaded.layers.size(), 1u);
    EXPECT_EQ(loaded.layers[0].grid_width, 3u);
    EXPECT_TRUE(loaded.structure_style == StructureStyle{});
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
    box.yaw_rad = 1.57079632679489662;  // 90 deg: long side spans y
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

// A concave level arc over the origin, axis along world y, whose wall is the band radius 3000 to
// 3300 around the axis at z = 50 000.
StructurePrimitive partialArc(double sweep_start_rad, double sweep_rad) {
    StructurePrimitive pipe;
    pipe.kind = StructureKind::k_arc;
    pipe.center_z_mm = 50'000.0;
    pipe.radius_mm = 3000.0;
    pipe.thickness_mm = 300.0;
    pipe.sweep_start_rad = sweep_start_rad;
    pipe.sweep_rad = sweep_rad;
    pipe.length_mm = 10'000.0;
    pipe.arc_concave = true;
    return pipe;
}

TEST(SpawnSurfaceHeightTest, HalfPipeSpawnsOnItsRideSurfaceNotItsMissingTop) {
    GameMap map = makeMap();
    map.structures.push_back(partialArc(-0.5 * std::numbers::pi, std::numbers::pi));

    // Over the axis: the bottom of the ride surface, not the absent upper shell.
    EXPECT_NEAR(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm), 47'000.0, 1e-6);
    // Off-axis inside the pipe: the ride surface's lower curve.
    EXPECT_NEAR(spawnSurfaceHeight(map, 1800.0 * mm, 0.0 * mm).numerical_value_in(mm),
                50'000.0 - std::sqrt(3000.0 * 3000.0 - 1800.0 * 1800.0), 1e-6);
    // Over the wall between the shells: the flat sweep end at axis height.
    EXPECT_NEAR(spawnSurfaceHeight(map, -3150.0 * mm, 0.0 * mm).numerical_value_in(mm), 50'000.0,
                1e-6);
}

TEST(SpawnSurfaceHeightTest, ASpawnBesideTheUnsweptPartOfAnArcGetsTerrain) {
    GameMap map = makeMap();
    // A quarter-pipe on the local +x side below the axis: no wall where local x < 0.
    map.structures.push_back(partialArc(0.0, 0.5 * std::numbers::pi));

    MilliMeterF64 const terrain = sampleGround(map, -2000.0 * mm, 0.0 * mm).height_mm;
    EXPECT_DOUBLE_EQ(spawnSurfaceHeight(map, -2000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                     terrain.numerical_value_in(mm));
    // The swept side still carries the wall.
    EXPECT_NEAR(spawnSurfaceHeight(map, 2000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                50'000.0 - std::sqrt(3000.0 * 3000.0 - 2000.0 * 2000.0), 1e-6);
}

// ---------------------------------------------------------------------------
// sampleGround -- Torque's two-triangle-per-square interpolation rule.
// ---------------------------------------------------------------------------

// On a planar height field (h = a + b*x_m + c*y_m over the whole grid), the
// two-triangle rule must reproduce the plane exactly at off-lattice points --
// both triangles of a planar square agree, so the diagonal choice cannot
// matter here.
TEST(SampleGroundTerrainSquare, PlanarHeightFieldMatchesThePlaneOffLattice) {
    constexpr double k_a = 5.0, k_b = 0.3, k_c = -0.15;
    constexpr std::uint32_t k_grid = 5;
    constexpr double k_cell_m = 3.0;

    GameMap map;
    map.cell_size_m = k_cell_m;
    map.width_m = (k_grid - 1) * k_cell_m;
    map.depth_m = (k_grid - 1) * k_cell_m;

    MapLayer layer;
    layer.grid_width = k_grid;
    layer.grid_height = k_grid;
    layer.heights_m.resize(k_grid * k_grid);
    layer.normals_xyz_m.assign(k_grid * k_grid * 3, 0.0f);
    for (std::uint32_t iy = 0; iy < k_grid; ++iy) {
        double const y_m = -map.depth_m / 2.0 + iy * k_cell_m;
        for (std::uint32_t ix = 0; ix < k_grid; ++ix) {
            double const x_m = -map.width_m / 2.0 + ix * k_cell_m;
            std::size_t const idx = iy * k_grid + ix;
            layer.heights_m[idx] = static_cast<float>(k_a + k_b * x_m + k_c * y_m);
            layer.normals_xyz_m[idx * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(std::move(layer));

    // A handful of off-lattice interior points, scattered across several
    // cells (not just the one at the grid's centre).
    for (auto const [x_m, y_m] : {std::pair{1.3, -2.7}, std::pair{-4.1, 0.6}, std::pair{5.9, 5.2},
                                  std::pair{-0.4, -5.8}, std::pair{3.0, 3.0}}) {
        double const expected_mm = (k_a + k_b * x_m + k_c * y_m) * 1000.0;
        GroundSample const sample = sampleGround(map, x_m * 1000.0 * mm, y_m * 1000.0 * mm);
        EXPECT_NEAR(sample.height_mm.numerical_value_in(mm), expected_mm, 1e-2)
            << "x_m=" << x_m << " y_m=" << y_m;
    }
}

// On a single saddle-shaped square (the same corner heights terrain_square_
// test.cc exercises directly), a point on each side of the least-deviation
// diagonal must match the triangle formula for that side -- i.e.
// sampleGround is really routing through terrainSquareWeights/Blend, not
// some other interpolation.
TEST(SampleGroundTerrainSquare, SaddlePointOnEachSideOfTheDiagonalMatchesTriangleFormula) {
    constexpr double k_bl = 2.0, k_br = 10.0, k_tl = -5.0, k_tr = 2.5;
    ASSERT_TRUE(terrainSquareSplit45(k_bl, k_br, k_tl, k_tr));  // fixture sanity: Split45

    constexpr double k_cell_m = 4.0;
    GameMap map;
    map.cell_size_m = k_cell_m;
    map.width_m = k_cell_m;
    map.depth_m = k_cell_m;

    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {static_cast<float>(k_bl), static_cast<float>(k_br), static_cast<float>(k_tl),
                       static_cast<float>(k_tr)};
    layer.normals_xyz_m.assign(4 * 3, 0.0f);
    for (int i = 0; i < 4; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));

    double const half_mm = k_cell_m * 1000.0 / 2.0;
    double const cell_mm = k_cell_m * 1000.0;

    // xp=0.7, yp=0.2: in the BL,BR,TR triangle (xp > yp).
    {
        double const xp = 0.7, yp = 0.2;
        double const x_mm = -half_mm + xp * cell_mm;
        double const y_mm = -half_mm + yp * cell_mm;
        double const expected_mm = 1000.0 * (k_bl + xp * (k_br - k_bl) + yp * (k_tr - k_br));
        GroundSample const sample = sampleGround(map, x_mm * mm, y_mm * mm);
        EXPECT_NEAR(sample.height_mm.numerical_value_in(mm), expected_mm, 1e-2);
    }
    // xp=0.2, yp=0.7: in the BL,TL,TR triangle (xp <= yp).
    {
        double const xp = 0.2, yp = 0.7;
        double const x_mm = -half_mm + xp * cell_mm;
        double const y_mm = -half_mm + yp * cell_mm;
        double const expected_mm = 1000.0 * (k_bl + xp * (k_tr - k_tl) + yp * (k_tl - k_bl));
        GroundSample const sample = sampleGround(map, x_mm * mm, y_mm * mm);
        EXPECT_NEAR(sample.height_mm.numerical_value_in(mm), expected_mm, 1e-2);
    }
}

// A course zone kind and optional z spans on zones and spawn zones
// survive the binary format, presence included.
TEST(MapDataTest, RoundTripPreservesCourseKindAndZSpanPresence) {
    GameMap map = makeMap();
    MapZone spanned;
    spanned.footprint.shape = RegionShape::k_circle;
    spanned.footprint.radius_mm = 1500.0;
    spanned.kind = MapZoneKind::k_course;
    spanned.name = "spanned";
    spanned.z_span = ZSpanMm{.min_mm = -250.0, .max_mm = 4750.5};
    map.zones.push_back(spanned);
    MapZone open = spanned;
    open.name = "open";
    open.z_span.reset();
    map.zones.push_back(open);

    SpawnZone spawn_spanned;
    spawn_spanned.footprint.shape = RegionShape::k_circle;
    spawn_spanned.footprint.radius_mm = 500.0;
    spawn_spanned.z_span = ZSpanMm{.min_mm = 1000.0, .max_mm = 2000.0};
    map.spawn_zones.push_back(spawn_spanned);
    SpawnZone spawn_open = spawn_spanned;
    spawn_open.z_span.reset();
    map.spawn_zones.push_back(spawn_open);

    std::string const path = tempPath("course_zones.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_EQ(loaded.zones.size(), 2u);
    EXPECT_EQ(loaded.zones[0].kind, MapZoneKind::k_course);
    ASSERT_TRUE(loaded.zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(loaded.zones[0].z_span->min_mm, -250.0);
    EXPECT_DOUBLE_EQ(loaded.zones[0].z_span->max_mm, 4750.5);
    EXPECT_FALSE(loaded.zones[1].z_span.has_value());
    ASSERT_EQ(loaded.spawn_zones.size(), 2u);
    ASSERT_TRUE(loaded.spawn_zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(loaded.spawn_zones[0].z_span->min_mm, 1000.0);
    EXPECT_DOUBLE_EQ(loaded.spawn_zones[0].z_span->max_mm, 2000.0);
    EXPECT_FALSE(loaded.spawn_zones[1].z_span.has_value());
}

// --- spawnSurfaceHeight band rule ---------------------------------
// A floor box under a roof box, both covering the origin; terrain (~0..5 m) is far below both.

constexpr double k_floor_top_mm = 51'000.0;
constexpr double k_roof_top_mm = 61'000.0;

GameMap floorUnderRoof() {
    GameMap map = makeMap();
    StructurePrimitive floor;
    floor.kind = StructureKind::k_box;
    floor.center_z_mm = 50'000.0;
    floor.half_x_mm = 4000.0;
    floor.half_y_mm = 4000.0;
    floor.half_z_mm = 1000.0;
    map.structures.push_back(floor);
    StructurePrimitive roof = floor;
    roof.center_z_mm = 60'000.0;
    map.structures.push_back(roof);
    return map;
}

SpawnZone spannedSpawn(double center_x_mm, double min_mm, double max_mm) {
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = center_x_mm;
    zone.footprint.radius_mm = 1000.0;
    zone.z_span = ZSpanMm{.min_mm = min_mm, .max_mm = max_mm};
    return zone;
}

double surfaceAt(GameMap const& map, double x_mm, double y_mm) {
    return spawnSurfaceHeight(map, x_mm * mm, y_mm * mm).numerical_value_in(mm);
}

TEST(SpawnSurfaceHeightBandTest, WithoutASpawnZoneTheRoofTopWins) {
    GameMap const map = floorUnderRoof();
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_roof_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, ASpanHoldingOnlyTheFloorTopPicksTheFloor) {
    GameMap map = floorUnderRoof();
    map.spawn_zones.push_back(spannedSpawn(0.0, k_floor_top_mm - 500.0, k_floor_top_mm + 500.0));
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_floor_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, ASpanWhoseEdgeEqualsTheFloorTopStillPicksTheFloor) {
    GameMap map = floorUnderRoof();
    map.spawn_zones.push_back(spannedSpawn(0.0, k_floor_top_mm, k_floor_top_mm + 500.0));
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_floor_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, ASpanHoldingNoCandidateFallsBackToTheRoofTop) {
    GameMap map = floorUnderRoof();
    map.spawn_zones.push_back(spannedSpawn(0.0, k_floor_top_mm + 1000.0, k_roof_top_mm - 1000.0));
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_roof_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, APointOutsideTheSpannedFootprintGetsTheRoofTop) {
    GameMap map = floorUnderRoof();
    map.spawn_zones.push_back(spannedSpawn(0.0, k_floor_top_mm - 500.0, k_floor_top_mm + 500.0));
    // (3000, 0) is under both boxes but outside the 1000 mm spawn-zone circle.
    EXPECT_DOUBLE_EQ(surfaceAt(map, 3000.0, 0.0), k_roof_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, OfTwoOverlappingSpannedZonesTheFirstInMapOrderWins) {
    GameMap map = floorUnderRoof();
    map.spawn_zones.push_back(spannedSpawn(0.0, k_floor_top_mm - 500.0, k_floor_top_mm + 500.0));
    map.spawn_zones.push_back(spannedSpawn(0.0, k_roof_top_mm - 500.0, k_roof_top_mm + 500.0));
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_floor_top_mm);

    std::swap(map.spawn_zones[0], map.spawn_zones[1]);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_roof_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, AnUnspannedSpawnZoneKeepsTheHighestSurface) {
    GameMap map = floorUnderRoof();
    SpawnZone zone = spannedSpawn(0.0, 0.0, 1.0);
    zone.z_span.reset();
    map.spawn_zones.push_back(zone);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), k_roof_top_mm);
}

TEST(SpawnSurfaceHeightBandTest, APolygonSpawnZonesEastAndNorthEdgesCountAsInside) {
    GameMap map = floorUnderRoof();
    map.region_points = {{.x_mm = -1000.0, .y_mm = -1000.0},
                         {.x_mm = 1000.0, .y_mm = -1000.0},
                         {.x_mm = 1000.0, .y_mm = 1000.0},
                         {.x_mm = -1000.0, .y_mm = 1000.0}};
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_polygon;
    zone.footprint.first_point = 0;
    zone.footprint.point_count = 4;
    zone.z_span = ZSpanMm{.min_mm = k_floor_top_mm - 500.0, .max_mm = k_floor_top_mm + 500.0};
    map.spawn_zones.push_back(zone);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 1000.0, 0.0), k_floor_top_mm);  // east edge
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 1000.0), k_floor_top_mm);  // north edge
    EXPECT_DOUBLE_EQ(surfaceAt(map, 1100.0, 0.0), k_roof_top_mm);   // just outside
}

StructurePrimitive tallFrustum(double bottom_r, double top_r) {
    StructurePrimitive f;
    f.kind = StructureKind::k_frustum;
    f.center_z_mm = 50'000.0;
    f.half_z_mm = 2000.0;  // z in [48 m, 52 m]
    f.radius_mm = bottom_r;
    f.top_radius_mm = top_r;
    return f;
}

TEST(SpawnSurfaceHeightTest, FrustumTopDiscIsFlat) {
    GameMap map = makeMap();
    map.structures.push_back(tallFrustum(4000.0, 2000.0));
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), 52'000.0);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 2000.0), 52'000.0);
    EXPECT_DOUBLE_EQ(surfaceAt(map, -1000.0, 1000.0), 52'000.0);
}

TEST(SpawnSurfaceHeightTest, FrustumSideBandIsLinearInRho) {
    GameMap map = makeMap();
    map.structures.push_back(tallFrustum(4000.0, 2000.0));
    // Half-way through the band: half the height.
    EXPECT_DOUBLE_EQ(surfaceAt(map, 3000.0, 0.0), 50'000.0);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, -3500.0), 49'000.0);
    double const a = surfaceAt(map, 2400.0, 0.0);
    double const b = surfaceAt(map, 2800.0, 0.0);
    double const c = surfaceAt(map, 3200.0, 0.0);
    EXPECT_NEAR(b - a, c - b, 1e-6);
    EXPECT_LT(c, a);
}

TEST(SpawnSurfaceHeightTest, BeyondTheFrustumReturnsTerrain) {
    GameMap map = makeMap();
    map.structures.push_back(tallFrustum(4000.0, 2000.0));
    double const terrain =
        sampleGround(map, 4500.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 4500.0, 0.0), terrain);
}

TEST(SpawnSurfaceHeightTest, WideningFrustumIsFlatOverItsTopDisc) {
    GameMap map = makeMap();
    map.structures.push_back(tallFrustum(2000.0, 4000.0));
    EXPECT_DOUBLE_EQ(surfaceAt(map, 3500.0, 0.0), 52'000.0);
}

TEST(SpawnSurfaceHeightTest, SphereFollowsItsUpperHemisphere) {
    GameMap map = makeMap();
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_z_mm = 50'000.0;
    s.radius_mm = 5000.0;
    map.structures.push_back(s);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 0.0, 0.0), 55'000.0);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 3000.0, 0.0), 54'000.0);
    double const terrain =
        sampleGround(map, 5500.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm);
    EXPECT_DOUBLE_EQ(surfaceAt(map, 5500.0, 0.0), terrain);
}

TEST(SpawnSurfaceHeightTest, FrustumAndSphereIgnoreYaw) {
    GameMap map = makeMap();
    map.structures.push_back(tallFrustum(4000.0, 2000.0));
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = 8000.0;
    s.center_z_mm = 50'000.0;
    s.radius_mm = 3000.0;
    map.structures.push_back(s);
    GameMap yawed = map;
    for (StructurePrimitive& p : yawed.structures) p.yaw_rad = 1.2;
    for (double x : {0.0, 2500.0, 3700.0, 6000.0, 9000.0}) {
        EXPECT_DOUBLE_EQ(surfaceAt(map, x, 700.0), surfaceAt(yawed, x, 700.0)) << x;
    }
}

TEST(MapFormatTest, CircleBoundsFrustumAndSphereRoundTripThroughTheBinary) {
    GameMap map = makeMap();
    map.play_bounds = circleBounds(1000.0, -2000.0, 7500.0);
    StructurePrimitive f;
    f.kind = StructureKind::k_frustum;
    f.center_x_mm = 100.0;
    f.center_y_mm = 200.0;
    f.center_z_mm = 3000.0;
    f.half_z_mm = 1500.0;
    f.radius_mm = 2500.0;
    f.top_radius_mm = 1000.0;
    map.structures.push_back(f);
    StructurePrimitive cone = f;
    cone.top_radius_mm = 0.0;
    map.structures.push_back(cone);
    StructurePrimitive sp;
    sp.kind = StructureKind::k_sphere;
    sp.center_x_mm = -300.0;
    sp.center_y_mm = 400.0;
    sp.center_z_mm = 5000.0;
    sp.radius_mm = 1250.0;
    map.structures.push_back(sp);

    std::string const path = tempPath("drop_roundtrip.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    ASSERT_TRUE(loaded.play_bounds.has_value());
    EXPECT_EQ(*loaded.play_bounds, *map.play_bounds);
    EXPECT_EQ(effectivePlayBounds(loaded), *map.play_bounds);
    ASSERT_EQ(loaded.structures.size(), 3u);
    for (std::size_t i = 0; i < 3; ++i) {
        StructurePrimitive const& a = map.structures[i];
        StructurePrimitive const& b = loaded.structures[i];
        EXPECT_EQ(a.kind, b.kind) << i;
        EXPECT_DOUBLE_EQ(a.center_x_mm, b.center_x_mm) << i;
        EXPECT_DOUBLE_EQ(a.center_y_mm, b.center_y_mm) << i;
        EXPECT_DOUBLE_EQ(a.center_z_mm, b.center_z_mm) << i;
        EXPECT_DOUBLE_EQ(a.half_z_mm, b.half_z_mm) << i;
        EXPECT_DOUBLE_EQ(a.radius_mm, b.radius_mm) << i;
        EXPECT_DOUBLE_EQ(a.top_radius_mm, b.top_radius_mm) << i;
    }
}

TEST(MapDataTest, RoundTripPreservesRegionStyleSetAndAbsent) {
    GameMap map = makeMap();
    Region styled;
    styled.radius_mm = 1000.0;
    StructureStyle style;
    style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    style.grid_color = LayerRgba{0.5f, 0.6f, 0.7f, 0.8f};
    style.outline_color = LayerRgba{1.0f, 0.0f, 0.5f, 1.0f};
    styled.style = style;
    map.regions.push_back(styled);
    Region plain;
    plain.radius_mm = 2000.0;
    map.regions.push_back(plain);
    Region all_default;
    all_default.radius_mm = 3000.0;
    all_default.style = StructureStyle{};
    map.regions.push_back(all_default);

    std::string const path = tempPath("region_style.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_EQ(loaded.regions.size(), 3u);
    ASSERT_TRUE(loaded.regions[0].style.has_value());
    EXPECT_EQ(*loaded.regions[0].style, style);
    EXPECT_FALSE(loaded.regions[1].style.has_value());
    ASSERT_TRUE(loaded.regions[2].style.has_value());
    EXPECT_EQ(*loaded.regions[2].style, StructureStyle{});
}

// --- the climbed layer-0 ground ---

double spawnAt(GameMap const& map, double x_mm, double y_mm) {
    return spawnSurfaceHeight(map, x_mm * mm, y_mm * mm).numerical_value_in(mm);
}

// A cave column: layer 0 is open (void up to the ceiling), so the floor stands, not the slab top.
TEST(SpawnSurfaceClimbTest, ACaveColumnUnderACeilingStaysOnTheFloor) {
    GameMap const map = flatSlabWithShaft();
    EXPECT_DOUBLE_EQ(spawnAt(map, 6000.0, 0.0), 0.0);
}

TEST(SpawnSurfaceClimbTest, AShaftColumnStaysOnTheFloor) {
    GameMap const map = flatSlabWithShaft();
    EXPECT_DOUBLE_EQ(spawnAt(map, 0.0, 0.0), 0.0);
}

// A solid fill between floor and ceiling joins the slab above into one run: its top is the spawn.
TEST(SpawnSurfaceClimbTest, AFloorBuriedUnderAGapFillClimbsToTheTopOfTheRun) {
    GameMap map = flatSlabWithShaft();
    Region fill;
    fill.shape = RegionShape::k_circle;
    fill.sign = RegionSign::k_solid;
    fill.extent = RegionExtent::k_layer_gap;
    fill.base_layer = 0;
    fill.center_x_mm = 5000.0;
    fill.center_y_mm = 5000.0;
    fill.radius_mm = 2000.0;
    map.regions.push_back(fill);
    buildRegionIndex(&map);
    EXPECT_DOUBLE_EQ(spawnAt(map, 5000.0, 5000.0), 4000.0);
    EXPECT_DOUBLE_EQ(spawnAt(map, -5000.0, -5000.0), 0.0) << "outside the fill: unchanged";
}

// A fill that stops below the ceiling: the run ends at the fill top.
TEST(SpawnSurfaceClimbTest, AFloorUnderAPartialFillClimbsOnlyToTheFillTop) {
    GameMap const map = halfHeightDivider();
    EXPECT_NEAR(spawnAt(map, 0.0, 0.0), 2500.0, 1e-6);
    EXPECT_DOUBLE_EQ(spawnAt(map, 0.0, 4000.0), 0.0);
}

// In the strip the run ends at the mid layer (the shaft carved the slab above it).
TEST(SpawnSurfaceClimbTest, TheClimbStopsWhereTheRunEndsEvenWithLayersAbove) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    double const x = 2000.0;
    double const floor = sampleGround(map, x * mm, 0.0 * mm).height_mm.numerical_value_in(mm);
    EXPECT_NEAR(spawnAt(map, x, 0.0), floor + 2000.0, 1.0);
    // Outside the strip the floor is open under the mid layer.
    double const floor_out =
        sampleGround(map, x * mm, 5000.0 * mm).height_mm.numerical_value_in(mm);
    EXPECT_NEAR(spawnAt(map, x, 5000.0), floor_out, 1e-6);
}

// A fill up to an unclosed ceiling makes rock to +infinity: no top to climb to.
TEST(SpawnSurfaceClimbTest, ARunWithNoTopLeavesTheFloorWhereItIs) {
    GameMap const map = verticalSideCavern();
    EXPECT_DOUBLE_EQ(spawnAt(map, 8000.0, 0.0), 0.0);
}

// The climbed ground is one candidate; a higher structure top still wins.
TEST(SpawnSurfaceClimbTest, AHigherStructureTopStillBeatsTheClimbedGround) {
    GameMap map = halfHeightDivider();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_z_mm = 4000.0;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 1000.0;
    box.half_z_mm = 500.0;
    map.structures.push_back(box);
    EXPECT_DOUBLE_EQ(spawnAt(map, 0.0, 0.0), 4500.0);
}

// --- layer round trip ---------------------------------------------------------

std::uint32_t floatBits(float f) { return std::bit_cast<std::uint32_t>(f); }

// A w x h layer whose every sample differs from every other (offset by `seed`), with a normal
// off both horizontal axes and a style that is not the default.
MapLayer distinctLayer(std::uint32_t w, std::uint32_t h, float seed, bool pair_bounded) {
    MapLayer layer;
    layer.grid_width = w;
    layer.grid_height = h;
    for (std::uint32_t i = 0; i < w * h; ++i) {
        layer.heights_m.push_back(seed + 0.1f * static_cast<float>(i) + 1.0e-3f);
        layer.normals_xyz_m.push_back(0.36f + 0.01f * static_cast<float>(i));
        layer.normals_xyz_m.push_back(-0.48f);
        layer.normals_xyz_m.push_back(0.8f - 0.003f * seed);
    }
    layer.style.fill_color = LayerRgba{0.1f + 0.01f * seed, 0.2f, 0.3f, 0.4f};
    layer.style.grid_color = LayerRgba{0.15f, 0.25f, 0.35f, 0.45f};
    layer.style.height_line_color = LayerRgba{0.55f, 0.65f, 0.75f, 0.85f};
    layer.pair_bounded = pair_bounded;
    return layer;
}

// Grid size, heights and normals bit for bit, style and pair_bounded equal.
void expectLayerBitIdentical(MapLayer const& back, MapLayer const& sent, std::size_t l) {
    SCOPED_TRACE(::testing::Message() << "layer " << l);
    EXPECT_EQ(back.grid_width, sent.grid_width);
    EXPECT_EQ(back.grid_height, sent.grid_height);
    ASSERT_EQ(back.heights_m.size(), sent.heights_m.size());
    for (std::size_t i = 0; i < sent.heights_m.size(); ++i) {
        EXPECT_EQ(floatBits(back.heights_m[i]), floatBits(sent.heights_m[i])) << "sample " << i;
    }
    ASSERT_EQ(back.normals_xyz_m.size(), sent.normals_xyz_m.size());
    for (std::size_t i = 0; i < sent.normals_xyz_m.size(); ++i) {
        EXPECT_EQ(floatBits(back.normals_xyz_m[i]), floatBits(sent.normals_xyz_m[i]))
            << "normal float " << i;
    }
    EXPECT_EQ(back.style, sent.style);
    EXPECT_EQ(back.pair_bounded, sent.pair_bounded);
}

GameMap roundTrip(GameMap const& map, char const* name) {
    std::string const path = tempPath(name);
    saveMap(map, path);
    return loadMap(path);
}

TEST(MapDataLayerRoundTrip, OneLayerComesBackBitForBitWithPairBoundedClearAndSet) {
    for (bool const bounded : {false, true}) {
        GameMap map = makeMap();
        map.layers = {distinctLayer(3, 2, 1.0f, bounded)};
        GameMap const loaded = roundTrip(map, "one_layer.map.ubd");
        ASSERT_EQ(loaded.layers.size(), 1u);
        expectLayerBitIdentical(loaded.layers[0], map.layers[0], 0);
    }
}

TEST(MapDataLayerRoundTrip, ThreeLayersComeBackBitForBitInOrder) {
    GameMap map = makeMap();
    map.layers = {distinctLayer(3, 2, 0.0f, false), distinctLayer(3, 2, 5.0f, true),
                  distinctLayer(3, 2, 9.0f, false)};
    GameMap const loaded = roundTrip(map, "three_layers.map.ubd");
    ASSERT_EQ(loaded.layers.size(), 3u);
    for (std::size_t l = 0; l < 3; ++l) expectLayerBitIdentical(loaded.layers[l], map.layers[l], l);
}

// Smoke: the shipped tutorial map saved again and reloaded equals itself in every layer field.
TEST(MapDataLayerRoundTrip, TheTutorialMapRoundTripsEveryLayerField) {
    GameMap const map = loadMap("maps/ubd_tutorial.map.ubd");
    ASSERT_FALSE(map.layers.empty());
    GameMap const loaded = roundTrip(map, "tutorial_again.map.ubd");
    ASSERT_EQ(loaded.layers.size(), map.layers.size());
    for (std::size_t l = 0; l < map.layers.size(); ++l) {
        expectLayerBitIdentical(loaded.layers[l], map.layers[l], l);
    }
}

// Finite boundary values each sit at one sample and come back bit for bit.
TEST(MapDataFiniteHeights, FiniteBoundaryValuesLoadBitForBit) {
    float const boundaries[] = {FLT_MAX, -FLT_MAX, std::numeric_limits<float>::denorm_min(), -0.0f};
    for (float const value : boundaries) {
        SCOPED_TRACE(::testing::Message() << "value bits " << floatBits(value));
        GameMap map = makeMap();
        map.layers = {distinctLayer(3, 2, 1.0f, false)};
        map.layers[0].heights_m[2] = value;
        GameMap const loaded = roundTrip(map, "finite_boundary.map.ubd");
        ASSERT_EQ(loaded.layers.size(), 1u);
        expectLayerBitIdentical(loaded.layers[0], map.layers[0], 0);
    }
}

// One non-finite height, on layer 0 or an upper layer, at the first or last sample, makes
// loadMap throw std::runtime_error naming "non-finite height".
TEST(MapDataFiniteHeights, LoadRejectsANonFiniteHeightOnAnyLayerAtEitherEnd) {
    float const bad_values[] = {std::numeric_limits<float>::quiet_NaN(),
                                std::numeric_limits<float>::infinity(),
                                -std::numeric_limits<float>::infinity()};
    for (float const bad : bad_values) {
        for (std::size_t const layer : {std::size_t{0}, std::size_t{2}}) {
            for (bool const last : {false, true}) {
                SCOPED_TRACE(::testing::Message() << "value " << bad << " layer " << layer
                                                  << (last ? " last" : " first"));
                GameMap map = makeMap();
                map.layers = {distinctLayer(3, 2, 0.0f, false), distinctLayer(3, 2, 5.0f, true),
                              distinctLayer(3, 2, 9.0f, false)};
                std::vector<float>& h = map.layers[layer].heights_m;
                h[last ? h.size() - 1 : 0] = bad;
                std::string const path = tempPath("non_finite.map.ubd");
                saveMap(map, path);
                try {
                    (void)loadMap(path);
                    ADD_FAILURE() << "loadMap accepted a non-finite height";
                } catch (std::runtime_error const& e) {
                    EXPECT_NE(std::string(e.what()).find("non-finite height"), std::string::npos)
                        << e.what();
                }
            }
        }
    }
}

// Smoke: the tutorial map saved unchanged reloads equal; with one layer-1 height set to NaN the
// saved copy fails to load.
TEST(MapDataFiniteHeights, TutorialCopyLoadsAndANaNInLayerOneIsRejected) {
    GameMap map = loadMap("maps/ubd_tutorial.map.ubd");
    ASSERT_GE(map.layers.size(), 2u);
    GameMap const loaded = roundTrip(map, "tutorial_finite.map.ubd");
    ASSERT_EQ(loaded.layers.size(), map.layers.size());
    for (std::size_t l = 0; l < map.layers.size(); ++l) {
        expectLayerBitIdentical(loaded.layers[l], map.layers[l], l);
    }
    ASSERT_FALSE(map.layers[1].heights_m.empty());
    map.layers[1].heights_m[map.layers[1].heights_m.size() / 2] =
        std::numeric_limits<float>::quiet_NaN();
    std::string const path = tempPath("tutorial_nan.map.ubd");
    saveMap(map, path);
    EXPECT_THROW((void)loadMap(path), std::runtime_error);
}

// -- the structure grid: built by loadMap, never written ------------------------------------------

GameMap mapWithSomeStructures() {
    GameMap map = makeMap();
    for (int i = 0; i < 12; ++i) {
        StructurePrimitive s;
        s.kind = i % 3 == 0 ? StructureKind::k_sphere : StructureKind::k_box;
        s.center_x_mm = -15'000.0 + 2500.0 * i;
        s.center_y_mm = (i % 2 == 0 ? 1.0 : -1.0) * 600.0 * i;
        s.center_z_mm = 1000.0 + 100.0 * i;
        s.yaw_rad = 0.2 * i;
        s.half_x_mm = 800.0;
        s.half_y_mm = 400.0;
        s.half_z_mm = 600.0;
        s.radius_mm = 700.0;
        map.structures.push_back(s);
    }
    return map;
}

void expectSameGrid(StructureGrid const& a, StructureGrid const& b) {
    ASSERT_EQ(a.boxes.size(), b.boxes.size());
    for (std::size_t i = 0; i < a.boxes.size(); ++i) {
        EXPECT_EQ(a.boxes[i].min_mm.x, b.boxes[i].min_mm.x);
        EXPECT_EQ(a.boxes[i].min_mm.y, b.boxes[i].min_mm.y);
        EXPECT_EQ(a.boxes[i].min_mm.z, b.boxes[i].min_mm.z);
        EXPECT_EQ(a.boxes[i].max_mm.x, b.boxes[i].max_mm.x);
        EXPECT_EQ(a.boxes[i].max_mm.y, b.boxes[i].max_mm.y);
        EXPECT_EQ(a.boxes[i].max_mm.z, b.boxes[i].max_mm.z);
    }
    EXPECT_EQ(a.cell_mm, b.cell_mm);
    EXPECT_EQ(a.origin_x_mm, b.origin_x_mm);
    EXPECT_EQ(a.origin_y_mm, b.origin_y_mm);
    EXPECT_EQ(a.cells_x, b.cells_x);
    EXPECT_EQ(a.cells_y, b.cells_y);
    EXPECT_EQ(a.cell_offsets, b.cell_offsets);
    EXPECT_EQ(a.cell_ids, b.cell_ids);
    EXPECT_EQ(a.first_cell_x, b.first_cell_x);
    EXPECT_EQ(a.first_cell_y, b.first_cell_y);
}

std::vector<char> fileBytes(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

TEST(MapDataTest, LoadBuildsTheStructureGridOverTheLoadedStructures) {
    GameMap const map = mapWithSomeStructures();
    ASSERT_TRUE(map.structure_grid.boxes.empty());
    std::string const path = tempPath("structure_grid.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), map.structures.size());
    EXPECT_TRUE(structureGridCovers(loaded.structure_grid, loaded.structures.size()));
    expectSameGrid(loaded.structure_grid, buildStructureGrid(loaded.structures));
}

TEST(MapDataTest, SaveDoesNotWriteTheStructureGrid) {
    GameMap map = mapWithSomeStructures();
    std::string const without = tempPath("grid_absent.map.ubd");
    saveMap(map, without);
    map.structure_grid = buildStructureGrid(map.structures);
    ASSERT_TRUE(structureGridCovers(map.structure_grid, map.structures.size()));
    std::string const with = tempPath("grid_present.map.ubd");
    saveMap(map, with);
    std::vector<char> const a = fileBytes(without);
    ASSERT_FALSE(a.empty());
    EXPECT_EQ(a, fileBytes(with));
}

// --- spawnSurfaceHeight's spawn layer ---------------------------------
// flatSlabWithShaft: floor 0, slab [3000, 4000], a void shaft of r = 3000 through it at the origin.

constexpr double k_slab_top_mm = 4000.0;

GameMap slabWithBoxOnTop() {
    GameMap map = flatSlabWithShaft();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 5000.0;
    box.center_y_mm = 5000.0;
    box.center_z_mm = k_slab_top_mm + 500.0;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 1000.0;
    box.half_z_mm = 500.0;
    map.structures.push_back(box);
    return map;
}

TEST(SpawnSurfaceHeightLayerTest, AbsentSpawnLayerIsLayerZero) {
    GameMap const absent = slabWithBoxOnTop();
    GameMap zero = absent;
    zero.spawn_layer = 0u;
    for (auto const& [x, y] : {std::pair{6000.0, -6000.0}, std::pair{0.0, 0.0},
                               std::pair{5000.0, 5000.0}, std::pair{-1234.5, 2777.0}}) {
        EXPECT_DOUBLE_EQ(surfaceAt(zero, x, y), surfaceAt(absent, x, y)) << x << "," << y;
    }
}

TEST(SpawnSurfaceHeightLayerTest, SpawnLayerTwoStartsOnTheSlabTopInAStructureFreeColumn) {
    GameMap map = slabWithBoxOnTop();
    map.spawn_layer = 2u;
    EXPECT_DOUBLE_EQ(surfaceAt(map, 6000.0, -6000.0), k_slab_top_mm);
    EXPECT_DOUBLE_EQ(surfaceAt(map, -6000.0, 0.0), k_slab_top_mm);
}

TEST(SpawnSurfaceHeightLayerTest, SpawnLayerTwoUnderABoxOnTheSlabGivesTheBoxTop) {
    GameMap map = slabWithBoxOnTop();
    map.spawn_layer = 2u;
    EXPECT_DOUBLE_EQ(surfaceAt(map, 5000.0, 5000.0), k_slab_top_mm + 1000.0);
}

TEST(SpawnSurfaceHeightLayerTest, SpanHoldingOnlyTheFloorFallsBackToTheSlabTopOnSpawnLayerTwo) {
    GameMap map = flatSlabWithShaft();
    map.spawn_zones.push_back(spannedSpawn(6000.0, -500.0, 500.0));  // holds the floor at 0
    map.spawn_layer = 2u;
    EXPECT_DOUBLE_EQ(surfaceAt(map, 6000.0, 0.0), k_slab_top_mm);
}

// -- the format version: written after the magic, a mismatch is refused with the rebake hint -----

std::string mapBytes(GameMap const& map, char const* name) {
    std::string const path = tempPath(name);
    saveMap(map, path);
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string writeBytes(std::string const& bytes, char const* name) {
    std::string const path = tempPath(name);
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    return path;
}

std::string loadError(std::string const& path) {
    try {
        (void)loadMap(path);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return {};
}

std::string flagModesError(std::string const& path) {
    try {
        (void)loadMapFlagModes(path);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return {};
}

TEST(MapFormatVersion, SavedFileCarriesTheVersionRightAfterTheMagic) {
    std::string const bytes = mapBytes(makeMap(), "version_head.map.ubd");
    ASSERT_GE(bytes.size(), 8 + sizeof(std::uint32_t));
    std::uint32_t version = 0;
    std::memcpy(&version, bytes.data() + 8, sizeof(version));
    EXPECT_EQ(version, k_map_format_version);
}

TEST(MapFormatVersion, AnOtherVersionIsRefusedWithBothVersionsAndTheRebakeHint) {
    std::string bytes = mapBytes(makeMap(), "version_other.map.ubd");
    for (std::uint32_t const stale : {k_map_format_version - 1, k_map_format_version + 1}) {
        std::memcpy(bytes.data() + 8, &stale, sizeof(stale));
        std::string const path = writeBytes(bytes, "version_other_patched.map.ubd");
        for (std::string const& message : {loadError(path), flagModesError(path)}) {
            EXPECT_NE(message.find("map format version " + std::to_string(stale)),
                      std::string::npos)
                << message;
            EXPECT_NE(message.find(std::to_string(k_map_format_version)), std::string::npos)
                << message;
            EXPECT_NE(message.find(k_map_rebake_hint), std::string::npos) << message;
        }
    }
}

// The layout version is bumped by 0x10000.
TEST(MapFormatVersion, TheLayoutVersionBeforeThisOneIsRefusedWithTheRebakeHint) {
    std::string bytes = mapBytes(makeMap(), "version_previous.map.ubd");
    std::uint32_t const previous = k_map_format_version - 0x10000;
    std::memcpy(bytes.data() + 8, &previous, sizeof(previous));
    std::string const message = loadError(writeBytes(bytes, "version_previous_patched.map.ubd"));
    EXPECT_NE(message.find("map format version " + std::to_string(previous)), std::string::npos)
        << message;
    EXPECT_NE(message.find(k_map_rebake_hint), std::string::npos) << message;
}

TEST(MapFormatVersion, AFileFromBeforeTheVersionFieldIsRefusedAsAVersionMismatch) {
    std::string const bytes = mapBytes(makeMap(), "version_legacy.map.ubd");
    std::string legacy = bytes.substr(0, 8) + bytes.substr(8 + sizeof(std::uint32_t));
    std::string const message = loadError(writeBytes(legacy, "version_legacy_patched.map.ubd"));
    EXPECT_NE(message.find("map format version"), std::string::npos) << message;
    EXPECT_NE(message.find(k_map_rebake_hint), std::string::npos) << message;
}

// A one-flag map with no layer keys and a whole-metre width: its head bytes without the version
// word are 1, 0, 0 and the width's low byte 0, which a version of 1 would have accepted.
TEST(MapFormatVersion, AOneFlagFileWithoutLayerKeysFromBeforeTheVersionFieldIsRefused) {
    GameMap map = makeMap();
    map.flag_modes.one_flag = true;
    map.spawn_layer.reset();
    map.overview_layer.reset();
    std::string const bytes = mapBytes(map, "version_legacy_one_flag.map.ubd");
    std::string legacy = bytes.substr(0, 8) + bytes.substr(8 + sizeof(std::uint32_t));
    std::string const path = writeBytes(legacy, "version_legacy_one_flag_patched.map.ubd");
    for (std::string const& message : {loadError(path), flagModesError(path)}) {
        EXPECT_NE(message.find("map format version"), std::string::npos) << message;
        EXPECT_NE(message.find(k_map_rebake_hint), std::string::npos) << message;
    }
}

// A layer far larger than any read buffer, followed by a small one, comes back bit for bit, and a
// non-finite height deep inside it is reported with its own sample index.
TEST(MapDataLayerRoundTrip, ALargeLayerComesBackBitForBitAndNamesADeepBadSample) {
    GameMap map = makeMap();
    map.layers = {distinctLayer(401, 333, 2.0f, false), distinctLayer(3, 2, 7.0f, true)};
    GameMap const loaded = roundTrip(map, "large_layer.map.ubd");
    ASSERT_EQ(loaded.layers.size(), 2u);
    expectLayerBitIdentical(loaded.layers[0], map.layers[0], 0);
    expectLayerBitIdentical(loaded.layers[1], map.layers[1], 1);

    std::size_t const bad_sample = 401u * 333u - 7u;
    map.layers[0].heights_m[bad_sample] = std::numeric_limits<float>::quiet_NaN();
    std::string const path = tempPath("large_layer_nan.map.ubd");
    saveMap(map, path);
    try {
        (void)loadMap(path);
        ADD_FAILURE() << "loadMap accepted a non-finite height";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("sample " + std::to_string(bad_sample) + " "),
                  std::string::npos)
            << e.what();
    }
}

// dropSkyboxPixels leaves a map with no cubemap and keeps every other field.
TEST(MapDataTest, DropSkyboxPixelsKeepsStarsAndSun) {
    GameMap map = makeMap();
    map.skybox.face_size = 4;
    map.skybox.rgba.assign(6u * 4u * 4u * 4u, std::uint8_t{200});
    map.skybox.stars = 0.25f;
    map.skybox.sun = SkySun{1.0, 0.5, 0.01, {0.9f, 0.8f, 0.7f}, 1.5f, 0.75f};
    GameMap expected = map;
    expected.skybox.face_size = 0;
    expected.skybox.rgba.clear();
    dropSkyboxPixels(map);
    EXPECT_EQ(map.skybox.face_size, 0u);
    EXPECT_TRUE(map.skybox.rgba.empty());
    EXPECT_EQ(map.skybox.stars, 0.25f);
    ASSERT_TRUE(map.skybox.sun.has_value());
    EXPECT_EQ(map.skybox.sun->intensity, 1.5f);
    // Every other saved field is kept: the map saves to the same bytes as a copy taken before the
    // call with only the cube faces removed.
    std::string const dropped_path = tempPath("dropped_sky.map.ubd");
    std::string const expected_path = tempPath("expected_sky.map.ubd");
    saveMap(map, dropped_path);
    saveMap(expected, expected_path);
    EXPECT_EQ(fileBytes(dropped_path), fileBytes(expected_path));
}

}  // namespace
}  // namespace unbound
