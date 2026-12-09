/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke on the baked maps/ubd_stalactite.map.ubd, through the entry points the renderers build
// their cutaway from: the map cuts to its ground, the cut floor closes at least what the full
// terrain draws of that layer, hanging structures and features vanish, and no flag stand loses the
// structure it stands on. Counts are never pinned.
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/cutaway.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_bounds.hpp"

namespace unbound::render3d {
namespace {

double planArea(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    double sum = 0.0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            auto const& a = chunk.vertices[chunk.indices[t]].position;
            auto const& b = chunk.vertices[chunk.indices[t + 1]].position;
            auto const& c = chunk.vertices[chunk.indices[t + 2]].position;
            double const twice = (static_cast<double>(b[0]) - a[0]) * (c[1] - a[1]) -
                                 (static_cast<double>(b[1]) - a[1]) * (c[0] - a[0]);
            sum += std::abs(twice) / 2.0;
        }
    }
    return sum;
}

TEST(CutawayStalactiteSmoke, CutsToTheFloorAndKeepsEveryFlagStandSupport) {
    GameMap map = loadMap("maps/ubd_stalactite.map.ubd");
    buildRegionIndex(&map);

    std::optional<std::size_t> const g = cutawayLayer(map);
    ASSERT_EQ(g, std::optional<std::size_t>{0});

    std::vector<TerrainChunk> const cut_floor = buildCutawayChunks(map, *g);
    ASSERT_FALSE(cut_floor.empty());
    for (TerrainChunk const& c : cut_floor) EXPECT_EQ(c.layer, *g);
    // Small relative slack for float summation only.
    double const full_area = planArea(buildTerrainChunks(map), *g);
    EXPECT_GE(planArea(cut_floor, *g), full_area * (1.0 - 1e-6));

    std::vector<bool> const structures_hidden = structuresHiddenInCutaway(map, *g);
    ASSERT_EQ(structures_hidden.size(), map.structures.size());
    std::vector<bool> const features_hidden = featuresHiddenInCutaway(map, structures_hidden);
    ASSERT_EQ(features_hidden.size(), map.features.size());

    std::size_t hidden_structures = 0;
    for (bool h : structures_hidden) hidden_structures += h ? 1 : 0;
    std::size_t hidden_features = 0;
    for (bool h : features_hidden) hidden_features += h ? 1 : 0;
    EXPECT_GT(hidden_structures, 0u);
    EXPECT_GT(hidden_features, 0u);
    EXPECT_LT(hidden_structures, map.structures.size());

    // A flag stand's support: its bounds contain the stand's x, y, its top within 3 m below to
    // 0.5 m above the stand.
    std::vector<MapObjective> const stands = flagStandObjectives(map);
    ASSERT_FALSE(stands.empty());
    std::size_t stand_supports = 0;
    for (std::size_t si = 0; si < stands.size(); ++si) {
        MapObjective const& stand = stands[si];
        for (std::size_t i = 0; i < map.structures.size(); ++i) {
            StructureBounds const b = structureBounds(map.structures[i]);
            bool const under = b.min_mm.x <= stand.x_mm && stand.x_mm <= b.max_mm.x &&
                               b.min_mm.y <= stand.y_mm && stand.y_mm <= b.max_mm.y &&
                               b.max_mm.z >= stand.z_mm - 3000.0 &&
                               b.max_mm.z <= stand.z_mm + 500.0;
            if (under) EXPECT_FALSE(structures_hidden[i]) << "stand " << si << " structure " << i;
            stand_supports += under ? 1 : 0;
        }
    }
    EXPECT_GT(stand_supports, 0u) << "no flag stand has a support structure";
}

}  // namespace
}  // namespace unbound::render3d
