/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/layer_clip.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

constexpr std::uint32_t k_n = 17;
constexpr double k_cell_mm = 2000.0;

// Ground, a pair 1..2 and, with `five`, a pair 3..4 above it; a footprint square
// [-5000, 5000]^2 and a shaft circle at (5000, 0), radius 2500, both on base layer 1.
GameMap pairWithFootprintAndShaft(bool bounded, bool five = false) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (double const h : {0.0, 3000.0, 4500.0, 8000.0, 9000.0}) {
        if (!five && h > 5000.0) break;
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    map.layers[1].pair_bounded = bounded;
    Region foot;
    foot.shape = RegionShape::k_polygon;
    foot.sign = RegionSign::k_solid;
    foot.extent = RegionExtent::k_layer_gap;
    foot.base_layer = 1;
    foot.first_point = 0;
    foot.point_count = 4;
    map.region_points = {
        {-5000.0, -5000.0}, {5000.0, -5000.0}, {5000.0, 5000.0}, {-5000.0, 5000.0}};
    map.regions.push_back(foot);
    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.center_x_mm = 5000.0;
    shaft.radius_mm = 2500.0;
    map.regions.push_back(shaft);
    buildRegionIndex(&map);
    return map;
}

void expectSameLoop(std::vector<BoundaryLoopVertex> const& got,
                    std::vector<BoundaryLoopVertex> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(got[i].x_mm, want[i].x_mm);
        EXPECT_EQ(got[i].y_mm, want[i].y_mm);
    }
}

TEST(LayerClipTest, AShaftAndAFootprintClipBothLayersOfThePairWithKeepOnTheFootprint) {
    GameMap const map = pairWithFootprintAndShaft(/*bounded=*/true, /*five=*/true);
    for (double const arc : {300.0, 900.0}) {
        SCOPED_TRACE(arc);
        std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, arc);
        ASSERT_EQ(clips.size(), map.layers.size());
        EXPECT_TRUE(clips[0].empty());
        EXPECT_TRUE(clips[3].empty());
        EXPECT_TRUE(clips[4].empty());
        for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
            ASSERT_EQ(clips[layer].size(), 2u) << "layer " << layer;
            for (LayerClip const& clip : clips[layer]) {
                ASSERT_NE(clip.region, nullptr);
                bool const is_foot = clip.region == &map.regions[0];
                EXPECT_TRUE(is_foot || clip.region == &map.regions[1]);
                EXPECT_EQ(clip.keep, is_foot);
                expectSameLoop(clip.loop, regionBoundaryLoop(map, *clip.region, arc));
                for (std::size_t i = 0; i < clip.loop.size(); ++i) {
                    XY const p = loopXY(clip, i);
                    EXPECT_EQ(p.x, clip.loop[i].x_mm.numerical_value_in(mm));
                    EXPECT_EQ(p.y, clip.loop[i].y_mm.numerical_value_in(mm));
                    EXPECT_GE(p.x, clip.min_x);
                    EXPECT_LE(p.x, clip.max_x);
                    EXPECT_GE(p.y, clip.min_y);
                    EXPECT_LE(p.y, clip.max_y);
                }
            }
        }
    }
}

TEST(LayerClipTest, AnUnflaggedFootprintClipsNothingAndTheShaftStillClips) {
    GameMap const map = pairWithFootprintAndShaft(/*bounded=*/false);
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, 300.0);
    ASSERT_EQ(clips.size(), 3u);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        ASSERT_EQ(clips[layer].size(), 1u);
        EXPECT_EQ(clips[layer][0].region, &map.regions[1]);
        EXPECT_FALSE(clips[layer][0].keep);
    }
}

TEST(LayerClipTest, PointInLoopIsInsideTheLoopPolygon) {
    GameMap const map = pairWithFootprintAndShaft(/*bounded=*/true);
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, 300.0);
    for (LayerClip const& clip : clips[1]) {
        bool const is_foot = clip.keep;
        EXPECT_EQ(pointInLoop(clip, 0.0, 0.0), is_foot);
        EXPECT_EQ(pointInLoop(clip, 6000.0, 0.0), !is_foot);
        EXPECT_FALSE(pointInLoop(clip, -12'000.0, 9000.0));
    }
}

TEST(LayerClipTest, DrawnAtBoundedIsInsideAFootprintAndOutsideEveryShaft) {
    GameMap const map = pairWithFootprintAndShaft(/*bounded=*/true);
    std::vector<LayerClip> const clips = buildLayerClips(map, 300.0)[1];
    EXPECT_TRUE(drawnAt(clips, true, 0.0, 0.0));         // footprint
    EXPECT_FALSE(drawnAt(clips, true, -12'000.0, 0.0));  // outside every footprint
    EXPECT_FALSE(drawnAt(clips, true, 4000.0, 0.0));     // footprint, in the shaft
    EXPECT_FALSE(drawnAt(clips, true, 6000.0, 0.0));     // shaft, outside the footprint
}

TEST(LayerClipTest, DrawnAtUnboundedIsEverywhereOutsideEveryShaft) {
    GameMap const map = pairWithFootprintAndShaft(/*bounded=*/false);
    std::vector<LayerClip> const clips = buildLayerClips(map, 300.0)[1];
    EXPECT_TRUE(drawnAt(clips, false, 0.0, 0.0));
    EXPECT_TRUE(drawnAt(clips, false, -12'000.0, 0.0));
    EXPECT_FALSE(drawnAt(clips, false, 4000.0, 0.0));
    EXPECT_FALSE(drawnAt(clips, false, 6000.0, 0.0));
    EXPECT_TRUE(drawnAt({}, false, 0.0, 0.0));  // a layer without clips draws everywhere
    EXPECT_FALSE(drawnAt({}, true, 0.0, 0.0));  // a bounded one without footprint nowhere
}

}  // namespace
}  // namespace unbound::render3d
