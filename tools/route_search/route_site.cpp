/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_search/route_site.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/physics/flag_line.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::route_search {

using route::RouteStands;
using route::RouteWaypoint;
using route::StandPoint;

namespace {

constexpr double k_pi = std::numbers::pi;

/// \brief Whether the point (x, y, z) mm lies inside terrain or a structure.
bool solidAt(GameMap const& map, double x, double y, double z) {
    return clearanceAlong(map, Vec3<double>{x, y, z}, Vec3<double>{0.0, 0.0, 1.0}, 0.5, 1.0, 0.0)
        .hit;
}

/// \brief spawnSurfaceHeight at (x, y), mm.
double surfaceAt(GameMap const& map, double x, double y) {
    return toMillimetersF64(spawnSurfaceHeight(map, x * mm, y * mm));
}

/// \brief The point (x, y, z) mm, rounded to whole millimetres.
Vec3Point<ExactLength> pointMm(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

/// \brief Whether a k_access_suit agent with its feet at (x, y, z) mm has a clear flag line
///   (flagLineClear) to the pole of `stand`.
bool flagLineFrom(GameMap const& map, StandPoint const& stand, double x, double y, double z) {
    PlayerState agent;
    agent.spawn.suit_type = k_access_suit;
    agent.live.body.position = pointMm(x, y, z);
    return flagLineClear(map, agent,
                         pointMm(static_cast<double>(stand.x_mm), static_cast<double>(stand.y_mm),
                                 static_cast<double>(stand.z_mm)));
}

/// \brief The flood of one vertical slice from `stand` along plan angle `ang` (radians).
/// \detail Sets open and rim_dz_m as accessFan documents them for one bearing.
void floodSlice(GameMap const& map, StandPoint const& stand, double ang, bool* open,
                std::int32_t* rim_dz_m) {
    double const ux = std::cos(ang);
    double const uy = std::sin(ang);
    double const px = -uy;
    double const py = ux;
    int const ns = k_slice_cells + 1;
    int const nz = k_slice_cells_below + k_slice_cells_above + 1;
    auto const idx = [&](int i, int j) { return static_cast<std::size_t>(j * ns + i); };
    std::vector<char> free_cell(static_cast<std::size_t>(ns * nz), 0);
    std::vector<char> seen(static_cast<std::size_t>(ns * nz), 0);
    double const sx = static_cast<double>(stand.x_mm);
    double const sy = static_cast<double>(stand.y_mm);
    double const sz = static_cast<double>(stand.z_mm);
    for (int j = 0; j < nz; ++j) {
        for (int i = 0; i < ns; ++i) {
            double const s = i * k_slice_cell_mm;
            double const x = sx + ux * s;
            double const y = sy + uy * s;
            double const z = sz + (j - k_slice_cells_below) * k_slice_cell_mm;
            bool const f = !solidAt(map, x, y, z + k_body_low_mm) &&
                           !solidAt(map, x, y, z + k_body_high_mm) &&
                           !solidAt(map, x + px * k_body_side_mm, y + py * k_body_side_mm,
                                    z + k_body_side_z_mm) &&
                           !solidAt(map, x - px * k_body_side_mm, y - py * k_body_side_mm,
                                    z + k_body_side_z_mm);
            free_cell[idx(i, j)] = f ? 1 : 0;
        }
    }
    std::vector<std::size_t> stack;
    for (int j = 0; j < nz; ++j) {
        for (int i = 0; i <= k_seed_cells_s; ++i) {
            std::size_t const c = idx(i, j);
            if (std::abs(j - k_slice_cells_below) <= k_seed_cells_dz && free_cell[c] != 0 &&
                flagLineFrom(map, stand, sx + ux * i * k_slice_cell_mm,
                             sy + uy * i * k_slice_cell_mm,
                             sz + (j - k_slice_cells_below) * k_slice_cell_mm)) {
                seen[c] = 1;
                stack.push_back(c);
            }
        }
    }
    constexpr int k_di[4] = {1, -1, 0, 0};
    constexpr int k_dj[4] = {0, 0, 1, -1};
    while (!stack.empty()) {
        std::size_t const c = stack.back();
        stack.pop_back();
        int const i = static_cast<int>(c) % ns;
        int const j = static_cast<int>(c) / ns;
        for (int k = 0; k < 4; ++k) {
            int const ni = i + k_di[k];
            int const nj = j + k_dj[k];
            if (ni < 0 || ni >= ns || nj < 0 || nj >= nz) continue;
            std::size_t const n = idx(ni, nj);
            if (free_cell[n] != 0 && seen[n] == 0) {
                seen[n] = 1;
                stack.push_back(n);
            }
        }
    }
    *open = false;
    *rim_dz_m = 0;
    for (int j = 0; j < nz; ++j) {
        if (seen[idx(ns - 1, j)] != 0) {
            *open = true;
            *rim_dz_m = j - k_slice_cells_below;
            return;
        }
    }
}

/// \brief The plan angle (radians) from `from` toward `to`.
double planAngle(StandPoint const& from, StandPoint const& to) {
    return std::atan2(static_cast<double>(to.y_mm - from.y_mm),
                      static_cast<double>(to.x_mm - from.x_mm));
}

}  // namespace

AccessFan accessFan(GameMap const& map, StandPoint const& stand, StandPoint const& toward) {
    double const front = planAngle(stand, toward);
    AccessFan fan;
    for (int k = 0; k < k_access_bearings; ++k) {
        double const ang = front + 2.0 * k_pi * k / k_access_bearings;
        auto const u = static_cast<std::size_t>(k);
        floodSlice(map, stand, ang, &fan.open[u], &fan.rim_dz_m[u]);
    }
    return fan;
}

std::vector<AccessGate> accessGates(GameMap const& map, std::uint8_t team) {
    RouteStands const stands = *route::routeStands(map, team);
    StandPoint const& enemy = stands.enemy;
    AccessFan const fan = accessFan(map, enemy, stands.own);
    auto const is_open = [&](int k) {
        return fan.open[static_cast<std::size_t>(k % k_access_bearings)];
    };
    int const n_open = static_cast<int>(std::count(fan.open.begin(), fan.open.end(), true));
    std::vector<std::pair<std::int32_t, std::int32_t>> pieces;
    if (n_open == k_access_bearings) {
        for (std::int32_t c : {0, 16, 32, 48}) pieces.emplace_back(c, k_sector_max_bearings);
    } else if (n_open > 0) {
        int start = 0;
        while (is_open(start)) ++start;
        for (int t = 1; t <= k_access_bearings; ++t) {
            int const k = (start + t) % k_access_bearings;
            if (!is_open(k) || is_open(k + k_access_bearings - 1)) continue;
            int len = 0;
            while (is_open(k + len)) ++len;
            int const parts = (len + k_sector_max_bearings - 1) / k_sector_max_bearings;
            for (int p = 0; p < parts; ++p) {
                int const a = p * len / parts;
                int const b = (p + 1) * len / parts;
                pieces.emplace_back((2 * (k + a) + (b - a) - 1) % (2 * k_access_bearings), b - a);
            }
        }
    }
    double const front = planAngle(enemy, stands.own);
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::vector<AccessGate> out;
    for (auto const& [centre_half, width] : pieces) {
        double const ang = front + k_pi * centre_half / k_access_bearings;
        RouteWaypoint const gate{std::llround(static_cast<double>(enemy.x_mm) +
                                              std::cos(ang) * static_cast<double>(k_gate_mm)),
                                 std::llround(static_cast<double>(enemy.y_mm) +
                                              std::sin(ang) * static_cast<double>(k_gate_mm))};
        double const gx = static_cast<double>(gate.x_mm);
        double const gy = static_cast<double>(gate.y_mm);
        if (!boundsContain(bounds, gx, gy)) continue;
        out.push_back(
            AccessGate{centre_half, width, gate,
                       std::llround(static_cast<double>(enemy.z_mm) - surfaceAt(map, gx, gy))});
    }
    return out;
}

std::vector<std::vector<RouteWaypoint>> legalZoneGrid(GameMap const& map, std::uint8_t team,
                                                      std::span<double const> fractions_x,
                                                      std::span<double const> fractions_y) {
    std::vector<std::vector<RouteWaypoint>> out;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (zone.team_id != team && zone.team_id != 0) continue;
        PlanShape const& s = zone.footprint;
        double x0 = 0.0;
        double x1 = 0.0;
        double y0 = 0.0;
        double y1 = 0.0;
        if (s.shape == RegionShape::k_polygon && s.point_count > 0) {
            x0 = y0 = std::numeric_limits<double>::max();
            x1 = y1 = std::numeric_limits<double>::lowest();
            for (std::uint32_t i = 0; i < s.point_count; ++i) {
                RegionPoint const& p = map.region_points[s.first_point + i];
                x0 = std::min(x0, p.x_mm);
                x1 = std::max(x1, p.x_mm);
                y0 = std::min(y0, p.y_mm);
                y1 = std::max(y1, p.y_mm);
            }
        } else if (s.shape == RegionShape::k_circle) {
            x0 = s.center_x_mm - s.radius_mm;
            x1 = s.center_x_mm + s.radius_mm;
            y0 = s.center_y_mm - s.radius_mm;
            y1 = s.center_y_mm + s.radius_mm;
        } else {
            continue;
        }
        std::vector<RouteWaypoint>& zone_points = out.emplace_back();
        for (double const ty : fractions_y) {
            for (double const tx : fractions_x) {
                RouteWaypoint const p{std::llround(x0 + (x1 - x0) * tx),
                                      std::llround(y0 + (y1 - y0) * ty)};
                if (spawnPickAllowed(map, team, std::span<std::uint8_t const>{},
                                     static_cast<double>(p.x_mm), static_cast<double>(p.y_mm),
                                     std::span<SpawnPoint const>{}, 0.0))
                    zone_points.push_back(p);
            }
        }
    }
    return out;
}

std::vector<std::vector<RouteWaypoint>> legalSpawnGridDenseZones(GameMap const& map,
                                                                 std::uint8_t team) {
    constexpr int k_cells = 8;
    std::vector<double> fractions;
    for (int i = 0; i < k_cells; ++i)
        fractions.push_back(static_cast<double>(2 * i + 1) / (2.0 * k_cells));
    return legalZoneGrid(map, team, fractions, fractions);
}

std::vector<RouteWaypoint> legalSpawnGridDense(GameMap const& map, std::uint8_t team) {
    std::vector<RouteWaypoint> out;
    for (std::vector<RouteWaypoint> const& zone : legalSpawnGridDenseZones(map, team))
        out.insert(out.end(), zone.begin(), zone.end());
    return out;
}

std::pair<std::int64_t, std::int64_t> jumpLandingWindow(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_medium:
            return {40000, 100000};
        case suit::SuitType::k_heavy:
            return {44000, 112000};
        case suit::SuitType::k_light:
            break;
    }
    return {84000, 208000};
}

std::vector<Launch> spawnLaunches(GameMap const& map, std::uint8_t team, suit::SuitType suit) {
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    auto const [lo, hi] = jumpLandingWindow(suit);
    int const klo = static_cast<int>((lo + k_profile_step_mm - 1) / k_profile_step_mm);
    int const khi = static_cast<int>(hi / k_profile_step_mm);
    double const step = static_cast<double>(k_profile_step_mm);
    std::vector<Launch> down;
    std::vector<Launch> jump;
    for (RouteWaypoint const& p : legalSpawnGridDense(map, team)) {
        for (int b = 0; b < k_launch_bearings; ++b) {
            double const ang = 2.0 * k_pi * b / k_launch_bearings;
            auto const at = [&](int k) {
                return RouteWaypoint{
                    std::llround(static_cast<double>(p.x_mm) + std::cos(ang) * k * step),
                    std::llround(static_cast<double>(p.y_mm) + std::sin(ang) * k * step)};
            };
            std::vector<double> h;
            for (int k = 0; k < k_profile_samples; ++k) {
                double const x = static_cast<double>(p.x_mm) + std::cos(ang) * k * step;
                double const y = static_cast<double>(p.y_mm) + std::sin(ang) * k * step;
                if (!boundsContain(bounds, x, y)) break;
                h.push_back(surfaceAt(map, x, y));
            }
            int const n = static_cast<int>(h.size());
            if (n < k_profile_min_samples) continue;
            auto const height = [&](int k) { return h[static_cast<std::size_t>(k)]; };
            auto const bottom = [&](int k) {
                while (k + 1 < n && height(k + 1) < height(k)) ++k;
                return k;
            };
            for (int k0 = 0; k0 <= k_downhill_start_max && k0 + 1 < n; ++k0) {
                if (height(k0 + 1) < height(k0) - k_downhill_fall_mm) {
                    int const k1 = bottom(k0);
                    double low = height(0);
                    for (int k = 0; k <= k1; ++k) low = std::min(low, height(k));
                    std::int64_t const drop = std::llround(height(0) - low);
                    if (drop > 0)
                        down.push_back(
                            Launch{LaunchKind::k_downhill, p, b, drop, at(k1), std::nullopt});
                    break;
                }
            }
            int best = -1;
            double best_fall = 0.0;
            for (int k = klo; k <= khi && k + 2 < n; ++k) {
                double const fall = height(k) - height(k + 2);
                if (height(k) < height(0) && fall > best_fall) {
                    best_fall = fall;
                    best = k;
                }
            }
            if (best >= 0) {
                int const kb = bottom(best);
                std::int64_t const drop = std::llround(height(0) - height(kb));
                if (drop > 0)
                    jump.push_back(Launch{LaunchKind::k_jump, p, b, drop, at(best), at(kb)});
            }
        }
    }
    std::vector<Launch> out;
    for (std::vector<Launch>* kind : {&down, &jump}) {
        std::stable_sort(kind->begin(), kind->end(),
                         [](Launch const& a, Launch const& c) { return a.drop_mm > c.drop_mm; });
        std::size_t const first_kept = out.size();
        for (Launch const& c : *kind) {
            bool const near = std::any_of(
                out.begin() + static_cast<std::ptrdiff_t>(first_kept), out.end(),
                [&](Launch const& k) {
                    double const d = std::hypot(static_cast<double>(c.spawn.x_mm - k.spawn.x_mm),
                                                static_cast<double>(c.spawn.y_mm - k.spawn.y_mm));
                    int db = std::abs(c.bearing - k.bearing);
                    db = std::min(db, k_launch_bearings - db);
                    return d < k_launch_spacing_mm && db <= k_launch_spacing_bearings;
                });
            if (near) continue;
            out.push_back(c);
            if (out.size() - first_kept >= k_launches_per_kind) break;
        }
    }
    return out;
}

std::vector<std::string> surveyLines(GameMap const& map, std::string_view map_name,
                                     std::uint8_t team, suit::SuitType suit) {
    std::vector<std::string> out;
    for (std::uint8_t const t : {team, static_cast<std::uint8_t>(3 - team)}) {
        RouteStands const stands = *route::routeStands(map, t);
        AccessFan const fan = accessFan(map, stands.enemy, stands.own);
        std::string row;
        for (bool const open : fan.open) row += open ? 'o' : '.';
        out.push_back(std::format("survey fan map={} enemy_of={} fan={}", map_name, int{t}, row));
        for (AccessGate const& g : accessGates(map, t)) {
            out.push_back(std::format(
                "survey gate map={} enemy_of={} rel_deg={:.2f} width={} x_mm={} y_mm={} "
                "drop_mm={}",
                map_name, int{t}, g.centre_half * 5.625, g.width, g.gate.x_mm, g.gate.y_mm,
                g.drop_mm));
        }
    }
    for (Launch const& l : spawnLaunches(map, team, suit)) {
        std::string line = std::format(
            "survey launch map={} team={} kind={} spawn_x_mm={} spawn_y_mm={} bearing_deg={:.1f} "
            "drop_mm={} first_x_mm={} first_y_mm={}",
            map_name, int{team}, l.kind == LaunchKind::k_downhill ? "downhill" : "jump",
            l.spawn.x_mm, l.spawn.y_mm, l.bearing * 22.5, l.drop_mm, l.first.x_mm, l.first.y_mm);
        if (l.second)
            line += std::format(" second_x_mm={} second_y_mm={}", l.second->x_mm, l.second->y_mm);
        out.push_back(std::move(line));
    }
    return out;
}

}  // namespace unbound::route_search
