/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_stalactite.map.ubd and maps/ubd_stalactite_s.map.ubd, checked against the
// Contract block of their generator (maps/ubd_stalactite_source/gen_stalactite.py) as one suite
// parametrised over a StalactiteSpec per map, which holds the values of the Contract table: one
// test per Contract line, then the rock, the point symmetry, the cave closure, the three ways, the
// crystals and the smoke runs (every suit spawned for both teams stands 100 ticks; every suit walks
// up the chute and through the ring's openings, and is held by its closed joints). Rock at a point
// is a non-crystal structure containing it or a solidIntervals interval holding its z; crystal
// blocks are not rock (their centres are tested against it).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/plan_shape.hpp"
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
#include "unbound/structure/layer_style.hpp"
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

struct P2 {
    double x;
    double y;
};

// The values of one map from the generator's Contract table (metres, degrees), plus the test's own
// choices marked as such.
struct StalactiteSpec {
    /// The test-name suffix.
    char const* name;
    char const* path;
    double half_extent;
    double roof;
    double outline_half;
    double corner_radius;
    double flag_y;
    double flag_z;
    double lip_floor_below;
    /// The "ceiling lower than over the flags" radius.
    double low_ceiling_r;
    double pool_r;
    double plateau_r_max;
    double plateau_z;
    double pool_floor;
    double centre_ceiling;
    double giant_r;
    double gangway_z;
    std::array<std::pair<P2, P2>, 4> gangway_legs;
    double lowest_min;
    double lowest_max;
    // Ramp: start, arc 1 centre and radius, S2, arc 2 centre and radius, arrival point, ray, A7,
    // A8.
    P2 ramp_start;
    P2 arc1_c;
    double arc1_r;
    P2 s2;
    P2 arc2_c;
    double arc2_r;
    P2 arrival;
    double ramp_deg;
    double a7_r;
    double a8_r;
    P2 chute_from;
    P2 chute_to;
    // Serpentine block x [serp_x0, serp_x1] from its south edge serp_y0 in 8 m strips; the spur.
    double serp_x0;
    double serp_x1;
    double serp_y0;
    int serp_strips;
    std::array<P2, 3> spur;
    double level_i_bound;
    int min_stones;
    int wide_per_half;
    /// Arcs with a closed joint: an arc of two stones joined by its walk-through joint has none.
    int closed_joint_arcs;
    double cliff_lo;
    double cliff_hi;
    double back_face_min;
    P2 wedge_centre;
    P2 wedge_apex;
    double wedge_bottom;
    /// The sight-line box rectangles and z band.
    double box_half_x;
    double box_y0;
    double box_y1;
    double box_z0;
    double box_z1;
    /// x0, x1, y0, y1.
    std::array<double, 4> bastion_rect;
    double zone_z0;
    double zone_z1;
    /// Per team, by the lattice rule; pairs_spawn is its square.
    int spawn_points;
    /// By the lattice rule on bastion_rect.
    int bastion_points;
    int pairs_bastion;
    int pairs_spawn;
    /// The back slope rows.
    double slope_y0;
    double slope_y1;
    /// The x walk.
    double slope_x_from;
    double slope_x_to;
    /// Rise = floor at rise_x_far minus floor at rise_x_near.
    double rise_x_far;
    double rise_x_near;
    double rise_min;
    double rise_max;
    P2 bay;
    P2 beside_chute;
    // R(theta) = plateau_r_scale (125 + 4 cos(2 theta + 0.5) + 2.5 cos(4 theta + 1.1)).
    double plateau_r_scale;
    // The test's own choices: the ring smokes start on the plateau at this radius, the chute smoke
    // at this x at the chute's foot.
    double walk_start_r;
    double chute_start_x;
};

constexpr StalactiteSpec k_stalactite{
    .name = "Stalactite",
    .path = "maps/ubd_stalactite.map.ubd",
    .half_extent = 450.0,
    .roof = 400.0,
    .outline_half = 430.0,
    .corner_radius = 50.0,
    .flag_y = 356.0,
    .flag_z = 280.0,
    .lip_floor_below = 180.0,
    .low_ceiling_r = 150.0,
    .pool_r = 30.0,
    .plateau_r_max = 109.0,
    .plateau_z = 105.0,
    .pool_floor = 102.0,
    .centre_ceiling = 108.0,
    .giant_r = 95.0,
    .gangway_z = 275.0,
    .gangway_legs = {{{{-56, -425}, {-325, -425}},
                      {{150, -425}, {380, -425}},
                      {{425, -380}, {425, -45}},
                      {{380, 0}, {289, 0}}}},
    .lowest_min = 25.0,
    .lowest_max = 28.5,
    .ramp_start = {-325.0, -425.0},
    .arc1_c = {-325.0, -365.0},
    .arc1_r = 60.0,
    .s2 = {-385.0, -308.88},
    .arc2_c = {-235.0, -308.88},
    .arc2_r = 150.0,
    .arrival = {-310.0, -178.98},
    .ramp_deg = -150.0,
    .a7_r = 135.0,
    .a8_r = 108.0,
    .chute_from = {289.0, 0.0},
    .chute_to = {102.0, 0.0},
    .serp_x0 = 40.0,
    .serp_x1 = 150.0,
    .serp_y0 = -373.0,
    .serp_strips = 8,
    .spur = {{{45.0, -313.0}, {0.0, -123.0}, {0.0, -98.0}}},
    .level_i_bound = 274.95,
    .min_stones = 60,
    .wide_per_half = 4,
    .closed_joint_arcs = 6,
    .cliff_lo = 170.0,
    .cliff_hi = 205.0,
    .back_face_min = 204.5,
    .wedge_centre = {0.0, -430.0},
    .wedge_apex = {0.0, -425.0},
    .wedge_bottom = 274.0,
    .box_half_x = 31.0,
    .box_y0 = 352.0,
    .box_y1 = 370.0,
    .box_z0 = 268.0,
    .box_z1 = 280.0,
    .bastion_rect = {-56.0, 40.0, -430.0, -365.0},
    .zone_z0 = 270.0,
    .zone_z1 = 285.0,
    .spawn_points = 67,
    .bastion_points = 40,
    .pairs_bastion = 4428,
    .pairs_spawn = 4489,
    .slope_y0 = -360.0,
    .slope_y1 = -315.0,
    .slope_x_from = -397.5,
    .slope_x_to = -429.0,
    .rise_x_far = -420.0,
    .rise_x_near = -385.0,
    .rise_min = 14.0,
    .rise_max = 27.0,
    .bay = {-218.0, -245.0},
    .beside_chute = {-397.0, -120.0},
    .plateau_r_scale = 0.9,
    .walk_start_r = 100.0,
    .chute_start_x = 125.0,
};

constexpr StalactiteSpec k_stalactite_s{
    .name = "StalactiteS",
    .path = "maps/ubd_stalactite_s.map.ubd",
    .half_extent = 300.0,
    .roof = 300.0,
    .outline_half = 290.0,
    .corner_radius = 35.0,
    .flag_y = 237.0,
    .flag_z = 186.67,
    .lip_floor_below = 86.67,
    .low_ceiling_r = 100.0,
    .pool_r = 20.0,
    .plateau_r_max = 72.0,
    .plateau_z = 70.0,
    .pool_floor = 67.0,
    .centre_ceiling = 73.0,
    .giant_r = 63.0,
    .gangway_z = 183.33,
    .gangway_legs = {{{{-37, -285}, {-217, -285}},
                      {{100, -285}, {255, -285}},
                      {{285, -255}, {285, -30}},
                      {{255, 0}, {194, 0}}}},
    .lowest_min = 16.6,
    .lowest_max = 20.0,
    .ramp_start = {-217.0, -285.0},
    .arc1_c = {-217.0, -245.0},
    .arc1_r = 40.0,
    .s2 = {-257.0, -243.63},
    .arc2_c = {-197.0, -243.63},
    .arc2_r = 60.0,
    .arrival = {-235.57, -197.66},
    .ramp_deg = -140.0,
    .a7_r = 90.0,
    .a8_r = 72.0,
    .chute_from = {194.0, 0.0},
    .chute_to = {63.0, 0.0},
    .serp_x0 = 27.0,
    .serp_x1 = 100.0,
    .serp_y0 = -249.0,
    .serp_strips = 6,
    .spur = {{{32.0, -205.0}, {0.0, -82.0}, {0.0, -65.33}}},
    .level_i_bound = 183.28,
    .min_stones = 40,
    .wide_per_half = 3,
    .closed_joint_arcs = 4,
    .cliff_lo = 113.33,
    .cliff_hi = 136.67,
    .back_face_min = 136.17,
    .wedge_centre = {0.0, -290.0},
    .wedge_apex = {0.0, -285.0},
    .wedge_bottom = 182.33,
    .box_half_x = 21.0,
    .box_y0 = 233.0,
    .box_y1 = 251.0,
    .box_z0 = 174.67,
    .box_z1 = 186.67,
    .bastion_rect = {-37.0, 27.0, -290.0, -246.0},
    .zone_z0 = 178.33,
    .zone_z1 = 191.67,
    .spawn_points = 36,
    .bastion_points = 15,
    .pairs_bastion = 832,
    .pairs_spawn = 1296,
    .slope_y0 = -245.0,
    .slope_y1 = -244.0,
    .slope_x_from = -269.5,
    .slope_x_to = -291.0,
    .rise_x_far = -280.0,
    .rise_x_near = -257.0,
    .rise_min = 5.0,
    .rise_max = 12.6,
    .bay = {-145.33, -163.33},
    .beside_chute = {-264.67, -80.0},
    .plateau_r_scale = 0.6,
    .walk_start_r = 66.67,
    .chute_start_x = 83.33,
};

// The spec of the running test, set by the fixture.
StalactiteSpec const* g_spec = &k_stalactite;
StalactiteSpec const& spec() { return *g_spec; }

// The map of the running spec, loaded once per path.
GameMap const& stalactiteMap() {
    static std::map<std::string, GameMap> cache;
    auto it = cache.find(spec().path);
    if (it == cache.end()) it = cache.emplace(spec().path, loadMap(spec().path)).first;
    return it->second;
}

// googletest's printer hook: a spec prints as its map file.
void PrintTo(StalactiteSpec const& s, std::ostream* os) {  // NOLINT(readability-identifier-naming)
    *os << s.path;
}

class StalactiteMapTest : public ::testing::TestWithParam<StalactiteSpec> {
   protected:
    void SetUp() override { g_spec = &GetParam(); }
};

INSTANTIATE_TEST_SUITE_P(Maps, StalactiteMapTest, ::testing::Values(k_stalactite, k_stalactite_s),
                         [](::testing::TestParamInfo<StalactiteSpec> const& info) {
                             return std::string(info.param.name);
                         });

double layerAt(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(stalactiteMap(), layer, x_mm * mm, y_mm * mm)
        .height_mm.numerical_value_in(mm);
}
double floorAt(double x_m, double y_m) { return layerAt(k_floor, x_m * k_m, y_m * k_m); }
double ceilingAt(double x_m, double y_m) { return layerAt(k_ceiling, x_m * k_m, y_m * k_m); }

// Whether structure index i belongs to a crystal feature.
std::vector<bool> const& crystalStructureMask() {
    static std::map<std::string, std::vector<bool>> cache;
    auto it = cache.find(spec().path);
    if (it != cache.end()) return it->second;
    std::vector<bool> mask(stalactiteMap().structures.size(), false);
    for (MapFeature const& f : stalactiteMap().features) {
        if (f.look != FeatureLook::k_crystal) continue;
        for (std::uint32_t i = 0; i < f.structure_count; ++i) mask[f.first_structure + i] = true;
    }
    return cache.emplace(spec().path, std::move(mask)).first->second;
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

// Signed distance (m) to the cave outline: |x|, |y| <= the outline half with the corner radius;
// < 0 inside.
double outlineDistance(double x_m, double y_m) {
    double const inner = spec().outline_half - spec().corner_radius;
    double const qx = std::abs(x_m) - inner;
    double const qy = std::abs(y_m) - inner;
    double const ox = std::max(qx, 0.0);
    double const oy = std::max(qy, 0.0);
    return std::hypot(ox, oy) + std::min(std::max(qx, qy), 0.0) - spec().corner_radius;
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

// Appends the segment a -> b at 1 m steps (a excluded when `out` already ends there).
void appendSegment(std::vector<P2>& out, P2 a, P2 b) {
    double const len = std::hypot(b.x - a.x, b.y - a.y);
    int const n = std::max(1, static_cast<int>(std::ceil(len)));
    for (int i = out.empty() ? 0 : 1; i <= n; ++i) {
        double const t = static_cast<double>(i) / n;
        out.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
    }
}

// Appends the arc about c of radius r from angle a0 to a1 (radians) at steps of at most 1 m (the
// start excluded when `out` already ends there).
void appendArc(std::vector<P2>& out, P2 c, double r, double a0, double a1) {
    int const n = std::max(1, static_cast<int>(std::ceil(std::abs(a1 - a0) * r)));
    for (int i = out.empty() ? 0 : 1; i <= n; ++i) {
        double const a = a0 + (a1 - a0) * i / n;
        out.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
    }
}

// The ramp of the Construction: west from the start, arc 1 to heading north, north to S2, arc 2
// onto the arrival line at the arrival point, then along the ramp ray to A7 and A8. Steps of at
// most 1 m.
std::vector<P2> rampLine() {
    constexpr double k_pi_l = std::numbers::pi;
    StalactiteSpec const& sp = spec();
    std::vector<P2> out;
    appendArc(out, sp.arc1_c, sp.arc1_r, -k_pi_l / 2.0, -k_pi_l);
    appendSegment(out, out.back(), sp.s2);
    double const a_end = std::atan2(sp.arrival.y - sp.arc2_c.y, sp.arrival.x - sp.arc2_c.x);
    appendArc(out, sp.arc2_c, sp.arc2_r, k_pi_l, a_end);
    double const c = std::cos(sp.ramp_deg * k_pi_l / 180.0);
    double const sn = std::sin(sp.ramp_deg * k_pi_l / 180.0);
    appendSegment(out, out.back(), {sp.a7_r * c, sp.a7_r * sn});
    appendSegment(out, out.back(), {sp.a8_r * c, sp.a8_r * sn});
    return out;
}

std::vector<P2> chuteLine() {
    std::vector<P2> out;
    appendSegment(out, spec().chute_from, spec().chute_to);
    return out;
}

// Serpentine: strip i's centre y = serp_y0 + 4 + 8 i over x in [serp_x0, serp_x1], strip 0
// eastward, then alternating, each joined to the next across its end landing, then the spur.
std::vector<P2> serpentineLine() {
    StalactiteSpec const& sp = spec();
    std::vector<P2> out;
    for (int i = 0; i < sp.serp_strips; ++i) {
        double const y = sp.serp_y0 + 4.0 + 8.0 * i;
        bool const east = i % 2 == 0;
        P2 const a{east ? sp.serp_x0 : sp.serp_x1, y};
        P2 const b{east ? sp.serp_x1 : sp.serp_x0, y};
        if (out.empty()) {
            appendSegment(out, a, b);
        } else {
            appendSegment(out, out.back(), a);  // across the landing
            appendSegment(out, a, b);
        }
    }
    appendSegment(out, out.back(), sp.spur[0]);
    appendSegment(out, sp.spur[0], sp.spur[1]);
    appendSegment(out, sp.spur[1], sp.spur[2]);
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
    EXPECT_GE(floorAt(line.front().x, line.front().y), spec().level_i_bound * k_m)
        << name << " starts on level I";
    EXPECT_NEAR(floorAt(line.back().x, line.back().y), spec().plateau_z * k_m, 0.05 * k_m)
        << name << " ends on the plateau";
}

// --- Contract: extent, layers, roof ---

TEST_P(StalactiteMapTest, ExtentMatchesTheSpecWithOneMetreCellsAndThreeLayers) {
    GameMap const& map = stalactiteMap();
    double const h = spec().half_extent;
    EXPECT_NEAR(map.width_m, 2.0 * h, 1e-6);
    EXPECT_NEAR(map.depth_m, 2.0 * h, 1e-6);
    EXPECT_NEAR(map.cell_size_m, 1.0, 1e-9);
    EXPECT_EQ(map.layers.size(), 3u);
    PlayBoundsMm const b = effectivePlayBounds(map);
    EXPECT_NEAR(b.min_x_mm, -h * k_m, 1.0);
    EXPECT_NEAR(b.max_x_mm, h * k_m, 1.0);
    EXPECT_NEAR(b.min_y_mm, -h * k_m, 1.0);
    EXPECT_NEAR(b.max_y_mm, h * k_m, 1.0);
}

TEST_P(StalactiteMapTest, RoofIsFlatAtTheSpecHeightWithSolidRockDownToTheCeiling) {
    ASSERT_EQ(stalactiteMap().layers.size(), 3u);
    int failures = 0;
    double const h = spec().half_extent;
    for (double x = -h + 0.5; x <= h; x += 7.0) {
        for (double y = -h + 0.5; y <= h; y += 7.0) {
            double const r = layerAt(k_roof, x * k_m, y * k_m);
            double const c = ceilingAt(x, y);
            bool ok = std::abs(r - spec().roof * k_m) <= k_quant && c <= r;
            if (c < r - 0.1 * k_m) ok = ok && volumeSolid(x * k_m, y * k_m, (c + r) / 2.0);
            if (!ok && ++failures <= 10)
                ADD_FAILURE() << x << "," << y << ": C " << c << " R " << r;
        }
    }
    EXPECT_EQ(failures, 0);
}

TEST_P(StalactiteMapTest, TeamOneIsSouth) {
    ASSERT_NE(flagOf(1), nullptr);
    ASSERT_NE(flagOf(2), nullptr);
    EXPECT_LT(flagOf(1)->y_mm, 0.0);
    EXPECT_GT(flagOf(2)->y_mm, 0.0);
}

// --- Symmetry ---

TEST_P(StalactiteMapTest, FloorAndCeilingArePointSymmetricAboutTheCentre) {
    int failures = 0;
    double const h = spec().half_extent;
    for (double x = -h + 0.5; x <= h; x += 7.0) {
        for (double y = -h + 0.5; y <= h; y += 7.0) {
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

// Whether structure index i belongs to any feature's run.
std::vector<bool> const& featureStructureMask() {
    static std::map<std::string, std::vector<bool>> cache;
    auto it = cache.find(spec().path);
    if (it != cache.end()) return it->second;
    std::vector<bool> mask(stalactiteMap().structures.size(), false);
    for (MapFeature const& f : stalactiteMap().features) {
        for (std::uint32_t i = 0; i < f.structure_count; ++i) mask[f.first_structure + i] = true;
    }
    return cache.emplace(spec().path, std::move(mask)).first->second;
}

// The team an objective's point image belongs to: 1 and 2 swap, team 0 is its own image.
std::uint8_t imageTeam(std::uint8_t team) {
    if (team == 1) return 2;
    if (team == 2) return 1;
    return team;
}

TEST_P(StalactiteMapTest, StructuresObjectivesAndSpawnZonesPairUpAsPointImages) {
    GameMap const& map = stalactiteMap();
    for (StructurePrimitive const& s : map.structures) {
        bool found = std::ranges::any_of(map.structures, [&](StructurePrimitive const& o) {
            return o.kind == s.kind && std::abs(o.center_x_mm + s.center_x_mm) <= 1.0 &&
                   std::abs(o.center_y_mm + s.center_y_mm) <= 1.0 &&
                   std::abs(o.center_z_mm - s.center_z_mm) <= 1.0;
        });
        EXPECT_TRUE(found) << "structure at " << s.center_x_mm << "," << s.center_y_mm;
    }
    // The overhang boxes' solids are images of each other. Feature blocks (gates, stones, cliffs)
    // are paired by FeaturesOfRockAndCliffHaveTheirPointImage instead.
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructurePrimitive const& s = map.structures[i];
        if (s.kind != StructureKind::k_box || featureStructureMask()[i]) continue;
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

TEST_P(StalactiteMapTest, CrystalFeatureIPairsWithFeatureIPlus33AsItsImageWithSwappedColour) {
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

TEST_P(StalactiteMapTest, AtEveryGridSampleOutsideTheOutlineFloorEqualsCeiling) {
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

TEST_P(StalactiteMapTest, AtEveryGridSampleMoreThanOneCellInsideTheOutlineCeilingIsTwoMetresUp) {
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

TEST_P(StalactiteMapTest, FlagsStandOnTheMidlineAtTheSpecDistanceAndHeight) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double const sign = team == 1 ? -1.0 : 1.0;
        EXPECT_NEAR(f->x_mm, 0.0, 1.0);
        EXPECT_NEAR(f->y_mm, sign * spec().flag_y * k_m, 1.0);
        EXPECT_NEAR(f->z_mm, spec().flag_z * k_m, 1.0);
    }
}

TEST_P(StalactiteMapTest, EachFlagStandsOnAnOverhangTopReachingFourMetresPastItOverACliff) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double const in = f->y_mm < 0.0 ? 1.0 : -1.0;  // toward the centre
        // The top is at the flag's height under the flag and out to 4 m toward the centre.
        double const top = spec().flag_z * k_m;
        for (double d = 0.0; d <= 3.9 * k_m; d += 0.3 * k_m) {
            double const y = f->y_mm + in * d;
            EXPECT_TRUE(structureRock(f->x_mm, y, top - 0.05 * k_m)) << int{team} << " d " << d;
            EXPECT_FALSE(structureRock(f->x_mm, y, top + 0.05 * k_m)) << int{team} << " d " << d;
        }
        double const lip_y = f->y_mm + in * 4.1 * k_m;
        EXPECT_FALSE(structureRock(f->x_mm, lip_y, top - 0.05 * k_m))
            << int{team} << " ends at 4 m";
        // A deep drop under the lip.
        EXPECT_LT(layerAt(k_floor, f->x_mm, f->y_mm + in * 4.0 * k_m), spec().lip_floor_below * k_m)
            << int{team};
    }
}

TEST_P(StalactiteMapTest, CeilingAboveEachFlagIs29Point5To31MetresUp) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        MapObjective const* f = flagOf(team);
        ASSERT_NE(f, nullptr);
        double const gap = layerAt(k_ceiling, f->x_mm, f->y_mm) - f->z_mm;
        EXPECT_GE(gap, 29.5 * k_m) << int{team};
        EXPECT_LE(gap, 31.0 * k_m) << int{team};
    }
}

TEST_P(StalactiteMapTest, CeilingNearTheCentreIsLowerThanAboveEitherBaseFlag) {
    double highest = -std::numeric_limits<double>::infinity();
    double const r = spec().low_ceiling_r;
    int const n = static_cast<int>(r);
    for (int ix = -n; ix <= n; ++ix) {
        for (int iy = -n; iy <= n; ++iy) {
            if (std::hypot(ix, iy) > r) continue;
            highest = std::max(highest, ceilingAt(ix, iy));
        }
    }
    EXPECT_LT(highest, ceilingAt(0.0, -spec().flag_y));
    EXPECT_LT(highest, ceilingAt(0.0, spec().flag_y));
}

TEST_P(StalactiteMapTest, PlateauHeadroomIsAtLeast25MetresAcrossThePlateauBand) {
    int failures = 0;
    int checked = 0;
    forEveryGridSample([&](double x, double y) {
        double const r = std::hypot(x, y);
        if (r <= spec().pool_r || r > spec().plateau_r_max) return;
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
    return std::abs(x) <= spec().box_half_x && std::abs(y) >= spec().box_y0 &&
           std::abs(y) <= spec().box_y1;
}

// Ground: the floor, at least the box top (the flag height) inside a box rectangle.
double sightGround(double x, double y) {
    double const f = floorAt(x, y) / k_m;
    return inBoxRect(x, y) ? std::max(f, spec().box_z1) : f;
}

bool segmentClear(P3 a, P3 b) {
    int const n = static_cast<int>(std::floor(std::hypot(b.x - a.x, b.y - a.y, b.z - a.z)));
    for (int k = 1; k < n; ++k) {
        double const t = static_cast<double>(k) / n;
        double const x = a.x + (b.x - a.x) * t;
        double const y = a.y + (b.y - a.y) * t;
        double const z = a.z + (b.z - a.z) * t;
        if (z >= ceilingAt(x, y) / k_m || z <= floorAt(x, y) / k_m) return false;
        if (inBoxRect(x, y) && z >= spec().box_z0 && z <= spec().box_z1) return false;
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
    std::array<double, 4> const& r = spec().bastion_rect;
    appendLattice(out, r[0], r[1], r[2], r[3]);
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
    if (p.flag) {
        double const z = spec().flag_z;
        return {{p.at.x, p.at.y, z + 0.5}, {p.at.x, p.at.y, z + 1.5}, {p.at.x, p.at.y, z + 3.0}};
    }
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

TEST_P(StalactiteMapTest, AtMostOnePercentOfSpawnBastionAndFlagToBastionAndFlagPairsAreVisible) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::uint8_t const other = imageTeam(team);
        double const sign = team == 1 ? -1.0 : 1.0;
        std::vector<SightPoint> from = asPoints(spawnPoints(team));
        ASSERT_EQ(from.size(), static_cast<std::size_t>(spec().spawn_points)) << int{team};
        std::vector<SightPoint> const bastion = asPoints(bastionPoints(team));
        ASSERT_EQ(bastion.size(), static_cast<std::size_t>(spec().bastion_points));
        from.insert(from.end(), bastion.begin(), bastion.end());
        from.push_back({{0.0, sign * spec().flag_y}, true});
        std::vector<SightPoint> to = asPoints(bastionPoints(other));
        to.push_back({{0.0, -sign * spec().flag_y}, true});
        SightTally const t = countVisible(from, to);
        EXPECT_EQ(t.pairs, spec().pairs_bastion);
        EXPECT_LE(t.visible, t.pairs / 100) << "team " << int{team} << " sees " << t.visible;
    }
}

TEST_P(StalactiteMapTest, AtMostAQuarterOfSpawnToSpawnPairsAreVisible) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SightTally const t =
            countVisible(asPoints(spawnPoints(team)), asPoints(spawnPoints(imageTeam(team))));
        EXPECT_EQ(t.pairs, spec().pairs_spawn);
        EXPECT_LE(t.visible, t.pairs / 4) << "team " << int{team} << " sees " << t.visible;
    }
}

TEST_P(StalactiteMapTest, TeamZeroFlagStandsAtTheCentreOnThePoolFloor) {
    MapObjective const* f = flagOf(0);
    ASSERT_NE(f, nullptr);
    EXPECT_NEAR(f->x_mm, 0.0, 1.0);
    EXPECT_NEAR(f->y_mm, 0.0, 1.0);
    EXPECT_NEAR(f->z_mm, spec().pool_floor * k_m, 1.0);
}

TEST_P(StalactiteMapTest, CeilingAboveTheTeamZeroFlagIsSixMetresUp) {
    MapObjective const* f = flagOf(0);
    ASSERT_NE(f, nullptr);
    double const gap = layerAt(k_ceiling, f->x_mm, f->y_mm) - f->z_mm;
    EXPECT_NEAR(gap, 6.0 * k_m, 0.1 * k_m);
}

// --- Contract: modes and layer keys ---

TEST_P(StalactiteMapTest, OffersOneFlagAndTwoFlag) {
    EXPECT_TRUE(stalactiteMap().flag_modes.one_flag);
    EXPECT_TRUE(stalactiteMap().flag_modes.two_flag);
}

TEST_P(StalactiteMapTest, SpawnLayerAndOverviewLayerAreBothTheFloor) {
    EXPECT_EQ(stalactiteMap().spawn_layer, std::optional<std::uint32_t>{k_floor});
    EXPECT_EQ(stalactiteMap().overview_layer, std::optional<std::uint32_t>{k_floor});
}

// --- Contract: gangways ---

TEST_P(StalactiteMapTest, GangwayFloorIsTheSpecHeightAlongEveryCentrelineAtEveryMetre) {
    std::vector<std::pair<P2, P2>> lines(spec().gangway_legs.begin(), spec().gangway_legs.end());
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
            if (std::abs(z - spec().gangway_z * k_m) > 0.05 * k_m && ++failures <= 10) {
                ADD_FAILURE() << p.x << "," << p.y << ": " << z;
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

// --- Contract: level III, plateau, pool ---

TEST_P(StalactiteMapTest, LowestFloorInsideTheOutlineLiesInTheSpecBand) {
    double lowest = std::numeric_limits<double>::infinity();
    int const h = static_cast<int>(spec().half_extent);
    for (int ix = -h; ix <= h; ++ix) {
        for (int iy = -h; iy <= h; ++iy) {
            if (outlineDistance(ix, iy) >= 0.0) continue;
            lowest = std::min(lowest, floorAt(ix, iy));
        }
    }
    EXPECT_GE(lowest, spec().lowest_min * k_m);
    EXPECT_LE(lowest, spec().lowest_max * k_m);
}

TEST_P(StalactiteMapTest, PlateauFloorIsThePlateauHeightAcrossThePlateauBand) {
    int failures = 0;
    int const n = static_cast<int>(spec().plateau_r_max);
    for (int ix = -n; ix <= n; ++ix) {
        for (int iy = -n; iy <= n; ++iy) {
            double const r = std::hypot(ix, iy);
            if (r <= spec().pool_r || r > spec().plateau_r_max) continue;
            double const z = floorAt(ix, iy);
            if (std::abs(z - spec().plateau_z * k_m) > 0.05 * k_m && ++failures <= 10) {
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

TEST_P(StalactiteMapTest, PoolFloorRisesFromThePoolHeightAtTheCentreToThePlateauAtThePoolRadius) {
    StalactiteSpec const& sp = spec();
    EXPECT_NEAR(floorAt(0.0, 0.0), sp.pool_floor * k_m, 0.05 * k_m);
    EXPECT_EQ(countRayDrops(k_floor, sp.pool_r), 0);
    for (int k = 0; k < 8; ++k) {
        double const a = k * std::numbers::pi / 4.0;
        EXPECT_NEAR(floorAt(sp.pool_r * std::cos(a), sp.pool_r * std::sin(a)), sp.plateau_z * k_m,
                    0.05 * k_m)
            << k;
    }
}

TEST_P(StalactiteMapTest, GiantStalactiteTipIsThreeMetresOverThePoolAndTheCeilingRisesAwayFromIt) {
    EXPECT_NEAR(ceilingAt(0.0, 0.0), spec().centre_ceiling * k_m, 0.05 * k_m);
    EXPECT_EQ(countRayDrops(k_ceiling, spec().giant_r), 0);
    EXPECT_GT(ceilingAt(spec().giant_r, 0.0), ceilingAt(0.0, 0.0));
}

// --- Ways ---

TEST_P(StalactiteMapTest, RampIsWalkableUnderTwentyFiveMetresFromLevelOneToThePlateau) {
    std::vector<P2> south = rampLine();
    expectWay("ramp south", south);
    for (P2& p : south) p = {-p.x, -p.y};
    expectWay("ramp north", south);
}

TEST_P(StalactiteMapTest, ChuteIsWalkableUnderTwentyFiveMetresFromLevelOneToThePlateau) {
    std::vector<P2> line = chuteLine();
    expectWay("chute south", line);
    for (P2& p : line) p = {-p.x, -p.y};
    expectWay("chute north", line);
}

TEST_P(StalactiteMapTest,
       SerpentineAndSpurAreWalkableUnderTwentyFiveMetresFromLevelOneToThePlateau) {
    std::vector<P2> line = serpentineLine();
    expectWay("serpentine south", line);
    for (P2& p : line) p = {-p.x, -p.y};
    expectWay("serpentine north", line);
}

TEST_P(StalactiteMapTest, TheChuteIsTheSteepestWay) {
    double const chute = maxSlope(chuteLine());
    EXPECT_GT(chute, maxSlope(rampLine()));
    EXPECT_GT(chute, maxSlope(serpentineLine()));
}

// --- Crystals ---

TEST_P(StalactiteMapTest, ThereAre66CrystalFeaturesOfFourCapsuleBlocksEach) {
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

TEST_P(StalactiteMapTest, CrystalColoursAre21Core21DeepAnd24MercWithTeamsInTheirOwnHalf) {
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

TEST_P(StalactiteMapTest, EveryCrystalBlockCentreIsOutsideRockAndWithinOneAndAHalfRadiiOfIt) {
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

TEST_P(StalactiteMapTest, ThreeSpawnZonesPerTeamSpanTheSpecHeightsInTheirOwnHalf) {
    GameMap const& map = stalactiteMap();
    std::array<int, 3> count{};
    for (SpawnZone const& z : map.spawn_zones) {
        ASSERT_TRUE(z.team_id == 1 || z.team_id == 2);
        ++count[z.team_id];
        ASSERT_TRUE(z.z_span.has_value());
        EXPECT_NEAR(z.z_span->min_mm, spec().zone_z0 * k_m, 1.0);
        EXPECT_NEAR(z.z_span->max_mm, spec().zone_z1 * k_m, 1.0);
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

TEST_P(StalactiteMapTest, SmokeEverySuitSpawnedForEitherTeamStandsOnItsSpawnSurfaceFor100Ticks) {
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
                EXPECT_GE(surface, spec().zone_z0 * k_m) << "team " << int{team};
                EXPECT_LE(surface, spec().zone_z1 * k_m) << "team " << int{team};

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

TEST_P(StalactiteMapTest, SmokeEverySuitWalksUpTheChuteToLevelOneWithin4500Ticks) {
    GameMap const& map = stalactiteMap();
    double const x0 = spec().chute_start_x;
    // Level I: within a metre of the gangway floor.
    auto const level_i = static_cast<std::int64_t>(std::llround((spec().gangway_z - 1.0) * k_m));
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        course_dims::Maneuver m;
        m.suit = t;
        m.feet_x_mm = std::llround(x0 * k_m);
        m.feet_y_mm = 0;
        m.feet_z_mm = static_cast<std::int64_t>(std::llround(floorAt(x0, 0.0) + 0.5 * k_m));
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
        EXPECT_LT(samples.front().z_mm, level_i) << "starts on the plateau, below level I";
        std::int64_t top = std::numeric_limits<std::int64_t>::min();
        for (course_dims::Sample const& s : samples) top = std::max(top, s.z_mm);
        EXPECT_GE(top, level_i) << "suit " << static_cast<int>(t);
    }
}

// --- ring stones, gates and cliffs (rock and cliff features) ---

constexpr double k_pi = std::numbers::pi;

// The plateau radius R(theta) of the generator's Construction, m.
double plateauR(double theta) {
    return spec().plateau_r_scale *
           (125.0 + 4.0 * std::cos(2.0 * theta + 0.5) + 2.5 * std::cos(4.0 * theta + 1.1));
}

double degToRad(double deg) { return deg * k_pi / 180.0; }

// theta wrapped into [0, 2 pi).
double wrapPositive(double theta) {
    double const w = std::fmod(theta, 2.0 * k_pi);
    return w < 0.0 ? w + 2.0 * k_pi : w;
}

StructurePrimitive const& blockOf(MapFeature const& f, std::uint32_t i) {
    return stalactiteMap().structures[f.first_structure + i];
}

// A ring stone: a rock feature of one capsule tilted 90 degrees.
bool isStone(MapFeature const& f) {
    return f.look == FeatureLook::k_rock && f.structure_count == 1 &&
           blockOf(f, 0).kind == StructureKind::k_capsule &&
           std::abs(std::abs(blockOf(f, 0).pitch_rad) - k_pi / 2.0) < 1e-3;
}

// A gate: a rock feature of 18 blocks. Per upright (blocks 0..5, then 6..11) two crossed boxes and
// four corner cylinders (frustums with equal radii); then the lintel (12..17) as two crossed boxes
// and four edge capsules lying horizontal.
bool isGate(MapFeature const& f) {
    if (f.look != FeatureLook::k_rock || f.structure_count != 18) return false;
    for (std::uint32_t i = 0; i < 18; ++i) {
        StructureKind const want = i % 6 < 2 ? StructureKind::k_box
                                   : i < 12  ? StructureKind::k_frustum
                                             : StructureKind::k_capsule;
        StructurePrimitive const& b = blockOf(f, i);
        if (b.kind != want) return false;
        if (want == StructureKind::k_frustum && std::abs(b.top_radius_mm - b.radius_mm) > 1.0)
            return false;
        if (want == StructureKind::k_capsule && std::abs(std::abs(b.pitch_rad) - k_pi / 2.0) > 1e-3)
            return false;
    }
    return true;
}

bool isCliff(MapFeature const& f) { return f.look == FeatureLook::k_cliff; }

struct Stone {
    P2 a;  // axis ends, m
    P2 b;
    double radius_m;
    double angle;  // of the axis midpoint, radians
};

Stone stoneOf(MapFeature const& f) {
    StructurePrimitive const& s = blockOf(f, 0);
    // The axis lies along the yaw direction, half_z_mm * sin(pitch) out each way in plan.
    double const h = s.half_z_mm * std::sin(std::abs(s.pitch_rad)) / k_m;
    double const cx = s.center_x_mm / k_m;
    double const cy = s.center_y_mm / k_m;
    P2 const d{std::cos(s.yaw_rad) * h, std::sin(s.yaw_rad) * h};
    return {{cx - d.x, cy - d.y}, {cx + d.x, cy + d.y}, s.radius_mm / k_m, std::atan2(cy, cx)};
}

std::vector<Stone> stones() {
    std::vector<Stone> out;
    for (MapFeature const& f : stalactiteMap().features)
        if (isStone(f)) out.push_back(stoneOf(f));
    std::ranges::sort(out, {}, &Stone::angle);
    return out;
}

std::vector<MapFeature> gates() {
    std::vector<MapFeature> out;
    for (MapFeature const& f : stalactiteMap().features)
        if (isGate(f)) out.push_back(f);
    return out;
}

// A gate's angle: that of its lintel's first box (block 12) centre.
double gateAngle(MapFeature const& g) {
    return std::atan2(blockOf(g, 12).center_y_mm, blockOf(g, 12).center_x_mm);
}

double pointSegmentDistance(P2 p, P2 a, P2 b) {
    double const dx = b.x - a.x;
    double const dy = b.y - a.y;
    double const len2 = dx * dx + dy * dy;
    double t = len2 > 0.0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

double cross(P2 o, P2 a, P2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

double segmentSegmentDistance(P2 a, P2 b, P2 c, P2 d) {
    if (cross(a, b, c) * cross(a, b, d) < 0.0 && cross(c, d, a) * cross(c, d, b) < 0.0) return 0.0;
    return std::min({pointSegmentDistance(a, c, d), pointSegmentDistance(b, c, d),
                     pointSegmentDistance(c, a, b), pointSegmentDistance(d, a, b)});
}

// Plan distance (m) from p to a yawed box's footprint.
double pointBoxDistance(P2 p, StructurePrimitive const& s) {
    double const dx = p.x - s.center_x_mm / k_m;
    double const dy = p.y - s.center_y_mm / k_m;
    double const c = std::cos(s.yaw_rad);
    double const sn = std::sin(s.yaw_rad);
    double const lx = c * dx + sn * dy;
    double const ly = -sn * dx + c * dy;
    return std::hypot(std::max(std::abs(lx) - s.half_x_mm / k_m, 0.0),
                      std::max(std::abs(ly) - s.half_y_mm / k_m, 0.0));
}

// Plan distance (m) from a stone's axis to gate upright i's rounded footprint (box A, box B and the
// four corner discs), less the stone's radius.
double stoneUprightGap(Stone const& st, MapFeature const& g, std::uint32_t i) {
    double best = std::numeric_limits<double>::max();
    for (int k = 0; k <= 400; ++k) {
        double const t = k / 400.0;
        P2 const p{st.a.x + t * (st.b.x - st.a.x), st.a.y + t * (st.b.y - st.a.y)};
        best = std::min({best, pointBoxDistance(p, blockOf(g, 6 * i)),
                         pointBoxDistance(p, blockOf(g, 6 * i + 1))});
        for (std::uint32_t c = 2; c < 6; ++c) {
            StructurePrimitive const& d = blockOf(g, 6 * i + c);
            double const r = std::hypot(p.x - d.center_x_mm / k_m, p.y - d.center_y_mm / k_m) -
                             d.radius_mm / k_m;
            best = std::min(best, std::max(r, 0.0));
        }
    }
    return best - st.radius_m;
}

// A gate block's top, mm: a capsule's highest point, otherwise centre plus half height.
double blockTop(StructurePrimitive const& s) {
    if (s.kind == StructureKind::k_capsule)
        return s.center_z_mm + std::abs(s.half_z_mm * std::cos(s.pitch_rad)) + s.radius_mm;
    return s.center_z_mm + s.half_z_mm;
}

// Plan sample points of a gate block: a box's centre and corners, a frustum's centre and four
// points on its rim, a capsule's centre and both ends of its plan extent (axis half length plus
// radius along the axis).
std::vector<P2> gateBlockPlanPoints(StructurePrimitive const& s) {
    double const x0 = s.center_x_mm / k_m;
    double const y0 = s.center_y_mm / k_m;
    if (s.kind == StructureKind::k_frustum) {
        double const r = s.radius_mm / k_m;
        return {{x0, y0}, {x0 + r, y0}, {x0 - r, y0}, {x0, y0 + r}, {x0, y0 - r}};
    }
    if (s.kind == StructureKind::k_capsule) {
        double const h = (s.half_z_mm * std::sin(std::abs(s.pitch_rad)) + s.radius_mm) / k_m;
        P2 const d{std::cos(s.yaw_rad) * h, std::sin(s.yaw_rad) * h};
        return {{x0, y0}, {x0 + d.x, y0 + d.y}, {x0 - d.x, y0 - d.y}};
    }
    double const c = std::cos(s.yaw_rad);
    double const sn = std::sin(s.yaw_rad);
    double const x = s.center_x_mm / k_m;
    double const y = s.center_y_mm / k_m;
    std::vector<P2> out{{x, y}};
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            double const lx = sx * s.half_x_mm / k_m;
            double const ly = sy * s.half_y_mm / k_m;
            out.push_back({x + c * lx - sn * ly, y + sn * lx + c * ly});
        }
    }
    return out;
}

TEST_P(StalactiteMapTest, ThereAreSixGatesFourCliffsAndAnEvenRingOfAtLeastTheSpecStones) {
    int n_stones = 0;
    int n_gates = 0;
    int n_cliffs = 0;
    for (MapFeature const& f : stalactiteMap().features) {
        n_stones += isStone(f) ? 1 : 0;
        n_gates += isGate(f) ? 1 : 0;
        n_cliffs += isCliff(f) ? 1 : 0;
    }
    EXPECT_EQ(n_gates, 6);
    EXPECT_EQ(n_cliffs, 4);
    EXPECT_GE(n_stones, spec().min_stones);
    EXPECT_EQ(n_stones % 2, 0) << n_stones;
}

TEST_P(StalactiteMapTest, EveryRockAndCliffFeatureHasItsPointImage) {
    std::vector<MapFeature> const& fs = stalactiteMap().features;
    for (std::size_t i = 0; i < fs.size(); ++i) {
        MapFeature const& f = fs[i];
        if (f.look == FeatureLook::k_crystal) continue;
        bool const found = std::ranges::any_of(fs, [&](MapFeature const& g) {
            if (g.look != f.look || g.structure_count != f.structure_count) return false;
            for (std::uint32_t k = 0; k < f.structure_count; ++k) {
                StructurePrimitive const& a = blockOf(f, k);
                StructurePrimitive const& b = blockOf(g, k);
                if (a.kind != b.kind || std::abs(a.center_x_mm + b.center_x_mm) > 1.0 ||
                    std::abs(a.center_y_mm + b.center_y_mm) > 1.0 ||
                    std::abs(a.center_z_mm - b.center_z_mm) > 1.0) {
                    return false;
                }
            }
            return true;
        });
        EXPECT_TRUE(found) << "feature " << i;
    }
}

// The ring's arcs: runs of stone indices (into `ring`) between two gates, in increasing angle.
std::vector<std::vector<std::size_t>> ringArcs(std::vector<Stone> const& ring,
                                               std::vector<MapFeature> const& gs) {
    std::vector<std::size_t> starts;
    for (std::size_t k = 0; k < ring.size(); ++k) {
        Stone const& s0 = ring[k];
        Stone const& s1 = ring[(k + 1) % ring.size()];
        double const span = wrapPositive(s1.angle - s0.angle);
        if (std::ranges::any_of(gs, [&](MapFeature const& g) {
                return wrapPositive(gateAngle(g) - s0.angle) < span;
            })) {
            starts.push_back((k + 1) % ring.size());
        }
    }
    std::ranges::sort(starts);
    std::vector<std::vector<std::size_t>> arcs;
    for (std::size_t i = 0; i < starts.size(); ++i) {
        std::size_t const next = starts[(i + 1) % starts.size()];
        std::size_t len = (next + ring.size() - starts[i]) % ring.size();
        if (len == 0) len = ring.size();
        std::vector<std::size_t> arc;
        for (std::size_t j = 0; j < len; ++j) arc.push_back((starts[i] + j) % ring.size());
        arcs.push_back(arc);
    }
    return arcs;
}

// The plan gap (m) between two stones: the distance of their axes less both radii.
double stoneGap(Stone const& s0, Stone const& s1) {
    return segmentSegmentDistance(s0.a, s0.b, s1.a, s1.b) - s0.radius_m - s1.radius_m;
}

constexpr double k_closed_min = 0.049;  // the documented bands, one unit outside
constexpr double k_closed_max = 0.551;
constexpr double k_wide_min = 1.799;
constexpr double k_wide_max = 3.701;

TEST_P(StalactiteMapTest,
       RingStonesLieWithHorizontalAxesSevenTenthsOfAMetreOverThePlateauWithRadius075To125) {
    for (MapFeature const& f : stalactiteMap().features) {
        if (!isStone(f)) continue;
        StructurePrimitive const& s = blockOf(f, 0);
        EXPECT_NEAR(s.center_z_mm, (spec().plateau_z + 0.7) * k_m, 1.0)
            << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_GE(s.radius_mm, 0.75 * k_m);
        EXPECT_LE(s.radius_mm, 1.25 * k_m);
    }
}

TEST_P(StalactiteMapTest, EachArcsFirstAndLastStoneHaveRadius075To105) {
    std::vector<Stone> const ring = stones();
    std::vector<std::vector<std::size_t>> const arcs = ringArcs(ring, gates());
    ASSERT_EQ(arcs.size(), 6u);
    for (std::vector<std::size_t> const& arc : arcs) {
        ASSERT_FALSE(arc.empty());
        for (std::size_t const i : {arc.front(), arc.back()}) {
            EXPECT_GE(ring[i].radius_m, 0.75 - 0.001) << "stone at " << ring[i].angle;
            EXPECT_LE(ring[i].radius_m, 1.05 + 0.001) << "stone at " << ring[i].angle;
        }
    }
}

TEST_P(StalactiteMapTest, RingStoneMidpointsLieOneAndAHalfToFourAndAHalfMetresInsideThePlateau) {
    std::vector<Stone> const ring = stones();
    ASSERT_FALSE(ring.empty());
    for (Stone const& st : ring) {
        double const r = std::hypot((st.a.x + st.b.x) / 2.0, (st.a.y + st.b.y) / 2.0);
        double const rp = plateauR(st.angle);
        EXPECT_GE(r, rp - 4.5) << "stone at angle " << st.angle;
        EXPECT_LE(r, rp - 1.5) << "stone at angle " << st.angle;
    }
}

TEST_P(StalactiteMapTest, ConsecutiveRingStonesAreClosedOrWalkThroughWithTheSpecWalkThroughJoints) {
    std::vector<Stone> const ring = stones();
    std::vector<MapFeature> const gs = gates();
    std::vector<std::vector<std::size_t>> const arcs = ringArcs(ring, gs);
    ASSERT_EQ(arcs.size(), 6u);
    int pairs = 0;
    int wide_south = 0;
    int wide_north = 0;
    for (std::vector<std::size_t> const& arc : arcs) {
        int wide_on_arc = 0;
        for (std::size_t j = 0; j + 1 < arc.size(); ++j) {
            Stone const& s0 = ring[arc[j]];
            Stone const& s1 = ring[arc[j + 1]];
            ++pairs;
            double const gap = stoneGap(s0, s1);
            bool const closed = gap >= k_closed_min && gap <= k_closed_max;
            bool const wide = gap >= k_wide_min && gap <= k_wide_max;
            EXPECT_TRUE(closed || wide)
                << "stones at " << s0.angle << " and " << s1.angle << " gap " << gap;
            if (!wide) continue;
            ++wide_on_arc;
            if (s0.a.y + s0.b.y + s1.a.y + s1.b.y < 0.0) {
                ++wide_south;
            } else {
                ++wide_north;
            }
        }
        EXPECT_GE(wide_on_arc, 1) << "arc starting at " << ring[arc.front()].angle;
    }
    EXPECT_EQ(wide_south, spec().wide_per_half);
    EXPECT_EQ(wide_north, spec().wide_per_half);
    EXPECT_EQ(pairs + static_cast<int>(gs.size()), static_cast<int>(ring.size()))
        << "each gate separates exactly one pair of neighbouring stones";
}

TEST_P(StalactiteMapTest, EachArcsEndStonesLie5To40CentimetresFromTheirGatesRoundedUpright) {
    std::vector<Stone> const ring = stones();
    std::vector<MapFeature> const gs = gates();
    ASSERT_EQ(gs.size(), 6u);
    ASSERT_FALSE(ring.empty());
    for (MapFeature const& g : gs) {
        double const ga = gateAngle(g);
        // The last stone before the gate and the first after it, by angle.
        Stone const* before = &ring.front();
        Stone const* after = &ring.front();
        for (Stone const& st : ring) {
            if (wrapPositive(ga - st.angle) < wrapPositive(ga - before->angle)) before = &st;
            if (wrapPositive(st.angle - ga) < wrapPositive(after->angle - ga)) after = &st;
        }
        for (Stone const* st : {before, after}) {
            double const gap = std::min(stoneUprightGap(*st, g, 0), stoneUprightGap(*st, g, 1));
            EXPECT_LE(gap, 0.4) << "gate at " << ga << ", stone at " << st->angle;
            EXPECT_GE(gap, 0.049) << "gate at " << ga << ", stone at " << st->angle;
        }
    }
}

// The documented opening of the gate at angle a: 29 m ramp (on the spec's ramp ray), 20 m spur,
// 19 m chute (and images).
double expectedOpening(double a) {
    struct Entry {
        double deg;
        double opening_m;
    };
    double const ramp = spec().ramp_deg;
    std::array<Entry, 6> const k_entries{{{ramp, 29.0},
                                          {-90.0, 20.0},
                                          {0.0, 19.0},
                                          {ramp + 180.0, 29.0},
                                          {90.0, 20.0},
                                          {180.0, 19.0}}};
    auto off = [&](Entry const& e) {
        return std::abs(std::remainder(a - degToRad(e.deg), 2.0 * k_pi));
    };
    Entry best = k_entries[0];
    for (Entry const& e : k_entries)
        if (off(e) < off(best)) best = e;
    EXPECT_LT(off(best), degToRad(5.0)) << "gate at " << a << " is near none of the six entries";
    return best.opening_m;
}

// Half the extent of a yawed box's footprint along plan direction phi, m.
double halfExtentAlong(StructurePrimitive const& s, double phi) {
    return (std::abs(s.half_x_mm * std::cos(s.yaw_rad - phi)) +
            std::abs(s.half_y_mm * std::sin(s.yaw_rad - phi))) /
           k_m;
}

TEST_P(StalactiteMapTest, GateOpeningsAre29RampAnd20SpurAnd19ChuteMetresBetweenTheUprights) {
    std::vector<MapFeature> const gs = gates();
    ASSERT_EQ(gs.size(), 6u);
    for (MapFeature const& g : gs) {
        StructurePrimitive const& u0 = blockOf(g, 0);
        StructurePrimitive const& u1 = blockOf(g, 6);
        double const dx = (u1.center_x_mm - u0.center_x_mm) / k_m;
        double const dy = (u1.center_y_mm - u0.center_y_mm) / k_m;
        double const phi = std::atan2(dy, dx);
        double const opening =
            std::hypot(dx, dy) - halfExtentAlong(u0, phi) - halfExtentAlong(u1, phi);
        EXPECT_NEAR(opening, expectedOpening(gateAngle(g)), 0.01) << "gate at " << gateAngle(g);
    }
}

TEST_P(StalactiteMapTest, GateUprightTopsAndLintelBottomAre14AndLintelTop17MetresOverThePlateau) {
    std::vector<MapFeature> const gs = gates();
    ASSERT_EQ(gs.size(), 6u);
    double const plateau = spec().plateau_z;
    for (MapFeature const& g : gs) {
        for (std::uint32_t const i : {0u, 1u, 6u, 7u}) {
            StructurePrimitive const& u = blockOf(g, i);
            EXPECT_NEAR(u.center_z_mm + u.half_z_mm, (plateau + 14.0) * k_m, 1.0)
                << "gate at " << gateAngle(g);
        }
        // The lintel (blocks 12..17) spans 14..17 m over the plateau as a whole.
        double bottom = std::numeric_limits<double>::max();
        double top = std::numeric_limits<double>::lowest();
        for (std::uint32_t i = 12; i < 18; ++i) {
            StructurePrimitive const& l = blockOf(g, i);
            top = std::max(top, blockTop(l));
            bottom = std::min(bottom, l.center_z_mm - (blockTop(l) - l.center_z_mm));
        }
        EXPECT_NEAR(bottom, (plateau + 14.0) * k_m, 1.0) << "gate at " << gateAngle(g);
        EXPECT_NEAR(top, (plateau + 17.0) * k_m, 1.0) << "gate at " << gateAngle(g);
    }
}

TEST_P(StalactiteMapTest, CeilingIsAtLeastFiveMetresAboveEveryGateBlock) {
    std::vector<MapFeature> const gs = gates();
    ASSERT_EQ(gs.size(), 6u);
    for (MapFeature const& g : gs) {
        for (std::uint32_t i = 0; i < 18; ++i) {
            StructurePrimitive const& s = blockOf(g, i);
            double const top = blockTop(s);
            for (P2 const p : gateBlockPlanPoints(s)) {
                EXPECT_GE(ceilingAt(p.x, p.y), top + 5.0 * k_m - 1.0) << p.x << "," << p.y;
            }
        }
    }
}

TEST_P(StalactiteMapTest, CliffsLieInTheSpecBandOverFloorInThatBand) {
    double const lo = spec().cliff_lo * k_m;
    double const hi = spec().cliff_hi * k_m;
    int n = 0;
    for (MapFeature const& f : stalactiteMap().features) {
        if (!isCliff(f)) continue;
        ++n;
        for (std::uint32_t i = 0; i < f.structure_count; ++i) {
            StructurePrimitive const& s = blockOf(f, i);
            EXPECT_GE(s.center_z_mm - s.half_z_mm, lo - 1.0);
            EXPECT_LE(s.center_z_mm + s.half_z_mm, hi + 1.0);
            if (s.kind != StructureKind::k_frustum) continue;
            double const fl = floorAt(s.center_x_mm / k_m, s.center_y_mm / k_m);
            EXPECT_GE(fl, lo) << s.center_x_mm << "," << s.center_y_mm;
            EXPECT_LE(fl, hi) << s.center_x_mm << "," << s.center_y_mm;
        }
    }
    EXPECT_EQ(n, 4);
}

// Each cliff's line through its points (its block centres, in order) offset 4.5 m to both sides,
// sampled every 0.25 m: the back face is the side toward the gangway (the higher floor).
TEST_P(StalactiteMapTest, CliffBackFacesDieIntoTheWallAndFrontFacesStandOnTheFloor) {
    constexpr double k_half_width = 4.5;
    int n = 0;
    for (MapFeature const& f : stalactiteMap().features) {
        if (!isCliff(f)) continue;
        ++n;
        std::vector<P2> pts;
        for (std::uint32_t i = 0; i < f.structure_count; ++i)
            pts.push_back({blockOf(f, i).center_x_mm / k_m, blockOf(f, i).center_y_mm / k_m});
        ASSERT_GE(pts.size(), 2u);
        // The back side: the one whose offset floor is higher at the band's middle segment.
        std::size_t const mid = (pts.size() - 1) / 2;
        auto normal_of = [&](std::size_t i) {
            double const dx = pts[i + 1].x - pts[i].x;
            double const dy = pts[i + 1].y - pts[i].y;
            double const len = std::hypot(dx, dy);
            return P2{-dy / len, dx / len};
        };
        P2 const nm = normal_of(mid);
        P2 const cm{(pts[mid].x + pts[mid + 1].x) / 2.0, (pts[mid].y + pts[mid + 1].y) / 2.0};
        double const side = floorAt(cm.x + k_half_width * nm.x, cm.y + k_half_width * nm.y) >
                                    floorAt(cm.x - k_half_width * nm.x, cm.y - k_half_width * nm.y)
                                ? 1.0
                                : -1.0;
        for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
            P2 const nn = normal_of(i);
            double const len = std::hypot(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
            int const steps = static_cast<int>(std::ceil(len / 0.25));
            for (int k = 0; k <= steps; ++k) {
                double const t = static_cast<double>(k) / steps;
                P2 const p{pts[i].x + t * (pts[i + 1].x - pts[i].x),
                           pts[i].y + t * (pts[i + 1].y - pts[i].y)};
                double const back =
                    floorAt(p.x + side * k_half_width * nn.x, p.y + side * k_half_width * nn.y);
                double const front =
                    floorAt(p.x - side * k_half_width * nn.x, p.y - side * k_half_width * nn.y);
                EXPECT_GE(back, spec().back_face_min * k_m - 1.0)
                    << "back face at " << p.x << "," << p.y;
                EXPECT_GE(front, spec().cliff_lo * k_m - 1.0)
                    << "front face at " << p.x << "," << p.y;
            }
        }
    }
    EXPECT_EQ(n, 4);
}

// A 600-tick forward walk by suit t from feet on the plateau at the spec's walk start radius on
// theta, heading theta.
std::vector<course_dims::Sample> walkOutward(suit::SuitType t, double theta) {
    course_dims::Maneuver m;
    m.suit = t;
    double const x = spec().walk_start_r * std::cos(theta);
    double const y = spec().walk_start_r * std::sin(theta);
    m.feet_x_mm = std::llround(x * k_m);
    m.feet_y_mm = std::llround(y * k_m);
    m.feet_z_mm = std::llround(floorAt(x, y) + 0.5 * k_m);
    long long const yaw = std::llround(theta / (2.0 * k_pi) * 65536.0);
    m.yaw = static_cast<std::uint16_t>(((yaw % 65536) + 65536) % 65536);
    m.max_ticks = 600;
    return course_dims::runScripted(stalactiteMap(), m,
                                    [&](std::int32_t, course_dims::Sample const&) {
                                        PlayerInputState in;
                                        in.controls.view_yaw = m.yaw;
                                        in.controls.move_forward = true;
                                        return in;
                                    });
}

double farthestRadiusM(std::vector<course_dims::Sample> const& samples) {
    double r = 0.0;
    for (course_dims::Sample const& s : samples) {
        r = std::max(r, std::hypot(static_cast<double>(s.x_mm), static_cast<double>(s.y_mm)) / k_m);
    }
    return r;
}

TEST_P(StalactiteMapTest, SmokeEverySuitWalksOutThroughTheRampGate) {
    double const theta = degToRad(spec().ramp_deg);
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::vector<course_dims::Sample> const samples = walkOutward(t, theta);
        ASSERT_FALSE(samples.empty());
        EXPECT_GE(farthestRadiusM(samples), plateauR(theta) + 2.0)
            << "suit " << static_cast<int>(t);
    }
}

TEST_P(StalactiteMapTest,
       RingStoneUndersidesSink5To55CentimetresAndTopsRise145To195CentimetresOverThePlateau) {
    double const p = spec().plateau_z;
    for (MapFeature const& f : stalactiteMap().features) {
        if (!isStone(f)) continue;
        StructurePrimitive const& s = blockOf(f, 0);
        double const under = s.center_z_mm - s.radius_mm;
        double const top = s.center_z_mm + s.radius_mm;
        EXPECT_GE(under, (p - 0.55) * k_m - 1.0) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_LE(under, (p - 0.05) * k_m + 1.0) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_GE(top, (p + 1.45) * k_m - 1.0) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_LE(top, (p + 1.95) * k_m + 1.0) << s.center_x_mm << "," << s.center_y_mm;
    }
}

// The plan angle of a point, radians.
double angleOf(P2 p) { return std::atan2(p.y, p.x); }

// The axis end of `st` nearer to point q.
P2 nearerEnd(Stone const& st, P2 q) {
    return std::hypot(st.a.x - q.x, st.a.y - q.y) <= std::hypot(st.b.x - q.x, st.b.y - q.y) ? st.a
                                                                                            : st.b;
}

// The angle of a joint: that of the midpoint of the two stones' facing axis ends.
double jointAngle(Stone const& s0, Stone const& s1) {
    P2 const m0 = nearerEnd(s0, {(s1.a.x + s1.b.x) / 2.0, (s1.a.y + s1.b.y) / 2.0});
    P2 const m1 = nearerEnd(s1, {(s0.a.x + s0.b.x) / 2.0, (s0.a.y + s0.b.y) / 2.0});
    return angleOf({(m0.x + m1.x) / 2.0, (m0.y + m1.y) / 2.0});
}

// Per arc, the angle of one joint (consecutive non-gated pair) picked from the map: when `wide`
// every walk-through joint (gap over 1 m); otherwise the closed joint (gap under 1 m) whose angle
// lies nearest `frac` of the way along the arc (by stone index), on every arc that has one.
std::vector<double> jointAngles(bool wide, double frac) {
    std::vector<Stone> const ring = stones();
    std::vector<double> out;
    for (std::vector<std::size_t> const& arc : ringArcs(ring, gates())) {
        std::optional<std::size_t> best;
        double const target = frac * static_cast<double>(arc.size() - 1);
        for (std::size_t j = 0; j + 1 < arc.size(); ++j) {
            bool const is_wide = stoneGap(ring[arc[j]], ring[arc[j + 1]]) > 1.0;
            if (is_wide != wide) continue;
            if (wide) {
                out.push_back(jointAngle(ring[arc[j]], ring[arc[j + 1]]));
                continue;
            }
            auto off = [&](std::size_t k) {
                return std::abs(static_cast<double>(k) + 0.5 - target);
            };
            if (!best || off(j) < off(*best)) best = j;
        }
        if (best) out.push_back(jointAngle(ring[arc[*best]], ring[arc[*best + 1]]));
    }
    return out;
}

TEST_P(StalactiteMapTest, SmokeEverySuitWalksOutThroughEveryWalkThroughJoint) {
    std::vector<double> const joints = jointAngles(true, 0.0);
    ASSERT_EQ(joints.size(), static_cast<std::size_t>(2 * spec().wide_per_half));
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double const theta : joints) {
            std::vector<course_dims::Sample> const samples = walkOutward(t, theta);
            ASSERT_FALSE(samples.empty());
            EXPECT_GE(farthestRadiusM(samples), plateauR(theta) + 2.0)
                << "suit " << static_cast<int>(t) << " at " << theta << " rad";
        }
    }
}

TEST_P(StalactiteMapTest, SmokeEverySuitWalkingOutMidArcIsHeldByTheRing) {
    std::vector<double> const joints = jointAngles(false, 0.5);
    ASSERT_EQ(joints.size(), static_cast<std::size_t>(spec().closed_joint_arcs))
        << "one closed joint per arc that has one";
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double const theta : joints) {
            std::vector<course_dims::Sample> const samples = walkOutward(t, theta);
            ASSERT_FALSE(samples.empty());
            EXPECT_LT(farthestRadiusM(samples), plateauR(theta) - 1.5)
                << "suit " << static_cast<int>(t) << " at " << theta << " rad";
        }
    }
}

TEST_P(StalactiteMapTest, SmokeEverySuitWalkingAtAStoneJointOnEachArcIsHeldByTheRing) {
    std::vector<double> const joints = jointAngles(false, 0.25);
    ASSERT_EQ(joints.size(), static_cast<std::size_t>(spec().closed_joint_arcs))
        << "one closed joint per arc that has one";
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double const theta : joints) {
            std::vector<course_dims::Sample> const samples = walkOutward(t, theta);
            ASSERT_FALSE(samples.empty());
            EXPECT_LT(farthestRadiusM(samples), plateauR(theta) - 1.5)
                << "suit " << static_cast<int>(t) << " at " << theta << " rad";
        }
    }
}

TEST_P(StalactiteMapTest, SmokeEverySuitWalkingAtAnEndStoneNotchOfEachGateTypeIsHeldByTheRing) {
    std::vector<Stone> const ring = stones();
    ASSERT_FALSE(ring.empty());
    int checked = 0;
    for (MapFeature const& g : gates()) {
        double const ga = gateAngle(g);
        if (ga > 0.01 || ga < -3.0)
            continue;  // the south gates (ramp, spur, chute) are one of each type
        Stone const* before = &ring.front();
        for (Stone const& st : ring)
            if (wrapPositive(ga - st.angle) < wrapPositive(ga - before->angle)) before = &st;
        StructurePrimitive const& up =
            stoneUprightGap(*before, g, 0) <= stoneUprightGap(*before, g, 1) ? blockOf(g, 0)
                                                                             : blockOf(g, 6);
        P2 const upright{up.center_x_mm / k_m, up.center_y_mm / k_m};
        P2 const end = nearerEnd(*before, upright);
        // Aim at the notch centre: (radius + 1.15) / 2 m past the axis end along the ring tangent
        // toward the upright (the arc edge sits 1.15 m outside the upright's outer face).
        double const re = std::hypot(end.x, end.y);
        P2 tangent{-end.y / re, end.x / re};
        if (tangent.x * (upright.x - end.x) + tangent.y * (upright.y - end.y) < 0.0)
            tangent = {-tangent.x, -tangent.y};
        double const d = (before->radius_m + 1.15) / 2.0;
        double const theta = angleOf({end.x + d * tangent.x, end.y + d * tangent.y});
        ++checked;
        for (suit::SuitType const t :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            std::vector<course_dims::Sample> const samples = walkOutward(t, theta);
            ASSERT_FALSE(samples.empty());
            EXPECT_LT(farthestRadiusM(samples), plateauR(theta) - 1.5)
                << "suit " << static_cast<int>(t) << " gate at " << ga;
        }
    }
    EXPECT_EQ(checked, 3);
}

// --- wedge, back slope, ramp heading, feature order ---

// A wedge: a rock feature of one box.
bool isWedge(MapFeature const& f) {
    return f.look == FeatureLook::k_rock && f.structure_count == 1 &&
           blockOf(f, 0).kind == StructureKind::k_box;
}

std::vector<MapFeature> wedges() {
    std::vector<MapFeature> out;
    for (MapFeature const& f : stalactiteMap().features)
        if (isWedge(f)) out.push_back(f);
    return out;
}

// The plan corners (m) of a yawed box.
std::array<P2, 4> boxCorners(StructurePrimitive const& s) {
    std::vector<P2> const pts = gateBlockPlanPoints(s);  // centre, then the four corners
    return {pts[1], pts[2], pts[3], pts[4]};
}

TEST_P(StalactiteMapTest, TwoWedgesCentredOnTheBackWallPointTheirApexAtEachFlag) {
    std::vector<MapFeature> const ws = wedges();
    ASSERT_EQ(ws.size(), 2u);
    for (MapFeature const& w : ws) {
        StructurePrimitive const& b = blockOf(w, 0);
        double const sign = b.center_y_mm < 0.0 ? -1.0 : 1.0;  // south -1
        // The spec holds the south wedge; sign -1 is south.
        EXPECT_NEAR(b.center_x_mm, -sign * spec().wedge_centre.x * k_m, 1.0);
        EXPECT_NEAR(b.center_y_mm, -sign * spec().wedge_centre.y * k_m, 1.0);
        // The apex: the footprint corner nearest the centre of the map.
        std::array<P2, 4> const cs = boxCorners(b);
        P2 apex = cs[0];
        for (P2 const& c : cs)
            if (std::abs(c.y) < std::abs(apex.y)) apex = c;
        EXPECT_NEAR(apex.x, -sign * spec().wedge_apex.x, 0.01);
        EXPECT_NEAR(apex.y, -sign * spec().wedge_apex.y, 0.01);
        EXPECT_NEAR(b.center_z_mm - b.half_z_mm, spec().wedge_bottom * k_m, 1.0);
    }
    EXPECT_LT(blockOf(ws[0], 0).center_y_mm * blockOf(ws[1], 0).center_y_mm, 0.0)
        << "one wedge per half";
}

TEST_P(StalactiteMapTest, EachWedgesTopIsAboveTheCeilingAtEveryGridSampleInItsFootprintInTheCave) {
    std::vector<MapFeature> const ws = wedges();
    ASSERT_EQ(ws.size(), 2u);
    for (MapFeature const& w : ws) {
        StructurePrimitive const& b = blockOf(w, 0);
        double const top = b.center_z_mm + b.half_z_mm;
        int inside = 0;
        forEveryGridSample([&](double x, double y) {
            if (std::abs(x - b.center_x_mm / k_m) > 8.0 || std::abs(y - b.center_y_mm / k_m) > 8.0)
                return;
            if (pointBoxDistance({x, y}, b) > 0.0 || outlineDistance(x, y) > 0.0) return;
            ++inside;
            EXPECT_GT(top, ceilingAt(x, y)) << x << "," << y;
        });
        EXPECT_GT(inside, 0);
    }
}

// The wedge takes the wall's tone: its fill lies on the mix from the ceiling layer's fill toward
// the ceiling layer's fade colour (0.003 for the 3-decimal rounding).
TEST_P(StalactiteMapTest, EachWedgesFillIsTheCeilingLayersFillFadedTowardItsFadeColour) {
    LayerStyle const& ceil = stalactiteMap().layers[k_ceiling].style;
    LayerRgba const& a = ceil.fill_color;
    LayerRgba const& c = ceil.fade_color;
    ASSERT_GT(std::abs(c.r - a.r) + std::abs(c.g - a.g) + std::abs(c.b - a.b), 0.01f)
        << "the ceiling layer fades to a different colour";
    std::vector<MapFeature> const ws = wedges();
    ASSERT_EQ(ws.size(), 2u);
    for (MapFeature const& w : ws) {
        LayerRgba const& f = blockOf(w, 0).style.fill_color;
        // The mix parameter t from the largest-moving channel, then every channel on the line.
        std::array<float, 3> const from{a.r, a.g, a.b};
        std::array<float, 3> const to{c.r, c.g, c.b};
        std::array<float, 3> const got{f.r, f.g, f.b};
        std::size_t k = 0;
        for (std::size_t i = 1; i < 3; ++i)
            if (std::abs(to[i] - from[i]) > std::abs(to[k] - from[k])) k = i;
        double const t = (got[k] - from[k]) / (to[k] - from[k]);
        EXPECT_GE(t, -0.01);
        EXPECT_LE(t, 1.01);
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(got[i], from[i] + t * (to[i] - from[i]), 0.003) << "channel " << i;
    }
}

TEST_P(StalactiteMapTest, NoSpawnZonePointLiesWithinTwoMetresOfAWedgeFootprint) {
    GameMap const& map = stalactiteMap();
    std::vector<MapFeature> const ws = wedges();
    ASSERT_EQ(ws.size(), 2u);
    for (SpawnZone const& z : map.spawn_zones) {
        RegionAabbMm const bb = planShapeAabbMm(z.footprint, map.region_points);
        int failures = 0;
        for (double x = bb.min_x_mm; x <= bb.max_x_mm; x += 0.5 * k_m) {
            for (double y = bb.min_y_mm; y <= bb.max_y_mm; y += 0.5 * k_m) {
                if (!pointInPlanShape(map, z.footprint, x, y)) continue;
                for (MapFeature const& w : ws) {
                    double const d = pointBoxDistance({x / k_m, y / k_m}, blockOf(w, 0));
                    if (d < 2.0 && ++failures <= 10)
                        ADD_FAILURE() << "team " << int{z.team_id} << " zone point " << x << ","
                                      << y << " is " << d << " m from a wedge";
                }
            }
        }
    }
}

TEST_P(StalactiteMapTest, BackSlopeBehindTheRampNorthLegNeverFallsAndRisesInTheSpecBand) {
    StalactiteSpec const& sp = spec();
    for (double const sign : {1.0, -1.0}) {  // south, then the image
        for (double y = sp.slope_y0; y <= sp.slope_y1; y += 1.0) {
            double prev = floorAt(sign * sp.slope_x_from, sign * y);
            for (double x = sp.slope_x_from - 1.0; x >= sp.slope_x_to; x -= 1.0) {
                double const z = floorAt(sign * x, sign * y);
                EXPECT_GE(z, prev - 0.01 * k_m) << sign * x << "," << sign * y;
                prev = z;
            }
            double const rise =
                floorAt(sign * sp.rise_x_far, sign * y) - floorAt(sign * sp.rise_x_near, sign * y);
            EXPECT_GE(rise, sp.rise_min * k_m) << "y " << sign * y;
            EXPECT_LE(rise, sp.rise_max * k_m) << "y " << sign * y;
        }
    }
}

TEST_P(StalactiteMapTest, TheRampOnlyTurnsRight) {
    std::vector<P2> const line = rampLine();
    ASSERT_GE(line.size(), 3u);
    for (std::size_t i = 2; i < line.size(); ++i) {
        double const h0 = std::atan2(line[i - 1].y - line[i - 2].y, line[i - 1].x - line[i - 2].x);
        double const h1 = std::atan2(line[i].y - line[i - 1].y, line[i].x - line[i - 1].x);
        double const turn = std::remainder(h1 - h0, 2.0 * k_pi);  // > 0 is a left turn
        EXPECT_LE(turn, degToRad(0.01)) << "at " << line[i - 1].x << "," << line[i - 1].y;
    }
}

TEST_P(StalactiteMapTest, FeaturesRunCrystalsThenSouthStonesGatesCliffsAndWedgeThenTheirImages) {
    std::vector<MapFeature> const& fs = stalactiteMap().features;
    ASSERT_GT(fs.size(), k_crystal_features);
    for (std::size_t i = 0; i < k_crystal_features; ++i)
        EXPECT_EQ(fs[i].look, FeatureLook::k_crystal) << i;
    std::size_t const rest = fs.size() - k_crystal_features;
    ASSERT_EQ(rest % 2, 0u);
    std::size_t const half = rest / 2;
    // Per half: the stones (in increasing angle from the chute image's gate), 3 gates, 2 cliffs,
    // the wedge.
    ASSERT_GT(half, 6u);
    std::size_t const n_stones = half - 6;
    for (int h = 0; h < 2; ++h) {
        std::size_t const base = k_crystal_features + h * half;
        double const sign = h == 0 ? 1.0 : -1.0;  // multiplies a north-half coordinate to south
        auto south_angle = [&](StructurePrimitive const& s) {
            return std::atan2(sign * s.center_y_mm, sign * s.center_x_mm);
        };
        double prev = -k_pi - 1e-9;
        for (std::size_t i = 0; i < n_stones; ++i) {
            MapFeature const& f = fs[base + i];
            ASSERT_TRUE(isStone(f)) << base + i;
            double const a = south_angle(blockOf(f, 0));
            EXPECT_LT(a, 0.01) << "stone " << base + i << " lies in the south half (as image)";
            EXPECT_GT(a, prev) << "stone " << base + i;
            prev = a;
        }
        std::array<double, 3> const gate_deg{spec().ramp_deg, -90.0, 0.0};
        for (std::size_t k = 0; k < 3; ++k) {
            MapFeature const& f = fs[base + n_stones + k];
            ASSERT_TRUE(isGate(f)) << base + n_stones + k;
            double const a = south_angle(blockOf(f, 12));
            EXPECT_NEAR(std::remainder(a - degToRad(gate_deg[k]), 2.0 * k_pi), 0.0, degToRad(0.5))
                << "gate " << k << " of half " << h;
        }
        MapFeature const& west = fs[base + n_stones + 3];
        MapFeature const& east = fs[base + n_stones + 4];
        ASSERT_TRUE(isCliff(west));
        ASSERT_TRUE(isCliff(east));
        EXPECT_LT(sign * blockOf(west, 0).center_x_mm, 0.0) << "west cliff first";
        EXPECT_GT(sign * blockOf(east, 0).center_x_mm, 0.0);
        MapFeature const& wedge = fs[base + n_stones + 5];
        ASSERT_TRUE(isWedge(wedge));
        EXPECT_LT(sign * blockOf(wedge, 0).center_y_mm, 0.0);
    }
}

// The lowest floor sample (m) on a 1 m grid within radius_m of (x, y).
double lowestFloorWithinM(double x, double y, double radius_m) {
    double low = std::numeric_limits<double>::max();
    for (double dx = -radius_m; dx <= radius_m; dx += 1.0) {
        for (double dy = -radius_m; dy <= radius_m; dy += 1.0) {
            if (std::hypot(dx, dy) > radius_m) continue;
            low = std::min(low, floorAt(x + dx, y + dy) / k_m);
        }
    }
    return low;
}

TEST_P(StalactiteMapTest, TheBayInsideTheRampsUAndItsImageHoldABowlBelow35Metres) {
    P2 const b = spec().bay;
    EXPECT_LT(lowestFloorWithinM(b.x, b.y, 20.0), 35.0);
    EXPECT_LT(lowestFloorWithinM(-b.x, -b.y, 20.0), 35.0);
}

TEST_P(StalactiteMapTest, FloorBesideTheChuteHillAndItsImageIsBowlFloorBelow35Metres) {
    P2 const b = spec().beside_chute;
    EXPECT_LT(floorAt(b.x, b.y) / k_m, 35.0);
    EXPECT_LT(floorAt(-b.x, -b.y) / k_m, 35.0);
}

}  // namespace

}  // namespace unbound
