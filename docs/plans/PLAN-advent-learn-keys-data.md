# PLAN-advent-learn-keys-data: replays publish each agent's recorded input

Status: ready
Pair: normal
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md` piece L-keys (first half); the developer's brief of 2026-12-10 ("make sure the keys pressed overlay is on and shows the keys").
Concept sources: none (video tooling; no game rule changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The learning videos show a bot's pressed keys in the `keymap` HUD overlay during replay captures. The keys are already in every `k_high` replay (each tick's applied `WorldInput`), but nothing reads them. This plan makes `ReplayReader` answer "which inputs did the server apply in the tick shown at time t" and has the replay publisher put them into the `SessionView`. The follow-up `PLAN-advent-learn-keys-hud.md` lights the overlay from them.

## Scope

- In:
  - `ReplayReader::inputsAt`: the applied inputs of the shown tick, with agent ids, and short edges (jump, dash, fire, reload) held for a window.
  - `SessionView::replay_inputs` and `SessionViewBuilder::setReplayInputs`.
  - `SpoolPublisher::publish` filling them on every replay publish (file playback, capture, live rewind).
- Out:
  - Any HUD or render change (next plan).
  - Recording more inputs, or a replay format change: the format stays as it is.
  - Client-file inputs: `k_own_controls` stays ignored.
  - An "enrich" run that adds inputs to `k_low` files.

## Current state

- `k_high` server recordings write, after each tick's world record, one input record (`k_input_key` / `k_input_delta`, payload `serializeWorldInput`) at the same recording time (`src/unbound/replay/recorder.hpp:37–46`, `recordServerTick`). Keys land every `k_keyframe_period_ticks` = 500 ticks (`replay/replay_format.hpp:62`); the records in between are byte deltas, rebuilt by `ChainDecoder::feed` (`replay/replay_codec.hpp:78–99`, `Chain::k_input`).
- `scene_replay` files are server `k_high` (`tools/scene_replay/scene_replay_run.cpp:168`, `:183`: `session.serverTick(host.state(), host.lastAppliedInput(), ...)`). Their record at recording time t is the world after scene tick t / 10 ms (`tools/scene_replay/scene_replay_run.hpp`, "The file").
- `WorldInput::agent_inputs` is parallel by index to the agents of the world **before** the step. `GameServer::tick` builds it in `m_world.agents` order, then steps and records (`src/unbound/server/game_server.cpp:929–975`). So for a k_high file, the input record at time T maps to the agents of the world record at T − 10 ms. A roster change made by the host between two ticks (join, reset) can break that mapping for one tick; the count check below catches the common case.
- `AgentInput` holds `controls` and `decisions`, a variant of `PlayerIntents` (a deciding agent: bots, scripted agents) or `std::vector<AgentAction>` (an authoring client) (`unbound/state/controls.hpp:228–273`). The scene script sets `fire_pressed` + `fire_held`, `jump_pressed`, `dash_pressed` and `reload_pressed` for one tick only (`tools/scene_viewer/scene_script.cpp:1259–1338`).
- `ReplayReader` skips input records (`replay/reader.cpp:102–105`; class doc `reader.hpp:32` "Input, own-controls records are ignored").
- `SpoolPublisher::publish` (`session/session_feed.cpp:304–413`) builds every replay frame. Its steps are documented in `session/session_feed.hpp` (around `:120–170`) and repeated in `session/replay_thread.hpp:30–64`. It is used by `replay_thread.cpp:119`, `replay_capture_feed.cpp:46` and `live_spool.cpp:176`.
- `SessionView` (`shell/session_datums.hpp:318–418`) has no input field; `SessionViewBuilder` setters replace one field each (`session/session_view.hpp`, e.g. `setAgentDebug`, `session_view.cpp:136`).
- Dependency rule: `shell` reads no replay target but `:status` (`scripts/dependency_rules.txt:606–608`), so the reader's type cannot appear in `SessionView`. The view gets its own two-field struct.

## Design

- **Modules:** `replay` (reader), `shell` (`session_datums.hpp` only), `session` (builder, publisher). No new dependency edge: `session_feed` already depends on `replay:playback` and `render:api`, and `session_datums` on `unbound/state` (add `//unbound/state:controls` to `:session_datums` if the header does not already reach `PlayerInputState` through a listed dep; `unused_deps.py` decides).
- **Reader:**
  - Index the input records in file order, the same way as the world segments: one segment per `k_input_key` plus the deltas after it.
  - `inputsAt` decodes at most the input segments its window touches and caches the last decoded input segment.
  - The cost per call is at most one segment decode (≤ 500 records) on a jump, then about 15 records per call at the default hold.
- **Edge hold:** `k_replay_input_edge_hold_ns` = 150 ms in `session_feed.hpp`. Engineering choice: a one-tick (10 ms) edge falls between 60 fps frames most of the time; 150 ms is 9 frames at 100 % speed and more on slowed captures.
- **Threads:** all on the replay/session thread that already calls the reader; the published vector is a fresh `shared_ptr<const>` like every other view vector.
- **No wire, map, snapshot or kernel change.**

### Public API sketch

`src/unbound/replay/reader.hpp`:

```cpp
/// \brief One agent's input as the server applied it in one recorded tick (`ReplayReader::inputsAt`).
struct RecordedAgentInput {
    std::uint64_t agent_id = 0;
    PlayerInputState input;
};

/// \brief The inputs the server applied in the tick shown at `t`, one per agent, with the short
///   edges of the last `edge_hold` held.
/// \detail
///   - The tick: `a` is the world record `worldAt(t)` takes as its `a` (the last world record
///     with time <= t, t clamped to [start, end]). The tick's input is the input record, rebuilt
///     along the input chain, whose time equals `a`'s. None (a k_low or client file, an orphan
///     input delta, no input at that time): empty result.
///   - Agent ids: entry i of that input belongs to agent i of the world record immediately before
///     `a` in time order (the world the tick stepped). Empty result when `a` is the first world
///     record or that world's agent count differs from the entry count. The result lists the
///     entries in that agent order.
///   - `input.controls` is the entry's controls. `input.intents`: copied from an entry that
///     decides (`PlayerIntents`). For an entry with an authored action list, `jump_pressed`,
///     `dash_pressed`, `fire_pressed` and `reload_pressed` are true when the list holds an action
///     of kind `k_jump`, `k_dash`, `k_fire` and `k_reload` respectively; every other intent is
///     default.
///   - Edge hold: each of those four edges is also true when an input record with time in
///     (a.time - edge_hold, a.time) has it in the entry of the same index (derived by the rule
///     above). Only records whose entry count equals the tick's count take part. No record later
///     than `a` takes part. `edge_hold == 0`: the tick alone. Levels (`controls`) are never held.
///   - After `append`, the result equals that of a reader constructed from all records at once.
/// \pre hasWorld(); edge_hold >= 0.
/// \throws std::runtime_error when an input or world record it must rebuild does not decode
///   (ChainDecoder::feed, deserializeWorldInput, deserializeWorldState).
[[nodiscard]] std::vector<RecordedAgentInput> inputsAt(NanosecondI64 t, NanosecondI64 edge_hold);
```

The class comment's "Input, own-controls records are ignored" becomes "own-controls records are ignored; input records feed `inputsAt`".

`src/unbound/shell/session_datums.hpp`:

```cpp
/// \brief One agent's recorded input in a replay (`SessionView::replay_inputs`).
struct ReplayAgentInput {
    std::uint64_t agent_id = 0;
    PlayerInputState input;
};

// in SessionView:
/// The inputs the server applied in the replay tick shown, one per agent (agent order of the
/// recording), short edges held for `k_replay_input_edge_hold_ns` (`SpoolPublisher::publish`,
/// `ReplayReader::inputsAt`). Empty on every live thread, in a replay without input records (k_low,
/// client files), on the first recorded tick and when the inputs do not decode.
std::shared_ptr<std::vector<ReplayAgentInput> const> replay_inputs =
    std::make_shared<std::vector<ReplayAgentInput> const>();
```

`src/unbound/session/session_view.hpp`:

```cpp
/// \brief Replaces `SessionView::replay_inputs` with a fresh shared_ptr over `inputs`.
void setReplayInputs(std::vector<ReplayAgentInput> inputs);
```

`src/unbound/session/session_feed.hpp`:

```cpp
/// \brief How long a replay keeps a recorded one-tick edge (jump, dash, fire, reload) in
///   `SessionView::replay_inputs`, ns. Engineering choice: a 10 ms edge falls between 60 fps
///   frames most of the time; 150 ms is nine frames at 100 % speed.
inline constexpr std::int64_t k_replay_input_edge_hold_ns = 150'000'000;
```

`SpoolPublisher::publish` gains one documented step, placed right after the world and presentation are decoded (step 1 of its list). Inside the same try block as `worldAt`, it calls `setReplayInputs` with `reader.inputsAt(p, k_replay_input_edge_hold_ns * ns)`, each entry copied into a `ReplayAgentInput`. When that try block throws, it calls `setReplayInputs({})`. The same step goes into the step list in `replay_thread.hpp`.

### Blast radius

| header | target | dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `shell/session_datums.hpp` | `//src/unbound/shell:session_datums` | 110 |
| `replay/reader.hpp` | `//src/unbound/replay:playback` | 88 |
| `session/session_view.hpp` | `//src/unbound/session:session_view` | 48 |
| `session/session_feed.hpp` | `//src/unbound/session:session_feed` | 41 |

- `session_datums.hpp` is the widest. It gets one struct and one defaulted field, in step 1 alone; no existing member changes.
- Size: about 9 files (four headers, three `.cpp`, at most two BUILD files, one doc-only header); three modules; about 70 coder turns.

### Derived data

None. No replay, snapshot or kernel format changes, and existing files are read as they are. The kernel identity hashes and `k_snapshot_format_version` are untouched.

## Acceptance criteria

- `reader.hpp` declares `RecordedAgentInput` and `inputsAt` with the contract above. The class comment no longer says input records are ignored.
- `SessionView::replay_inputs` exists and defaults to an empty vector; `SessionViewBuilder::setReplayInputs` replaces it.
- `SpoolPublisher::publish` sets `replay_inputs` on every call, empty when its decode try block throws. Its step list in `session_feed.hpp` and `replay_thread.hpp` names the step.
- `k_replay_input_edge_hold_ns` is defined once, in `session_feed.hpp`.
- No change to `replay_format.hpp`, `recorder.*`, `serialization.*` or `kernel_identity_test.cc` in the diff.
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` exit 0.

## Test contract

`ReplayReader::inputsAt` (unit, `src/unbound/replay/`; files built with `Recorder` in memory, as the existing reader tests do):
- **k_high server file, every tick recorded:**
  - At a time t between ticks, the result is the input of the world record before t, mapped to the ids of the world one record earlier.
  - With two agents and different held controls, each id gets its own controls (`move_*`, `jet_held`, `thrust_z`, `fire_held`, `view_yaw`).
- **Boundaries:**
  - t at or before `start()`: empty, since the first record has no previous world.
  - t past `end()`: the last tick's inputs.
  - t exactly on a record's time: that record's tick.
- **No inputs:** a k_low file, or a k_high file built with a null `applied_input`, gives empty at every t.
- **Count mismatch:** a tick whose previous world has one agent more than the input's entries gives empty for that tick.
- **Intents:**
  - A deciding entry's `jump_pressed` / `dash_pressed` / `fire_pressed` / `reload_pressed` are copied.
  - An authored entry with a `k_jump` and a `k_fire` action yields `jump_pressed` and `fire_pressed`, and nothing else among the intents.
- **Edge hold:**
  - An edge recorded at tick T is visible at T + 10 ms when `edge_hold` > 10 ms, and gone when `edge_hold` is 0.
  - With `edge_hold` = h, an edge h + 10 ms back is not visible and one h − 10 ms back is.
  - An edge recorded after `a` is never visible.
  - A held level (`jet_held`) is not extended by the hold.
- **Chain:** a file longer than one key period (> 500 ticks) answers correctly on both sides of an input key, and after a backwards jump.
- **append:** a reader built from part of the records, then appended the rest, gives the same results at the same times as one built from all.
- **Precondition violations:** `!hasWorld()` and negative `edge_hold` are undefined and not tested. A corrupt input delta throws `std::runtime_error`.

`SpoolPublisher::publish` (unit, `src/unbound/session/`):
- **On a k_high reader:** the published `replay_inputs` equal `inputsAt(position, k_replay_input_edge_hold_ns * ns)`, entry by entry.
- **On a k_low reader:** empty.
- **When the world decode throws:** empty.

Smoke (`//tools/scene_replay:` target next to the existing scene smoke tests):
- `runSceneReplay` a two-agent `roam` scene on a catalogue map, with agent 1 scripted `jet:500@100,thrust_z:u:500@100,move:f:500@100,jump@1000`.
- Open the file with `ReplayReader` and publish through `SpoolPublisher` into a `SessionViewBuilder`. Check:
  - at recording time 300 ms, agent 1's entry has `jet_held`, `thrust_z` > 0 and `move_forward`, and agent 0's has none of them;
  - at 700 ms, agent 1's entry has no `jet_held`;
  - at 1050 ms (inside the hold after the 1000 ms jump), agent 1 has `jump_pressed`.

Do not test the value of `k_replay_input_edge_hold_ns`, the segment cache, or decode counts.

## Playtest steps

None of its own: nothing is visible until `PLAN-advent-learn-keys-hud.md` lands, whose step covers both.

## Sequencing

1. `session_datums.hpp`: `ReplayAgentInput` and `SessionView::replay_inputs` (plus the BUILD dep if needed). Builds alone.
2. `reader.hpp/.cpp`: `RecordedAgentInput`, input segment index, `inputsAt`, class comment. Builds alone.
3. `session_view.hpp/.cpp`: `setReplayInputs`.
4. `session_feed.hpp/.cpp`: the constant, the publish step and its doc; `replay_thread.hpp` step list.

Disjoint from `PLAN-advent-learn-compose.md` (Python only), so the two can run in parallel. `PLAN-advent-learn-keys-hud.md` starts after this merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (`k_keyframe_period_ticks` 500 from `replay_format.hpp`, hold 150 ms engineering choice).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric or manoeuvre premise; the index mapping is read from `GameServer::tick`.
- [x] No playtest or issue ids; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`shell` keeps off `replay:playback`).
- [x] Blast radius filled in; the 110-dependent header is step 1 alone; about 9 files, three modules.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
