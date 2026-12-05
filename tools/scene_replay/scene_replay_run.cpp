/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_replay/scene_replay_run.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_viewer/scene_digest.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound::tools {

namespace {

/// \brief `color` as an opaque Color, or `fallback` when unset.
[[nodiscard]] Color opaqueOr(std::optional<SceneColor> const& color, Color fallback) {
    if (!color) return fallback;
    return Color{static_cast<U8>(color->r), static_cast<U8>(color->g), static_cast<U8>(color->b),
                 255};
}

}  // namespace

ModeRules sceneReplayRules(ModeKind mode) {
    ModeRules rules = rulesFor(mode);
    rules.warmup_s = 0;
    rules.suit_cap_thirds.fill(3);
    return rules;
}

AgentIdentity sceneAgentIdentity(SceneAgentSpec const& spec) {
    AgentIdentity identity;
    identity.name = spec.name.value_or(std::string(botDisplayName(spec.suit)));
    identity.body_color = opaqueOr(spec.body_color, Color{255, 255, 255, 255});
    identity.effect_color = opaqueOr(spec.effect_color, Color{0, 255, 255, 255});
    return identity;
}

SceneReplayResult runSceneReplay(SceneReplayArgs const& args, GameMap const& base_map,
                                 GameConfig const& config, std::filesystem::path const& work_dir) {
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
    host.setModeRules(sceneReplayRules(args.options.mode));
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

    for (PlayerState const& agent : setup.world.agents) {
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
            startingScores(sceneReplayRules(options.mode));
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

    result.file = work_dir / session.start(replay::Fidelity::k_high, k_scene_replay_unix_s);
    std::int64_t const last_tick = lastSceneTick(script);
    bool const with_digest = !script.digest_path.empty();
    SceneDigest digest;
    std::optional<WorldState> before;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        WorldInput const input = sceneInputsForTick(script, host.state(), tick);
        for (std::size_t k = 0; k < input.agent_inputs.size() && k < host.state().agents.size();
             ++k) {
            AgentInput const& entry = input.agent_inputs[k];
            PlayerIntents const* intents = std::get_if<PlayerIntents>(&entry.decisions);
            host.setBotInput(
                host.state().agents[k].spawn.agent_id,
                PlayerInputState{entry.controls, intents != nullptr ? *intents : PlayerIntents{}});
        }
        if (with_digest) before = host.state();
        step();
        appendTrace(&result.trace, host.state(), host.events());
        if (with_digest) {
            accumulateDigest(&digest, script, tick, *before, host.state(), host.events());
        }
    }
    if (with_digest) result.digest = formatDigest(digest, script, host.state());
    (void)session.stop();
    return result;
}

}  // namespace unbound::tools
