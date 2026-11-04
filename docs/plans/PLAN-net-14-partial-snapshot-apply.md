# PLAN-net-14-partial-snapshot-apply: GameClient applies a snapshot tick that lost some parts

Status: ready
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md; the netcode review in `PLAN-runway.md`. Developer decision (session 11-04f): when a part of a tick is lost, its agents keep their current predicted state, exactly as a lost snapshot treats every agent today.
Concept sources: guidance/unbound - netcode.csv rows "movement: no instantanious movement (warping) possible due to approach …" and "(user): local filter gets updated continuously with local input and as often as possible by server data". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

With snapshot parts (net-13, sent from net-15), a client may decode a tick from part 0 and only some of the other parts. That world lacks the agents, projectiles and explosions of the missing parts.

`GameClient::applySnapshot` treats every agent it does not find in the authoritative world as gone, and adopts a full snapshot's rounds wholesale. Applied to a partial world, that would delete remotes for one snapshot. This plan adds a `complete` flag:
- an incomplete tick reconciles the agents it carries;
- it leaves every other agent exactly as the client predicted it;
- it treats rounds as a lean does.

No jump, no deletion: for its missing agents, the tick behaves like the lost snapshot it partly is.

## Scope

- In: `GameClient::applySnapshot(authoritative, full, actions_received, complete)` with the partial-tick semantics, and `lastSnapshot()` keeping uncovered agents.
- Out:
  - the session and stress client calling it with `complete = false` (net-15);
  - any change to prediction, the replay order or the presentation fold for complete ticks;
  - remote extrapolation with carried controls (runway item 16).

## Current state

`GameClient::applySnapshot` (`src/unbound/client/game_client.cpp:175-249`, contract `game_client.hpp:100-121`):
- moves `m_world` into `prior`;
- for a lean (`full == false`), saves `prior`'s projectiles and explosions;
- sets `m_world = authoritative`;
- `rememberCarried(authoritative)` clears and refills `m_carried` from the authoritative remotes (`:152-161`);
- applies loadouts, the constraint override and the match override;
- prunes the input and action logs by the snapshot tick;
- folds the correction into the presentation;
- `foldAuthoritativeChanges(authoritative)`, which compares each agent with its record in `m_last_authoritative` and then sets `m_last_authoritative = authoritative` (`:255-300`);
- replays every logged tick after the snapshot tick with `stepWorld`, re-carrying remote looks after each step (`applyCarriedRemotes`, `:164-173`);
- for a lean, restores the saved rounds.

`lastSnapshot()` (`:98-100`) returns `m_last_authoritative`. Its one production reader is the sound feed (`session.cpp:3500`, `withSnapshotLoopFields`, `app/sound_feed.hpp:65-72`), which leaves agents absent from it unchanged.

Callers:
- the session's network path (`session.cpp:2776`);
- the local in-process path (`session.cpp:1808`);
- 58 test call sites in `src/unbound/client/*_test.cc`.

All pass the first three arguments or fewer; the new fourth parameter defaults to true.

## Design

All changes are in `src/unbound/client/game_client.hpp/.cpp`.

With `complete == false`, let U ("uncovered") be every agent of the pre-call `state()` whose `agent_id` no agent of `authoritative` has.
1. Rounds: `full` is treated as false. Projectiles and explosions are preserved from the prediction, exactly as for a lean.
2. The replay's start world is `authoritative` followed by U's agents in their pre-call state, in pre-call order. They take part in the replayed steps; their interaction with the replayed agents during the replay is an accepted approximation, since they are at the predicted tick rather than the snapshot tick. After the last replayed step (or at once when nothing is replayed), each agent of U is set back to its pre-call state, in place.
3. Carried remotes: the agents of `authoritative` update their carried look, jet bit and jet direction. U's entries in the carry map are kept, not cleared.
4. Presentation: the correction fold and `foldAuthoritativeChanges` run as today over `authoritative`'s agents only.
5. `m_last_authoritative` becomes `authoritative` plus every agent of the previous `m_last_authoritative` whose id `authoritative` lacks, appended in their previous order, with the tick `authoritative`'s. So the next tick that carries such an agent compares with the last record the client saw of it, and the sound feed keeps its loop fields.
6. Logs: input and action logs are pruned by the snapshot tick as today. The tick happened even if the client's own agent was in a lost part; its next tick reconciles it.

The local agent can be in U: its record was in a lost part. It then keeps its prediction for this tick (no correction), which equals a lost snapshot today.

With `complete == true` nothing changes: same code path, same results.

### Public API sketch

`src/unbound/client/game_client.hpp`:

```cpp
/// \brief (existing \brief and \detail kept; added:)
/// \detail `complete` false (a snapshot tick decoded from some but not all of its parts, see
///   ReceivedSnapshot::complete): `full` is treated as false (projectiles and explosions
///   preserved from the prediction as for a lean snapshot). Every agent of state() before the
///   call whose agent_id no agent of `authoritative` has ("uncovered", the local agent included)
///   is appended to the replay's start world in its state before the call, in its order in
///   state(), takes part in every replayed step, and after the replay (or at once when no tick is
///   replayed) is set back to its state before the call. So after the call state() holds every
///   agent of `authoritative` reconciled as for a complete snapshot and every uncovered agent
///   exactly as before the call; no agent disappears. The carried look, jet bit and jet direction
///   of uncovered remotes stay as they were; the authoritative changes (presentation()) are folded
///   for the agents of `authoritative` only. The input and action logs are pruned by
///   `authoritative.tick` as for a complete snapshot. With `complete` true (default) the
///   behaviour is the one described above, unchanged.
void applySnapshot(WorldState const& authoritative, bool full = true,
                   std::uint64_t actions_received = k_every_action_received,
                   bool complete = true);

/// \brief The world of the newest applySnapshot call as passed in (before the reconciliation
///   replay), or nullptr before the first. Valid until the next applySnapshot.
/// \detail After a call with `complete` false, it also holds every agent of the previous
///   lastSnapshot() whose agent_id that call's `authoritative` lacks, after `authoritative`'s
///   agents in their previous order; its tick and every other field are `authoritative`'s.
[[nodiscard]] WorldState const* lastSnapshot() const;
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/client/game_client.hpp` | `//src/unbound/client:game_client` | 47 |

Size: 2 files, 1 module, about 50 to 70 coder turns.

### Derived data

None: no wire, format or sim change. STATUS gets a sentence when net-15 makes it reachable.

## Acceptance criteria

1. `game_client.hpp` declares `applySnapshot` with the defaulted fourth parameter `complete` and the sketch's Doxygen, and `lastSnapshot()` with the added `\detail`.
2. With `complete == true`, behaviour is unchanged: every existing test in `src/unbound/client`, `src/unbound/app` and `src/unbound/server` passes unchanged.
3. The diff touches only `src/unbound/client/game_client.hpp/.cpp` (plus tests the tester adds).
4. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`GameClient::applySnapshot(…, complete = false)`. Setup:
- a client on `makeFlatMap()`, local agent 1, remotes 2 and 3 (`makeAgent`), with remote 3 at least 50 m from both others so that no contact couples it to them during the replay, predicting with `egoInput(t)` for some ticks so remotes and the local agent have moved;
- an authoritative world taken from a server-side `stepWorld` of the same start (as existing client tests build them).

Cases:
- **Authoritative lacks remote 3.** After the call, `state()` holds agents 1, 2 and 3. Agent 3 equals its pre-call state field for field. Agents 1 and 2 equal what the same call with `complete == true` on a world holding only 1 and 2 gives for them; compare those fields only.
- **Authoritative lacks the local agent.** The local agent equals its pre-call state, and remote 2 is reconciled.
- **No tick to replay** (authoritative tick equal to the newest logged tick): uncovered agents equal their pre-call state.
- **Rounds.** With `full == true` and `complete == false`, the pre-call predicted projectiles and explosions are kept; with `complete == true` they are the snapshot's.
- **`lastSnapshot()`:**
  - after a complete call holding 1, 2, 3, then an incomplete call holding 1 and 2, `lastSnapshot()` holds 1 and 2 from the second call and 3 from the first, with the second call's tick;
  - a following complete call holding 1 and 2 drops 3 from `lastSnapshot()` and from `state()`.
- **Carried look.** After an incomplete call lacking remote 3, a predict step leaves remote 3's look equal to its look before the call.
- **Default.** Calls without the fourth argument behave as `complete == true`; existing tests cover it.

**Must not be tested:** positions of agents during the replay, presentation values beyond "not folded for uncovered agents" (that is, `last_dash_at` and `last_shield_block` of agent 3 unchanged by the incomplete call).

## Playtest steps

None: unreachable until net-15, whose P-NET step covers it.

## Sequencing

1. **`game_client.hpp/.cpp`:** the parameter, the uncovered-agent replay and restore, the carry and last-authoritative merge. Build, `bazel test //src/unbound/client/...`, then `tools/run_tests.sh`, commit.

Runs in parallel with net-13 (disjoint files). Net-15 needs both.

## Open questions

None.

## Out of scope / follow-ups

- net-15 calls this with `ReceivedSnapshot::complete`.
- If playtests show uncovered agents interacting oddly with the replayed local agent (collisions with an agent at the predicted tick), the follow-up is to keep a short history of predicted remote states per tick and start uncovered agents from the snapshot tick's prediction.

## Ready checklist (planner)

- [x] `\brief`/`\detail` for the changed declarations; no new preconditions.
- [x] No numbers beyond counts read from the code.
- [x] "Current state" cited from `game_client.cpp/.hpp`, `session.cpp`, `sound_feed.hpp` read for this plan.
- [x] No geometry, manoeuvre or search premise.
- [x] No playtest or issue IDs needed; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; 2 files, 1 module.
- [x] Simulation invariants hold: `stepWorld` untouched; the client's replay is unchanged for complete ticks.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
