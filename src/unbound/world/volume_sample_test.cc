/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/volume_sample.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_square.hpp"

namespace unbound {
namespace {

// ---------------------------------------------------------------------------
// Layer-0 bit-identity vs sampleGround.
// ---------------------------------------------------------------------------

constexpr std::uint32_t k_grid = 5;
constexpr std::size_t k_cells = k_grid * k_grid;
constexpr double k_cell_size_m = 4.0;

// Varied heights and tilted normals: a bilinear blend is distinguishable from any nearest-cell or
// reordered-lerp arithmetic, which is the whole point of this pin.
GameMap makeTerrainMap() {
    GameMap map;
    map.cell_size_m = k_cell_size_m;
    map.width_m = (k_grid - 1) * k_cell_size_m;
    map.depth_m = (k_grid - 1) * k_cell_size_m;

    MapLayer layer;
    layer.grid_width = k_grid;
    layer.grid_height = k_grid;
    layer.heights_m.resize(k_cells);
    layer.normals_xyz_m.resize(k_cells * 3);
    for (std::size_t i = 0; i < k_cells; ++i) {
        layer.heights_m[i] =
            static_cast<float>(0.37 * static_cast<double>(i) - 0.11 * static_cast<double>(i % 3));
        double const nx = 0.13 * static_cast<double>(i % 5) - 0.26;
        double const ny = 0.07 * static_cast<double>(i % 7) - 0.21;
        double const len = std::sqrt(nx * nx + ny * ny + 1.0);
        layer.normals_xyz_m[i * 3 + 0] = static_cast<float>(nx / len);
        layer.normals_xyz_m[i * 3 + 1] = static_cast<float>(ny / len);
        layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / len);
    }
    map.layers.push_back(std::move(layer));
    buildRegionIndex(&map);
    return map;
}

// Cell centres, off-grid fractions, the exact edges, and well past them
// (clamping).
std::vector<double> sweepAxisMm() {
    return {-40'000.0, -8000.0, -7999.9, -6000.0, -4000.0, -3777.5, -1.0,    0.0,
            0.5,       1234.5,  4000.0,  5333.25, 7999.5,  8000.0,  40'000.0};
}

TEST(VolumeSampleTerrain, BearingFaceMatchesSampleGroundBitExact) {
    GameMap const map = makeTerrainMap();
    for (double const x : sweepAxisMm()) {
        for (double const y : sweepAxisMm()) {
            GroundSample const ground = sampleGround(map, x * mm, y * mm);
            FootprintDisc disc;
            disc.x_mm = x * mm;
            disc.y_mm = y * mm;
            disc.radius_mm = 0.0 * mm;
            BearingFace const face = bearingFace(map, disc, ground.height_mm);
            ASSERT_TRUE(face.found) << x << ", " << y;
            EXPECT_EQ(face.face.origin, FaceOrigin::k_layer) << x << ", " << y;
            EXPECT_EQ(face.face.index, 0u) << x << ", " << y;
            EXPECT_EQ(face.height_mm.numerical_value_in(mm),
                      ground.height_mm.numerical_value_in(mm))
                << x << ", " << y;
            EXPECT_EQ(face.normal_x, ground.normal_x) << x << ", " << y;
            EXPECT_EQ(face.normal_y, ground.normal_y) << x << ", " << y;
            EXPECT_EQ(face.normal_z, ground.normal_z) << x << ", " << y;

            // layerSurfaceAt itself must also match, independent of bearingFace.
            LayerSurface const direct = layerSurfaceAt(map, 0, x * mm, y * mm);
            EXPECT_EQ(direct.height_mm.numerical_value_in(mm),
                      ground.height_mm.numerical_value_in(mm))
                << x << ", " << y;
        }
    }
}

// A non-zero footprint radius on a region-free single layer must not change
// anything either: there is only ever one face to bear.
TEST(VolumeSampleTerrain, BearingFaceWithRadiusStillMatchesOnSingleLayer) {
    GameMap const map = makeTerrainMap();
    for (double const x : {-6000.0, -1.0, 1234.5, 5333.25}) {
        for (double const y : {-3777.5, 0.5, 4000.0}) {
            GroundSample const ground = sampleGround(map, x * mm, y * mm);
            FootprintDisc disc;
            disc.x_mm = x * mm;
            disc.y_mm = y * mm;
            disc.radius_mm = 600.0 * mm;
            BearingFace const face = bearingFace(map, disc, ground.height_mm);
            ASSERT_TRUE(face.found);
            EXPECT_EQ(face.height_mm.numerical_value_in(mm),
                      ground.height_mm.numerical_value_in(mm));
        }
    }
}

// ---------------------------------------------------------------------------
// Interval well-formedness (property test, deterministic pseudo-random
// columns over every fixture).
// ---------------------------------------------------------------------------

void assertIntervalsWellFormed(GameMap const& map, double x_mm, double y_mm) {
    std::vector<SolidInterval> const intervals = solidIntervals(map, x_mm * mm, y_mm * mm);
    for (std::size_t i = 0; i < intervals.size(); ++i) {
        SolidInterval const& iv = intervals[i];
        // Only the first interval may be unbounded below; only the last may be
        // unbounded above.
        if (i > 0) ASSERT_TRUE(iv.lower.has_value()) << x_mm << ", " << y_mm << " @ " << i;
        if (i + 1 < intervals.size()) {
            ASSERT_TRUE(iv.upper.has_value()) << x_mm << ", " << y_mm << " @ " << i;
        }
        // Non-empty: a bounded interval's upper must sit strictly above its
        // lower.
        if (iv.lower.has_value() && iv.upper.has_value()) {
            EXPECT_GT(iv.upper->height_mm.numerical_value_in(mm),
                      iv.lower->height_mm.numerical_value_in(mm))
                << x_mm << ", " << y_mm << " @ " << i;
        }
        // Sorted + disjoint: this interval's upper is strictly below the next
        // interval's lower.
        if (i + 1 < intervals.size() && iv.upper.has_value() &&
            intervals[i + 1].lower.has_value()) {
            EXPECT_LT(iv.upper->height_mm.numerical_value_in(mm),
                      intervals[i + 1].lower->height_mm.numerical_value_in(mm))
                << x_mm << ", " << y_mm << " @ " << i;
        }
        // Provenance in range.
        for (std::optional<IntervalBound> const& b : {iv.lower, iv.upper}) {
            if (!b.has_value()) continue;
            if (b->face.origin == FaceOrigin::k_layer) {
                EXPECT_LT(b->face.index, map.layers.size()) << x_mm << ", " << y_mm;
            } else {
                EXPECT_LT(b->face.index, map.regions.size()) << x_mm << ", " << y_mm;
            }
            EXPECT_TRUE(std::isfinite(b->height_mm.numerical_value_in(mm)));
        }
    }
}

TEST(VolumeSampleProperty, IntervalsAreWellFormedOnEveryFixture) {
    std::vector<GameMap> fixtures;
    fixtures.push_back(flatSlabWithShaft());
    fixtures.push_back(hillyGroundWithRoundShaft());
    fixtures.push_back(convergingGap());
    fixtures.push_back(halfHeightDivider());
    fixtures.push_back(twoStackedGaps());
    fixtures.push_back(verticalSideCavern());
    fixtures.push_back(tiltedSlabWithSolidGapWall());
    fixtures.push_back(thickSlabWithShaft());

    std::mt19937 rng(0xC0FFEE);
    for (GameMap const& map : fixtures) {
        double const half_w_mm = map.width_m * 1000.0 / 2.0;
        double const half_d_mm = map.depth_m * 1000.0 / 2.0;
        std::uniform_real_distribution<double> dist_x(-half_w_mm, half_w_mm);
        std::uniform_real_distribution<double> dist_y(-half_d_mm, half_d_mm);
        for (int i = 0; i < 200; ++i) {
            assertIntervalsWellFormed(map, dist_x(rng), dist_y(rng));
        }
    }
}

// The column queries compose in per-thread scratch buffers: a query must not see what an earlier
// one at another column left there, and the written-into form must equal the returned one.
void expectSameBound(std::optional<IntervalBound> const& a, std::optional<IntervalBound> const& b) {
    ASSERT_EQ(a.has_value(), b.has_value());
    if (!a.has_value()) return;
    EXPECT_EQ(a->height_mm.numerical_value_in(mm), b->height_mm.numerical_value_in(mm));
    EXPECT_EQ(a->face, b->face);
    EXPECT_EQ(a->normal_x, b->normal_x);
    EXPECT_EQ(a->normal_y, b->normal_y);
    EXPECT_EQ(a->normal_z, b->normal_z);
}

void expectIdenticalIntervals(std::vector<SolidInterval> const& a,
                              std::vector<SolidInterval> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        expectSameBound(a[i].lower, b[i].lower);
        expectSameBound(a[i].upper, b[i].upper);
    }
}

TEST(VolumeSampleProperty, IntervalsIntoMatchFreshQueriesAfterOtherColumns) {
    std::vector<GameMap> fixtures;
    fixtures.push_back(flatSlabWithShaft());
    fixtures.push_back(hillyGroundWithRoundShaft());
    fixtures.push_back(halfHeightDivider());
    fixtures.push_back(twoStackedGaps());
    fixtures.push_back(verticalSideCavern());
    fixtures.push_back(tiltedSlabWithSolidGapWall());
    fixtures.push_back(curvedFloorHalfHeightDivider());

    std::mt19937 rng(0x1A7E);
    for (GameMap const& map : fixtures) {
        double const half_w_mm = map.width_m * 1000.0 / 2.0;
        double const half_d_mm = map.depth_m * 1000.0 / 2.0;
        std::uniform_real_distribution<double> dist_x(-half_w_mm, half_w_mm);
        std::uniform_real_distribution<double> dist_y(-half_d_mm, half_d_mm);
        std::vector<std::pair<MilliMeterF64, MilliMeterF64>> columns;
        std::vector<std::vector<SolidInterval>> first;
        for (int i = 0; i < 60; ++i) {
            columns.emplace_back(dist_x(rng) * mm, dist_y(rng) * mm);
            first.push_back(solidIntervals(map, columns.back().first, columns.back().second));
        }
        std::vector<SolidInterval> buffer(7);
        for (std::size_t i = columns.size(); i-- > 0;) {
            solidIntervalsInto(map, columns[i].first, columns[i].second, &buffer);
            expectIdenticalIntervals(buffer, first[i]);
        }
    }
}

TEST(VolumeSampleProperty, BearingFaceFromHeldCentreColumnMatchesThePlainQuery) {
    std::vector<GameMap> fixtures;
    fixtures.push_back(flatSlabWithShaft());
    fixtures.push_back(hillyGroundWithRoundShaft());
    fixtures.push_back(halfHeightDivider());
    fixtures.push_back(twoStackedGaps());
    fixtures.push_back(tiltedSlabWithSolidGapWall());

    std::mt19937 rng(0xBEA7);
    for (GameMap const& map : fixtures) {
        double const half_w_mm = map.width_m * 1000.0 / 2.0;
        double const half_d_mm = map.depth_m * 1000.0 / 2.0;
        std::uniform_real_distribution<double> dist_x(-half_w_mm, half_w_mm);
        std::uniform_real_distribution<double> dist_y(-half_d_mm, half_d_mm);
        std::uniform_real_distribution<double> dist_z(-2000.0, 45'000.0);
        std::uniform_real_distribution<double> dist_r(0.0, 600.0);
        std::vector<std::optional<FaceId>> prevs{std::nullopt};
        for (std::size_t i = 0; i < map.layers.size(); ++i) {
            prevs.emplace_back(FaceId{FaceOrigin::k_layer, static_cast<std::uint32_t>(i)});
        }
        for (std::size_t i = 0; i < map.regions.size(); ++i) {
            prevs.emplace_back(FaceId{FaceOrigin::k_region, static_cast<std::uint32_t>(i)});
        }
        for (int i = 0; i < 150; ++i) {
            FootprintDisc const disc{dist_x(rng) * mm, dist_y(rng) * mm, dist_r(rng) * mm};
            MilliMeterF64 const z = dist_z(rng) * mm;
            std::vector<SolidInterval> const centre = solidIntervals(map, disc.x_mm, disc.y_mm);
            for (std::optional<FaceId> const& prev : prevs) {
                BearingFace const plain = bearingFace(map, disc, z, prev, 2.0 * mm);
                BearingFace const held = bearingFace(map, disc, centre, z, prev, 2.0 * mm);
                ASSERT_EQ(held.found, plain.found);
                if (!plain.found) continue;
                EXPECT_EQ(held.face, plain.face);
                EXPECT_EQ(held.height_mm.numerical_value_in(mm),
                          plain.height_mm.numerical_value_in(mm));
                EXPECT_EQ(held.normal_x, plain.normal_x);
                EXPECT_EQ(held.normal_y, plain.normal_y);
                EXPECT_EQ(held.normal_z, plain.normal_z);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Support continuity is one-directional (the shipped shaft-rim regression,
// stated as the fundamental).
// ---------------------------------------------------------------------------

// prev_face exists to hold support UP while a footprint overhangs a rim. It
// must never drag support DOWN: whatever the previous face was, preferring it
// can only ever raise the reported bearing height, never lower it below what
// the centre column alone would pick. Every fixture, every face already in the
// map, pseudo-random columns and heights.
TEST(VolumeSampleProperty, PrevFaceContinuityNeverLowersSupportOnAnyFixture) {
    std::vector<GameMap> fixtures;
    fixtures.push_back(flatSlabWithShaft());
    fixtures.push_back(thickSlabWithShaft());
    fixtures.push_back(hillyGroundWithRoundShaft());
    fixtures.push_back(halfHeightDivider());
    fixtures.push_back(twoStackedGaps());
    fixtures.push_back(verticalSideCavern());
    fixtures.push_back(tiltedSlabWithSolidGapWall());

    std::mt19937 rng(0x5A1FE10);
    for (GameMap const& map : fixtures) {
        double const half_w_mm = map.width_m * 1000.0 / 2.0;
        double const half_d_mm = map.depth_m * 1000.0 / 2.0;
        std::uniform_real_distribution<double> dist_x(-half_w_mm, half_w_mm);
        std::uniform_real_distribution<double> dist_y(-half_d_mm, half_d_mm);
        std::uniform_real_distribution<double> dist_z(-2000.0, 45'000.0);

        std::vector<FaceId> faces;
        for (std::size_t i = 0; i < map.layers.size(); ++i) {
            faces.push_back(FaceId{FaceOrigin::k_layer, static_cast<std::uint32_t>(i)});
        }
        for (std::size_t i = 0; i < map.regions.size(); ++i) {
            faces.push_back(FaceId{FaceOrigin::k_region, static_cast<std::uint32_t>(i)});
        }

        for (int i = 0; i < 300; ++i) {
            FootprintDisc const disc{dist_x(rng) * mm, dist_y(rng) * mm, 300.0 * mm};
            MilliMeterF64 const z = dist_z(rng) * mm;
            BearingFace const plain = bearingFace(map, disc, z);
            if (!plain.found) continue;
            for (FaceId const& prev : faces) {
                BearingFace const carried = bearingFace(map, disc, z, prev);
                ASSERT_TRUE(carried.found);
                EXPECT_GE(carried.height_mm.numerical_value_in(mm),
                          plain.height_mm.numerical_value_in(mm))
                    << "prev face (" << static_cast<int>(prev.origin) << ", " << prev.index
                    << ") lowered support at (" << disc.x_mm << ", " << disc.y_mm << ") z " << z;
            }
        }
    }
}

// The same rule at the exact geometry that shipped it: a body high above a
// mountain-thick slab, its centre just clear of a shaft's rim but one footprint
// sample still over the opening. The cave floor tens of metres below is still a
// qualifying face through that sample -- it must not be the one bearing the
// body, which is standing over the slab's own top.
TEST(VolumeSampleBearing, AShaftFloorNeverBearsABodyWhoseCentreIsOverTheSlab) {
    GameMap const map = thickSlabWithShaft();
    constexpr double k_shaft_radius_mm = 5000.0;
    constexpr double k_slab_top_mm = 40'000.0;
    constexpr double k_radius_mm = 300.0;
    FaceId const floor_face{FaceOrigin::k_layer, 0};

    // Inside the shaft the floor genuinely is the only face -- that is what the
    // body carries out over the rim.
    BearingFace const in_shaft = bearingFace(
        map, FootprintDisc{0.0 * mm, 0.0 * mm, k_radius_mm * mm}, (k_slab_top_mm + 2000.0) * mm);
    ASSERT_TRUE(in_shaft.found);
    EXPECT_EQ(in_shaft.face, floor_face);

    // Just past the rim, with the ring still overhanging the opening.
    for (double const x_mm : {k_shaft_radius_mm + 1.0, k_shaft_radius_mm + 100.0,
                              k_shaft_radius_mm + k_radius_mm - 1.0}) {
        BearingFace const past_rim =
            bearingFace(map, FootprintDisc{x_mm * mm, 0.0 * mm, k_radius_mm * mm},
                        (k_slab_top_mm + 2000.0) * mm, floor_face);
        ASSERT_TRUE(past_rim.found) << x_mm;
        EXPECT_EQ(past_rim.face, (FaceId{FaceOrigin::k_layer, 2})) << x_mm;
        EXPECT_DOUBLE_EQ(past_rim.height_mm.numerical_value_in(mm), k_slab_top_mm) << x_mm;
    }
}

// ---------------------------------------------------------------------------
// Region semantics.
// ---------------------------------------------------------------------------

TEST(VolumeSampleRegion, VoidCircleVanishesSlabInsideOnlyNotOutside) {
    GameMap const map = flatSlabWithShaft();
    // Inside the shaft (radius 3000mm around origin): the slab is gone
    // entirely, only bedrock remains, open forever above it.
    std::vector<SolidInterval> const inside = solidIntervals(map, 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(inside.size(), 1u);
    EXPECT_FALSE(inside[0].lower.has_value());
    ASSERT_TRUE(inside[0].upper.has_value());
    EXPECT_DOUBLE_EQ(inside[0].upper->height_mm.numerical_value_in(mm), 0.0);
    EXPECT_EQ(inside[0].upper->face.origin, FaceOrigin::k_layer);
    EXPECT_EQ(inside[0].upper->face.index, 0u);

    // Well outside the shaft (corner of the 9x9, 2m-cell grid: half-extent
    // 8000mm, radius 3000mm reaches nowhere near it): the slab is intact.
    std::vector<SolidInterval> const outside = solidIntervals(map, 7000.0 * mm, 7000.0 * mm);
    ASSERT_EQ(outside.size(), 2u);
    EXPECT_FALSE(outside[0].lower.has_value());
    EXPECT_DOUBLE_EQ(outside[0].upper->height_mm.numerical_value_in(mm), 0.0);
    ASSERT_TRUE(outside[1].lower.has_value());
    ASSERT_TRUE(outside[1].upper.has_value());
    EXPECT_DOUBLE_EQ(outside[1].lower->height_mm.numerical_value_in(mm), 3000.0);
    EXPECT_DOUBLE_EQ(outside[1].upper->height_mm.numerical_value_in(mm), 4000.0);
    EXPECT_FALSE(outside.size() > 2);
}

// A solid wall region fills part of a void gap, splitting a cavern into a
// bounded lower interval and an unbounded upper one -- the divider stands
// independent of either face, stopping at its own height with open air above.
TEST(VolumeSampleRegion, SolidWallFillsPartOfVoidGap) {
    GameMap const map = halfHeightDivider();
    // On the wall's centerline (world y=0, within its half_width of x): the
    // floor and the divider fuse into one bounded interval up to 2500mm, then
    // open air until the (unbounded) cavern roof at 5000mm.
    std::vector<SolidInterval> const on_wall = solidIntervals(map, 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(on_wall.size(), 2u);
    EXPECT_FALSE(on_wall[0].lower.has_value());
    ASSERT_TRUE(on_wall[0].upper.has_value());
    EXPECT_DOUBLE_EQ(on_wall[0].upper->height_mm.numerical_value_in(mm), 2500.0);
    EXPECT_EQ(on_wall[0].upper->face.origin, FaceOrigin::k_region);
    ASSERT_TRUE(on_wall[1].lower.has_value());
    EXPECT_DOUBLE_EQ(on_wall[1].lower->height_mm.numerical_value_in(mm), 5000.0);
    EXPECT_FALSE(on_wall[1].upper.has_value());

    // Off the wall's footprint (y=2000, well past half_width=200mm): the base
    // cavern is untouched -- floor to 0, roof from 5000 up, open gap between.
    std::vector<SolidInterval> const off_wall = solidIntervals(map, 0.0 * mm, 2000.0 * mm);
    ASSERT_EQ(off_wall.size(), 2u);
    EXPECT_DOUBLE_EQ(off_wall[0].upper->height_mm.numerical_value_in(mm), 0.0);
    EXPECT_DOUBLE_EQ(off_wall[1].lower->height_mm.numerical_value_in(mm), 5000.0);
}

// A later region re-carving an earlier fill: a solid region adds a slab, a
// void region applied AFTER it (stored order) removes part of that slab, and
// the net result reflects the later region -- not merged/undone silently.
TEST(VolumeSampleRegion, LaterVoidRecarvesEarlierSolidFill) {
    GameMap map;
    map.cell_size_m = 2.0;
    map.width_m = 16.0;
    map.depth_m = 16.0;
    MapLayer floor;
    floor.grid_width = 9;
    floor.grid_height = 9;
    floor.heights_m.assign(81, 0.0f);
    floor.normals_xyz_m.assign(81 * 3, 0.0f);
    for (std::size_t i = 0; i < 81; ++i) floor.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(floor));

    Region fill;
    fill.shape = RegionShape::k_circle;
    fill.sign = RegionSign::k_solid;
    fill.extent = RegionExtent::k_z_span;
    fill.center_x_mm = 0.0;
    fill.center_y_mm = 0.0;
    fill.radius_mm = 3000.0;
    fill.z_min_mm = 0.0;
    fill.z_max_mm = 5000.0;
    map.regions.push_back(fill);

    Region recarve;
    recarve.shape = RegionShape::k_circle;
    recarve.sign = RegionSign::k_void;
    recarve.extent = RegionExtent::k_z_span;
    recarve.center_x_mm = 0.0;
    recarve.center_y_mm = 0.0;
    recarve.radius_mm = 1000.0;
    recarve.z_min_mm = 2000.0;
    recarve.z_max_mm = 3000.0;
    map.regions.push_back(recarve);

    buildRegionIndex(&map);

    // At the center: inside both regions. The void recarve (stored second)
    // punches a hole in the solid fill's middle, splitting it in two.
    std::vector<SolidInterval> const center = solidIntervals(map, 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(center.size(), 2u);
    EXPECT_FALSE(center[0].lower.has_value());
    EXPECT_DOUBLE_EQ(center[0].upper->height_mm.numerical_value_in(mm), 2000.0);
    EXPECT_DOUBLE_EQ(center[1].lower->height_mm.numerical_value_in(mm), 3000.0);
    EXPECT_DOUBLE_EQ(center[1].upper->height_mm.numerical_value_in(mm), 5000.0);

    // At radius 1500 (inside the fill circle, outside the recarve circle):
    // the fill stands whole, untouched by the recarve.
    std::vector<SolidInterval> const ring = solidIntervals(map, 1500.0 * mm, 0.0 * mm);
    ASSERT_EQ(ring.size(), 1u);
    EXPECT_FALSE(ring[0].lower.has_value());
    EXPECT_DOUBLE_EQ(ring[0].upper->height_mm.numerical_value_in(mm), 5000.0);
}

// ---------------------------------------------------------------------------
// Boundary normals: both signs, mirror symmetry, shaft-inward.
// ---------------------------------------------------------------------------

TEST(VolumeSampleBoundary, HalfHeightDividerNormalsAreMirrorSymmetric) {
    GameMap const map = halfHeightDivider();

    FootprintCylinder south;
    south.x_mm = 0.0 * mm;
    south.y_mm = -1000.0 * mm;
    south.radius_mm = 100.0 * mm;
    south.z_bottom_mm = 500.0 * mm;
    south.z_top_mm = 1500.0 * mm;
    std::vector<BoundaryContact> const south_hits = nearestBoundaries(map, south);
    ASSERT_EQ(south_hits.size(), 1u);
    EXPECT_NEAR(south_hits[0].normal_y, -1.0, 1e-9);
    EXPECT_NEAR(south_hits[0].normal_x, 0.0, 1e-9);
    // Positive signed distance: query is on the divider's solid side only if
    // literally inside the capsule; here the query sits outside it (clear).
    EXPECT_LT(south_hits[0].signed_distance_mm.numerical_value_in(mm), 0.0);

    FootprintCylinder north = south;
    north.y_mm = 1000.0 * mm;
    std::vector<BoundaryContact> const north_hits = nearestBoundaries(map, north);
    ASSERT_EQ(north_hits.size(), 1u);
    EXPECT_NEAR(north_hits[0].normal_y, 1.0, 1e-9);
    EXPECT_NEAR(north_hits[0].normal_x, 0.0, 1e-9);

    // Mirror symmetric: same magnitude, opposite sign.
    EXPECT_NEAR(south_hits[0].normal_y, -north_hits[0].normal_y, 1e-9);
    EXPECT_NEAR(south_hits[0].signed_distance_mm.numerical_value_in(mm),
                north_hits[0].signed_distance_mm.numerical_value_in(mm), 1e-6);
}

TEST(VolumeSampleBoundary, ShaftInteriorNormalPointsTowardAxis) {
    GameMap const map = flatSlabWithShaft();
    // A point inside the shaft's void circle (radius 3000 about the origin):
    // the rock is OUTSIDE the circle, so the outward-from-solid normal points
    // INWARD, back toward the axis.
    FootprintCylinder cyl;
    cyl.x_mm = 500.0 * mm;
    cyl.y_mm = 0.0 * mm;
    cyl.radius_mm = 50.0 * mm;
    cyl.z_bottom_mm = 3200.0 * mm;
    cyl.z_top_mm = 3800.0 * mm;
    std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
    ASSERT_EQ(hits.size(), 1u);
    // From (500, 0) the axis (0,0) lies in the -x direction.
    EXPECT_NEAR(hits[0].normal_x, -1.0, 1e-9);
    EXPECT_NEAR(hits[0].normal_y, 0.0, 1e-9);
    EXPECT_LT(hits[0].signed_distance_mm.numerical_value_in(mm), 0.0);  // clear, not penetrating
}

TEST(VolumeSampleBoundary, CylinderOutsideShaftReachingTheRimGetsNoContact) {
    GameMap const map = flatSlabWithShaft();
    // Axis just outside the shaft rim (radius 3000), in the slab rock, the cylinder reaching
    // across the rim: a void never pushes a body whose axis is outside its footprint.
    FootprintCylinder cyl;
    cyl.x_mm = 3200.0 * mm;
    cyl.y_mm = 0.0 * mm;
    cyl.radius_mm = 400.0 * mm;
    cyl.z_bottom_mm = 3200.0 * mm;
    cyl.z_top_mm = 3800.0 * mm;
    EXPECT_TRUE(nearestBoundaries(map, cyl).empty());
}

TEST(VolumeSampleBoundary, CylinderInsideShaftOverlappingTheRimIsPushedTowardAxis) {
    GameMap const map = flatSlabWithShaft();
    // Axis inside the shaft, the cylinder overlapping the rim at slab height.
    FootprintCylinder cyl;
    cyl.x_mm = 2800.0 * mm;
    cyl.y_mm = 0.0 * mm;
    cyl.radius_mm = 400.0 * mm;
    cyl.z_bottom_mm = 3200.0 * mm;
    cyl.z_top_mm = 3800.0 * mm;
    std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_NEAR(hits[0].normal_x, -1.0, 1e-9);
    EXPECT_NEAR(hits[0].normal_y, 0.0, 1e-9);
    // The axis is on the open side (negative signed distance), but less than a radius from the
    // rim, so the cylinder penetrates the rock by radius + signed distance > 0.
    EXPECT_LT(hits[0].signed_distance_mm.numerical_value_in(mm), 0.0);
    EXPECT_GT((cyl.radius_mm + hits[0].signed_distance_mm).numerical_value_in(mm), 0.0);
}

// ---------------------------------------------------------------------------
// Support continuity at a rim (footprint-aware support selection).
// ---------------------------------------------------------------------------

TEST(VolumeSampleBearing, ContinuousOverSlabThenCleanTransitionAtRim) {
    GameMap const map = flatSlabWithShaft();
    FaceId const slab_top{FaceOrigin::k_layer, 2};
    MilliMeterF64 const z = 4000.0 * mm;  // the slab's own height
    double const radius_mm = 800.0;

    // Walk from well outside the shaft rim (fully over solid slab) in toward
    // the axis (fully clear of it, over open shaft): support must start on
    // the slab, stay on it continuously while any part of the 800mm-radius
    // disc still overlaps it, then transition away exactly once and never
    // return to it.
    bool saw_slab = false;
    bool left_slab = false;
    std::optional<FaceId> prev;
    for (double x = 6000.0; x >= 0.0; x -= 100.0) {
        FootprintDisc disc;
        disc.x_mm = x * mm;
        disc.y_mm = 0.0 * mm;
        disc.radius_mm = radius_mm * mm;
        BearingFace const face = bearingFace(map, disc, z, prev);
        ASSERT_TRUE(face.found) << x;

        if (face.face == slab_top) {
            saw_slab = true;
            // Continuity: while bearing the slab, height is exactly the
            // slab's own (flat) height every time.
            EXPECT_DOUBLE_EQ(face.height_mm.numerical_value_in(mm), 4000.0) << x;
            ASSERT_FALSE(left_slab) << "flickered back onto the slab at x=" << x;
        } else if (saw_slab) {
            // Once it stops bearing the slab it must never bear it again as
            // we keep moving further in over the shaft.
            left_slab = true;
        }
        prev = face.face;
    }
    EXPECT_TRUE(saw_slab);
    EXPECT_TRUE(left_slab);
}

// ---------------------------------------------------------------------------
// Converging geometry.
// ---------------------------------------------------------------------------

TEST(VolumeSampleConverging, GapShrinksMonotonicallyToFullySolid) {
    GameMap const map = convergingGap();
    double const half_w_mm = map.width_m * 1000.0 / 2.0;

    double prev_gap_mm = std::numeric_limits<double>::infinity();
    bool saw_fully_solid = false;
    for (double x = -half_w_mm; x <= half_w_mm + 1.0; x += 500.0) {
        double const xc = std::min(x, half_w_mm);
        std::vector<SolidInterval> const intervals = solidIntervals(map, xc * mm, 0.0 * mm);
        if (intervals.size() == 1 && !intervals[0].lower.has_value() &&
            !intervals[0].upper.has_value()) {
            // Fully solid (zero gap): only reachable once the ceiling has
            // descended all the way to the floor, at/after the east edge.
            EXPECT_NEAR(xc, half_w_mm, 1.0) << xc;
            saw_fully_solid = true;
            continue;
        }
        ASSERT_EQ(intervals.size(), 2u) << xc;
        double const gap_mm = intervals[1].lower->height_mm.numerical_value_in(mm) -
                              intervals[0].upper->height_mm.numerical_value_in(mm);
        EXPECT_GE(gap_mm, -1e-6) << xc;
        EXPECT_LE(gap_mm, prev_gap_mm + 1e-6) << xc;
        // Not fully solid yet, so the gap must not have shrunk to nothing.
        EXPECT_GT(gap_mm, 1e-6) << xc;
        prev_gap_mm = gap_mm;
    }
    EXPECT_TRUE(saw_fully_solid);
}

// ---------------------------------------------------------------------------
// Rest tolerance vs. quantized (integer-mm) z.
// ---------------------------------------------------------------------------

// A body resting on the slab top has its authoritative z rounded to a whole
// millimetre while the face itself sits at a fractional height; without the
// tolerance band the rounded-down case falls through to bedrock, tens of
// metres below on this fixture.
TEST(VolumeSampleBearing, QuantizedZStillRestsOnSlabTopNotFloorBelow) {
    // Fractional parts both below and above .5, so both rounding directions
    // are covered -- below .5 (rounds down, z ends up a hair UNDER the face,
    // the failing direction) is the one that mattered.
    for (double const frac_mm : {0.05, 0.2, 0.35, 0.49, 0.5, 0.6, 0.75, 0.95}) {
        GameMap map = flatSlabWithShaft();
        double const true_height_mm = 4000.0 + frac_mm;
        for (float& h : map.layers[2].heights_m) h = static_cast<float>(true_height_mm / 1000.0);

        double const z_mm = std::round(true_height_mm);  // the sim's stored integer z

        FootprintDisc disc;
        disc.x_mm = 7000.0 * mm;  // well outside the 3000mm shaft: solid slab underfoot
        disc.y_mm = 7000.0 * mm;
        disc.radius_mm = 0.0 * mm;
        BearingFace const face = bearingFace(map, disc, z_mm * mm, std::nullopt, 2.0 * mm);
        ASSERT_TRUE(face.found) << frac_mm;
        EXPECT_EQ(face.face.origin, FaceOrigin::k_layer) << frac_mm;
        EXPECT_EQ(face.face.index, 2u) << frac_mm;  // the slab top, not the floor beneath
    }
}

// bearingFace's own region branch picks the SPAN'S BOTTOM for a void carve
// (the floor left standing below it), never the top -- a second, independent
// spot the same span-orientation mistake could hide, since bearingFace
// resolves the span itself rather than reusing solidIntervals' bound.
TEST(VolumeSampleBearing, ChosenVoidRegionFaceReportsSpanBottomNotTop) {
    GameMap map;
    map.cell_size_m = 2.0;
    map.width_m = 16.0;
    map.depth_m = 16.0;
    MapLayer floor;
    floor.grid_width = 9;
    floor.grid_height = 9;
    floor.heights_m.assign(81, 0.0f);
    floor.normals_xyz_m.assign(81 * 3, 0.0f);
    for (std::size_t i = 0; i < 81; ++i) floor.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(floor));

    Region pillar;
    pillar.shape = RegionShape::k_circle;
    pillar.sign = RegionSign::k_solid;
    pillar.extent = RegionExtent::k_z_span;
    pillar.center_x_mm = 0.0;
    pillar.center_y_mm = 0.0;
    pillar.radius_mm = 3000.0;
    pillar.z_min_mm = 0.0;
    pillar.z_max_mm = 5000.0;
    map.regions.push_back(pillar);

    Region notch;
    notch.shape = RegionShape::k_circle;
    notch.sign = RegionSign::k_void;
    notch.extent = RegionExtent::k_z_span;
    notch.center_x_mm = 0.0;
    notch.center_y_mm = 0.0;
    notch.radius_mm = 3000.0;
    notch.z_min_mm = 2000.0;
    notch.z_max_mm = 3000.0;
    map.regions.push_back(notch);

    buildRegionIndex(&map);

    FootprintDisc disc;
    disc.x_mm = 0.0 * mm;
    disc.y_mm = 0.0 * mm;
    disc.radius_mm = 0.0 * mm;
    BearingFace const face = bearingFace(map, disc, 2000.0 * mm);
    ASSERT_TRUE(face.found);
    EXPECT_EQ(face.face.origin, FaceOrigin::k_region);
    // The notch's bottom (2000), not its top (3000) -- the floor a body
    // resting in the notch actually stands on.
    EXPECT_DOUBLE_EQ(face.height_mm.numerical_value_in(mm), 2000.0);
    EXPECT_DOUBLE_EQ(face.normal_z, 1.0);  // k_z_span never coincides with a layer: flat cut
}

// ---------------------------------------------------------------------------
// Region bound normal at a coincident layer surface.
// ---------------------------------------------------------------------------

TEST(VolumeSampleRegion, SolidLayerGapWallTopReportsCoincidentCeilingNormal) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    double const x_mm = 3000.0, y_mm = 0.0;  // inside both the shaft and the wall strips

    LayerSurface const mid = layerSurfaceAt(map, 1, x_mm * mm, y_mm * mm);
    ASSERT_NE(mid.normal_x, 0.0);  // sanity: the fixture really is tilted

    std::vector<SolidInterval> const intervals = solidIntervals(map, x_mm * mm, y_mm * mm);
    // The shaft removed the natural (taller) slab, so the wall's own top --
    // coincident with the mid layer -- is the tallest thing left: one
    // interval, unbounded below, open sky above.
    ASSERT_EQ(intervals.size(), 1u);
    EXPECT_FALSE(intervals[0].lower.has_value());
    ASSERT_TRUE(intervals[0].upper.has_value());
    EXPECT_EQ(intervals[0].upper->face.origin, FaceOrigin::k_region);
    EXPECT_NEAR(intervals[0].upper->height_mm.numerical_value_in(mm),
                mid.height_mm.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(intervals[0].upper->normal_x, mid.normal_x, 1e-9);
    EXPECT_NEAR(intervals[0].upper->normal_y, mid.normal_y, 1e-9);
    EXPECT_NEAR(intervals[0].upper->normal_z, mid.normal_z, 1e-9);
    // Not the flat +z a region bound defaults to -- the whole point of gap 2.
    EXPECT_GT(std::abs(intervals[0].upper->normal_x), 1e-3);
}

// The same coincident-normal fix, through the actual consumer path: bearingFace
// resolves its chosen region face independently of solidIntervals (see
// ChosenVoidRegionFaceReportsSpanBottomNotTop), so gap 2 must be fixed there
// too, not just in solidIntervals' own bound construction.
TEST(VolumeSampleBearing, ChosenSolidRegionFaceReportsCoincidentNormal) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    LayerSurface const mid = layerSurfaceAt(map, 1, 3000.0 * mm, 0.0 * mm);

    FootprintDisc disc;
    disc.x_mm = 3000.0 * mm;
    disc.y_mm = 0.0 * mm;
    disc.radius_mm = 0.0 * mm;
    BearingFace const face = bearingFace(map, disc, mid.height_mm);
    ASSERT_TRUE(face.found);
    EXPECT_EQ(face.face.origin, FaceOrigin::k_region);
    EXPECT_NEAR(face.height_mm.numerical_value_in(mm), mid.height_mm.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(face.normal_x, mid.normal_x, 1e-9);
    EXPECT_GT(std::abs(face.normal_x), 1e-3);  // not the flat +z default
}

// ---------------------------------------------------------------------------
// Curved-surface joins.
// ---------------------------------------------------------------------------

TEST(VolumeSampleCurved, ShaftBoundaryMeetsCurvedFloorAndCeilingAtInterpolatedHeight) {
    GameMap const map = hillyGroundWithRoundShaft();
    // Shaft: circle center (2000, -1000), radius 2500, base_layer 1 (floor is
    // layer 0, ceiling layer 1, slab top layer 2). A wide cylinder centered on
    // the shaft's own center reaches its rim in every direction.
    FootprintCylinder cyl;
    cyl.x_mm = 2000.0 * mm;
    cyl.y_mm = -1000.0 * mm;
    cyl.radius_mm = 2600.0 * mm;
    cyl.z_bottom_mm = -10'000.0 * mm;
    cyl.z_top_mm = 10'000.0 * mm;
    std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
    ASSERT_EQ(hits.size(), 1u);

    double const bx = hits[0].point_x_mm.numerical_value_in(mm);
    double const by = hits[0].point_y_mm.numerical_value_in(mm);
    // The boundary point must actually sit on the circle (radius 2500 from
    // its center) -- sanity on the closest-point computation itself.
    EXPECT_NEAR(std::hypot(bx - 2000.0, by - (-1000.0)), 2500.0, 1e-6);

    LayerSurface const floor_at_boundary = layerSurfaceAt(map, 1, bx * mm, by * mm);
    LayerSurface const ceiling_at_boundary = layerSurfaceAt(map, 2, bx * mm, by * mm);
    EXPECT_NEAR(hits[0].z_bottom_mm.numerical_value_in(mm),
                floor_at_boundary.height_mm.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(hits[0].z_top_mm.numerical_value_in(mm),
                ceiling_at_boundary.height_mm.numerical_value_in(mm), 1e-6);

    // The boundary's resolved span must NOT equal the (different) height at
    // the cylinder's own center -- proof this used the boundary point, not
    // the query center, to resolve the curved surfaces.
    LayerSurface const floor_at_center = layerSurfaceAt(map, 1, cyl.x_mm, cyl.y_mm);
    EXPECT_GT(std::abs(floor_at_boundary.height_mm.numerical_value_in(mm) -
                       floor_at_center.height_mm.numerical_value_in(mm)),
              1e-6);
}

// ---------------------------------------------------------------------------
// Coverage gap: RegionShape::k_polygon. Every other shape (circle, wall) is
// exercised against solidIntervals/nearestBoundaries/bearingFace above;
// polygon only ever appears in region_test's serialization round-trip, never
// through the query layer. This is exactly the class of hole that region-origin
// faces once had (no test drove bearingFace to choose a
// region-origin face) -- polygon is the shape most likely to hide the same
// kind of bug, since it is the only one with a WINDING-dependent outward
// normal (polygonBoundary computes area2 to tell CCW from CW).
// ---------------------------------------------------------------------------

GameMap flatFloorMapForPolygon() {
    GameMap map;
    map.cell_size_m = 2.0;
    map.width_m = 16.0;
    map.depth_m = 16.0;
    MapLayer floor;
    floor.grid_width = 9;
    floor.grid_height = 9;
    floor.heights_m.assign(81, 0.0f);
    floor.normals_xyz_m.assign(81 * 3, 0.0f);
    for (std::size_t i = 0; i < 81; ++i) floor.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(floor));
    return map;
}

// A CCW-authored square pit (void, k_z_span) carved into the floor:
// solidIntervals must vanish inside it and stay intact outside, exactly the
// circle-region behavior VoidCircleVanishesSlabInsideOnlyNotOutside pins.
TEST(VolumeSampleRegion, VoidPolygonVanishesSlabInsideOnlyNotOutside) {
    GameMap map = flatFloorMapForPolygon();
    Region pit;
    pit.shape = RegionShape::k_polygon;
    pit.sign = RegionSign::k_void;
    pit.extent = RegionExtent::k_z_span;
    pit.z_min_mm = -1000.0;
    pit.z_max_mm = 1000.0;
    pit.first_point = static_cast<std::uint32_t>(map.region_points.size());
    pit.point_count = 4;
    // CCW (positive shoelace area): (-2000,-2000) -> (2000,-2000) -> (2000,2000)
    // -> (-2000,2000).
    map.region_points.push_back({-2000.0, -2000.0});
    map.region_points.push_back({2000.0, -2000.0});
    map.region_points.push_back({2000.0, 2000.0});
    map.region_points.push_back({-2000.0, 2000.0});
    map.regions.push_back(pit);
    buildRegionIndex(&map);

    // Center of the pit: floor is gone, only the void's own bounds remain --
    // no interval at all here (both floor top and the void's z-span cancel
    // to open air with nothing below at this column's only layer).
    std::vector<SolidInterval> const inside = solidIntervals(map, 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(inside.size(), 1u);
    EXPECT_FALSE(inside[0].lower.has_value());
    ASSERT_TRUE(inside[0].upper.has_value());
    EXPECT_DOUBLE_EQ(inside[0].upper->height_mm.numerical_value_in(mm), -1000.0);
    EXPECT_EQ(inside[0].upper->face.origin, FaceOrigin::k_region);

    // Well outside the pit: floor intact at 0.
    std::vector<SolidInterval> const outside = solidIntervals(map, 6000.0 * mm, 6000.0 * mm);
    ASSERT_EQ(outside.size(), 1u);
    EXPECT_DOUBLE_EQ(outside[0].upper->height_mm.numerical_value_in(mm), 0.0);
    EXPECT_EQ(outside[0].upper->face.origin, FaceOrigin::k_layer);
}

// The outward normal on a CCW polygon edge must point away from the
// interior -- checked on all four sides of the same square used above, not
// just one, since a sign bug could easily flip only some edges (e.g. an
// off-by-one in the edge-vs-vertex indexing).
TEST(VolumeSampleBoundary, CcwPolygonEdgeNormalsPointOutwardOnEverySide) {
    GameMap map = flatFloorMapForPolygon();
    Region wall;
    wall.shape = RegionShape::k_polygon;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_z_span;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.first_point = static_cast<std::uint32_t>(map.region_points.size());
    wall.point_count = 4;
    map.region_points.push_back({-2000.0, -2000.0});  // CCW, as above
    map.region_points.push_back({2000.0, -2000.0});
    map.region_points.push_back({2000.0, 2000.0});
    map.region_points.push_back({-2000.0, 2000.0});
    map.regions.push_back(wall);
    buildRegionIndex(&map);

    struct Probe {
        double x_mm, y_mm, expect_nx, expect_ny;
    };
    // A point just outside each edge's midpoint; the outward normal must
    // point straight away from the square along that axis.
    constexpr Probe k_probes[] = {
        {0.0, -2100.0, 0.0, -1.0},  // south edge
        {2100.0, 0.0, 1.0, 0.0},    // east edge
        {0.0, 2100.0, 0.0, 1.0},    // north edge
        {-2100.0, 0.0, -1.0, 0.0},  // west edge
    };
    for (Probe const& p : k_probes) {
        FootprintCylinder cyl;
        cyl.x_mm = p.x_mm * mm;
        cyl.y_mm = p.y_mm * mm;
        cyl.radius_mm = 200.0 * mm;
        cyl.z_bottom_mm = 100.0 * mm;
        cyl.z_top_mm = 900.0 * mm;
        std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
        ASSERT_EQ(hits.size(), 1u) << p.x_mm << ", " << p.y_mm;
        EXPECT_NEAR(hits[0].normal_x, p.expect_nx, 1e-9) << p.x_mm << ", " << p.y_mm;
        EXPECT_NEAR(hits[0].normal_y, p.expect_ny, 1e-9) << p.x_mm << ", " << p.y_mm;
        // Solid region: outside is clear (negative signed distance).
        EXPECT_LT(hits[0].signed_distance_mm.numerical_value_in(mm), 0.0);
    }
}

// The same square, wound CLOCKWISE instead (vertices reversed) -- exercises
// polygonBoundary's ccw==false branch, which nothing else in this file
// reaches. A sign bug isolated to that branch (e.g. the wrong operand
// negated) would invert every outward normal for a CW-authored polygon while
// leaving every CCW test above green -- exactly the kind of defect a single
// winding order can hide.
TEST(VolumeSampleBoundary, CwPolygonEdgeNormalsAlsoPointOutward) {
    GameMap map = flatFloorMapForPolygon();
    Region wall;
    wall.shape = RegionShape::k_polygon;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_z_span;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.first_point = static_cast<std::uint32_t>(map.region_points.size());
    wall.point_count = 4;
    // CW: same square, vertices in reverse order.
    map.region_points.push_back({-2000.0, -2000.0});
    map.region_points.push_back({-2000.0, 2000.0});
    map.region_points.push_back({2000.0, 2000.0});
    map.region_points.push_back({2000.0, -2000.0});
    map.regions.push_back(wall);
    buildRegionIndex(&map);

    FootprintCylinder cyl;
    cyl.x_mm = 0.0 * mm;
    cyl.y_mm = -2100.0 * mm;  // south edge again
    cyl.radius_mm = 200.0 * mm;
    cyl.z_bottom_mm = 100.0 * mm;
    cyl.z_top_mm = 900.0 * mm;
    std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_NEAR(hits[0].normal_x, 0.0, 1e-9);
    EXPECT_NEAR(hits[0].normal_y, -1.0, 1e-9);  // still outward (south), not inverted
}

// bearingFace choosing a POLYGON region-origin face: the circle case is
// covered by ChosenVoidRegionFaceReportsSpan
// BottomNotTop / ChosenSolidRegionFaceReportsCoincidentNormal; this is the
// same check for a polygon.
TEST(VolumeSampleBearing, ChosenPolygonRegionFaceReportsCorrectHeight) {
    GameMap map = flatFloorMapForPolygon();
    Region block;
    block.shape = RegionShape::k_polygon;
    block.sign = RegionSign::k_solid;
    block.extent = RegionExtent::k_z_span;
    block.z_min_mm = 0.0;
    block.z_max_mm = 3000.0;
    block.first_point = static_cast<std::uint32_t>(map.region_points.size());
    block.point_count = 4;
    map.region_points.push_back({-2000.0, -2000.0});
    map.region_points.push_back({2000.0, -2000.0});
    map.region_points.push_back({2000.0, 2000.0});
    map.region_points.push_back({-2000.0, 2000.0});
    map.regions.push_back(block);
    buildRegionIndex(&map);

    FootprintDisc disc;
    disc.x_mm = 0.0 * mm;
    disc.y_mm = 0.0 * mm;
    disc.radius_mm = 0.0 * mm;
    BearingFace const face = bearingFace(map, disc, 3000.0 * mm);
    ASSERT_TRUE(face.found);
    EXPECT_EQ(face.face.origin, FaceOrigin::k_region);
    EXPECT_DOUBLE_EQ(face.height_mm.numerical_value_in(mm), 3000.0);
    EXPECT_DOUBLE_EQ(face.normal_z, 1.0);  // k_z_span: flat top, never a layer's tilt
}

// ---------------------------------------------------------------------------
// Degenerate inputs: zero-radius circle, and a wall-shape query landing
// exactly on its own centerline skeleton (distance 0, the direction used to
// build the boundary point is otherwise undefined).
// ---------------------------------------------------------------------------

// A zero-radius circle region is a single point, not "vanishingly small
// disc" -- solidIntervals must only carve exactly at the center, and
// nearestBoundaries' closest point on a solid point must degenerate to it
// without dividing by a zero distance.
TEST(VolumeSampleRegion, ZeroRadiusCircleOnlyCarvesItsExactCenter) {
    GameMap map = flatFloorMapForPolygon();
    Region point;
    point.shape = RegionShape::k_circle;
    point.sign = RegionSign::k_void;
    point.extent = RegionExtent::k_z_span;
    point.center_x_mm = 0.0;
    point.center_y_mm = 0.0;
    point.radius_mm = 0.0;
    point.z_min_mm = -500.0;
    point.z_max_mm = 500.0;
    map.regions.push_back(point);
    buildRegionIndex(&map);

    std::vector<SolidInterval> const at_center = solidIntervals(map, 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(at_center.size(), 1u);
    EXPECT_DOUBLE_EQ(at_center[0].upper->height_mm.numerical_value_in(mm), -500.0);

    // A hair off-center: the point region cannot reach it, floor intact.
    std::vector<SolidInterval> const off_center = solidIntervals(map, 10.0 * mm, 0.0 * mm);
    ASSERT_EQ(off_center.size(), 1u);
    EXPECT_DOUBLE_EQ(off_center[0].upper->height_mm.numerical_value_in(mm), 0.0);

    FootprintCylinder cyl;
    cyl.x_mm = 50.0 * mm;
    cyl.y_mm = 0.0 * mm;
    cyl.radius_mm = 200.0 * mm;
    cyl.z_bottom_mm = -400.0 * mm;
    cyl.z_top_mm = 400.0 * mm;
    // An open void (k_z_span) yields nothing to a cylinder whose axis lies outside its
    // footprint, and every axis lies outside a single point.
    EXPECT_TRUE(nearestBoundaries(map, cyl).empty());

    // The same point as a k_solid region is still a face: its closest point is the center,
    // reached without dividing by a zero distance.
    map.regions.back().sign = RegionSign::k_solid;
    buildRegionIndex(&map);
    std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_DOUBLE_EQ(hits[0].point_x_mm.numerical_value_in(mm), 0.0);
    EXPECT_DOUBLE_EQ(hits[0].point_y_mm.numerical_value_in(mm), 0.0);
    EXPECT_TRUE(std::isfinite(hits[0].normal_x));
    EXPECT_TRUE(std::isfinite(hits[0].normal_y));
}

// A wall-shape query exactly on the segment's own centerline (unsigned
// distance to the skeleton is 0): wallBoundary's normal falls back to the
// segment's left-hand perpendicular rather than an undefined direction. Not
// asserting a specific side (the contract only promises deterministic, not
// which), but it must be finite, unit-length, and reproducible.
TEST(VolumeSampleBoundary, WallQueryOnItsOwnCenterlineGetsADeterministicNormal) {
    GameMap map = flatFloorMapForPolygon();
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_z_span;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.ax_mm = -3000.0;
    wall.ay_mm = 0.0;
    wall.bx_mm = 3000.0;
    wall.by_mm = 0.0;
    wall.half_width_mm = 300.0;
    map.regions.push_back(wall);
    buildRegionIndex(&map);

    FootprintCylinder cyl;
    cyl.x_mm = 0.0 * mm;  // dead center of the segment
    cyl.y_mm = 0.0 * mm;
    cyl.radius_mm = 50.0 * mm;
    cyl.z_bottom_mm = 100.0 * mm;
    cyl.z_top_mm = 900.0 * mm;
    std::vector<BoundaryContact> const first = nearestBoundaries(map, cyl);
    std::vector<BoundaryContact> const second = nearestBoundaries(map, cyl);
    ASSERT_EQ(first.size(), 1u);
    ASSERT_EQ(second.size(), 1u);
    double const len = std::hypot(first[0].normal_x, first[0].normal_y);
    EXPECT_NEAR(len, 1.0, 1e-9);
    // Deterministic: two calls with identical input must agree exactly.
    EXPECT_EQ(first[0].normal_x, second[0].normal_x);
    EXPECT_EQ(first[0].normal_y, second[0].normal_y);
}

// ---------------------------------------------------------------------------
// regionBoundaryLoop -- the renderer's boundary-loop wall mesh fundamentals.
// ---------------------------------------------------------------------------

TEST(RegionBoundaryLoopTest, CircleLoopCloses) {
    GameMap const map = flatSlabWithShaft();
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, map.regions[0], 500.0);
    ASSERT_GE(loop.size(), 4u);
    EXPECT_EQ(loop.front().x_mm, loop.back().x_mm);
    EXPECT_EQ(loop.front().y_mm, loop.back().y_mm);
}

// A k_solid k_z_span loop is never resampled, so a circle's loop is exactly its base tessellation:
// max(3, ceil(2*pi*radius / arc_length_mm)) points plus the closing repeat, and halving the arc
// length roughly doubles it -- curvature tessellation is resolution-independent, not tied to the
// grid.
std::size_t circleBaseCount(double radius_mm, double arc_length_mm) {
    return static_cast<std::size_t>(
        std::max(3.0, std::ceil(2.0 * 3.14159265358979323846 * radius_mm / arc_length_mm)));
}

Region asZSpan(Region r) {
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = 0.0;
    r.z_max_mm = 1000.0;
    return r;
}

TEST(RegionBoundaryLoopTest, CircleVertexCountScalesWithArcLength) {
    GameMap const map = flatSlabWithShaft();
    Region const shaft = asZSpan(map.regions[0]);
    std::vector<BoundaryLoopVertex> const coarse = regionBoundaryLoop(map, shaft, 1000.0);
    std::vector<BoundaryLoopVertex> const fine = regionBoundaryLoop(map, shaft, 500.0);
    ASSERT_GE(coarse.size(), 4u);
    ASSERT_GE(fine.size(), 4u);
    EXPECT_EQ(coarse.size() - 1, circleBaseCount(shaft.radius_mm, 1000.0));
    EXPECT_EQ(fine.size() - 1, circleBaseCount(shaft.radius_mm, 500.0));
    EXPECT_NEAR(static_cast<double>(fine.size() - 1) / static_cast<double>(coarse.size() - 1), 2.0,
                0.25);
}

// A larger radius at the same arc length needs more vertices.
TEST(RegionBoundaryLoopTest, CircleVertexCountScalesWithRadius) {
    GameMap const map = flatSlabWithShaft();
    Region const small = asZSpan(map.regions[0]);
    Region big = small;
    big.radius_mm = small.radius_mm * 4.0;
    std::vector<BoundaryLoopVertex> const small_loop = regionBoundaryLoop(map, small, 500.0);
    std::vector<BoundaryLoopVertex> const big_loop = regionBoundaryLoop(map, big, 500.0);
    ASSERT_GE(small_loop.size(), 4u);
    ASSERT_GE(big_loop.size(), 4u);
    EXPECT_EQ(small_loop.size() - 1, circleBaseCount(small.radius_mm, 500.0));
    EXPECT_EQ(big_loop.size() - 1, circleBaseCount(big.radius_mm, 500.0));
    EXPECT_GT(big_loop.size(), small_loop.size());
}

TEST(RegionBoundaryLoopTest, TinyCircleStillHasThreeBaseVertices) {
    GameMap const map = flatSlabWithShaft();
    Region tiny = asZSpan(map.regions[0]);
    tiny.radius_mm = 10.0;
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, tiny, 500.0);
    EXPECT_EQ(loop.size(), 4u);
}

// The seam property: a wall extruded between a boundary loop vertex's
// z_bottom/z_top must meet the exact same layer heights the slab surfaces
// report at that point -- the whole reason for resolving the span per vertex
// rather than once at the region's center.
TEST(RegionBoundaryLoopTest, WallZMatchesLayerSurfaceAtBoundaryPoint) {
    GameMap const map = hillyGroundWithRoundShaft();
    Region const& shaft = map.regions[0];
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, shaft, 500.0);
    ASSERT_GE(loop.size(), 4u);
    for (BoundaryLoopVertex const& v : loop) {
        LayerSurface const floor = layerSurfaceAt(map, shaft.base_layer, v.x_mm, v.y_mm);
        LayerSurface const ceiling = layerSurfaceAt(map, shaft.base_layer + 1, v.x_mm, v.y_mm);
        EXPECT_NEAR(v.z_bottom_mm.numerical_value_in(mm), floor.height_mm.numerical_value_in(mm),
                    1e-6);
        EXPECT_NEAR(v.z_top_mm.numerical_value_in(mm), ceiling.height_mm.numerical_value_in(mm),
                    1e-6);
    }
}

// A void region's own shape-normal points outward (away from center, per
// circleBoundary's convention) -- the visible wall face is the caller's own
// flip of that per Region::sign, exercised in the render3d wall mesh tests.
TEST(RegionBoundaryLoopTest, CircleNormalsPointAwayFromCenter) {
    GameMap const map = flatSlabWithShaft();
    Region const& shaft = map.regions[0];
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, shaft, 500.0);
    ASSERT_GE(loop.size(), 4u);
    for (BoundaryLoopVertex const& v : loop) {
        double const dx = v.x_mm.numerical_value_in(mm) - shaft.center_x_mm;
        double const dy = v.y_mm.numerical_value_in(mm) - shaft.center_y_mm;
        double const len = std::hypot(dx, dy);
        ASSERT_GT(len, 1e-6);
        EXPECT_NEAR(v.normal_x, dx / len, 1e-6);
        EXPECT_NEAR(v.normal_y, dy / len, 1e-6);
    }
}

TEST(RegionBoundaryLoopTest, WallShapeLoopCloses) {
    GameMap const map = halfHeightDivider();
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, map.regions[0], 500.0);
    ASSERT_GE(loop.size(), 4u);
    EXPECT_EQ(loop.front().x_mm, loop.back().x_mm);
    EXPECT_EQ(loop.front().y_mm, loop.back().y_mm);
    for (BoundaryLoopVertex const& v : loop) {
        double const len = std::hypot(v.normal_x, v.normal_y);
        EXPECT_NEAR(len, 1.0, 1e-6);
    }
}

// -- regionBoundaryLoop: zero-span k_layer_gap vertices --------------------------------------

// 9x9 cells, 2000 mm apart: a flat floor at 0 and a layer 1 at max(0, -x) + gap_mm, so with
// gap_mm == 0 the two layers coincide over x >= 0 and part from each other west of it.
GameMap pinchedGapMap(double gap_mm = 0.0) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [gap_mm](double x_mm, double) { return std::max(0.0, -x_mm) + gap_mm; }));
    return map;
}

enum class Coverage { k_some_zero, k_all_zero };

// A k_layer_gap region (base_layer 0) of `shape` straddling x = 0 (some vertices zero-span) or
// lying wholly east of it (all zero-span). Polygon points are appended to `map`.
Region gapRegion(GameMap* map, RegionShape shape, RegionSign sign, Coverage coverage) {
    double const x0 = coverage == Coverage::k_some_zero ? 0.0 : 4000.0;
    Region r;
    r.shape = shape;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 0;
    switch (shape) {
        case RegionShape::k_circle:
            r.center_x_mm = x0;
            r.radius_mm = coverage == Coverage::k_some_zero ? 3000.0 : 2000.0;
            break;
        case RegionShape::k_wall:
            r.ax_mm = x0 - 2000.0;
            r.bx_mm = x0 + 2000.0;
            r.half_width_mm = 1000.0;
            break;
        case RegionShape::k_polygon: {
            double const h = 2000.0;
            r.first_point = static_cast<std::uint32_t>(map->region_points.size());
            map->region_points.push_back({.x_mm = x0 - h, .y_mm = -h});
            map->region_points.push_back({.x_mm = x0 + h, .y_mm = -h});
            map->region_points.push_back({.x_mm = x0 + h, .y_mm = h});
            map->region_points.push_back({.x_mm = x0 - h, .y_mm = h});
            r.point_count = 4;
            break;
        }
    }
    return r;
}

// The BoundaryLoopVertex contract for a k_layer_gap loop; returns its zero-span vertex count
// (over the unique vertices, the closing duplicate excluded).
std::size_t expectGapLoopFollowsLayers(GameMap const& map, Region const& region,
                                       std::vector<BoundaryLoopVertex> const& loop) {
    EXPECT_GE(loop.size(), 4u);
    if (loop.size() < 4) return 0;
    EXPECT_EQ(loop.front().x_mm, loop.back().x_mm);
    EXPECT_EQ(loop.front().y_mm, loop.back().y_mm);
    std::size_t zero = 0;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        BoundaryLoopVertex const& v = loop[i];
        double const a =
            layerSurfaceAt(map, region.base_layer, v.x_mm, v.y_mm).height_mm.numerical_value_in(mm);
        double const b = layerSurfaceAt(map, region.base_layer + 1, v.x_mm, v.y_mm)
                             .height_mm.numerical_value_in(mm);
        double const bottom = v.z_bottom_mm.numerical_value_in(mm);
        double const top = v.z_top_mm.numerical_value_in(mm);
        EXPECT_LE(bottom, top) << "vertex " << i;
        EXPECT_NEAR(bottom, std::min(a, b), 1e-6) << "vertex " << i;
        EXPECT_NEAR(top, std::max(a, b), 1e-6) << "vertex " << i;
        EXPECT_EQ(bottom == top, a == b) << "vertex " << i;
        if (i + 1 < loop.size() && bottom == top) ++zero;
    }
    return zero;
}

constexpr RegionShape k_all_shapes[] = {RegionShape::k_circle, RegionShape::k_wall,
                                        RegionShape::k_polygon};
constexpr RegionSign k_both_signs[] = {RegionSign::k_void, RegionSign::k_solid};

TEST(RegionBoundaryLoopZeroSpan, ZeroAtSomeVerticesKeepsTheLoopForEveryShapeAndSign) {
    for (RegionShape const shape : k_all_shapes) {
        for (RegionSign const sign : k_both_signs) {
            GameMap map = pinchedGapMap();
            Region const r = gapRegion(&map, shape, sign, Coverage::k_some_zero);
            std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 500.0);
            SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape) << " sign "
                                            << static_cast<int>(sign));
            ASSERT_FALSE(loop.empty());
            std::size_t const zero = expectGapLoopFollowsLayers(map, r, loop);
            EXPECT_GT(zero, 0u);
            EXPECT_LT(zero, loop.size() - 1);
        }
    }
}

TEST(RegionBoundaryLoopZeroSpan, ZeroAtAllVerticesKeepsTheLoopForEveryShapeAndSign) {
    for (RegionShape const shape : k_all_shapes) {
        for (RegionSign const sign : k_both_signs) {
            GameMap map = pinchedGapMap();
            Region const r = gapRegion(&map, shape, sign, Coverage::k_all_zero);
            std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 500.0);
            SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape) << " sign "
                                            << static_cast<int>(sign));
            ASSERT_FALSE(loop.empty());
            EXPECT_EQ(expectGapLoopFollowsLayers(map, r, loop), loop.size() - 1);
        }
    }
}

TEST(RegionBoundaryLoopZeroSpan, PositiveEverywhereFollowsBothLayersForEveryShape) {
    for (RegionShape const shape : k_all_shapes) {
        GameMap map = pinchedGapMap(1000.0);
        Region const r = gapRegion(&map, shape, RegionSign::k_void, Coverage::k_some_zero);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 500.0);
        SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape));
        ASSERT_FALSE(loop.empty());
        EXPECT_EQ(expectGapLoopFollowsLayers(map, r, loop), 0u);
    }
}

// Coincident layers against layers one millimetre apart at the same vertices: zero span in the
// first, positive in the second, and the loop is the same size either way.
TEST(RegionBoundaryLoopZeroSpan, CoincidentLayersAndLayersOneQuantumApartGiveSameSizeLoops) {
    for (RegionShape const shape : k_all_shapes) {
        GameMap coincident = pinchedGapMap(0.0);
        GameMap apart = pinchedGapMap(1.0);
        Region const rc = gapRegion(&coincident, shape, RegionSign::k_void, Coverage::k_all_zero);
        Region const ra = gapRegion(&apart, shape, RegionSign::k_void, Coverage::k_all_zero);
        std::vector<BoundaryLoopVertex> const lc = regionBoundaryLoop(coincident, rc, 500.0);
        std::vector<BoundaryLoopVertex> const la = regionBoundaryLoop(apart, ra, 500.0);
        SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape));
        ASSERT_FALSE(lc.empty());
        ASSERT_FALSE(la.empty());
        EXPECT_EQ(lc.size(), la.size());
        EXPECT_EQ(expectGapLoopFollowsLayers(coincident, rc, lc), lc.size() - 1);
        EXPECT_EQ(expectGapLoopFollowsLayers(apart, ra, la), 0u);
        for (BoundaryLoopVertex const& v : la) EXPECT_LT(v.z_bottom_mm, v.z_top_mm);
    }
}

TEST(RegionBoundaryLoopEmpty, LayerAboveBaseMissing) {
    GameMap map = pinchedGapMap(1000.0);
    Region r = gapRegion(&map, RegionShape::k_circle, RegionSign::k_void, Coverage::k_some_zero);
    r.base_layer = 1;  // base_layer + 1 == 2, beyond the last layer
    EXPECT_TRUE(regionBoundaryLoop(map, r, 500.0).empty());
}

TEST(RegionBoundaryLoopEmpty, ZSpanAndLayerOffsetWithEqualMinAndMax) {
    GameMap map = pinchedGapMap(1000.0);
    for (RegionExtent const extent : {RegionExtent::k_z_span, RegionExtent::k_layer_offset}) {
        Region r =
            gapRegion(&map, RegionShape::k_circle, RegionSign::k_solid, Coverage::k_some_zero);
        r.extent = extent;
        r.z_min_mm = 500.0;
        r.z_max_mm = 500.0;
        EXPECT_TRUE(regionBoundaryLoop(map, r, 500.0).empty()) << static_cast<int>(extent);
        r.z_max_mm = 600.0;  // the same region with a real span is drawn
        EXPECT_FALSE(regionBoundaryLoop(map, r, 500.0).empty()) << static_cast<int>(extent);
    }
}

TEST(RegionBoundaryLoopEmpty, PolygonWithFewerThanThreePoints) {
    GameMap map = pinchedGapMap(1000.0);
    Region r = gapRegion(&map, RegionShape::k_polygon, RegionSign::k_void, Coverage::k_some_zero);
    for (std::uint32_t count : {0u, 1u, 2u}) {
        r.point_count = count;
        EXPECT_TRUE(regionBoundaryLoop(map, r, 500.0).empty()) << count;
    }
}

void expectSameIntervals(std::vector<SolidInterval> const& a, std::vector<SolidInterval> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        using Bound = std::optional<IntervalBound>;
        for (auto const& [x, y] : {std::pair<Bound, Bound>{a[i].lower, b[i].lower},
                                   std::pair<Bound, Bound>{a[i].upper, b[i].upper}}) {
            ASSERT_EQ(x.has_value(), y.has_value()) << i;
            if (!x) continue;
            EXPECT_EQ(x->height_mm, y->height_mm) << i;
            EXPECT_EQ(x->face, y->face) << i;
        }
    }
}

// A void k_layer_gap region has no effect on solidIntervals where its span is zero.
TEST(RegionBoundaryLoopZeroSpan, SolidIntervalsIgnoreTheRegionWhereItsSpanIsZero) {
    GameMap without = pinchedGapMap();
    buildRegionIndex(&without);
    GameMap with = pinchedGapMap();
    with.regions.push_back(
        gapRegion(&with, RegionShape::k_circle, RegionSign::k_void, Coverage::k_some_zero));
    buildRegionIndex(&with);
    for (double const x : {500.0, 1000.0, 2000.0}) {
        for (double const y : {-1000.0, 0.0, 1000.0}) {
            ASSERT_TRUE(pointInRegionFootprint(with, with.regions[0], x, y));
            SCOPED_TRACE(testing::Message() << x << "," << y);
            expectSameIntervals(solidIntervals(with, x * mm, y * mm),
                                solidIntervals(without, x * mm, y * mm));
        }
    }
}

// -- regionBoundaryLoop: resampling onto the followed layers' terrain triangles ---------------

constexpr std::uint32_t k_rs_n = 9;  // 8 x 8 cells
constexpr double k_rs_cell_mm = 2000.0;
constexpr double k_rs_half_mm = (k_rs_n - 1) * k_rs_cell_mm / 2.0;
constexpr double k_rs_arc_mm = 500.0;
constexpr double k_on_mm = 1e-6;    // "lies on" a line, a segment or a base vertex
constexpr double k_seam_mm = 1e-3;  // the seam relation's tolerance

double rsLowerMm(double x, double y) {
    return 3000.0 + 400.0 * std::sin(x / 2300.0) + 300.0 * std::cos(y / 1700.0);
}

// Undulates independently of the lower layer, so the two split cells on different diagonals.
double rsUpperMm(double x, double y) {
    return rsLowerMm(x, y) + 1500.0 + 600.0 * std::sin((x + y) / 3100.0) +
           350.0 * std::cos(x / 1300.0 - y / 2100.0);
}

GameMap layerPair(std::function<double(double, double)> const& lower,
                  std::function<double(double, double)> const& upper) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_rs_n, k_rs_n, k_rs_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_rs_n, k_rs_n, k_rs_cell_mm, lower));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_rs_n, k_rs_n, k_rs_cell_mm, upper));
    return map;
}

GameMap undulatingPair() { return layerPair(rsLowerMm, rsUpperMm); }

GameMap flatPair() {
    return layerPair([](double, double) { return 0.0; }, [](double, double) { return 1000.0; });
}

Region polygonRegion(GameMap* map, std::vector<RegionPoint> const& points, RegionExtent extent) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = RegionSign::k_void;
    r.extent = extent;
    r.base_layer = 0;
    r.z_min_mm = -500.0;
    r.z_max_mm = 2500.0;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(points.size());
    map->region_points.insert(map->region_points.end(), points.begin(), points.end());
    return r;
}

// Counter-clockwise, every edge oblique to the grid; one vertex sits on lattice point
// (-4000, 4000) and one ends exactly on lattice line x = 6000 between two samples.
std::vector<RegionPoint> obliquePolygon() {
    return {{-5300.0, -4700.0}, {6000.0, -3900.0}, {4700.0, 5200.0}, {-4000.0, 4000.0}};
}

// A region of `shape` spanning many cells, base_layer 0, with oblique segments.
Region resampleRegion(GameMap* map, RegionShape shape, RegionExtent extent) {
    if (shape == RegionShape::k_polygon) return polygonRegion(map, obliquePolygon(), extent);
    Region r;
    r.shape = shape;
    r.sign = RegionSign::k_void;
    r.extent = extent;
    r.base_layer = 0;
    r.z_min_mm = -500.0;
    r.z_max_mm = 2500.0;
    if (shape == RegionShape::k_circle) {
        r.center_x_mm = 300.0;
        r.center_y_mm = -200.0;
        r.radius_mm = 5100.0;
    } else {
        r.ax_mm = -4700.0;
        r.ay_mm = -3100.0;
        r.bx_mm = 4300.0;
        r.by_mm = 3900.0;
        r.half_width_mm = 1300.0;
    }
    return r;
}

// The span the region's extent resolves to at (x, y), from layerSurfaceAt.
std::pair<double, double> expectedSpanMm(GameMap const& map, Region const& r, double x, double y) {
    auto const h = [&](std::size_t layer) {
        return layerSurfaceAt(map, layer, x * mm, y * mm).height_mm.numerical_value_in(mm);
    };
    switch (r.extent) {
        case RegionExtent::k_layer_gap: {
            double const a = h(r.base_layer);
            double const b = h(r.base_layer + 1);
            return {std::min(a, b), std::max(a, b)};
        }
        case RegionExtent::k_layer_offset: {
            double const s = h(r.base_layer);
            return {s + r.z_min_mm, s + r.z_max_mm};
        }
        case RegionExtent::k_z_span:
            break;
    }
    return {r.z_min_mm, r.z_max_mm};
}

std::vector<std::size_t> followedLayers(Region const& r) {
    switch (r.extent) {
        case RegionExtent::k_layer_gap:
            return {r.base_layer, r.base_layer + 1};
        case RegionExtent::k_layer_offset:
            return {r.base_layer};
        case RegionExtent::k_z_span:
            break;
    }
    return {};
}

double storedMm(GameMap const& map, std::size_t layer, std::uint32_t ix, std::uint32_t iy) {
    MapLayer const& l = map.layers[layer];
    return static_cast<double>(l.heights_m[static_cast<std::size_t>(iy) * l.grid_width + ix]) *
           1000.0;
}

bool onLatticeLine(double x, double y) {
    for (double const v : {x, y}) {
        double const f = (v + k_rs_half_mm) / k_rs_cell_mm;
        if (std::abs(f - std::round(f)) * k_rs_cell_mm <= k_on_mm) return true;
    }
    return false;
}

std::pair<std::uint32_t, std::uint32_t> cellIndex(double x, double y) {
    auto const index = [](double v) {
        double const f = std::floor((v + k_rs_half_mm) / k_rs_cell_mm);
        return static_cast<std::uint32_t>(std::clamp(f, 0.0, static_cast<double>(k_rs_n - 2)));
    };
    return {index(x), index(y)};
}

bool split45At(GameMap const& map, std::size_t layer, double x, double y) {
    auto const [ix, iy] = cellIndex(x, y);
    return terrainSquareSplit45(storedMm(map, layer, ix, iy), storedMm(map, layer, ix + 1, iy),
                                storedMm(map, layer, ix, iy + 1),
                                storedMm(map, layer, ix + 1, iy + 1));
}

// (x, y) lies on the diagonal on which `layer` splits the cell containing it.
bool onSplitDiagonal(GameMap const& map, std::size_t layer, double x, double y) {
    auto const [ix, iy] = cellIndex(x, y);
    double const u = (x + k_rs_half_mm) / k_rs_cell_mm - ix;
    double const v = (y + k_rs_half_mm) / k_rs_cell_mm - iy;
    double const off = split45At(map, layer, x, y) ? u - v : u + v - 1.0;
    return std::abs(off) * k_rs_cell_mm <= k_on_mm;
}

bool sameXY(BoundaryLoopVertex const& a, BoundaryLoopVertex const& b, double tol_mm) {
    return std::abs((a.x_mm - b.x_mm).numerical_value_in(mm)) <= tol_mm &&
           std::abs((a.y_mm - b.y_mm).numerical_value_in(mm)) <= tol_mm;
}

double distanceToSegmentMm(BoundaryLoopVertex const& p, BoundaryLoopVertex const& a,
                           BoundaryLoopVertex const& b) {
    double const px = p.x_mm.numerical_value_in(mm);
    double const py = p.y_mm.numerical_value_in(mm);
    double const ax = a.x_mm.numerical_value_in(mm);
    double const ay = a.y_mm.numerical_value_in(mm);
    double const dx = b.x_mm.numerical_value_in(mm) - ax;
    double const dy = b.y_mm.numerical_value_in(mm) - ay;
    double const len2 = dx * dx + dy * dy;
    double const t =
        len2 > 0.0 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / len2, 0.0, 1.0) : 0.0;
    return std::hypot(px - (ax + dx * t), py - (ay + dy * t));
}

// Positions in `loop` (closing repeat excluded) of `base`'s vertices, found in order. A resampled
// loop starts at the first base vertex; a missing or out-of-order base vertex fails the test.
std::vector<std::size_t> basePositions(std::vector<BoundaryLoopVertex> const& loop,
                                       std::vector<BoundaryLoopVertex> const& base) {
    std::size_t const n = loop.size() - 1;
    std::size_t const m = base.size() - 1;
    if (!sameXY(loop[0], base[0], k_on_mm)) {
        ADD_FAILURE() << "the loop does not start at the first base vertex";
        return {};
    }
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < n && out.size() < m; ++i) {
        if (sameXY(loop[i], base[out.size()], k_on_mm)) out.push_back(i);
    }
    EXPECT_EQ(out.size(), m) << "base vertices missing from the loop or out of order";
    return out;
}

std::size_t uniqueCount(std::vector<BoundaryLoopVertex> const& loop) {
    return loop.empty() ? 0 : loop.size() - 1;
}

// The regionBoundaryLoop contract for a resampled loop: closed, counter-clockwise, unit normals,
// starting at its first base vertex with all base vertices (the k_z_span loop of the same
// footprint) present in order, no inserted vertex coinciding with a neighbour, every inserted
// vertex on its base segment and on a lattice line or a followed layer's split diagonal (with the
// edge's normal on a polygon), and the straight line between consecutive vertices' z_bottom / z_top
// equal to the region's span along the segment.
void expectResampledLoop(GameMap const& map, Region const& r,
                         std::vector<BoundaryLoopVertex> const& loop) {
    ASSERT_GE(loop.size(), 4u);
    std::size_t const n = loop.size() - 1;
    EXPECT_EQ(loop.front().x_mm, loop.back().x_mm);
    EXPECT_EQ(loop.front().y_mm, loop.back().y_mm);

    double twice_area = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        BoundaryLoopVertex const& a = loop[i];
        BoundaryLoopVertex const& b = loop[i + 1];
        twice_area += a.x_mm.numerical_value_in(mm) * b.y_mm.numerical_value_in(mm) -
                      b.x_mm.numerical_value_in(mm) * a.y_mm.numerical_value_in(mm);
        EXPECT_LE(a.z_bottom_mm, a.z_top_mm) << "vertex " << i;
        EXPECT_NEAR(std::hypot(a.normal_x, a.normal_y), 1.0, 1e-9) << "vertex " << i;
    }
    EXPECT_GT(twice_area, 0.0) << "loop is not counter-clockwise";

    std::vector<BoundaryLoopVertex> const base = regionBoundaryLoop(map, asZSpan(r), k_rs_arc_mm);
    ASSERT_GE(base.size(), 4u);
    std::vector<std::size_t> const pos = basePositions(loop, base);
    std::vector<std::size_t> const layers = followedLayers(r);
    std::vector<bool> is_base(n, false);
    for (std::size_t const i : pos) is_base[i] = true;
    for (std::size_t i = 0; i < n; ++i) {
        if (is_base[i] && is_base[(i + 1) % n]) continue;  // base vertices may coincide
        EXPECT_FALSE(sameXY(loop[i], loop[i + 1], k_on_mm))
            << "inserted vertex coincides with a neighbour at " << i << ", " << i + 1;
    }
    for (std::size_t k = 0; k < pos.size(); ++k) {
        std::size_t const next = pos[(k + 1) % pos.size()];
        BoundaryLoopVertex const& a = loop[pos[k]];
        BoundaryLoopVertex const& b = loop[next];
        for (std::size_t i = (pos[k] + 1) % n; i != next; i = (i + 1) % n) {
            BoundaryLoopVertex const& v = loop[i];
            double const x = v.x_mm.numerical_value_in(mm);
            double const y = v.y_mm.numerical_value_in(mm);
            SCOPED_TRACE(testing::Message() << "inserted vertex " << i << " at " << x << "," << y);
            EXPECT_LE(distanceToSegmentMm(v, a, b), k_on_mm);
            bool on_line = onLatticeLine(x, y);
            for (std::size_t const layer : layers) {
                on_line = on_line || onSplitDiagonal(map, layer, x, y);
            }
            EXPECT_TRUE(on_line) << "neither on a lattice line nor on a followed diagonal";
            if (r.shape == RegionShape::k_polygon) {
                EXPECT_NEAR(v.normal_x, a.normal_x, 1e-9);
                EXPECT_NEAR(v.normal_y, a.normal_y, 1e-9);
            }
        }
    }

    for (std::size_t i = 0; i < n; ++i) {
        BoundaryLoopVertex const& a = loop[i];
        BoundaryLoopVertex const& b = loop[i + 1];
        for (int step = 1; step < 10; ++step) {
            double const t = 0.1 * step;
            double const x =
                std::lerp(a.x_mm.numerical_value_in(mm), b.x_mm.numerical_value_in(mm), t);
            double const y =
                std::lerp(a.y_mm.numerical_value_in(mm), b.y_mm.numerical_value_in(mm), t);
            auto const [want_bottom, want_top] = expectedSpanMm(map, r, x, y);
            SCOPED_TRACE(testing::Message()
                         << "segment " << i << " t " << t << " at " << x << "," << y);
            EXPECT_NEAR(std::lerp(a.z_bottom_mm.numerical_value_in(mm),
                                  b.z_bottom_mm.numerical_value_in(mm), t),
                        want_bottom, k_seam_mm);
            EXPECT_NEAR(
                std::lerp(a.z_top_mm.numerical_value_in(mm), b.z_top_mm.numerical_value_in(mm), t),
                want_top, k_seam_mm);
        }
    }
}

TEST(RegionBoundaryLoopResample, LayerGapSpanIsExactAlongEverySegmentForEveryShape) {
    for (RegionShape const shape : k_all_shapes) {
        GameMap map = undulatingPair();
        Region const r = resampleRegion(&map, shape, RegionExtent::k_layer_gap);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_rs_arc_mm);
        SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape));
        ASSERT_FALSE(loop.empty());
        // The class needs the two followed layers to split some cell under the loop differently.
        bool differ = false;
        for (BoundaryLoopVertex const& v : loop) {
            double const x = v.x_mm.numerical_value_in(mm);
            double const y = v.y_mm.numerical_value_in(mm);
            differ = differ || split45At(map, 0, x, y) != split45At(map, 1, x, y);
        }
        ASSERT_TRUE(differ);
        EXPECT_GT(uniqueCount(loop), uniqueCount(regionBoundaryLoop(map, asZSpan(r), k_rs_arc_mm)));
        expectResampledLoop(map, r, loop);
    }
}

TEST(RegionBoundaryLoopResample, LayerOffsetSpanIsExactAlongEverySegmentForEveryShape) {
    for (RegionShape const shape : k_all_shapes) {
        GameMap map = undulatingPair();
        Region const r = resampleRegion(&map, shape, RegionExtent::k_layer_offset);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_rs_arc_mm);
        SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape));
        ASSERT_FALSE(loop.empty());
        EXPECT_GT(uniqueCount(loop), uniqueCount(regionBoundaryLoop(map, asZSpan(r), k_rs_arc_mm)));
        expectResampledLoop(map, r, loop);
    }
}

// A k_solid k_z_span loop holds exactly its base vertices, whatever the terrain under it.
TEST(RegionBoundaryLoopResample, ZSpanLoopIsTheBaseVerticesOnAnyTerrain) {
    for (RegionShape const shape : k_all_shapes) {
        GameMap hilly = undulatingPair();
        GameMap flat = flatPair();
        Region rh = resampleRegion(&hilly, shape, RegionExtent::k_z_span);
        Region rf = resampleRegion(&flat, shape, RegionExtent::k_z_span);
        rh.sign = RegionSign::k_solid;
        rf.sign = RegionSign::k_solid;
        std::vector<BoundaryLoopVertex> const lh = regionBoundaryLoop(hilly, rh, k_rs_arc_mm);
        std::vector<BoundaryLoopVertex> const lf = regionBoundaryLoop(flat, rf, k_rs_arc_mm);
        SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape));
        ASSERT_FALSE(lh.empty());
        ASSERT_EQ(lh.size(), lf.size());
        for (std::size_t i = 0; i < lh.size(); ++i) {
            EXPECT_EQ(lh[i].x_mm, lf[i].x_mm) << i;
            EXPECT_EQ(lh[i].y_mm, lf[i].y_mm) << i;
            EXPECT_EQ(lh[i].z_bottom_mm.numerical_value_in(mm), rh.z_min_mm) << i;
            EXPECT_EQ(lh[i].z_top_mm.numerical_value_in(mm), rh.z_max_mm) << i;
        }
        if (shape == RegionShape::k_circle) {
            EXPECT_EQ(uniqueCount(lh), circleBaseCount(rh.radius_mm, k_rs_arc_mm));
        }
        if (shape == RegionShape::k_polygon) {
            std::vector<RegionPoint> const pts = obliquePolygon();
            ASSERT_EQ(uniqueCount(lh), pts.size());
            for (std::size_t i = 0; i < pts.size(); ++i) {
                EXPECT_DOUBLE_EQ(lh[i].x_mm.numerical_value_in(mm), pts[i].x_mm) << i;
                EXPECT_DOUBLE_EQ(lh[i].y_mm.numerical_value_in(mm), pts[i].y_mm) << i;
            }
        }
    }
}

// A polygon wholly inside one terrain triangle of both followed layers crosses no lattice line and
// no diagonal, so its loop is its base vertices.
TEST(RegionBoundaryLoopResample, SegmentsInsideOneTerrainTriangleGainNoVertex) {
    GameMap map = undulatingPair();
    // In cell [0, 2000] x [0, 2000], at fractions u in [0.5, 0.7], v in [0.05, 0.2]: below both
    // the u == v and the u + v == 1 diagonals, so inside one triangle whichever way a layer splits.
    std::vector<RegionPoint> const pts = {{1000.0, 100.0}, {1400.0, 100.0}, {1200.0, 400.0}};
    for (RegionExtent const extent : {RegionExtent::k_layer_gap, RegionExtent::k_layer_offset}) {
        Region const r = polygonRegion(&map, pts, extent);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_rs_arc_mm);
        SCOPED_TRACE(testing::Message() << "extent " << static_cast<int>(extent));
        ASSERT_EQ(uniqueCount(loop), pts.size());
        expectResampledLoop(map, r, loop);
    }
}

// A segment running along lattice line x = 2000 from sample to sample gets a vertex at every grid
// sample on it and nothing else (no diagonal crosses a lattice line between samples).
TEST(RegionBoundaryLoopResample, SegmentAlongALatticeLineHasOneVertexPerSample) {
    GameMap map = undulatingPair();
    Region const r = polygonRegion(
        &map, {{-3300.0, -4700.0}, {2000.0, -4000.0}, {2000.0, 4000.0}, {-2700.0, 3500.0}},
        RegionExtent::k_layer_gap);
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_rs_arc_mm);
    ASSERT_FALSE(loop.empty());
    expectResampledLoop(map, r, loop);

    std::size_t const n = loop.size() - 1;
    std::size_t start = n;
    for (std::size_t i = 0; i < n; ++i) {
        if (std::abs(loop[i].x_mm.numerical_value_in(mm) - 2000.0) <= k_on_mm &&
            std::abs(loop[i].y_mm.numerical_value_in(mm) + 4000.0) <= k_on_mm) {
            start = i;
        }
    }
    ASSERT_LT(start, n);
    std::vector<double> ys;
    for (std::size_t step = 1; step < n; ++step) {
        BoundaryLoopVertex const& v = loop[(start + step) % n];
        if (std::abs(v.x_mm.numerical_value_in(mm) - 2000.0) > k_on_mm) break;
        ys.push_back(v.y_mm.numerical_value_in(mm));
    }
    // Samples -2000, 0 and 2000, then the base vertex at 4000.
    ASSERT_EQ(ys.size(), 4u);
    for (std::size_t k = 0; k < ys.size(); ++k) {
        EXPECT_NEAR(ys[k], -2000.0 + 2000.0 * static_cast<double>(k), k_on_mm) << k;
    }
}

// Loop vertices on a flat map are still inserted at lattice and diagonal crossings, and the span
// is the same everywhere.
TEST(RegionBoundaryLoopResample, FlatMapStillInsertsAndKeepsTheSpanConstant) {
    for (RegionShape const shape : k_all_shapes) {
        GameMap map = flatPair();
        Region const r = resampleRegion(&map, shape, RegionExtent::k_layer_gap);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_rs_arc_mm);
        SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape));
        ASSERT_FALSE(loop.empty());
        EXPECT_GT(uniqueCount(loop), uniqueCount(regionBoundaryLoop(map, asZSpan(r), k_rs_arc_mm)));
        expectResampledLoop(map, r, loop);
        for (BoundaryLoopVertex const& v : loop) {
            EXPECT_NEAR(v.z_bottom_mm.numerical_value_in(mm), 0.0, 1e-9);
            EXPECT_NEAR(v.z_top_mm.numerical_value_in(mm), 1000.0, 1e-9);
        }
    }
}

TEST(PointInRegionFootprintTest, MatchesCircleMembership) {
    GameMap const map = flatSlabWithShaft();
    Region const& r = map.regions[0];
    EXPECT_TRUE(pointInRegionFootprint(map, r, r.center_x_mm, r.center_y_mm));
    EXPECT_FALSE(pointInRegionFootprint(map, r, r.center_x_mm + r.radius_mm * 2.0, r.center_y_mm));
}

// -- pointInPlanShape / pointInOrOnPlanShape boundary rules
// -----------

GameMap rectanglePolygonMap() {
    GameMap map;
    map.region_points = {{.x_mm = 0.0, .y_mm = 0.0},
                         {.x_mm = 4000.0, .y_mm = 0.0},
                         {.x_mm = 4000.0, .y_mm = 2000.0},
                         {.x_mm = 0.0, .y_mm = 2000.0}};
    return map;
}

PlanShape rectanglePolygon() {
    PlanShape shape;
    shape.shape = RegionShape::k_polygon;
    shape.first_point = 0;
    shape.point_count = 4;
    return shape;
}

TEST(PlanShapeBoundary, CircleAndWallAreClosedInBothPredicates) {
    GameMap const map;
    PlanShape circle;
    circle.shape = RegionShape::k_circle;
    circle.radius_mm = 1000.0;
    PlanShape wall;
    wall.shape = RegionShape::k_wall;
    wall.bx_mm = 5000.0;
    wall.half_width_mm = 300.0;
    for (auto const pred : {&pointInPlanShape, &pointInOrOnPlanShape}) {
        EXPECT_TRUE(pred(map, circle, 1000.0, 0.0));
        EXPECT_FALSE(pred(map, circle, 1001.0, 0.0));
        EXPECT_TRUE(pred(map, wall, 2500.0, 300.0));
        EXPECT_FALSE(pred(map, wall, 2500.0, 301.0));
    }
}

TEST(PlanShapeBoundary, PolygonInteriorAndExteriorAgreeInBothPredicates) {
    GameMap const map = rectanglePolygonMap();
    PlanShape const poly = rectanglePolygon();
    for (auto const pred : {&pointInPlanShape, &pointInOrOnPlanShape}) {
        EXPECT_TRUE(pred(map, poly, 2000.0, 1000.0));
        EXPECT_FALSE(pred(map, poly, 4001.0, 1000.0));
        EXPECT_FALSE(pred(map, poly, 2000.0, 2001.0));
        EXPECT_FALSE(pred(map, poly, -1.0, 1000.0));
    }
}

TEST(PlanShapeBoundary, PointInOrOnIncludesEveryPolygonEdgeAndVertex) {
    GameMap const map = rectanglePolygonMap();
    PlanShape const poly = rectanglePolygon();
    EXPECT_TRUE(pointInOrOnPlanShape(map, poly, 0.0, 1000.0));     // west
    EXPECT_TRUE(pointInOrOnPlanShape(map, poly, 4000.0, 1000.0));  // east
    EXPECT_TRUE(pointInOrOnPlanShape(map, poly, 2000.0, 0.0));     // south
    EXPECT_TRUE(pointInOrOnPlanShape(map, poly, 2000.0, 2000.0));  // north
    for (RegionPoint const& v : map.region_points) {
        EXPECT_TRUE(pointInOrOnPlanShape(map, poly, v.x_mm, v.y_mm)) << v.x_mm << "," << v.y_mm;
    }
}

TEST(PlanShapeBoundary, PointInOrOnIsASupersetOfPointIn) {
    GameMap const map = rectanglePolygonMap();
    PlanShape const poly = rectanglePolygon();
    for (double x = -500.0; x <= 4500.0; x += 250.0) {
        for (double y = -500.0; y <= 2500.0; y += 250.0) {
            if (pointInPlanShape(map, poly, x, y)) {
                EXPECT_TRUE(pointInOrOnPlanShape(map, poly, x, y)) << x << "," << y;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// pointInSolidColumn agrees with solidIntervals membership.
// ---------------------------------------------------------------------------

bool insideIntervals(std::vector<SolidInterval> const& intervals, MilliMeterF64 z) {
    return std::ranges::any_of(intervals, [&](SolidInterval const& iv) {
        return (!iv.lower || iv.lower->height_mm <= z) && (!iv.upper || z <= iv.upper->height_mm);
    });
}

void expectColumnAgreement(GameMap const& map) {
    for (double x = -9000.0; x <= 9000.0; x += 1500.0) {
        for (double y = -9000.0; y <= 9000.0; y += 1700.0) {
            std::vector<SolidInterval> const intervals = solidIntervals(map, x * mm, y * mm);
            std::vector<MilliMeterF64> zs;
            for (double z = -2000.0; z <= 45'000.0; z += 250.0) zs.push_back(z * mm);
            for (SolidInterval const& iv : intervals) {
                for (std::optional<IntervalBound> const& b : {iv.lower, iv.upper}) {
                    if (!b) continue;
                    zs.push_back(b->height_mm);
                    zs.push_back(b->height_mm - 1.0 * mm);
                    zs.push_back(b->height_mm + 1.0 * mm);
                }
            }
            for (MilliMeterF64 const z : zs) {
                EXPECT_EQ(pointInSolidColumn(map, x * mm, y * mm, z), insideIntervals(intervals, z))
                    << "x " << x << " y " << y << " z " << z.numerical_value_in(mm);
            }
        }
    }
}

TEST(PointInSolidColumnTest, AgreesWithSolidIntervalsOnEveryFixtureBoundsInclusive) {
    for (GameMap const& map : {flatFloor(), flatSlabWithShaft(), thickSlabWithShaft(),
                               hillyGroundWithRoundShaft(), convergingGap(), halfHeightDivider(),
                               twoStackedGaps(), verticalSideCavern(), curvedFloorVerticalWall(),
                               curvedFloorHalfHeightDivider(), tiltedSlabWithSolidGapWall()}) {
        expectColumnAgreement(map);
    }
}

// ---------------------------------------------------------------------------
// Open voids: a k_void region with extent k_z_span or k_layer_offset is a
// wall only where rock of the column without it stands outside it at the
// body's height. Every fixture here is the flat floor at z = 0 with a void
// of half size 2 m centred on the origin; a body at x = 1.5 m inside it
// reaches the boundary point (2 m, 0) along +x.
// ---------------------------------------------------------------------------

constexpr double k_void_half_mm = 2000.0;

// Appends an open void of `shape` and `extent` whose footprint contains the
// disc x <= 2 m around the origin and whose boundary nearest (1500, 0) is
// (2000, 0). On the flat floor (layer 0 at z = 0) a k_layer_offset span reads
// as the same absolute heights as a k_z_span one. Returns its region id.
std::uint32_t addVoid(GameMap* map, RegionShape shape, RegionExtent extent, double z_min_mm,
                      double z_max_mm, RegionSign sign = RegionSign::k_void) {
    Region r;
    r.shape = shape;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = 0;
    r.z_min_mm = z_min_mm;
    r.z_max_mm = z_max_mm;
    switch (shape) {
        case RegionShape::k_circle:
            r.radius_mm = k_void_half_mm;
            break;
        case RegionShape::k_wall:
            r.ax_mm = 0.0;
            r.ay_mm = -1500.0;
            r.bx_mm = 0.0;
            r.by_mm = 1500.0;
            r.half_width_mm = k_void_half_mm;
            break;
        case RegionShape::k_polygon:
            r.first_point = static_cast<std::uint32_t>(map->region_points.size());
            r.point_count = 4;
            map->region_points.push_back({-k_void_half_mm, -k_void_half_mm});
            map->region_points.push_back({k_void_half_mm, -k_void_half_mm});
            map->region_points.push_back({k_void_half_mm, k_void_half_mm});
            map->region_points.push_back({-k_void_half_mm, k_void_half_mm});
            break;
    }
    map->regions.push_back(r);
    return static_cast<std::uint32_t>(map->regions.size() - 1);
}

// Appends an axis-aligned rectangle region (k_z_span) over [x0, x1] x [y0, y1].
std::uint32_t addBox(GameMap* map, RegionSign sign, double x0, double y0, double x1, double y1,
                     double z_min_mm, double z_max_mm) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = z_min_mm;
    r.z_max_mm = z_max_mm;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = 4;
    map->region_points.push_back({x0, y0});
    map->region_points.push_back({x1, y0});
    map->region_points.push_back({x1, y1});
    map->region_points.push_back({x0, y1});
    map->regions.push_back(r);
    return static_cast<std::uint32_t>(map->regions.size() - 1);
}

FootprintCylinder cylinderAt(double x, double y, double radius, double z_bottom, double z_top) {
    FootprintCylinder c;
    c.x_mm = x * mm;
    c.y_mm = y * mm;
    c.radius_mm = radius * mm;
    c.z_bottom_mm = z_bottom * mm;
    c.z_top_mm = z_top * mm;
    return c;
}

std::vector<BoundaryContact> contactsOf(GameMap const& map, FootprintCylinder const& cyl,
                                        std::uint32_t region_id) {
    std::vector<BoundaryContact> out;
    for (BoundaryContact const& c : nearestBoundaries(map, cyl)) {
        if (c.face == FaceId{FaceOrigin::k_region, region_id}) out.push_back(c);
    }
    return out;
}

struct OpenVoidCase {
    RegionShape shape;
    RegionExtent extent;
};

std::vector<OpenVoidCase> openVoidCases() {
    std::vector<OpenVoidCase> out;
    for (RegionExtent const e : {RegionExtent::k_z_span, RegionExtent::k_layer_offset}) {
        for (RegionShape const s :
             {RegionShape::k_circle, RegionShape::k_wall, RegionShape::k_polygon}) {
            out.push_back({s, e});
        }
    }
    return out;
}

std::string label(OpenVoidCase const& c) {
    return "shape " + std::to_string(static_cast<int>(c.shape)) + " extent " +
           std::to_string(static_cast<int>(c.extent));
}

// A pit 1 m deep whose void reaches far above the floor, of the given case.
GameMap pitMap(OpenVoidCase const& c, std::uint32_t* id) {
    GameMap map = flatFloorMapForPolygon();
    *id = addVoid(&map, c.shape, c.extent, -1000.0, 20000.0);
    buildRegionIndex(&map);
    return map;
}

TEST(OpenVoidNearest, AxisOutsideTheFootprintGetsNoContactAtAnyHeight) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        // Axis 300 mm outside the boundary, the disc reaching 100 mm into the footprint.
        for (auto const [zb, zt] :
             {std::pair{-900.0, 800.0}, std::pair{500.0, 2300.0}, std::pair{-5000.0, 30000.0}}) {
            EXPECT_TRUE(contactsOf(map, cylinderAt(2300.0, 0.0, 400.0, zb, zt), id).empty())
                << label(c) << " z " << zb << ".." << zt;
        }
    }
}

TEST(OpenVoidNearest, AxisInsideWithRockOutsideAtItsHeightGetsAShaftLikeContact) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        FootprintCylinder const cyl = cylinderAt(1500.0, 0.0, 400.0, -900.0, 800.0);
        std::vector<BoundaryContact> const hits = contactsOf(map, cyl, id);
        ASSERT_EQ(hits.size(), 1u) << label(c);
        // The axis is on the open side, clear of the wall; the normal points from the rock
        // toward the body, i.e. inward, as for a shaft.
        EXPECT_LT(hits[0].signed_distance_mm.numerical_value_in(mm), 0.0) << label(c);
        double const toward_axis_x =
            cyl.x_mm.numerical_value_in(mm) - hits[0].point_x_mm.numerical_value_in(mm);
        double const toward_axis_y =
            cyl.y_mm.numerical_value_in(mm) - hits[0].point_y_mm.numerical_value_in(mm);
        EXPECT_GT(hits[0].normal_x * toward_axis_x + hits[0].normal_y * toward_axis_y, 0.0)
            << label(c);
        EXPECT_NEAR(std::hypot(hits[0].normal_x, hits[0].normal_y), 1.0, 1e-9) << label(c);
    }
}

TEST(OpenVoidNearest, AxisInsideEntirelyAboveTheRockOutsideGetsNoContact) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        EXPECT_TRUE(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, 500.0, 2300.0), id).empty())
            << label(c);
    }
}

// The floor outside stands to z = 0: its top 1 mm above the cylinder's bottom does not hold the
// body, 3 mm above does.
TEST(OpenVoidNearest, RockOneMillimetreAboveTheFeetIsNoWallThreeMillimetresIs) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        EXPECT_TRUE(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, -1.0, 1800.0), id).empty())
            << label(c);
        EXPECT_EQ(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, -3.0, 1800.0), id).size(), 1u)
            << label(c);
    }
}

// The void removes nothing (span from the floor top up); the only rock outside at the body's
// height is a k_solid block listed after the void, whose edge overlaps the void's boundary.
TEST(OpenVoidNearest, RockFromALaterSolidRegionOutsideMakesTheBoundaryAWall) {
    GameMap map = flatFloorMapForPolygon();
    std::uint32_t const id =
        addVoid(&map, RegionShape::k_polygon, RegionExtent::k_z_span, 0.0, 20000.0);
    buildRegionIndex(&map);
    FootprintCylinder const cyl = cylinderAt(1500.0, 0.0, 400.0, 10.0, 1800.0);
    EXPECT_TRUE(contactsOf(map, cyl, id).empty());

    addBox(&map, RegionSign::k_solid, 1990.0, -3000.0, 3000.0, 3000.0, 0.0, 3000.0);
    buildRegionIndex(&map);
    EXPECT_EQ(contactsOf(map, cyl, id).size(), 1u);
}

// The floor beside the pit is carved away by a second, deeper void (listed before or after the
// tested one): the column without the tested void has no rock at the body's height there.
TEST(OpenVoidNearest, RockRemovedOutsideByAnotherVoidIsNoWall) {
    for (bool const other_first : {false, true}) {
        GameMap map = flatFloorMapForPolygon();
        std::uint32_t id = 0;
        if (other_first) {
            addBox(&map, RegionSign::k_void, 1990.0, -3000.0, 3000.0, 3000.0, -2000.0, 20000.0);
            id = addVoid(&map, RegionShape::k_polygon, RegionExtent::k_z_span, -1000.0, 20000.0);
        } else {
            id = addVoid(&map, RegionShape::k_polygon, RegionExtent::k_z_span, -1000.0, 20000.0);
            addBox(&map, RegionSign::k_void, 1990.0, -3000.0, 3000.0, 3000.0, -2000.0, 20000.0);
        }
        buildRegionIndex(&map);
        EXPECT_TRUE(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, -900.0, 800.0), id).empty())
            << "other first " << other_first;
    }
}

TEST(OpenVoidSweep, LeavingThroughRockAtItsHeightIsHit) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        BoundarySweep const s = sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, -900.0, 800.0),
                                                3000.0 * mm, 0.0 * mm);
        EXPECT_TRUE(s.hit) << label(c);
        EXPECT_GT(s.travel, 0.0) << label(c);
        EXPECT_LT(s.travel, 1.0) << label(c);
    }
}

TEST(OpenVoidSweep, LeavingAboveTheRockOutsideIsNotHit) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        EXPECT_FALSE(sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, 500.0, 2300.0),
                                     3000.0 * mm, 0.0 * mm)
                         .hit)
            << label(c);
    }
}

TEST(OpenVoidSweep, RockOneMillimetreAboveTheFeetIsNoWallThreeMillimetresIs) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        EXPECT_FALSE(sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, -1.0, 1800.0), 3000.0 * mm,
                                     0.0 * mm)
                         .hit)
            << label(c);
        EXPECT_TRUE(sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, -3.0, 1800.0), 3000.0 * mm,
                                    0.0 * mm)
                        .hit)
            << label(c);
    }
}

TEST(OpenVoidSweep, StartingOutsideIsNeverHit) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        for (auto const [zb, zt] : {std::pair{-900.0, 800.0}, std::pair{500.0, 2300.0}}) {
            EXPECT_FALSE(
                sweepBoundaries(map, cylinderAt(3000.0, 0.0, 400.0, zb, zt), 1000.0 * mm, 0.0 * mm)
                    .hit)
                << label(c) << " z " << zb << ".." << zt;
        }
    }
}

// A sweep running along the +y side toward it: the floor beside that side is carved away by a
// deeper void except near the sweep's end, where rock stands outside at the body's height.
TEST(OpenVoidSweep, AlongABoundaryWithRockOnlyNearTheEndIsHit) {
    for (double const carve_to_x : {1000.0, 3000.0}) {
        GameMap map = flatFloorMapForPolygon();
        addVoid(&map, RegionShape::k_polygon, RegionExtent::k_z_span, -1000.0, 20000.0);
        addBox(&map, RegionSign::k_void, -3000.0, 1990.0, carve_to_x, 3000.0, -2000.0, 20000.0);
        buildRegionIndex(&map);
        BoundarySweep const s = sweepBoundaries(
            map, cylinderAt(-1000.0, 1500.0, 400.0, -900.0, 800.0), 1500.0 * mm, 1700.0 * mm);
        // carve_to_x 3000: no rock anywhere along that side, so the sweep leaves freely.
        EXPECT_EQ(s.hit, carve_to_x < 2000.0) << "carved to x " << carve_to_x;
    }
}

// The pit's rock face outside is [-1000, 0] (the floor within the void's span). A zero-height
// cylinder at z is held exactly when -1000 <= z < 0.
TEST(OpenVoidNearest, ZeroHeightCylinderIsHeldExactlyWithinTheFaceHalfOpen) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        for (auto const [z, held] : {std::pair{-1000.0, true}, std::pair{-500.0, true},
                                     std::pair{0.0, false}, std::pair{500.0, false}}) {
            EXPECT_EQ(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, z, z), id).size(),
                      held ? 1u : 0u)
                << label(c) << " z " << z;
        }
    }
}

TEST(OpenVoidSweep, ZeroHeightCylinderIsHitExactlyWithinTheFaceHalfOpen) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        for (auto const [z, held] : {std::pair{-1000.0, true}, std::pair{-500.0, true},
                                     std::pair{0.0, false}, std::pair{500.0, false}}) {
            EXPECT_EQ(
                sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, z, z), 3000.0 * mm, 0.0 * mm)
                    .hit,
                held)
                << label(c) << " z " << z;
        }
    }
}

// A 1 mm tall cylinder: held by the face [-1000, 0] only when its top is below the face top; not
// when straddling the face top or wholly above it.
TEST(OpenVoidNearest, CylinderShorterThanTwoMillimetresIsHeldBelowTheFaceTopOnly) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        EXPECT_EQ(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, -1.5, -0.5), id).size(), 1u)
            << label(c);
        EXPECT_TRUE(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, 0.5, 1.5), id).empty())
            << label(c);
        // Straddling the face top (bottom below it, top above it): not held.
        EXPECT_TRUE(contactsOf(map, cylinderAt(1500.0, 0.0, 400.0, -0.5, 0.5), id).empty())
            << label(c);
        EXPECT_FALSE(
            sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, -0.5, 0.5), 3000.0 * mm, 0.0 * mm)
                .hit)
            << label(c);
        EXPECT_TRUE(
            sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, -1.5, -0.5), 3000.0 * mm, 0.0 * mm)
                .hit)
            << label(c);
        EXPECT_FALSE(
            sweepBoundaries(map, cylinderAt(1000.0, 0.0, 400.0, 0.5, 1.5), 3000.0 * mm, 0.0 * mm)
                .hit)
            << label(c);
    }
}

// Once in play (rock near the end), the sweep stops at its first crossing of the boundary even
// though no rock stands outside there: the disc (radius 400) reaches y = 2000 when its centre
// reaches y = 1600, half way along a sweep from y 1500 to 1700, at x = 250 in the carved part.
TEST(OpenVoidSweep, InPlayItStopsAtTheFirstCrossingWithoutRockThere) {
    GameMap map = flatFloorMapForPolygon();
    addVoid(&map, RegionShape::k_polygon, RegionExtent::k_z_span, -1000.0, 20000.0);
    addBox(&map, RegionSign::k_void, -3000.0, 1990.0, 1000.0, 3000.0, -2000.0, 20000.0);
    buildRegionIndex(&map);
    BoundarySweep const s = sweepBoundaries(map, cylinderAt(-1000.0, 1500.0, 400.0, -900.0, 800.0),
                                            1500.0 * mm, 1700.0 * mm);
    ASSERT_TRUE(s.hit);
    EXPECT_NEAR(s.travel, 0.5, 1e-6);
}

// Unchanged classes: k_solid regions of either extent still block a body arriving from outside
// in open air, and a k_layer_gap shaft still holds a body inside it.
TEST(OpenVoidUnchanged, SolidZSpanAndLayerOffsetRegionsStillBlockInOpenAir) {
    for (RegionExtent const e : {RegionExtent::k_z_span, RegionExtent::k_layer_offset}) {
        GameMap map = flatFloorMapForPolygon();
        std::uint32_t const id =
            addVoid(&map, RegionShape::k_polygon, e, 0.0, 3000.0, RegionSign::k_solid);
        buildRegionIndex(&map);
        FootprintCylinder const cyl = cylinderAt(2300.0, 0.0, 400.0, 500.0, 2300.0);
        std::vector<BoundaryContact> const hits = contactsOf(map, cyl, id);
        ASSERT_EQ(hits.size(), 1u) << static_cast<int>(e);
        EXPECT_GT(hits[0].normal_x, 0.0) << static_cast<int>(e);  // outward, toward the body
        EXPECT_TRUE(sweepBoundaries(map, cylinderAt(3500.0, 0.0, 400.0, 500.0, 2300.0), 1000.0 * mm,
                                    0.0 * mm)
                        .hit)
            << static_cast<int>(e);
    }
}

TEST(OpenVoidUnchanged, LayerGapShaftStillHoldsABodyInsideIt) {
    GameMap const map = flatSlabWithShaft();  // shaft radius 3 m through the slab [3, 4] m
    FootprintCylinder const cyl = cylinderAt(2500.0, 0.0, 600.0, 3200.0, 3800.0);
    std::vector<BoundaryContact> const hits = nearestBoundaries(map, cyl);
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_LT(hits[0].normal_x, 0.0);  // inward, toward the shaft's axis
    EXPECT_TRUE(
        sweepBoundaries(map, cylinderAt(1500.0, 0.0, 600.0, 3200.0, 3800.0), 3000.0 * mm, 0.0 * mm)
            .hit);
}

// ---------------------------------------------------------------------------
// sweepBoundaries names the region it met and leaves out the `skipped` ones.
// ---------------------------------------------------------------------------

// Two solid walls across the +x sweep; the far one has the lower id.
struct TwoWalls {
    GameMap map = flatFloorMapForPolygon();
    std::uint32_t far_id = 0;
    std::uint32_t near_id = 0;
    TwoWalls() {
        far_id = addBox(&map, RegionSign::k_solid, 1500.0, -3000.0, 1700.0, 3000.0, 0.0, 3000.0);
        near_id = addBox(&map, RegionSign::k_solid, 0.0, -3000.0, 200.0, 3000.0, 0.0, 3000.0);
        buildRegionIndex(&map);
    }
    [[nodiscard]] BoundarySweep sweepFrom(double x_mm,
                                          std::vector<std::uint32_t> const& skipped) const {
        return sweepBoundaries(map, cylinderAt(x_mm, 0.0, 100.0, 500.0, 700.0), 2500.0 * mm,
                               0.0 * mm, skipped);
    }
};

TEST(BoundarySweepRegion, NamesTheWallMetFirst) {
    TwoWalls const walls;
    BoundarySweep const s = walls.sweepFrom(-1500.0, {});
    ASSERT_TRUE(s.hit);
    EXPECT_EQ(s.region, walls.near_id);
}

TEST(BoundarySweepRegion, SkippingTheFirstWallGivesTheNextAndSkippingBothGivesNone) {
    TwoWalls const walls;
    BoundarySweep const first = walls.sweepFrom(-1500.0, {});
    BoundarySweep const second = walls.sweepFrom(-1500.0, {first.region});
    ASSERT_TRUE(second.hit);
    EXPECT_EQ(second.region, walls.far_id);
    EXPECT_GT(second.travel, first.travel);
    EXPECT_FALSE(walls.sweepFrom(-1500.0, {first.region, second.region}).hit);
}

TEST(BoundarySweepRegion, SkippingAWallNotMetFirstChangesNothing) {
    TwoWalls const walls;
    BoundarySweep const all = walls.sweepFrom(-1500.0, {});
    BoundarySweep const without_far = walls.sweepFrom(-1500.0, {walls.far_id});
    ASSERT_TRUE(without_far.hit);
    EXPECT_EQ(without_far.region, all.region);
    EXPECT_EQ(without_far.travel, all.travel);
}

TEST(BoundarySweepRegion, AWallTouchedAtTheStartHidesTheNextOnlyUntilItIsSkipped) {
    TwoWalls const walls;
    BoundarySweep const touched = walls.sweepFrom(250.0, {});  // 50 mm off the near wall's far side
    ASSERT_TRUE(touched.hit);
    EXPECT_EQ(touched.travel, 0.0);
    EXPECT_EQ(touched.region, walls.near_id);
    BoundarySweep const next = walls.sweepFrom(250.0, {walls.near_id});
    ASSERT_TRUE(next.hit);
    EXPECT_GT(next.travel, 0.0);
    EXPECT_EQ(next.region, walls.far_id);
}

TEST(BoundarySweepRegion, ATieGoesToTheLowestId) {
    GameMap map = flatFloorMapForPolygon();
    std::uint32_t const low =
        addBox(&map, RegionSign::k_solid, 0.0, -3000.0, 200.0, 3000.0, 0.0, 3000.0);
    std::uint32_t const high =
        addBox(&map, RegionSign::k_solid, 0.0, -3000.0, 200.0, 3000.0, 0.0, 3000.0);
    buildRegionIndex(&map);
    ASSERT_LT(low, high);
    FootprintCylinder const start = cylinderAt(-1500.0, 0.0, 100.0, 500.0, 700.0);
    BoundarySweep const s = sweepBoundaries(map, start, 2500.0 * mm, 0.0 * mm);
    ASSERT_TRUE(s.hit);
    EXPECT_EQ(s.region, low);
    std::vector<std::uint32_t> const skipped{low};
    BoundarySweep const other = sweepBoundaries(map, start, 2500.0 * mm, 0.0 * mm, skipped);
    ASSERT_TRUE(other.hit);
    EXPECT_EQ(other.region, high);
    EXPECT_EQ(other.travel, s.travel);
}

TEST(BoundarySweepRegion, AnEmptySkippedListIsTheSameAsNone) {
    for (OpenVoidCase const& c : openVoidCases()) {
        std::uint32_t id = 0;
        GameMap const map = pitMap(c, &id);
        FootprintCylinder const start = cylinderAt(1000.0, 0.0, 400.0, -900.0, 800.0);
        BoundarySweep const without = sweepBoundaries(map, start, 3000.0 * mm, 0.0 * mm);
        BoundarySweep const with_empty =
            sweepBoundaries(map, start, 3000.0 * mm, 0.0 * mm, std::vector<std::uint32_t>{});
        ASSERT_TRUE(without.hit) << label(c);
        EXPECT_EQ(without.region, id) << label(c);
        EXPECT_EQ(with_empty.hit, without.hit) << label(c);
        EXPECT_EQ(with_empty.travel, without.travel) << label(c);
        EXPECT_EQ(with_empty.region, without.region) << label(c);
    }
}

// ---------------------------------------------------------------------------
// nearestBoundariesWithin: the contacts of nearestBoundaries within a reach.
// ---------------------------------------------------------------------------

MilliMeterF64 const k_no_limit = std::numeric_limits<double>::infinity() * mm;

MilliMeterF64 boundaryDistance(BoundaryContact const& c) {
    return c.signed_distance_mm < 0.0 * mm ? -c.signed_distance_mm : c.signed_distance_mm;
}

void expectSameContacts(std::vector<BoundaryContact> const& a,
                        std::vector<BoundaryContact> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].face, b[i].face) << i;
        EXPECT_EQ(a[i].point_x_mm, b[i].point_x_mm) << i;
        EXPECT_EQ(a[i].point_y_mm, b[i].point_y_mm) << i;
        EXPECT_EQ(a[i].z_bottom_mm, b[i].z_bottom_mm) << i;
        EXPECT_EQ(a[i].z_top_mm, b[i].z_top_mm) << i;
        EXPECT_EQ(a[i].signed_distance_mm, b[i].signed_distance_mm) << i;
        EXPECT_EQ(a[i].normal_x, b[i].normal_x) << i;
        EXPECT_EQ(a[i].normal_y, b[i].normal_y) << i;
    }
}

std::vector<BoundaryContact> withinReach(std::vector<BoundaryContact> const& all,
                                         MilliMeterF64 reach) {
    std::vector<BoundaryContact> out;
    std::ranges::copy_if(all, std::back_inserter(out), [reach](BoundaryContact const& c) {
        return boundaryDistance(c) <= reach;
    });
    return out;
}

// One region of half size 2 m around the origin on the flat floor, rock outside or inside it at the
// height of `reachCylinderAt`.
GameMap oneRegionMap(OpenVoidCase const& c, RegionSign sign) {
    GameMap map = flatFloorMapForPolygon();
    addVoid(&map, c.shape, c.extent, -1000.0, 3000.0, sign);
    buildRegionIndex(&map);
    return map;
}
FootprintCylinder reachCylinderAt(double x) { return cylinderAt(x, 0.0, 600.0, -900.0, 800.0); }

TEST(BoundariesWithinReach, AContactIsKeptFromItsOwnDistanceOnForEveryShapeSignAndSide) {
    for (OpenVoidCase const& c : openVoidCases()) {
        for (auto const [sign, x] :
             {std::pair{RegionSign::k_solid, 1500.0}, std::pair{RegionSign::k_solid, 2300.0},
              std::pair{RegionSign::k_void, 1500.0}}) {
            SCOPED_TRACE(testing::Message()
                         << label(c) << " sign " << static_cast<int>(sign) << " x " << x);
            GameMap const map = oneRegionMap(c, sign);
            FootprintCylinder const cyl = reachCylinderAt(x);
            std::vector<BoundaryContact> const all = nearestBoundaries(map, cyl);
            ASSERT_EQ(all.size(), 1u);
            double const d = boundaryDistance(all[0]).numerical_value_in(mm);
            ASSERT_GT(d, 1.0);
            for (double const below : {0.0, 0.5 * d, d - 1e-3, std::nextafter(d, 0.0)}) {
                EXPECT_TRUE(nearestBoundariesWithin(map, cyl, below * mm).empty()) << below;
            }
            for (double const reach : {d, std::nextafter(d, 2.0 * d), d + 1e-3, 100.0 * d}) {
                expectSameContacts(nearestBoundariesWithin(map, cyl, reach * mm), all);
            }
            expectSameContacts(nearestBoundariesWithin(map, cyl, k_no_limit), all);
        }
    }
}

TEST(BoundariesWithinReach, AVoidGivesACylinderOutsideItNothingAtAnyReach) {
    for (OpenVoidCase const& c : openVoidCases()) {
        GameMap const map = oneRegionMap(c, RegionSign::k_void);
        for (MilliMeterF64 const reach : {0.0 * mm, 300.0 * mm, 5000.0 * mm, k_no_limit}) {
            EXPECT_TRUE(nearestBoundariesWithin(map, reachCylinderAt(2300.0), reach).empty())
                << label(c);
        }
    }
}

TEST(BoundariesWithinReach, ReachZeroKeepsABoundaryTheAxisStandsOn) {
    for (OpenVoidCase const& c : openVoidCases()) {
        GameMap const map = oneRegionMap(c, RegionSign::k_solid);
        FootprintCylinder const cyl = reachCylinderAt(k_void_half_mm);
        std::vector<BoundaryContact> const all = nearestBoundaries(map, cyl);
        ASSERT_EQ(all.size(), 1u) << label(c);
        ASSERT_EQ(boundaryDistance(all[0]), 0.0 * mm) << label(c);
        expectSameContacts(nearestBoundariesWithin(map, cyl, 0.0 * mm), all);
    }
}

// A closed wavy loop of `count` short edges around (cx, cy), counter-clockwise unless `clockwise`.
constexpr std::uint32_t k_many_edges = 360;
std::uint32_t addWavyPolygon(GameMap* map, RegionSign sign, double cx, double cy, bool clockwise) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = -1000.0;
    r.z_max_mm = 3000.0;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = k_many_edges;
    for (std::uint32_t i = 0; i < k_many_edges; ++i) {
        double const turn = 2.0 * std::numbers::pi * i / k_many_edges;
        double const angle = clockwise ? -turn : turn;
        double const radius = 2400.0 + 500.0 * std::sin(7.0 * angle);
        map->region_points.push_back(
            {.x_mm = cx + radius * std::cos(angle), .y_mm = cy + radius * std::sin(angle)});
    }
    map->regions.push_back(r);
    return static_cast<std::uint32_t>(map->regions.size() - 1);
}

// Two solid many-edged polygons (one of each winding), a many-edged pit, a solid circle and a solid
// wall, some overlapping.
GameMap manyEdgedMap() {
    GameMap map = flatFloorMapForPolygon();
    addWavyPolygon(&map, RegionSign::k_solid, -3500.0, -3500.0, false);
    addWavyPolygon(&map, RegionSign::k_solid, 3500.0, 3500.0, true);
    addWavyPolygon(&map, RegionSign::k_void, 3500.0, -3500.0, false);
    Region circle;
    circle.shape = RegionShape::k_circle;
    circle.sign = RegionSign::k_solid;
    circle.extent = RegionExtent::k_z_span;
    circle.z_min_mm = 0.0;
    circle.z_max_mm = 1500.0;
    circle.center_x_mm = -4000.0;
    circle.center_y_mm = 4000.0;
    circle.radius_mm = 1800.0;
    map.regions.push_back(circle);
    Region wall = circle;
    wall.shape = RegionShape::k_wall;
    wall.ax_mm = -6000.0;
    wall.ay_mm = 500.0;
    wall.bx_mm = 6000.0;
    wall.by_mm = -500.0;
    wall.half_width_mm = 200.0;
    map.regions.push_back(wall);
    buildRegionIndex(&map);
    return map;
}

// The distance from (x, y) to `region`'s boundary curve, over every edge of a polygon.
double curveDistanceMm(GameMap const& map, Region const& region, double x, double y) {
    double nx = 0.0;
    double ny = 0.0;
    switch (region.shape) {
        case RegionShape::k_circle:
            return std::abs(std::hypot(x - region.center_x_mm, y - region.center_y_mm) -
                            region.radius_mm);
        case RegionShape::k_wall:
            return std::abs(distancePointToSegment(x, y, region.ax_mm, region.ay_mm, region.bx_mm,
                                                   region.by_mm, &nx, &ny) -
                            region.half_width_mm);
        case RegionShape::k_polygon:
            break;
    }
    double best = std::numeric_limits<double>::infinity();
    for (std::uint32_t i = 0; i < region.point_count; ++i) {
        RegionPoint const& a = map.region_points[region.first_point + i];
        RegionPoint const& b = map.region_points[region.first_point + (i + 1) % region.point_count];
        best =
            std::min(best, distancePointToSegment(x, y, a.x_mm, a.y_mm, b.x_mm, b.y_mm, &nx, &ny));
    }
    return best;
}

FootprintCylinder randomCylinder(std::mt19937* rng) {
    std::uniform_real_distribution<double> plan(-7000.0, 7000.0);
    std::uniform_real_distribution<double> radius(100.0, 1500.0);
    std::uniform_real_distribution<double> bottom(-1500.0, 3500.0);
    double const x = plan(*rng);
    double const y = plan(*rng);
    double const r = radius(*rng);
    double const z = bottom(*rng);
    return cylinderAt(x, y, r, z, z + 1800.0);
}

TEST(BoundariesWithinReach, SeededQueriesEqualTheFilteredContactsOnManyEdgedPolygons) {
    GameMap const map = manyEdgedMap();
    std::mt19937 rng(0x1EA57);
    std::uniform_real_distribution<double> dist_reach(0.0, 2500.0);
    std::vector<std::size_t> kept(map.regions.size());
    std::vector<std::size_t> dropped(map.regions.size());
    for (int i = 0; i < 3000; ++i) {
        FootprintCylinder const cyl = randomCylinder(&rng);
        std::vector<BoundaryContact> const all = nearestBoundaries(map, cyl);
        std::vector<MilliMeterF64> reaches{0.0 * mm, cyl.radius_mm, dist_reach(rng) * mm,
                                           k_no_limit};
        for (BoundaryContact const& c : all) reaches.push_back(boundaryDistance(c));
        for (MilliMeterF64 const reach : reaches) {
            SCOPED_TRACE(testing::Message() << "query " << i << " reach " << reach);
            expectSameContacts(nearestBoundariesWithin(map, cyl, reach), withinReach(all, reach));
        }
        for (BoundaryContact const& c : all) {
            ++(boundaryDistance(c) <= reaches[2] ? kept : dropped)[c.face.index];
        }
    }
    for (std::size_t r = 0; r < map.regions.size(); ++r) {
        EXPECT_GT(kept[r], 0u) << "region " << r;
        EXPECT_GT(dropped[r], 0u) << "region " << r;
    }
}

// The reported boundary point is the nearest of the whole curve, whichever edge carries it, and a
// solid region whose curve and span the cylinder reaches is never left out.
TEST(VolumeSampleBoundary, SeededContactsLieAtTheCurvesDistanceOnManyEdgedPolygons) {
    GameMap const map = manyEdgedMap();
    std::mt19937 rng(0xED6E);
    for (int i = 0; i < 2000; ++i) {
        SCOPED_TRACE(testing::Message() << "query " << i);
        FootprintCylinder const cyl = randomCylinder(&rng);
        double const x = cyl.x_mm.numerical_value_in(mm);
        double const y = cyl.y_mm.numerical_value_in(mm);
        std::vector<bool> found(map.regions.size());
        for (BoundaryContact const& c : nearestBoundaries(map, cyl)) {
            found[c.face.index] = true;
            Region const& region = map.regions[c.face.index];
            double const want = curveDistanceMm(map, region, x, y);
            EXPECT_NEAR(boundaryDistance(c).numerical_value_in(mm), want, 1e-6);
            EXPECT_NEAR(std::hypot(c.point_x_mm.numerical_value_in(mm) - x,
                                   c.point_y_mm.numerical_value_in(mm) - y),
                        want, 1e-6);
            if (want > 1e-3) {
                bool const on_solid_side = pointInRegionFootprint(map, region, x, y) ==
                                           (region.sign == RegionSign::k_solid);
                EXPECT_EQ(c.signed_distance_mm > 0.0 * mm, on_solid_side);
            }
        }
        for (std::size_t r = 0; r < map.regions.size(); ++r) {
            Region const& region = map.regions[r];
            if (region.sign != RegionSign::k_solid) continue;
            bool const reached =
                curveDistanceMm(map, region, x, y) < cyl.radius_mm.numerical_value_in(mm) &&
                region.z_min_mm * mm < cyl.z_top_mm && region.z_max_mm * mm > cyl.z_bottom_mm;
            if (reached) EXPECT_TRUE(found[r]) << "region " << r;
        }
    }
}

// ---------------------------------------------------------------------------
// sweepBoundaries: what is touched at the start, out of the span or far away.
// ---------------------------------------------------------------------------

constexpr double k_out_of_span_low_mm = 5000.0;  // above every sweeping cylinder below
constexpr double k_out_of_span_high_mm = 6000.0;

BoundarySweep sweepAlongX(GameMap const& map, double x0, double x1) {
    return sweepBoundaries(map, cylinderAt(x0, 0.0, 200.0, 500.0, 700.0), x1 * mm, 0.0 * mm);
}

TEST(BoundarySweepStart, OfTwoRegionsTouchedAtTheStartTheLowerIdIsNamed) {
    for (bool const right_first : {false, true}) {
        GameMap map = flatFloorMapForPolygon();
        // Listed first, but out of the disc's reach.
        addBox(&map, RegionSign::k_solid, 3000.0, -3000.0, 3200.0, 3000.0, 0.0, 3000.0);
        auto const right = [&map] {
            return addBox(&map, RegionSign::k_solid, 50.0, -3000.0, 1000.0, 3000.0, 0.0, 3000.0);
        };
        auto const left = [&map] {
            return addBox(&map, RegionSign::k_solid, -1000.0, -3000.0, -150.0, 3000.0, 0.0, 3000.0);
        };
        std::uint32_t const low = right_first ? right() : left();
        std::uint32_t const high = right_first ? left() : right();
        ASSERT_LT(low, high);
        buildRegionIndex(&map);
        for (double const to : {2500.0, -2500.0}) {
            BoundarySweep const s = sweepAlongX(map, 0.0, to);
            ASSERT_TRUE(s.hit) << right_first << " to " << to;
            EXPECT_EQ(s.travel, 0.0) << right_first << " to " << to;
            EXPECT_EQ(s.region, low) << right_first << " to " << to;
        }
    }
}

TEST(BoundarySweepStart, ATouchedOrCrossedRegionOutOfTheSpanDoesNotHideOneFartherAlong) {
    for (bool const high_up_first : {false, true}) {
        for (double const high_up_x : {100.0, 800.0}) {  // touched at the start, crossed on the way
            GameMap map = flatFloorMapForPolygon();
            auto const high_up = [&map, high_up_x] {
                addBox(&map, RegionSign::k_solid, high_up_x, -3000.0, high_up_x + 200.0, 3000.0,
                       k_out_of_span_low_mm, k_out_of_span_high_mm);
            };
            if (high_up_first) high_up();
            std::uint32_t const far_id =
                addBox(&map, RegionSign::k_solid, 2000.0, -3000.0, 2200.0, 3000.0, 0.0, 3000.0);
            if (!high_up_first) high_up();
            buildRegionIndex(&map);
            BoundarySweep const s = sweepAlongX(map, 0.0, 3000.0);
            ASSERT_TRUE(s.hit) << high_up_first << " " << high_up_x;
            EXPECT_EQ(s.region, far_id) << high_up_first << " " << high_up_x;
            // The disc of radius 200 reaches x = 2000 after 1800 of 3000 mm.
            EXPECT_NEAR(s.travel, 0.6, 1e-9) << high_up_first << " " << high_up_x;
        }
    }
}

// A 12 m long bar whose far side and ends are cut into many edges and whose near side (x = 0) is
// one edge, its loop starting `first` points later.
GameMap longBarMap(std::size_t first, std::size_t* count) {
    std::vector<RegionPoint> loop{{0.0, 6000.0}, {0.0, -6000.0}};
    for (double x = 500.0; x < 3000.0; x += 500.0) loop.push_back({x, -6000.0});
    for (double y = -6000.0; y <= 6000.0; y += 500.0) loop.push_back({3000.0, y});
    for (double x = 2500.0; x > 0.0; x -= 500.0) loop.push_back({x, 6000.0});
    *count = loop.size();
    std::ranges::rotate(loop, loop.begin() + static_cast<std::ptrdiff_t>(first % loop.size()));
    GameMap map = flatFloorMapForPolygon();
    Region bar = polygonRegion(&map, loop, RegionExtent::k_z_span);
    bar.sign = RegionSign::k_solid;
    map.regions.push_back(bar);
    buildRegionIndex(&map);
    return map;
}

TEST(BoundarySweepEdges, TheNearEdgeOfALongPolygonIsHitWhereverItStandsInTheLoop) {
    std::size_t count = 1;
    for (std::size_t first = 0; first < count; ++first) {  // first == 1: the near edge closes it
        GameMap const map = longBarMap(first, &count);
        BoundarySweep const s = sweepAlongX(map, -2200.0, 1800.0);
        ASSERT_TRUE(s.hit) << first;
        EXPECT_NEAR(s.travel, 0.5, 1e-9) << first;
        std::vector<BoundaryContact> const near =
            nearestBoundariesWithin(map, cylinderAt(-100.0, 0.0, 200.0, 500.0, 700.0), 200.0 * mm);
        ASSERT_EQ(near.size(), 1u) << first;
        EXPECT_NEAR(boundaryDistance(near[0]).numerical_value_in(mm), 100.0, 1e-9) << first;
    }
    EXPECT_GT(count, 30u);
}

TEST(BoundarySweepEdges, APathBetweenTwoFarEdgesOfALargePolygonHitsNothing) {
    // Inside a 12 m square pit, rock outside at the body's height.
    GameMap pit = flatFloorMapForPolygon();
    addBox(&pit, RegionSign::k_void, -6000.0, -6000.0, 6000.0, 6000.0, -1000.0, 20000.0);
    buildRegionIndex(&pit);
    auto const in_pit = [&pit](double x1) {
        return sweepBoundaries(pit, cylinderAt(-3000.0, 0.0, 400.0, -900.0, 800.0), x1 * mm,
                               0.0 * mm);
    };
    EXPECT_FALSE(in_pit(3000.0).hit);
    EXPECT_TRUE(in_pit(5900.0).hit);  // the same path carried on to the wall

    // Between the arms of a solid U that is open toward -x.
    GameMap arms = flatFloorMapForPolygon();
    Region u = polygonRegion(&arms,
                             {{-6000.0, -6000.0},
                              {6000.0, -6000.0},
                              {6000.0, 6000.0},
                              {-6000.0, 6000.0},
                              {-6000.0, 4000.0},
                              {5000.0, 4000.0},
                              {5000.0, -4000.0},
                              {-6000.0, -4000.0}},
                             RegionExtent::k_z_span);
    u.sign = RegionSign::k_solid;
    arms.regions.push_back(u);
    buildRegionIndex(&arms);
    EXPECT_FALSE(sweepAlongX(arms, -5000.0, 3000.0).hit);
    EXPECT_TRUE(sweepAlongX(arms, -5000.0, 4900.0).hit);
}

// The disc first touches the curve at `travel`: at that point it is one radius from the curve, and
// at no earlier point of the path nearer; without a hit it stays clear all the way.
TEST(BoundarySweepEdges, SeededSweepsStopAtTheFirstTouchOfAManyEdgedPolygon) {
    GameMap map = flatFloorMapForPolygon();
    addWavyPolygon(&map, RegionSign::k_solid, 500.0, -300.0, false);
    buildRegionIndex(&map);
    Region const& region = map.regions[0];
    std::mt19937 rng(0x5EED);
    std::uniform_real_distribution<double> plan(-7000.0, 7000.0);
    std::uniform_real_distribution<double> dist_radius(50.0, 800.0);
    int hits = 0;
    int misses = 0;
    for (int i = 0; i < 400; ++i) {
        double const x0 = plan(rng);
        double const y0 = plan(rng);
        double const x1 = plan(rng);
        double const y1 = plan(rng);
        double const radius = dist_radius(rng);
        if (pointInRegionFootprint(map, region, x0, y0)) continue;  // embedded starts are skipped
        SCOPED_TRACE(testing::Message() << "sweep " << i);
        BoundarySweep const s =
            sweepBoundaries(map, cylinderAt(x0, y0, radius, 500.0, 700.0), x1 * mm, y1 * mm);
        auto const clearance = [&](double t) {
            return curveDistanceMm(map, region, std::lerp(x0, x1, t), std::lerp(y0, y1, t)) -
                   radius;
        };
        ++(s.hit ? hits : misses);
        if (s.hit && s.travel == 0.0) {
            EXPECT_LE(clearance(0.0), 1e-6);
            continue;
        }
        if (s.hit) EXPECT_NEAR(clearance(s.travel), 0.0, 1e-5);
        double const until = s.hit ? s.travel : 1.0;
        for (int step = 0; step < 100; ++step) {
            ASSERT_GE(clearance(until * step / 100.0), -1e-5) << "step " << step;
        }
    }
    EXPECT_GT(hits, 50);
    EXPECT_GT(misses, 50);
}

}  // namespace
}  // namespace unbound
