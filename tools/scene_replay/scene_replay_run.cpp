/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_replay/scene_replay_run.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_viewer/scene_digest.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"

namespace unbound::tools {

namespace {

/// \brief `color` as an opaque Color, or `fallback` when unset.
[[nodiscard]] Color opaqueOr(std::optional<SceneColor> const& color, Color fallback) {
    if (!color) return fallback;
    return Color{static_cast<U8>(color->r), static_cast<U8>(color->g), static_cast<U8>(color->b),
                 255};
}

/// \brief The run-time state of one route agent.
struct RouteAgentRun {
    SceneRouteAgent const* agent = nullptr;
    route::RouteStands stands;
    route::FollowerState follower;
    std::int32_t max_energy = 0;
    bool stopped = false;
};

/// \brief The body of agent `id` in `world`, or nullptr when absent.
[[nodiscard]] PlayerState const* findAgent(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == id) return &agent;
    }
    return nullptr;
}

}  // namespace

std::optional<std::string> applySceneRouteAgents(SceneScript* script,
                                                 std::span<SceneRouteAgent const> route_agents,
                                                 GameMap const& map, ModeKind mode) {
    std::vector<SceneRouteAgent const*> ordered;
    ordered.reserve(route_agents.size());
    for (SceneRouteAgent const& entry : route_agents) ordered.push_back(&entry);
    std::ranges::sort(ordered, {}, [](SceneRouteAgent const* entry) { return entry->agent; });

    int const team_count = rulesFor(mode).team_count;
    for (SceneRouteAgent const* entry : ordered) {
        route::Route const& route = entry->route;
        std::string const agent = "agent " + std::to_string(entry->agent) + ": ";
        if (!route::routeShapeValid(route)) return agent + "route is not valid";
        if (route.map_name != script->map_name) {
            return agent + "route is for map '" + route.map_name + "'";
        }
        if (route.team > team_count) {
            return agent + "route team " + std::to_string(route.team) + " is beyond " +
                   std::string(modeName(mode)) + "'s " + std::to_string(team_count) + " teams";
        }
        if (!route::routeStands(map, route.team)) {
            return agent + "map has no stands for route team " + std::to_string(route.team);
        }
    }

    for (SceneRouteAgent const* entry : ordered) {
        route::Route const& route = entry->route;
        SceneAgentSpec& spec = script->agents[static_cast<std::size_t>(entry->agent)];
        double const x = static_cast<double>(route.spawn_x_mm);
        double const y = static_cast<double>(route.spawn_y_mm);
        spec.suit = route.suit;
        spec.weapons = route.weapons;
        spec.loadout_index = 0;
        spec.arm_item = ArmItem::k_grenade;
        spec.grenade = std::nullopt;
        spec.team = route.team;
        spec.x_mm = x;
        spec.y_mm = y;
        spec.z_mm = toMillimetersF64(spawnSurfaceHeight(map, x * mm, y * mm)) +
                    k_spawn_height_above_ground_mm;
        spec.yaw_deg = 0.0;
        if (entry->agent == 0) {
            script->suit = route.suit;
            script->weapons = route.weapons;
            script->loadout_index = 0;
            script->arm_item = ArmItem::k_grenade;
            script->grenade = std::nullopt;
            script->ego_team = route.team;
            script->spawn = SceneSpawn::k_air;
        }
    }
    return std::nullopt;
}

ModeRules sceneReplayRules(ModeKind mode) {
    ModeRules rules = rulesFor(mode);
    rules.warmup_s = 0;
    rules.suit_cap_thirds.fill(3);
    return rules;
}

ModeRules sceneReplayRules(SceneReplayOptions const& options) {
    ModeRules const rules = sceneReplayRules(options.mode);
    if (!options.preset) return rules;
    return withModePreset(rules, *findModePreset(*options.preset));
}

Vec3<ExactSpeed> sceneStagedVelocity(double yaw_deg, double pitch_deg, int kmh) {
    double const yaw = yaw_deg * std::numbers::pi / 180.0;
    double const pitch = pitch_deg * std::numbers::pi / 180.0;
    double const speed_mm_s = static_cast<double>(kmh) * 10000.0 / 36.0;
    auto const component = [&](double unit) {
        return static_cast<std::int64_t>(std::llround(unit * speed_mm_s)) * (mm / s);
    };
    return Vec3<ExactSpeed>{component(std::cos(pitch) * std::cos(yaw)),
                            component(std::cos(pitch) * std::sin(yaw)), component(std::sin(pitch))};
}

AgentIdentity sceneAgentIdentity(SceneAgentSpec const& spec) {
    AgentIdentity identity;
    identity.name = spec.name.value_or(std::string(botDisplayName(spec.suit)));
    identity.body_color = opaqueOr(spec.body_color, Color{255, 255, 255, 255});
    identity.effect_color = opaqueOr(spec.effect_color, Color{0, 255, 255, 255});
    return identity;
}

SceneReplayResult runSceneReplay(SceneReplayArgs const& args, GameMap const& base_map,
                                 GameConfig const& config, std::filesystem::path const& work_dir,
                                 std::span<SceneRouteAgent const> route_agents) {
    SceneScript const& script = args.script;
    SceneSetup const setup = buildSceneSetup(script, base_map, config);
    GameMap const& map = setup.map;

    WorldState host_world = setup.world;
    host_world.flags.clear();
    LoopbackLink link;
    GameHost host(
        map, host_world, &link.server(),
        [map](Loadout const& loadout, double x_mm, double y_mm) {
            return makeSpawnState(map, x_mm, y_mm, loadout, NanosecondI64{});
        },
        256, 5);
    host.setModeRules(sceneReplayRules(args.options));
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        AgentIdentity identity = sceneAgentIdentity(script.agents[i]);
        if (i == 0) {
            host.setLocalIdentity(std::move(identity));
        } else {
            host.setBotIdentity(i, std::move(identity));
        }
    }

    replay::Settings settings;
    settings.fidelity = replay::Fidelity::k_high;
    settings.record_on_start = false;
    settings.directory = work_dir;
    replay::RecordingSession session(replay::Role::k_server, settings);
    host.setRecordFeed(true);
    session.beginMap(script.map_name, k_scene_replay_unix_s);
    std::optional<std::uint64_t> viewer;
    if (args.options.viewer) viewer = static_cast<std::uint64_t>(*args.options.viewer);
    session.setServerViewer(viewer);

    auto const step = [&] {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        session.serverTick(host.state(), host.lastAppliedInput(), feed, host.presentation());
    };

    SceneReplayResult result;
    if (host.match().phase != MatchPhase::k_live) host.forceReady(k_ego_agent_id);
    while (host.match().phase != MatchPhase::k_live &&
           result.preroll_ticks < k_scene_preroll_max_ticks) {
        step();
        ++result.preroll_ticks;
    }
    if (host.match().phase != MatchPhase::k_live) {
        throw std::runtime_error("match not live after " +
                                 std::to_string(k_scene_preroll_max_ticks) + " ticks");
    }

    for (PlayerState agent : setup.world.agents) {
        if (script.agents[agent.spawn.agent_id].shield_pct.has_value()) {
            agent.live.vitals.last_damage = host.state().tick;
        }
        auto const speed = args.options.speeds_kmh.find(static_cast<int>(agent.spawn.agent_id));
        if (speed != args.options.speeds_kmh.end()) {
            SceneAgentSpec const& spec = script.agents[agent.spawn.agent_id];
            agent.live.body.velocity =
                sceneStagedVelocity(spec.yaw_deg, spec.pitch_deg, speed->second);
        }
        if (!host.placeAgent(agent.spawn.agent_id, agent)) {
            throw std::runtime_error("agent " + std::to_string(agent.spawn.agent_id) +
                                     " could not be placed");
        }
    }

    SceneReplayOptions const& options = args.options;
    bool score_staged = false;
    for (std::optional<std::int64_t> const& score : options.team_scores) {
        score_staged = score_staged || score.has_value();
    }
    if (score_staged || options.clock_left_s > 0) {
        std::array<std::int64_t, k_max_teams + 1> scores =
            startingScores(sceneReplayRules(options));
        for (std::size_t t = 0; t < scores.size(); ++t) {
            if (options.team_scores[t]) scores[t] = *options.team_scores[t];
        }
        if (!host.stageLiveMatch(scores, options.clock_left_s)) {
            throw std::runtime_error("match staging refused");
        }
    }
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        int const flag_team = script.agents[i].flag_team;
        if (flag_team == 0) continue;
        if (!host.stageFlagCarry(static_cast<std::uint8_t>(flag_team),
                                 static_cast<std::uint64_t>(i))) {
            throw std::runtime_error("agent " + std::to_string(i) + ": no home flag of team " +
                                     std::to_string(flag_team) + " to carry");
        }
    }
    if (options.merc_flag_agent &&
        !host.stageFlagCarry(0, static_cast<std::uint64_t>(*options.merc_flag_agent))) {
        throw std::runtime_error("agent " + std::to_string(*options.merc_flag_agent) +
                                 ": no home MERC flag to carry");
    }
    for (auto const& [agent, role] : options.roles) {
        if (!host.stageAgentRole(static_cast<std::uint64_t>(agent), role)) {
            throw std::runtime_error("agent " + std::to_string(agent) + ": role refused");
        }
    }
    for (auto const& [agent, row] : options.stats) {
        PlayerStats stats;
        stats.kills = row.kills;
        stats.deaths = row.deaths;
        stats.damage_dealt = row.damage_dealt;
        stats.damage_taken = row.damage_taken;
        stats.top_speed_mm_s = static_cast<std::int32_t>(row.top_speed_mm_s);
        if (!host.stageAgentStats(static_cast<std::uint64_t>(agent), stats, row.banked)) {
            throw std::runtime_error("agent " + std::to_string(agent) + ": stats refused");
        }
    }

    std::vector<RouteAgentRun> route_runs;
    route_runs.reserve(route_agents.size());
    for (SceneRouteAgent const& entry : route_agents) {
        RouteAgentRun run;
        run.agent = &entry;
        run.stands = *route::routeStands(base_map, entry.route.team);
        run.follower = route::startFollower(entry.route);
        PlayerState const* body = findAgent(host.state(), static_cast<std::uint64_t>(entry.agent));
        if (body != nullptr) run.max_energy = body->live.vitals.energy;
        run.stopped = body == nullptr || body->live.vitals.armor <= 0 || run.max_energy <= 0;
        route_runs.push_back(run);
    }

    result.file = work_dir / session.start(replay::Fidelity::k_high, k_scene_replay_unix_s);
    std::int64_t const last_tick = lastSceneTick(script);
    bool const with_digest = !script.digest_path.empty();
    SceneDigest digest;
    std::optional<WorldState> before;
    std::map<std::uint64_t, std::int64_t> printed_scores;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        for (ScenePlaceArg const& place : options.places) {
            if (place.at_ms / k_scene_tick_ms != tick) continue;
            PlayerState const* const found =
                findAgent(host.state(), static_cast<std::uint64_t>(place.agent));
            if (found == nullptr || found->live.vitals.armor <= 0) {
                throw std::runtime_error("agent " + std::to_string(place.agent) + ": --place at " +
                                         std::to_string(place.at_ms) + " ms found no body");
            }
            PlayerState body = *found;
            Vec3Point<ExactLength> const point{exactLengthFromMm(place.x_mm),
                                               exactLengthFromMm(place.y_mm),
                                               exactLengthFromMm(place.z_mm)};
            body.live.body.position = point;
            body.live.body.prev_position = point;
            body.live.body.velocity =
                sceneStagedVelocity(place.yaw_deg, place.pitch_deg, place.kmh);
            body.live.look.view_yaw = yawToQuantum(place.yaw_deg * std::numbers::pi / 180.0);
            body.live.look.view_pitch = pitchToQuantum(place.pitch_deg * std::numbers::pi / 180.0);
            if (!host.placeAgent(static_cast<std::uint64_t>(place.agent), body)) {
                throw std::runtime_error("agent " + std::to_string(place.agent) + ": --place at " +
                                         std::to_string(place.at_ms) + " ms was refused");
            }
        }
        WorldInput const input = sceneInputsForTick(script, host.state(), tick);
        for (std::size_t k = 0; k < input.agent_inputs.size() && k < host.state().agents.size();
             ++k) {
            AgentInput const& entry = input.agent_inputs[k];
            PlayerIntents const* intents = std::get_if<PlayerIntents>(&entry.decisions);
            host.setBotInput(
                host.state().agents[k].spawn.agent_id,
                PlayerInputState{entry.controls, intents != nullptr ? *intents : PlayerIntents{}});
        }
        for (RouteAgentRun& run : route_runs) {
            std::uint64_t const id = static_cast<std::uint64_t>(run.agent->agent);
            PlayerState const* body = findAgent(host.state(), id);
            if (body == nullptr || body->live.vitals.armor <= 0) run.stopped = true;
            host.setBotInput(id, run.stopped
                                     ? PlayerInputState{}
                                     : route::followRoute(run.agent->route, run.stands, base_map,
                                                          *body, run.max_energy, &run.follower));
        }
        std::string said;
        for (SceneVoiceArg const& voice : options.voices) {
            if (voice.at_ms / k_scene_tick_ms != tick) continue;
            GameServer::VoiceAdmissionKind const verdict =
                host.routeVoiceCall(static_cast<std::uint64_t>(voice.agent), voice.call);
            if (verdict != GameServer::VoiceAdmissionKind::k_said) {
                throw std::runtime_error(
                    "agent " + std::to_string(voice.agent) + ": voice '" + voice.path + "' at " +
                    std::to_string(voice.at_ms) + " ms was " +
                    (verdict == GameServer::VoiceAdmissionKind::k_rate_limited ? "rate limited"
                                                                               : "refused"));
            }
            said += "voice " + std::to_string(voice.agent) + " " + voice.path + "\n";
        }
        if (with_digest) before = host.state();
        step();
        for (RouteAgentRun& run : route_runs) {
            if (run.stopped) continue;
            route::noteFlagEvents(run.agent->route, host.events().flags,
                                  static_cast<std::uint64_t>(run.agent->agent), &run.follower);
        }
        appendTrace(&result.trace, host.state(), host.events());
        result.trace += said;
        std::vector<ScoreEntryData> rows = host.scores();
        std::ranges::sort(rows, {}, &ScoreEntryData::agent_id);
        for (ScoreEntryData const& row : rows) {
            auto const [slot, fresh] = printed_scores.try_emplace(row.agent_id, row.score);
            if (!fresh && slot->second == row.score) continue;
            slot->second = row.score;
            result.trace +=
                "score " + std::to_string(row.agent_id) + " " + std::to_string(row.score) + "\n";
        }
        if (with_digest) {
            accumulateDigest(&digest, script, tick, *before, host.state(), host.events());
        }
    }
    if (with_digest) result.digest = formatDigest(digest, script, host.state());
    (void)session.stop();
    return result;
}

}  // namespace unbound::tools
