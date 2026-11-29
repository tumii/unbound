# PLAN-scene-replay: scripted scenes recorded as real server replays

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"); the runway was agreed with the developer in the planning session (this plan is part 1 of 5, see "Out of scope / follow-ups").
Concept sources: guidance/unbound - spectating.csv rows "demos, format: stream of events (player input + net input) with snapshots (for faster jumping back&forth)" and "watched how?: external demo player ... (including fast forward, rewind etc.)". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

An agent or the developer writes a scene in the existing scene grammar (`tools/scene_viewer/scene_script.hpp`) and gets a `.ubreplay` that `./play --replay FILE` plays: the real match rules (damage, deaths, kill feed, ctf flags, scores), named players, slow motion, seek and the spectator cameras. This is the base of the hype-clip runway: scenes are authored from prompts and filmed in the replay player; capture, camera tracks and editing come in later plans.

## Scope

- In:
  - `GameHost::setBotInput`, `GameHost::setBotIdentity`, `GameHost::placeAgent`, and bot identities in `GameHost::roster()`.
  - A new testonly package `tools/scene_replay`: `parseSceneReplayArgs` (the scene grammar plus `--mode` and `--viewer`, with the bridge's refusals), `sceneReplayRules`, `sceneAgentIdentity`, `runSceneReplay`, and the `scene_replay` binary.
  - `--trace` writes the server run's trace in the `appendTrace` format.
  - One canned demo script `tools/scene_replay/scenes/demo_a_crossfire.sh`.
  - The new package's edges in `scripts/dependency_rules.txt`.
- Out (non-goals; do not add):
  - Aim with lead, staged scores or clock, carried flags at the start, an outcome digest. These are PLAN-scene-staging.
  - Offline frame and audio capture, and the video HUD set. These are PLAN-replay-capture.
  - Camera and time-remap tracks (PLAN-replay-camera-track) and the cutting tool (PLAN-clip-edit).
  - Duel, shootout, slice wars, control and roughball modes: ladder and round modes need promotions the scene does not script.
  - Bot respawns (issue 26-11-03-18 stays open: a scene agent that dies stays dead, which is what a scene wants).
  - Any change to `scene_script`, `scene_runner`, `scene_map` or the replay format.

## Current state

- **Scene grammar and runner.** `tools/scene_viewer/scene_script.hpp` `parseSceneArgs` turns argv into a `SceneScript`. `--out` is required (`"--out is required"`), and `agents[0]` is the ego. `tools/scene_viewer/scene_runner.hpp`:
  - `buildSceneSetup` builds the map copy and the tick-0 world; the agent at index `i` gets `agent_id == i`.
  - `sceneInputsForTick(script, world, tick)` gives one `AgentInput` per `world.agents` entry, a deciding input built from a `PlayerInputState`, with `aim_at` resolved against `world`.
  - `stepScene` steps bare `stepWorld`, without any server rules.
  - `appendTrace` and `writeSceneTrace` give the integer trace.
  - `lastSceneTick`.

  `tools/scene_viewer/scene_trace.cpp` is the sandbox-runnable model for a headless tool. It exits 2 on a bad argument and 5 on a map, config or trace failure, and calls `app::installLoadoutChoices()` before `loadSceneConfig`. `scene_map.hpp` `resolveSceneMap`: an empty name gives the viewer stage, `"flat"` gives the 400 m floor, a `.ubdmap` path is loaded as-is, and any other name loads `maps/<name>.ubdmap`.
- **GameHost** (`src/unbound/server/game_host.hpp`, target `//src/unbound/server:game_host`) owns a private `GameServer m_server`.
  - Input and identity: `setLocalInput` routes to `m_server.setInput(k_ego_agent_id, …)`. `setLocalIdentity` sets the ego's roster identity and `setAgentName`.
  - `roster()` lists the ego (when its name is non-empty) and then every joiner with an id and an identity. Bots carry no entry, so every screen shows them as `botDisplayName(suit)` (`bot_light` and so on) with no configured colours (`shell/frame_scene.hpp`).
  - Constructor and ladder: the constructor takes a pre-composed world. `GameServer(map, initial, …)` gives every agent in it a name and presence and takes its `team_id`. The constructor puts the ego on the ladder when the world has a body for `k_ego_agent_id` (0).
  - Phases: `setModeRules` resets the phase clock to warmup for every mode but roam. Going live from warmup runs the go-live respawn (`tick()` `\detail`): every body gets a fresh spawn-zone body, and `ResetFlags` puts every flag home.
  - Recording: `setRecordFeed`, `takeRecordFeed`, `lastAppliedInput` and `presentation` feed a server `replay::RecordingSession` (pattern in `server/replay_recording_smoke_test.cc`).
  - The host exposes no input path for bots and no way to place a body for an id other than the ego.
- **GameServer** (`server/game_server.hpp`):
  - `setInput(agent_id, input)`: latest-wins, coasts until replaced, ignored for an authored agent.
  - `resetAgent(agent_id, state)`: stores `state` as the body unless the spectator, elimination, shootout or `spawnRefusalFor` gates refuse; returns whether it was stored.
  - `setAgentName`.
- **Replay** (`replay/recording_session.hpp`):
  - `RecordingSession(Role, Settings)`, `beginMap(stem, now_unix_s)`, `start(fidelity, now_unix_s)` (returns the file name, `<YYYYMMDD-HHMMSS>-<stem>-server-high.ubreplay` from `now_unix_s`, with "-2", "-3" … on a clash), `serverTick`, `setServerViewer`, `stop()`.
  - The client loads the map from the header's `map_stem` (`app/main.cpp`, `mapPathForStem`), so a replay only shows geometry that the catalogue map has.
- **Replay fidelity gaps that scenes inherit:** issue 26-11-18-17 (replays lose buckler block and break flashes) and the buckler sounds, which are authoritative-only (`docs/status/presentation.md`, Audio).
- **Dependency rules:** `scripts/dependency_rules.txt` has the precedent `tools/bench -> tools/scene_viewer`. `tools/course_dims -> server` drives `GameServer::tick()` headless.

### Probe

`generated/probe/scene-replay-1/` (BASE `f3daa6aec47e`) ran this plan's GameHost additions and run sequence. The scene: `t2_katabatic`, light Alpha on team 1 at (0, 0) and medium Bravo on team 2 at (6000, 0); Alpha aims at Bravo and fires `chaingun_s` for 800 ms while Bravo strafes; the scene runs to 1500 ms. All three sanity lines passed.

- Ticks from `setModeRules` to live with `forceReady(k_ego_agent_id)`: roam 0, ffa 1, tdm 301, ctf 301. After `placeAgent`, every agent's trace line equals the scene world's in all four modes. The match is still live at the end.
- Two ctf runs give byte-identical files (42069 B) and identical traces.
- The bridge's `agent`, `event` and `projectile` trace lines equal bare `stepScene`'s (302, 24 and 8 lines, no difference). The bridge adds one `flag` line per tick for the two seeded ctf flags.
- File: role server, fidelity high, stem `t2_katabatic`, not truncated, 0 orphan deltas, 1 world key and 150 world deltas, records from 0 to 1.5 s.
  - Messages: k_roster, k_stats, k_session_info, k_spawn_markers, k_match_state and k_sim_rules (2 each), k_agent_loadouts (1), k_game_events (8).
  - There is no k_chat_line (the "forced ready" line stays in the pre-roll) and no k_match_event.
  - The first roster is at 0 ns: `[0 Alpha] [1 Bravo]`.

Demo scene measured with `scene_trace` on the main checkout (bare kernel; the probe shows the bridge equal on agent and event lines): `demo_a_crossfire`'s args (below) give one `event death 0 1` at scene time 4.72 s, after 64 damage events.

## Design

New package `tools/scene_replay/` (testonly, like `tools/scene_viewer`'s runner), three targets:

- `:scene_replay_args` (`scene_replay_args.hpp/.cpp`): pure argv split and checks. Deps: `//tools/scene_viewer:scene_script`, `//unbound/game:game_mode`.
- `:scene_replay_run` (`scene_replay_run.hpp/.cpp`): the run. Deps: `:scene_replay_args`, `//tools/scene_viewer:scene_runner`, `//src/unbound/server:game_host`, `//src/unbound/net` (LoopbackLink), `//src/unbound/replay:recording_session`, `//src/unbound/replay:format`, `//src/unbound/rules:spawn_state`, `//src/unbound/world:map_data`, `//src/unbound/config`, `//unbound/game:bot_name`, `//unbound/game:game_mode`, `//unbound/game:match_phase`, `//unbound/state:agent_identity`, `//unbound/state:controls`, `//unbound/state:events`, `//unbound/state:world`, `//unbound/common:color`. Keep exactly the deps the code includes (`unused_deps.py --check`).
- `:scene_replay` (`scene_replay.cpp`, `cc_binary`, `data = ["//maps:all_ubdmaps"]`): main. Deps: the two libraries, `//tools/scene_viewer:scene_map`, `//src/unbound/config:loadout_config`, `//src/unbound/config`, `//src/unbound/world:map_data`.

New edges in `scripts/dependency_rules.txt`, as a block beside `tools/course_dims`:

`tools/scene_replay -> tools/scene_viewer, server, replay, net, rules, world, config, game, state` (one line each; `common` is covered by `* -> common`).

No edge into `tools/scene_replay`.

### GameHost additions

The ego (scene agent 0, `k_ego_agent_id`) keeps `setLocalIdentity`. Every other scene agent is a bot of the pre-composed world, and three forwarding members give the host what the tool needs. A `GameServer& server()` accessor would hand out the joiner bookkeeping's invariants, so it is not used.

- `setBotInput` forwards to `m_server.setInput`.
- `placeAgent` forwards to `m_server.resetAgent`.
- `setBotIdentity` keeps `std::map<std::uint64_t, AgentIdentity> m_bot_identities` (ordered, so the roster order is deterministic), calls `m_server.setAgentName`, and sets `m_roster_dirty`.
- `roster()` appends the bot identities after the joiners, in ascending id.
- `changeMap` clears `m_bot_identities`, since a rebuilt world re-mints bots.

No production caller uses the three members.

### The run (`runSceneReplay`)

The sequence is the probe's (the numbers are under Probe):

1. `buildSceneSetup(script, base_map, config)`.
2. `GameHost host(setup.map, setup.world, &link.server(), factory, 256, 5)`: `link` is a `LoopbackLink`, and `factory` is `makeSpawnState(map, x, y, loadout, 0 ns)`. The factory is only used by the go-live respawn, whose bodies step 7 replaces.
3. `host.setModeRules(sceneReplayRules(mode))`.
4. Identities: `host.setLocalIdentity(sceneAgentIdentity(agents[0]))`, and `host.setBotIdentity(i, sceneAgentIdentity(agents[i]))` for i ≥ 1.
5. Recording setup: `RecordingSession(k_server, {fidelity k_high, record_on_start false, directory work_dir})`, `host.setRecordFeed(true)`, `beginMap(script.map_name, k_scene_replay_unix_s)`, and `setServerViewer(viewer)` (nullopt without `--viewer`).
6. Pre-roll. When the phase is not live, `host.forceReady(k_ego_agent_id)`. Then step until `host.match().phase == k_live`, at most `k_scene_preroll_max_ticks`. One step is `link.advance(); host.poll(); host.tick(); session.serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed(), host.presentation())`.

   The pre-roll feeds the session's memory, so the first key frame carries every convergent type, but writes no file. Its chat line and countdown events stay out of the file.
7. Placement: `host.placeAgent(id, state)` for every agent of `setup.world`, in world order.
8. `session.start(k_high, k_scene_replay_unix_s)`.
9. For `tick` in 0..`lastSceneTick(script)`: `sceneInputsForTick(script, host.state(), tick)`; for each entry k, `host.setBotInput(host.state().agents[k].spawn.agent_id, PlayerInputState{controls, intents})`; one step; `appendTrace(&trace, host.state(), host.events())`.
10. `session.stop()`; return the file's path in `work_dir`, the trace and the pre-roll tick count.

Numbers:

- `k_scene_preroll_max_ticks = 1000` (`scene_replay_run.hpp`). This is an engineering choice: about three times the measured 301-tick ctf/tdm pre-roll (`k_ready_countdown_s` = 3 s plus one tick).
- `k_scene_replay_unix_s = 0` (`scene_replay_run.hpp`). This is an engineering choice: the header's start stamp is fixed so that two runs give byte-identical files. The replays list shows the file as 1970.
- The `sceneReplayRules` overrides: `warmup_s = 0`, so the pre-roll is only the ready countdown; `suit_cap_thirds = {3, 3, 3}`, since a staged scene picks its suits freely. Everything else is the `rulesFor(mode)` preset.

The main (`scene_replay.cpp`):

1. Parse; any parse error exits 2 and prints `scene_replay: <error>` on stderr.
2. Load the map (`resolveSceneMap`), then `installLoadoutChoices()` and `loadSceneConfig`. A failure exits 5.
3. `work_dir` = the parent directory of `--out`, created with `create_directories`.
4. `runSceneReplay`. A `std::runtime_error` exits 6.
5. Rename the returned file to `--out`, replacing an existing file. A failure exits 5.
6. With a non-empty `script.trace_path`, `writeSceneTrace("scene_replay", …)`. A failure exits 5.
7. Print `scene_replay: wrote <out>` on stdout and exit 0.

The demo script `tools/scene_replay/scenes/demo_a_crossfire.sh` has the shape of `tools/scene_viewer/scenes/trace_a_two_agents.sh`. Its header comment states the correct and wrong outcomes (from the measurement above). It runs:

```sh
bazel-bin/tools/scene_replay/scene_replay --out "${1:-generated/scene_replay/demo_a_crossfire.ubreplay}" \
  --mode ctf --viewer 0 --map t2_katabatic --spawn-xy 0,0 --suit light --ego-team 1 \
  --weapons "sword,pistol,chaingun_s" --name Alpha \
  --agent "suit=medium,team=2,x=6000,y=0,name=Bravo" \
  --do "0:aim_at:1@0,0:switch:2@0,0:fire_hold:6000@50,1:move:l:3000@0" --until 7000
```

It then echoes `./play --replay <out>`. It runs the already-built binary, as the scene_viewer scripts do.

No config keys, bindings, wire or map format changes.

### Public API sketch

```cpp
// src/unbound/server/game_host.hpp (public, after setLocalInput)

/// \brief The input `agent_id` applies from the next tick() on, until replaced:
///   `GameServer::setInput(agent_id, input)`.
/// \detail Latest-wins. An agent with no buffered input steps with a default (no-keys) input.
///   `setBotInput(k_ego_agent_id, x)` is `setLocalInput(x)`. An agent a joiner drives (marked
///   authored) ignores it. An id with no body is never stepped, so its input has no effect.
void setBotInput(std::uint64_t agent_id, PlayerInputState input);

/// \brief Gives the bot `agent_id` a roster identity: `roster()` lists it and the scoreboard name
///   becomes `identity.name` (`GameServer::setAgentName`).
/// \detail `identity.agent_id` is ignored; the roster entry carries `agent_id`. A second call for
///   the same id replaces the first. `roster()` lists bot identities after the joiners, in
///   ascending id, while this host keeps them: until the next `changeMap`, which drops them all.
///   The roster goes out at the next tick() (the roster-dirty rule `setLocalIdentity` uses).
/// \pre `agent_id != k_ego_agent_id` (the ego's identity is `setLocalIdentity`'s).
void setBotIdentity(std::uint64_t agent_id, AgentIdentity identity);

/// \brief Stores `state` as `agent_id`'s body: `GameServer::resetAgent(agent_id, state)`.
/// \detail Returns false, changing nothing, when one of resetAgent's gates refuses: a spectator,
///   an eliminated ladder entrant, a shootout body that is not allowed, or a `spawnRefusalFor`
///   refusal. Returns true otherwise, and the next tick() steps the stored body.
/// \pre Between ticks.
[[nodiscard]] bool placeAgent(std::uint64_t agent_id, PlayerState state);
```

```cpp
// tools/scene_replay/scene_replay_args.hpp
namespace unbound::tools {

/// \brief The bridge's own options, beside the scene grammar.
struct SceneReplayOptions {
    /// `--mode roam|ffa|tdm|ctf`; default ctf.
    ModeKind mode = ModeKind::k_ctf;
    /// `--viewer <i>`: the agent the file follows (its k_viewer records); nullopt = none (the
    ///   player starts on a free camera).
    std::optional<int> viewer;
};

/// \brief A parsed scene_replay invocation.
struct SceneReplayArgs {
    SceneReplayOptions options;
    SceneScript script;  ///< `script.out_dir` is the replay file path (`--out`)
};

/// \brief Parses scene_replay's argv tail (program name stripped): `--mode <v>` and
///   `--viewer <v>` are taken out wherever they stand (a repeated one: the last wins), the rest
///   goes to `parseSceneArgs`, then the bridge's checks run.
/// \detail Returns the first error, in this order:
///   1. `--mode` or `--viewer` as the last argument: `"--mode needs a value"` /
///      `"--viewer needs a value"`.
///   2. Any `parseSceneArgs` error, unchanged (so `"--out is required"` as there).
///   3. A mode other than `roam`, `ffa`, `tdm`, `ctf` (exact `modeName` spelling): `"unsupported
///      --mode '<v>'"`.
///   4. `script.map_name` empty, `"flat"` or ending in `.ubdmap`: `"--map must be a catalogue
///      map stem"`. The replay player loads the map by its stem.
///   5. The first of these that the script sets, in this order, gives `"scene_replay does not
///      take <name>"`. The checks and names: `flags` (`--flags`), `flag_dropped`
///      (`--flag-dropped`), `flag_ahead_mm` (`--flag-ahead`), any agent's `flag_team != 0`
///      (`--agent flag=`), `box_ahead_mm` (`--box`), `pole` (`--pole`), non-empty `structures`
///      (`--structure`), non-empty `rubber_patches` (`--rubber-patch`), `deployables`
///      (`--deployables`), `match` (`--match`), `verify_determinism` (`--verify-determinism`).
///      These stage things that are not on the catalogue map or not under the server's rules.
///   6. `script.out_dir` not ending in `.ubreplay`: `"--out must end in .ubreplay"`.
///   7. The lowest index i whose agent team t exceeds `rulesFor(mode).team_count` n:
///      `"agent <i>: team <t> is beyond <mode>'s <n> teams"`.
///   8. A `--viewer` value that is not a decimal integer in [0, agents.size()): `"invalid
///      --viewer '<v>'"`.
///   Every other scene flag (cameras, render options, `--at`, `--trace`, `--until`) parses as in
///   parseSceneArgs. Only `--trace` and `--until` change the run; the rest are ignored. Pure.
/// \pre None.
[[nodiscard]] std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args);

}  // namespace unbound::tools
```

```cpp
// tools/scene_replay/scene_replay_run.hpp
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
/// \detail `name` = `spec.name`, else `botDisplayName(spec.suit)`; `body_color` = `spec.body_color`,
///   else FFFFFF; `effect_color` = `spec.effect_color`, else 00FFFF. Every colour has alpha 255,
///   and `agent_id` and `uid` are 0. Pure.
[[nodiscard]] AgentIdentity sceneAgentIdentity(SceneAgentSpec const& spec);

/// \brief What one run produced.
struct SceneReplayResult {
    std::filesystem::path file;    ///< the recording, inside `work_dir`, under RecordingSession's name
    std::string trace;             ///< appendTrace lines of every scene tick, tick 0 first
    std::int64_t preroll_ticks = 0;  ///< ticks stepped before the live phase
};

/// \brief Runs `args.script` through a GameHost under `sceneReplayRules(args.options.mode)` and
///   records it as a server, k_high replay in `work_dir`.
/// \detail The sequence is the plan's steps 1 to 10:
///   - Build the scene (`buildSceneSetup`) and the host from its world. Agent i is id i, and
///     agent 0 is the host's ego.
///   - Identities from `sceneAgentIdentity`.
///   - Pre-roll until live (`forceReady` of the ego, then ticks).
///   - `placeAgent` of every scene body.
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
///   - No k_chat_line or k_match_event of the pre-roll is in it.
///
///   The trace is the bridge's own (the server's world and events per tick). For a scene in which
///   no agent reaches a flag, its `agent`, `projectile` and `event` lines equal `stepScene`'s
///   (probe scene-replay-1). In ctf and roam it also has `flag` lines for the map's seeded flags.
///   Equal arguments, map and config give a byte-identical file and trace.
/// \pre `args` came from `parseSceneReplayArgs`; `base_map` is `resolveSceneMap(args.script.map_name)`;
///   `config` is `loadSceneConfig(args.script)` after `app::installLoadoutChoices()`;
///   `work_dir` exists and is writable.
/// \throws std::runtime_error `"match not live after <k_scene_preroll_max_ticks> ticks"` when the
///   pre-roll ends without the live phase; `"agent <i> could not be placed"` when `placeAgent`
///   refuses; whatever RecordingSession throws when the file cannot be created.
[[nodiscard]] SceneReplayResult runSceneReplay(SceneReplayArgs const& args, GameMap const& base_map,
                                               GameConfig const& config,
                                               std::filesystem::path const& work_dir);

}  // namespace unbound::tools
```

### Blast radius

| Changed file | Target | Dependents (`rdeps(//..., target)`) |
|---|---|---|
| `src/unbound/server/game_host.hpp/.cpp` | `//src/unbound/server:game_host` | 50 |
| `tools/scene_replay/*` | new | 0 |
| `scripts/dependency_rules.txt` | n/a | n/a |

The GameHost edit is step 1 and a commit of its own. It is additive (three members, one field, a roster tail that stays empty unless the new call runs), so the 50 dependents rebuild once and never change behaviour. Everything else lives in the new leaf package.

Size: 10 files (2 changed in server, 7 new in tools/scene_replay counting the script, the rules file), 2 modules plus the rules file, about 80 to 110 coder turns.

### Derived data

None.

- No serialized field changes, so the snapshot version, the kernel hash and the replay format version stay.
- No map, layout or table changes.
- Replays the tool writes are build-bound like every replay (STATUS: a snapshot bump invalidates recordings). The scene script is the source and the file is regenerated.

## Acceptance criteria

- `GameHost` has `setBotInput`, `setBotIdentity` and `placeAgent` with the Doxygen above. `roster()` lists bot identities after joiners in ascending id, and `changeMap` drops them.
- `bazel build //tools/scene_replay:scene_replay` succeeds. The demo script writes a `.ubreplay` and exits 0.
- For the probe scene in ctf, `runSceneReplay`'s file has role server, fidelity high, the map stem, first record at 0 and last at `lastSceneTick × k_physics_tick_ns`, 0 orphan deltas, not truncated. Its first k_roster lists `[0 Alpha] [1 Bravo]`.
- Two `runSceneReplay` calls with equal inputs give byte-identical files and identical traces.
- For the probe scene, the trace's `agent`, `projectile` and `event` lines equal `stepScene`'s.
- The file holds no k_chat_line and no k_match_event (the pre-roll's ready line and countdown stay out).
- With `--viewer 0` the file has k_viewer records naming agent 0. Without `--viewer` it has none.
- Every refusal in `parseSceneReplayArgs`' list returns its exact message, and the main exits 2 for each.
- In every one of roam, ffa, tdm and ctf, the run reaches live and places every scene agent (no throw).
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests may live in `tools/scene_replay/` (with `data = ["//maps:all_ubdmaps"]` for runs on a catalogue map) and in `src/unbound/server/` for the GameHost members. The probe scene (Current state, Probe) is a ready-made fixture.

- **`GameHost::setBotInput`.** A bot of a pre-composed two-agent world given a move input moves on the next ticks and keeps moving on later ticks without a new call (coasting). The ego given `setBotInput` behaves as with `setLocalInput`. A second call before a tick replaces the first.
- **`GameHost::setBotIdentity`:**
  - After the call and one tick, the record feed has a k_roster whose entry for that id has the name and colours.
  - `roster()` order: ego first (named), then joiners, then bots ascending. Call ids 2 then 1 and the roster shows 1 before 2.
  - A second call replaces the first.
  - The scoreboard name (`k_stats` or `GameServer` name) follows.
  - After `changeMap` the bot entries are gone.
  - The precondition `agent_id != k_ego_agent_id` is undefined; do not test it.
- **`GameHost::placeAgent`.** A living bot placed at a new state is at that state's position in `state()` before the next tick and is stepped from it. The ego after `spectateLocal()` is refused by the spectator gate: `placeAgent(k_ego_agent_id, …)` returns false and the ego gets no body.
- **`parseSceneReplayArgs`:**
  - One case per numbered error in its list, with the exact message.
  - `--mode` and `--viewer` anywhere in argv, including between scene flags.
  - Repeated `--mode`: the last wins.
  - Default mode ctf.
  - Viewer boundaries: 0 and `agents.size() - 1` accepted; `agents.size()`, `-1` and `x` rejected.
  - Team boundary: team = team_count accepted, team_count + 1 rejected (ctf: 2 accepted, 3 rejected). In ffa and roam (team_count 0), team 1 is rejected.
  - A render-only flag (`--camera side`) parses and changes nothing in the options.
- **`sceneReplayRules`.** For each of roam, ffa, tdm, ctf: `warmup_s == 0`, every cap 3, and kind, team_count, scoring and score_limit equal `rulesFor(mode)`'s. Name relations; do not pin preset values.
- **`sceneAgentIdentity`.** Each of name, body and effect set versus unset, with the fallbacks (`botDisplayName` of the suit, FFFFFF, 00FFFF), alpha 255, ids 0.
- **`runSceneReplay`.** The criteria above; in particular:
  - The header fields.
  - The first and last record times against `lastSceneTick`.
  - The roster entries against `sceneAgentIdentity`.
  - k_viewer present exactly with `--viewer`.
  - No k_chat_line or k_match_event.
  - Byte identity of two runs.
  - Trace equality with `stepScene` for the probe scene.
  - Every one of the four modes completes.
  - A scene whose agent dies (the demo args) has a `DeathEvent` in the trace and stays dead (no agent line for it after the death).
- **Smoke.** Run the `scene_replay` binary (sh_test or a cc_test spawning it) with the demo args and `--out` in a temp dir: exit 0, the file exists, `replay::summarize` decodes it, and the binary's `--trace -` output equals `runSceneReplay`'s trace for the same args.
- **Do not test:**
  - the pre-roll tick count's value (only that the run goes live);
  - `k_scene_preroll_max_ticks` or `k_scene_replay_unix_s` values;
  - file sizes;
  - message counts beyond presence or absence;
  - preset tuning values.

## Playtest steps

P-REP-18 (outside the sandbox, a built tree):

1. `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`.
2. `tools/scene_replay/scenes/demo_a_crossfire.sh`, then `./play --replay generated/scene_replay/demo_a_crossfire.ubreplay`.

What to check:

- **Correct:**
  - The player opens following Alpha (light, team 1).
  - The spectator player list names Alpha and Bravo, not `bot_light` or `bot_medium`.
  - Bravo strafes left while Alpha's chaingun stream hits him.
  - At about 4.7 s Bravo dies and the event log reads Alpha killing Bravo with the chaingun.
  - Both ctf flags stand at their bases.
  - The keypad speed keys slow the fight to 25 % with the tracers and sounds slowed and pitched down; seek (Left/Right) and pause work.
- **Wrong:**
  - Bot names in the list or feed.
  - The agents start somewhere else than 6 m apart, which means the go-live respawn won.
  - No death.
  - A "forced ready" chat line or a countdown banner in the replay.

## Sequencing

1. **GameHost members** (`game_host.hpp/.cpp`): the three members, `m_bot_identities`, the roster tail and the `changeMap` clear. Build `//src/unbound/server/...`. Commit on its own.
2. **Args.** `tools/scene_replay/BUILD.bazel` with `:scene_replay_args`, `scene_replay_args.hpp/.cpp`, and the new edges in `scripts/dependency_rules.txt`. Build the target.
3. **Run.** `:scene_replay_run`, `scene_replay_run.hpp/.cpp`. Build.
4. **Main.** `:scene_replay` binary, `scene_replay.cpp`. Build. Run `scripts/dependency-graph.sh --check` and `unused_deps.py --check`.
5. **Demo.** `tools/scene_replay/scenes/demo_a_crossfire.sh` (executable).

Each step builds on its own. Step 1 touches `server/game_host.*`, which other plans may also edit; the other steps are disjoint from every open plan.

## Out of scope / follow-ups

The runway (each a plan of its own, in this order):

2. **PLAN-scene-staging** (draft):
   - `aim_lead:<i>` (intercept solve with the weapon's launch speed, inheritance and gravity, so rounds meet a moving target), with aim smoothing.
   - Staged start state: team scores, the match clock, carried flags.
   - An outcome digest of the trace (kills, hits, flag events per agent) for the authoring loop.
3. **PLAN-replay-capture** (draft): `./play --replay FILE --capture DIR` renders every frame at a fixed rate from a virtual clock, writes PNG frames and an offline WAV from the real mixer (Doppler and tape pitch included), then muxes with ffmpeg. Also a `video` HUD set.
4. **PLAN-replay-camera-track** (draft): a camera and time-remap track file evaluated over the replay's recording time (follow, orbit, world pose, FOV, slow-motion ramps), read by the player and by the capture.
5. **PLAN-clip-edit** (draft): an edit list to mp4 (cuts, titles, music bed) with ffmpeg.

Noticed, not in this runway:

- The replay presentation lacks the buckler flash stamps (issue 26-11-18-17). Scenes should avoid the buckler until it is fixed.
- The header stamp 0 shows the scene replays as 1970 in the replays tab. If that matters, a later plan passes a real stamp and drops byte identity.
