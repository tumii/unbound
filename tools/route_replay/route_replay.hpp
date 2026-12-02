/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <variant>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"

// tools/route_replay: a route run through the route stepper (stepRouteRun) and recorded tick by
// tick as a server replay, which `./play --replay` plays with the runner followed.

namespace unbound::route_replay {

/// \brief Run ticks a replay records after the capture tick by default, as ms (2 s).
inline constexpr std::int32_t k_default_tail_ms = 2000;
/// \brief Largest `--tail-ms`.
inline constexpr std::int32_t k_max_tail_ms = 10000;

/// \brief A parsed route_replay command line.
struct RouteReplayArgs {
    std::string route_file;
    std::string out_file;
    std::int32_t tail_ms = k_default_tail_ms;
    friend bool operator==(RouteReplayArgs const&, RouteReplayArgs const&) = default;
};

/// \brief Parses the CLI (argv without the program name). Grammar:
///   --route FILE (required) --out FILE (required) [--tail-ms N]
/// \detail N is a decimal int32 in [0, k_max_tail_ms] and a multiple of 10, the whole value
///   consumed. Flags may repeat; the last wins. Errors (returned as the string, exactly), checked
///   in this order: per flag left to right "unknown flag '<f>'", "missing value for <f>",
///   "invalid value for --tail-ms: '<v>'"; then "missing --route"; then "missing --out"; then
///   "--out must end in .ubreplay". Pure.
[[nodiscard]] std::variant<RouteReplayArgs, std::string> parseRouteReplayArgs(
    std::span<std::string_view const> args);

/// \brief How a recorded run ended.
enum class RouteReplayEnd : std::uint8_t { k_captured, k_lost_body, k_timeout };

/// \brief What recordRouteReplay wrote and saw.
/// \detail `file`: the recording inside `work_dir`, under RecordingSession's name. `grab_tick` /
///   `capture_tick`: the run tick (0 = the first tick after the settle) of the runner's first
///   k_grabbed / k_captured, -1 when none.
struct RouteReplayResult {
    std::filesystem::path file;
    std::int32_t settle_ticks = 0;
    std::int32_t run_ticks = 0;
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
    RouteReplayEnd end = RouteReplayEnd::k_timeout;
};

/// \brief Runs `route` on `map` through startRouteRun/stepRouteRun and records every tick as a
///   server replay in `work_dir`.
/// \pre route::routeShapeValid(route); route::routeStands(map, route.team) has a value; tail_ms in
///   [0, k_max_tail_ms] and a multiple of 10; `work_dir` exists and is writable.
/// \detail Ticks: every settle tick, then run ticks until the first of these holds before a step:
///   the runner is gone (k_lost_body); run_ticks == k_max_rollout_ticks (k_timeout); a capture
///   happened and tail_ms / 10 run ticks followed it (k_captured). There is no stall end. Per
///   tick the file gets the stepped world, the applied one-entry WorldInput and the presentation
///   folded by foldWorldPresentation from the previous one (empty before the first tick), with
///   no messages. File: role server, fidelity k_high, map stem route.map_name, started 0, a
///   k_viewer naming k_ego_agent_id with every key frame group; its worlds run from recording
///   time 0 (the world after the first settle tick) to (settle_ticks + run_ticks - 1) *
///   k_physics_tick_ns. The world at recording time k * k_physics_tick_ns equals the RouteRun
///   world after its (k+1)-th stepRouteRun. grab_tick and capture_tick equal
///   rollRoute(map, route, any options).score's whenever that rollout did not end k_stalled.
///   Equal arguments give a byte-identical file.
/// \throws std::runtime_error whatever RecordingSession throws when the file cannot be created.
[[nodiscard]] RouteReplayResult recordRouteReplay(GameMap const& map, route::Route const& route,
                                                  std::int32_t tail_ms,
                                                  std::filesystem::path const& work_dir);

/// \brief The binary's stdout line, without a trailing newline:
///   "route_replay map=<stem> team=<t> suit=<s> end=<captured|lost_body|timeout>
///   settle_ticks=<n> run_ticks=<n> grab_ms=<g> capture_ms=<c> return_ms=<r> out=<out>", one
///   space between fields, where s = suit::name(route.suit) (light, medium or heavy), g = grab_tick
///   * 10, c = capture_tick * 10 (each -1 when its tick is -1) and r = (capture_tick - grab_tick) *
///   10 when both are >= 0, else -1. return_ms is the same quantity as route_search's stdout
///   `return_ms`. Pure.
[[nodiscard]] std::string routeReplayLine(route::Route const& route,
                                          RouteReplayResult const& result, std::string_view out);

}  // namespace unbound::route_replay
