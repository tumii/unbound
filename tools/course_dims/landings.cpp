/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/course_dims/landings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"

namespace unbound::course_dims {

namespace {

constexpr std::uint32_t k_terrain_grid_points = 401;
constexpr double k_terrain_cell_m = 5.0;
constexpr double k_terrain_half_extent_m = 1000.0;
constexpr double k_rolling_start_x_m = -600.0;
constexpr double k_rolling_speed_m_s = 30.0;
constexpr double k_slope_start_x_m = -900.0;
constexpr double k_slope_speed_m_s = 10.0;
constexpr double k_slope_top_x_m = 1000.0;
constexpr double k_mm_per_m = 1000.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr double toRadians(double degrees) { return degrees * std::numbers::pi / 180.0; }

double terrainHeightM(ProbeTerrain terrain, double x_m) {
    if (terrain == ProbeTerrain::k_rolling) {
        return k_rolling_amplitude_m *
               (1.0 - std::cos(2.0 * std::numbers::pi * x_m / k_rolling_wavelength_m)) / 2.0;
    }
    return (k_slope_top_x_m - x_m) * std::tan(toRadians(k_slope_deg));
}

double terrainSlope(ProbeTerrain terrain, double x_m) {
    if (terrain == ProbeTerrain::k_rolling) {
        return k_rolling_amplitude_m * std::numbers::pi / k_rolling_wavelength_m *
               std::sin(2.0 * std::numbers::pi * x_m / k_rolling_wavelength_m);
    }
    return -std::tan(toRadians(k_slope_deg));
}

std::int64_t speedOf(Sample const& s) {
    double const x = static_cast<double>(s.vx_mm_s);
    double const y = static_cast<double>(s.vy_mm_s);
    double const z = static_cast<double>(s.vz_mm_s);
    return std::llround(std::sqrt(x * x + y * y + z * z));
}

PlayerInputState inputOf(bool ski_held, std::uint16_t yaw) {
    PlayerInputState input;
    input.controls.view_yaw = yaw;
    input.controls.view_pitch = 0;
    input.controls.ski_held = ski_held;
    return input;
}

std::int64_t radiusMm(suit::SuitType suit) {
    return suit::describe(suit).radius.numerical_value_in(mm);
}

std::int64_t surfaceDistanceMm(ProbeSurface surface, suit::SuitType suit, Sample const& s) {
    if (surface == ProbeSurface::k_floor) return s.z_mm;
    return s.x_mm - radiusMm(suit);
}

std::int64_t normalVelocityMm(ProbeSurface surface, Sample const& s) {
    return surface == ProbeSurface::k_floor ? s.vz_mm_s : s.vx_mm_s;
}

}  // namespace

LandingResult probeLanding(GameMap const& map, LandingCase const& c) {
    double const theta = toRadians(static_cast<double>(c.angle_deg));
    double const v_mm_s = static_cast<double>(c.speed_m_s) * k_mm_per_m;

    Maneuver m;
    m.suit = c.suit;
    m.airborne = true;
    m.max_ticks = k_probe_max_ticks;
    if (c.surface == ProbeSurface::k_floor) {
        m.feet_x_mm = k_climb_spot_x_mm;
        m.feet_y_mm = 0;
        m.feet_z_mm = k_probe_clearance_mm;
        m.start_vx_mm_s = std::llround(v_mm_s * std::cos(theta));
        m.start_vy_mm_s = 0;
        m.start_vz_mm_s = -std::llround(v_mm_s * std::sin(theta));
    } else {
        m.feet_x_mm = k_probe_clearance_mm + radiusMm(c.suit);
        m.feet_y_mm = 0;
        m.feet_z_mm = k_wall_probe_feet_z_mm;
        m.start_vx_mm_s = -std::llround(v_mm_s * std::sin(theta));
        m.start_vy_mm_s = std::llround(v_mm_s * std::cos(theta));
        m.start_vz_mm_s = 0;
    }
    std::uint16_t const yaw = (m.start_vx_mm_s == 0 && m.start_vy_mm_s == 0)
                                  ? std::uint16_t{0}
                                  : yawToQuantum(std::atan2(static_cast<double>(m.start_vy_mm_s),
                                                            static_cast<double>(m.start_vx_mm_s)));
    m.yaw = yaw;

    Controller const controller = [&](std::int32_t, Sample const&) {
        return inputOf(c.ski_held, yaw);
    };
    std::vector<Sample> const samples = runScripted(map, m, controller);

    LandingResult result;
    result.landing = c;
    std::size_t near = samples.size();
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (surfaceDistanceMm(c.surface, c.suit, samples[i]) <= k_probe_near_mm) {
            near = i;
            break;
        }
    }
    std::int32_t const start_armor = samples.empty() ? 0 : samples.front().armor;
    if (near > 0 && near <= samples.size()) {
        result.closing_mm_s = -normalVelocityMm(c.surface, samples[near - 1]);
    }
    std::size_t const after = near + static_cast<std::size_t>(k_probe_after_ticks);
    if (after >= samples.size() || samples[after].armor == 0) {
        result.died = true;
        result.armor_lost = start_armor;
        return result;
    }
    result.armor_lost = start_armor - samples[after].armor;
    result.speed_after_mm_s = speedOf(samples[after]);
    result.normal_after_mm_s = normalVelocityMm(c.surface, samples[after]);
    return result;
}

std::vector<LandingResult> probeAllLandings(GameMap const& map) {
    std::vector<LandingResult> results;
    for (ProbeSurface surface : {ProbeSurface::k_floor, ProbeSurface::k_wall}) {
        for (suit::SuitType suit : k_suits) {
            for (bool ski : {false, true}) {
                for (std::int32_t angle : k_probe_angles_deg) {
                    for (std::int32_t speed : k_probe_speeds_m_s) {
                        results.push_back(
                            probeLanding(map, LandingCase{suit, speed, angle, ski, surface}));
                    }
                }
            }
        }
    }
    return results;
}

GameMap probeTerrainMap(ProbeTerrain terrain) {
    GameMap map;
    map.cell_size_m = k_terrain_cell_m;
    map.width_m = static_cast<double>(k_terrain_grid_points - 1) * k_terrain_cell_m;
    map.depth_m = map.width_m;
    MapLayer layer;
    layer.grid_width = k_terrain_grid_points;
    layer.grid_height = k_terrain_grid_points;
    std::size_t const cells =
        static_cast<std::size_t>(k_terrain_grid_points) * k_terrain_grid_points;
    layer.heights_m.resize(cells);
    layer.normals_xyz_m.resize(cells * 3);
    for (std::uint32_t iy = 0; iy < k_terrain_grid_points; ++iy) {
        for (std::uint32_t ix = 0; ix < k_terrain_grid_points; ++ix) {
            std::size_t const i = static_cast<std::size_t>(iy) * k_terrain_grid_points + ix;
            double const x_m =
                -k_terrain_half_extent_m + static_cast<double>(ix) * k_terrain_cell_m;
            double const slope = terrainSlope(terrain, x_m);
            double const inv_len = 1.0 / std::sqrt(1.0 + slope * slope);
            layer.heights_m[i] = static_cast<float>(terrainHeightM(terrain, x_m));
            layer.normals_xyz_m[i * 3 + 0] = static_cast<float>(-slope * inv_len);
            layer.normals_xyz_m[i * 3 + 1] = 0.0f;
            layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(inv_len);
        }
    }
    map.layers.push_back(std::move(layer));
    buildRegionIndex(&map);
    return map;
}

RunResult probeRun(RunCase const& c) {
    GameMap const map = probeTerrainMap(c.terrain);
    Maneuver m;
    m.suit = c.suit;
    m.airborne = true;
    m.max_ticks = k_run_ticks;
    m.yaw = 0;
    m.feet_y_mm = 0;
    if (c.terrain == ProbeTerrain::k_rolling) {
        m.feet_x_mm = std::llround(k_rolling_start_x_m * k_mm_per_m);
        m.feet_z_mm = 0;
        m.start_vx_mm_s = std::llround(k_rolling_speed_m_s * k_mm_per_m);
    } else {
        double const angle = toRadians(k_slope_deg);
        double const v_mm_s = k_slope_speed_m_s * k_mm_per_m;
        m.feet_x_mm = std::llround(k_slope_start_x_m * k_mm_per_m);
        m.feet_z_mm = std::llround(terrainHeightM(c.terrain, k_slope_start_x_m) * k_mm_per_m);
        m.start_vx_mm_s = std::llround(v_mm_s * std::cos(angle));
        m.start_vz_mm_s = -std::llround(v_mm_s * std::sin(angle));
    }
    Controller const controller = [&](std::int32_t, Sample const&) {
        return inputOf(c.ski_held, 0);
    };
    std::vector<Sample> const samples = runScripted(map, m, controller);

    RunResult result;
    result.run = c;
    if (samples.empty()) return result;
    result.speed_start_mm_s = speedOf(samples.front());
    result.speed_end_mm_s = speedOf(samples.back());
    result.speed_min_mm_s = samples.size() > 1 ? speedOf(samples[1]) : result.speed_start_mm_s;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        result.speed_min_mm_s = std::min(result.speed_min_mm_s, speedOf(samples[i]));
        if (!samples[i].grounded) ++result.airborne_ticks;
    }
    result.armor_lost = samples.front().armor - samples.back().armor;
    return result;
}

std::vector<RunResult> probeAllRuns() {
    std::vector<RunResult> results;
    for (ProbeTerrain terrain : {ProbeTerrain::k_rolling, ProbeTerrain::k_slope}) {
        for (suit::SuitType suit : k_suits) {
            for (bool ski : {false, true}) {
                results.push_back(probeRun(RunCase{suit, terrain, ski}));
            }
        }
    }
    return results;
}

std::string landingsTsv(std::span<LandingResult const> results) {
    std::string out =
        "surface\tsuit\tski\tangle_deg\tspeed_m_s\tclosing_mm_s\tarmor_lost\tarmor_lost_pct\t"
        "speed_after_mm_s\tnormal_after_mm_s\tdied\n";
    for (LandingResult const& r : results) {
        LandingCase const& c = r.landing;
        std::int64_t const pct = std::llround(100.0 * static_cast<double>(r.armor_lost) /
                                              static_cast<double>(suit::describe(c.suit).armor));
        out += c.surface == ProbeSurface::k_floor ? "floor" : "wall";
        out += '\t';
        out += suit::name(c.suit);
        out += '\t' + std::to_string(c.ski_held ? 1 : 0);
        out += '\t' + std::to_string(c.angle_deg);
        out += '\t' + std::to_string(c.speed_m_s);
        out += '\t' + std::to_string(r.closing_mm_s);
        out += '\t' + std::to_string(r.armor_lost);
        out += '\t' + std::to_string(pct);
        out += '\t' + std::to_string(r.speed_after_mm_s);
        out += '\t' + std::to_string(r.normal_after_mm_s);
        out += '\t' + std::to_string(r.died ? 1 : 0);
        out += '\n';
    }
    return out;
}

std::string runsTsv(std::span<RunResult const> results) {
    std::string out =
        "terrain\tsuit\tski\tspeed_start_mm_s\tspeed_end_mm_s\tspeed_min_mm_s\tarmor_lost\t"
        "airborne_ticks\n";
    for (RunResult const& r : results) {
        out += r.run.terrain == ProbeTerrain::k_rolling ? "rolling" : "slope";
        out += '\t';
        out += suit::name(r.run.suit);
        out += '\t' + std::to_string(r.run.ski_held ? 1 : 0);
        out += '\t' + std::to_string(r.speed_start_mm_s);
        out += '\t' + std::to_string(r.speed_end_mm_s);
        out += '\t' + std::to_string(r.speed_min_mm_s);
        out += '\t' + std::to_string(r.armor_lost);
        out += '\t' + std::to_string(r.airborne_ticks);
        out += '\n';
    }
    return out;
}

}  // namespace unbound::course_dims
