/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The callout lookup: the nine default compass cells, the even-odd inside test and calloutAt's
// first-authored-area-wins rule over the default names.

#include "src/unbound/world/callout_area.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_callout.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"

namespace unbound {
namespace {

// x and y in [-1500, 1500]: cuts at -500 and 500 on both axes.
PlayBoundsMm const k_box{-1500.0, 1500.0, -1500.0, 1500.0};

std::size_t cell(std::size_t row, std::size_t column) { return row * 3 + column; }

MapCallout callout(std::string name, std::vector<CalloutVertex> outline) {
    return MapCallout{std::move(name), std::move(outline)};
}

GameMap mapWithBox() {
    GameMap map;
    map.play_bounds = k_box;
    return map;
}

// --- defaultCalloutCell -------------------------------------------------------------------

TEST(DefaultCalloutCell, EachCellFromAPointWellInside) {
    double const centres[3] = {-1000.0, 0.0, 1000.0};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t col = 0; col < 3; ++col) {
            EXPECT_EQ(defaultCalloutCell(k_box, centres[col], centres[row]), cell(row, col))
                << "row " << row << " col " << col;
        }
    }
}

TEST(DefaultCalloutCell, IndexOrderMatchesTheNameTable) {
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, -1000.0, -1000.0)], "South West");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, 0.0, -1000.0)], "South");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, 1000.0, -1000.0)], "South East");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, -1000.0, 0.0)], "West");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, 0.0, 0.0)], "Center");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, 1000.0, 0.0)], "East");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, -1000.0, 1000.0)], "North West");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, 0.0, 1000.0)], "North");
    EXPECT_EQ(k_default_callout_names[defaultCalloutCell(k_box, 1000.0, 1000.0)], "North East");
}

TEST(DefaultCalloutCell, ColumnCutsBelongToTheHigherColumn) {
    EXPECT_EQ(defaultCalloutCell(k_box, -501.0, 0.0), cell(1, 0));
    EXPECT_EQ(defaultCalloutCell(k_box, -500.0, 0.0), cell(1, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 499.0, 0.0), cell(1, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 500.0, 0.0), cell(1, 2));
}

TEST(DefaultCalloutCell, RowCutsBelongToTheHigherRow) {
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, -501.0), cell(0, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, -500.0), cell(1, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, 499.0), cell(1, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, 500.0), cell(2, 1));
}

TEST(DefaultCalloutCell, OutsideTheBoxFallsInTheNearestEdgeCell) {
    EXPECT_EQ(defaultCalloutCell(k_box, -9000.0, 0.0), cell(1, 0));
    EXPECT_EQ(defaultCalloutCell(k_box, 9000.0, 0.0), cell(1, 2));
    EXPECT_EQ(defaultCalloutCell(k_box, 1500.0, 0.0), cell(1, 2));
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, -9000.0), cell(0, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, 9000.0), cell(2, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, 0.0, 1500.0), cell(2, 1));
    EXPECT_EQ(defaultCalloutCell(k_box, -9000.0, 9000.0), cell(2, 0));
}

TEST(DefaultCalloutCell, ZeroWidthAxisIsTheMiddleColumn) {
    PlayBoundsMm const thin{200.0, 200.0, -1500.0, 1500.0};
    for (double x : {-5000.0, 199.0, 200.0, 201.0, 5000.0}) {
        EXPECT_EQ(defaultCalloutCell(thin, x, -1000.0), cell(0, 1)) << x;
        EXPECT_EQ(defaultCalloutCell(thin, x, 1000.0), cell(2, 1)) << x;
    }
}

TEST(DefaultCalloutCell, ZeroHeightAxisIsTheMiddleRow) {
    PlayBoundsMm const thin{-1500.0, 1500.0, 300.0, 300.0};
    for (double y : {-5000.0, 300.0, 5000.0}) {
        EXPECT_EQ(defaultCalloutCell(thin, -1000.0, y), cell(1, 0)) << y;
        EXPECT_EQ(defaultCalloutCell(thin, 1000.0, y), cell(1, 2)) << y;
    }
}

// Centre (1000, 0) radius 1500: the enclosing square [-500, 2500] cuts x at 500 and 1500.
TEST(DefaultCalloutCell, CircleBoundsCutTheirEnclosingSquare) {
    PlayBoundsMm const circle = circleBounds(1000.0, 0.0, 1500.0);
    EXPECT_EQ(defaultCalloutCell(circle, 499.0, 0.0), cell(1, 0));
    EXPECT_EQ(defaultCalloutCell(circle, 500.0, 0.0), cell(1, 1));
    EXPECT_EQ(defaultCalloutCell(circle, 1499.0, 0.0), cell(1, 1));
    EXPECT_EQ(defaultCalloutCell(circle, 1500.0, 0.0), cell(1, 2));
    // y over [-1500, 1500]: cuts at -500 and 500.
    EXPECT_EQ(defaultCalloutCell(circle, 1000.0, -501.0), cell(0, 1));
    EXPECT_EQ(defaultCalloutCell(circle, 1000.0, 500.0), cell(2, 1));
    // The same answers as the enclosing rectangle everywhere.
    for (double x = -1000.0; x <= 3000.0; x += 250.0) {
        for (double y = -2000.0; y <= 2000.0; y += 250.0) {
            EXPECT_EQ(defaultCalloutCell(circle, x, y),
                      defaultCalloutCell(boundsAabb(circle), x, y))
                << x << ", " << y;
        }
    }
}

// --- calloutContains ----------------------------------------------------------------------

TEST(CalloutContains, ConvexOutline) {
    MapCallout const square = callout("Box", {{0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}});
    EXPECT_TRUE(calloutContains(square, 500, 500));
    EXPECT_TRUE(calloutContains(square, 10, 990));
    EXPECT_FALSE(calloutContains(square, -10, 500));
    EXPECT_FALSE(calloutContains(square, 500, 1010));
    EXPECT_FALSE(calloutContains(square, 2000, 2000));
}

TEST(CalloutContains, WindingDirectionDoesNotMatter) {
    MapCallout const cw = callout("Box", {{0, 1000}, {1000, 1000}, {1000, 0}, {0, 0}});
    EXPECT_TRUE(calloutContains(cw, 500, 500));
    EXPECT_FALSE(calloutContains(cw, 1500, 500));
}

TEST(CalloutContains, ConcaveNotchIsOutside) {
    // A U: the notch spans x in (400, 600), y above 400.
    MapCallout const u = callout("U", {{0, 0},
                                       {1000, 0},
                                       {1000, 1000},
                                       {600, 1000},
                                       {600, 400},
                                       {400, 400},
                                       {400, 1000},
                                       {0, 1000}});
    EXPECT_FALSE(calloutContains(u, 500, 700));
    EXPECT_TRUE(calloutContains(u, 200, 700));
    EXPECT_TRUE(calloutContains(u, 800, 700));
    EXPECT_TRUE(calloutContains(u, 500, 200));
}

TEST(CalloutContains, DoublyCoveredPointIsOutsideByEvenOdd) {
    // One closed path that goes round the square twice: every inside point is covered twice.
    MapCallout const twice = callout(
        "Twice",
        {{0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}, {0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}});
    EXPECT_FALSE(calloutContains(twice, 500, 500));
    EXPECT_FALSE(calloutContains(twice, 2000, 500));

    // A pentagram: the central pentagon is wound twice (outside), the points once (inside).
    MapCallout const star =
        callout("Star", {{0, 1000}, {588, -809}, {-951, 309}, {951, 309}, {-588, -809}});
    EXPECT_FALSE(calloutContains(star, 0, 0));
    EXPECT_TRUE(calloutContains(star, 0, 800));
}

TEST(CalloutContains, FewerThanThreeVerticesContainNothing) {
    EXPECT_FALSE(calloutContains(callout("Two", {{-1000, -1000}, {1000, 1000}}), 0, 0));
    EXPECT_FALSE(calloutContains(callout("Two", {{-1000, 0}, {1000, 0}}), 0, 1));
    EXPECT_FALSE(calloutContains(callout("One", {{0, 0}}), 0, 0));
    EXPECT_FALSE(calloutContains(callout("None", {}), 0, 0));
}

// --- calloutAt ----------------------------------------------------------------------------

TEST(CalloutAt, MapWithoutCalloutsNamesEachDefaultCell) {
    GameMap const map = mapWithBox();
    double const centres[3] = {-1000.0, 0.0, 1000.0};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t col = 0; col < 3; ++col) {
            EXPECT_EQ(calloutAt(map, centres[col], centres[row]),
                      k_default_callout_names[cell(row, col)]);
        }
    }
}

TEST(CalloutAt, DefaultCellsFollowCircleBounds) {
    GameMap map;
    map.play_bounds = circleBounds(1000.0, 0.0, 1500.0);
    EXPECT_EQ(calloutAt(map, 0.0, 0.0), "West");
    EXPECT_EQ(calloutAt(map, 1000.0, 0.0), "Center");
    EXPECT_EQ(calloutAt(map, 2000.0, 1000.0), "North East");
}

TEST(CalloutAt, OneCalloutNamesItsInsideAndDefaultsOutside) {
    GameMap map = mapWithBox();
    map.callouts = {
        callout("West Aqueduct", {{-1400, -1400}, {-600, -1400}, {-600, 1400}, {-1400, 1400}})};
    EXPECT_EQ(calloutAt(map, -1000, 1000), "West Aqueduct");
    EXPECT_EQ(calloutAt(map, -1000, -1000), "West Aqueduct");
    EXPECT_EQ(calloutAt(map, 1000, 1000), "North East");
    EXPECT_EQ(calloutAt(map, 0, 0), "Center");
}

TEST(CalloutAt, EarlierCalloutWinsWhereTwoOverlap) {
    GameMap map = mapWithBox();
    map.callouts = {callout("First", {{-1000, -1000}, {500, -1000}, {500, 500}, {-1000, 500}}),
                    callout("Second", {{-500, -500}, {1000, -500}, {1000, 1000}, {-500, 1000}})};
    EXPECT_EQ(calloutAt(map, 0, 0), "First");
    EXPECT_EQ(calloutAt(map, -800, -800), "First");
    EXPECT_EQ(calloutAt(map, 800, 800), "Second");

    std::swap(map.callouts[0], map.callouts[1]);
    EXPECT_EQ(calloutAt(map, 0, 0), "Second");
}

TEST(CalloutAt, ReturnedNameEqualsTheAuthoredString) {
    GameMap map = mapWithBox();
    std::string const authored = "North Hill 2";
    map.callouts = {callout(authored, {{0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}})};
    std::string_view const got = calloutAt(map, 500, 500);
    EXPECT_EQ(std::string(got), authored);
    EXPECT_EQ(got.size(), authored.size());
}

}  // namespace
}  // namespace unbound
