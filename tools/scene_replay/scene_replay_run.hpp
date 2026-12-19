/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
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

/// \brief sceneReplayRules(options.mode) with withModePreset of options.preset applied when set:
///   the rules a scene runs under. Pure.
/// \pre options.preset, when set, names an entry of k_mode_presets.
[[nodiscard]] ModeRules sceneReplayRules(SceneReplayOptions const& options);

/// \brief The velocity `--speed` stages: (cos p cos y, cos p sin y, sin p) times
///   kmh * 10000 / 36 mm/s, y = yaw_deg and p = pitch_deg in radians, each component rounded to
///   the nearest mm/s (halves away from zero). Its length is kmh * 10000 / 36 mm/s within one
///   mm/s per component. kmh 0 gives the zero vector. Pure.
/// \pre 0 <= kmh <= 400; pitch_deg in [-89, 89].
[[nodiscard]] Vec3<ExactSpeed> sceneStagedVelocity(double yaw_deg, double pitch_deg, int kmh);

/// \brief The roster identity of a scene agent.
/// \detail `name` = `spec.name`, else `botDisplayName(spec.suit)`; `body_color` =
///   `spec.body_color`, else FFFFFF; `effect_color` = `spec.effect_color`, else 00FFFF. Every
///   colour has alpha 255, and `agent_id` and `uid` are 0. Pure.
[[nodiscard]] AgentIdentity sceneAgentIdentity(SceneAgentSpec const& spec);

/// \brief A loaded route agent.
struct SceneRouteAgent {
    int agent = 0;  ///< the scene agent index that follows `route`
    route::Route route;
};

/// \brief Gives each route agent its route's body and start; nullopt, or the first error.
/// \detail The agents are checked in ascending agent index (whatever order `route_agents` has),
///   and per agent in this order:
///   1. `!routeShapeValid(route)`: `"agent <i>: route is not valid"`;
///   2. `route.map_name != script->map_name`: `"agent <i>: route is for map '<map_name>'"`;
///   3. `route.team > rulesFor(mode).team_count`: `"agent <i>: route team <t> is beyond <mode>'s
///      <n> teams"`;
///   4. `!routeStands(map, route.team)`: `"agent <i>: map has no stands for route team <t>"`.
///   On an error `*script` is unchanged. Otherwise each route agent's spec gets suit =
///   `route.suit`, weapons = `route.weapons`, `loadout_index` 0, `arm_item` `k_grenade` and
///   `grenade` nullopt (the default spec's), team = `route.team`, x_mm and y_mm = the route spawn,
///   z_mm = `spawnSurfaceHeight(map, x, y) + k_spawn_height_above_ground_mm` (the airborne start
///   `startRouteRun` gives the runner) and yaw 0. Name, colours, pitch, slot, armor_pct and
///   energy_pct are kept. For agent 0 the ego's top-level fields follow too: `suit`, `weapons`,
///   `loadout_index` 0, `arm_item` `k_grenade`, `grenade` nullopt, `ego_team` = `route.team` and
///   `spawn = SceneSpawn::k_air`. Pure.
/// \pre every `route_agents[k].agent` indexes `script->agents`, no index twice, none carries a
///   flag and none has a `--do` action (parseSceneReplayArgs' checks 12 and 13); `map` is the
///   scene's map.
[[nodiscard]] std::optional<std::string> applySceneRouteAgents(
    SceneScript* script, std::span<SceneRouteAgent const> route_agents, GameMap const& map,
    ModeKind mode);

/// \brief What one run produced.
struct SceneReplayResult {
    /// The recording, inside `work_dir`, under RecordingSession's name.
    std::filesystem::path file;
    std::string trace;  ///< appendTrace, voice and score lines of every scene tick, tick 0 first
    std::int64_t preroll_ticks = 0;  ///< ticks stepped before the live phase
    /// formatDigest of the run when `script.digest_path` is non-empty, else empty.
    std::string digest;
};

/// \brief Runs `args.script` through a GameHost under `sceneReplayRules(args.options)` and
///   records it as a server, k_high replay in `work_dir`.
/// \detail The sequence:
///   - Build the scene (`buildSceneSetup`) and the host from its world with `flags` cleared, so
///     the server seeds the map's own flags. Agent i is id i, and agent 0 is the host's ego.
///   - Identities from `sceneAgentIdentity`.
///   - Pre-roll until live (`forceReady` of the ego, then ticks).
///   - `placeAgent` of every scene body; a body whose spec has `shield_pct` is placed with
///     `live.vitals.last_damage` = the host's tick at placement, and agent i with
///     `options.speeds_kmh[i]` with `live.body.velocity = sceneStagedVelocity(spec yaw_deg, spec
///     pitch_deg, kmh)` (the `--agent` yaw and pitch, not later `look` actions).
///   - When any `options.team_scores` entry is set or `options.clock_left_s > 0`:
///     `stageLiveMatch(startingScores(sceneReplayRules(options)) with each set entry overriding
///     its team, clock_left_s)`. Then, per agent i in index order with `flag_team != 0`,
///     `stageFlagCarry(flag_team, i)`: the agent carries the map's flag of that team. Then
///     `stageFlagCarry(0, merc_flag_agent)` when set, then `stageAgentRole` per `options.roles`
///     entry in agent order, then `stageAgentStats` per `options.stats` entry in agent order
///     (`PlayerStats{kills, deaths, damage_dealt, damage_taken, top_speed_mm_s}`, every other field
///     0, and `banked`).
///   - Start the recording, then step ticks 0..`lastSceneTick(script)` with `sceneInputsForTick`
///     resolved against the host's state.
///   - Before stepping tick k, every `options.voices` entry with `at_ms / k_scene_tick_ms == k`,
///     in argv order: `routeVoiceCall(agent, call)`. A verdict other than k_said ends the run.
///   - Before stepping tick k, before that tick's inputs and voice calls, every `options.places`
///     entry with `at_ms / k_scene_tick_ms == k`, in argv order: agent i's body in the host's
///     state with position and prev_position = (x_mm, y_mm, z_mm), velocity =
///     sceneStagedVelocity(yaw_deg, pitch_deg, kmh) and view yaw/pitch = yaw_deg/pitch_deg
///     (yawToQuantum/pitchToQuantum of the radians), everything else kept, through placeAgent.
///     No body with armor above 0: `"agent <i>: --place at <ms> ms found no body"`; placeAgent
///     refusing: `"agent <i>: --place at <ms> ms was refused"`. The scene's input for that agent
///     follows the script as before (without a `look` at the same time the view returns to the
///     spec's on the next input).
///
///   Route agents:
///   - Each one's `max_energy` is its `vitals.energy` in the host's state just before tick 0,
///     after placement and staging (so with `energy=` staged below full, the follower's jet
///     hysteresis scales to that start); one whose energy there is 0 never follows and idles
///     from tick 0 (followRoute needs a positive max_energy). Its follower starts from
///     `startFollower(route)` and its stands are `routeStands(base_map, route.team)`.
///   - Each tick, after `sceneInputsForTick`, a route agent's input is `followRoute(route,
///     stands, base_map, agent, max_energy, &follower)` while it is present in the host's state
///     with armor above 0 and has not stopped. Otherwise its input is a default
///     `PlayerInputState`; once it is found dead or absent it stops for the rest of the run, so a
///     respawned body idles.
///   - After each tick, `noteFlagEvents(route, host.events().flags, agent, &follower)` runs for
///     every route agent that has not stopped.
///   - Without route agents and without `preset`, `roles`, `speeds_kmh`, `stats` and
///     `merc_flag_agent` the file, trace and digest equal those of the same arguments with no
///     route agent or staging support for them, byte for byte (kernel lines: the `score` lines
///     below appear in every run).
///
///   The file:
///   - A place shows in the first recorded world after its tick at the placed position, moved by
///     one tick of the sim. The agent keeps its stats life and its announced grab time.
///   - Its header is role server, fidelity high, `map_stem == script.map_name`, started
///     `k_scene_replay_unix_s`.
///   - Its records run from recording time 0 (the world after scene tick 0) to `lastSceneTick ×
///     k_physics_tick_ns`.
///   - The first key frame carries a k_roster with one entry per scene agent: `[i,
///     sceneAgentIdentity(agents[i]).name]`.
///   - With `options.viewer = v`, every key frame group has a k_viewer naming agent v. Without
///     it there is no k_viewer.
///   - It holds one k_voice_line per said scripted call, as routeVoiceCall records it.
///   - No k_chat_line or k_match_event of the pre-roll is in it. Staging records neither.
///   - With staged scores or clock, the k_match_state at recording time 0 has the staged scores
///     and `phase_ends_ns` = the first recorded world's tick + `clock_left_s` s - 10 ms, within
///     one tick. Each carrier holds its flag (`k_carried`, holder i) in the first recorded world.
///     The first recorded world shows each agent's staged armor exactly, and its staged energy
///     plus at most one tick of regeneration, and each agent with `shield_pct` its staged shield
///     exactly; that shield holds while no damage reaches the agent for the recording's first
///     `k_shield_regen_delay` − 10 ms.
///   - With staged stats, a k_stats record at recording time 0 whose row of each staged agent has
///     the staged kills, deaths, damage dealt and damage taken plus whatever tick 0 added, a top
///     speed at least the staged one, and the score `scoreboardScore` gives after tick 0, which
///     ignores the staged damage taken and top speed. With
///     staged roles, every k_stats row of a staged agent carries its role. The MERC carrier holds
///     the team-0 flag (`k_carried`, holder i) in the first recorded world. A staged speed shows in
///     the first recorded world's velocity of that agent, changed by one tick of the sim (gravity,
///     drag, ground contact).
///
///   The trace is the bridge's own (the server's world and events per tick). For a scene in which
///   no agent reaches a flag, its `agent`, `projectile` and `event` lines equal `stepScene`'s.
///   In ctf and roam it also has `flag` lines for the map's seeded flags.
///   After each tick's appendTrace lines come one `voice <agent> <path>` per scripted call said
///   on that tick, in call order, then one `score <agent> <score>` per row of `host.scores()` in
///   ascending agent id: every row on the first recorded tick, afterwards each row whose score
///   differs from the last value printed for that agent (a row appearing for the first time
///   counts as changed).
///   With `script.digest_path` set, `digest` is the scene's digest (accumulateDigest over every
///   scene tick, formatDigest of the last world): its `t_ms` are on the scene's own tick base
///   (scene tick × 10), so pre-roll ticks never count. Without it `digest` is empty.
///   Equal arguments, map and config give a byte-identical file, trace and digest.
/// \pre `args` came from `parseSceneReplayArgs`; `base_map` is
///   `resolveSceneMap(args.script.map_name)`; `config` is `loadSceneConfig(args.script)` after
///   `installLoadoutChoices()`; `work_dir` exists and is writable; `route_agents` went
///   through `applySceneRouteAgents` for `args.script` and `base_map` without an error; every
///   `args.options.stats` row has `top_speed_mm_s <= INT32_MAX` (the parse guarantees it).
/// \throws std::runtime_error `"match not live after <k_scene_preroll_max_ticks> ticks"` when the
///   pre-roll ends without the live phase; `"agent <i> could not be placed"` when `placeAgent`
///   refuses; `"match staging refused"` when stageLiveMatch refuses; `"agent <i>: no home flag
///   of team <t> to carry"` when stageFlagCarry refuses (e.g. a mode or map without that flag);
///   `"agent <i>: no home MERC flag to carry"` when the MERC stageFlagCarry refuses; `"agent <i>:
///   role refused"` when stageAgentRole refuses; `"agent <i>: stats refused"` when
///   stageAgentStats refuses; `"agent <i>: voice '<path>' at <ms> ms was refused"` or `"... was
///   rate limited"` when routeVoiceCall's verdict for a scripted call is k_refused or
///   k_rate_limited; `"agent <i>: --place at <ms> ms found no body"` when the agent has no body
///   or armor <= 0 at the place tick; `"agent <i>: --place at <ms> ms was refused"` when
///   placeAgent refuses the place;
///   whatever RecordingSession throws when the file cannot be created.
[[nodiscard]] SceneReplayResult runSceneReplay(SceneReplayArgs const& args, GameMap const& base_map,
                                               GameConfig const& config,
                                               std::filesystem::path const& work_dir,
                                               std::span<SceneRouteAgent const> route_agents);

}  // namespace unbound::tools
