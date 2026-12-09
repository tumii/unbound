/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The geometric site survey of a flag run: the access gates of a flag stand (the plan bearings a
// runner can fly straight in and out by) and the launches of a team's spawn area (where a downhill
// start or a jump start meets a long downslope). Pure; reads the map, writes nothing.

namespace unbound::route_search {

/// \brief Plan bearings an access fan tests.
inline constexpr int k_access_bearings = 32;
/// \brief Length of an access slice along its bearing, in cells.
inline constexpr int k_slice_cells = 80;
/// \brief Size of one slice cell, mm (along the bearing and in height).
inline constexpr double k_slice_cell_mm = 1000.0;
/// \brief Slice cells below the stand z.
inline constexpr int k_slice_cells_below = 5;
/// \brief Slice cells above the stand z.
inline constexpr int k_slice_cells_above = 50;
/// \brief Lower body test height above a cell's feet on the slice line, mm.
inline constexpr double k_body_low_mm = 300.0;
/// \brief Upper body test height above a cell's feet on the slice line, mm.
inline constexpr double k_body_high_mm = 1500.0;
/// \brief Height above the feet of the two side test points, mm.
inline constexpr double k_body_side_z_mm = 900.0;
/// \brief Offset of the two side test points across the slice line, mm.
inline constexpr double k_body_side_mm = 500.0;
/// \brief Flood seed cells have s at most this many cells.
inline constexpr int k_seed_cells_s = 1;
/// \brief Flood seed cells have |dz| at most this many cells (the touch cylinder).
inline constexpr int k_seed_cells_dz = 3;
/// \brief The suit whose capsule a flood seed cell's flag line (flagLineClear) starts from: the
///   route search's default runner.
inline constexpr suit::SuitType k_access_suit = suit::SuitType::k_light;
/// \brief Most bearings one gate sector covers (90 deg).
inline constexpr int k_sector_max_bearings = 8;
/// \brief Distance of a gate point from its stand, mm (where the final leg's zone starts).
inline constexpr std::int64_t k_gate_mm = 120000;
static_assert(k_gate_mm == route::k_final_zone_mm);

/// \brief Plan bearings a launch profile is taken along.
inline constexpr int k_launch_bearings = 16;
/// \brief Distance between two launch profile samples, mm.
inline constexpr std::int64_t k_profile_step_mm = 4000;
/// \brief Most samples of a launch profile (0..200 m).
inline constexpr int k_profile_samples = 51;
/// \brief Fewest samples a launch profile needs to be used.
inline constexpr int k_profile_min_samples = 4;
/// \brief Last profile index a downhill descent may start at (40 m).
inline constexpr int k_downhill_start_max = 10;
/// \brief Fall over one profile step a downhill descent needs, mm (a 10 % grade).
inline constexpr double k_downhill_fall_mm = 400.0;
/// \brief Launches kept per kind.
inline constexpr std::size_t k_launches_per_kind = 6;
/// \brief Two kept launches have spawns at least this far apart, mm, unless their bearings differ
///   by more than k_launch_spacing_bearings.
inline constexpr double k_launch_spacing_mm = 40000.0;
/// \brief Bearing steps within which the spawn spacing applies.
inline constexpr int k_launch_spacing_bearings = 1;

/// \brief Which bearings around a stand a runner can fly straight in by, and how low.
/// \detail Index k is the bearing front + k * 360/32 deg, counter-clockwise, where front is the
///   plan direction from the stand toward `toward` (accessFan's argument). `rim_dz_m[k]`: the
///   lowest cell (metres relative to the stand z) at which the flood reached the slice's far end;
///   meaningful only where open[k] (0 elsewhere).
struct AccessFan {
    std::array<bool, k_access_bearings> open{};
    std::array<std::int32_t, k_access_bearings> rim_dz_m{};
    friend bool operator==(AccessFan const&, AccessFan const&) = default;
};

/// \brief The access fan of `stand`, front toward `toward` (plan).
/// \pre `toward` differs from the stand in plan; buildRegionIndex has run on `map`.
/// \detail Per bearing, a vertical slice of cells s = 0..80 (1 m along the bearing) x dz = -5..50
///   (1 m, feet height relative to stand.z_mm). A cell is free when none of these is solid: the
///   points at feet + 300 mm and feet + 1500 mm on the slice line, and the points 500 mm to each
///   side across it at feet + 900 mm. "Solid" means clearanceAlong(map, p, up, 0.5, 1.0, 0.0).hit.
///   The flood starts from the free cells with s <= 1 and |dz| <= 3 from whose feet a k_access_suit
///   agent has a clear flag line to the stand (flagLineClear, with the stand point as the pole
///   base) and spreads 4-connected through free cells. open[k] is true when it reaches s = 80. A
///   stand enclosed except along a tunnel is open only on bearings whose straight plan line runs
///   out through the tunnel; a stand on open ground or a roof is open on every bearing; a stand
///   enclosed on every side, or in a pit whose rim lies more than 50 m above it, is closed on
///   every bearing. Pure, thread-safe.
[[nodiscard]] AccessFan accessFan(GameMap const& map, route::StandPoint const& stand,
                                  route::StandPoint const& toward);

/// \brief One way into or out of a stand: a sector of open bearings and the gate point on it.
/// \detail `centre_half`: the sector centre in half bearing steps from front (0..63, i.e.
///   centre_half * 5.625 deg CCW). `width`: open bearings in the sector (1..8). `gate`: stand +
///   k_gate_mm along the centre, rounded to mm. `drop_mm`: stand.z_mm - spawnSurfaceHeight at the
///   gate, rounded (positive: the ground falls away toward the gate).
struct AccessGate {
    std::int32_t centre_half = 0;
    std::int32_t width = 0;
    route::RouteWaypoint gate;
    std::int64_t drop_mm = 0;
    friend bool operator==(AccessGate const&, AccessGate const&) = default;
};

/// \brief The gates of the enemy stand of `team` (front toward the own stand).
/// \pre routeStands(map, team) has a value; buildRegionIndex has run.
/// \detail fan = accessFan(map, enemy, own). All 32 bearings open: four sectors of width 8 with
///   centre_half 0, 16, 32, 48 (front, left, back, right). None open: empty. Otherwise every
///   maximal circular run of open bearings (a run through bearings 31 and 0 is one run), in order
///   of its first bearing counted CCW from the first closed bearing after bearing 0. A run of n
///   bearings is split into p = ceil(n / 8) pieces; piece i covers run offsets [i*n/p, (i+1)*n/p)
///   (integer division), so the widths differ by at most 1 and the sum of widths equals n. Each
///   piece gives one gate at its centre (centre_half = 2 * first + width - 1, modulo 64, with
///   first the piece's first bearing). Gates outside effectivePlayBounds(map) are dropped. Exits
///   use the same gates (the geometry is reversible). Pure.
[[nodiscard]] std::vector<AccessGate> accessGates(GameMap const& map, std::uint8_t team);

/// \brief The legal points of a fractions grid per zone of `team`.
/// \detail Zones with team_id == team or 0, in map order, one inner vector per such zone with a
///   polygon or circle footprint (other shapes contribute no inner vector). Per zone its bounding
///   box (polygon: vertex min/max; circle: centre +- radius) and the points (x0 + (x1 - x0) * fx,
///   y0 + (y1 - y0) * fy) for fy in fractions_y (outer) and fx in fractions_x (inner), rounded to
///   whole mm, kept where spawnPickAllowed(map, team, {}, x, y, {}, 0.0) accepts the rounded
///   point. An empty fractions span gives empty inner vectors. Pure.
[[nodiscard]] std::vector<std::vector<route::RouteWaypoint>> legalZoneGrid(
    GameMap const& map, std::uint8_t team, std::span<double const> fractions_x,
    std::span<double const> fractions_y);

/// \brief legalZoneGrid with the fractions (2i+1)/16, i = 0..7, on both axes. Pure.
[[nodiscard]] std::vector<std::vector<route::RouteWaypoint>> legalSpawnGridDenseZones(
    GameMap const& map, std::uint8_t team);

/// \brief Every legal point of the 8x8 grid per zone of `team` (legalSpawnGrid's k_high points
///   before its 20 % cut): legalSpawnGridDenseZones concatenated in zone order. Pure.
/// \detail Zones of `team` and of team 0 (polygon or circle footprints); per zone the fractions
///   (2i+1)/16 of its bounding box on both axes, rows (y) outer, columns (x) inner, rounded to
///   mm; a point is kept when spawnPickAllowed accepts it with no zone owners and no
///   reservations.
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGridDense(GameMap const& map,
                                                                    std::uint8_t team);

/// \brief How a launch leaves the spawn.
/// \detail k_downhill: the runner jets flat from the airborne spawn into a descent that starts
///   close by. k_jump: the runner lands, flicks a disc jump and arcs onto a downslope inside the
///   suit's jump window.
enum class LaunchKind : std::uint8_t { k_downhill, k_jump };

/// \brief One launch: where it spawns, which bearing it takes, and where its legs end.
/// \detail `bearing`: 0..15, absolute plan angle bearing * 22.5 deg CCW from +x. `drop_mm`: the
///   spawn surface minus the lowest surface reached (see spawnLaunches), > 0. `first`: the first
///   waypoint (k_downhill: the bottom of the descent; k_jump: the landing point). `second`: the
///   bottom of the descent after a jump landing; nullopt for k_downhill.
struct Launch {
    LaunchKind kind = LaunchKind::k_downhill;
    route::RouteWaypoint spawn;
    std::int32_t bearing = 0;
    std::int64_t drop_mm = 0;
    route::RouteWaypoint first;
    std::optional<route::RouteWaypoint> second;
    friend bool operator==(Launch const&, Launch const&) = default;
};

/// \brief The landing window of a jump launch for `suit`, mm from the spawn: {lo, hi}, 0 < lo < hi.
/// \detail [0.4 R, R], R the suit's flick reach from an air start on flat ground, rounded to whole
///   profile steps (multiples of k_profile_step_mm): light {84000, 208000}, medium {40000, 100000},
///   heavy {44000, 112000}. A profile ends at 200 m, so light's effective top is 200 m.
[[nodiscard]] std::pair<std::int64_t, std::int64_t> jumpLandingWindow(suit::SuitType suit);

/// \brief The launches of `team` for `suit`: at most k_launches_per_kind per kind, downhill first.
/// \pre buildRegionIndex has run on `map` when it has regions (the surface samples need it).
/// \detail For every legalSpawnGridDense point P and bearing b = 0..15: the profile H[k] =
///   spawnSurfaceHeight at P + k * 4000 mm along b, k = 0..50, ending before the first sample
///   outside effectivePlayBounds(map); profiles with fewer than 4 samples are skipped (n = sample
///   count). bottom(k) = the largest j >= k with H[i+1] < H[i] for every i in [k, j) and j < n.
///   k_downhill: the first k0 <= 10 with k0 + 1 < n and H[k0+1] < H[k0] - 400; drop = H[0] -
///   min(H[0..bottom(k0)]); first = the point at bottom(k0).
///   k_jump: over k in [ceil(lo / 4000), floor(hi / 4000)] with k + 2 < n and H[k] < H[0], the k
///   with the largest H[k] - H[k+2] > 0 (ties to the lower k); drop = H[0] - H[bottom(k)]; first =
///   the point at k, second = the point at bottom(k). [lo, hi] = jumpLandingWindow(suit).
///   Candidates with drop <= 0 are dropped. Per kind: stable sort by drop descending (ties keep
///   point-then-bearing order), then keep greedily, skipping a candidate when a kept one has
///   spawns < 40000 mm apart and bearings at most 1 step apart (circularly), until
///   k_launches_per_kind are kept. Points rounded to mm; drop_mm rounded. Flat ground gives no
///   launches. Pure.
[[nodiscard]] std::vector<Launch> spawnLaunches(GameMap const& map, std::uint8_t team,
                                                suit::SuitType suit);

/// \brief The survey as text lines (no trailing newline each), for `route_search --survey`:
///   for each team t in {team, 3 - team}, "survey fan map=<stem> enemy_of=<t> fan=<32 chars o|.>"
///   (accessFan(enemy, own) of t's stands, bearing 0 first) then one "survey gate map=<stem>
///   enemy_of=<t> rel_deg=<centre_half*5.625, 2 decimals> width=<n> x_mm=<x> y_mm=<y>
///   drop_mm=<d>" per accessGates(map, t); then per spawnLaunches(map, team, suit) "survey launch
///   map=<stem> team=<team> kind=<downhill|jump> spawn_x_mm=<x> spawn_y_mm=<y>
///   bearing_deg=<b*22.5, 1 decimal> drop_mm=<d> first_x_mm=<x> first_y_mm=<y>" plus
///   " second_x_mm=<x> second_y_mm=<y>" when second is set. Single spaces; <stem> is `map_name`.
///   Pure.
/// \pre routeStands(map, team) has a value; buildRegionIndex has run.
[[nodiscard]] std::vector<std::string> surveyLines(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit);

}  // namespace unbound::route_search
