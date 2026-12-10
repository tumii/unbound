/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/solid_set.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

StructurePrimitive boxAt(double x, double y, double z, double half) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = x;
    s.center_y_mm = y;
    s.center_z_mm = z;
    s.half_x_mm = half;
    s.half_y_mm = half;
    s.half_z_mm = half;
    return s;
}

// Boxes spread over several grid cells along x, so a local query meets only some of them.
std::vector<StructurePrimitive> spreadBoxes() {
    std::vector<StructurePrimitive> out;
    for (int i = 0; i < 12; ++i) {
        out.push_back(boxAt(static_cast<double>(i) * 6000.0, (i % 3) * 5000.0, 1000.0, 1000.0));
    }
    return out;
}

GameMap gridMap(std::vector<StructurePrimitive> structures) {
    GameMap map;
    map.structures = std::move(structures);
    map.structure_grid = buildStructureGrid(map.structures);
    return map;
}

StructureBox boxAround(double x, double y, double z, double half) {
    return StructureBox{Vec3<double>{x - half, y - half, z - half},
                        Vec3<double>{x + half, y + half, z + half}};
}

bool meets(StructureBox const& a, StructureBox const& b) {
    return a.min_mm.x <= b.max_mm.x && b.min_mm.x <= a.max_mm.x && a.min_mm.y <= b.max_mm.y &&
           b.min_mm.y <= a.max_mm.y && a.min_mm.z <= b.max_mm.z && b.min_mm.z <= a.max_mm.z;
}

std::vector<std::size_t> visited(SolidSet const& set, StructureBox const& query) {
    std::vector<std::size_t> out;
    forEachSolidCandidate(set, query, [&](std::size_t i) { out.push_back(i); });
    return out;
}

void expectViewsRange(SolidSet const& set, std::span<StructurePrimitive const> range) {
    ASSERT_EQ(set.size(), range.size());
    EXPECT_EQ(set.staticCount(), range.size());
    EXPECT_EQ(set.grid(), nullptr);
    for (std::size_t i = 0; i < range.size(); ++i) {
        EXPECT_EQ(&set[i], &range[i]);
        std::span<StructurePrimitive const> const one = set.single(i);
        EXPECT_EQ(one.size(), 1u);
        EXPECT_EQ(one.data(), &set[i]);
    }
}

}  // namespace

TEST(SolidSetTest, FromAVectorViewsItsElementsAsStaticsWithoutAGrid) {
    std::vector<StructurePrimitive> const v = spreadBoxes();
    SolidSet const set = v;
    expectViewsRange(set, v);
}

TEST(SolidSetTest, FromAnArrayViewsItsElementsAsStaticsWithoutAGrid) {
    std::array<StructurePrimitive, 3> const a = {boxAt(0, 0, 0, 1), boxAt(5, 0, 0, 1),
                                                 boxAt(9, 0, 0, 1)};
    SolidSet const set = a;
    expectViewsRange(set, a);
}

TEST(SolidSetTest, FromASpanViewsItsElementsAsStaticsWithoutAGrid) {
    std::vector<StructurePrimitive> const v = spreadBoxes();
    std::span<StructurePrimitive const> const s(v.data() + 2, 5);
    SolidSet const set = s;
    expectViewsRange(set, s);
}

TEST(SolidSetTest, DefaultSetIsEmptyWithoutAGrid) {
    SolidSet const set;
    EXPECT_TRUE(set.empty());
    EXPECT_EQ(set.size(), 0u);
    EXPECT_EQ(set.grid(), nullptr);
}

TEST(SolidSetTest, FromAMapStaticsAreTheStructuresThenTheExtrasAndTheGridIsTheMaps) {
    GameMap const map = gridMap(spreadBoxes());
    std::vector<StructurePrimitive> const extras = {boxAt(100, 0, 0, 50), boxAt(200, 0, 0, 50)};
    SolidSet const set{map, extras};
    std::size_t const n = map.structures.size();
    EXPECT_FALSE(set.empty());
    EXPECT_EQ(set.size(), n + 2);
    EXPECT_EQ(set.staticCount(), n);
    for (std::size_t i = 0; i < n; ++i) EXPECT_EQ(&set[i], &map.structures[i]);
    EXPECT_EQ(&set[n], &extras[0]);
    EXPECT_EQ(&set[n + 1], &extras[1]);
    EXPECT_EQ(set.single(n + 1).data(), &extras[1]);
    EXPECT_EQ(set.grid(), &map.structure_grid);
}

TEST(SolidSetTest, FromAMapWhoseGridNoLongerCoversItsStructuresCarriesNoGrid) {
    GameMap map = gridMap(spreadBoxes());
    map.structures.push_back(boxAt(0, 40000, 0, 100));
    SolidSet const set{map};
    EXPECT_EQ(set.grid(), nullptr);
    EXPECT_EQ(set.size(), map.structures.size());
}

TEST(SolidSetTest, FromAMapWithoutStructuresCarriesItsEmptyGrid) {
    GameMap const map;
    SolidSet const set{map};
    EXPECT_NE(set.grid(), nullptr);
    EXPECT_TRUE(set.empty());
}

TEST(ForEachSolidCandidateTest, WithoutAGridVisitsEveryIndexInOrder) {
    std::vector<StructurePrimitive> const v = spreadBoxes();
    std::vector<std::size_t> const got = visited(SolidSet{v}, boxAround(0, 0, 0, 10));
    ASSERT_EQ(got.size(), v.size());
    for (std::size_t i = 0; i < v.size(); ++i) EXPECT_EQ(got[i], i);
}

TEST(ForEachSolidCandidateTest, WithAGridVisitsTheStaticsWhoseBoxMeetsTheQueryThenEveryExtra) {
    GameMap const map = gridMap(spreadBoxes());
    std::vector<StructurePrimitive> const extras = {boxAt(1e6, 0, 0, 50), boxAt(-1e6, 0, 0, 50)};
    SolidSet const set{map, extras};
    std::size_t const n = map.structures.size();
    for (StructureBox const& query :
         {boxAround(12000, 0, 1000, 500), boxAround(15000, 5000, 1000, 4000),
          boxAround(30000, 2500, 0, 9000), boxAround(0, 0, 0, 100000)}) {
        std::vector<std::size_t> expected;
        for (std::size_t i = 0; i < n; ++i) {
            if (meets(map.structure_grid.boxes[i], query)) expected.push_back(i);
        }
        expected.push_back(n);
        expected.push_back(n + 1);
        EXPECT_EQ(visited(set, query), expected);
    }
}

TEST(ForEachSolidCandidateTest, WithAGridAQueryOnABoxFaceVisitsThatStatic) {
    GameMap const map = gridMap(spreadBoxes());
    StructureBox const b = map.structure_grid.boxes[3];
    StructureBox const touching{Vec3<double>{b.max_mm.x, b.min_mm.y, b.min_mm.z},
                                Vec3<double>{b.max_mm.x + 10.0, b.max_mm.y, b.max_mm.z}};
    std::vector<std::size_t> const got = visited(SolidSet{map}, touching);
    EXPECT_NE(std::find(got.begin(), got.end(), 3u), got.end());
}

TEST(ForEachSolidCandidateTest, AQueryFarFromEveryStructureVisitsOnlyTheExtras) {
    GameMap const map = gridMap(spreadBoxes());
    std::vector<StructurePrimitive> const extras = {boxAt(0, 0, 0, 50), boxAt(1, 0, 0, 50),
                                                    boxAt(2, 0, 0, 50)};
    SolidSet const set{map, extras};
    std::size_t const n = map.structures.size();
    EXPECT_EQ(visited(set, boxAround(0, 500000, 0, 100)),
              (std::vector<std::size_t>{n, n + 1, n + 2}));
}

TEST(ForEachSolidCandidateTest, AnEmptySetVisitsNothing) {
    EXPECT_TRUE(visited(SolidSet{}, boxAround(0, 0, 0, 1e6)).empty());
    GameMap const empty_map;
    EXPECT_TRUE(visited(SolidSet{empty_map}, boxAround(0, 0, 0, 1e6)).empty());
}

TEST(ForEachSolidCandidateTest, ANestedQueryOnTheSameSetDoesNotDisturbTheOuterOne) {
    GameMap const map = gridMap(spreadBoxes());
    std::vector<StructurePrimitive> const extras = {boxAt(0, 0, 0, 50)};
    SolidSet const set{map, extras};
    StructureBox const outer = boxAround(20000, 2500, 1000, 9000);
    StructureBox const inner = boxAround(50000, 5000, 1000, 3000);
    std::vector<std::size_t> const outer_alone = visited(set, outer);
    std::vector<std::size_t> const inner_alone = visited(set, inner);
    std::vector<std::size_t> outer_nested;
    forEachSolidCandidate(set, outer, [&](std::size_t i) {
        outer_nested.push_back(i);
        EXPECT_EQ(visited(set, inner), inner_alone);
    });
    EXPECT_EQ(outer_nested, outer_alone);
}

// Queries nested several levels deep, each level on a different box, each see their own
// candidates whichever level they run at.
void expectNestedQueriesMatch(SolidSet const& set, std::vector<StructureBox> const& boxes,
                              std::vector<std::vector<std::size_t>> const& alone,
                              std::size_t level) {
    if (level == boxes.size()) return;
    std::vector<std::size_t> seen;
    bool descended = false;
    forEachSolidCandidate(set, boxes[level], [&](std::size_t i) {
        seen.push_back(i);
        if (!descended) {
            descended = true;
            expectNestedQueriesMatch(set, boxes, alone, level + 1);
        }
    });
    EXPECT_EQ(seen, alone[level]) << "level " << level;
}

TEST(ForEachSolidCandidateTest, QueriesNestedEightDeepEachSeeTheirOwnCandidates) {
    GameMap const map = gridMap(spreadBoxes());
    std::vector<StructurePrimitive> const extras = {boxAt(0, 0, 0, 50)};
    SolidSet const set{map, extras};
    std::vector<StructureBox> boxes;
    std::vector<std::vector<std::size_t>> alone;
    for (int level = 0; level < 8; ++level) {
        boxes.push_back(boxAround(static_cast<double>(level) * 9000.0, (level % 3) * 5000.0, 1000.0,
                                  2000.0 + level * 1500.0));
        alone.push_back(visited(set, boxes.back()));
    }
    expectNestedQueriesMatch(set, boxes, alone, 0);
}

}  // namespace unbound
