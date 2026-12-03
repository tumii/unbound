/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_search/route_io.hpp"

#include <charconv>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>

#include "unbound/common/suit/suits.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

/// \brief Parses a decimal int32 that fills all of `text`.
std::optional<std::int32_t> parseInt(std::string_view text) {
    std::int32_t v = 0;
    auto const [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (ec != std::errc{} || ptr != text.data() + text.size() || text.empty()) return std::nullopt;
    return v;
}

/// \brief The "invalid value" error of flag `flag` and value `value`.
std::string invalidValue(std::string_view flag, std::string_view value) {
    return "invalid value for " + std::string{flag} + ": '" + std::string{value} + "'";
}

}  // namespace

std::string routeTraceTsv(std::span<RouteTraceRow const> trace) {
    std::string out =
        "tick\tx_mm\ty_mm\tz_mm\tvx_mm_s\tvy_mm_s\tvz_mm_"
        "s\tenergy\tshield\tarmor\tgrounded\tleg\tcarrying\t"
        "view_yaw\tjet\tski\tfire\tjump\tleft\tright\n";
    auto field = [&out](auto v, bool last = false) {
        out += std::to_string(v);
        out += last ? '\n' : '\t';
    };
    for (RouteTraceRow const& r : trace) {
        field(r.tick);
        field(r.x_mm);
        field(r.y_mm);
        field(r.z_mm);
        field(r.vx_mm_s);
        field(r.vy_mm_s);
        field(r.vz_mm_s);
        field(r.energy);
        field(r.shield);
        field(r.armor);
        field(r.grounded ? 1 : 0);
        field(r.leg);
        field(r.carrying ? 1 : 0);
        field(static_cast<int>(r.view_yaw));
        field(r.jet_held ? 1 : 0);
        field(r.ski_held ? 1 : 0);
        field(r.fire_pressed ? 1 : 0);
        field(r.jump_pressed ? 1 : 0);
        field(r.move_left ? 1 : 0);
        field(r.move_right ? 1 : 0, true);
    }
    return out;
}

std::variant<RouteArgs, std::string> parseRouteArgs(std::span<std::string_view const> args) {
    RouteArgs out;
    bool have_map = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const flag = args[i];
        bool const known = flag == "--map" || flag == "--team" || flag == "--suit" ||
                           flag == "--jobs" || flag == "--starts" ||
                           flag == "--max-rollouts-per-start" || flag == "--armor-budget-pct" ||
                           flag == "--route" || flag == "--out" || flag == "--trace" ||
                           flag == "--spawn-grid" || flag == "--seeds" || flag == "--depth-bases";
        if (flag == "--survey") {
            out.survey = true;
            continue;
        }
        if (!known) return "unknown flag '" + std::string{flag} + "'";
        if (i + 1 >= args.size()) return "missing value for " + std::string{flag};
        std::string_view const value = args[++i];
        if (flag == "--map") {
            out.map = std::string{value};
            have_map = true;
        } else if (flag == "--suit") {
            std::optional<suit::SuitType> const s = suit::suitFromName(value);
            if (!s) return invalidValue(flag, value);
            out.suit = *s;
        } else if (flag == "--spawn-grid") {
            if (value == "even") {
                out.spawn_grids = {SpawnGrid::k_even};
            } else if (value == "high") {
                out.spawn_grids = {SpawnGrid::k_high};
            } else if (value == "both") {
                out.spawn_grids = {SpawnGrid::k_even, SpawnGrid::k_high};
            } else {
                return invalidValue(flag, value);
            }
        } else if (flag == "--seeds") {
            if (value == "plain") {
                out.seed_families = {SeedFamily::k_plain};
            } else if (value == "modes") {
                out.seed_families = {SeedFamily::k_modes};
            } else if (value == "both") {
                out.seed_families = {SeedFamily::k_plain, SeedFamily::k_modes};
            } else if (value == "site") {
                out.seed_families = {SeedFamily::k_site};
            } else if (value == "all") {
                out.seed_families = {SeedFamily::k_plain, SeedFamily::k_modes, SeedFamily::k_site};
            } else {
                return invalidValue(flag, value);
            }
        } else if (flag == "--route") {
            out.route_file = std::string{value};
        } else if (flag == "--out") {
            out.out_file = std::string{value};
        } else if (flag == "--trace") {
            out.trace_file = std::string{value};
        } else {
            std::optional<std::int32_t> const n = parseInt(value);
            if (!n) return invalidValue(flag, value);
            if (flag == "--team") {
                if (*n != 1 && *n != 2) return invalidValue(flag, value);
                out.team = static_cast<std::uint8_t>(*n);
            } else if (flag == "--jobs") {
                if (*n < 1) return invalidValue(flag, value);
                out.jobs = *n;
            } else if (flag == "--starts") {
                if (*n < 1) return invalidValue(flag, value);
                out.starts = *n;
            } else if (flag == "--max-rollouts-per-start") {
                if (*n < 0) return invalidValue(flag, value);
                out.max_rollouts_per_start = *n;
            } else if (flag == "--depth-bases") {
                if (*n < 0) return invalidValue(flag, value);
                out.depth_bases = *n;
            } else {
                if (*n < 0 || *n > 100) return invalidValue(flag, value);
                out.armor_budget_pct = *n;
            }
        }
    }
    if (!have_map) return std::string{"missing --map"};
    if (out.survey && out.route_file) return std::string{"--survey excludes --route"};
    if (out.route_file && out.out_file) return std::string{"--route excludes --out"};
    return out;
}

}  // namespace unbound::route_search
