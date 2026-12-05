/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/agent_identity.hpp"

// tools/scene_replay run: a scene script stepped by a GameHost under real match rules and
// recorded as a server replay. Headless; never links render/*, SDL or a socket.

namespace unbound::tools {

/// \brief Most ticks the pre-roll steps waiting for the live phase (engineering: about three
///   times the ready countdown's 301 ticks).
inline constexpr std::int64_t k_scene_preroll_max_ticks = 1000;
/// \brief The `now_unix_s` every scene recording is stamped with, so that equal runs give equal
///   bytes.
inline constexpr std::int64_t k_scene_replay_unix_s = 0;

/// \brief The rules a scene runs `mode` under: `rulesFor(mode)` with `warmup_s = 0` and every
///   `suit_cap_thirds` entry 3 (no cap). Every other field is the preset's. Pure.
[[nodiscard]] ModeRules sceneReplayRules(ModeKind mode);

/// \brief The roster identity of a scene agent.
/// \detail `name` = `spec.name`, else `botDisplayName(spec.suit)`; `body_color` =
///   `spec.body_color`, else FFFFFF; `effect_color` = `spec.effect_color`, else 00FFFF. Every
///   colour has alpha 255, and `agent_id` and `uid` are 0. Pure.
[[nodiscard]] AgentIdentity sceneAgentIdentity(SceneAgentSpec const& spec);

/// \brief What one run produced.
struct SceneReplayResult {
    /// The recording, inside `work_dir`, under RecordingSession's name.
    std::filesystem::path file;
    std::string trace;               ///< appendTrace lines of every scene tick, tick 0 first
    std::int64_t preroll_ticks = 0;  ///< ticks stepped before the live phase
    /// formatDigest of the run when `script.digest_path` is non-empty, else empty.
    std::string digest;
};

/// \brief Runs `args.script` through a GameHost under `sceneReplayRules(args.options.mode)` and
///   records it as a server, k_high replay in `work_dir`.
/// \detail The sequence:
///   - Build the scene (`buildSceneSetup`) and the host from its world with `flags` cleared, so
///     the server seeds the map's own flags. Agent i is id i, and agent 0 is the host's ego.
///   - Identities from `sceneAgentIdentity`.
///   - Pre-roll until live (`forceReady` of the ego, then ticks).
///   - `placeAgent` of every scene body.
///   - When any `options.team_scores` entry is set or `options.clock_left_s > 0`:
///     `stageLiveMatch(startingScores(sceneReplayRules(mode)) with each set entry overriding its
///     team, clock_left_s)`. Then, per agent i in index order with `flag_team != 0`,
///     `stageFlagCarry(flag_team, i)`: the agent carries the map's flag of that team.
///   - Start the recording, then step ticks 0..`lastSceneTick(script)` with `sceneInputsForTick`
///     resolved against the host's state.
///
///   The file:
///   - Its header is role server, fidelity high, `map_stem == script.map_name`, started
///     `k_scene_replay_unix_s`.
///   - Its records run from recording time 0 (the world after scene tick 0) to `lastSceneTick ×
///     k_physics_tick_ns`.
///   - The first key frame carries a k_roster with one entry per scene agent: `[i,
///     sceneAgentIdentity(agents[i]).name]`.
///   - With `options.viewer = v`, every key frame group has a k_viewer naming agent v. Without
///     it there is no k_viewer.
///   - No k_chat_line or k_match_event of the pre-roll is in it. Staging records neither.
///   - With staged scores or clock, the k_match_state at recording time 0 has the staged scores
///     and `phase_ends_ns` = the first recorded world's tick + `clock_left_s` s - 10 ms, within
///     one tick. Each carrier holds its flag (`k_carried`, holder i) in the first recorded world.
///     The first recorded world shows each agent's staged armor exactly, and its staged energy
///     plus at most one tick of regeneration.
///
///   The trace is the bridge's own (the server's world and events per tick). For a scene in which
///   no agent reaches a flag, its `agent`, `projectile` and `event` lines equal `stepScene`'s.
///   In ctf and roam it also has `flag` lines for the map's seeded flags.
///   With `script.digest_path` set, `digest` is the scene's digest (accumulateDigest over every
///   scene tick, formatDigest of the last world): its `t_ms` are on the scene's own tick base
///   (scene tick × 10), so pre-roll ticks never count. Without it `digest` is empty.
///   Equal arguments, map and config give a byte-identical file, trace and digest.
/// \pre `args` came from `parseSceneReplayArgs`; `base_map` is
///   `resolveSceneMap(args.script.map_name)`; `config` is `loadSceneConfig(args.script)` after
///   `app::installLoadoutChoices()`; `work_dir` exists and is writable.
/// \throws std::runtime_error `"match not live after <k_scene_preroll_max_ticks> ticks"` when the
///   pre-roll ends without the live phase; `"agent <i> could not be placed"` when `placeAgent`
///   refuses; `"match staging refused"` when stageLiveMatch refuses; `"agent <i>: no home flag
///   of team <t> to carry"` when stageFlagCarry refuses (e.g. a mode or map without that flag);
///   whatever RecordingSession throws when the file cannot be created.
[[nodiscard]] SceneReplayResult runSceneReplay(SceneReplayArgs const& args, GameMap const& base_map,
                                               GameConfig const& config,
                                               std::filesystem::path const& work_dir);

}  // namespace unbound::tools
