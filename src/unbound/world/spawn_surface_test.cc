/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/spawn_surface.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// spawnSurfaceHeight and the structure grid: the structure tops are found with a grid, without one
// and with one that no longer covers the map, and the grid changes no bit of any height.
namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;

StructurePrimitive boxAt(double x, double y, double z, double half_xy, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = x;
    s.center_y_mm = y;
    s.center_z_mm = z;
    s.half_x_mm = half_xy;
    s.half_y_mm = half_xy;
    s.half_z_mm = half_z;
    return s;
}

GameMap withGrid(GameMap map) {
    map.structure_grid = buildStructureGrid(map.structures);
    return map;
}

GameMap withoutGrid(GameMap map) {
    map.structure_grid = StructureGrid{};
    return map;
}

// Compares the height on a gridded map and on its copy with a default grid, over many points.
class GridComparison {
   public:
    explicit GridComparison(GameMap const& map)
        : m_map(map), m_reference(withoutGrid(map)), m_bare(m_reference) {
        m_bare.structures.clear();
        EXPECT_TRUE(structureGridCovers(m_map.structure_grid, m_map.structures.size()));
        EXPECT_FALSE(structureGridCovers(m_reference.structure_grid, m_map.structures.size()));
    }

    void at(double x_mm, double y_mm) {
        MilliMeterF64 const got = spawnSurfaceHeight(m_map, x_mm * mm, y_mm * mm);
        MilliMeterF64 const want = spawnSurfaceHeight(m_reference, x_mm * mm, y_mm * mm);
        using Bits = std::array<std::byte, sizeof(MilliMeterF64)>;
        if (std::bit_cast<Bits>(got) != std::bit_cast<Bits>(want) && ++m_mismatches <= 5) {
            ADD_FAILURE() << "at (" << x_mm << ", " << y_mm << ")";
            EXPECT_QUANTITY_EQ(got, want);
        }
        if (want != spawnSurfaceHeight(m_bare, x_mm * mm, y_mm * mm)) ++m_on_structures;
    }

    [[nodiscard]] int mismatches() const { return m_mismatches; }
    /// The points whose height is a structure's top, not the ground's.
    [[nodiscard]] int onStructures() const { return m_on_structures; }

   private:
    GameMap const& m_map;
    GameMap m_reference;
    GameMap m_bare;
    int m_mismatches = 0;
    int m_on_structures = 0;
};

// The plan-view box of a zone's footprint, as {min x, min y, max x, max y}.
std::array<double, 4> planBox(GameMap const& map, PlanShape const& s) {
    switch (s.shape) {
        case RegionShape::k_circle:
            return {s.center_x_mm - s.radius_mm, s.center_y_mm - s.radius_mm,
                    s.center_x_mm + s.radius_mm, s.center_y_mm + s.radius_mm};
        case RegionShape::k_wall:
            return {std::min(s.ax_mm, s.bx_mm) - s.half_width_mm,
                    std::min(s.ay_mm, s.by_mm) - s.half_width_mm,
                    std::max(s.ax_mm, s.bx_mm) + s.half_width_mm,
                    std::max(s.ay_mm, s.by_mm) + s.half_width_mm};
        case RegionShape::k_polygon: {
            RegionPoint const& first = map.region_points.at(s.first_point);
            std::array<double, 4> b{first.x_mm, first.y_mm, first.x_mm, first.y_mm};
            for (std::size_t i = 1; i < s.point_count; ++i) {
                RegionPoint const& p = map.region_points.at(s.first_point + i);
                b = {std::min(b[0], p.x_mm), std::min(b[1], p.y_mm), std::max(b[2], p.x_mm),
                     std::max(b[3], p.y_mm)};
            }
            return b;
        }
    }
    return {};
}

class BakedMapSpawnSurfaceTest : public ::testing::TestWithParam<std::string> {};

}  // namespace

// -- Hand-built maps
// -------------------------------------------------------------------------------

TEST(SpawnSurfaceHeightTest, AMapWithoutAGridStillFindsTheStructuresTop) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(2000.0, -1000.0, 1500.0, 1000.0, 500.0));
    ASSERT_FALSE(structureGridCovers(map.structure_grid, map.structures.size()));
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(map, 2000.0 * mm, -1000.0 * mm), 2000.0 * mm);
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(map, 5000.0 * mm, -1000.0 * mm), 0.0 * mm);
}

TEST(SpawnSurfaceHeightTest, AGridThatNoLongerCoversTheCountStillFindsTheAddedStructure) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(-5000.0, 0.0, 500.0, 500.0, 500.0));
    map = withGrid(map);
    map.structures.push_back(boxAt(5000.0, 0.0, 1000.0, 500.0, 1000.0));
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(map, 5000.0 * mm, 0.0 * mm), 2000.0 * mm);
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(map, -5000.0 * mm, 0.0 * mm), 1000.0 * mm);
}

TEST(SpawnSurfaceHeightTest, AGriddedZoneSpanPicksTheTopInsideItUnderAHigherOne) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, 1000.0, 1500.0, 1000.0));  // top 2000
    map.structures.push_back(boxAt(0.0, 0.0, 5000.0, 1500.0, 1000.0));  // top 6000
    map = withGrid(map);
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm), 6000.0 * mm);

    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.radius_mm = 1000.0;
    zone.z_span = ZSpanMm{1000.0, 3000.0};
    map.spawn_zones.push_back(zone);
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm), 2000.0 * mm);
    EXPECT_QUANTITY_EQ(spawnSurfaceHeight(withoutGrid(map), 0.0 * mm, 0.0 * mm), 2000.0 * mm);
}

TEST(SpawnSurfaceHeightTest, TheGridChangesNoBitForAnyKind) {
    std::vector<StructurePrimitive> solids;
    auto const add = [&solids](StructureKind kind) -> StructurePrimitive& {
        // A row of 12 m steps; every kind reads its own subset of these fields.
        StructurePrimitive s = boxAt(-48'000.0 + 12'000.0 * static_cast<double>(solids.size()),
                                     700.0, 4000.0, 2000.0, 1500.0);
        s.kind = kind;
        s.yaw_rad = 0.7;
        s.radius_mm = 1200.0;
        solids.push_back(s);
        return solids.back();
    };
    add(StructureKind::k_box);
    add(StructureKind::k_box).pitch_rad = 0.4;
    add(StructureKind::k_box).top_inset_pos_x_mm = -900.0;
    add(StructureKind::k_wedge).roll_rad = 0.3;
    StructurePrimitive& arc = add(StructureKind::k_arc);
    arc.sweep_rad = 1.5 * k_pi;
    arc.length_mm = 5000.0;
    arc.slope = 0.2;
    add(StructureKind::k_frustum).top_radius_mm = 500.0;
    add(StructureKind::k_sphere);
    StructurePrimitive& bend = add(StructureKind::k_bend);
    bend.sweep_rad = k_pi;
    bend.bend_radius_mm = 1800.0;
    bend.bend_rad = k_pi / 2.0;
    add(StructureKind::k_capsule).pitch_rad = 0.6;

    GameMap map = vastFlatFloor();
    map.structures = solids;
    map = withGrid(map);
    std::mt19937 rng(5u);
    std::uniform_real_distribution<double> offset(-4500.0, 4500.0);
    for (StructurePrimitive const& s : solids) {
        SCOPED_TRACE(static_cast<int>(s.kind));
        GridComparison compare(map);
        for (int i = 0; i < 400; ++i) {
            compare.at(s.center_x_mm + offset(rng), s.center_y_mm + offset(rng));
        }
        EXPECT_EQ(compare.mismatches(), 0);
        EXPECT_GT(compare.onStructures(), 10);
    }
}

// -- Baked maps
// ------------------------------------------------------------------------------------

TEST_P(BakedMapSpawnSurfaceTest, TheGridChangesNoBitOnBesideAndAwayFromStructures) {
    GameMap const map = loadMap("maps/" + GetParam() + ".map.ubd");
    ASSERT_GT(map.structures.size(), 50u);
    GridComparison compare(map);
    std::mt19937 rng(30u);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<std::size_t> pick(0, map.structures.size() - 1);
    for (int i = 0; i < 1000; ++i) {
        StructurePrimitive const& s = map.structures[pick(rng)];
        StructureBounds const b = structureBounds(s);
        double const x = b.min_mm.x + (b.max_mm.x - b.min_mm.x) * unit(rng);
        double const y = b.min_mm.y + (b.max_mm.y - b.min_mm.y) * unit(rng);
        compare.at(s.center_x_mm, s.center_y_mm);
        compare.at(x, y);
        // Beside: at and just past the bounds' sides, where a box a little too small would drop it.
        compare.at(b.min_mm.x, y);
        compare.at(b.max_mm.x + 2000.0 * unit(rng), y);
        compare.at(x, b.max_mm.y);
        compare.at(x, b.min_mm.y - 2000.0 * unit(rng));
        // Anywhere on the map.
        compare.at((unit(rng) - 0.5) * map.width_m * 1000.0,
                   (unit(rng) - 0.5) * map.depth_m * 1000.0);
    }
    EXPECT_EQ(compare.mismatches(), 0);
    EXPECT_GT(compare.onStructures(), 100);
}

INSTANTIATE_TEST_SUITE_P(Maps, BakedMapSpawnSurfaceTest,
                         ::testing::Values("arx_novena_ta", "ubd_skatepark", "ubd_tutorial"),
                         [](auto const& param_info) { return param_info.param; });

TEST(BakedMapZoneSpanTest, TheGridChangesNoBitInsideSpawnZonesWithAZSpan) {
    GameMap const map = loadMap("maps/ubd_tutorial.map.ubd");
    GridComparison compare(map);
    std::mt19937 rng(40u);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    int inside = 0;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (!zone.z_span) continue;
        std::array<double, 4> const b = planBox(map, zone.footprint);
        for (int i = 0; i < 200; ++i) {
            double const x = b[0] + (b[2] - b[0]) * unit(rng);
            double const y = b[1] + (b[3] - b[1]) * unit(rng);
            if (!pointInOrOnPlanShape(map, zone.footprint, x, y)) continue;
            ++inside;
            compare.at(x, y);
        }
    }
    EXPECT_EQ(compare.mismatches(), 0);
    EXPECT_GT(inside, 500);
    EXPECT_GT(compare.onStructures(), 50);
}

}  // namespace unbound
