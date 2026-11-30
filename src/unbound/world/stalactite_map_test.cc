// The baked maps/ubd_stalactite.ubdmap, checked against the Contract block of its generator
// (maps/ubd_stalactite_source/gen_stalactite.py): one test per Contract line, then the rock, the
// point symmetry, the cave closure, the three ways, the crystals and two smoke runs (every suit
// spawned for both teams stands 100 ticks; every suit walks up the chute). Rock at a point is a
// non-crystal structure containing it or a solidIntervals interval holding its z; crystal blocks
// are not rock (their centres are tested against it).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_m = 1000.0;    // mm per m
constexpr double k_quant = 11.0;  // one 10 mm height step plus float, mm
constexpr std::size_t k_floor = 0;
constexpr std::size_t k_ceiling = 1;
constexpr std::size_t k_roof = 2;
constexpr std::size_t k_crystal_features = 66;
constexpr std::size_t k_half_features = 33;

GameMap const& stalactiteMap() {
    static GameMap const k_map = loadMap("maps/ubd_stalactite.ubdmap");
    return k_map;
}

double layerAt(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(stalactiteMap(), layer, x_mm * mm, y_mm * mm)
        .height_mm.numerical_value_in(mm);
}
double floorAt(double x_m, double y_m) { return layerAt(k_floor, x_m * k_m, y_m * k_m); }
double ceilingAt(double x_m, double y_m) { return layerAt(k_ceiling, x_m * k_m, y_m * k_m); }

// Whether structure index i belongs to a crystal feature.
std::vector<bool> const& crystalStructureMask() {
    static std::vector<bool> const k_mask = [] {
        std::vector<bool> mask(stalactiteMap().structures.size(), false);
        for (MapFeature const& f : stalactiteMap().features) {
            if (f.look != FeatureLook::k_crystal) continue;
            for (std::uint32_t i = 0; i < f.structure_count; ++i)
                mask[f.first_structure + i] = true;
        }
        return mask;
    }();
    return k_mask;
}

bool structureRock(double x_mm, double y_mm, double z_mm) {
    std::vector<StructurePrimitive> const& s = stalactiteMap().structures;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (!crystalStructureMask()[i] && structureContainsPoint(s[i], {x_mm, y_mm, z_mm})) {
            return true;
        }
    }
    return false;
}

bool intervalsHold(std::vector<SolidInterval> const& column, double z_mm) {
    return std::ranges::any_of(column, [&](SolidInterval const& iv) {
        bool const above_lower = !iv.lower || iv.lower->height_mm.numerical_value_in(mm) <= z_mm;
        bool const below_upper = !iv.upper || z_mm <= iv.upper->height_mm.numerical_value_in(mm);
        return above_lower && below_upper;
    });
}

bool volumeSolid(double x_mm, double y_mm, double z_mm) {
    return intervalsHold(solidIntervals(stalactiteMap(), x_mm * mm, y_mm * mm), z_mm);
}

bool rockAt(double x_mm, double y_mm, double z_mm) {
    return structureRock(x_mm, y_mm, z_mm) || volumeSolid(x_mm, y_mm, z_mm);
}

// Signed distance (m) to the cave outline: |x|, |y| <= 430 m with corner radius 50 m; < 0 inside.
double outlineDistance(double x_m, double y_m) {
    double const qx = std::abs(x_m) - 380.0;
    double const qy = std::abs(y_m) - 380.0;
    double const ox = std::max(qx, 0.0);
    double const oy = std::max(qy, 0.0);
    return std::hypot(ox, oy) + std::min(std::max(qx, qy), 0.0) - 50.0;
}

MapObjective const* flagOf(std::uint8_t team) {
    for (MapObjective const& o : stalactiteMap().objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand && o.team_id == team) return &o;
    }
    return nullptr;
}

std::vector<MapFeature> crystalFeatures() {
    std::vector<MapFeature> out;
    for (MapFeature const& f : stalactiteMap().features) {
        if (f.look == FeatureLook::k_crystal) out.push_back(f);
    }
    return out;
}

// --- the ways: walked lines at 1 m ---

struct P2 {
    double x;
    double y;
};

// Appends the segment a -> b at 1 m steps (a excluded when `out` already ends there).
void appendSegment(std::vector<P2>& out, P2 a, P2 b) {
    double const len = std::hypot(b.x - a.x, b.y - a.y);
    int const n = std::max(1, static_cast<int>(std::ceil(len)));
    for (int i = out.empty() ? 0 : 1; i <= n; ++i) {
        double const t = static_cast<double>(i) / n;
        out.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
    }
}

// The ramp's uniform Catmull-Rom with end tangents P1 - P0 and P8 - P7, resampled at 1 m of arc.
std::vector<P2> rampLine() {
    constexpr std::array<P2, 9> k_p{{{-160, -412},
                                     {-285, -392},
                                     {-355, -330},
                                     {-372, -245},
                                     {-335, -185},
                                     {-245, -165},
                                     {-160, -145},
                                     {-104, -104},
                                     {-85, -85}}};
    std::array<P2, 9> m{};
    m[0] = {k_p[1].x - k_p[0].x, k_p[1].y - k_p[0].y};
    m[8] = {k_p[8].x - k_p[7].x, k_p[8].y - k_p[7].y};
    for (std::size_t i = 1; i < 8; ++i) {
        m[i] = {(k_p[i + 1].x - k_p[i - 1].x) / 2.0, (k_p[i + 1].y - k_p[i - 1].y) / 2.0};
    }
    std::vector<P2> dense;
    for (std::size_t i = 0; i < 8; ++i) {
        for (int k = 0; k < 2000; ++k) {
            double const t = k / 2000.0;
            double const t2 = t * t;
            double const t3 = t2 * t;
            double const h00 = 2 * t3 - 3 * t2 + 1;
            double const h10 = t3 - 2 * t2 + t;
            double const h01 = -2 * t3 + 3 * t2;
            double const h11 = t3 - t2;
            dense.push_back(
                {h00 * k_p[i].x + h10 * m[i].x + h01 * k_p[i + 1].x + h11 * m[i + 1].x,
                 h00 * k_p[i].y + h10 * m[i].y + h01 * k_p[i + 1].y + h11 * m[i + 1].y});
        }
    }
    dense.push_back(k_p[8]);
    std::vector<P2> out{dense.front()};
    double carried = 0.0;
    for (std::size_t i = 1; i < dense.size(); ++i) {
        carried += std::hypot(dense[i].x - dense[i - 1].x, dense[i].y - dense[i - 1].y);
        if (carried >= 1.0) {
            out.push_back(dense[i]);
            carried = 0.0;
        }
    }
    if (std::hypot(out.back().x - dense.back().x, out.back().y - dense.back().y) > 1e-9) {
        out.push_back(dense.back());
    }
    return out;
}

std::vector<P2> chuteLine() {
    std::vector<P2> out;
    appendSegment(out, {289, 0}, {115, 0});
    return out;
}

// Serpentine: strip i's centre y = -369 + 8 i over x in [40, 150], strip 0 eastward, then
// alternating, each joined to the next across its end landing, then the spur.
std::vector<P2> serpentineLine() {
    std::vector<P2> out;
    for (int i = 0; i < 8; ++i) {
        double const y = -369.0 + 8.0 * i;
        bool const east = i % 2 == 0;
        P2 const a{east ? 40.0 : 150.0, y};
        P2 const b{east ? 150.0 : 40.0, y};
        if (out.empty()) {
            appendSegment(out, a, b);
        } else {
            appendSegment(out, out.back(), a);  // across the landing
            appendSegment(out, a, b);
        }
    }
    appendSegment(out, out.back(), {45, -313});
    appendSegment(out, {45, -313}, {0, -135});
    appendSegment(out, {0, -135}, {0, -110});
    return out;
}

// Largest step slope (radians) along a walked line; the floor in metres.
double maxSlope(std::vector<P2> const& line) {
    double worst = 0.0;
    for (std::size_t i = 1; i < line.size(); ++i) {
        double const run = std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
        if (run < 1e-6) continue;
        double const rise =
            (floorAt(line[i].x, line[i].y) - floorAt(line[i - 1].x, line[i - 1].y)) / k_m;
        worst = std::max(worst, std::atan2(std::abs(rise), run));
    }
    return worst;
}

void expectWay(char const* name, std::vector<P2> const& line) {
    ASSERT_GE(line.size(), 2u) << name;
    double const max_slope = std::acos(k_walk_support_cos);
    int failures = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        double const f = floorAt(line[i].x, line[i].y);
        double const c = ceilingAt(line[i].x, line[i].y);
        if (c - f < 25.0 * k_m - k_quant && ++failures <= 10) {
            ADD_FAILURE() << name << " clearance " << (c - f) << " at " << line[i].x << ","
                          << line[i].y;
        }
        if (i == 0) continue;
        double const run = std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
        if (run < 1e-6) continue;
        double const rise = (f - floorAt(line[i - 1].x, line[i - 1].y)) / k_m;
        if (std::atan2(std::abs(rise), run) >= max_slope && ++failures <= 10) {
            ADD_FAILURE() << name << " step " << rise << " m over " << run << " m at " << line[i].x
                          << "," << line[i].y;
        }
    }
    EXPECT_EQ(failures, 0) << name;
    EXPECT_GE(floorAt(line.front().x, line.front().y), 274.95 * k_m)
        << name << " starts on level I";
    EXPECT_NEAR(floorAt(line.back().x, line.back().y), 105.0 * k_m, 0.05 * k_m)
        << name << " ends on the plateau";
}

// --- Contract: extent, layers, roof ---

TEST(StalactiteMapTest, ExtentIs900MetresSquareWithOneMetreCellsAndThreeLayers) {
    GameMap const& map = stalactiteMap();
    EXPECT_NEAR(map.width_m, 900.0, 1e-6);
    EXPECT_NEAR(map.depth_m, 900.0, 1e-6);
    EXPECT_NEAR(map.cell_size_m, 1.0, 1e-9);
    EXPECT_EQ(map.layers.size(), 3u);
    PlayBoundsMm const b = effectivePlayBounds(map);
    EXPECT_NEAR(b.min_x_mm, -450.0 * k_m, 1.0);
    EXPECT_NEAR(b.max_x_mm, 450.0 * k_m, 1.0);
    EXPECT_NEAR(b.min_y_mm, -450.0 * k_m, 1.0);
    EXPECT_NEAR(b.max_y_mm, 450.0 * k_m, 1.0);
}

TEST(StalactiteMapTest, RoofIsFlatAtFourHundredMetresWithSolidRockDownToTheCeiling) {
    ASSERT_EQ(stalactiteMap().layers.size(), 3u);
    int failures = 0;
    for (double x = -449.5; x <= 450.0; x += 7.0) {
        for (double y = -449.5; y <= 450.0; y += 7.0) {
            double const r = layerAt(k_roof, x * k_m, y * k_m);
            double const c = ceilingAt(x, y);
            bool ok = std::abs(r - 400.0 * k_m) <= k_quant && c <= r;
            if (c < r - 0.1 * k_m) ok = ok && volumeSolid(x * k_m, y * k_m, (c + r) / 2.0);
            if (!ok && ++failures <= 10)
                ADD_FAILURE() << x << "," << y << ": C " << c << " R " << r;
        }
    }
    EXPECT_EQ(failures, 0);
}

TEST(StalactiteMapTest, TeamOneIsSouth) {
    ASSERT_NE(flagOf(1), nullptr);
    ASSERT_NE(flagOf(2), nullptr);
    EXPECT_LT(flagOf(1)->y_mm, 0.0);
    EXPECT_GT(flagOf(2)->y_mm, 0.0);
}

// --- Symmetry ---

TEST(StalactiteMapTest, FloorAndCeilingArePointSymmetricAboutTheCentre) {
    int failures = 0;
    for (double x = -449.5; x <= 450.0; x += 7.0) {
        for (double y = -449.5; y <= 450.0; y += 7.0) {
            for (std::size_t l : {k_floor, k_ceiling, k_roof}) {
                double const a = layerAt(l, x * k_m, y * k_m);
                double const b = layerAt(l, -x * k_m, -y * k_m);
                if (std::abs(a - b) > k_quant && ++failures <= 10) {
                    ADD_FAILURE() << "layer " << l << " at " << x << "," << y << ": " << a << " vs "
                                  << b;
                }
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

// The team an objective's point image belongs to: 1 and 2 swap, team 0 is its own image.
std::uint8_t imageTeam(std::uint8_t team) {
    if (team == 1) return 2;
    if (team == 2) return 1;
    return team;
}

TEST(StalactiteMapTest, StructuresObjectivesAndSpawnZonesPairUpAsPointImages) {
    GameMap const& map = stalactiteMap();
    for (StructurePrimitive const& s : map.structures) {
        bool found = std::ranges::any_of(map.structures, [&](StructurePrimitive const& o) {
            return o.kind == s.kind && std::abs(o.center_x_mm + s.center_x_mm) <= 1.0 &&
                   std::abs(o.center_y_mm + s.center_y_mm) <= 1.0 &&
                   std::abs(o.center_z_mm - s.center_z_mm) <= 1.0;
        });
        EXPECT_TRUE(found) << "structure at " << s.center_x_mm << "," << s.center_y_mm;
    }
    // The overhang boxes' solids are images of each other.
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind != StructureKind::k_box) continue;
        for (double dx = -40.0 * k_m; dx <= 40.0 * k_m; dx += 1.3 * k_m) {
            for (double dy = -15.0 * k_m; dy <= 15.0 * k_m; dy += 0.7 * k_m) {
                for (double dz = -8.0 * k_m; dz <= 8.0 * k_m; dz += 0.9 * k_m) {
                    double const x = s.center_x_mm + dx;
                    double const y = s.center_y_mm + dy;
                    double const z = s.center_z_mm + dz;
                    EXPECT_EQ(structureRock(x, y, z), structureRock(-x, -y, z))
                        << x << "," << y << "," << z;
                }
            }
        }
    }
    for (MapObjective const& o : map.objectives) {
        bool found = std::ranges::any_of(map.objectives, [&](MapObjective const& q) {
            return q.kind == o.kind && q.team_id == imageTeam(o.team_id) &&
                   std::abs(q.x_mm + o.x_mm) <= 1.0 && std::abs(q.y_mm + o.y_mm) <= 1.0 &&
                   std::abs(q.z_mm - o.z_mm) <= 1.0;
        });
        EXPECT_TRUE(found) << "objective of team " << int{o.team_id};
    }
    for (SpawnZone const& z : map.spawn_zones) {
        RegionAabbMm const a = planShapeAabbMm(z.footprint, map.region_points);
        bool found = std::ranges::any_of(map.spawn_zones, [&](SpawnZone const& q) {
            RegionAabbMm const b = planShapeAabbMm(q.footprint, map.region_points);
            return q.team_id != z.team_id && std::abs(b.min_x_mm + a.max_x_mm) <= 1.0 &&
                   std::abs(b.max_x_mm + a.min_x_mm) <= 1.0 &&
                   std::abs(b.min_y_mm + a.max_y_mm) <= 1.0 &&
                   std::abs(b.max_y_mm + a.min_y_mm) <= 1.0;
        });
        EXPECT_TRUE(found) << "spawn zone of team " << int{z.team_id};
    }
}

bool sameRgb(LayerRgba const& c, Color const& ref) {
    return std::abs(c.r - ref.r / 255.0f) <= 0.002f && std::abs(c.g - ref.g / 255.0f) <= 0.002f &&
           std::abs(c.b - ref.b / 255.0f) <= 0.002f;
}

// 1 team 1, 2 team 2, 0 MERC, -1 none of them.
int colourClass(MapFeature const& f) {
    LayerRgba const& c = stalactiteMap().structures[f.first_structure].style.fill_color;
    if (sameRgb(c, canonicalTeamColors(1).effect)) return 1;
    if (sameRgb(c, canonicalTeamColors(2).effect)) return 2;
    if (sameRgb(c, k_merc_colors.effect)) return 0;
    return -1;
}

TEST(StalactiteMapTest, CrystalFeatureIPairsWithFeatureIPlus33AsItsImageWithSwappedColour) {
    std::vector<MapFeature> const f = crystalFeatures();
    ASSERT_EQ(f.size(), k_crystal_features);
    std::vector<StructurePrimitive> const& s = stalactiteMap().structures;
    for (std::size_t i = 0; i < k_half_features; ++i) {
        MapFeature const& a = f[i];
        MapFeature const& b = f[i + k_half_features];
        ASSERT_EQ(a.structure_count, b.structure_count) << i;
        for (std::uint32_t k = 0; k < a.structure_count; ++k) {
            StructurePrimitive const& p = s[a.first_structure + k];
            StructurePrimitive const& q = s[b.first_structure + k];
            EXPECT_NEAR(q.center_x_mm, -p.center_x_mm, 1.0) << i << " block " << k;
            EXPECT_NEAR(q.center_y_mm, -p.center_y_mm, 1.0) << i << " block " << k;
            EXPECT_NEAR(q.center_z_mm, p.center_z_mm, 1.0) << i << " block " << k;
        }
        int const ca = colourClass(a);
        int const cb = colourClass(b);
        EXPECT_TRUE((ca == 1 && cb == 2) || (ca == 2 && cb == 1) || (ca == 0 && cb == 0))
            << i << ": " << ca << " vs " << cb;
    }
}

// --- Closure ---

// World coordinate (m) of grid sample `i` on an axis of `n` samples (centred grid, 1 m cells).
double gridSampleM(std::uint32_t i, std::uint32_t n) {
    return (static_cast<double>(i) - static_cast<double>(n - 1) / 2.0) *
           stalactiteMap().cell_size_m;
}

// Calls `check(x_m, y_m)` at every grid sample of the floor layer.
template <class F>
void forEveryGridSample(F&& check) {
    MapLayer const& l = stalactiteMap().layers[k_floor];
    for (std::uint32_t iy = 0; iy < l.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < l.grid_width; ++ix) {
            check(gridSampleM(ix, l.grid_width), gridSampleM(iy, l.grid_height));
        }
    }
}

TEST(StalactiteMapTest, AtEveryGridSampleOutsideTheOutlineFloorEqualsCeiling) {
    int failures = 0;
    int checked = 0;
    forEveryGridSample([&](double x, double y) {
        if (outlineDistance(x, y) <= 0.0) return;
        ++checked;
        double const gap = ceilingAt(x, y) - floorAt(x, y);
        if (std::abs(gap) > k_quant && ++failures <= 10)
            ADD_FAILURE() << x << "," << y << " gap " << gap;
    });
    EXPECT_GT(checked, 0);
    EXPECT_EQ(failures, 0);
}

TEST(StalactiteMapTest, AtEveryGridSampleMoreThanOneCellInsideTheOutlineCeilingIsTwoMetresUp) {
    int failures = 0;
    int checked = 0;
    double const cell = stalactiteMap().cell_size_m;
    forEveryGridSample([&](double x, double y) {
        if (outlineDistance(x, y) >= -cell) return;
        ++checked;
        double const gap = ceilingAt(x, y) - floorAt(x, y);
        if (gap < 2.0 * k_m - k_quant && ++failures <= 10)
            ADD_FAILURE() << x << "," << y << " gap " << gap;
    });
    EXPECT_GT(checked, 0);
    EXPECT_EQ(failures, 0);
}

// --- Contract: flag stands ---

TEST(StalactiteMapTest, FlagsStandAt280MetresOnTheMidline356MetresFromTheCentre) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double const sign = team == 1 ? -1.0 : 1.0;
        EXPECT_NEAR(f->x_mm, 0.0, 1.0);
        EXPECT_NEAR(f->y_mm, sign * 356.0 * k_m, 1.0);
        EXPECT_NEAR(f->z_mm, 280.0 * k_m, 1.0);
    }
}

TEST(StalactiteMapTest, EachFlagStandsOnAnOverhangTopReachingFourMetresPastItOverACliff) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double const in = f->y_mm < 0.0 ? 1.0 : -1.0;  // toward the centre
        // The top is at 280 m under the flag and out to 4 m toward the centre.
        for (double d = 0.0; d <= 3.9 * k_m; d += 0.3 * k_m) {
            double const y = f->y_mm + in * d;
            EXPECT_TRUE(structureRock(f->x_mm, y, 279.95 * k_m)) << int{team} << " d " << d;
            EXPECT_FALSE(structureRock(f->x_mm, y, 280.05 * k_m)) << int{team} << " d " << d;
        }
        double const lip_y = f->y_mm + in * 4.1 * k_m;
        EXPECT_FALSE(structureRock(f->x_mm, lip_y, 279.95 * k_m)) << int{team} << " ends at 4 m";
        // More than 100 m of drop under the lip.
        EXPECT_LT(layerAt(k_floor, f->x_mm, f->y_mm + in * 4.0 * k_m), 180.0 * k_m) << int{team};
    }
}

TEST(StalactiteMapTest, CeilingAboveEachFlagIs29Point5To31MetresUp) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double const gap = layerAt(k_ceiling, f->x_mm, f->y_mm) - f->z_mm;
        EXPECT_GE(gap, 29.5 * k_m) << int{team};
        EXPECT_LE(gap, 31.0 * k_m) << int{team};
    }
}

TEST(StalactiteMapTest, CeilingWithin150MetresOfTheCentreIsLowerThanAboveEitherBaseFlag) {
    double highest = -std::numeric_limits<double>::infinity();
    for (int ix = -150; ix <= 150; ++ix) {
        for (int iy = -150; iy <= 150; ++iy) {
            if (std::hypot(ix, iy) > 150.0) continue;
            highest = std::max(highest, ceilingAt(ix, iy));
        }
    }
    EXPECT_LT(highest, ceilingAt(0.0, -356.0));
    EXPECT_LT(highest, ceilingAt(0.0, 356.0));
}

TEST(StalactiteMapTest, PlateauHeadroomIsAtLeast25MetresBetween30And118MetresFromTheCentre) {
    int failures = 0;
    int checked = 0;
    forEveryGridSample([&](double x, double y) {
        double const r = std::hypot(x, y);
        if (r <= 30.0 || r > 118.0) return;
        ++checked;
        double const gap = ceilingAt(x, y) - floorAt(x, y);
        if (gap < 25.0 * k_m - k_quant && ++failures <= 10)
            ADD_FAILURE() << x << "," << y << " headroom " << gap;
    });
    EXPECT_GT(checked, 0);
    EXPECT_EQ(failures, 0);
}

// --- Contract: sight lines (metres throughout) ---

struct P3 {
    double x;
    double y;
    double z;
};

bool inBoxRect(double x, double y) {
    return std::abs(x) <= 31.0 && std::abs(y) >= 352.0 && std::abs(y) <= 370.0;
}

// Ground: the floor, at least 280 m inside a box rectangle.
double sightGround(double x, double y) {
    double const f = floorAt(x, y) / k_m;
    return inBoxRect(x, y) ? std::max(f, 280.0) : f;
}

bool segmentClear(P3 a, P3 b) {
    int const n = static_cast<int>(std::floor(std::hypot(b.x - a.x, b.y - a.y, b.z - a.z)));
    for (int k = 1; k < n; ++k) {
        double const t = static_cast<double>(k) / n;
        double const x = a.x + (b.x - a.x) * t;
        double const y = a.y + (b.y - a.y) * t;
        double const z = a.z + (b.z - a.z) * t;
        if (z >= ceilingAt(x, y) / k_m || z <= floorAt(x, y) / k_m) return false;
        if (inBoxRect(x, y) && z >= 268.0 && z <= 280.0) return false;
    }
    return true;
}

void appendLattice(std::vector<P2>& out, double x0, double x1, double y0, double y1) {
    int const nx = std::max(1, static_cast<int>(std::floor((x1 - x0) / 12.0)));
    int const ny = std::max(1, static_cast<int>(std::floor((y1 - y0) / 12.0)));
    for (int i = 0; i < nx; ++i) {
        for (int j = 0; j < ny; ++j) {
            out.push_back({x0 + (i + 0.5) * (x1 - x0) / nx, y0 + (j + 0.5) * (y1 - y0) / ny});
        }
    }
}

std::vector<P2> spawnPoints(std::uint8_t team) {
    std::vector<P2> out;
    GameMap const& map = stalactiteMap();
    for (SpawnZone const& z : map.spawn_zones) {
        if (z.team_id != team) continue;
        RegionAabbMm const b = planShapeAabbMm(z.footprint, map.region_points);
        appendLattice(out, b.min_x_mm / k_m, b.max_x_mm / k_m, b.min_y_mm / k_m, b.max_y_mm / k_m);
    }
    return out;
}

std::vector<P2> bastionPoints(std::uint8_t team) {
    std::vector<P2> out;
    appendLattice(out, -56.0, 40.0, -430.0, -365.0);
    if (team == 2) {
        for (P2& p : out) p = {-p.x, -p.y};
    }
    return out;
}

struct SightPoint {
    P2 at;
    bool flag;
};

P3 eyeOf(SightPoint const& p) { return {p.at.x, p.at.y, sightGround(p.at.x, p.at.y) + 2.0}; }

std::vector<P3> bodyOf(SightPoint const& p) {
    if (p.flag) return {{p.at.x, p.at.y, 280.5}, {p.at.x, p.at.y, 281.5}, {p.at.x, p.at.y, 283.0}};
    double const g = sightGround(p.at.x, p.at.y);
    return {{p.at.x, p.at.y, g + 1.0}, {p.at.x, p.at.y, g + 2.0}};
}

struct SightTally {
    int pairs = 0;
    int visible = 0;
};

SightTally countVisible(std::vector<SightPoint> const& from, std::vector<SightPoint> const& to) {
    SightTally t;
    for (SightPoint const& a : from) {
        P3 const eye = eyeOf(a);
        for (SightPoint const& b : to) {
            ++t.pairs;
            std::vector<P3> const body = bodyOf(b);
            if (std::ranges::any_of(body, [&](P3 const& q) { return segmentClear(eye, q); })) {
                ++t.visible;
            }
        }
    }
    return t;
}

std::vector<SightPoint> asPoints(std::vector<P2> const& pts) {
    std::vector<SightPoint> out;
    for (P2 const& p : pts) out.push_back({p, false});
    return out;
}

TEST(StalactiteMapTest, AtMostOnePercentOfSpawnBastionAndFlagToBastionAndFlagPairsAreVisible) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::uint8_t const other = imageTeam(team);
        double const sign = team == 1 ? -1.0 : 1.0;
        std::vector<SightPoint> from = asPoints(spawnPoints(team));
        ASSERT_EQ(from.size(), 72u) << int{team};
        std::vector<SightPoint> const bastion = asPoints(bastionPoints(team));
        ASSERT_EQ(bastion.size(), 40u);
        from.insert(from.end(), bastion.begin(), bastion.end());
        from.push_back({{0.0, sign * 356.0}, true});
        std::vector<SightPoint> to = asPoints(bastionPoints(other));
        to.push_back({{0.0, -sign * 356.0}, true});
        SightTally const t = countVisible(from, to);
        EXPECT_EQ(t.pairs, 4633);
        EXPECT_LE(t.visible, 46) << "team " << int{team} << " sees " << t.visible;
    }
}

TEST(StalactiteMapTest, AtMostAQuarterOfSpawnToSpawnPairsAreVisible) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SightTally const t =
            countVisible(asPoints(spawnPoints(team)), asPoints(spawnPoints(imageTeam(team))));
        EXPECT_EQ(t.pairs, 5184);
        EXPECT_LE(t.visible, 1296) << "team " << int{team} << " sees " << t.visible;
    }
}

TEST(StalactiteMapTest, TeamZeroFlagStandsAtTheCentreOnThePoolFloorAt102Metres) {
    MapObjective const* f = flagOf(0);
    ASSERT_NE(f, nullptr);
    EXPECT_NEAR(f->x_mm, 0.0, 1.0);
    EXPECT_NEAR(f->y_mm, 0.0, 1.0);
    EXPECT_NEAR(f->z_mm, 102.0 * k_m, 1.0);
}

TEST(StalactiteMapTest, CeilingAboveTheTeamZeroFlagIsSixMetresUp) {
    MapObjective const* f = flagOf(0);
    ASSERT_NE(f, nullptr);
    double const gap = layerAt(k_ceiling, f->x_mm, f->y_mm) - f->z_mm;
    EXPECT_NEAR(gap, 6.0 * k_m, 0.1 * k_m);
}

// --- Contract: modes and layer keys ---

TEST(StalactiteMapTest, OffersOneFlagAndTwoFlag) {
    EXPECT_TRUE(stalactiteMap().flag_modes.one_flag);
    EXPECT_TRUE(stalactiteMap().flag_modes.two_flag);
}

TEST(StalactiteMapTest, SpawnLayerAndOverviewLayerAreBothTheFloor) {
    EXPECT_EQ(stalactiteMap().spawn_layer, std::optional<std::uint32_t>{k_floor});
    EXPECT_EQ(stalactiteMap().overview_layer, std::optional<std::uint32_t>{k_floor});
}

// --- Contract: gangways ---

TEST(StalactiteMapTest, GangwayFloorIs275MetresAlongEveryCentrelineAtEveryMetre) {
    std::vector<std::pair<P2, P2>> lines = {
        {{-56, -425}, {-380, -425}},
        {{150, -425}, {380, -425}},
        {{425, -380}, {425, -45}},
        {{380, 0}, {289, 0}},
    };
    std::size_t const south = lines.size();
    for (std::size_t i = 0; i < south; ++i) {
        lines.push_back(
            {{-lines[i].first.x, -lines[i].first.y}, {-lines[i].second.x, -lines[i].second.y}});
    }
    int failures = 0;
    for (auto const& [a, b] : lines) {
        std::vector<P2> pts;
        appendSegment(pts, a, b);
        for (P2 const p : pts) {
            double const z = floorAt(p.x, p.y);
            if (std::abs(z - 275.0 * k_m) > 0.05 * k_m && ++failures <= 10) {
                ADD_FAILURE() << p.x << "," << p.y << ": " << z;
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

// --- Contract: level III, plateau, pool ---

TEST(StalactiteMapTest, LowestFloorInsideTheOutlineLiesBetween25And28Point5Metres) {
    double lowest = std::numeric_limits<double>::infinity();
    for (int ix = -450; ix <= 450; ++ix) {
        for (int iy = -450; iy <= 450; ++iy) {
            if (outlineDistance(ix, iy) >= 0.0) continue;
            lowest = std::min(lowest, floorAt(ix, iy));
        }
    }
    EXPECT_GE(lowest, 25.0 * k_m);
    EXPECT_LE(lowest, 28.5 * k_m);
}

TEST(StalactiteMapTest, PlateauFloorIs105MetresBetween30And118MetresFromTheCentre) {
    int failures = 0;
    for (int ix = -118; ix <= 118; ++ix) {
        for (int iy = -118; iy <= 118; ++iy) {
            double const r = std::hypot(ix, iy);
            if (r <= 30.0 || r > 118.0) continue;
            double const z = floorAt(ix, iy);
            if (std::abs(z - 105.0 * k_m) > 0.05 * k_m && ++failures <= 10) {
                ADD_FAILURE() << ix << "," << iy << ": " << z;
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

// Along 72 rays from the centre out to `r_max` m at 0.25 m steps, `layer` never drops by more
// than one quantisation step between samples.
int countRayDrops(std::size_t layer, double r_max) {
    int failures = 0;
    for (int k = 0; k < 72; ++k) {
        double const a = k * std::numbers::pi / 36.0;
        double prev = layerAt(layer, 0.0, 0.0);
        for (double r = 0.25; r <= r_max + 1e-9; r += 0.25) {
            double const z = layerAt(layer, r * std::cos(a) * k_m, r * std::sin(a) * k_m);
            if (z < prev - k_quant && ++failures <= 10) {
                ADD_FAILURE() << "layer " << layer << " ray " << k << " r " << r << ": " << z
                              << " after " << prev;
            }
            prev = std::max(prev, z);
        }
    }
    return failures;
}

TEST(StalactiteMapTest, PoolFloorIs102MetresAtTheCentreAndRisesTo105MetresAtThirtyMetres) {
    EXPECT_NEAR(floorAt(0.0, 0.0), 102.0 * k_m, 0.05 * k_m);
    EXPECT_EQ(countRayDrops(k_floor, 30.0), 0);
    for (int k = 0; k < 8; ++k) {
        double const a = k * std::numbers::pi / 4.0;
        EXPECT_NEAR(floorAt(30.0 * std::cos(a), 30.0 * std::sin(a)), 105.0 * k_m, 0.05 * k_m) << k;
    }
}

TEST(StalactiteMapTest, GiantStalactiteTipIsThreeMetresOverThePoolAndTheCeilingRisesAwayFromIt) {
    EXPECT_NEAR(ceilingAt(0.0, 0.0), 108.0 * k_m, 0.05 * k_m);
    EXPECT_EQ(countRayDrops(k_ceiling, 95.0), 0);
    EXPECT_GT(ceilingAt(95.0, 0.0), ceilingAt(0.0, 0.0));
}

// --- Ways ---

TEST(StalactiteMapTest, RampIsWalkableUnderTwentyFiveMetresFromLevelOneToThePlateau) {
    std::vector<P2> south = rampLine();
    expectWay("ramp south", south);
    for (P2& p : south) p = {-p.x, -p.y};
    expectWay("ramp north", south);
}

TEST(StalactiteMapTest, ChuteIsWalkableUnderTwentyFiveMetresFromLevelOneToThePlateau) {
    std::vector<P2> line = chuteLine();
    expectWay("chute south", line);
    for (P2& p : line) p = {-p.x, -p.y};
    expectWay("chute north", line);
}

TEST(StalactiteMapTest, SerpentineAndSpurAreWalkableUnderTwentyFiveMetresFromLevelOneToThePlateau) {
    std::vector<P2> line = serpentineLine();
    expectWay("serpentine south", line);
    for (P2& p : line) p = {-p.x, -p.y};
    expectWay("serpentine north", line);
}

TEST(StalactiteMapTest, TheChuteIsTheSteepestWay) {
    double const chute = maxSlope(chuteLine());
    EXPECT_GT(chute, maxSlope(rampLine()));
    EXPECT_GT(chute, maxSlope(serpentineLine()));
}

// --- Crystals ---

TEST(StalactiteMapTest, ThereAre66CrystalFeaturesOfFourCapsuleBlocksEach) {
    std::vector<MapFeature> const f = crystalFeatures();
    ASSERT_EQ(f.size(), k_crystal_features);
    for (MapFeature const& c : f) {
        ASSERT_EQ(c.structure_count, 4u);
        for (std::uint32_t k = 0; k < c.structure_count; ++k) {
            EXPECT_EQ(stalactiteMap().structures[c.first_structure + k].kind,
                      StructureKind::k_capsule);
        }
    }
}

TEST(StalactiteMapTest, CrystalColoursAre21Core21DeepAnd24MercWithTeamsInTheirOwnHalf) {
    std::vector<MapFeature> const f = crystalFeatures();
    ASSERT_EQ(f.size(), k_crystal_features);
    std::array<int, 3> count{};
    std::vector<StructurePrimitive> const& s = stalactiteMap().structures;
    for (MapFeature const& c : f) {
        int const cls = colourClass(c);
        ASSERT_GE(cls, 0) << "feature at structure " << c.first_structure;
        ++count[static_cast<std::size_t>(cls)];
        for (std::uint32_t k = 0; k < c.structure_count; ++k) {
            double const y = s[c.first_structure + k].center_y_mm;
            if (cls == 1) EXPECT_LT(y, 0.0);
            if (cls == 2) EXPECT_GT(y, 0.0);
        }
    }
    EXPECT_EQ(count[1], 21);
    EXPECT_EQ(count[2], 21);
    EXPECT_EQ(count[0], 24);
}

TEST(StalactiteMapTest, EveryCrystalBlockCentreIsOutsideRockAndWithinOneAndAHalfRadiiOfIt) {
    std::vector<std::array<double, 3>> dirs;
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dz = -1; dz <= 1; ++dz) {
                if (dx == 0 && dy == 0 && dz == 0) continue;
                double const n = std::sqrt(dx * dx + dy * dy + dz * dz);
                dirs.push_back({dx / n, dy / n, dz / n});
            }
        }
    }
    ASSERT_EQ(dirs.size(), 26u);
    std::vector<StructurePrimitive> const& s = stalactiteMap().structures;
    for (MapFeature const& c : crystalFeatures()) {
        for (std::uint32_t k = 0; k < c.structure_count; ++k) {
            StructurePrimitive const& b = s[c.first_structure + k];
            EXPECT_FALSE(rockAt(b.center_x_mm, b.center_y_mm, b.center_z_mm))
                << b.center_x_mm << "," << b.center_y_mm << "," << b.center_z_mm;
            double const reach = 1.5 * b.radius_mm;
            bool const near = std::ranges::any_of(dirs, [&](std::array<double, 3> const& u) {
                return rockAt(b.center_x_mm + reach * u[0], b.center_y_mm + reach * u[1],
                              b.center_z_mm + reach * u[2]);
            });
            EXPECT_TRUE(near) << b.center_x_mm << "," << b.center_y_mm << "," << b.center_z_mm;
        }
    }
}

// --- Contract: spawn zones ---

TEST(StalactiteMapTest, ThreeSpawnZonesPerTeamSpan270To285MetresInTheirOwnHalf) {
    GameMap const& map = stalactiteMap();
    std::array<int, 3> count{};
    for (SpawnZone const& z : map.spawn_zones) {
        ASSERT_TRUE(z.team_id == 1 || z.team_id == 2);
        ++count[z.team_id];
        ASSERT_TRUE(z.z_span.has_value());
        EXPECT_NEAR(z.z_span->min_mm, 270.0 * k_m, 1.0);
        EXPECT_NEAR(z.z_span->max_mm, 285.0 * k_m, 1.0);
        RegionAabbMm const b = planShapeAabbMm(z.footprint, map.region_points);
        if (z.team_id == 1) {
            EXPECT_LT(b.max_y_mm, 0.0);
        } else {
            EXPECT_GT(b.min_y_mm, 0.0);
        }
    }
    EXPECT_EQ(count[1], 3);
    EXPECT_EQ(count[2], 3);
}

// --- Smoke ---

TEST(StalactiteMapTest, SmokeEverySuitSpawnedForEitherTeamStandsOnItsSpawnSurfaceFor100Ticks) {
    GameMap const& map = stalactiteMap();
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
                EXPECT_GE(surface, 270.0 * k_m) << "team " << int{team};
                EXPECT_LE(surface, 285.0 * k_m) << "team " << int{team};

                WorldState world;
                world.rules.constraint = freeHeading();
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

TEST(StalactiteMapTest, SmokeEverySuitWalksUpTheChuteToLevelOneWithin4500Ticks) {
    GameMap const& map = stalactiteMap();
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        course_dims::Maneuver m;
        m.suit = t;
        m.feet_x_mm = 125000;
        m.feet_y_mm = 0;
        m.feet_z_mm = static_cast<std::int64_t>(std::llround(floorAt(125.0, 0.0) + 0.5 * k_m));
        m.yaw = 0;
        m.max_ticks = 4500;
        std::vector<course_dims::Sample> const samples =
            course_dims::runScripted(map, m, [&](std::int32_t, course_dims::Sample const&) {
                PlayerInputState in;
                in.controls.view_yaw = m.yaw;
                in.controls.move_forward = true;
                return in;
            });
        ASSERT_FALSE(samples.empty());
        EXPECT_LT(samples.front().z_mm, 274000) << "starts on the plateau, below level I";
        std::int64_t top = std::numeric_limits<std::int64_t>::min();
        for (course_dims::Sample const& s : samples) top = std::max(top, s.z_mm);
        EXPECT_GE(top, 274000) << "suit " << static_cast<int>(t);
    }
}

}  // namespace
}  // namespace unbound
