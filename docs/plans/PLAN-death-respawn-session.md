# PLAN-death-respawn-session: local play's death respawn and the refusal count in the session view

Status: ready
Branch: feature/death-respawn
Pair: normal
Backlog source: the developer's request of 2026-12-20, quoted in `docs/plans/PLAN-RUNWAY-death-respawn.md` (piece DR-2; decisions D2, D3).
Concept sources: guidance/unbound - gameplay.csv row "respawn (k-out),there is a bind for suiciding and respawning; ..." (unchanged).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

DR-1 made the host answer every human death in its own tick, with a held body or a `k_respawn_refused`.
This plan does the same for local play (whose session thread is its own server) and carries the answer to the shell: every session thread publishes how many times the local player got no body (`LocalPlayerView::respawn_refusals`), so the shell (DR-3) can open the spawn screen the moment a refusal comes instead of waiting on a timer.

## Scope

- In: a death respawn in the local session thread after each server tick; the refusal count in `LocalPlayerView`, set by the local, host and client threads and carried by the kill-cam spool; the client thread decoding `k_respawn_refused` (and stopping its spawn retry); counting a held-until-release body as "no body" for `LocalDeathTracker::observeBody` in all three threads.
- Out: the shell's use of the count (DR-3); the host's side (DR-1, done); the tutorial (its own respawn, untouched); networked spectating and replay threads beyond "the count stays 0".

## Current state

- `src/unbound/session/local_session.cpp`:
  - serves a `RespawnRequest` from the shell (line 437): tutorial picks go to the director; a spectator's or reserve-only request is swallowed; otherwise `last_spawn_state = respawn->initial_state`, constraint `session_constraint.clamped() ? clampedTo(respawn->slice) : freeHeading()`, `app::respawnLocalEgo(server, *respawn, constraint, bot_spawn_hold)`; a refusal goes out as `local_server_line(spawnRefusalLine(*refusal))`.
  - steps the server in two branches: the simulated-ping branch (`server.tick(&step_timing)`, line 666, then verdicts, loadouts and the snapshot send) and the direct branch (`server.tick(&step_timing, &server_debug)`, line 692).
  - `bot_spawn_hold = spawnHoldFromDelay(respawn_delay_s)` (line 150) is the session's hold.
  - after the tick: match events into `local_death.observe`, then `local_death.observeBody(worldHasAgent(server.state(), k_ego_agent_id))` (line 805).
- `src/unbound/session/local_respawn.hpp` `respawnLocalEgo`: returns the `SpawnRefusal` when `spawnRefusalFor` refuses; nullopt otherwise, also when `resetAgent`'s silent gates left the ego without a body.
- `src/unbound/session/host_session.cpp`: publishes `setForcedTeamMoves` (line 394); `local_death.observeBody(worldHasAgent(host.state(), k_ego_agent_id))` (line 479).
- `src/unbound/session/client_session.cpp`: the reliable/unreliable dispatch `switch (messageType(datagram))` (line 720); `spawn_retry` (`session/spawn_retry.hpp`) re-sends a non-reserve request while no Welcome came; `local_death.observeBody(session_view.current().local.has_body)` (line 1530).
- `src/unbound/session/live_spool.cpp` line 168: the kill-cam spool copies `live.local.forced_team_moves` into its view; every `LocalPlayerView` counter the shell compares across frames must be copied there, or the kill-cam view reads 0.
- `src/unbound/shell/session_datums.hpp` `LocalPlayerView` (around line 225): `forced_team_moves`, `mode_changes`, `spawn_release_ready`, `spawn_hold_left`.
- `src/unbound/session/session_view.hpp` `SessionViewBuilder::setForcedTeamMoves` (line 139) is the model setter (stored, applied on every later `setWorld`).
- `src/unbound/session/local_death.hpp` `LocalDeathTracker::observeBody`: a fresh body clears `ego_suicide_requested`. With DR-1 a death no longer leaves the agent bodiless, so without a change here a suicide request that never became a kill would outlive the life.
- Replay playback ignores message types it does not know (`replay/stream_memory.cpp` `default:`).

## Design

Modules: `//src/unbound/shell:session_datums` (one field), `//src/unbound/session` (`session_view`, `live_spool`, `local_death`, `local_session`, `host_session`, `client_session`). No new dependency edge (`session` already depends on `server`, `net`, `rules`).

- `LocalPlayerView::respawn_refusals` (u32, 0 by default): how many times the server gave the local player no body for a non-reserve spawn request or a death this session. Set through `SessionViewBuilder::setRespawnRefusals`, stored and applied on every later `setWorld` like `setForcedTeamMoves`; copied by the kill-cam spool.
- Local thread, death respawn: immediately after each `server.tick(...)` call (inside each branch, before verdicts, loadouts, snapshot send or anything else reads the tick), when no tutorial runs (`tutorial.director == nullptr`), the ego is not on `k_spectator_team` (`session_team`), the tick's `server.events().deaths` name `k_ego_agent_id` as a victim and the ego has no body in `server.state()`:
  - with `last_respawn` (new: the last `RespawnRequest` the loop served to `respawnLocalEgo`, set beside `last_spawn_state`): `again = *last_respawn` with `hold_until_release = true`; constraint as for a served request; `respawnLocalEgo(server, again, constraint, bot_spawn_hold)`. A refusal: `local_server_line(spawnRefusalLine(...))`, count +1. Nullopt but still no ego body: `local_server_line(std::string(k_respawn_round_line))` (DR-1, `rules/spawn_gate.hpp`), count +1. A body: `session_constraint = constraint` (and `client->setConstraintOverride` when networked), exactly as a served request.
  - without `last_respawn`: count +1.
  - The served-request path counts too: a refusal from `respawnLocalEgo` +1; nullopt with no ego body afterwards +1 with the round line.
- Host thread: every iteration publishes `setRespawnRefusals(host.localRespawnRefusals())` (DR-1).
- Client thread: `case MessageType::k_respawn_refused`: `decodeRespawnRefused` (the reason is not published; the server's line already says why), count +1, `setRespawnRefusals(count)`, `spawn_retry.clear()` (re-sending a refused request only draws the refusal again).
- `observeBody` in all three threads gets "a body that is not held until release": a new pure helper `app::bodyStartsLife(PlayerState const&)` in `local_death.hpp` is true unless `spawn.hold_until_release && live.vitals.spawn_hold_remaining_ns > 0`. Callers pass `has a body && bodyStartsLife(body)`. So a death answered by a held body reads as body gone, and the release as the fresh body that clears a stale suicide request, as a bodiless death and a re-spawn did before DR-1.

### Public API sketch

`src/unbound/shell/session_datums.hpp`, in `LocalPlayerView` after `mode_changes`:

```cpp
    /// \brief How many times the server gave the local player no body this session: a refused
    ///   non-reserve spawn request or a refused death respawn (no spawn on record, out of lives,
    ///   suit full, out of the round). The shell reacts when the value rises.
    /// \detail Published by the local, host and client thread mains
    ///   (SessionViewBuilder::setRespawnRefusals): local play and the host count their own
    ///   refusals of the ego (GameHost::localRespawnRefusals), a client counts the
    ///   k_respawn_refused messages it received. Never decreases within a session thread; 0 in
    ///   replays.
    std::uint32_t respawn_refusals = 0;
```

`src/unbound/session/session_view.hpp`:

```cpp
    /// \brief Sets `SessionView::local.respawn_refusals` now and on every later `setWorld`
    ///   (a body or none).
    void setRespawnRefusals(std::uint32_t count);
```

`src/unbound/session/local_death.hpp`:

```cpp
/// \brief Whether `agent` counts as a body for LocalDeathTracker::observeBody: false while it is
///   held until release (`spawn.hold_until_release` and `live.vitals.spawn_hold_remaining_ns >
///   0`, the body a death is answered with), true otherwise (a live body, a timed hold). Pure.
[[nodiscard]] bool bodyStartsLife(PlayerState const& agent);
```

`LocalDeathTracker::observeBody`'s Doxygen adds: "Callers pass whether the local agent has a body for which bodyStartsLife holds."

### Blast radius

- `//src/unbound/shell:session_datums` (133 dependents): one field; its own step.
- `//src/unbound/session:session_view` (65 dependents): one setter.
- Changed files: `shell/session_datums.hpp`, `session/session_view.{hpp,cpp}`, `session/live_spool.cpp`, `session/local_death.{hpp,cpp}`, `session/local_session.cpp`, `session/host_session.cpp`, `session/client_session.cpp`. Two modules, nine files, about 45 coder turns.

### Derived data

None.

## Acceptance criteria

- Local play (ffa, `bots = 2`): after the ego dies (suicide K, crater, killed by a bot), the session view of the death's tick has the ego with a body at its last pick, `state.spawn.hold_until_release` true and `spawn_hold_left` the session hold less the ticks since; `respawn_refusals` unchanged.
- Local play in the tutorial: a death gets no death respawn (the tutorial's own respawn path is unchanged).
- A local ego whose team is out of lives gets no body after its death, the refusal line in chat and `respawn_refusals` +1.
- A joined client that receives `k_respawn_refused` publishes `respawn_refusals` +1 and its armed spawn retry is cleared; a listen host's view carries `GameHost::localRespawnRefusals()`.
- While a kill-cam is shown, `respawn_refusals` in the published view equals the live value (the spool copies it).
- `bodyStartsLife` is false exactly for a held-until-release body with a hold above 0.
- A client recording that contains `k_respawn_refused` plays back as one without it.

## Test contract

- `bodyStartsLife`: live body (hold 0, flag false), timed hold (hold > 0, flag false), held for release (hold > 0, flag true) -> false, flag true with hold 0 -> true.
- `LocalDeathTracker`: a suicide request, a death answered by a held body (observeBody(false)), then the release (observeBody(true)) clears the request; the kill event in between clears it as before.
- `SessionViewBuilder::setRespawnRefusals`: survives `setWorld` with and without a body.
- Smoke 1 (local session thread through the shell's entry points, `StepShellTest`/session smoke style): ffa, spawn, suicide request, run to the tick after the death: the ego has a held-for-release body at the pick; send a release; live within two ticks after the hold ran out.
- Smoke 2 (host session with one joined client thread over loopback): the joiner dies; its client's published view shows the held body within one snapshot period plus the link delay, with no spawn request sent by the client after the death (count the client's `k_spawn_request` sends: unchanged). Then a k_lives setup at 0 lives: the client's `respawn_refusals` rises by one.
- Do not test: chat wording; the order of Welcome and snapshot on the client.

## Playtest steps

None in this piece (the shell still runs the old death flow until DR-3).

## Sequencing

1. `shell/session_datums.hpp`: the field (own commit; build `//...`).
2. `session/session_view.{hpp,cpp}` setter; `session/live_spool.cpp` copy; `session/local_death.{hpp,cpp}` helper and the observeBody callers' argument in the three threads.
3. `session/local_session.cpp`: `last_respawn`, the death respawn after both tick calls, the served-request counting, publishing the count.
4. `session/host_session.cpp` and `session/client_session.cpp`: publishing the count; the client's `k_respawn_refused` case.

After DR-1. Disjoint from DR-3's files except `shell/session_datums.hpp` (DR-3 edits only a comment there): run in order.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source (hold: `respawn_delay_s` through `spawnHoldFromDelay`).
- [x] Current state cited from code read at `50a713fc4`.
- [x] No probe needed.
- [x] No playtest step in this piece.
- [x] No issue opened or closed.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared header is its own step.
- [x] Simulation invariants untouched (the reset happens between ticks).
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
