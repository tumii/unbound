/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_replay/route_replay.hpp"

#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound::route_replay {

namespace {

/// \brief `text` as a --tail-ms value: the whole text a decimal int32 in [0, k_max_tail_ms] and a
///   multiple of 10, else nullopt.
std::optional<std::int32_t> parseTailMs(std::string_view text) {
    std::int32_t value = 0;
    char const* const end = text.data() + text.size();
    auto const [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    if (value < 0 || value > k_max_tail_ms || value % 10 != 0) return std::nullopt;
    return value;
}

/// \brief `tick` as ms, -1 when `tick` is -1.
std::int64_t tickMs(std::int32_t tick) { return tick < 0 ? -1 : std::int64_t{tick} * 10; }

/// \brief The line token of `end`.
std::string_view endToken(RouteReplayEnd end) {
    switch (end) {
        case RouteReplayEnd::k_captured:
            return "captured";
        case RouteReplayEnd::k_lost_body:
            return "lost_body";
        case RouteReplayEnd::k_timeout:
            return "timeout";
    }
    return "timeout";
}

}  // namespace

std::variant<RouteReplayArgs, std::string> parseRouteReplayArgs(
    std::span<std::string_view const> args) {
    RouteReplayArgs parsed;
    bool have_route = false;
    bool have_out = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const flag = args[i];
        if (flag != "--route" && flag != "--out" && flag != "--tail-ms")
            return "unknown flag '" + std::string{flag} + "'";
        if (i + 1 >= args.size()) return "missing value for " + std::string{flag};
        std::string_view const value = args[++i];
        if (flag == "--route") {
            parsed.route_file = std::string{value};
            have_route = true;
        } else if (flag == "--out") {
            parsed.out_file = std::string{value};
            have_out = true;
        } else {
            std::optional<std::int32_t> const tail = parseTailMs(value);
            if (!tail) return "invalid value for --tail-ms: '" + std::string{value} + "'";
            parsed.tail_ms = *tail;
        }
    }
    if (!have_route) return std::string{"missing --route"};
    if (!have_out) return std::string{"missing --out"};
    if (!parsed.out_file.ends_with(".ubreplay")) return std::string{"--out must end in .ubreplay"};
    return parsed;
}

RouteReplayResult recordRouteReplay(GameMap const& map, route::Route const& route,
                                    std::int32_t tail_ms, std::filesystem::path const& work_dir) {
    replay::Settings settings;
    settings.fidelity = replay::Fidelity::k_high;
    settings.record_on_start = false;
    settings.directory = work_dir;
    replay::RecordingSession session(replay::Role::k_server, settings);
    session.beginMap(route.map_name, 0);
    session.setServerViewer(k_ego_agent_id);

    RouteReplayResult result;
    result.file = work_dir / session.start(replay::Fidelity::k_high, 0);

    route::RouteRun run = route::startRouteRun(map, route);
    WorldPresentation presentation;
    std::int32_t const tail_ticks = tail_ms / 10;
    for (;;) {
        if (route::routeRunner(run) == nullptr) {
            result.end = RouteReplayEnd::k_lost_body;
            break;
        }
        if (run.run_ticks == route::k_max_rollout_ticks) {
            result.end = RouteReplayEnd::k_timeout;
            break;
        }
        if (result.capture_tick >= 0 && run.run_ticks - result.capture_tick - 1 == tail_ticks) {
            result.end = RouteReplayEnd::k_captured;
            break;
        }
        WorldState const before = run.world;
        route::RouteStepResult const step = route::stepRouteRun(map, route, &run);
        presentation = foldWorldPresentation(presentation, before, run.world, step.events);
        WorldInput const applied{{AgentInput{step.input}}};
        session.serverTick(run.world, &applied, {}, presentation);
        if (step.settle) continue;
        for (FlagEvent const& event : step.events.flags) {
            if (event.agent != k_ego_agent_id) continue;
            if (event.kind == FlagEventKind::k_grabbed && result.grab_tick < 0)
                result.grab_tick = run.run_ticks - 1;
            if (event.kind == FlagEventKind::k_captured && result.capture_tick < 0)
                result.capture_tick = run.run_ticks - 1;
        }
    }
    session.stop();
    result.settle_ticks = run.settle_ticks;
    result.run_ticks = run.run_ticks;
    return result;
}

std::string routeReplayLine(route::Route const& route, RouteReplayResult const& result,
                            std::string_view out) {
    std::int64_t const return_ms = result.grab_tick >= 0 && result.capture_tick >= 0
                                       ? (std::int64_t{result.capture_tick} - result.grab_tick) * 10
                                       : -1;
    std::string line = "route_replay map=" + route.map_name;
    line += " team=" + std::to_string(static_cast<int>(route.team));
    line += " suit=" + std::string{suit::name(route.suit)};
    line += " end=" + std::string{endToken(result.end)};
    line += " settle_ticks=" + std::to_string(result.settle_ticks);
    line += " run_ticks=" + std::to_string(result.run_ticks);
    line += " grab_ms=" + std::to_string(tickMs(result.grab_tick));
    line += " capture_ms=" + std::to_string(tickMs(result.capture_tick));
    line += " return_ms=" + std::to_string(return_ms);
    line += " out=" + std::string{out};
    return line;
}

}  // namespace unbound::route_replay
