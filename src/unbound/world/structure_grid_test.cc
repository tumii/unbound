/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_grid.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The structure grid's contract: a grid box that contains its solid and is no larger than either of
// its two sources, each structure filed under that box, the documented cell layout, coverage by
// count, candidates equal to the brute-force box filter, and the closed slab test of
// segmentMeetsBox.
namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;
constexpr double k_inf = std::numeric_limits<double>::infinity();

StructurePrimitive boxAt(double cx, double cy, double cz, double h) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = h;
    s.half_y_mm = h / 2.0;
    s.half_z_mm = h;
    return s;
}

// One structure of `kind` about (cx, cy, cz), sized by `size`, oriented by yaw and tilt.
StructurePrimitive shapeOf(StructureKind kind, double cx, double cy, double cz, double size,
                           double yaw, double tilt) {
    StructurePrimitive s;
    s.kind = kind;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw;
    switch (kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
            s.half_x_mm = size;
            s.half_y_mm = size * 0.6;
            s.half_z_mm = size * 0.8;
            s.pitch_rad = tilt;
            s.roll_rad = -tilt / 2.0;
            break;
        case StructureKind::k_arc:
            s.radius_mm = size;
            s.thickness_mm = 300.0;
            s.sweep_rad = k_pi;
            s.length_mm = 2.0 * size;
            s.slope = tilt / 4.0;
            break;
        case StructureKind::k_frustum:
            s.radius_mm = size;
            s.top_radius_mm = size / 3.0;
            s.half_z_mm = size;
            break;
        case StructureKind::k_sphere:
            s.radius_mm = size;
            break;
        case StructureKind::k_bend:
            s.radius_mm = size / 2.0;
            s.thickness_mm = 300.0;
            s.sweep_rad = k_pi / 2.0;
            s.bend_radius_mm = size;
            s.bend_rad = k_pi / 2.0;
            break;
        case StructureKind::k_capsule:
            s.radius_mm = size / 3.0;
            s.half_z_mm = size;
            s.pitch_rad = tilt;
            break;
    }
    return s;
}

std::vector<StructureKind> allKinds() {
    return {StructureKind::k_box,     StructureKind::k_wedge,  StructureKind::k_arc,
            StructureKind::k_frustum, StructureKind::k_sphere, StructureKind::k_bend,
            StructureKind::k_capsule};
}

// Structures of all seven kinds scattered over a 2 km square on the origin.
std::vector<StructurePrimitive> randomStructures(std::uint32_t seed, int count) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> pos(-1'000'000.0, 1'000'000.0);
    std::uniform_real_distribution<double> z(-5000.0, 40'000.0);
    std::uniform_real_distribution<double> size(200.0, 12'000.0);
    std::uniform_real_distribution<double> angle(-k_pi, k_pi);
    std::uniform_real_distribution<double> tilt(-0.6, 0.6);
    std::vector<StructureKind> const kinds = allKinds();
    std::vector<StructurePrimitive> out;
    for (int i = 0; i < count; ++i) {
        out.push_back(shapeOf(kinds[static_cast<std::size_t>(i) % kinds.size()], pos(rng), pos(rng),
                              z(rng), size(rng), angle(rng), tilt(rng)));
    }
    return out;
}

bool meets(StructureBox const& a, StructureBox const& b) {
    return a.min_mm.x <= b.max_mm.x && b.min_mm.x <= a.max_mm.x && a.min_mm.y <= b.max_mm.y &&
           b.min_mm.y <= a.max_mm.y && a.min_mm.z <= b.max_mm.z && b.min_mm.z <= a.max_mm.z;
}

std::vector<std::uint32_t> bruteCandidates(StructureGrid const& grid, StructureBox const& query) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < grid.boxes.size(); ++i) {
        if (meets(grid.boxes[i], query)) {
            out.push_back(static_cast<std::uint32_t>(i));
        }
    }
    return out;
}

std::vector<std::uint32_t> candidates(StructureGrid const& grid, StructureBox const& query) {
    std::vector<std::uint32_t> out;
    structureGridCandidates(grid, query, &out);
    return out;
}

// buildStructureGrid's documented column and row of a coordinate.
std::int32_t columnOf(StructureGrid const& g, double x) {
    double const c = std::floor((x - g.origin_x_mm) / g.cell_mm);
    return static_cast<std::int32_t>(std::clamp(c, 0.0, static_cast<double>(g.cells_x - 1)));
}

std::int32_t rowOf(StructureGrid const& g, double y) {
    double const c = std::floor((y - g.origin_y_mm) / g.cell_mm);
    return static_cast<std::int32_t>(std::clamp(c, 0.0, static_cast<double>(g.cells_y - 1)));
}

std::vector<std::uint32_t> cellIds(StructureGrid const& g, std::int32_t cx, std::int32_t cy) {
    auto const c = static_cast<std::size_t>(cy) * static_cast<std::size_t>(g.cells_x) +
                   static_cast<std::size_t>(cx);
    return {g.cell_ids.begin() + g.cell_offsets[c], g.cell_ids.begin() + g.cell_offsets[c + 1]};
}

// Every documented layout property of a built grid over `n` structures.
void expectWellFormed(StructureGrid const& g, std::size_t n) {
    ASSERT_EQ(g.boxes.size(), n);
    ASSERT_GE(g.cells_x, 1);
    ASSERT_GE(g.cells_y, 1);
    EXPECT_LE(g.cells_x, k_structure_grid_max_cells);
    EXPECT_LE(g.cells_y, k_structure_grid_max_cells);
    EXPECT_GE(g.cell_mm, k_structure_grid_cell_mm);
    ASSERT_EQ(g.cell_offsets.size(),
              static_cast<std::size_t>(g.cells_x) * static_cast<std::size_t>(g.cells_y) + 1);
    EXPECT_EQ(g.cell_offsets.front(), 0u);
    EXPECT_EQ(g.cell_offsets.back(), g.cell_ids.size());
    EXPECT_TRUE(std::is_sorted(g.cell_offsets.begin(), g.cell_offsets.end()));
    ASSERT_EQ(g.first_cell_x.size(), n);
    ASSERT_EQ(g.first_cell_y.size(), n);
    for (std::size_t i = 0; i < n; ++i) {
        EXPECT_EQ(g.first_cell_x[i], columnOf(g, g.boxes[i].min_mm.x)) << "box " << i;
        EXPECT_EQ(g.first_cell_y[i], rowOf(g, g.boxes[i].min_mm.y)) << "box " << i;
    }
    // Box i is listed in exactly the cells from (column of min x, row of min y) to (column of max
    // x, row of max y), ascending in each cell.
    for (std::int32_t cy = 0; cy < g.cells_y; ++cy) {
        for (std::int32_t cx = 0; cx < g.cells_x; ++cx) {
            std::vector<std::uint32_t> const ids = cellIds(g, cx, cy);
            EXPECT_TRUE(std::is_sorted(ids.begin(), ids.end()));
            EXPECT_EQ(std::adjacent_find(ids.begin(), ids.end()), ids.end());
            std::vector<std::uint32_t> expected;
            for (std::size_t i = 0; i < n; ++i) {
                StructureBox const& b = g.boxes[i];
                if (columnOf(g, b.min_mm.x) <= cx && cx <= columnOf(g, b.max_mm.x) &&
                    rowOf(g, b.min_mm.y) <= cy && cy <= rowOf(g, b.max_mm.y)) {
                    expected.push_back(static_cast<std::uint32_t>(i));
                }
            }
            EXPECT_EQ(ids, expected) << "cell (" << cx << ", " << cy << ")";
        }
    }
}

void expectBoxEq(StructureBox const& a, StructureBox const& b) {
    EXPECT_EQ(a.min_mm.x, b.min_mm.x);
    EXPECT_EQ(a.min_mm.y, b.min_mm.y);
    EXPECT_EQ(a.min_mm.z, b.min_mm.z);
    EXPECT_EQ(a.max_mm.x, b.max_mm.x);
    EXPECT_EQ(a.max_mm.y, b.max_mm.y);
    EXPECT_EQ(a.max_mm.z, b.max_mm.z);
}

}  // namespace

// -- structureGridBox ----------------------------------------------------------------------------

namespace {

// All seven kinds, yawed, level and (where the kind allows it) tilted, sloped or tapered, each
// about (1234.5, -6789, 321).
std::vector<std::pair<std::string, StructurePrimitive>> boxShapes() {
    auto const shape = [](StructureKind kind, double tilt) {
        return shapeOf(kind, 1234.5, -6789.0, 321.0, 2500.0, 0.7, tilt);
    };
    StructurePrimitive tapered = shape(StructureKind::k_box, 0.0);
    tapered.top_inset_neg_x_mm = -900.0;
    tapered.top_inset_pos_x_mm = 400.0;
    tapered.top_inset_pos_y_mm = -600.0;
    StructurePrimitive convex_lipped = shape(StructureKind::k_arc, 0.0);
    convex_lipped.arc_concave = false;
    convex_lipped.arc_edge = ArcEdge::k_rounded;
    StructurePrimitive overhanging = shape(StructureKind::k_frustum, 0.0);
    overhanging.top_radius_mm = 2.0 * overhanging.radius_mm;
    StructurePrimitive bowl = shape(StructureKind::k_bend, 0.0);
    bowl.bend_radius_mm = 0.0;
    bowl.bend_rad = 2.0 * k_pi;
    StructurePrimitive upright = shape(StructureKind::k_box, 0.0);
    upright.kind = StructureKind::k_capsule;
    upright.radius_mm = 600.0;
    StructurePrimitive leaning = upright;
    leaning.pitch_rad = 0.9;
    return {{"box level", shape(StructureKind::k_box, 0.0)},
            {"box tilted", shape(StructureKind::k_box, 0.4)},
            {"box tapered with overhangs", tapered},
            {"wedge level", shape(StructureKind::k_wedge, 0.0)},
            {"wedge tilted", shape(StructureKind::k_wedge, 0.4)},
            {"arc level", shape(StructureKind::k_arc, 0.0)},
            {"arc sloped", shape(StructureKind::k_arc, 0.8)},
            {"arc convex with lips", convex_lipped},
            {"frustum", shape(StructureKind::k_frustum, 0.0)},
            {"frustum wider at the top", overhanging},
            {"sphere", shape(StructureKind::k_sphere, 0.0)},
            {"bend corner", shape(StructureKind::k_bend, 0.0)},
            {"bend bowl", bowl},
            {"capsule upright", upright},
            {"capsule leaning", leaning}};
}

// Whether p lies in b at least `margin_mm` away from every face.
bool insideBy(StructureBox const& b, Vec3<double> const& p, double margin_mm) {
    return p.x >= b.min_mm.x + margin_mm && p.x <= b.max_mm.x - margin_mm &&
           p.y >= b.min_mm.y + margin_mm && p.y <= b.max_mm.y - margin_mm &&
           p.z >= b.min_mm.z + margin_mm && p.z <= b.max_mm.z - margin_mm;
}

// A contained point on (within rounding of) the solid's surface, found by bisection from the
// contained `p` along `dir`, which leaves the solid within `reach_mm`.
Vec3<double> surfacePointAlong(StructurePrimitive const& s, Vec3<double> const& p,
                               Vec3<double> const& dir, double reach_mm) {
    double inside = 0.0;
    double outside = reach_mm;
    for (int i = 0; i < 50; ++i) {
        double const mid = (inside + outside) / 2.0;
        (structureContainsPoint(s, p + dir * mid) ? inside : outside) = mid;
    }
    return p + dir * inside;
}

}  // namespace

TEST(StructureGridBoxTest, EveryPointOfTheSolidLiesInsideByThePad) {
    std::vector<Vec3<double>> const axes{{1.0, 0.0, 0.0},  {-1.0, 0.0, 0.0}, {0.0, 1.0, 0.0},
                                         {0.0, -1.0, 0.0}, {0.0, 0.0, 1.0},  {0.0, 0.0, -1.0}};
    double const margin = k_structure_grid_box_pad_mm - 1e-6;  // "up to rounding"
    std::mt19937 rng(7u);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    for (auto const& [name, s] : boxShapes()) {
        SCOPED_TRACE(name);
        StructureBox const b = structureGridBox(s);
        // Sampled over the bounding sphere's cube, not over the box under test.
        double const r = boundingSphere(s).radius.numerical_value_in(mm);
        int contained = 0;
        int outside = 0;
        for (int i = 0; i < 40'000; ++i) {
            Vec3<double> const p{s.center_x_mm + r * unit(rng), s.center_y_mm + r * unit(rng),
                                 s.center_z_mm + r * unit(rng)};
            if (!structureContainsPoint(s, p)) continue;
            ++contained;
            outside += insideBy(b, p, margin) ? 0 : 1;
            for (Vec3<double> const& axis : axes) {
                outside += insideBy(b, surfacePointAlong(s, p, axis, 4.0 * r), margin) ? 0 : 1;
            }
        }
        EXPECT_GT(contained, 50);
        EXPECT_EQ(outside, 0);
    }
}

TEST(StructureGridBoxTest, NoFaceLiesFartherOutThanThePaddedSphereOrThePaddedBounds) {
    double const pad = k_structure_grid_box_pad_mm + 1e-6;  // rounding
    for (auto const& [name, s] : boxShapes()) {
        SCOPED_TRACE(name);
        StructureBox const b = structureGridBox(s);
        double const reach = boundingSphere(s).radius.numerical_value_in(mm) + pad;
        StructureBounds const t = structureBounds(s);
        EXPECT_GE(b.min_mm.x, s.center_x_mm - reach);
        EXPECT_GE(b.min_mm.y, s.center_y_mm - reach);
        EXPECT_GE(b.min_mm.z, s.center_z_mm - reach);
        EXPECT_LE(b.max_mm.x, s.center_x_mm + reach);
        EXPECT_LE(b.max_mm.y, s.center_y_mm + reach);
        EXPECT_LE(b.max_mm.z, s.center_z_mm + reach);
        EXPECT_GE(b.min_mm.x, t.min_mm.x - pad);
        EXPECT_GE(b.min_mm.y, t.min_mm.y - pad);
        EXPECT_GE(b.min_mm.z, t.min_mm.z - pad);
        EXPECT_LE(b.max_mm.x, t.max_mm.x + pad);
        EXPECT_LE(b.max_mm.y, t.max_mm.y + pad);
        EXPECT_LE(b.max_mm.z, t.max_mm.z + pad);
    }
}

TEST(StructureGridBoxTest, ALongFlatBoxIsFiledFarFlatterThanItsSphere) {
    StructurePrimitive slab = boxAt(0.0, 0.0, 0.0, 30'000.0);
    slab.half_z_mm = 200.0;
    slab.yaw_rad = 0.4;
    StructureBox const b = structureGridBox(slab);
    double const diameter = 2.0 * boundingSphere(slab).radius.numerical_value_in(mm);
    EXPECT_LT(b.max_mm.z - b.min_mm.z, diameter / 10.0);
}

TEST(StructureGridBoxTest, AZeroExtentPrimitiveOfAnyKindIsNotInverted) {
    for (StructureKind kind : {StructureKind::k_box, StructureKind::k_wedge, StructureKind::k_arc,
                               StructureKind::k_frustum, StructureKind::k_sphere,
                               StructureKind::k_bend, StructureKind::k_capsule}) {
        for (double yaw : {0.0, 0.7}) {
            SCOPED_TRACE(::testing::Message() << static_cast<int>(kind) << " yaw " << yaw);
            StructurePrimitive s;
            s.kind = kind;
            s.center_x_mm = 123'456.7;
            s.center_y_mm = -98'765.4;
            s.center_z_mm = 4321.0;
            s.yaw_rad = yaw;
            s.thickness_mm = 0.0;  // the one extent that does not default to 0
            StructureBox const b = structureGridBox(s);
            EXPECT_LE(b.min_mm.x, b.max_mm.x);
            EXPECT_LE(b.min_mm.y, b.max_mm.y);
            EXPECT_LE(b.min_mm.z, b.max_mm.z);
        }
    }
}

// -- buildStructureGrid ------------------------------------------------------------------------

TEST(BuildStructureGridTest, AnEmptySpanGivesTheDefaultGrid) {
    StructureGrid const g = buildStructureGrid({});
    EXPECT_TRUE(g.boxes.empty());
    EXPECT_TRUE(g.cell_offsets.empty());
    EXPECT_TRUE(g.cell_ids.empty());
    EXPECT_EQ(g.cells_x, 0);
    EXPECT_EQ(g.cells_y, 0);
}

TEST(BuildStructureGridTest, OneStructureIsListedInEveryCellItsBoxSpansAndNowhereElse) {
    // Wider than a nominal cell, so the box spans more than one cell.
    std::vector<StructurePrimitive> const one{boxAt(500.0, -300.0, 1000.0, 9000.0)};
    StructureGrid const g = buildStructureGrid(one);
    expectWellFormed(g, 1);
    EXPECT_GT(g.cell_ids.size(), 1u);
    expectBoxEq(g.boxes[0], structureGridBox(one[0]));
}

TEST(BuildStructureGridTest, FarApartStructuresWidenTheCellsInsteadOfExceedingTheCap) {
    std::vector<StructurePrimitive> const two{boxAt(0.0, 0.0, 0.0, 1000.0),
                                              boxAt(1e8, 0.0, 0.0, 1000.0)};
    StructureGrid const g = buildStructureGrid(two);
    EXPECT_LE(g.cells_x, k_structure_grid_max_cells);
    EXPECT_GT(g.cell_mm, k_structure_grid_cell_mm);
    expectWellFormed(g, 2);
    // Each still a candidate of a query on its own box.
    EXPECT_EQ(candidates(g, g.boxes[0]), (std::vector<std::uint32_t>{0}));
    EXPECT_EQ(candidates(g, g.boxes[1]), (std::vector<std::uint32_t>{1}));
}

TEST(BuildStructureGridTest, RandomGridsHaveTheDocumentedLayout) {
    for (std::uint32_t seed : {1u, 2u, 3u}) {
        SCOPED_TRACE(seed);
        std::vector<StructurePrimitive> const s = randomStructures(seed, 300);
        StructureGrid const g = buildStructureGrid(s);
        expectWellFormed(g, s.size());
        for (std::size_t i = 0; i < s.size(); ++i) {
            expectBoxEq(g.boxes[i], structureGridBox(s[i]));
        }
    }
}

// -- structureGridCovers -------------------------------------------------------------------------

TEST(StructureGridCoversTest, CoversExactlyTheCountItWasBuiltOver) {
    std::vector<StructurePrimitive> const s = randomStructures(11u, 25);
    StructureGrid const g = buildStructureGrid(s);
    EXPECT_TRUE(structureGridCovers(g, s.size()));
    EXPECT_FALSE(structureGridCovers(g, s.size() + 1));
    EXPECT_FALSE(structureGridCovers(g, s.size() - 1));
}

TEST(StructureGridCoversTest, ADefaultGridCoversZeroAndNotOne) {
    StructureGrid const g;
    EXPECT_TRUE(structureGridCovers(g, 0));
    EXPECT_FALSE(structureGridCovers(g, 1));
}

// -- structureGridCandidates ---------------------------------------------------------------------

TEST(StructureGridCandidatesTest, RandomQueriesEqualTheBruteForceFilter) {
    std::vector<StructurePrimitive> const s = randomStructures(42u, 600);
    StructureGrid const g = buildStructureGrid(s);
    std::mt19937 rng(99u);
    std::uniform_real_distribution<double> pos(-1'200'000.0, 1'200'000.0);
    std::uniform_real_distribution<double> z(-10'000.0, 50'000.0);
    std::uniform_real_distribution<double> ext(0.0, 60'000.0);
    std::vector<StructureBox> queries;
    for (int i = 0; i < 2000; ++i) {
        Vec3<double> const lo{pos(rng), pos(rng), z(rng)};
        queries.push_back({lo, {lo.x + ext(rng), lo.y + ext(rng), lo.z + ext(rng)}});
    }
    // Wholly outside the grid's plan extent, on every side and at a corner.
    double const far = 5e6;
    queries.push_back({{-far, -1000.0, -1e5}, {-far + 1e5, 1000.0, 1e5}});
    queries.push_back({{far, -1000.0, -1e5}, {far + 1e5, 1000.0, 1e5}});
    queries.push_back({{-1000.0, -far, -1e5}, {1000.0, -far + 1e5, 1e5}});
    queries.push_back({{far, far, -1e5}, {far + 1e5, far + 1e5, 1e5}});
    // Spanning every cell (and all heights).
    queries.push_back({{-far, -far, -1e6}, {far, far, 1e6}});
    // A point box, on a structure's centre and in the open.
    Vec3<double> const c{s[5].center_x_mm, s[5].center_y_mm, s[5].center_z_mm};
    queries.push_back({c, c});
    queries.push_back({{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}});
    // A box inside a single cell.
    double const cx = g.origin_x_mm + 10.5 * g.cell_mm;
    double const cy = g.origin_y_mm + 20.5 * g.cell_mm;
    queries.push_back({{cx - g.cell_mm / 4.0, cy - g.cell_mm / 4.0, -1e5},
                       {cx + g.cell_mm / 4.0, cy + g.cell_mm / 4.0, 1e5}});
    int non_empty = 0;
    int mismatches = 0;
    for (StructureBox const& q : queries) {
        std::vector<std::uint32_t> const expected = bruteCandidates(g, q);
        non_empty += expected.empty() ? 0 : 1;
        if (candidates(g, q) != expected && ++mismatches <= 5) {
            ADD_FAILURE() << "query (" << q.min_mm.x << ", " << q.min_mm.y << ", " << q.min_mm.z
                          << ") .. (" << q.max_mm.x << ", " << q.max_mm.y << ", " << q.max_mm.z
                          << ")";
        }
    }
    EXPECT_EQ(mismatches, 0);
    EXPECT_GT(non_empty, 10);
    EXPECT_EQ(candidates(g, queries[2004]).size(), s.size());  // the box spanning every cell
}

TEST(StructureGridCandidatesTest, BoxFacesAreClosed) {
    std::vector<StructurePrimitive> const s{boxAt(0.0, 0.0, 0.0, 1000.0),
                                            boxAt(50'000.0, 0.0, 0.0, 1000.0)};
    StructureGrid const g = buildStructureGrid(s);
    StructureBox const b = g.boxes[0];
    StructureBox touching{{b.max_mm.x, b.min_mm.y, b.min_mm.z},
                          {b.max_mm.x + 500.0, b.max_mm.y, b.max_mm.z}};
    EXPECT_EQ(candidates(g, touching), (std::vector<std::uint32_t>{0}));
    StructureBox apart = touching;
    apart.min_mm.x = std::nextafter(b.max_mm.x, k_inf);
    EXPECT_TRUE(candidates(g, apart).empty());
    // A shared corner counts as well.
    Vec3<double> const corner = b.max_mm;
    EXPECT_EQ(candidates(g, {corner, {corner.x + 10.0, corner.y + 10.0, corner.z + 10.0}}),
              (std::vector<std::uint32_t>{0}));
}

TEST(StructureGridCandidatesTest, ReplacesStaleOutputContents) {
    std::vector<StructurePrimitive> const s = randomStructures(5u, 50);
    StructureGrid const g = buildStructureGrid(s);
    StructureBox const q = g.boxes[3];
    std::vector<std::uint32_t> out{999u, 7u, 7u, 123'456u};
    structureGridCandidates(g, q, &out);
    EXPECT_EQ(out, bruteCandidates(g, q));
    StructureBox const nowhere{{9e6, 9e6, 9e6}, {9e6, 9e6, 9e6}};
    out = {1u, 2u, 3u};
    structureGridCandidates(g, nowhere, &out);
    EXPECT_TRUE(out.empty());
}

TEST(StructureGridCandidatesTest, ADefaultGridReturnsNothing) {
    StructureGrid const g;
    std::vector<std::uint32_t> out{4u, 5u};
    structureGridCandidates(g, {{-1e9, -1e9, -1e9}, {1e9, 1e9, 1e9}}, &out);
    EXPECT_TRUE(out.empty());
}

// -- segmentMeetsBox -----------------------------------------------------------------------------

namespace {

StructureBox const k_unit_box{{0.0, 0.0, 0.0}, {1000.0, 1000.0, 1000.0}};

}  // namespace

TEST(SegmentMeetsBoxTest, ADiagonalSegmentThroughTheBoxMeetsIt) {
    EXPECT_TRUE(segmentMeetsBox(k_unit_box, {-500.0, -500.0, -500.0}, {1.0, 1.0, 1.0}, 3000.0));
}

TEST(SegmentMeetsBoxTest, ASegmentMeetsTheBoxOnlyOnceItReachesTheNearFace) {
    Vec3<double> const start{-2000.0, 500.0, 500.0};
    Vec3<double> const dir{1.0, 0.0, 0.0};
    EXPECT_FALSE(segmentMeetsBox(k_unit_box, start, dir, 1500.0));
    EXPECT_TRUE(segmentMeetsBox(k_unit_box, start, dir, 2000.0));  // ends exactly on x = 0
}

TEST(SegmentMeetsBoxTest, ASegmentAlongAFaceMeetsItAndOneJustOutsideDoesNot) {
    Vec3<double> const dir{1.0, 0.0, 0.0};
    EXPECT_TRUE(segmentMeetsBox(k_unit_box, {-500.0, 1000.0, 500.0}, dir, 3000.0));
    EXPECT_FALSE(
        segmentMeetsBox(k_unit_box, {-500.0, std::nextafter(1000.0, k_inf), 500.0}, dir, 3000.0));
}

TEST(SegmentMeetsBoxTest, AZeroComponentWithTheStartOutsideThatSlabMisses) {
    // No y motion, start above the y slab: never inside, however long.
    EXPECT_FALSE(segmentMeetsBox(k_unit_box, {-500.0, 1500.0, -500.0}, {1.0, 0.0, 1.0}, 1e6));
}

TEST(SegmentMeetsBoxTest, AZeroLengthSegmentTestsTheStartPointAlone) {
    Vec3<double> const dir{1.0, 0.0, 0.0};
    EXPECT_TRUE(segmentMeetsBox(k_unit_box, {500.0, 500.0, 500.0}, dir, 0.0));
    EXPECT_FALSE(segmentMeetsBox(k_unit_box, {-1.0, 500.0, 500.0}, dir, 0.0));
}

TEST(SegmentMeetsBoxTest, ASegmentPointingAwayMissesEvenThoughItsBackwardExtensionWouldHit) {
    EXPECT_FALSE(segmentMeetsBox(k_unit_box, {-500.0, 500.0, 500.0}, {-1.0, 0.0, 0.0}, 5000.0));
}

TEST(SegmentMeetsBoxTest, ANonUnitDirectionScalesTheParameter) {
    Vec3<double> const start{-1500.0, 500.0, 500.0};
    Vec3<double> const dir{2.0, 0.0, 0.0};
    EXPECT_TRUE(segmentMeetsBox(k_unit_box, start, dir, 750.0));  // reaches x = 0 exactly
    EXPECT_FALSE(segmentMeetsBox(k_unit_box, start, dir, 700.0));
}

}  // namespace unbound
