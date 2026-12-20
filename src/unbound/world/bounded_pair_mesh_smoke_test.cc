/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke (bakeMap -> saveMap/loadMap -> buildTerrainChunks + buildRegionWallMesh): a
// bounded pair with two overlapping footprints and a shaft across a footprint's border, meshed
// through the entry points the game uses. Lives here rather than under render/ so it can depend on
// :map_compile_lib. No wall segment may have the pair's slab on both sides or on neither.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/region_wall_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_n = 21;
constexpr double k_cell_mm = 1000.0;
constexpr double k_clear_of_other_loops_mm = 10.0;
constexpr double k_side_mm = 1.0;

LayerImage uniformImage(std::uint16_t value) {
    LayerImage image;
    image.width = k_n;
    image.height = k_n;
    image.samples.assign(static_cast<std::size_t>(k_n) * k_n, value);
    return image;
}

Region circle(RegionSign sign, double cx, double cy, double radius) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    return r;
}

GameMap bakedBoundedMap() {
    ManifestSpec spec;
    spec.cell_size_mm = k_cell_mm;
    for (int i = 0; i < 3; ++i) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        spec.layers.push_back(src);
    }
    spec.layers[1].bounded = true;
    spec.spawn_layer = 0;
    spec.overview_layer = 2;
    for (Region const& r : {circle(RegionSign::k_solid, -2000.0, 0.0, 4300.0),
                            circle(RegionSign::k_solid, 2700.0, 600.0, 3700.0),
                            circle(RegionSign::k_void, 6300.0, -1000.0, 1900.0)}) {
        spec.regions.push_back(r);
        spec.region_placements.push_back(RegionPlacement{});
    }
    GameMap const baked =
        bakeMap(spec, {uniformImage(2000), uniformImage(3000), uniformImage(4000)});
    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const path = std::string(dir != nullptr ? dir : ".") + "/bounded_smoke.map.ubd";
    saveMap(baked, path);
    return loadMap(path);
}

double distanceToLoop(render3d::LayerClip const& clip, double x, double y) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i + 1 < clip.loop.size(); ++i) {
        render3d::XY const a = render3d::loopXY(clip, i);
        render3d::XY const b = render3d::loopXY(clip, i + 1);
        double const dx = b.x - a.x;
        double const dy = b.y - a.y;
        double const len2 = dx * dx + dy * dy;
        double const t =
            len2 > 0.0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
        best = std::min(best, std::hypot(a.x + t * dx - x, a.y + t * dy - y));
    }
    return best;
}

TEST(BoundedPairMeshSmoke, TerrainAndWallsOfABakedBoundedPairAgreeOnWhereTheSlabEnds) {
    GameMap const map = bakedBoundedMap();
    ASSERT_EQ(map.layers.size(), 3u);
    ASSERT_TRUE(map.layers[1].pair_bounded);

    std::vector<render3d::TerrainChunk> const chunks = render3d::buildTerrainChunks(map);
    bool pair_drawn = false;
    for (render3d::TerrainChunk const& c : chunks)
        pair_drawn = pair_drawn || (c.layer == 1 && !c.indices.empty());
    EXPECT_TRUE(pair_drawn);

    render3d::RegionWallMesh const walls = render3d::buildRegionWallMesh(map);
    ASSERT_FALSE(walls.indices.empty());
    std::vector<render3d::LayerClip> const clips = render3d::buildLayerClips(map, 300.0)[1];
    ASSERT_EQ(clips.size(), 3u);

    int checked = 0;
    for (std::size_t t = 0; t + 2 < walls.indices.size(); t += 3) {
        render3d::TerrainVertex const* v[3] = {&walls.vertices[walls.indices[t]],
                                               &walls.vertices[walls.indices[t + 1]],
                                               &walls.vertices[walls.indices[t + 2]]};
        // A wall triangle spans its segment: its plan extremes are the segment's two ends.
        double min_x = v[0]->position[0], max_x = min_x, min_y = v[0]->position[1], max_y = min_y;
        for (auto const* p : v) {
            min_x = std::min<double>(min_x, p->position[0]);
            max_x = std::max<double>(max_x, p->position[0]);
            min_y = std::min<double>(min_y, p->position[1]);
            max_y = std::max<double>(max_y, p->position[1]);
        }
        double const mx = (min_x + max_x) / 2.0;
        double const my = (min_y + max_y) / 2.0;
        double const nx = v[0]->normal[0];
        double const ny = v[0]->normal[1];
        double const len = std::hypot(nx, ny);
        ASSERT_GT(len, 0.0);
        // Classified only away from where two loops come close (the owner's loop is at 0 mm).
        int near = 0;
        for (render3d::LayerClip const& clip : clips)
            near += distanceToLoop(clip, mx, my) <= k_clear_of_other_loops_mm ? 1 : 0;
        if (near > 1) continue;
        bool const a =
            render3d::drawnAt(clips, true, mx + nx / len * k_side_mm, my + ny / len * k_side_mm);
        bool const b =
            render3d::drawnAt(clips, true, mx - nx / len * k_side_mm, my - ny / len * k_side_mm);
        EXPECT_NE(a, b) << "wall triangle at " << mx << "," << my;
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
