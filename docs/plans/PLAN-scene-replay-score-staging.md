# PLAN-scene-replay-score-staging: scene_replay stages presets, roles, speeds, scoreboard rows and the MERC flag

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-scoring.md (piece 1 of `docs/plans/PLAN-RUNWAY-advent-19.md`)
Concept sources: none (tooling; no game rule or number changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 19 shows scoring through scripted server replays (`tools/scene_replay`). Its scenes need what scene_replay cannot stage today: the ftdm and rabbit presets, a CTF role per bot, a body that starts at a given speed (the capper hits the stand at 30, above 100, above 200 km/h), plausible scoreboard rows from the first frame ("faux" scoreboards) and a MERC flag carrier in rabbit.
This plan adds those five staging options. The game's rules stay as they are: the server gets two staging entry points next to `stageLiveMatch` and `stageFlagCarry`.

## Scope

- In:
  - `--mode rabbit` and `--mode ftdm`: the presets of `k_mode_presets` (`unbound/game/rule_settings.hpp`) on top of the scene rules.
  - `--role <i>=<flex|capper|offense|defense|on_flag>`: agent i's CTF role from the first recorded tick.
  - `--speed <i>=<km/h>`: agent i starts moving at that speed along its view direction.
  - `--stats <i>=<kills>:<deaths>:<damage>[:<banked>]`: agent i's scoreboard row (and, in teamless kill scoring, its banked tally) from the first recorded tick.
  - `--merc-flag <i>`: agent i carries the MERC (team 0) flag from the first recorded tick (rabbit, ftdm).
  - `GameServer::stageAgentStats`, `GameHost::stageAgentStats` (stats rows go out to the recording on the next tick), `GameHost::stageAgentRole`.
- Out:
  - Voice calls from scene agents and score trace lines (piece 2, `PLAN-scene-replay-voice-points`).
  - Any camera, capture or scoreboard-drawing change (piece 3).
  - `scene_viewer` support for any of these options: they are bridge options of `scene_replay`, not scene grammar.
  - Staging the match-stats tables (`matchStats()`, role and spot points, summaries): only `stats()` and `agent_kills` are staged.

## Current state

- `tools/scene_replay/scene_replay_args.hpp`: `SceneReplayOptions` {`mode` (`ModeKind`, default ctf), `viewer`, `team_scores`, `clock_left_s`, `route_agents`}; `parseSceneReplayArgs` takes the bridge options out of argv and hands the rest to `parseSceneArgs`, then checks in the 13-step order its Doxygen lists. `--mode` accepts `roam`, `ffa`, `tdm`, `ctf` (`sceneMode`, `scene_replay_args.cpp`); the checks read `rulesFor(options.mode)` and name the mode as `modeName(options.mode)`.
- `tools/scene_replay/scene_replay_run.hpp`: `sceneReplayRules(ModeKind)` = `rulesFor(mode)` with `warmup_s = 0` and no suit cap; `runSceneReplay` builds the scene (`buildSceneSetup`), sets `host.setModeRules(sceneReplayRules(args.options.mode))` (`scene_replay_run.cpp:157`), pre-rolls to live, `placeAgent`s every body, stages scores and clock (`stageLiveMatch`, `:219`), then team flag carries (`stageFlagCarry`, `:226`), starts the recording and steps.
- `tools/scene_replay/scene_replay.cpp:89` passes `replay_args.options.mode` to `applySceneRouteAgents`.
- `src/unbound/server/game_server.hpp`:
  - `stageLiveMatch` and `stageFlagCarry` (`:274`–`:302`), tested in `game_server_stage_test.cc`;
  - `setAgentRole` (`:575`) accepts any agent whose team is in `[1, team_count]` while `modeHasRoles` (ctf only), bots included;
  - `stats()` is a `StatsTable` (`unbound/state/stats.hpp`, `PlayerStats` {kills, deaths, damage_dealt, damage_taken, top_speed_mm_s, captures, returns, midairs}); `scoreboardScore` (`:928`) is `match().agent_kills[id]` in teamless `k_kills`, else `scoreFor` over `stats()`, plus `extra_points_milli / 1000`.
- `unbound/state/match.hpp`: `MatchState::agent_kills` (`std::map<std::uint64_t, std::int64_t>`), teamless `k_kills` only.
- `src/unbound/server/game_host.hpp`: `stageLiveMatch` (broadcasts and feeds one `k_match_state` at once), `stageFlagCarry` (forwarded), `requestLocalRole` (the ego only). The stats rows (`scores()`, `encodeStats`) are broadcast and fed to the record feed only when `m_ticks_since_start % k_roster_rebroadcast_ticks == 0` (200 ticks, `game_host.cpp:2539`), so a staged row would reach the recording up to 2 s late.
- `unbound/game/rule_settings.hpp`: `k_mode_presets` (rabbit: ffa, score limit 300, flag kill holder 10, others 0, hold score 1; ftdm: tdm, 50, 2, 1, 0), `findModePreset(name)`, `withModePreset(rules, preset)`.
- `src/unbound/server/flag_presence.hpp`: `flagScoringOn(rules)`; under it the server seeds the MERC flag at the map's team-0 stand (`ubd_drop`: the centre sphere's apex; `ubd_rabbit_hole`: the cavern stand at x = y = 0).
- Velocity: `PlayerState::live.body.velocity` is a `Vec3<ExactSpeed>` (`tools/course_dims/maneuvers.cpp:112` sets one). `scene_runner.cpp` turns (yaw, pitch) into a direction as (cos p cos y, cos p sin y, sin p).
- `src/unbound/rules/speed_class.hpp`: k_slow from 20 km/h, k_fast above 100, k_very_fast above 200, k_ludicrous above 300 (km/h = mm/s × 36 / 10000).

## Design

Modules: `src/unbound/server` (two staging methods), `tools/scene_replay` (options, checks, run). No new dependency edge between packages: `tools/scene_replay` already depends on `//src/unbound/server:game_host`; it adds `//unbound/game:rule_settings` and `//unbound/game:player_role` (leaf targets under `unbound/game`, already depended on by `//tools/scene_viewer:scene_script`).

Option grammar (bridge options, taken out of argv wherever they stand, like `--team-score`):
- `--mode <v>`: `roam`, `ffa`, `tdm`, `ctf` as before, or a preset name of `k_mode_presets` (`rabbit`, `ftdm`). A preset sets `options.mode` to its kind and `options.preset` to its name.
- `--role <i>=<word>`, `--speed <i>=<n>`, `--stats <i>=<k>:<d>:<dmg>[:<b>]`: repeatable; for one agent the last occurrence wins.
- `--merc-flag <i>`: repeatable; the last occurrence wins (one MERC flag).

The mode label in every message (old and new) is `options.preset` when set, else `modeName(options.mode)`: "agent 3: team 2 is beyond rabbit's 0 teams".

Rules: the checks use `optionRules(options)` = `rulesFor(options.mode)` with `withModePreset` of the preset applied; the run uses `sceneReplayRules(options)` = `sceneReplayRules(options.mode)` with the preset applied. Both have the preset's `score_limit`, so ftdm's `--team-score` range is 0..49.

Velocity (`--speed`): `sceneStagedVelocity(yaw_deg, pitch_deg, kmh)` = (cos p cos y, cos p sin y, sin p) × kmh × 10000 / 36 mm/s, each component rounded to the nearest mm/s, from the agent's `--agent yaw=`/`pitch=` (the spec, not later `look` actions). The run writes it into the agent's built `PlayerState` before `placeAgent`. The range 0..400 km/h is an engineering choice: above every speed class threshold (300) with room, below anything a scene needs.

Staging order in `runSceneReplay`, after placement: `stageLiveMatch` (unchanged), team flag carries (unchanged), `stageFlagCarry(0, i)` for the MERC carrier, `stageAgentRole` per `--role` in agent order, `stageAgentStats` per `--stats` in agent order. Each refusal throws `std::runtime_error` naming the agent, as the flag carry does today ("agent 2: role refused", "agent 2: stats refused", "agent 2: no home MERC flag to carry").

Stats on the wire: `GameHost::stageAgentStats` marks the stats rows dirty; the next `tick()` broadcasts and feeds them (`encodeStatsBatches`, `encodeStats`) whatever the cadence, once (a cadence tick that also sends them sends them once). So a recording that starts after staging has a `k_stats` record at recording time 0.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Stages one agent's scoreboard numbers for a scripted scene.
/// \pre Between ticks.
/// \detail Returns false and changes nothing when the phase is not MatchPhase::k_live, when any
///   field of `stats` is negative, when `banked` is set and either the match is not teamless
///   k_kills (modeRules().team_count != 0 or scoring != ScoringKind::k_kills) or *banked is
///   outside [0, modeRules().score_limit - 1] (score_limit 0: any *banked >= 0), or when `banked`
///   is not set in a teamless k_kills match. Otherwise stats()[agent_id] becomes `stats` (the row
///   is created when missing; an existing row is replaced whole), and with `banked`,
///   match().agent_kills[agent_id] becomes *banked (an entry of 0 is kept as an entry). Returns
///   true. scoreboardScore(agent_id) reads the staged values from then on, and later ticks
///   accumulate onto them. No event, no chat line, no world change; team scores are untouched
///   (stageLiveMatch stages those).
bool stageAgentStats(std::uint64_t agent_id, PlayerStats const& stats,
                     std::optional<std::int64_t> banked);
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief GameServer::stageAgentStats, forwarded. When it returns true, the next tick() sends the
///   stats rows (scores()) to every joiner and feeds one encodeStats record to the record feed,
///   whatever the k_roster_rebroadcast_ticks cadence; a tick on the cadence sends them once.
///   Returns what the server returned.
/// \pre Between ticks.
bool stageAgentStats(std::uint64_t agent_id, PlayerStats const& stats,
                     std::optional<std::int64_t> banked);

/// \brief GameServer::setAgentRole(agent_id, role) for any agent, a bot included; returns its
///   result (false: a mode without roles, or the agent not on a numbered team). The role reaches
///   the stats rows with their next send.
/// \pre Between ticks.
[[nodiscard]] bool stageAgentRole(std::uint64_t agent_id, PlayerRole role);
```

`tools/scene_replay/scene_replay_args.hpp`:

```cpp
/// \brief One `--stats <i>=<kills>:<deaths>:<damage>[:<banked>]`.
struct SceneStatsArg {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::optional<std::int64_t> banked;  ///< the fourth field, when given
    friend bool operator==(SceneStatsArg const&, SceneStatsArg const&) = default;
};

struct SceneReplayOptions {
    // ... existing fields unchanged ...
    /// `--mode <preset>`: the k_mode_presets name; nullopt for a plain mode.
    std::optional<std::string> preset;
    /// `--role <i>=<word>` by agent index.
    std::map<int, PlayerRole> roles;
    /// `--speed <i>=<km/h>` by agent index.
    std::map<int, int> speeds_kmh;
    /// `--stats <i>=...` by agent index.
    std::map<int, SceneStatsArg> stats;
    /// `--merc-flag <i>`: the agent that starts with the MERC flag.
    std::optional<int> merc_flag_agent;
};

/// \brief rulesFor(options.mode), with withModePreset(*findModePreset(*options.preset)) applied
///   when options.preset is set. Pure.
/// \pre options.preset, when set, names an entry of k_mode_presets.
[[nodiscard]] ModeRules optionRules(SceneReplayOptions const& options);

/// \brief The mode's name in messages: *options.preset when set, else modeName(options.mode).
///   Pure.
[[nodiscard]] std::string modeLabel(SceneReplayOptions const& options);
```

`parseSceneReplayArgs`' Doxygen changes as follows (the rest stays):
- Step 1 adds `--role`, `--speed`, `--stats` and `--merc-flag` as the last argument: `"<flag> needs a value"`.
- Step 3: a mode other than `roam`, `ffa`, `tdm`, `ctf`, `rabbit`, `ftdm`: `"unsupported --mode '<v>'"`.
- Steps 7 to 11 read `optionRules(options)` and name the mode `modeLabel(options)`.
- New steps after step 13, in this order:
  14. Each `--role <v>` in argv order: not a decimal integer, `=`, then one of `flex`, `capper`, `offense`, `defense`, `on_flag`: `"invalid --role '<v>'"`; the index outside [0, agents.size()): `"--role: no agent <i>"`; `!modeHasRoles(options.mode)`: `"--role: <mode> has no roles"`; the agent's team outside 1..team_count: `"agent <i>: a role needs a numbered team"`.
  15. Each `--speed <v>` in argv order: not `<int>=<int>` with the speed in 0..400: `"invalid --speed '<v>'"`; the index outside [0, agents.size()): `"--speed: no agent <i>"`; the index a route agent: `"agent <i> follows a route and takes no --speed"`.
  16. Each `--stats <v>` in argv order: not `<int>=` followed by three or four colon-separated decimal integers, each >= 0: `"invalid --stats '<v>'"`; the index outside [0, agents.size()): `"--stats: no agent <i>"`; in a teamless k_kills mode (`team_count == 0`, scoring `k_kills`; ffa, rabbit) without the fourth field: `"--stats: <mode> needs a banked score"`; with it in any other mode: `"--stats: <mode> has no banked score"`; the banked value outside 0..score_limit − 1: `"--stats <v> is outside 0..<hi> for <mode>"`.
  17. The (last) `--merc-flag <v>`: not a decimal integer in [0, agents.size()): `"invalid --merc-flag '<v>'"`; `!flagScoringOn(optionRules(options))`: `"--merc-flag: <mode> has no MERC flag"`; the agent also has `flag_team != 0`: `"agent <i>: carries a team flag already"`; the agent a route agent: `"agent <i> follows a route and cannot start with a flag"`.

`flagScoringOn` lives in `//src/unbound/server:flag_presence`; the args library adds that dep (server is already a dependency of the scene_replay package through `scene_replay_run`; `scripts/dependency-graph.sh --check` must pass).

`tools/scene_replay/scene_replay_run.hpp`:

```cpp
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
```

`runSceneReplay`'s Doxygen gains, in its sequence:
- The host runs `sceneReplayRules(args.options)`.
- Each agent with `speeds_kmh[i]` is placed with `live.body.velocity = sceneStagedVelocity(spec yaw_deg, spec pitch_deg, kmh)`.
- After the team flag carries: `stageFlagCarry(0, merc_flag_agent)`, then `stageAgentRole` per `roles` entry, then `stageAgentStats` per `stats` entry (`PlayerStats{kills, deaths, damage_dealt}`, all other fields 0, and `banked`); a refusal throws `std::runtime_error` naming the agent.
- The file: with staged stats, a `k_stats` record at recording time 0 whose row of each staged agent has the staged kills, deaths and damage dealt plus whatever tick 0 added, and the score `scoreboardScore` gives after tick 0. With staged roles, every `k_stats` row of a staged agent carries its role. The MERC carrier holds the team-0 flag (`k_carried`, holder i) in the first recorded world. A staged speed shows in the first recorded world's velocity of that agent, changed by one tick of the sim (gravity, drag, ground contact).
- The pass-through rule ("without route agents the file, trace and digest equal those ...") holds for runs without any of the new options.

### Blast radius

| header | target | dependents |
|---|---|---|
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 147 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 88 |
| `tools/scene_replay/scene_replay_args.hpp` | `//tools/scene_replay:scene_replay_args` | 10 |
| `tools/scene_replay/scene_replay_run.hpp` | `//tools/scene_replay:scene_replay_run` | 8 |

The two server headers each gain declarations only (no change to existing ones); they are step 1, alone, so the rebuild of 147 targets happens once and the later steps rebuild 10.
Size: about 9 changed files (2 server headers and sources, 2 scene_replay headers and sources, `scene_replay.cpp`, `tools/scene_replay/BUILD.bazel`), two modules, about 80 coder turns.

### Derived data

None. No sim, wire or snapshot change (`k_stats` and its encoding are unchanged; only its send time on a staged tick). Kernel hash, snapshot version, maps and replays are untouched. The tooling docs line in `docs/status/network.md` ("Scripted replays") is the orchestrator's to update at merge.

## Acceptance criteria

- `bazel run //tools/scene_replay -- --map ubd_drop --mode ftdm --team-score 1=33 --team-score 2=31 --stats 1=9:4:2150 --out <dir>/a.replay.ubd ...` with five agents per team writes a file whose first `k_stats` record is at recording time 0 and gives agent 1 kills 9, deaths 4, damage 2150 (if tick 0 adds nothing to them), and `--team-score 1=50` is refused with `"--team-score 1=50 is outside 0..49 for ftdm"`.
- `--mode rabbit --map ubd_rabbit_hole --merc-flag 1 --stats 1=3:1:900:120` gives agent 1 the MERC flag in the first recorded world and a time-0 `k_stats` row with score 120 + what tick 0 banked; `--stats 1=3:1:900` in rabbit is refused with `"--stats: rabbit needs a banked score"`.
- `--mode ctf --role 2=capper` gives agent 2 the role CAPPER in every `k_stats` row of the file; in tdm the same flag is refused with `"--role: tdm has no roles"`.
- `--speed 3=250` with agent 3 airborne at `yaw=90,pitch=0` shows agent 3 moving north at about 69444 mm/s in the first recorded world (the trace's tick-0 `agent` line): above the 55556 mm/s `k_very_fast` threshold.
- Each new refusal in steps 14–17 returns its message exactly as written above (`scene_replay_args_test`).
- A run with none of the new options gives the same file, trace and digest as before this plan (`scene_replay_run_test`'s existing pins stay green unchanged).
- `tools/merge_gate.sh --config=quiet` passes (dependency rules included).

## Test contract

- `GameServer::stageAgentStats` (`game_server_stage_test.cc` style):
  - classes: live tdm, live teamless k_kills (ffa or the rabbit preset), warmup, intermission;
  - accepted: a new id (row created), an existing row (replaced whole, not added); `banked` 0 and `score_limit − 1` in rabbit (0 and 299); scoreboardScore after staging equals scoreFor over the staged row in tdm, the banked value in rabbit;
  - refused, nothing changed: not live; any negative field; `banked` in tdm; no `banked` in ffa/rabbit; `banked` = −1 and = score_limit;
  - a following tick that adds a kill adds onto the staged count.
- `GameHost::stageAgentStats`: after a true return and one tick() off the cadence, the record feed holds one stats record whose row for the agent carries the staged values; a false return feeds nothing extra; a staging on a cadence tick feeds one record, not two.
- `GameHost::stageAgentRole`: true for a bot on team 1 in ctf (agentRole reads it), false in tdm, false for a team-0 agent.
- `parseSceneReplayArgs`: `--mode rabbit` / `ftdm` set kind and preset; each refusal of steps 14–17 by its message; the boundary values 0 and 400 for `--speed` accepted, −1 and 401 refused; `--stats` with 2 and 5 fields refused; the last `--role` for one agent wins; messages in a preset name the preset ("ftdm", "rabbit").
- `optionRules`: ftdm's score limit 50 and flag kill holder 2; a plain mode equals `rulesFor`.
- `sceneStagedVelocity`: kmh 0 is zero; yaw 0 pitch 0 points +x; yaw 90 points +y; pitch 89 is almost straight up; the length is kmh × 10000 / 36 within 1 mm/s per component for kmh in {1, 30, 101, 400}.
- `runSceneReplay` (with the `//maps:ubd_drop`, `//maps:ubd_rabbit_hole` and `//maps:katabatic_ta` data deps):
  - ftdm on `ubd_drop`: the time-0 `k_stats` row of a staged agent carries the staged numbers (for an agent that neither fires nor is hit at tick 0);
  - rabbit on `ubd_rabbit_hole`: the MERC flag is carried by the staged agent in the first recorded world, and its score row starts at the banked value;
  - ctf on `katabatic_ta`: a `--role` agent's rows carry the role;
  - an airborne agent with `--speed` shows a speed within 2 % of the staged one on the tick-0 trace line;
  - the same arguments run twice give byte-identical files.
- Smoke scenario: the first acceptance criterion's ftdm command end to end through the `scene_replay` binary, then `replay_info` (or the test's own reader) on the file shows the staged scoreboard.
- Do not test: the preset values themselves (rule_settings tests own them), the exact speed after tick 0, the cadence constant.

## Playtest steps

None: tooling with no player-facing behaviour; the video plans' captures are where a human sees it.

## Sequencing

1. Server: declare and implement `GameServer::stageAgentStats`, `GameHost::stageAgentStats` (with the dirty flag that sends the stats on the next tick) and `GameHost::stageAgentRole`. Builds alone; nothing uses them yet.
2. `tools/scene_replay/scene_replay_args.*` and `BUILD.bazel`: preset mode, `optionRules`, `modeLabel`, the four options and checks 14–17; old checks switched to `optionRules`/`modeLabel`. Builds alone (the run ignores the new fields).
3. `tools/scene_replay/scene_replay_run.*` and `scene_replay.cpp`: `sceneReplayRules(SceneReplayOptions)`, `sceneStagedVelocity`, placement velocity, the staging calls in the order above.

Runs in parallel with pieces 3 and 4 of the runway (disjoint files). Piece 2 waits for this plan's merge.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (250 km/h = 69444 mm/s > 55556; ftdm limit 50 → 0..49; rabbit 300 → 0..299).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric or manoeuvre premise: the velocity survives placement by `resetAgent` storing the given state; the run test pins it.
- [x] Playtest steps: none, with the reason.
- [x] No playtest or issue IDs used; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (scene_replay → server and unbound/game already exist).
- [x] Blast radius filled in; shared-header edits are step 1 alone; about 9 files, two modules.
- [x] Simulation invariants hold: no `stepWorld` or state layout change; staging runs between ticks.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
