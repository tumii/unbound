/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/course_dims/landings.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"

// course_dims/landings.hpp: the contact probe's landings, terrain maps, runs and tables, per the
// header's own docs. No measured value of the damage rule is asserted.
namespace unbound::course_dims {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

GameMap const& map() {
    static GameMap const k_probe = probeMap();
    return k_probe;
}

std::int32_t fullArmor(suit::SuitType s) { return suit::describe(s).armor; }

LandingCase floorCase(suit::SuitType s, std::int32_t speed, std::int32_t angle, bool ski = false) {
    return LandingCase{.suit = s,
                       .speed_m_s = speed,
                       .angle_deg = angle,
                       .ski_held = ski,
                       .surface = ProbeSurface::k_floor};
}

LandingCase wallCase(suit::SuitType s, std::int32_t speed, std::int32_t angle, bool ski = false) {
    LandingCase c = floorCase(s, speed, angle, ski);
    c.surface = ProbeSurface::k_wall;
    return c;
}

std::vector<std::string> lines(std::string const& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) out.push_back(line);
    return out;
}

std::vector<std::string> fields(std::string const& line) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (;;) {
        std::size_t const tab = line.find('\t', start);
        out.push_back(line.substr(start, tab == std::string::npos ? tab : tab - start));
        if (tab == std::string::npos) return out;
        start = tab + 1;
    }
}

// --- Sample::armor ---

TEST(SampleArmor, SettledSampleCarriesTheSuitsFullArmor) {
    for (suit::SuitType const s : k_suits) {
        Maneuver m;
        m.suit = s;
        m.feet_x_mm = k_climb_spot_x_mm;
        m.max_ticks = 0;
        std::vector<Sample> const samples = runManeuver(map(), m);
        ASSERT_FALSE(samples.empty());
        EXPECT_EQ(samples.front().armor, fullArmor(s)) << suit::name(s);
    }
}

// --- probeLanding ---

TEST(ProbeLanding, SameCaseTwiceGivesEqualResults) {
    LandingCase const c = floorCase(suit::SuitType::k_medium, 40, 45, true);
    EXPECT_EQ(probeLanding(map(), c), probeLanding(map(), c));
}

TEST(ProbeLanding, HeadOnFloorClosingSpeedIsAtLeastTheCommandedSpeedLessOnePercent) {
    for (std::int32_t const v : k_probe_speeds_m_s) {
        LandingResult const r = probeLanding(map(), floorCase(suit::SuitType::k_light, v, 90));
        EXPECT_EQ(r.landing, floorCase(suit::SuitType::k_light, v, 90));
        EXPECT_GE(r.closing_mm_s, static_cast<std::int64_t>(v) * 1000 * 99 / 100) << v;
    }
}

TEST(ProbeLanding, HeadOnFloorArmorLostIsNonDecreasingInSpeed) {
    for (suit::SuitType const s : k_suits) {
        std::int32_t prev = 0;
        for (std::int32_t const v : k_probe_speeds_m_s) {
            LandingResult const r = probeLanding(map(), floorCase(s, v, 90));
            EXPECT_GE(r.armor_lost, prev) << suit::name(s) << " " << v;
            prev = r.armor_lost;
        }
    }
}

TEST(ProbeLanding, LightHeadOnAtTopSpeedLosesArmor) {
    LandingResult const r = probeLanding(map(), floorCase(suit::SuitType::k_light, 60, 90));
    EXPECT_TRUE(r.armor_lost > 0 || r.died);
}

TEST(ProbeLanding, WallCaseArmorLostMatchesItsRunAndStaysUpTheFace) {
    // The slowest, shallowest wall approach: the longest time to `after`, the deepest fall.
    LandingCase const c = wallCase(suit::SuitType::k_light, 20, 15);
    LandingResult const r = probeLanding(map(), c);
    ASSERT_FALSE(r.died);

    // Re-fly the documented start and input through runScripted.
    double const theta = 15.0 * std::numbers::pi / 180.0;
    double const v_mm_s = 20000.0;
    std::int64_t const radius_mm = suit::describe(c.suit).radius.numerical_value_in(mm);
    Maneuver m;
    m.suit = c.suit;
    m.airborne = true;
    m.feet_x_mm = k_probe_clearance_mm + radius_mm;
    m.feet_z_mm = k_wall_probe_feet_z_mm;
    m.start_vx_mm_s = std::llround(-v_mm_s * std::sin(theta));
    m.start_vy_mm_s = std::llround(v_mm_s * std::cos(theta));
    m.max_ticks = k_probe_max_ticks;
    std::uint16_t const view_yaw = yawToQuantum(std::atan2(std::cos(theta), -std::sin(theta)));
    std::vector<Sample> const samples =
        runScripted(map(), m, [view_yaw](std::int32_t, Sample const&) {
            PlayerInputState in;
            in.controls.view_yaw = view_yaw;
            return in;
        });
    auto const near = std::find_if(samples.begin(), samples.end(), [&](Sample const& s) {
        return s.x_mm - radius_mm <= k_probe_near_mm;
    });
    ASSERT_NE(near, samples.end());
    auto const after = static_cast<std::size_t>(near - samples.begin()) + k_probe_after_ticks;
    ASSERT_LT(after, samples.size());
    EXPECT_EQ(r.armor_lost, samples.front().armor - samples[after].armor);
    for (std::size_t i = 0; i <= after; ++i)
        EXPECT_GE(samples[i].z_mm, k_wall_probe_feet_z_mm - 5000) << i;
}

// --- probeAllLandings ---

TEST(ProbeAllLandings, CoversTheMatrixInOrderWithBoundedMeasures) {
    std::vector<LandingResult> const all = probeAllLandings(map());
    ASSERT_EQ(all.size(), 300U);

    EXPECT_EQ(all.front().landing, floorCase(suit::SuitType::k_light, 20, 15));
    EXPECT_EQ(all[150].landing, wallCase(suit::SuitType::k_light, 20, 15));
    EXPECT_EQ(all.back().landing, wallCase(suit::SuitType::k_heavy, 60, 90, true));

    for (std::size_t const i : {std::size_t{0}, std::size_t{137}, std::size_t{299}})
        EXPECT_EQ(all[i], probeLanding(map(), all[i].landing)) << i;

    for (LandingResult const& r : all) {
        std::int32_t const armor = fullArmor(r.landing.suit);
        EXPECT_GT(r.closing_mm_s, 0);
        EXPECT_GE(r.armor_lost, 0);
        EXPECT_LE(r.armor_lost, armor);
        if (r.died) EXPECT_EQ(r.armor_lost, armor);
    }
}

// --- probeTerrainMap ---

constexpr std::uint32_t k_grid = 401;
constexpr std::uint32_t k_mid_row = 200;

std::size_t cellAt(double x_m) {
    return std::size_t{k_mid_row} * k_grid +
           static_cast<std::size_t>(std::lround((x_m + 1000.0) / 5.0));
}

TEST(ProbeTerrainMap, IsA401By401GridAt5m) {
    for (ProbeTerrain const t : {ProbeTerrain::k_rolling, ProbeTerrain::k_slope}) {
        GameMap const g = probeTerrainMap(t);
        ASSERT_FALSE(g.layers.empty());
        EXPECT_EQ(g.layers.front().grid_width, k_grid);
        EXPECT_EQ(g.layers.front().grid_height, k_grid);
        EXPECT_DOUBLE_EQ(g.cell_size_m, 5.0);
        EXPECT_EQ(g.layers.front().heights_m.size(), std::size_t{k_grid} * k_grid);
        EXPECT_EQ(g.layers.front().normals_xyz_m.size(), std::size_t{k_grid} * k_grid * 3);
        EXPECT_TRUE(g.structures.empty());
    }
}

TEST(ProbeTerrainMap, RollingHasTroughsAtZeroAndAnUpFacingCrestOfTheAmplitude) {
    GameMap const g = probeTerrainMap(ProbeTerrain::k_rolling);
    std::vector<float> const& h = g.layers.front().heights_m;
    EXPECT_NEAR(h[cellAt(0.0)], 0.0, 1e-4);
    EXPECT_NEAR(h[cellAt(-600.0)], 0.0, 1e-4);
    std::size_t const crest = cellAt(k_rolling_wavelength_m / 2.0);
    EXPECT_NEAR(h[crest], k_rolling_amplitude_m, 1e-4);
    std::vector<float> const& n = g.layers.front().normals_xyz_m;
    EXPECT_NEAR(n[crest * 3 + 0], 0.0, 1e-5);
    EXPECT_NEAR(n[crest * 3 + 1], 0.0, 1e-5);
    EXPECT_NEAR(n[crest * 3 + 2], 1.0, 1e-5);
}

TEST(ProbeTerrainMap, SlopeFallsTowardPlusXAtItsAngleEverywhere) {
    GameMap const g = probeTerrainMap(ProbeTerrain::k_slope);
    MapLayer const& layer = g.layers.front();
    double const rad = k_slope_deg * std::numbers::pi / 180.0;
    double const step = 5.0 * std::tan(rad);
    for (std::uint32_t const row : {0U, k_mid_row, k_grid - 1}) {
        for (std::uint32_t ix = 0; ix + 1 < k_grid; ++ix) {
            std::size_t const c = std::size_t{row} * k_grid + ix;
            EXPECT_NEAR(layer.heights_m[c] - layer.heights_m[c + 1], step, 1e-3) << ix;
        }
    }
    for (std::size_t c = 0; c < std::size_t{k_grid} * k_grid; ++c) {
        double const nx = layer.normals_xyz_m[c * 3];
        double const ny = layer.normals_xyz_m[c * 3 + 1];
        double const nz = layer.normals_xyz_m[c * 3 + 2];
        ASSERT_NEAR(nz / std::sqrt(nx * nx + ny * ny + nz * nz), std::cos(rad), 1e-5) << c;
    }
}

// --- probeRun ---

TEST(ProbeRun, SameCaseTwiceGivesEqualResults) {
    RunCase const c{
        .suit = suit::SuitType::k_medium, .terrain = ProbeTerrain::k_slope, .ski_held = true};
    EXPECT_EQ(probeRun(c), probeRun(c));
}

// --- tables ---

TEST(LandingsTsv, HeaderFieldsBooleansAndArmorPercent) {
    std::vector<LandingResult> const rs = {
        LandingResult{.landing = floorCase(suit::SuitType::k_light, 40, 90, true),
                      .closing_mm_s = 40100,
                      .armor_lost = 250,
                      .speed_after_mm_s = 3000,
                      .normal_after_mm_s = -12,
                      .died = false},
        LandingResult{.landing = wallCase(suit::SuitType::k_heavy, 60, 15),
                      .closing_mm_s = 15000,
                      .armor_lost = fullArmor(suit::SuitType::k_heavy),
                      .died = true},
    };
    std::string const text = landingsTsv(rs);
    ASSERT_FALSE(text.empty());
    EXPECT_EQ(text.back(), '\n');
    std::vector<std::string> const ls = lines(text);
    ASSERT_EQ(ls.size(), 3U);
    EXPECT_EQ(ls[0],
              "surface\tsuit\tski\tangle_deg\tspeed_m_s\tclosing_mm_s\tarmor_lost\tarmor_lost_pct\t"
              "speed_after_mm_s\tnormal_after_mm_s\tdied");
    EXPECT_EQ(fields(ls[1]), (std::vector<std::string>{
                                 "floor", std::string(suit::name(suit::SuitType::k_light)), "1",
                                 "90", "40", "40100", "250", "50", "3000", "-12", "0"}));
    std::vector<std::string> const b = fields(ls[2]);
    ASSERT_EQ(b.size(), 11U);
    EXPECT_EQ(b[0], "wall");
    EXPECT_EQ(b[1], suit::name(suit::SuitType::k_heavy));
    EXPECT_EQ(b[2], "0");
    EXPECT_EQ(b[7], "100");
    EXPECT_EQ(b[10], "1");
}

TEST(LandingsTsv, NoResultsGiveTheHeaderOnly) { EXPECT_EQ(lines(landingsTsv({})).size(), 1U); }

TEST(RunsTsv, HeaderFieldsAndBooleans) {
    std::vector<RunResult> const rs = {
        RunResult{.run = {.suit = suit::SuitType::k_medium,
                          .terrain = ProbeTerrain::k_rolling,
                          .ski_held = true},
                  .speed_start_mm_s = 30000,
                  .speed_end_mm_s = 25000,
                  .speed_min_mm_s = 20000,
                  .armor_lost = 7,
                  .airborne_ticks = 12},
        RunResult{.run = {.suit = suit::SuitType::k_light,
                          .terrain = ProbeTerrain::k_slope,
                          .ski_held = false}},
    };
    std::string const text = runsTsv(rs);
    ASSERT_FALSE(text.empty());
    EXPECT_EQ(text.back(), '\n');
    std::vector<std::string> const ls = lines(text);
    ASSERT_EQ(ls.size(), 3U);
    EXPECT_EQ(ls[0],
              "terrain\tsuit\tski\tspeed_start_mm_s\tspeed_end_mm_s\tspeed_min_mm_s\tarmor_lost\t"
              "airborne_ticks");
    EXPECT_EQ(fields(ls[1]), (std::vector<std::string>{
                                 "rolling", std::string(suit::name(suit::SuitType::k_medium)), "1",
                                 "30000", "25000", "20000", "7", "12"}));
    std::vector<std::string> const b = fields(ls[2]);
    ASSERT_EQ(b.size(), 8U);
    EXPECT_EQ(b[0], "slope");
    EXPECT_EQ(b[2], "0");
}

// --- smoke: every run, its documented relations and its table ---

TEST(ProbeAllRuns, TwelveRunsInOrderWithBoundedMeasuresAndATable) {
    std::vector<RunResult> const all = probeAllRuns();
    ASSERT_EQ(all.size(), 12U);
    std::size_t i = 0;
    for (ProbeTerrain const t : {ProbeTerrain::k_rolling, ProbeTerrain::k_slope}) {
        for (suit::SuitType const s : k_suits) {
            for (bool const ski : {false, true}) {
                RunResult const& r = all[i++];
                EXPECT_EQ(r.run, (RunCase{.suit = s, .terrain = t, .ski_held = ski}));
                std::int64_t const commanded = t == ProbeTerrain::k_rolling ? 30000 : 10000;
                EXPECT_LE(std::llabs(r.speed_start_mm_s - commanded), 2) << i;
                // speed_min spans samples 1..last, so it bounds the last, not the first.
                EXPECT_LE(r.speed_min_mm_s, r.speed_end_mm_s) << i;
                EXPECT_GE(r.airborne_ticks, 0) << i;
                EXPECT_LE(r.airborne_ticks, k_run_ticks) << i;
            }
        }
    }
    EXPECT_EQ(lines(runsTsv(all)).size(), 13U);
}

}  // namespace
}  // namespace unbound::course_dims
