# PLAN-scene-staging: staged scores, clock, armor, energy and carried flags in scene replays, plus the digest

Status: ready (starts after PLAN-scene-staging-server has merged)
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"); runway part 2b, second half.
Depends on: PLAN-scene-staging-server (`GameHost::stageLiveMatch`, `GameHost::stageFlagCarry`). Do not start before it merges.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A faux-clutch clip needs its context on screen from the first frame: the score at 4:4, 20 s on the clock, the carrier at 30 % armor with the enemy flag. This plan makes `scene_replay` stage all of that after its pre-roll and before the recording starts:
- `--team-score <team>=<n>` and `--clock-left <s>`;
- `--agent flag=<team>`, the map's own flag;
- `armor`/`energy` percentages for any agent.

It also writes the outcome digest (`--digest`), which the authoring loop already reads from `scene_trace`.

## Scope

- In:
  - **Scene grammar** (`tools/scene_viewer`): `--armor <pct>`/`--energy <pct>`/`--ego-flag <team>` for the ego and `--agent armor=<pct>,energy=<pct>`, applied in `buildSceneSetup`. They therefore act in `scene_trace`, `scene_viewer` and `scene_replay` alike.
  - **`scene_replay` arguments:** `--team-score <team>=<n>` (repeatable) and `--clock-left <s>`. `--agent flag=<team>` is accepted (it was refused) and means "carries the map's flag of that team".
  - **`runSceneReplay`:**
    - the host's world gets no scene-seeded flags;
    - after `placeAgent`, `stageLiveMatch` and `stageFlagCarry` run;
    - the digest is accumulated when asked for.
  - **The `scene_replay` binary** writes `--digest`.
  - **A demo:** `tools/scene_replay/scenes/demo_b_clutch_capture.sh`.
- Out:
  - Staging in `scene_trace` beyond armor and energy. Its `--agent flag=` keeps its meaning there (a fresh flag at the agent); it has no match state.
  - Teamless kill counts for ffa.
  - Respawns (issue 26-11-03-18).
  - Near misses in the digest.
  - Camera, capture and editing (plans 3 to 5).

## Current state

- **`tools/scene_replay/scene_replay_args.{hpp,cpp}`** (merged).
  - **`SceneReplayOptions{ModeKind mode = k_ctf; std::optional<int> viewer;}`.**
  - **`parseSceneReplayArgs` takes `--mode`/`--viewer` out of argv**, with `"<flag> needs a value"` when one is the last argument. The rest goes to `parseSceneArgs`, then an ordered list of checks (Doxygen steps 1 to 8).
    - **Step 5:** `firstStagingOption` refuses `--agent flag=` along with `--flags` and the rest, with `"scene_replay does not take --agent flag="`.
    - **Step 7:** refuses an agent team beyond `rulesFor(mode).team_count`.
  - **Dependencies:** `//tools/scene_viewer:scene_script`, `//unbound/game:game_mode`.
- **`tools/scene_replay/scene_replay_run.{hpp,cpp}`** (merged). `runSceneReplay`:
  1. `buildSceneSetup`;
  2. `GameHost(map, setup.world, …)`;
  3. `setModeRules(sceneReplayRules(mode))`, where `sceneReplayRules` is `rulesFor` with `warmup_s = 0` and no suit caps;
  4. identities;
  5. `RecordingSession`, `setRecordFeed(true)`, `beginMap`;
  6. pre-roll until live (`forceReady`), at most `k_scene_preroll_max_ticks`;
  7. `placeAgent` of every `setup.world` body; a refusal throws `"agent <i> could not be placed"`;
  8. `session.start`;
  9. scene ticks: `sceneInputsForTick` → `setBotInput` → step → `appendTrace(&trace, host.state(), host.events())`.

  `SceneReplayResult{file, trace, preroll_ticks}`. The trace's `tick` lines are host world time, so they include the pre-roll: 301 ticks in ctf and tdm.
- **`tools/scene_replay/scene_replay.cpp`:** exits 2 on a parse error, 5 on a map, config, IO, rename or trace failure, and 6 on a `runSceneReplay` `runtime_error`. It writes `--trace` with `writeSceneTrace("scene_replay", …)` after the rename.
- **Scene grammar** (`tools/scene_viewer/scene_script.{hpp,cpp}`):
  - `--agent` keys are parsed at `scene_script.cpp` ~lines 345-449. `flag=<0..4>` sets `SceneAgentSpec::flag_team` (error `"--agent: flag '<v>' is out of range (0..4)"`), and an unknown key gives `"--agent: unknown key '<k>'"`.
  - Ego flags such as `--ego-team` are parsed at ~line 615.
  - `buildSceneSetup` (`scene_runner.cpp` ~lines 170-330) spawns each agent with `makeSpawnState`, so it has full suit armor and energy. Light, medium and heavy have 500, 1500 and 3500 armor and 1000, 2000 and 4000 energy (`unbound/common/suit/suits.hpp`).
  - For `flag_team != 0`, it sets `arm.item = k_flag`, `items_ready = 1`, and appends a carried `FlagState` at the agent to `world.flags`.
- **Digest** (merged): `tools/scene_viewer/scene_digest.hpp`:
  - `SceneDigest`;
  - `accumulateDigest(&digest, script, tick, before, after, events)`, with `t_ms = tick * 10`;
  - `formatDigest(digest, script, final_world)`.

  `scene_trace` writes it for `--digest`. `SceneScript::digest_path` is parsed by `parseSceneArgs`; `scene_replay` currently ignores it.
- **Server** (`src/unbound/server/game_server.hpp`):
  - **Seeding flags.** The pre-composed `GameServer` constructor keeps `initial.flags` as given when non-empty, and seeds `seededFlags(map, modeRules())` only when empty. `setModeRules` re-seeds when the rules change. The go-live `ResetFlags` re-seeds again and gives `k_flag` arms their item back.
  - **No re-seed in roam.** Roam has no go-live transition, so a scene-seeded flag could survive there. This plan therefore hands the host a world without flags.
- **Setters:** after PLAN-scene-staging-server, `GameHost::stageLiveMatch(scores, clock_left_s)` and `GameHost::stageFlagCarry(flag_team, agent_id)`, with the contracts in that plan.
- **`startingScores(rules)`** (`src/unbound/rules/match.hpp` ~line 481, target `//src/unbound/rules:match`): `score_limit` per team for `k_lives` (tdm), else 0.
- **Presets** (`unbound/game/game_mode.hpp` `rulesFor`):

  | Mode | Teams | Scoring | Score limit | Live clock |
  |---|---|---|---|---|
  | ctf | 2 | `k_captures` | 5 | 1800 s |
  | tdm | 2 | `k_lives` | 50 | 600 s |
  | ffa | 0 | `k_kills` | 30 | 600 s |
  | roam | 0 | none | 0 | 0 |

- **Probe `generated/probe/scene-staging-1/`** (BASE `80e93c017393da2f06117b90af713fd25b99f20a`): the staging of this plan on a copy of `runSceneReplay`.
  - **ctf**, scores 4:4 and 20 s: the recording's k_match_state at time 0 reads 4:4 with 19.99 s left.
  - **tdm**, lives 3:7 and 45 s: 3:7 with 44.99 s left.
  - **Armor and energy.** Bravo (medium) placed at 30 % armor and 50 % energy reads armor 450 and energy 1007 in the first recorded world. That world is one tick after placement, and energy regenerates during that tick.
  - **Carry and capture.** Alpha, staged with team 2's flag 3 m short of team 1's stand at t2_katabatic (-177553, -463373, 96036) and walking forward (`move:f`), is the carrier at time 0. Alpha captures in scene tick 28 (`event flag captured 0 2 1`). The score becomes 5:4 and the phase leaves live (match won).
  - **No announcements from staging.** No k_chat_line in any run. The ctf and tdm staging runs have no k_match_event; the capture run has exactly the capture's one.
  - **Sanity.** The production demo's death sits in the same scene tick as `scene_trace`'s, the trace being offset by the 3010 ms pre-roll.

## Design

### Scene grammar (armor and energy)

- **Ego flags.**
  - `--armor <pct>`: an integer in 1..100, else `"invalid --armor '<v>'"`.
  - `--energy <pct>`: an integer in 0..100, else `"invalid --energy '<v>'"`.
  - `--ego-flag <team>`: an integer in 0..4, else `"invalid --ego-flag '<v>'"`. It sets `agents[0].flag_team`, as `--agent flag=` does for the others (the ego has no `--agent`). In scene_trace and scene_viewer it keeps that key's fresh-flag meaning; scene_replay carries the map's flag.
  - A repeated flag: the last wins.
- **`--agent` keys.** `armor=<pct>` (1..100, else `"--agent: invalid armor '<v>'"`) and `energy=<pct>` (0..100, else `"--agent: invalid energy '<v>'"`).
- **Fields.** `SceneAgentSpec` gains `std::optional<int> armor_pct` and `std::optional<int> energy_pct`. The ego's come from `--armor`/`--energy`.
- **Applying them.** In `buildSceneSetup`, right after `makeSpawnState` (before the surface clamp and the flag seeding):
  - `live.vitals.armor = llround(full_armor × pct / 100)`, where `full_armor` is the spawned state's own armor;
  - energy the same way.

  Armor is at least 1 for pct ≥ 1, because every suit has ≥ 500.

### `scene_replay` arguments

- **`SceneReplayOptions` gains:**
  - `std::array<std::optional<std::int64_t>, k_max_teams + 1> team_scores{}` (index = team);
  - `std::int64_t clock_left_s = 0` (0 = not staged).
- **Taking flags out of argv.** `--team-score` and `--clock-left` are taken out like `--mode`, wherever they stand. A missing value gives `"<flag> needs a value"` (step 1). A repeated `--clock-left`: the last wins. A repeated `--team-score` for the same team: the last wins.
- **Step 5** drops `--agent flag=` from `firstStagingOption`. The other ten refusals stay.
- **New checks after step 8**, in this order. Let `rules = sceneReplayRules(mode)` and `n = rules.team_count`.
  - **9. `--team-score <t>=<n>`:**
    - not two decimal integers around one `=`: `"invalid --team-score '<v>'"`;
    - `t` outside 1..`n`: `"--team-score: team <t> is beyond <mode>'s <n> teams"`;
    - the value outside its range: `"--team-score <t>=<v> is outside <lo>..<hi> for <mode>"`. The range is 1..`score_limit` for `k_lives` (tdm: 0 lives would have lost already) and 0..`score_limit - 1` otherwise (ctf: at the limit the match is over).
  - **10. `--clock-left <s>`:**
    - not a decimal integer: `"invalid --clock-left '<v>'"`;
    - `rules.time_limit_s == 0`: `"--clock-left: <mode> has no live clock"`;
    - outside 1..`time_limit_s`: `"--clock-left <s> is outside 1..<limit> for <mode>"`.
  - **11. `--agent flag=<t>`**, for each agent i with `flag_team = t != 0`, in index order:
    - `t > n`: `"agent <i>: flag team <t> is beyond <mode>'s <n> teams"`;
    - `t` equal to the agent's own team: `"agent <i>: cannot carry its own team's flag"`;
    - a lower index j already carries `t`: `"agent <i>: team <t>'s flag is already carried by agent <j>"`.

  So ffa and roam refuse every team score and carry, and roam refuses the clock.

### `runSceneReplay`

1. **The host's world.** `GameHost` is constructed from a copy of `setup.world` with `flags` cleared, so the server seeds the map's own flags. Every other field is as today. The placed bodies are still `setup.world`'s, so a carrier's body keeps `arm.item = k_flag` until step 3 confirms it.
2. **After the `placeAgent` loop**, when any `options.team_scores` entry is set or `options.clock_left_s > 0`:
   - `scores = startingScores(sceneReplayRules(mode))`, with every set entry overriding its team;
   - `host.stageLiveMatch(scores, options.clock_left_s)`;
   - false throws `std::runtime_error("match staging refused")`.
3. **For each agent i with `flag_team != 0`**, in index order: `host.stageFlagCarry(flag_team, i)`. False throws `std::runtime_error("agent <i>: no home flag of team <t> to carry")`. Example: a tdm map without that stand.
4. **Then `session.start`** as today. The staged k_match_state, fed by `GameHost::stageLiveMatch`, rides into the first recorded tick (probe).
5. **Digest.** With `script.digest_path` non-empty, every scene tick keeps a copy of `host.state()` from before its step and calls `accumulateDigest(&digest, script, tick, before, host.state(), host.events())`. After the last tick, `result.digest = formatDigest(digest, script, host.state())`. With an empty `digest_path` nothing is copied and `result.digest` is empty.

`SceneReplayResult` gains `std::string digest`.

The binary writes `result.digest` with `writeSceneTrace("scene_replay", script.digest_path, …)` after the trace, exiting 5 on failure. `--digest -` together with `--trace -` is already refused by `parseSceneArgs`.

### Public API sketch

```cpp
// tools/scene_viewer/scene_script.hpp (additions)
struct SceneAgentSpec {
    // ... existing fields ...
    /// `armor=<pct>` (and `--armor` for agents[0]): 1..100, the agent's starting armor as a
    ///   percent of its suit's full armor, else `"--agent: invalid armor '<v>'"` / `"invalid
    ///   --armor '<v>'"`. nullopt: full armor. buildSceneSetup applies it.
    std::optional<int> armor_pct;
    /// `energy=<pct>` (and `--energy` for agents[0]): 0..100, the starting energy as a percent of
    ///   the suit's full energy, else `"--agent: invalid energy '<v>'"` / `"invalid --energy
    ///   '<v>'"`. nullopt: full energy.
    std::optional<int> energy_pct;
};
```

`SceneScript` gains no field for `--ego-flag`: it writes `agents[0].flag_team` directly. Its parse doc sits with `--ego-team`'s.

`buildSceneSetup`'s Doxygen (scene_runner.hpp) gains: "an agent with `armor_pct` gets `live.vitals.armor = llround(full × armor_pct / 100)` and with `energy_pct` `live.vitals.energy = llround(full × energy_pct / 100)`, `full` being its spawned value". `parseSceneArgs`' Doxygen gains the two ego flags, the two keys and their errors.

```cpp
// tools/scene_replay/scene_replay_args.hpp (changed)
struct SceneReplayOptions {
    ModeKind mode = ModeKind::k_ctf;
    std::optional<int> viewer;
    /// `--team-score <t>=<n>`: index = team, nullopt = the mode's starting score.
    std::array<std::optional<std::int64_t>, k_max_teams + 1> team_scores{};
    /// `--clock-left <s>`: seconds left on the live clock at recording time 0; 0 = not staged.
    std::int64_t clock_left_s = 0;
};

/// \brief (changed) As today, with `--team-score` and `--clock-left` also taken out of argv
///   (step 1 covers their missing value), `--agent flag=` removed from step 5's refusals, and
///   steps 9 to 11 (this plan's Design, `scene_replay` arguments) after step 8, with their exact
///   messages. `--agent armor=`/`energy=` and `--armor`/`--energy` parse in parseSceneArgs.
[[nodiscard]] std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args);
```

```cpp
// tools/scene_replay/scene_replay_run.hpp (changed)
struct SceneReplayResult {
    std::filesystem::path file;
    std::string trace;
    std::int64_t preroll_ticks = 0;
    /// formatDigest of the run when `script.digest_path` is non-empty, else empty.
    std::string digest;
};

/// \brief (changed) As today, plus:
///   - The host starts from `setup.world` without flags (the map's flags are seeded).
///   - After placing every body and before the recording starts: when a team score or the clock
///     is staged, `stageLiveMatch(startingScores(sceneReplayRules(mode)) with the staged
///     entries, clock_left_s)`; then, per agent i in index order with `flag_team != 0`,
///     `stageFlagCarry(flag_team, i)`.
///   - So the recording's k_match_state at time 0 has the staged scores and `phase_ends_ns` =
///     the first recorded world's tick + `clock_left_s` s - 10 ms, within one tick. Each carrier
///     holds its flag (`k_carried`, holder i) in the first recorded world. The first recorded
///     world shows each agent's staged armor exactly, and its staged energy plus at most one
///     tick of regeneration. Staging records no k_chat_line and no k_match_event.
///   - With `script.digest_path` set, `digest` is the scene's digest: `t_ms` on the scene's own
///     tick base, so pre-roll ticks never count.
/// \throws std::runtime_error as today; `"match staging refused"`; `"agent <i>: no home flag of
///   team <t> to carry"`.
[[nodiscard]] SceneReplayResult runSceneReplay(SceneReplayArgs const& args, GameMap const& base_map,
                                               GameConfig const& config,
                                               std::filesystem::path const& work_dir);
```

### Blast radius

| Changed file | Target | Dependents (`rdeps(//..., target)`) |
|---|---|---|
| `tools/scene_viewer/scene_script.hpp/.cpp` | `//tools/scene_viewer:scene_script` | 30 |
| `tools/scene_viewer/scene_runner.hpp/.cpp` | `//tools/scene_viewer:scene_runner` | 23 |
| `tools/scene_replay/scene_replay_args.hpp/.cpp` | `:scene_replay_args` | 6 |
| `tools/scene_replay/scene_replay_run.hpp/.cpp` | `:scene_replay_run` | 4 |
| `tools/scene_replay/scene_replay.cpp`, `BUILD.bazel`, `scenes/demo_b_clutch_capture.sh` | binary, n/a | 0 |

`:scene_replay_run` gains deps on `//src/unbound/rules:match` (for `startingScores`) and `//tools/scene_viewer:scene_digest`. The binary needs no new dep. `tools/scene_replay -> rules` and `-> tools/scene_viewer` are already allowed (`scripts/dependency_rules.txt`).

Size: 11 files in two tool modules, about 70 to 100 coder turns.

### Derived data

None.
- No serialized field, snapshot or replay format changes.
- Existing scenes behave as before: no new key means full armor and energy, no staging. Today `scene_replay` refuses `flag=`, so no existing script carries one.

## Acceptance criteria

- `parseSceneArgs` accepts `--armor`, `--energy` and `--agent armor=`/`energy=`, and returns each new error with its exact message.
- `scene_trace` with `--agent "suit=medium,armor=30,…"` prints that agent's first `agent` line with armor 450 (`llround(1500 × 30 / 100)`; armor does not regenerate within the first tick, probe).
- `parseSceneReplayArgs` returns each of steps 9 to 11's errors with the exact messages. It accepts `--agent flag=2` for a team-1 agent in ctf, and no longer refuses `--agent flag=`.
- **ctf** (`--team-score 1=4 --team-score 2=4 --clock-left 20`): `runSceneReplay`'s file has, at `reader.start()`, a k_match_state with scores 4 and 4 and `phase_ends_ns - toNanos(worldAt(start).tick)` within one tick of 20 s minus 10 ms.
- **tdm** (`--team-score 1=3 --team-score 2=7 --clock-left 45`): the same with 3, 7 and 45 s.
- **Demo.** `demo_b_clutch_capture.sh`'s args record:
  - team 2's flag carried by agent 0 at time 0;
  - an `event flag captured 0 2 1` in the trace;
  - team scores 5 and 4 at the end, and a phase that is no longer live at the end.

  Its `--digest -` prints a `flag t_ms=<int> kind=captured agent="Alpha" flag_team=2 agent_team=1` line.
- Staged runs record no k_chat_line. A staging run without a capture records no k_match_event.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests live in `tools/scene_viewer/` (grammar) and `tools/scene_replay/` (`data = ["//maps:t2_katabatic_ubdmap"]`; the probe's stand coordinates are the map's, so the capture fixture places the carrier from the host state's own team-1 stand, not from literals). The existing scene_replay test that expects `"scene_replay does not take --agent flag="` is replaced by the new behaviour.

- **Grammar.**
  - **Armor:** `--armor` 1, 100, 0 (error), 101 (error), non-integer (error).
  - **Ego flag:** `--ego-flag` 0, 4, 5 (error); it sets `agents[0].flag_team`, and `buildSceneSetup` seeds the ego's carried flag as for `--agent flag=`.
  - **Energy:** `--energy` 0, 100, 101 (error).
  - **`--agent` keys:** `armor=`/`energy=` with the same classes.
  - **`buildSceneSetup`:** applies `llround(full × pct / 100)` per suit (each of light, medium, heavy for armor); no key leaves full values.
- **`parseSceneReplayArgs`.**
  - **Values:** `--team-score` and `--clock-left` as the last argument.
  - **`--team-score` format:** `1=4`, `1=` (error), `=4` (error), `x=4` (error).
  - **Teams:** team 0, team 1, team `n`, team `n + 1`.
  - **Ranges:** ctf 0, `limit - 1`, `limit` (error); tdm 0 (error), 1, `limit`, `limit + 1` (error). Read limits from `sceneReplayRules`, not literals.
  - **Repeats:** a repeated team (the last wins).
  - **`--clock-left`:** 0 (error), 1, `time_limit_s`, `time_limit_s + 1` (error), roam (error); ffa team score (error).
  - **Carry:** own-team flag (error), duplicate carrier (error), flag team beyond `n` (error), ffa and roam carry (error).
- **`runSceneReplay`.**
  - **Scores and clock:** the k_match_state at time 0 (ctf and tdm as in the acceptance criteria).
  - **Partial scores:** a staged team-1 score alone leaves team 2 at its starting score (tdm: `score_limit`).
  - **No staging:** a byte-identical file to today's code for a script without staging options; the existing `TwoRunsAreByteIdentical` and kernel-line tests keep passing.
  - **Armor:** staged armor in the first recorded world.
  - **Carry:** the carrier holds the flag at time 0.
  - **The capture smoke:** the carrier is placed 3 m short of its own stand via `--spawn-xy` computed from the map's stand. The capture happens, the score reaches the limit, and the phase leaves live.
  - **Missing flag:** a carry on a mode or map without that flag throws `"agent <i>: no home flag of team <t> to carry"`.
  - **Digest:** non-empty only with `--digest`; its `t_ms` values are scene ticks × 10 (the capture's `t_ms` equals the trace's capture tick minus the pre-roll, minus 10 ms).
  - **Byte-identity:** two staged runs are byte-identical.
- **Binary.** `--digest <file>` writes the digest; an unwritable path exits 5.
- **Do not test:** preset limits as literals; exact capture tick; energy regeneration amounts.

## Playtest steps

`P-REP-20`: run `tools/scene_replay/scenes/demo_b_clutch_capture.sh` (outside the sandbox only for the player), then `./play --replay generated/scene_replay/demo_b_clutch_capture.ubreplay`.
- **Correct:**
  - from the first frame the scoreboard reads 4:4 with about 20 s left;
  - Alpha carries the red flag;
  - within half a second Alpha captures, the score turns 5:4, and the match-won banner shows;
  - at 25 % speed the capture sound pitches down with the replay.
- **Wrong:** the scoreboard starts at 0:0, or switches from 0:0 to 4:4 after up to 2 s; or Alpha has no flag at the start.

## Sequencing

1. **Grammar:** `scene_script.hpp/.cpp` (fields, flags, keys, errors, Doxygen) and `scene_runner.cpp/.hpp` (`buildSceneSetup` applies them, Doxygen). Builds alone; behaviour changes only for scripts using the keys.
2. **Arguments:** `scene_replay_args.hpp/.cpp` (options, argv extraction, step 5 change, steps 9 to 11, Doxygen). Builds alone. `runSceneReplay` ignores the new options until step 3, so a carry now runs unstaged; step 3 closes that within the same plan.
3. **The run:** `scene_replay_run.hpp/.cpp` (flagless host world, staging, digest, `SceneReplayResult::digest`, BUILD deps).
4. **Binary and demo:** `scene_replay.cpp` writes the digest. The demo script `scenes/demo_b_clutch_capture.sh` follows `demo_a_crossfire.sh`'s shape, with a header comment stating the correct and wrong outcomes:

```sh
bazel-bin/tools/scene_replay/scene_replay --out "${1:-generated/scene_replay/demo_b_clutch_capture.ubreplay}" \
  --mode ctf --viewer 0 --map t2_katabatic --spawn-xy -180553,-463373,96036 --suit light \
  --ego-team 1 --ego-flag 2 --name Alpha \
  --agent "suit=medium,team=2,x=6000,y=0,name=Bravo" \
  --team-score 1=4 --team-score 2=4 --clock-left 20 \
  --do "0:move:f:3000@0" --until 4000 --digest -
```

This is the probe's capture scene: the ego starts 3 m short (-x) of team 1's stand at its exact z, faces +x (yaw 0) and walks in.

This plan does not run in parallel with any plan that touches `tools/scene_viewer/scene_script.*`, `scene_runner.*` or `tools/scene_replay/*`.

## Open questions

None.

## Out of scope / follow-ups

- Staged teamless kill counts for ffa scenes.
- A per-scene HUD preset in the scene file (plan 3 decides HUD per capture with `--capture-hud`).
