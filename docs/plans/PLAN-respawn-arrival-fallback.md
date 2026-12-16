# PLAN-respawn-arrival-fallback: a re-spawn that never arrives opens the spawn screen

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-16.md ("Spawn funnel bug confirmed: if you do something wrong after you died (I think clicking during the zoomout phase triggers it, but it might not be the only condition, multiple people had it) you get stuck at some camera position (on dangerous crossing it is under the map, on arx it is inside some box,...) and cannot spawn; going via M resolves it. Scrutinize the spawn funnel!")
Concept sources: none (shell flow).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player who died must never sit in play without a body and without a way back except M. Today any re-spawn the shell published that never turns into a body (refused, lost, or dropped by the server) leaves the K/M prompt up forever and K only latches a release that never comes. After this plan the shell gives up on such a re-spawn after 2 s and opens the spawn screen with the remembered spot, exactly what M does today.

## Scope

- In: a bodiless-wait timeout in `updateDeath` (`shell/death.{hpp,cpp}`) that opens the spawn screen; closing ISSUE 26-10-03-07 (its only item (a) is this defect) and its two code links.
- Out: why the server did not deliver the body on dangerous_crossing / arx (no reproduction exists; a server-side refusal signal in the session view is a follow-up). K during the zoom-out issuing a second suicide (parked in `PLAN-respawn-zoom-funnel.md`). Where the camera sits during the at most 2 s wait (it shows the default pose at the world origin, "under the map"; see follow-ups).

## Current state

Probe `probes/funnel-camera-fov-1/` (BASE `e553d1e7d`, all sanity lines held: K on a release-ready held body gives a spawn-release request) drove `stepShell` in local mode through alive -> crater/suicide/killed death -> zoom-out -> left click at 112 ms or 1200 ms -> K, with the held body arriving at 304 ms, 800 ms or never:

- Every case where the held body arrives recovers: K (or a click once `killcam_skip_allowed`) issues the spawn release. A click before the skip delay is swallowed (`req[]`, zoom continues).
- The body never arriving is stuck with and without a click (F4, F5 identical): after K, `app=play zoom=0 await=1 inflight=1 pub=1 latch=1 egoworld=0`, no request, no spawn screen, to the end of the run (4 s).
- So the click is not the trigger; the trigger is a published re-spawn that never becomes a body. The camera then draws the bodiless default pose (world origin), which matches "under the map" on dangerous_crossing and "inside a box" on arx.

Code (read at `e553d1e7d`):

- `shell/death.cpp` `updateDeath`, last block of the body/no-body chain: the spawn screen opens only when `!state.awaiting_respawn && !state.automatic_respawn_in_flight` (plus not tutorial, in play, not watching, no kill-cam, grace, zoom or crater zoom). `awaiting_respawn` and `automatic_respawn_in_flight` are cleared only by a live body (`armor > 0`), by `waiting_turn`, by `forgetSpawnPicks` or by the next publish (`noteRespawnPublished`).
- `shell/funnel.hpp` RespawnKey: while waiting with no body held it latches `spawn_release_latched`; the latch lapses only when nothing is held or in flight.
- `KillCamMapKey` in `applyDeathCommand` is the M recovery: `openSpawnScreen` then `funnel.reopen_with_spot = ui::reopenWithSpot(funnel.join_funnel, funnel.remembered_spawn.has_value())`.
- ISSUE 26-10-03-07 (`docs/issues/low-26-10-03-07-spawn-loop-killcam-fixes.md`): item (a) "A held re-spawn that the server refuses ... leaves the K/M prompt up with an empty timer, and K latches a release that never comes ... Done when a refused re-spawn clears the prompt and the latch in every mode." Links: `shell/death.hpp` (DeathState Doxygen) and `shell/session_datums.hpp` (SessionView Doxygen).

## Design

Module: `//src/unbound/shell:death` only (death.hpp, death.cpp). No new dependency edge, no wire, sim or config change.

- New constant in `shell/death.hpp`: `inline constexpr std::int64_t k_respawn_arrival_timeout_ns = 2'000'000'000;` Engineering choice: a networked re-spawn arrives within RTT + the host's spawn-request spacing (`k_spawn_request_min_interval_ns` = 250 ms, `server/game_host.hpp`); 2 s covers an RTT of 1.5 s and stays short enough that a player does not give up.
- New field `std::optional<std::int64_t> bodiless_wait_since_ns;` in `DeathState`.
- In `updateDeath`, the final `else if` that opens the spawn screen gains a sibling for the waiting case. Exactly: let `stalled` = not `session.tutorial_active`, `screen.app_mode == k_playing`, `(state.awaiting_respawn || state.automatic_respawn_in_flight)`, not watching, no kill-cam on, no grace, no crater zoom waiting (a running zoom-out counts: the probe shows it never ends by itself without a body), and the view has no body and is not `waiting_turn`. When `stalled`: set `bodiless_wait_since_ns` to `in.now_ns` if unset; when `in.now_ns - *bodiless_wait_since_ns >= k_respawn_arrival_timeout_ns`: clear `awaiting_respawn`, `automatic_respawn_in_flight`, `spawn_release_latched`, `bodiless_wait_since_ns`; `openSpawnScreen(state, screen, funnel)`; `funnel.reopen_with_spot = ui::reopenWithSpot(funnel.join_funnel, funnel.remembered_spawn.has_value())`; print one line `[funnel] the re-spawn did not arrive within 2 s -- spawn screen opened`. When not `stalled`: reset `bodiless_wait_since_ns`.
- `forgetSpawnPicks` also resets `bodiless_wait_since_ns`.
- Delete `/// \todo ISSUE 26-10-03-07 ...` from `death.hpp` and `session_datums.hpp` and the issue file.

### Public API sketch

```cpp
/// \brief How long the shell waits in play, bodiless, for a published re-spawn before it gives
///   up and opens the spawn screen.
inline constexpr std::int64_t k_respawn_arrival_timeout_ns = 2'000'000'000;

struct DeathState {
    // ... existing fields ...
    /// When the current bodiless wait for a published re-spawn began (see updateDeath); unset
    /// while no such wait runs.
    std::optional<std::int64_t> bodiless_wait_since_ns;
};
```

`updateDeath` Doxygen, the bullet "A body sets had_real_spawn. ..." gains after "the spawn screen opens.":

```
///     Else, outside a tutorial, in play, with a respawn awaited or in flight
///     (awaiting_respawn or automatic_respawn_in_flight), no body, not waiting, not watching and
///     no kill-cam, grace or waiting crater zoom (a running zoom-out counts: without a body it
///     never ends by itself): the first such frame sets
///     bodiless_wait_since_ns to in.now_ns; a frame at or past bodiless_wait_since_ns +
///     k_respawn_arrival_timeout_ns clears awaiting_respawn, automatic_respawn_in_flight,
///     spawn_release_latched and bodiless_wait_since_ns, opens the spawn screen
///     (openSpawnScreen) and sets funnel.reopen_with_spot to ui::reopenWithSpot(join_funnel,
///     whether a spot is remembered), as the map key does. Any frame outside that state clears
///     bodiless_wait_since_ns, so the 2 s count only consecutive such frames (a kill-cam, a grace
///     or a waiting crater zoom restarts it). openSpawnScreen ends a running zoom-out.
```

`forgetSpawnPicks` Doxygen: add `bodiless_wait_since_ns` to the fields it clears.

### Blast radius

`//src/unbound/shell:death`: 20 dependents. Changed files: `shell/death.hpp`, `shell/death.cpp`, `shell/session_datums.hpp` (one comment line; `//src/unbound/shell:session_datums`), the issue file deleted. One module, about 20 coder turns.

### Derived data

None (no wire, snapshot, kernel or map data).

## Acceptance criteria

- In local play, a suicide or crater death that publishes the held re-spawn and a view that never gets a body: the first frame at or past the first stalled frame + 2 s is on `k_birds_eye_select_spawn`, the zoom-out ended, `reopen_with_spot` as M would set it; the frame before it is still `k_playing`. This holds with and without a click or K during the wait.
- A held body arriving before the timeout never opens the spawn screen (F0-F3 recover as today).
- A kill-cam, the kill-cam start grace or a crater zoom waiting for its replay never counts toward the 2 s; a running zoom-out does.
- A shootout player waiting for the turn is unaffected (the existing waiting branch runs first).
- `grep -rn "26-10-03-07" src docs` is empty and the issue file is gone.

## Test contract

`updateDeath` (through `stepShell` or directly):

- Classes: (1) in play, bodiless, awaiting -> spawn screen at exactly `k_respawn_arrival_timeout_ns` after the first stalled frame, not one frame earlier (frames 16 ms apart: the last stalled frame before the boundary keeps `k_playing`); (2) body arrives at timeout - 1 frame -> stays in play, `bodiless_wait_since_ns` unset; (3) suicide death, zoom-out running, no body -> the spawn screen opens at the death frame + 2 s and the zoom-out ends; a kill-cam on -> no count until it leaves; (4) watching or tutorial -> never; (5) `waiting_turn` -> never (existing clear); (6) latch set by K before the timeout -> cleared with the spawn screen; (7) after the fallback, `reopen_with_spot` equals what KillCamMapKey sets in the same state.
- Smoke: `StepShellTest`-style: pick and spawn, live frames, death frame (local death count +1, cause crater, `supports_mouselook` true), bodiless frames past the timeout, then assert the spawn screen; then a held body view and a spot pick respawn as normal.
- Do not test: the printed line's wording, the 2 s value beyond "the constant".

## Playtest steps

None: the test contract asserts the fallback, and no manual trigger for a dropped re-spawn is known (a team move clears the wait through `forgetSpawnPicks` instead). Players who hit the defect report it against this plan's behaviour (spawn screen after about 2 s).

Supersedes: none.

## Sequencing

1. `death.hpp`: constant, field, Doxygen; `death.cpp`: the branch and `forgetSpawnPicks`. Build `//src/unbound/shell/...`.
2. Remove both ISSUE 26-10-03-07 links and delete the issue file.

Disjoint from every other plan of this backlog except `PLAN-launch-view-on-join` (both in `//src/unbound/shell`, different files: can run in parallel).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Current state cited from code and probe `funnel-camera-fov-1`.
- [x] Probe result carried (BASE `e553d1e7d`, sanity held).
- [x] No playtest step (nothing only a human can confirm).
- [x] Issue ID exists.
- [x] No new dependency edge.
- [x] Blast radius filled in.
- [x] Simulation invariants untouched.
- [x] Criteria cover the scope.
- [x] Open questions empty.

Not established: why the body did not arrive in the playtest (server refusal or loss); follow-up: a server refusal signal in the session view (ISSUE 26-08-04-11 territory) and a sensible camera for the bodiless wait instead of the world origin.
