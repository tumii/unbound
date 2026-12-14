/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/feature_mesh.hpp"
#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/types.hpp"

namespace unbound::render3d {
namespace {

// End to end through the renderer's entry points on the shipped map: loadMap, buildStructureMesh,
// appendFeatureMeshes and featureLights. The map carries both a crystal and a non-crystal feature,
// so both mesh paths and the light path run.
TEST(FeatureMeshSmokeTest, RockGardenBuildsBoundedFeatureMeshesAndOneLightPerCrystal) {
    GameMap const map = loadMap("maps/ubdev_rock_garden.map.ubd");
    auto const crystal_count = static_cast<std::size_t>(std::ranges::count_if(
        map.features, [](MapFeature const& f) { return f.look == FeatureLook::k_crystal; }));
    ASSERT_GT(crystal_count, 0u);
    ASSERT_LT(crystal_count, map.features.size());

    auto const start = std::chrono::steady_clock::now();
    StructureMesh mesh = buildStructureMesh(map);
    std::size_t const structure_batches = mesh.batches.size();
    appendFeatureMeshes(map, &mesh);
    double const seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("rock_garden structure + feature meshes: %.3f s\n", seconds);

    ASSERT_EQ(mesh.batches.size(), structure_batches + map.features.size());
    for (std::size_t k = 0; k < map.features.size(); ++k) {
        MapFeature const& f = map.features[k];
        StructureBatch const& b = mesh.batches[structure_batches + k];
        EXPECT_TRUE(b.feature) << k;
        EXPECT_GT(b.index_count, 0u) << k;
        if (f.look == FeatureLook::k_crystal) {
            continue;
        }
        for (std::uint32_t i = b.first_index; i < b.first_index + b.index_count; ++i) {
            auto const& p = mesh.vertices[mesh.indices[i]].position;
            double const d = featureCollisionDistanceMm(map, f, Vec3d{p[0], p[1], p[2]});
            ASSERT_LE(std::abs(d), featureMeshBoundMm(featureCellMm(map, f)) + 1e-2)
                << "feature " << k;
        }
        // Closed: every edge (by position) in exactly two triangles. ISSUE 26-11-02-16:
        // ambiguous surface-nets faces can open a mesh; counted, printed, held under 1%.
        using Key = std::tuple<float, float, float>;
        std::map<std::pair<Key, Key>, int> uses;
        for (std::uint32_t t = b.first_index; t < b.first_index + b.index_count; t += 3) {
            for (int e = 0; e < 3; ++e) {
                auto const& p = mesh.vertices[mesh.indices[t + e]].position;
                auto const& q = mesh.vertices[mesh.indices[t + ((e + 1) % 3)]].position;
                Key a{p[0], p[1], p[2]};
                Key c{q[0], q[1], q[2]};
                if (c < a) {
                    std::swap(a, c);
                }
                ++uses[{a, c}];
            }
        }
        int open = 0;
        for (auto const& [edge, n] : uses) {
            open += (n == 2) ? 0 : 1;
        }
        std::printf("feature %zu: %d of %zu edges not in exactly two triangles\n", k, open,
                    uses.size());
        EXPECT_LE(open * 100, static_cast<int>(uses.size())) << "feature " << k;
    }
    EXPECT_EQ(featureLights(map).size(), crystal_count);
}

// Every shipped map with features: a feature drawn on a cell coarser than k_feature_cell_mm keeps
// the triangle budget, and every rock or cliff vertex lies within its cell's bound.
TEST(FeatureMeshSmokeTest, EveryShippedFeatureKeepsItsCellsBoundAndTheTriangleBudget) {
    int maps_with_features = 0;
    for (auto const& entry : std::filesystem::directory_iterator("maps")) {
        if (!entry.path().filename().string().ends_with(k_map_file_suffix)) {
            continue;
        }
        std::string const path = entry.path().string();
        GameMap const map = loadMap(path);
        if (map.features.empty()) {
            continue;
        }
        ++maps_with_features;
        StructureMesh mesh;
        appendFeatureMeshes(map, &mesh);
        ASSERT_EQ(mesh.batches.size(), map.features.size()) << path;
        for (std::size_t k = 0; k < map.features.size(); ++k) {
            MapFeature const& f = map.features[k];
            StructureBatch const& b = mesh.batches[k];
            double const cell = featureCellMm(map, f);
            if (cell > k_feature_cell_mm) {
                EXPECT_LE(b.index_count / 3, 2 * k_feature_cell_budget) << path << " feature " << k;
            }
            if (f.look == FeatureLook::k_crystal) {
                continue;
            }
            double const bound = featureMeshBoundMm(cell) + 1e-2;
            for (std::uint32_t i = b.first_index; i < b.first_index + b.index_count; ++i) {
                auto const& p = mesh.vertices[mesh.indices[i]].position;
                double const d = featureCollisionDistanceMm(map, f, Vec3d{p[0], p[1], p[2]});
                ASSERT_LE(std::abs(d), bound) << path << " feature " << k;
            }
        }
    }
    EXPECT_GT(maps_with_features, 0);
}

}  // namespace
}  // namespace unbound::render3d
