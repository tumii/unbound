# PLAN-session-split-7-local: local play's thread main into `session/local_session`, with the helpers the three threads share

Status: ready (starts after PLAN-session-split-6-thread-leaves is merged)
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; numbering (0 to 10) in PLAN-runway.md. Developer, 2026-11-05: plan 7 is a pure move; the local command executor becomes a tested function in a follow-up plan (7b).
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`runPhysicsThread` (local play, 718 lines) leaves `src/unbound/app/session.cpp` for `src/unbound/session/local_session.{hpp,cpp}`, with its local-only constants and helpers. The helpers it shares with the host and client threads become two small leaves:
- `correction_smoother`: `CorrectionSmoother` and `localAgentPositionMm`, shared with the client;
- `session_agent`: `worldHasAgent`, `duelSpawnState` and `toAgentIdentity`, shared by all three.

After this plan `session.cpp` holds only the host and client mains and the live spool. A change to local play no longer rebuilds or loads the networked threads. Plan 7 of the session split.

## Scope

- In:
  - New `session/correction_smoother.{hpp,cpp}` (`:correction_smoother`): `CorrectionSmoother`, `localAgentPositionMm`.
  - New `session/session_agent.{hpp,cpp}` (`:session_agent`): `worldHasAgent`, `duelSpawnState`, `toAgentIdentity` (public); `identityColor` (file-local).
  - New `session/local_session.{hpp,cpp}` (`:local_session`):
    - public: `runPhysicsThread` and `tutorScoreRow`, with their Doxygen from `session.hpp`;
    - file-local: `k_simulated_ping_ms`, `k_tick_budget_warn_fraction`, `k_tick_budget_warn_us`, `k_tick_budget_warn_interval_ns`, `localCommandPlayers`, `scoresFromServer`, and a `k_tick_ns` alias.
  - `session.cpp` and `session.hpp` lose the moved code; `main.cpp` and `session_test.cc` gain one include line each.
  - BUILD; rules `session -> client`, `session -> tutorial`.
- Out:
  - Any change inside `runPhysicsThread`'s body: the local command executor stays a lambda (plan 7b); the empty swallow branch stays.
  - The host and client mains, `LiveSpool`, `publishLiveOrSpooled`, `connectRefusalFor`, `joinRefusalText`, `spawnRequestFor`, `k_live_buffer_name` (plans 8 and 9).
  - A parameter struct for `runPhysicsThread`.
  - Behaviour changes.
  - Docs (orchestrator).

## Current state

At `main` 81a4b59 (session-split 0 to 5 merged), with PLAN-session-split-6-thread-leaves' result assumed: `live_profile`, `step_timing_scopes`, `local_death`, `local_respawn` are `//src/unbound/session:` targets and `app:session` depends on no other `app` target. `src/unbound/app/session.cpp` has 2790 lines; line numbers are at 81a4b59 (plan 6 changes only include lines).

- **First anonymous namespace (l.86-487):**
  - l.88-89: comment "---- Session tuning (hand-edited between sessions; folding these into GameConfig is tracked in ISSUE 26-07-03-00) ----";
  - l.91-92: `k_tick_ns = 10'000'000` and `static_assert(k_tick_ns == k_physics_tick_ns);`;
  - l.94-108: the simulated-ping comment and `k_simulated_ping_ms = 60`;
  - l.110-120: the tick-budget comments, `k_tick_budget_warn_fraction`, `k_tick_budget_warn_us`, `k_tick_budget_warn_interval_ns`;
  - l.122-130: `localAgentPositionMm`, with a `//` comment;
  - l.132-183: `class CorrectionSmoother`, with `//` comments: `onCorrection`, `decay`, `reset`, `offsetMm`; private `k_decay_per_tick = 0.85` and `k_snap_mm = 2000.0`;
  - l.185-195: `connectRefusalFor`, `joinRefusalText` (client only);
  - l.197-208: `localCommandPlayers` (`\brief`);
  - l.210-486: `k_live_buffer_name`, `LiveSpool`, `publishLiveOrSpooled` (host and client).
- **Namespace scope:**
  - l.489 `tutorScoreRow` (declared in `session.hpp` l.379-381);
  - l.493 `spawnRequestFor` (client);
  - l.505 `worldHasAgent`;
  - l.510-523 `duelSpawnState` with a `//` comment. Its comment names "app/duel_spawn.hpp"; the header is `ui/duel_spawn.hpp`.
  - l.525-539 `static identityColor` and `static toAgentIdentity` (`\brief` each);
  - l.541-556 `static scoresFromServer` (`//` comment);
  - l.558-559 `// ISSUE 26-08-04-07 ...` and `// ISSUE 26-09-30-43 ...`, then l.560-1277 `runPhysicsThread`. Inside it: `ISSUE` links 26-11-03-18, 26-10-25-14, 26-11-03-14 (above the local executor's `if (command.mode) {`) and 26-10-21-06.
- **Uses at 81a4b59**, counted per region (helpers above l.560, local l.560-1277, host l.1278-1662, client l.1663-):

  | Name | Local | Host | Client |
  |---|---|---|---|
  | `k_tick_ns` | 6 | 1 | 7 |
  | `k_simulated_ping_ms` | 4 | 0 | 0 |
  | `k_tick_budget_warn_us` | 2 | 0 | 0 |
  | `k_tick_budget_warn_interval_ns` | 1 | 0 | 0 |
  | `localAgentPositionMm` | 2 | 0 | 2 |
  | `CorrectionSmoother` | 1 | 0 | 1 |
  | `localCommandPlayers` | 1 | 0 | 0 |
  | `tutorScoreRow` | 1 | 0 | 0 |
  | `worldHasAgent` | 2 | 2 | 1 |
  | `duelSpawnState` | 1 | 1 | 1 |
  | `toAgentIdentity` | 1 | 2 | 2 |
  | `scoresFromServer` | 1 | 0 | 0 |
  | `connectRefusalFor`, `joinRefusalText`, `spawnRequestFor` | 0 | 0 | used |
  | `LiveSpool`, `publishLiveOrSpooled` | 0 | used | used |

- **Package edges:**
  - `runPhysicsThread` uses `GameClient` and `LoopbackLink`, the tutorial director (`tutorial::TutorialChannels`, `notePick`, `beforeTick`, `afterTick`, `view`, `takeTutorLines`, `tutorial::k_tutor_agent_id`), `handleChatOrCommand` (server), `teamDisplayName` (world), and the session leaves.
  - The rules file has no `session -> client` or `session -> tutorial` line. MAP.md l.25 says "tutorial <- app only". No structural assertion enforces it; `app:session` already depends on `tutorial:channels` and `tutorial:course`.
- **`src/unbound/app/session.hpp` (383 lines):**
  - header comment l.41-47 names "k_simulated_ping_ms, client lead, ... live at the top of session.cpp";
  - `runPhysicsThread` Doxygen and declaration l.62-158; its brief says "(with the simulated-ping client path, see session.cpp)";
  - `tutorScoreRow` l.379-381.
- **Callers of `runPhysicsThread`:** `main.cpp` l.905; `session_test.cc` in `JoinFunnelBypassRegressionTest.LocalPlay*` (4 tests), `RunPhysicsThreadTimeScaleTest`, `RunPhysicsThreadProfileTest`, `RunPhysicsThreadPouchTest`. `TutorScoreRowTest` tests `tutorScoreRow`. `session_test.cc` has 37 tests; 26 lines name the host or client mains.

## Design

- **Targets** in `src/unbound/session/BUILD.bazel`, each public, deps exactly what their files include (plus what the compiler or `unused_deps.py` adds):
  - `correction_smoother`: `//unbound/common:vec3`, `:units`, `//unbound/state:world`, `:agent`.
    - BUILD comment: "# Render-side easing of a predicted ego's snapshot corrections, and the ego's render position it measures."
  - `session_agent`: `//src/unbound/shell:session_datums` (`PlayerIdentity`), `//src/unbound/ui:duel_spawn`, `//src/unbound/net:messages` (`MatchStateData`, `net/messages.hpp` l.224), `//unbound/game:game_mode`, `//unbound/state:agent_identity`, `:world`.
    - BUILD comment: "# What every session thread main reads about its local agent: body present, promotion-spawn state, identity."
  - `local_session`: every target the moved code includes, among them:
    - `:correction_smoother`, `:session_agent`, `:local_death`, `:local_respawn`, `:live_profile`, `:step_timing_scopes`;
    - `:session_view`, `:session_feed`, `:session_sounds`, `:session_world`, `:command_rules`, `:request_cursor`, `:mine_sound_edges`, `:voice_feed`, `:sound_feed`, `:session_tuning`;
    - `//src/unbound/client:game_client`, `//src/unbound/net`, `//src/unbound/server:game_server`, `:chat_commands`, `:bot_roster`;
    - `//src/unbound/tutorial:channels`, `:course`;
    - `//src/unbound/world:map_catalog`, `:team_palette`;
    - `//src/unbound/shell:session_datums`, `:time_scale`, `:spawn_hold`;
    - `//src/unbound/sync:latched_input_buffer`, `//src/unbound/audio:sound_queue`, `//unbound/profile:thread_profile`.
    - BUILD comment: "# Local play's thread main: the in-process authoritative GameServer, optionally rendered through a predicting GameClient over a simulated-ping LoopbackLink."
- **Moved text.**
  - Bodies keep their text; the `ISSUE` lines move with the code they stand beside.
  - The `//` comments above `localAgentPositionMm`, `CorrectionSmoother`, `duelSpawnState` and `scoresFromServer` become the sketch's Doxygen.
  - The `//` comments inside `CorrectionSmoother` member bodies stay. The member-level `//` comments above `onCorrection` and `decay` become `\brief`s.
  - `CorrectionSmoother`'s two constants become public `static constexpr` members, so a test can relate to them; their values and comments are unchanged.
  - `local_session.cpp`'s anonymous namespace starts with `// ISSUE 26-07-03-00 Move session tuning constants into GameConfig` and `constexpr std::int64_t k_tick_ns = k_physics_tick_ns;`. The alias keeps the six `k_tick_ns` uses in the moved body verbatim. Then come the moved constants with their comments, `localCommandPlayers` and `scoresFromServer` (the latter loses `static` inside the anonymous namespace).
- **`session.cpp`:**
  - Delete the moved definitions.
  - Keep the tuning block's heading comment and `k_tick_ns`, which the host and client still use.
  - Include `session/correction_smoother.hpp` and `session/session_agent.hpp`.
  - Drop the includes only the local thread needed.
- **`session.hpp`:**
  - Delete `runPhysicsThread` and `tutorScoreRow` with their Doxygen.
  - Header comment l.44-47 becomes "... Session tuning constants (k_simulated_ping_ms in session/local_session.cpp, the client lead at the top of session.cpp, k_snapshot_hz in session/session_tuning.hpp); folding them into GameConfig is tracked in ISSUE 26-07-03-00."
- **`local_session.hpp`:** `runPhysicsThread`'s Doxygen moves verbatim, except that its `\brief`'s "(with the simulated-ping client path, see session.cpp)" becomes "(with the simulated-ping client path, see local_session.cpp)".
- **`main.cpp` and `session_test.cc`:** each adds `#include "src/unbound/session/local_session.hpp"`; `app:main` and `app:session_test` gain `//src/unbound/session:local_session`.
- **Rules:** `scripts/dependency_rules.txt`, `session` block: `session -> client`, `session -> tutorial`.

### Public API sketch

```cpp
// src/unbound/session/correction_smoother.hpp

/// \brief The render position (toRenderVec3i) of the agent `id` in `world`, or nullopt when it
///   has no body there (unspawned or dead): what a snapshot correction moved is measured with it.
[[nodiscard]] std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id);

/// \brief Render-side easing of a predicted ego's snapshot corrections: an offset added to the
///   published ego position only, so a misprediction's fix lands over about 100 ms instead of
///   as a snap. The simulation state is never touched.
/// \detail A fresh smoother has offset {0, 0, 0}.
class CorrectionSmoother {
   public:
    /// \brief Per-tick factor the remaining offset shrinks by (about a 60 ms half-life at
    ///   100 Hz).
    static constexpr double k_decay_per_tick = 0.85;
    /// \brief An offset longer than this (mm) is a teleport (respawn, rejoin), not a
    ///   misprediction.
    static constexpr double k_snap_mm = 2000.0;

    /// \brief Adds `before_mm - after_mm` (the ego's render positions around one reconcile) to
    ///   the offset. When the summed offset is longer than k_snap_mm, the offset becomes zero
    ///   instead.
    void onCorrection(Vec3i const& before_mm, Vec3i const& after_mm);
    /// \brief Once per published tick: multiplies the offset by k_decay_per_tick; an offset
    ///   shorter than 1 mm afterwards becomes zero.
    void decay();
    /// \brief Sets the offset to zero.
    void reset();
    /// \brief The offset, each axis rounded to the nearest mm (std::llround).
    [[nodiscard]] Vec3i offsetMm() const;

   private:
    double m_x = 0.0;
    double m_y = 0.0;
    double m_z = 0.0;
};
```

```cpp
// src/unbound/session/session_agent.hpp

/// \brief Whether some agent of `world` has `agent_id` (a body is present).
[[nodiscard]] bool worldHasAgent(WorldState const& world, std::uint64_t agent_id);

/// \brief The spawn decision the ladder's promotion leaves to the client (ui/duel_spawn.hpp),
///   from the state each session thread holds: `{round-based life of state.mode, local_team,
///   has_body, state.phase, state.round_index, has_confirmed_spawn}`.
/// \detail `has_confirmed_spawn` is whether the join funnel has ever produced a real spawn this
///   session (see DuelSpawnState): whether the caller holds a funnel-confirmed spawn to replay,
///   not just any default.
[[nodiscard]] ui::DuelSpawnState duelSpawnState(MatchStateData const& state,
                                                std::uint8_t local_team, bool has_body,
                                                bool has_confirmed_spawn);

/// (moved, Doxygen unchanged) `identity` as the AgentIdentity of `agent_id` ...
[[nodiscard]] AgentIdentity toAgentIdentity(PlayerIdentity const& identity,
                                            std::uint64_t agent_id);
```

```cpp
// src/unbound/session/local_session.hpp
/// (runPhysicsThread moved from app/session.hpp, Doxygen unchanged but for the one path)
void runPhysicsThread(/* parameters unchanged */);
/// (tutorScoreRow moved from app/session.hpp, Doxygen unchanged)
[[nodiscard]] PlayerScore tutorScoreRow();
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `app/session.hpp` (two declarations removed, one comment edit) | `app:session` | 5 (`main`, `session`, `session_test`, the two `dist` targets) |
| three new session headers | new targets | `app:session`, `app:main`, `app:session_test` |

- Size: 13 files: 6 new, `session/BUILD.bazel`, `app/session.cpp`, `app/session.hpp`, `app/main.cpp` (one line), `app/session_test.cc` (one line), `app/BUILD.bazel`, `scripts/dependency_rules.txt`. Modules: `session`, `app`.
- About 45 to 60 coder turns: one 718-line block plus 120 lines of helpers, and the dependency list.

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md `### session`: add `local_session.hpp`, `correction_smoother.hpp`, `session_agent.hpp`.
- MAP.md l.25: "tutorial <- app only" becomes "tutorial <- app, session".
- The `session` dependency line gains `client` and `tutorial`.
- The `app` Session bullet: `session.hpp` holds the host and client mains.

## Acceptance criteria

- The three headers declare the sketch's names with its Doxygen. `CorrectionSmoother::k_decay_per_tick` and `k_snap_mm` are public. `identityColor`, `localCommandPlayers`, `scoresFromServer` and the four local constants are not in any header.
- None of the moved names is defined in `src/unbound/app/session.cpp` or declared in `session.hpp`. `k_tick_ns` and its `static_assert` remain in `session.cpp`.
- `runPhysicsThread`'s body in `local_session.cpp` equals the original in `git show main:src/unbound/app/session.cpp` character for character. So do each moved helper body and member body.
- `grep -n 'ISSUE 26-11-03-14\|ISSUE 26-11-03-18\|ISSUE 26-10-25-14\|ISSUE 26-10-21-06\|ISSUE 26-08-04-07\|ISSUE 26-09-30-43' src/unbound/session/local_session.cpp` shows all six. None remains in `src/unbound/app/session.cpp`.
- `scripts/dependency_rules.txt` has `session -> client` and `session -> tutorial`.
- `bazel build //...`, `tools/run_tests.sh` (all existing `session_test` suites unchanged), `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.
- In the coder's commits, `session_test.cc` and `main.cpp` change by one include line each, plus `main.cpp`'s target deps.

## Test contract

- **Moved suites:** new `src/unbound/session/local_session_test.cc` (`cc_test(name = "local_session_test")`, with the `data` the moved tests need; never `//src/unbound/app:*`).
  - Move `RunPhysicsThreadTimeScaleTest`, `RunPhysicsThreadProfileTest`, `RunPhysicsThreadPouchTest`, `TutorScoreRowTest` and the four `JoinFunnelBypassRegressionTest.LocalPlay*` tests out of `app/session_test.cc` with bodies unchanged.
  - Copy the fixtures they share with suites that stay.
  - Drop the include line the coder added to `session_test.cc` once nothing there needs it.
- **`correction_smoother_test.cc`:**
  - Fresh offset is zero.
  - A correction of (before − after) = (30, −40, 0) mm gives offsetMm (30, −40, 0).
  - Two corrections sum.
  - A correction whose summed length is above `k_snap_mm` gives zero; one at length `k_snap_mm − 1` mm keeps it.
  - `decay` multiplies the offset by `k_decay_per_tick` (compare to the rounded product).
  - Repeated `decay` reaches exactly zero after finitely many calls, and once zero stays zero.
  - An offset of length just under 1 mm after a decay becomes zero.
  - `reset` zeroes.
  - `offsetMm` rounds half away from zero (llround), each axis on its own.
  - `localAgentPositionMm`: the agent's render position when present; nullopt for an absent id and for an empty world.
- **`session_agent_test.cc`:**
  - `worldHasAgent`: true for a present id, false for an absent one and for an empty world.
  - `duelSpawnState`: for one round-based mode and one non-round-based mode (picked by `rulesFor(mode).life`, not by name), each field equals its input. `round_based` follows the mode.
  - `toAgentIdentity`: the name, uid and agent id carry over; each colour channel is the int cast to a byte, alpha 255; channels 0 and 255 are kept.
- Do not test: the values of `k_decay_per_tick` or `k_snap_mm`, `k_simulated_ping_ms`, or the tick-budget warning (console output).

## Playtest steps

None (no behaviour change).

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. **`correction_smoother` and `session_agent`.** Move the five helpers into their leaves; `session.cpp` includes them; `app:session` deps.
2. **`local_session`.**
   - Move `runPhysicsThread`, `tutorScoreRow`, the local-only constants and helpers, the alias, and the six `ISSUE` lines.
   - Delete the declarations from `session.hpp`; add the `main.cpp` and `session_test.cc` include lines and deps.
   - Rules: `session -> client`, `session -> tutorial`.
3. **Tidy.** Drop the includes and deps of `session.cpp`, `session.hpp` and `app:session` that only the local thread used.

Parallel runs:
- Runs alongside anything that does not edit `session.cpp`, `session.hpp` or `main.cpp`'s include block.
- Not alongside another session-split plan.

## Out of scope / follow-ups

- **Plan 7b, session-split-7b-local-commands** (developer's choice):
  - `execute_local_command` and the lambdas it calls (`local_server_line`, `rebuild_local_world`, `add_local_bots`, `force_local_move`) become a function over a `LocalCommandTarget`, the twin of `HostCommandTarget`;
  - tests for the mode branch and local play's vote answers close issue 26-11-03-14.
  - It edits only `local_session.cpp`, so it may run alongside plan 8 (host, `session.cpp`).
- Plans 8 to 10 (PLAN-runway.md).
- Issue 26-11-05-10 (a bot added after a batched `/mode` may get a missing team) lives in `session/host_commands.cpp`. The local executor's `add_local_bots` has the same shape; plan 7b should check it against the same issue.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No pointer or precondition parameters in the new leaves.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (The `CorrectionSmoother` sentences were read against l.140-183: summed offset, snap after summing, decay then a threshold of length squared below 1, llround per axis.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (`std::llround` rounds half away from zero.)
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None of the first kind.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle. (`session -> client`, `session -> tutorial`; neither reaches `session`. MAP's "tutorial <- app only" is prose, updated by the orchestrator; no assertion enforces it.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (13 files.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
