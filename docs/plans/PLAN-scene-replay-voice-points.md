# PLAN-scene-replay-voice-points: scene agents say voice calls; the trace prints score changes

Status: ready
Pair: low
Backlog source: docs/backlog/advent-19-scoring.md (piece 2 of `docs/plans/PLAN-RUNWAY-advent-19.md`)
Concept sources: none (tooling; no game rule or number changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 19's capper scenes need a bot that announces its grab ("VR4", "Grabbing in 20s") so the grab-clock multiplier applies and the offense timer box counts down. A second capper also needs to announce a route ("West to East in 40").
Every "+X" overlay in the video must equal the points the server credited, so the scene trace also prints each scoreboard score change.
This plan adds `--voice` to `scene_replay` and `score`/`voice` lines to its trace.

## Scope

- In:
  - `--voice <i>=<path>@<ms>`: agent i says the voice line at the canonical menu path (e.g. `VR4`) at scene time ms, through `GameHost::routeVoiceCall`, recorded in the replay like any said call.
  - `GameHost::routeVoiceCall` returns its verdict; a scripted call that is not said stops the run with an error.
  - Trace lines `voice <agent> <path>` and `score <agent> <score>`.
- Out:
  - Any voice, timer or HUD change; any change to how calls are admitted or rate-limited.
  - Points per action (the trace gives the scoreboard score; a scene plan derives the "X × Y" split from the role tables and pins the total).
  - `scene_viewer` support (a server concept; scene_viewer has no server).

## Current state

- `tools/scene_replay/scene_replay_args.hpp`: `SceneReplayOptions` and `parseSceneReplayArgs` (checks steps 1–17 after `PLAN-scene-replay-score-staging`, which this plan builds on: `options.roles` holds each `--role`, `modeLabel(options)` names the mode).
- `tools/scene_replay/scene_replay_run.cpp:277`: after each tick, `appendTrace(&result.trace, host.state(), host.events())`. The tests compare kernel lines only (`kernelLines` in `scene_replay_run_test.cc:138` keeps `agent`, `projectile` and `event` lines), or two runs' whole traces with each other.
- `src/unbound/server/game_host.hpp:758`: `void routeVoiceCall(std::uint64_t speaker, VoiceCall call)`. It drops a muted speaker's call, then `GameServer::admitVoiceCall` decides (`k_said`, `k_refused`, `k_rate_limited`; `game_server.hpp:714`). A said call goes to recipients and once to the record feed. Callers: `postLocalVoiceCall` and the joiner datagram path (`game_host.cpp:757`, `:1839`), both ignoring any result.
- `GameServer::acceptsVoiceCall` refuses role lines from a speaker whose role is not allowed (`voiceCallAllowed`), so a capper line needs `--role <i>=capper`. A said grab call sets `grabCallZero(speaker)`.
- `src/unbound/ui/voice_menu.hpp`: `stepVoiceMenu(path, key, available)` gives `VoiceMenuDescend`, `VoiceMenuSay{call}`, `VoiceMenuAct` or `VoiceMenuMiss`; `voiceMenuPath(call)` is the inverse ("VR4" is {k_grab_time, team, radio, time_step 4}; "VRWS4" a grab route). Target `//src/unbound/ui:voice_menu` (deps only `//unbound/game` leaves and `:voice_grid`).
- `GameHost::scores()` (`game_host.hpp:1183`): one `ScoreEntryData` per `stats()` row with `score = scoreboardScore`; the rows come in `StatsTable` (unordered map) order.
- `scripts/dependency_rules.txt`: `tools/scene_replay` may reach `tools/scene_viewer`, `server`, `replay`, `net`, `rules`, `world`, `config`, `game`, `state`, `route`; not `ui`.

## Design

- `tools/scene_replay` resolves each `--voice` path at parse time with `stepVoiceMenu` under the speaker's availability: `role` = `options.roles[i]` (else `k_flex`) when `modeHasRoles(options.mode)`, else nullopt; `vote`, `ready`, `own_ready` false.
  - Starting at "V", each later character is one step: every step before the last must be a `VoiceMenuDescend`, the last a `VoiceMenuSay`.
- New dependency edge `tools/scene_replay -> ui`, added to `scripts/dependency_rules.txt` under the scene_replay block with the comment `# --voice resolves a canonical voice-menu path to its call.` The target `//src/unbound/ui:voice_menu` is headless (scene_viewer's scene grammar already links it).
- The run calls `routeVoiceCall` between ticks, just before stepping the tick `at_ms / 10`. Several calls on one tick run in argv order.
- `routeVoiceCall` returns `GameServer::VoiceAdmissionKind`; a muted speaker counts as `k_refused`. The two existing callers keep ignoring it: no `[[nodiscard]]`, since ignoring it is right for a joiner's call.
- Trace, after the tick's `appendTrace` lines:
  - one `voice <agent> <path>` per said scripted call of that tick, in call order;
  - then one `score <agent> <score>` per row of `host.scores()` in ascending agent id, for every row on the first recorded tick, and afterwards for each row whose score differs from the last value printed for that agent (a row appearing for the first time counts as changed).

### Public API sketch

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief Routes `call` from `speaker`: the one entry for the host's own menu, a joiner's
///   k_voice_call and any program (scripted scenes). Returns what happened to it.
/// \detail (the existing text, unchanged, then:) Returns k_refused for a muted speaker's call
///   and for admitVoiceCall's k_refused, k_rate_limited for its k_rate_limited, k_said for
///   k_said.
/// \pre Called on the thread that ticks and polls this host.
GameServer::VoiceAdmissionKind routeVoiceCall(std::uint64_t speaker, VoiceCall call);
```

`tools/scene_replay/scene_replay_args.hpp`:

```cpp
/// \brief One `--voice <i>=<path>@<ms>`: agent `agent` says `call` (the leaf at `path`) on the
///   scene tick at_ms / 10.
struct SceneVoiceArg {
    int agent = 0;
    std::string path;  ///< canonical keys, root first, e.g. "VR4"
    VoiceCall call;    ///< the leaf's call, resolved at parse time
    std::int64_t at_ms = 0;
    friend bool operator==(SceneVoiceArg const&, SceneVoiceArg const&) = default;
};

struct SceneReplayOptions {
    // ... existing fields unchanged ...
    /// `--voice`, repeatable, in argv order.
    std::vector<SceneVoiceArg> voices;
};

/// \brief The call agent `agent`'s menu says at `path`, or nullopt.
/// \detail Availability: role = options.roles[agent] (k_flex without an entry) when
///   modeHasRoles(options.mode), else nullopt; no vote, no ready. `path` must start with 'V';
///   stepping each later character from the page so far (stepVoiceMenu) must give a
///   VoiceMenuDescend for every character but the last and a VoiceMenuSay for the last, whose
///   call is returned. Anything else (empty, "V" alone, a miss, an action leaf such as "VW", a
///   leaf before the end such as "VBSX") is nullopt. Pure.
[[nodiscard]] std::optional<VoiceCall> sceneVoiceCall(SceneReplayOptions const& options, int agent,
                                                      std::string_view path);
```

`parseSceneReplayArgs`' Doxygen adds `--voice` to step 1's "needs a value" list and a step 18 after step 17. For each `--voice <v>` in argv order:
- `<v>` not `<int>=<path>@<int>` with a non-empty path: `"invalid --voice '<v>'"`;
- the index outside [0, agents.size()): `"--voice: no agent <i>"`;
- the time not a multiple of 10 or above `lastSceneTick(script) * 10`: `"--voice: time <ms> is not a scene tick"`;
- `sceneVoiceCall` nullopt: `"--voice: '<path>' is not a line agent <i> can say in <mode>"`.

`runSceneReplay`'s Doxygen gains:
- Before stepping tick k, every `voices` entry with `at_ms / 10 == k`, in argv order: `routeVoiceCall(agent, call)`. Anything but k_said throws `std::runtime_error("agent <i>: voice '<path>' at <ms> ms was refused")`, or `"... was rate limited"`.
- The file holds one k_voice_line per said call, as routeVoiceCall records.
- The trace lines `voice` and `score` as in Design.
- The pass-through rule ("without route agents ...") holds for the kernel lines. `score` lines appear in every run.

### Blast radius

| header | target | dependents |
|---|---|---|
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 88 |
| `tools/scene_replay/scene_replay_args.hpp` | `//tools/scene_replay:scene_replay_args` | 10 |
| `tools/scene_replay/scene_replay_run.hpp` | `//tools/scene_replay:scene_replay_run` | 8 |

The `game_host.hpp` edit is one return type, in step 1 alone.
Size: 7 files (`game_host.hpp/.cpp`, `scene_replay_args.hpp/.cpp`, `scene_replay_run.hpp/.cpp`, `tools/scene_replay/BUILD.bazel`) plus `scripts/dependency_rules.txt`; two modules; about 40 coder turns.

### Derived data

None: no wire, sim or snapshot change. Advent scene scripts that grep traces see extra `score` lines; they match lines by prefix, so no script changes.

## Acceptance criteria

- `--mode ctf --map katabatic_ta --role 1=capper --voice 1=VR4@500` gives a file with one k_voice_line from agent 1 whose call is {k_grab_time, time_step 4}, and a trace with `voice 1 VR4` under the `tick` header of scene tick 50.
- `--voice 1=VR4@500` without `--role 1=capper` is refused at parse time with `"--voice: 'VR4' is not a line agent 1 can say in ctf"`; `--voice 1=VGS@505` with `"--voice: time 505 is not a scene tick"`.
- With `k_voice_rate_max_lines` (5) calls by one agent already said inside `k_voice_rate_window_ns` (30 s; both `unbound/game/voice_line.hpp`), one more makes the run throw `"agent 1: voice '<path>' at <ms> ms was rate limited"` on that call.
- A ctf scene in which agent 1 kills agent 2 prints `score 1 <n>` on the kill's tick, with n 10 higher than agent 1's previous `score` line when no role, base or spot points come with the kill (10 is ctf's per-kill weight, `scoreWeightsFor(k_captures)`).
- `scripts/dependency-graph.sh --check` passes with the new edge; `tools/merge_gate.sh --config=quiet` passes.

## Test contract

- `GameHost::routeVoiceCall`: returns k_said for an allowed call (and the record feed gets one k_voice_line), k_refused for a muted speaker and for a role line from flex, k_rate_limited for the call after `k_voice_rate_max_lines` said calls inside `k_voice_rate_window_ns`. The existing routing tests stay green.
- `sceneVoiceCall`:
  - classes: a basics leaf ("VBS"), a global leaf ("VGS"), a capper role leaf with a digit ("VR4") under `--role capper`, a grab route ("VRWS4") under capper;
  - nullopt for "", "V", "X", "VR4" without a role or under offense, "VW", "VBSX", a lowercase path, "VR4" in tdm.
- `parseSceneReplayArgs`: each step-18 refusal by its message; `at_ms` 0 accepted; `lastSceneTick × 10` accepted, one tick beyond refused; several `--voice` kept in argv order.
- `runSceneReplay`:
  - a said call lands in the file and the trace (`voice` line on its tick);
  - a refused or rate-limited call throws with its message;
  - `score` lines: on the first tick one per stats row in ascending agent id, later only on change; a kill raises the killer's score by the mode's kill weight;
  - two equal runs give equal traces and files.
- Smoke scenario: the first acceptance criterion's command through the `scene_replay` binary.
- Do not test: the voice rate constants, role point values, the grab-timing multiplier (owned by `rules/` tests).

## Playtest steps

None: tooling. The video plan's capture is where a human hears the call.

## Sequencing

1. `game_host.hpp/.cpp`: `routeVoiceCall` returns the verdict.
2. `scripts/dependency_rules.txt` edge, `tools/scene_replay/BUILD.bazel` dep `//src/unbound/ui:voice_menu` on `:scene_replay_args`, then `sceneVoiceCall`, `SceneVoiceArg`, `--voice` parsing and step 18.
3. `scene_replay_run.*`: the calls before each tick, the error, the `voice` and `score` trace lines.

Waits for `PLAN-scene-replay-score-staging` (same files). Disjoint from runway pieces 3 and 4.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (10 per ctf kill: `scoreWeightsFor`; tick = 10 ms).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise.
- [x] Playtest steps: none, with the reason.
- [x] No playtest or issue IDs; no "with tests" in coder steps.
- [x] The new edge `tools/scene_replay -> ui` is named and added to the rules file; no cycle (ui does not reach tools).
- [x] Blast radius filled in; the shared-header edit is step 1 alone.
- [x] Simulation invariants hold: calls are routed between ticks; no sim change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
