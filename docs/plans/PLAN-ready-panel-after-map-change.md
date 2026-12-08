# PLAN-ready-panel-after-map-change: a joiner keeps its poll panel across map changes and respawns

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-02.md, bullet 4: "vote gui not shown after a map change (connected does not get the vgs-menu view until they voted)"
Concept sources: none. This is a net-sync defect of the poll panel; no concept row or deviation file covers it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After a map change, a joiner often sees no READY panel (and no V-menu ready state) in warmup until it toggles ready itself, by chat or the V menu. The host keeps a per-joiner memory of the last `k_poll_state` it sent and resends only on change. The client empties its published poll at moments the host does not know about, so the two disagree. After this plan, the host's memory is reset wherever the client empties its poll, and the client empties it only on a reconnect or a map change. The panel then always shows the host's current standing.

## Scope

- In:
  1. **Server:** `GameHost::changeMap` resets every joiner's `last_poll` to the empty state, so the next `tick()` sends the new map's standing whenever it is non-empty.
  2. **Client:** `runClientThread` empties the published poll on an adopted main-loop Welcome only when that Welcome is a reconnect or a map change (`WelcomeAdoption::was_reconnect || was_map_change`). An ordinary spawn or respawn Welcome keeps the poll. The other two clears stay: the handshake Welcome (`client_session.cpp:329`) and the map-changing `k_session_info` (`client_session.cpp:274`).
- Out:
  - The listen host's own ego. `host_session.cpp:428` compares `pollStateFor(k_ego_agent_id)` against its published view every loop, so it heals itself.
  - Sending the match state on a phase change (`docs/issues/low-26-11-03-15-match-state-lags-phase-change.md`) and poll panel looks (`low-26-11-11-03`). Neither changes here.
  - Any wire-format change, `PollState`/`samePollStanding` change, or a resend at every server-side Welcome.
  - The other bullets of `playtest-findings-12-02.md`.

## Current state

All read at 241c2d8.

- **Host send rule.** `src/unbound/server/game_host.cpp:1719-1723` (in `tick()`): for each joiner with an agent id, `pollStateFor(id)` is sent as `k_poll_state` on the reliable stream only when `!samePollStanding(poll, joiner.last_poll)`, and then stored in `last_poll`. The memory is reset only in `onHello` (`game_host.cpp:1081`, `joiner->last_poll = PollState{}`). The contract is the class Doxygen "Poll" bullet, `game_host.hpp:173-184`: "a Hello (join or reconnect) resets that memory".
- **`changeMap`** (`game_host.cpp:832-878`, doc `game_host.hpp:498-520`) resets the joiner's spawn marker, last spawn request, acks, sent ticks, snapshot count and pending events. It does not reset `last_poll`.
- **Release tick.** `tick()` calls `advanceMapSwitch()` (`game_host.cpp:1617`) before the poll send (1719). So the tick that releases the held switch sends each joiner its standing without `map_switch` (in warmup, the old map's ready rows), and `last_poll` becomes that. The app then calls `changeMap` from `takePendingCommands` (`host_session.cpp:352`, `host_commands.cpp:48`; `dedicated_server.cpp:146`).
- **Client clears** (`src/unbound/session/client_session.cpp`), each `session_view.setPoll({}, nowNs())`:
  - line 274: `adopt_session_info`, when the announced map name differs from the loaded one (`map_changing && client`);
  - line 329: the pre-loop handshake Welcome;
  - line 641: the main-loop `k_welcome` case, after `adoptWelcome` returned an adoption. This runs for every adopted Welcome: reconnect, map change, and every ordinary spawn or respawn (`adoption->first_real_id` etc., lines 600-605).
  - The contract is `client_session.hpp:148-151`: "a reconnect and a map-change Welcome publish an empty poll until the next one arrives". The code also clears on an ordinary Welcome, which that sentence does not name.
- **The two failures**, measured with a real `runClientThread` against `GameHost` over loopback UDP, tdm with warmup 600 s, one joiner on team 1, nobody ready. Probe `generated/probe/ready-panel-rejoin-2/`, BASE `241c2d818db181192866c16191478e96fd1017ad`; every sanity line passed (first join shows ready, death, respawn, held switch seen, released, map `ubd_cave` loaded):
  - (A) Death and respawn in warmup, no map change: the view keeps ready while dead (`ready_while_dead=1`). After the respawn Welcome it is empty (`after_warmup_respawn_ready=0`) while `pollStateFor(joiner).ready` is set (`host_ready_for_joiner=1`).
  - (B) `/force map cave`, hold run out, `changeMap`: after the map-change Welcome the view has no ready (`after_map_change_ready=0`) while the host has one (`host_ready_for_joiner=1`).
  - In both cases a ready toggle brings the panel back (`after_toggle_ready=1`): own_ready changes, so the standing differs and is resent. That matches the backlog's "until they voted".
  - "Sometimes" in the report: the panel survives whenever something else changes the standing after the clear (another player readies or joins, the joiner's own team record first appears).
- **Ordering the fix relies on.** `changeMap` sends `k_session_info` and the Welcome first as plain datagrams, then queues both on the joiner's reliable stream (`game_host.cpp:864-876`, doc `game_host.hpp:510-514`). A `k_poll_state` from the next `tick()` is queued after them on the same stream, so it is delivered after the Welcome. A late plain copy of either does not clear again: a stale Welcome gives no adoption (`if (!adoption) break;`, line 597), and a session info for the already-loaded map is not `map_changing`. A map-wait re-Hello resets `last_poll` in `onHello` and skips reliable envelopes until the Welcome (`client_session.cpp:560-578`).
- **Existing test touched:** `RunClientThreadPollTest.AHostVoteShowsTheJoinersBallotCountsAndAMapChangeEmptiesIt` (`client_session_test.cc:1136-1238`). It ends with `pump_until(view.poll.state == PollState{})` after `changeMap` ("a map-change Welcome must leave the joiner's poll empty"). After this plan the host resends the new map's standing. That final check becomes "no vote and no map switch after the map change" (see Test contract).
- `docs/status/network.md` (votes paragraph): "The host sends each joiner its `k_poll_state` (vote and ready standing) on change". Still true; the orchestrator adds "a map change resends it".

## Design

Two independent one-line logic changes plus their Doxygen. No new files, no new dependency edge, no wire change, no threading change.

1. `src/unbound/server/game_host.cpp`, `GameHost::changeMap`: in the existing `for (Joiner& joiner : m_joiners)` reset loop (lines 845-855), add `joiner.last_poll = PollState{};`. `last_poll_action_ns` is not touched: the action rate limit lives as long as the peer slot (`game_host.hpp:924`).
2. `src/unbound/session/client_session.cpp`, line 641: `session_view.setPoll({}, nowNs());` runs only `if (was_reconnect || was_map_change)`. Lines 274 and 329 stay.

Together: the client empties its poll exactly on a reconnect, a map change and the first handshake, and the host forgets what it sent exactly on a Hello and a `changeMap`. So the host's next `tick()` sends the current standing whenever it is non-empty. An empty standing needs no send, because the client is already empty. This is convergent: one extra send of an equal state is harmless.

### Public API sketch

No signature changes. Doxygen changes only.

`src/unbound/server/game_host.hpp`, class Doxygen "Poll" bullet (line 177), sentence replaced:

```cpp
///     never the first message; a Hello (join or reconnect) and changeMap reset that memory, so
///     the first tick() after either sends the joiner its current state unless that is empty.
```

`src/unbound/server/game_host.hpp`, `changeMap` `\brief` (lines 498-507): add the poll memory to the list of what it clears for every joiner:

```cpp
///   reservation, last-requested spawn, sent ticks and acked tick (so its next snapshot is a
///   raw FULL; an ack for an earlier tick is ignored), pending game events (its reliable
///   stream is kept) and the last k_poll_state it was sent (so the next tick() sends its
///   current poll state unless that is empty; see the class's Poll rule), plus the host's own
///   local reservation memory, ...
```

`src/unbound/session/client_session.hpp`, `runClientThread` doc (lines 150-151), sentence replaced:

```cpp
///   k_poll_state is published as `SessionView::poll` with the receive time. The handshake
///   Welcome, a k_session_info naming a new map, and a main-loop Welcome that is a reconnect or
///   a map change (WelcomeAdoption::was_reconnect / was_map_change) publish an empty poll until
///   the next k_poll_state arrives; any other Welcome (a spawn or respawn) keeps the published
///   poll and its receive time.
```

### Blast radius

- `src/unbound/server/game_host.hpp` (`//src/unbound/server:game_host`): 59 rdeps. The change is comment-only plus one line in the `.cpp`.
- `src/unbound/session/client_session.hpp` (`//src/unbound/session:client_session`): 9 rdeps. Comment-only plus one line in the `.cpp`.
- No header the whole tree includes. Size: 4 changed files in two modules (server, session), about 15–25 coder turns.

### Derived data

None. No snapshot version, wire format, kernel hash, map or layout changes. `samePollStanding` and `PollState` are unchanged.

## Acceptance criteria

1. `GameHost::changeMap` sets every joiner's `last_poll` to `PollState{}` (diff of `game_host.cpp`).
2. In `client_session.cpp`'s main-loop `k_welcome` case, `setPoll({}, …)` runs only when `was_reconnect || was_map_change`. The clears at the handshake Welcome and in `adopt_session_info` are unchanged.
3. The Doxygen in `game_host.hpp` (Poll bullet, `changeMap`) and `client_session.hpp` reads as in the API sketch.
4. A test drives a real `runClientThread` against `GameHost` in a warmup with a counted joiner. After a respawn, and after a held map change released into `changeMap`, the joiner's published `poll.state.ready` is set again within 2 s without any poll action. Both checks fail at 241c2d8: the probe measured 0 for both.
5. `tools/run_tests.sh` is green, including the adjusted `RunClientThreadPollTest`.

## Test contract

Behaviour under test: `GameHost`'s per-joiner `k_poll_state` send rule and `runClientThread`'s published `SessionView::poll`. Use the public surface only: `GameHost` (`pollStateFor`, `changeMap`, `postLocalChat`, `pendingMapSwitch`, `takePendingCommands`, `tick`, `poll`) and the session view buffer.

- **Server, over the loopback rig (`game_host_poll_test.cc`'s `PollRig`), warmup > 0:**
  - Joiners a and b receive a ready standing. Run a held `/force map <listed>` out and call `changeMap` with a world whose new standing equals the one last sent. Each joiner receives another `k_poll_state` equal (by `samePollStanding`) to `pollStateFor(its id)` within a few ticks after the `changeMap`. This is the class that fails today.
  - A changeMap does not reset the poll-action rate limit: an action inside `k_poll_action_min_interval_ns` of the last accepted one, across a `changeMap`, is still dropped.
- **Client, real `runClientThread` against `GameHost` over loopback UDP** (the probe's setup: tdm, warmup 600 s, team request then respawn request after connecting):
  - Respawn class: death (SuicideRequest) and respawn in warmup with no map change. The published `poll.state.ready` is set again within 2 s of the new body, and stays set.
  - Map-change class: `/force map <stem>` with a map in the test's runfiles (`ubd_cave`), hold run out, `changeMap`. Within 2 s after the map-change Welcome, `poll.state.ready` is set and `poll.state.map_switch` is not.
  - Reconnect and map change still empty the poll. During the hold the published `map_switch` is set. After the map-change Welcome it is never set again (the existing `PollMapSwitchSmokeTest` keeps passing unchanged).
- **Adjust** `RunClientThreadPollTest.AHostVoteShowsTheJoinersBallotCountsAndAMapChangeEmptiesIt`: replace its final `poll.state == PollState{}` wait with a wait for `!poll.state.vote.has_value() && !poll.state.map_switch.has_value()` (the map change cancels the vote). Rename it and its comment accordingly (e.g. `...AndAMapChangeEndsIt`). The host may now resend a ready standing after the change, so an exactly empty state is no longer the contract.
- **Smoke:** the client map-change class above is the end-to-end scenario. It runs through `runClientThread` and `GameHost`, the entry points the app uses.
- **Do not test:** the hold length, tick counts between a change and the resend beyond "within 2 s", `received_at_ns` values, or the internal `last_poll` field directly.

## Playtest steps

P-NET-43 Ready panel survives a map change and a respawn (host + one joiner, two machines or two clients, `./play --host` and `./play --connect <ip>`, tdm, warmup on (default warmup), nobody ready):
1. Both spawn. Correct: the joiner sees the READY panel.
2. The joiner dies (`/kill` or fall) and respawns. Correct: the panel stays without pressing anything. Wrong: it disappears until V W or `/ready`.
3. The host types `/map <another map> tdm`. After the 3 s MAP CHANGE countdown and the load, the joiner spawns. Correct: the READY panel shows on the spawn screen and after spawning, without anyone readying. Wrong: no panel until the joiner readies.
4. Repeat step 3 with `/vote map <map>` passed by both. Same result.

## Sequencing

1. **Server:** `game_host.cpp` (`changeMap` resets `last_poll`) and the two `game_host.hpp` Doxygen edits. This builds on its own. Commit: "server: changeMap resets each joiner's poll memory".
2. **Client:** `client_session.cpp` (clear only on reconnect or map change) and the `client_session.hpp` Doxygen. This builds on its own. Commit: "session: an ordinary Welcome keeps the published poll".

The two steps touch disjoint files and may land in either order. Each fixes one of the two measured failures. Disjoint from `PLAN-warmup-loadout-go-live` except `game_host.cpp`: that plan edits `respawnForLive` (lines 253-290), this one edits `changeMap` (832-878). Both may run in parallel; expect a trivial merge.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (Doxygen-only edits; no new preconditions.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The premise carries a probe result (`generated/probe/ready-panel-rejoin-2/`, BASE 241c2d8, all sanity lines passed); derived data: none.
- [x] Playtest ID P-NET-43 is free (highest P-NET is 42); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared-header edit beyond comments; 4 files.
- [x] Simulation invariants untouched (no sim change).
- [x] Acceptance criteria and test contract cover both "In" lines.
- [x] Open questions empty.
