/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_skatepark.map.ubd, checked as relations against its documented layout: the
// extent, the flag positions and the tunnel/pipe heights are the map's contract; everything else is
// a relation (symmetry, slab thickness, clearances, joins). Solidity at a point is any structure
// containing it or a solid interval of solidIntervals holding its z. The last test spawns every
// suit through selectSpawn for both teams and lets it stand 100 ticks with no input.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_m = 1000.0;  // mm per m

// Layer roles: 0 and 1 the pit floor and its coincident twin, 2 the lower floor, 3 the ceiling,
// 4 the upper floor.
constexpr std::size_t k_pit_layer = 0;
constexpr std::size_t k_pit_twin_layer = 1;
constexpr std::size_t k_floor_layer = 2;
constexpr std::size_t k_ceiling_layer = 3;
constexpr std::size_t k_upper_layer = 4;

GameMap const& skateparkMap() {
    static GameMap const k_map = loadMap("maps/ubd_skatepark.map.ubd");
    return k_map;
}

double halfXMm() { return skateparkMap().width_m * k_m / 2.0; }
double halfYMm() { return skateparkMap().depth_m * k_m / 2.0; }

// Half the flag's height: every lower-floor piece is below it, every upper-floor piece above it.
double upperFloorSplitMm() {
    for (MapObjective const& o : skateparkMap().objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand) return o.z_mm / 2.0;
    }
    return 0.0;
}

double layerAt(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(skateparkMap(), layer, x_mm * mm, y_mm * mm)
        .height_mm.numerical_value_in(mm);
}

bool structureSolid(double x_mm, double y_mm, double z_mm) {
    Vec3<double> const p{x_mm, y_mm, z_mm};
    return std::ranges::any_of(skateparkMap().structures, [&](StructurePrimitive const& s) {
        return structureContainsPoint(s, p);
    });
}

bool intervalsHold(std::vector<SolidInterval> const& column, double z_mm) {
    return std::ranges::any_of(column, [&](SolidInterval const& iv) {
        bool const above_lower = !iv.lower || iv.lower->height_mm.numerical_value_in(mm) <= z_mm;
        bool const below_upper = !iv.upper || z_mm <= iv.upper->height_mm.numerical_value_in(mm);
        return above_lower && below_upper;
    });
}

bool volumeSolid(double x_mm, double y_mm, double z_mm) {
    return intervalsHold(solidIntervals(skateparkMap(), x_mm * mm, y_mm * mm), z_mm);
}

// Halfway between the lower floor and the ceiling at (x, y).
double caveMid(double x_mm, double y_mm) {
    return (layerAt(k_floor_layer, x_mm, y_mm) + layerAt(k_ceiling_layer, x_mm, y_mm)) / 2.0;
}

bool solidAt(double x_mm, double y_mm, double z_mm) {
    return structureSolid(x_mm, y_mm, z_mm) || volumeSolid(x_mm, y_mm, z_mm);
}

// Whether some layer surface lies within `band_mm` of z at (x, y): such a sample is on a face,
// where the mirrored sample may round to the other side of it.
bool nearALayer(double x_mm, double y_mm, double z_mm, double band_mm) {
    for (std::size_t l = 0; l < skateparkMap().layers.size(); ++l) {
        if (std::abs(layerAt(l, x_mm, y_mm) - z_mm) < band_mm) return true;
    }
    return false;
}

// The open cave: 4 m inside the long sides and the map ends, with round ends of radius
// hx - 4 m centred (0, +-(hy - hx)) flush with its straight side walls.
bool insideStadium(double x_mm, double y_mm, double tol_mm) {
    double const r = halfXMm() - 4.0 * k_m;
    double const straight = halfYMm() - halfXMm();
    return (std::abs(y_mm) <= straight + tol_mm && std::abs(x_mm) <= r + tol_mm) ||
           std::hypot(x_mm, std::abs(y_mm) - straight) <= r + tol_mm;
}

// 10 m sample grid, offset off the authored round numbers so no sample sits exactly on a face.
template <typename F>
void forEachSample(F&& f) {
    for (double x = -halfXMm() + 0.37 * k_m; x <= halfXMm(); x += 10.0 * k_m) {
        for (double y = -halfYMm() + 0.37 * k_m; y <= halfYMm(); y += 10.0 * k_m) f(x, y);
    }
}

// --- pipes ---

struct PipeEnd {
    double x_mm;
    double y_mm;
    double ride_bottom_mm;  // axis height at the end minus the ride radius
};

// The world direction of an arc's local +y (its axis).
std::pair<double, double> axisDir(StructurePrimitive const& s) {
    return {-std::sin(s.yaw_rad), std::cos(s.yaw_rad)};
}

PipeEnd lowEnd(StructurePrimitive const& s) {
    auto const [dx, dy] = axisDir(s);
    double const h = s.length_mm / 2.0;
    PipeEnd const plus{s.center_x_mm + dx * h, s.center_y_mm + dy * h,
                       s.center_z_mm + s.slope * h - s.radius_mm};
    PipeEnd const minus{s.center_x_mm - dx * h, s.center_y_mm - dy * h,
                        s.center_z_mm - s.slope * h - s.radius_mm};
    return plus.ride_bottom_mm < minus.ride_bottom_mm ? plus : minus;
}

std::vector<StructurePrimitive> upperArcs(bool along_x) {
    std::vector<StructurePrimitive> out;
    for (StructurePrimitive const& s : skateparkMap().structures) {
        if (s.kind != StructureKind::k_arc || s.center_z_mm < upperFloorSplitMm()) continue;
        auto const [dx, dy] = axisDir(s);
        if ((std::abs(dx) > std::abs(dy)) == along_x) out.push_back(s);
    }
    return out;
}

MapObjective const* flagOf(std::uint8_t team) {
    for (MapObjective const& o : skateparkMap().objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand && o.team_id == team) return &o;
    }
    return nullptr;
}

// --- Acceptance 2: extent, bounds, flags ---

TEST(SkateparkMapTest, LoadsWithFiveLayersAndTwoFlags) {
    GameMap const& map = skateparkMap();
    EXPECT_EQ(map.layers.size(), 5u);
    EXPECT_EQ(map.objectives.size(), 2u);
}

TEST(SkateparkMapTest, ExtentIs536By664MetresAndBoundsAreTheExtent) {
    GameMap const& map = skateparkMap();
    EXPECT_NEAR(map.width_m, 536.0, 1e-6);
    EXPECT_NEAR(map.depth_m, 664.0, 1e-6);
    PlayBoundsMm const b = effectivePlayBounds(map);
    EXPECT_EQ(b.shape, PlayBoundsShape::k_rectangle);
    EXPECT_NEAR(b.min_x_mm, -268.0 * k_m, 1.0);
    EXPECT_NEAR(b.max_x_mm, 268.0 * k_m, 1.0);
    EXPECT_NEAR(b.min_y_mm, -332.0 * k_m, 1.0);
    EXPECT_NEAR(b.max_y_mm, 332.0 * k_m, 1.0);
}

TEST(SkateparkMapTest, FlagsStandOnTheMidlineThirtyFourMetresFromTheirMapEndAtTunnelHeight) {
    GameMap const& map = skateparkMap();
    MapObjective const* f1 = flagOf(1);
    MapObjective const* f2 = flagOf(2);
    ASSERT_NE(f1, nullptr);
    ASSERT_NE(f2, nullptr);
    double const half_depth = map.depth_m * k_m / 2.0;
    EXPECT_LT(f1->y_mm, 0.0) << "team 1 is south";
    EXPECT_GT(f2->y_mm, 0.0);
    for (MapObjective const* f : {f1, f2}) {
        EXPECT_NEAR(f->x_mm, 0.0, 1.0 * k_m);
        EXPECT_NEAR(half_depth - std::abs(f->y_mm), 34.0 * k_m, 1.0 * k_m);
        EXPECT_NEAR(f->z_mm, 150.0 * k_m, 0.5 * k_m);
    }
    double const d = std::hypot(f1->x_mm - f2->x_mm, f1->y_mm - f2->y_mm, f1->z_mm - f2->z_mm);
    EXPECT_GE(d, 400.0 * k_m);
    EXPECT_LE(d, 2100.0 * k_m);
}

// --- Acceptance 3: tunnel and tapered tower ---

TEST(SkateparkMapTest, AtEachFlagTheTunnelIsAirSevenMetresUpAndSolidOneMetreBelow) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        for (double dz = 0.05 * k_m; dz <= 7.0 * k_m; dz += 0.25 * k_m) {
            EXPECT_FALSE(solidAt(f->x_mm, f->y_mm, f->z_mm + dz))
                << "team " << int{team} << " +" << dz;
        }
        EXPECT_TRUE(solidAt(f->x_mm, f->y_mm, f->z_mm - 1.0 * k_m)) << "team " << int{team};
        // The tower walls flank the tunnel (it runs along x through the tower).
        for (double const side : {-1.0, 1.0}) {
            EXPECT_TRUE(structureSolid(f->x_mm, f->y_mm + side * 7.5 * k_m, f->z_mm + 4.0 * k_m))
                << "team " << int{team} << " side " << side;
        }
    }
}

// Width of the span `pieces` hold through (x, y0) along y at height z, outermost to outermost.
double solidWidthAlongY(std::vector<StructurePrimitive> const& pieces, double x_mm, double y0_mm,
                        double z_mm) {
    double lo = std::numeric_limits<double>::infinity();
    double hi = -std::numeric_limits<double>::infinity();
    for (double dy = -40.0 * k_m; dy <= 40.0 * k_m; dy += 20.0) {
        Vec3<double> const p{x_mm, y0_mm + dy, z_mm};
        if (std::ranges::any_of(pieces, [&](StructurePrimitive const& s) {
                return structureContainsPoint(s, p);
            })) {
            lo = std::min(lo, dy);
            hi = std::max(hi, dy);
        }
    }
    return hi - lo;
}

TEST(SkateparkMapTest, EachFlagTowerIsTenPercentNarrowerAtItsTop) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        // The tower: every box (cut piece) centred within 20 m of the flag column.
        std::vector<StructurePrimitive> tower;
        double bottom = std::numeric_limits<double>::infinity();
        double top = -std::numeric_limits<double>::infinity();
        for (StructurePrimitive const& s : skateparkMap().structures) {
            if (s.kind != StructureKind::k_box) continue;
            if (std::hypot(s.center_x_mm - f->x_mm, s.center_y_mm - f->y_mm) > 20.0 * k_m) continue;
            tower.push_back(s);
            bottom = std::min(bottom, s.center_z_mm - s.half_z_mm);
            top = std::max(top, s.center_z_mm + s.half_z_mm);
        }
        ASSERT_LT(bottom, top) << "no tower at team " << int{team} << "'s flag";
        EXPECT_GT(top, f->z_mm + 8.0 * k_m) << "the tower closes over the tunnel";
        double const w_bottom = solidWidthAlongY(tower, f->x_mm, f->y_mm, bottom + 10.0);
        double const w_top = solidWidthAlongY(tower, f->x_mm, f->y_mm, top - 10.0);
        ASSERT_GT(w_bottom, 0.0);
        EXPECT_NEAR(w_top / w_bottom, 0.9, 0.005) << "team " << int{team};
    }
}

// --- Acceptance 4: symmetry ---

// Compared at the baked grid nodes (every 20 m): inside a non-planar cell the triangle split picks
// one diagonal, which a mirror does not carry over, so off-node samples measure the split rule and
// not the map.
TEST(SkateparkMapTest, TerrainIsMirrorSymmetricInXAndY) {
    int mismatches = 0;
    auto const each_node = [](auto&& f) {
        for (double x = -halfXMm(); x <= halfXMm() + 1.0; x += 20.0 * k_m) {
            for (double y = -halfYMm(); y <= halfYMm() + 1.0; y += 20.0 * k_m) f(x, y);
        }
    };
    each_node([&](double x, double y) {
        for (std::size_t l = 0; l < skateparkMap().layers.size(); ++l) {
            double const h = layerAt(l, x, y);
            for (auto const [mx, my] : {std::pair{-x, y}, std::pair{x, -y}}) {
                if (std::abs(layerAt(l, mx, my) - h) > 20.0 && ++mismatches <= 10) {
                    ADD_FAILURE() << "layer " << l << " at " << x << "," << y << " vs " << mx << ","
                                  << my;
                }
            }
        }
    });
    EXPECT_EQ(mismatches, 0);
}

constexpr double k_structure_heights_mm[] = {20.6 * k_m, 23.1 * k_m, 26.3 * k_m, 152.1 * k_m,
                                             180.3 * k_m};

TEST(SkateparkMapTest, StructuresAreMirrorSymmetricInXAndY) {
    int mismatches = 0;
    forEachSample([&](double x, double y) {
        for (double const z : k_structure_heights_mm) {
            bool const here = structureSolid(x, y, z);
            for (auto const [mx, my] : {std::pair{-x, y}, std::pair{x, -y}}) {
                if (structureSolid(mx, my, z) != here && ++mismatches <= 10) {
                    ADD_FAILURE() << "structure solidity at " << x << "," << y << "," << z
                                  << " differs from " << mx << "," << my;
                }
            }
        }
    });
    EXPECT_EQ(mismatches, 0);
}

constexpr double k_volume_heights_mm[] = {20.7 * k_m, 30.2 * k_m, 44.1 * k_m, 90.4 * k_m,
                                          155.3 * k_m};

// The band the canyon may occupy: the whole width, |y| <= 80 m.
bool insideCanyonBox(double y) { return std::abs(y) <= 80.0 * k_m; }

TEST(SkateparkMapTest,
     RegionSolidityIsMirrorSymmetricOutsideTheCanyonAndRotationSymmetricEverywhere) {
    int mirror_mismatches = 0;
    int rotation_mismatches = 0;
    GameMap const& map = skateparkMap();
    forEachSample([&](double x, double y) {
        auto const here = solidIntervals(map, x * mm, y * mm);
        auto const rot = solidIntervals(map, -x * mm, -y * mm);
        auto const mx = solidIntervals(map, -x * mm, y * mm);
        auto const my = solidIntervals(map, x * mm, -y * mm);
        for (double const z : k_volume_heights_mm) {
            if (nearALayer(x, y, z, 100.0)) continue;
            bool const s = intervalsHold(here, z);
            if (intervalsHold(rot, z) != s && ++rotation_mismatches <= 10) {
                ADD_FAILURE() << "rotation: " << x << "," << y << "," << z;
            }
            if (insideCanyonBox(y)) continue;
            if ((intervalsHold(mx, z) != s || intervalsHold(my, z) != s) &&
                ++mirror_mismatches <= 10) {
                ADD_FAILURE() << "mirror: " << x << "," << y << "," << z;
            }
        }
    });
    EXPECT_EQ(mirror_mismatches, 0);
    EXPECT_EQ(rotation_mismatches, 0);
}

// --- Acceptance 5: slab and cave clearance, layer order ---

TEST(SkateparkMapTest, SlabIsAtLeastThirteenMetresAndTheStadiumCaveAtLeastEighteenMetresHigh) {
    GameMap const& map = skateparkMap();
    ASSERT_EQ(map.layers.size(), 5u);
    double const step = map.cell_size_m * k_m;
    double const hx = map.width_m * k_m / 2.0;
    double const hy = map.depth_m * k_m / 2.0;
    int failures = 0;
    for (double x = -hx; x <= hx + 1.0; x += step) {
        for (double y = -hy; y <= hy + 1.0; y += step) {
            double const p = layerAt(k_pit_layer, x, y);
            double const twin = layerAt(k_pit_twin_layer, x, y);
            double const f = layerAt(k_floor_layer, x, y);
            double const c = layerAt(k_ceiling_layer, x, y);
            double const u = layerAt(k_upper_layer, x, y);
            // Both minima hold to the 10 mm height step.
            bool ok = p == twin && twin <= f && f <= c && c <= u && u - c >= 13.0 * k_m - 10.0;
            if (insideStadium(x, y, 0.0)) ok = ok && c - f >= 18.0 * k_m - 10.0;
            if (!ok && ++failures <= 10) {
                ADD_FAILURE() << x << "," << y << ": F " << f << " C " << c << " U " << u;
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

// --- Acceptance 6: pipe ends ---

TEST(SkateparkMapTest, FlagPipesEndThirtyFourMetresFromTheirFlagAtTunnelFloorHeight) {
    std::vector<StructurePrimitive> const pipes = upperArcs(true);
    ASSERT_FALSE(pipes.empty());
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        bool west = false;
        bool east = false;
        for (StructurePrimitive const& s : pipes) {
            if ((s.center_y_mm > 0.0) != (f->y_mm > 0.0)) continue;
            PipeEnd const e = lowEnd(s);
            EXPECT_NEAR(std::abs(e.x_mm - f->x_mm), 34.0 * k_m, 1.0 * k_m);
            EXPECT_NEAR(e.y_mm, f->y_mm, 1.0 * k_m);
            EXPECT_NEAR(e.ride_bottom_mm, f->z_mm, 0.5 * k_m);
            (e.x_mm < f->x_mm ? west : east) = true;
        }
        EXPECT_TRUE(west && east) << "team " << int{team} << " flag has a pipe from each side";
    }
}

TEST(SkateparkMapTest, MidlinePipesLowEndsMirrorEachOtherPerSideAtFlagHeight) {
    std::vector<StructurePrimitive> const pipes = upperArcs(false);
    MapObjective const* f = flagOf(1);
    ASSERT_NE(f, nullptr);
    for (double const side : {-1.0, 1.0}) {
        std::optional<PipeEnd> north;
        std::optional<PipeEnd> south;
        for (StructurePrimitive const& s : pipes) {
            if ((s.center_x_mm > 0.0) != (side > 0.0)) continue;
            (s.center_y_mm > 0.0 ? north : south) = lowEnd(s);
        }
        ASSERT_TRUE(north.has_value() && south.has_value()) << "side " << side;
        EXPECT_GT(north->y_mm, 0.0) << "side " << side;
        EXPECT_NEAR(north->y_mm, -south->y_mm, 1.0 * k_m) << "side " << side;
        EXPECT_NEAR(north->ride_bottom_mm, f->z_mm, 0.5 * k_m) << "side " << side;
        EXPECT_NEAR(south->ride_bottom_mm, f->z_mm, 0.5 * k_m) << "side " << side;
    }
}

// --- Acceptance 7: the lower course ---

TEST(SkateparkMapTest, EveryLowerCourseArcAndBendEndIsJoined) {
    int checked = 0;
    for (StructurePrimitive const& s : skateparkMap().structures) {
        if (s.center_z_mm >= upperFloorSplitMm()) continue;
        bool const course_arc =
            s.kind == StructureKind::k_arc && s.sweep_rad >= std::numbers::pi - 1e-6;
        if (!course_arc && s.kind != StructureKind::k_bend) continue;  // the spine's quarter pipes
        ++checked;
        EXPECT_TRUE(s.start_joined) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_TRUE(s.end_joined) << s.center_x_mm << "," << s.center_y_mm;
    }
    EXPECT_GT(checked, 0);
}

double planReach(StructurePrimitive const& s) {
    switch (s.kind) {
        case StructureKind::k_arc:
            return std::hypot(s.length_mm / 2.0, s.radius_mm + s.thickness_mm);
        case StructureKind::k_bend:
            return s.bend_radius_mm + s.radius_mm + s.thickness_mm;
        case StructureKind::k_frustum:
        case StructureKind::k_sphere:
            return s.radius_mm;
        default:
            return std::hypot(s.half_x_mm, s.half_y_mm);
    }
}

TEST(SkateparkMapTest, EveryLowerStructureLiesInsideTheStadiumClearOfEntrancesAndDips) {
    GameMap const& map = skateparkMap();
    std::vector<Region const*> entrances;
    for (Region const& r : map.regions) {
        if (r.sign == RegionSign::k_void && r.shape == RegionShape::k_circle)
            entrances.push_back(&r);
    }
    ASSERT_FALSE(entrances.empty());
    // ISSUE 26-10-11-16 Skatepark generator and test leftovers
    // The four floor dips (layer 2), radius 17 m.
    constexpr double k_dips[][2] = {{80, 212}, {-80, 212}, {80, -212}, {-80, -212}};
    int failures = 0;
    int lower = 0;
    for (StructurePrimitive const& s : map.structures) {
        if (s.center_z_mm >= upperFloorSplitMm()) continue;
        ++lower;
        double const reach = planReach(s);
        for (double dx = -reach; dx <= reach; dx += 1.0 * k_m) {
            for (double dy = -reach; dy <= reach; dy += 1.0 * k_m) {
                double const x = s.center_x_mm + dx;
                double const y = s.center_y_mm + dy;
                for (double z = 14.2 * k_m; z <= 32.5 * k_m; z += 0.95 * k_m) {
                    if (!structureContainsPoint(s, {x, y, z})) continue;
                    bool ok = insideStadium(x, y, 500.0);
                    for (Region const* e : entrances) {
                        ok = ok && !(std::abs(x - e->center_x_mm) < e->radius_mm + 5.0 * k_m &&
                                     std::abs(y - e->center_y_mm) < e->radius_mm + 5.0 * k_m);
                    }
                    for (auto const& d : k_dips) {
                        ok = ok && std::hypot(x - d[0] * k_m, y - d[1] * k_m) >= 17.0 * k_m;
                    }
                    if (!ok && ++failures <= 10) {
                        ADD_FAILURE() << "structure at " << s.center_x_mm << "," << s.center_y_mm
                                      << " reaches " << x << "," << y << "," << z;
                    }
                    break;
                }
            }
        }
    }
    EXPECT_GT(lower, 0);
    EXPECT_EQ(failures, 0);
}

// --- Acceptance 8: region styles ---

TEST(SkateparkMapTest, CanyonAndEntrancesAreStyledVoidShaftsWithDistinctOutlines) {
    GameMap const& map = skateparkMap();
    std::vector<Region const*> canyons;
    std::vector<Region const*> entrances;
    for (Region const& r : map.regions) {
        if (r.sign != RegionSign::k_void) continue;
        EXPECT_EQ(r.extent, RegionExtent::k_layer_gap);
        EXPECT_TRUE(r.base_layer == k_pit_twin_layer || r.base_layer == k_ceiling_layer);
        if (r.base_layer != k_ceiling_layer) continue;  // a pit in the lower floor
        EXPECT_TRUE(r.style.has_value());
        (r.shape == RegionShape::k_circle ? entrances : canyons).push_back(&r);
    }
    ASSERT_EQ(canyons.size(), 1u);
    ASSERT_EQ(entrances.size(), 4u);
    Region const& canyon = *canyons.front();
    EXPECT_TRUE(pointInRegionFootprint(map, canyon, 0.0, 0.0));
    RegionAabbMm const box = regionAabbMm(canyon, map.region_points);
    EXPECT_TRUE(insideCanyonBox(box.min_y_mm));
    EXPECT_TRUE(insideCanyonBox(box.max_y_mm));
    int quadrants = 0;
    for (std::size_t i = 0; i < entrances.size(); ++i) {
        Region const& e = *entrances[i];
        quadrants |= 1 << ((e.center_x_mm > 0 ? 1 : 0) + (e.center_y_mm > 0 ? 2 : 0));
        if (!e.style || !canyon.style) continue;
        EXPECT_NE(e.style->outline_color, canyon.style->outline_color);
        for (std::size_t j = i + 1; j < entrances.size(); ++j) {
            if (entrances[j]->style) {
                EXPECT_NE(e.style->outline_color, entrances[j]->style->outline_color);
            }
        }
    }
    EXPECT_EQ(quadrants, 0b1111);
}

TEST(SkateparkMapTest, StadiumLobesAreStyledSolidFillsOutsideTheCave) {
    GameMap const& map = skateparkMap();
    int halves = 0;
    std::optional<StructureStyle> first_style;
    for (Region const& r : map.regions) {
        if (r.sign != RegionSign::k_solid) continue;
        EXPECT_EQ(r.base_layer, k_floor_layer);
        EXPECT_EQ(r.extent, RegionExtent::k_layer_gap);
        EXPECT_TRUE(r.style.has_value());
        if (!first_style) first_style = r.style;
        EXPECT_EQ(r.style, first_style) << "the round ends and the side walls share one style";
        RegionPoint const a = planShapeAnchorMm(planShapeOf(r), map.region_points);
        forEachSample([&](double x, double y) {
            if (insideStadium(x, y, -1.0 * k_m)) {
                EXPECT_FALSE(pointInRegionFootprint(map, r, x, y))
                    << "lobe reaches " << x << "," << y;
            }
        });
        halves |= 1 << (a.x_mm > 0 ? 1 : 0);
    }
    EXPECT_EQ(halves, 0b11);
    // The side walls close the cave's long sides: solid at the edge, open just inside.
    for (double const side : {-1.0, 1.0}) {
        double const wx = side * (halfXMm() - 2.0 * k_m);
        double const ox = side * (halfXMm() - 10.0 * k_m);
        EXPECT_TRUE(volumeSolid(wx, 0.0, caveMid(wx, 0.0))) << "side " << side;
        EXPECT_FALSE(volumeSolid(ox, 50.0 * k_m, caveMid(ox, 50.0 * k_m))) << "side " << side;
    }
    // A map corner is filled between the floor and the ceiling; the cave centre is open.
    double const x = halfXMm() - 10.0 * k_m;
    double const y = halfYMm() - 10.0 * k_m;
    EXPECT_TRUE(volumeSolid(x, y, caveMid(x, y)));
    double const cx = 100.0 * k_m;
    double const cy = 150.0 * k_m;
    EXPECT_FALSE(volumeSolid(cx, cy, caveMid(cx, cy)));
}

// --- spawnSurfaceHeight on this map ---

TEST(SkateparkMapTest, ACaveColumnSpawnsOnTheLowerFloorUnderTheCeiling) {
    GameMap const& map = skateparkMap();
    double const x = 100.0 * k_m;
    double const y = 150.0 * k_m;
    EXPECT_NEAR(spawnSurfaceHeight(map, x * mm, y * mm).numerical_value_in(mm),
                layerAt(k_floor_layer, x, y), 1.0);
}

TEST(SkateparkMapTest, AFilledCornerColumnSpawnsOnTheUpperTerrain) {
    GameMap const& map = skateparkMap();
    double const x = halfXMm() - 10.0 * k_m;
    double const y = halfYMm() - 10.0 * k_m;
    EXPECT_NEAR(spawnSurfaceHeight(map, x * mm, y * mm).numerical_value_in(mm),
                layerAt(k_upper_layer, x, y), 1.0);
}

// --- Acceptance 9: every suit spawns and stands ---

TEST(SkateparkMapTest, EverySuitSpawnedForEitherTeamStandsOnItsHillFor100Ticks) {
    GameMap const& map = skateparkMap();
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    ASSERT_FALSE(map.spawn_zones.empty());
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        for (SpawnZone const& zone : map.spawn_zones) {
            if (zone.team_id != team) continue;
            RegionPoint const ask = planShapeAnchorMm(zone.footprint, map.region_points);
            for (suit::SuitType const t :
                 {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
                SpawnPoint const p =
                    selectSpawn(map, team, {}, ask.x_mm, ask.y_mm, {}, 0.0, std::nullopt);
                EXPECT_EQ(p.y_mm > 0.0, team == 2) << "team " << int{team};
                EXPECT_TRUE(boundsContain(bounds, p.x_mm, p.y_mm));
                double const surface =
                    spawnSurfaceHeight(map, p.x_mm * mm, p.y_mm * mm).numerical_value_in(mm);
                // On the upper floor, not in the cave below it.
                EXPECT_GE(surface, layerAt(k_upper_layer, p.x_mm, p.y_mm) - 1.0)
                    << "team " << int{team};

                WorldState world;
                world.rules.constraint = freeHeading();  // the 3D game
                PlayerState agent;
                agent.spawn.agent_id = 1;
                agent.spawn.team_id = team;
                agent.spawn.suit_type = t;
                agent.live.vitals.energy = suit::describe(t).energy;
                agent.live.vitals.armor = suit::describe(t).armor;
                agent.live.body.position =
                    Vec3Point<ExactLength>{static_cast<std::int64_t>(std::llround(p.x_mm)) * mm,
                                           static_cast<std::int64_t>(std::llround(p.y_mm)) * mm,
                                           static_cast<std::int64_t>(std::llround(surface)) * mm};
                agent.live.body.prev_position = agent.live.body.position;
                world.agents.push_back(agent);
                WorldInput input;
                input.agent_inputs = {PlayerInputState{}};
                for (int tick = 0; tick < 100; ++tick) {
                    world = stepWorld(world, input, map);
                    ASSERT_EQ(world.agents.size(), 1u);
                    AgentBody const& b = world.agents[0].live.body;
                    double const z = static_cast<double>(b.position.z.numerical_value_in(mm));
                    double const x = static_cast<double>(b.position.x.numerical_value_in(mm));
                    double const y = static_cast<double>(b.position.y.numerical_value_in(mm));
                    EXPECT_NEAR(z, surface, 100.0) << "team " << int{team} << " suit "
                                                   << static_cast<int>(t) << " tick " << tick;
                    EXPECT_TRUE(boundsContain(bounds, x, y));
                }
            }
        }
    }
}

// --- The pits, the start pipes, the wall-run walls and ways, the tower shafts and styles ---

// Plan positions of a lower-course piece's lowest ride line: an arc's or bend's centreline at its
// middle and near both ends, or a box's centre.
std::vector<std::pair<double, double>> centrelineSamples(StructurePrimitive const& s) {
    std::vector<std::pair<double, double>> out;
    if (s.kind == StructureKind::k_bend) {
        for (double const t : {0.1, 0.5, 0.9}) {
            double const phi = s.yaw_rad + t * s.bend_rad;
            out.emplace_back(s.center_x_mm + s.bend_radius_mm * std::cos(phi),
                             s.center_y_mm + s.bend_radius_mm * std::sin(phi));
        }
        return out;
    }
    if (s.kind == StructureKind::k_arc) {
        auto const [dx, dy] = axisDir(s);
        for (double const t : {-0.4, 0.0, 0.4}) {
            out.emplace_back(s.center_x_mm + dx * t * s.length_mm,
                             s.center_y_mm + dy * t * s.length_mm);
        }
        return out;
    }
    out.emplace_back(s.center_x_mm, s.center_y_mm);
    return out;
}

bool inAPit(double x_mm, double y_mm) {
    GameMap const& map = skateparkMap();
    return std::ranges::any_of(map.regions, [&](Region const& r) {
        return r.sign == RegionSign::k_void && r.base_layer == k_pit_twin_layer &&
               pointInRegionFootprint(map, r, x_mm, y_mm);
    });
}

TEST(SkateparkMapTest, EveryLowerCoursePieceSitsInAPitBelowTheLowerFloor) {
    int checked = 0;
    for (StructurePrimitive const& s : skateparkMap().structures) {
        if (s.center_z_mm >= upperFloorSplitMm()) continue;
        double const bottom = s.kind == StructureKind::k_box ? s.center_z_mm - s.half_z_mm
                                                             : s.center_z_mm - s.radius_mm;
        for (auto const [x, y] : centrelineSamples(s)) {
            ++checked;
            double const floor = layerAt(k_floor_layer, x, y);
            EXPECT_TRUE(inAPit(x, y)) << "piece at " << s.center_x_mm << "," << s.center_y_mm
                                      << " sample " << x << "," << y;
            EXPECT_LT(bottom, floor - 1.0 * k_m)
                << "recessed below the lower floor at " << x << "," << y;
            EXPECT_NEAR(bottom, layerAt(k_pit_layer, x, y), 0.1 * k_m)
                << "seated on the pit floor at " << x << "," << y;
            // The pit is open between its floor and the lower floor.
            EXPECT_FALSE(volumeSolid(x, y, (bottom + floor) / 2.0)) << x << "," << y;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(SkateparkMapTest, StartPipesOuterShellsClearTheUpperTerrain) {
    int checked = 0;
    for (bool const along_x : {true, false}) {
        for (StructurePrimitive const& s : upperArcs(along_x)) {
            auto const [dx, dy] = axisDir(s);
            double const outer = s.radius_mm + s.thickness_mm;
            for (double t = -0.5; t <= 0.5 + 1e-9; t += 0.05) {
                double const along = t * s.length_mm;
                double const ax = s.center_x_mm + dx * along;
                double const ay = s.center_y_mm + dy * along;
                double const az = s.center_z_mm + s.slope * along;
                // Across the lower half-shell: the outer shell's underside at lateral offset d.
                for (double d = -0.9 * outer; d <= 0.9 * outer + 1.0; d += 0.1 * outer) {
                    double const x = ax - dy * d;
                    double const y = ay + dx * d;
                    double const shell_z = az - std::sqrt(outer * outer - d * d);
                    ++checked;
                    EXPECT_LE(layerAt(k_upper_layer, x, y), shell_z + 0.25 * k_m)
                        << "terrain clips the pipe at " << s.center_x_mm << "," << s.center_y_mm
                        << " t " << t << " d " << d;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

bool isThinUpperWall(StructurePrimitive const& s) {
    return s.kind == StructureKind::k_box && s.center_z_mm >= upperFloorSplitMm() &&
           s.half_x_mm < 1.0 * k_m && s.half_y_mm > 2.0 * s.half_x_mm;
}

TEST(SkateparkMapTest, WallRunWallsAlongEachSideAlternateLeftAndRightOfTheirLine) {
    for (double const side : {-1.0, 1.0}) {
        std::vector<StructurePrimitive> walls;
        for (StructurePrimitive const& s : skateparkMap().structures) {
            if (isThinUpperWall(s) && side * s.center_x_mm > skateparkMap().width_m * k_m / 4.0)
                walls.push_back(s);
        }
        ASSERT_GE(walls.size(), 3u) << "side " << side;
        std::ranges::sort(walls, {}, &StructurePrimitive::center_y_mm);
        double mean_x = 0.0;
        for (StructurePrimitive const& w : walls) mean_x += w.center_x_mm;
        mean_x /= static_cast<double>(walls.size());
        for (std::size_t i = 0; i + 1 < walls.size(); ++i) {
            double const a = walls[i].center_x_mm - mean_x;
            double const b = walls[i + 1].center_x_mm - mean_x;
            EXPECT_LT(a * b, 0.0) << "walls " << i << " and " << i + 1 << " on side " << side;
        }
    }
}

TEST(SkateparkMapTest, EachTowerHasThreeWallRunWayLinesTowardTheCentreWithVariedWallsAndGaps) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        std::vector<std::vector<StructurePrimitive>> lines;
        for (StructurePrimitive const& s : skateparkMap().structures) {
            if (!isThinUpperWall(s) || std::abs(s.center_x_mm - f->x_mm) > 50.0 * k_m) continue;
            // Between the tower and the map centre.
            if ((s.center_y_mm > 0.0) != (f->y_mm > 0.0) ||
                std::abs(s.center_y_mm) >= std::abs(f->y_mm)) {
                continue;
            }
            auto it = std::ranges::find_if(lines, [&](std::vector<StructurePrimitive> const& l) {
                return std::abs(l.front().center_x_mm - s.center_x_mm) < 1.0 * k_m;
            });
            if (it == lines.end()) {
                lines.push_back({s});
            } else {
                it->push_back(s);
            }
        }
        ASSERT_EQ(lines.size(), 3u) << "team " << int{team};
        for (std::vector<StructurePrimitive>& l : lines) {
            ASSERT_EQ(l.size(), 7u) << "team " << int{team} << " line x " << l[0].center_x_mm;
            std::ranges::sort(l, {}, &StructurePrimitive::center_y_mm);
            bool varied_size = false;
            bool varied_gap = false;
            double first_gap = 0.0;
            for (std::size_t i = 0; i + 1 < l.size(); ++i) {
                double const gap = (l[i + 1].center_y_mm - l[i + 1].half_y_mm) -
                                   (l[i].center_y_mm + l[i].half_y_mm);
                EXPECT_GT(gap, 0.0) << "walls along a line are separated by gaps";
                if (i == 0) first_gap = gap;
                varied_gap = varied_gap || std::abs(gap - first_gap) > 0.5 * k_m;
                varied_size = varied_size || l[i + 1].half_y_mm != l[0].half_y_mm ||
                              l[i + 1].half_z_mm != l[0].half_z_mm;
            }
            EXPECT_TRUE(varied_size) << "team " << int{team} << " line x " << l[0].center_x_mm;
            EXPECT_TRUE(varied_gap) << "team " << int{team} << " line x " << l[0].center_x_mm;
        }
    }
}

TEST(SkateparkMapTest, EachTowerHasAShaftFromItsRoofDownToTheFlag) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double top = -std::numeric_limits<double>::infinity();
        for (StructurePrimitive const& s : skateparkMap().structures) {
            if (s.kind != StructureKind::k_box) continue;
            if (std::hypot(s.center_x_mm - f->x_mm, s.center_y_mm - f->y_mm) > 20.0 * k_m) continue;
            top = std::max(top, s.center_z_mm + s.half_z_mm);
        }
        ASSERT_GT(top, f->z_mm + 8.0 * k_m) << "team " << int{team};
        for (double z = f->z_mm + 0.05 * k_m; z <= top + 1.0 * k_m; z += 0.25 * k_m) {
            EXPECT_FALSE(solidAt(f->x_mm, f->y_mm, z)) << "team " << int{team} << " z " << z;
        }
        // Above the tunnel the shaft is walled in by the tower on all four sides.
        double const mid = (f->z_mm + 8.0 * k_m + top) / 2.0;
        for (double const side : {-1.0, 1.0}) {
            EXPECT_TRUE(structureSolid(f->x_mm + side * 6.5 * k_m, f->y_mm, mid))
                << "team " << int{team};
            EXPECT_TRUE(structureSolid(f->x_mm, f->y_mm + side * 6.5 * k_m, mid))
                << "team " << int{team};
        }
    }
}

TEST(SkateparkMapTest, EachTowerGridIsTintedTowardItsTeam) {
    GameMap const& map = skateparkMap();
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        int pieces = 0;
        for (StructurePrimitive const& s : map.structures) {
            if (s.kind != StructureKind::k_box) continue;
            if (std::hypot(s.center_x_mm - f->x_mm, s.center_y_mm - f->y_mm) > 20.0 * k_m) continue;
            ++pieces;
            LayerRgba const g = s.style.grid_color;
            EXPECT_NE(g, map.structure_style.grid_color) << "team " << int{team};
            auto const distance_sq = [&g](Color const& c) {
                float const dr = g.r - static_cast<float>(c.r) / 255.0f;
                float const dg = g.g - static_cast<float>(c.g) / 255.0f;
                float const db = g.b - static_cast<float>(c.b) / 255.0f;
                return dr * dr + dg * dg + db * db;
            };
            std::uint8_t const other = team == 1 ? 2 : 1;
            EXPECT_LT(distance_sq(canonicalTeamColors(team).effect),
                      distance_sq(canonicalTeamColors(other).effect))
                << "team " << int{team} << "'s grid leans toward its own effect colour";
        }
        EXPECT_GT(pieces, 0);
    }
}

TEST(SkateparkMapTest, TheMapHasItsOwnGreySky) {
    Skybox const& sky = skateparkMap().skybox;
    ASSERT_GT(sky.face_size, 0u);
    ASSERT_EQ(sky.rgba.size(), std::size_t{6} * sky.face_size * sky.face_size * 4);
    // Smoky grey: no pixel strongly saturated.
    int saturated = 0;
    for (std::size_t i = 0; i + 3 < sky.rgba.size(); i += 4) {
        int const r = sky.rgba[i];
        int const g = sky.rgba[i + 1];
        int const b = sky.rgba[i + 2];
        if (std::max({r, g, b}) - std::min({r, g, b}) > 40) ++saturated;
    }
    EXPECT_EQ(saturated, 0);
}

// --- The canyon, the side walls under it, the side wall-run walls, the start pipes ---

// The documented canyon centre line: y = 40 m * sin(pi * x / 268 m).
double canyonCentreMm(double x_mm) {
    return 40.0 * k_m * std::sin(std::numbers::pi * x_mm / (268.0 * k_m));
}

// Whether solidIntervals holds anything above the ceiling layer at (x, y) (one height step of
// slack, so a merge touching the ceiling face does not count).
bool solidAboveCeiling(double x_mm, double y_mm) {
    double const c = layerAt(k_ceiling_layer, x_mm, y_mm) + 10.0;
    for (SolidInterval const& iv : solidIntervals(skateparkMap(), x_mm * mm, y_mm * mm)) {
        double const hi = iv.upper ? iv.upper->height_mm.numerical_value_in(mm)
                                   : std::numeric_limits<double>::infinity();
        if (hi > c) return true;
    }
    return false;
}

TEST(SkateparkMapTest, CanyonOpensOneSkyIntervalAtLeast65MetresWideFromBorderToBorder) {
    // Columns every 4 m plus the two 1 mm inside each border; y scanned over the band between
    // the entrances (|y| < 150 m), every 0.5 m.
    std::vector<double> xs{-halfXMm() + 1.0, halfXMm() - 1.0};
    for (double x = -halfXMm() + 4.0 * k_m; x < halfXMm(); x += 4.0 * k_m) xs.push_back(x);
    for (double const x : xs) {
        int runs = 0;
        double lo = 0.0;
        double hi = 0.0;
        bool prev_open = false;
        for (double y = -150.0 * k_m; y <= 150.0 * k_m; y += 0.5 * k_m) {
            bool const open = !solidAboveCeiling(x, y);
            if (open && !prev_open) {
                ++runs;
                lo = y;
            }
            if (open) hi = y;
            prev_open = open;
        }
        ASSERT_EQ(runs, 1) << "x " << x;
        EXPECT_GE(hi - lo, 65.0 * k_m - 1.0 * k_m) << "x " << x;  // one 0.5 m scan step each end
        double const centre = canyonCentreMm(x);
        EXPECT_LE(lo, centre) << "x " << x;
        EXPECT_GE(hi, centre) << "x " << x;
    }
}

TEST(SkateparkMapTest, UnderTheCanyonTheSideWallIsSolidOutsideTheStadiumAndOpenInside) {
    for (double const side : {-1.0, 1.0}) {
        for (double const ax : {264.5 * k_m, 266.0 * k_m, halfXMm() - 1.0}) {
            double const x = side * ax;
            double const y = canyonCentreMm(x);
            EXPECT_TRUE(volumeSolid(x, y, caveMid(x, y))) << "x " << x;
        }
        double const x = side * 263.0 * k_m;
        double const y = canyonCentreMm(x);
        EXPECT_FALSE(volumeSolid(x, y, caveMid(x, y))) << "x " << x;
    }
}

TEST(SkateparkMapTest, EachSideHasFiveAlternatingWallRunWallsEachTwoMetresLowerTowardTheMiddle) {
    constexpr double k_tol = 20.0;
    for (double const side : {-1.0, 1.0}) {
        std::vector<StructurePrimitive> walls;
        for (StructurePrimitive const& s : skateparkMap().structures) {
            if (isThinUpperWall(s) && std::abs(s.center_x_mm - side * 234.0 * k_m) <= 6.0 * k_m)
                walls.push_back(s);
        }
        ASSERT_EQ(walls.size(), 5u) << "side " << side;
        std::ranges::sort(walls, {}, &StructurePrimitive::center_y_mm);
        for (StructurePrimitive const& w : walls) {
            EXPECT_NEAR(2.0 * w.half_x_mm, 0.5 * k_m, k_tol);
            EXPECT_NEAR(2.0 * w.half_y_mm, 20.0 * k_m, k_tol);
            EXPECT_NEAR(2.0 * w.half_z_mm, 8.0 * k_m, k_tol);
            EXPECT_NEAR(std::abs(w.center_x_mm), 234.0 * k_m, 5.0 * k_m + k_tol);
        }
        for (std::size_t i = 0; i + 1 < walls.size(); ++i) {
            EXPECT_LT((walls[i].center_x_mm - side * 234.0 * k_m) *
                          (walls[i + 1].center_x_mm - side * 234.0 * k_m),
                      0.0)
                << "walls " << i << " and " << i + 1 << " on side " << side;
        }
        // Sorted by y: 0 and 4 outermost, 2 at y = 0.
        EXPECT_NEAR(walls[0].center_z_mm - walls[1].center_z_mm, 2.0 * k_m, k_tol);
        EXPECT_NEAR(walls[1].center_z_mm - walls[2].center_z_mm, 2.0 * k_m, k_tol);
        EXPECT_NEAR(walls[4].center_z_mm - walls[3].center_z_mm, 2.0 * k_m, k_tol);
        EXPECT_NEAR(walls[3].center_z_mm - walls[2].center_z_mm, 2.0 * k_m, k_tol);
    }
}

TEST(SkateparkMapTest, EightStartPipesOfRadiusTwelveMetresAndTwoHundredMetresInPlan) {
    std::vector<StructurePrimitive> pipes = upperArcs(true);
    for (StructurePrimitive const& s : upperArcs(false)) pipes.push_back(s);
    ASSERT_EQ(pipes.size(), 8u);
    for (StructurePrimitive const& s : pipes) {
        EXPECT_NEAR(s.radius_mm, 12.0 * k_m, 10.0) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_NEAR(s.length_mm, 200.0 * k_m, 0.5 * k_m) << s.center_x_mm << "," << s.center_y_mm;
        PipeEnd const low = lowEnd(s);
        double const h = s.length_mm / 2.0;
        double const high =
            std::max(s.center_z_mm + s.slope * h, s.center_z_mm - s.slope * h) - s.radius_mm;
        EXPECT_NEAR(low.ride_bottom_mm, 150.0 * k_m, 0.5 * k_m);
        EXPECT_NEAR(high, 225.0 * k_m, 0.5 * k_m);
    }
}

TEST(SkateparkMapTest, MidlinePipesRunAlongTheSidesAndEndSixtySixMetresFromTheMiddle) {
    std::vector<StructurePrimitive> const pipes = upperArcs(false);
    ASSERT_EQ(pipes.size(), 4u);
    for (StructurePrimitive const& s : pipes) {
        PipeEnd const e = lowEnd(s);
        EXPECT_NEAR(std::abs(s.center_x_mm), 234.0 * k_m, 0.5 * k_m);
        EXPECT_NEAR(std::abs(e.y_mm), 66.0 * k_m, 1.0 * k_m);
        EXPECT_LT(std::abs(e.y_mm), std::abs(s.center_y_mm)) << "the low end faces the middle";
    }
}

}  // namespace
}  // namespace unbound
