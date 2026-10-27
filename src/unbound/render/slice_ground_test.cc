#include "src/unbound/render/slice_ground.hpp"

#include <cstddef>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render {
namespace {

Slice xSlice() { return Slice{{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}}; }

TEST(SliceGroundColumns, CountAndEvenSpacingIncludeBothEnds) {
    GameMap const map = flatFloor();
    auto const columns = sliceGroundColumns(map, xSlice(), -2000.0, 6000.0, 8);
    ASSERT_EQ(columns.size(), 9U);
    for (std::size_t i = 0; i < columns.size(); ++i) {
        EXPECT_NEAR(columns[i].s_mm, -2000.0 + 1000.0 * static_cast<double>(i), 1e-9);
    }
}

TEST(SliceGroundColumns, FlatFloorIsOneUnboundedBelowSpanAtGroundHeight) {
    GameMap const map = flatFloor();
    for (SliceColumn const& column : sliceGroundColumns(map, xSlice(), -3000.0, 3000.0, 6)) {
        ASSERT_EQ(column.spans.size(), 1U);
        EXPECT_FALSE(column.spans[0].bottom_mm.has_value());
        ASSERT_TRUE(column.spans[0].top_mm.has_value());
        EXPECT_NEAR(*column.spans[0].top_mm,
                    sampleGround(map, column.s_mm * mm, 0.0 * mm).height_mm.numerical_value_in(mm),
                    1e-6);
    }
}

TEST(SliceGroundColumns, SlabColumnsMatchSolidIntervalsAndShaftDropsTheSlab) {
    GameMap const map = flatSlabWithShaft();
    auto const columns = sliceGroundColumns(map, xSlice(), -7000.0, 7000.0, 14);
    for (SliceColumn const& column : columns) {
        auto const expected = solidIntervals(map, column.s_mm * mm, 0.0 * mm);
        ASSERT_EQ(column.spans.size(), expected.size()) << "s=" << column.s_mm;
        for (std::size_t k = 0; k < expected.size(); ++k) {
            EXPECT_EQ(column.spans[k].bottom_mm.has_value(), expected[k].lower.has_value());
            EXPECT_EQ(column.spans[k].top_mm.has_value(), expected[k].upper.has_value());
            if (k > 0 && column.spans[k].bottom_mm && column.spans[k - 1].top_mm) {
                EXPECT_GT(*column.spans[k].bottom_mm, *column.spans[k - 1].top_mm);
            }
        }
    }
    EXPECT_EQ(columns.front().spans.size(), 2U);
    EXPECT_EQ(columns[7].spans.size(), 1U);
}

TEST(SliceGroundColumns, TutorialStartColumnTopsAtTheSpawnSurfaceNotLayerZero) {
    GameMap const map = loadMap("maps/tutorial.fpsmap");
    auto const columns = sliceGroundColumns(map, xSlice(), -190000.0, -189000.0, 1);
    ASSERT_FALSE(columns[0].spans.empty());
    auto const& top = columns[0].spans.back();
    ASSERT_TRUE(top.top_mm.has_value());
    EXPECT_NEAR(*top.top_mm,
                spawnSurfaceHeight(map, -190000.0 * mm, 0.0 * mm).numerical_value_in(mm), 1.0);
    EXPECT_GT(*top.top_mm,
              layerSurfaceAt(map, 0, -190000.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm));
}

}  // namespace
}  // namespace unbound::render
