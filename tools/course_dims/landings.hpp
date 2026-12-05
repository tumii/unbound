/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/suit/suit_type.hpp"

// Headless contact probe: landings on the probe map's floor and wall, and runs over rolling and
// sloped terrain, flown through the real GameServer::tick() and printed as two tables. Tool and
// test only; it measures and decides nothing.
namespace unbound::course_dims {

/// \brief The surface a landing probe approaches: probeMap()'s floor (normal +z, distance = feet
///   z) or its platform's east face at x = 0 (normal +x, distance = feet x minus the suit radius).
enum class ProbeSurface : std::uint8_t { k_floor, k_wall };

/// \brief Approach speeds of the landing matrix, m/s.
inline constexpr std::array<std::int32_t, 5> k_probe_speeds_m_s = {20, 30, 40, 50, 60};
/// \brief Approach angles between velocity and surface plane, degrees (90 = head on).
inline constexpr std::array<std::int32_t, 5> k_probe_angles_deg = {15, 30, 45, 60, 90};
/// \brief Start distance from the surface, mm.
inline constexpr std::int64_t k_probe_clearance_mm = 3000;
/// \brief Surface distance at or below which a sample counts as at the surface, mm: the ski range
///   (500 mm) plus 100 mm, so `closing_mm_s` is read before the ski field acts.
inline constexpr std::int64_t k_probe_near_mm = 600;
/// \brief Ticks after the first near sample at which armor and speed are read.
inline constexpr std::int32_t k_probe_after_ticks = 30;
/// \brief Ticks a landing run lasts.
inline constexpr std::int32_t k_probe_max_ticks = 300;
/// \brief Feet z of a wall probe's start, mm (halfway up the 100 m face).
inline constexpr std::int64_t k_wall_probe_feet_z_mm = 50000;

/// \brief One landing: suit, approach speed (m/s), angle (degrees), ski held, surface.
struct LandingCase {
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t speed_m_s = 0;
    std::int32_t angle_deg = 0;
    bool ski_held = false;
    ProbeSurface surface = ProbeSurface::k_floor;

    friend bool operator==(LandingCase const&, LandingCase const&) = default;
};

/// \brief A landing's measures (see probeLanding).
struct LandingResult {
    LandingCase landing;
    std::int64_t closing_mm_s = 0;
    std::int32_t armor_lost = 0;
    std::int64_t speed_after_mm_s = 0;
    std::int64_t normal_after_mm_s = 0;
    bool died = false;

    friend bool operator==(LandingResult const&, LandingResult const&) = default;
};

/// \brief Flies `c` on `map` through runScripted and measures it.
/// \pre `map` is probeMap(); 0 < c.speed_m_s <= 100; 0 < c.angle_deg <= 90.
/// \detail Start (airborne, placed): floor: feet (k_climb_spot_x_mm, 0, k_probe_clearance_mm),
///   velocity v·(cos θ, 0, −sin θ); wall: feet (k_probe_clearance_mm + the suit's capsule radius,
///   0, k_wall_probe_feet_z_mm), velocity v·(−sin θ, cos θ, 0); v = speed, θ = angle. Every tick's
///   input: ski_held = c.ski_held, view_yaw = yawToQuantum(atan2(vy, vx)) of the start velocity's
///   horizontal part (0 when it has none), view_pitch 0, nothing else. Runs k_probe_max_ticks.
///   With `near` the first sample whose surface distance is <= k_probe_near_mm and
///   `after = near + k_probe_after_ticks`:
///   - closing_mm_s: −dot(velocity, normal) of sample near − 1, rounded (> 0 for every case of the
///     matrix);
///   - armor_lost: sample 0's armor minus sample after's;
///   - speed_after_mm_s / normal_after_mm_s: |velocity| and dot(velocity, normal) of sample after,
///     rounded;
///   - died: the run has no sample `after` or its armor is 0; then armor_lost is sample 0's armor
///     and both speeds 0.
///   Deterministic: the same case gives an equal result.
[[nodiscard]] LandingResult probeLanding(GameMap const& map, LandingCase const& c);

/// \brief probeLanding over the whole matrix, 300 results in this order (outermost first):
///   surface (floor, wall), suit (light, medium, heavy), ski_held (false, true), angle
///   (k_probe_angles_deg order), speed (k_probe_speeds_m_s order).
/// \pre `map` is probeMap().
[[nodiscard]] std::vector<LandingResult> probeAllLandings(GameMap const& map);

/// \brief The terrain of a run probe.
enum class ProbeTerrain : std::uint8_t { k_rolling, k_slope };

/// \brief Rolling-hill amplitude (crest minus trough), m.
inline constexpr double k_rolling_amplitude_m = 6.0;
/// \brief Rolling-hill wavelength, m.
inline constexpr double k_rolling_wavelength_m = 120.0;
/// \brief The slope's angle, degrees.
inline constexpr double k_slope_deg = 15.0;
/// \brief Ticks a terrain run lasts (10 s).
inline constexpr std::int32_t k_run_ticks = 1000;

/// \brief A 2 km x 2 km map centred on the origin, 401 x 401 points at 5 m, row-major (y outer, x
///   inner), no structures, region index built; height depends on x only:
///   k_rolling: z = A(1 − cos(2πx/λ))/2 (A, λ above); k_slope: z = (1000 m − x)·tan(k_slope_deg).
///   Each point's normal is the analytic unit normal (−z'(x), 0, 1)/sqrt(1 + z'(x)²). Pure.
[[nodiscard]] GameMap probeTerrainMap(ProbeTerrain terrain);

/// \brief One terrain run: suit, terrain, ski held.
struct RunCase {
    suit::SuitType suit = suit::SuitType::k_light;
    ProbeTerrain terrain = ProbeTerrain::k_rolling;
    bool ski_held = false;

    friend bool operator==(RunCase const&, RunCase const&) = default;
};

/// \brief A terrain run's measures, speeds in mm/s rounded.
struct RunResult {
    RunCase run;
    std::int64_t speed_start_mm_s = 0;
    std::int64_t speed_end_mm_s = 0;
    std::int64_t speed_min_mm_s = 0;
    std::int32_t armor_lost = 0;
    std::int32_t airborne_ticks = 0;

    friend bool operator==(RunResult const&, RunResult const&) = default;
};

/// \brief Runs `c` on probeTerrainMap(c.terrain) for k_run_ticks through runScripted.
/// \detail Start (airborne, placed): k_rolling: feet (−600 m, 0, 0), velocity (30 m/s, 0, 0);
///   k_slope: feet (−900 m, 0, z(−900 m)), velocity 10 m/s·(cos 15°, 0, −sin 15°). Input every
///   tick: ski_held = c.ski_held, view_yaw 0, view_pitch 0, nothing else. speed_start / speed_end:
///   |velocity| of the first / last sample; speed_min: the least |velocity| over samples 1..last;
///   armor_lost: first armor minus last; airborne_ticks: samples 1..last with grounded false.
///   Deterministic.
[[nodiscard]] RunResult probeRun(RunCase const& c);

/// \brief probeRun over terrain (rolling, slope) x suit (light, medium, heavy) x ski_held (false,
///   true), 12 results in that order (outermost first).
[[nodiscard]] std::vector<RunResult> probeAllRuns();

/// \brief The landing table as text: one header line
///   "surface\tsuit\tski\tangle_deg\tspeed_m_s\tclosing_mm_s\tarmor_lost\tarmor_lost_pct\t"
///   "speed_after_mm_s\tnormal_after_mm_s\tdied"
///   then one line per result in order, every line ending in '\n'. surface "floor" / "wall"; suit
///   as suit::name; ski and died 0 / 1; armor_lost_pct = llround(100 · armor_lost / the suit's
///   armor); every other field a decimal integer. Pure.
[[nodiscard]] std::string landingsTsv(std::span<LandingResult const> results);

/// \brief The run table as text: one header line
///   "terrain\tsuit\tski\tspeed_start_mm_s\tspeed_end_mm_s\tspeed_min_mm_s\tarmor_lost\t"
///   "airborne_ticks"
///   then one line per result in order, every line ending in '\n'. terrain "rolling" / "slope";
///   suit as suit::name; ski 0 / 1; integers decimal. Pure.
[[nodiscard]] std::string runsTsv(std::span<RunResult const> results);

}  // namespace unbound::course_dims
