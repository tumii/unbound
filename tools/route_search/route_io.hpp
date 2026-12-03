/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The search CLI's text formats: the per-tick trace TSV and the command line. The route JSON is
// src/unbound/route/route_file.hpp.

namespace unbound::route_search {

/// \brief The trace as TSV: a header line "tick\tx_mm\ty_mm\tz_mm\tvx_mm_s\tvy_mm_s\tvz_mm_s\t
///   energy\tshield\tarmor\tgrounded\tleg\tcarrying\tview_yaw\tjet\tski\tfire\tjump\tleft\tright",
///   then one line per row in that field order, integers, bools as 0/1, '\n' after every line.
[[nodiscard]] std::string routeTraceTsv(std::span<RouteTraceRow const> trace);

/// \brief The CLI's request.
struct RouteArgs {
    std::string map;
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t jobs = 0;
    std::int32_t starts = 3;
    std::int32_t max_rollouts_per_start = 1000;
    std::int32_t armor_budget_pct = k_default_armor_budget_pct;
    std::int32_t depth_bases = 4;
    std::optional<std::string> route_file;
    std::optional<std::string> out_file;
    std::optional<std::string> trace_file;
    std::vector<SpawnGrid> spawn_grids = {SpawnGrid::k_even, SpawnGrid::k_high};
    std::vector<SeedFamily> seed_families = {SeedFamily::k_plain, SeedFamily::k_modes,
                                             SeedFamily::k_site};
    bool survey = false;
    friend bool operator==(RouteArgs const&, RouteArgs const&) = default;
};

/// \brief Parses the CLI (argv without the program name). Grammar:
///   --map <stem> (required) [--team 1|2] [--suit light|medium|heavy] [--jobs N>=1]
///   [--starts N>=1] [--max-rollouts-per-start N>=0] [--armor-budget-pct 0..100]
///   [--spawn-grid even|high|both] [--seeds plain|modes|both|site|all] [--route FILE] [--out FILE]
///   [--trace FILE] [--depth-bases N>=0] [--survey]
/// \detail `--spawn-grid` sets `spawn_grids`: even gives {k_even}, high {k_high}, both
///   {k_even, k_high} (also the default). `--seeds` sets `seed_families`: plain gives {k_plain},
///   modes {k_modes}, both {k_plain, k_modes}, site {k_site}, all {k_plain, k_modes, k_site}
///   (also the default). `--depth-bases` sets `depth_bases` (default 4; 0: no depth stage). All
///   three are parsed and ignored with --route. `--survey` takes no value and sets `survey` (print
///   the site survey instead of searching); with it, --out, --trace and the search flags are parsed
///   and ignored. `jobs` 0 in the result means "not given" (the binary uses the clamped hardware
///   concurrency). Numbers are decimal int32, the whole value consumed. Errors (returned as the
///   string, exactly), checked in this order: per flag left to right "unknown flag '<f>'", "missing
///   value for <f>", "invalid value for <f>: '<v>'" (bad number, out of range, unknown suit, spawn
///   grid or seed family, team not 1 or 2); then "missing --map"; then, with --survey, "--survey
///   excludes --route"; then
///   "--route excludes --out" (a saved route is only evaluated). Flags may repeat; the last wins.
[[nodiscard]] std::variant<RouteArgs, std::string> parseRouteArgs(
    std::span<std::string_view const> args);

}  // namespace unbound::route_search
