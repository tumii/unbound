# PLAN-unique-round-ids: an agent's round ids never repeat across its bodies

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-04.md: "projectiles sometimes keep flying on one machine but not the other (visual only?)" and "mine was not cleared (only visible for one player, not the other (who initially placed it) -- mine was also inert)". Developer, planning session: dedicated server on machine B with B's client joined locally, A joined remotely; A's rounds kept flying on B's view while A saw them end, reproducible on B by spooling back the live buffer; A's mine stayed visible and inert on B only. Decision: plan this verified id defect as the fix and confirm in playtest.
Concept sources: guidance/unbound - netcode.csv row "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state"; GUIDELINES "netcode: deterministic re-play". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A round's id is `(agent_id << 32) | projectiles_spawned`. Client-side consumers match rounds by that id: the joiner's remote round reconstruction (fire, attach, despawn, explosion), the fire sounds and the led-explosion de-dupe. A respawn today restarts the counter at 0, so an agent's second life reuses the ids of its first. Reconstructed rounds can then be ended, attached or de-duplicated against the wrong round. This plan keeps the counter across an agent's bodies for the life of the world, so ids are unique per world as every consumer already assumes.

## Scope

- In: `GameServer` remembers, per agent id, the counter its bodies reached and the ids its rounds used, and every body `resetAgent` gives starts at least there.
- Out: the joiner ending a settled hover-mine round without a despawn (PLAN-settled-mine-linger). Lag-compensated hit judging. Any client-side change: the Welcome and both snapshot forms already carry `projectiles_spawned` (`sync/serialization.cpp` `putPlayer`, line 853), so the joiner's prediction follows on its own.

## Current state

- `unbound/state/agent.hpp` `AgentLive::projectiles_spawned`: "counts every projectile this agent ever spawned -- the low half of each spawned round's deterministic id", bumped by `stepWorld`. `physics/world_step.cpp` sets `first_projectile_id = (agent.spawn.agent_id << 32) | agent.live.projectiles_spawned` for fires (line 296) and arm throws (line 405), emits one `FireEvent{tick, owner, projectile_id, ...}` per spawned round, and raises `projectiles_spawned` past the ids used.
- `src/unbound/server/game_server.cpp` `resetAgent` (line 515): after its gates and pouch carry, `agent = std::move(state)` replaces the body wholesale (or appends it), so `projectiles_spawned` becomes the spawn factory's 0. Every respawn path goes through it: a joiner's `k_spawn_request` (`GameHost::poll`), `respawnLocal`, `spawnPromoted`, local play's `respawnLocalEgo`, and the tutorial.
- Deaths: `stepWorld` prunes dead bodies directly (`GameServer::tick` sweeps their inputs afterwards, line 838 on), so the body and its counter are gone before any respawn.
- Consumers keyed by id: `client/remote_projectile_reconstructor.cpp` `ingest` finds a despawn's, explosion's or attach's round with `std::find_if` on `spawn.id`. With two tracked rounds of one id, the older one is ended and the newer one keeps flying until its own collision or lifetime. A settled hover mine has no lifetime end, so it stays as an inert hovering round, which matches the report. Also `session/session_sounds.cpp` (`m_seen_projectiles`: a reused id plays no fire sound), `led_explosions.lead(detonation.projectile_id, ...)` in `session/client_session.cpp`, and `GameClient::applyVerdicts`' id range erase.
- `GameServer::tick` already keeps per-agent memory across deaths: `m_pouches[agent_id] = PouchRecord{...}` for every living body after each step (line 885).

## Design

Module `server` only (`game_server.hpp`, `game_server.cpp`); no new dependency edge, no wire, snapshot, kernel or replay change (`stepWorld` is untouched; the server only seeds a fresh body's existing field).

- New private member `std::map<std::uint64_t, std::uint64_t> m_round_counters;`: agent id -> the lowest low half no earlier body of that id has used.
- `GameServer::tick`, after `m_world = std::move(next)`: for every `FireEvent f` of the step's events, `m_round_counters[f.owner] = max(current, (f.projectile_id & 0xFFFF'FFFF) + 1)`; for every agent of `m_world.agents`, `m_round_counters[id] = max(current, live.projectiles_spawned)`. The fire events cover a round spawned on the tick its body died.
- `resetAgent`: after its gates, before the body is stored, `state.live.projectiles_spawned = max(state.live.projectiles_spawned, m_round_counters[agent_id] (0 when absent), the current body's live.projectiles_spawned when the agent has one)`.
- `resetWorld` clears `m_round_counters` (a new world; joiners rebuild their reconstructor on the new map generation). `removeAgent` erases the agent's entry.
- `resetAgent`'s Doxygen states the rule (sketch below).

### Public API sketch

```cpp
    /// \brief (existing brief kept) ...
    /// \detail (added) Round ids stay unique per agent across its bodies: the stored body's
    ///   `live.projectiles_spawned` is the largest of `state`'s own value, the value of the body it
    ///   replaces (if any), and one past the low half (`id & 0xFFFFFFFF`) of every round any earlier
    ///   body of `agent_id` spawned since the last resetWorld (every FireEvent of every tick()) and
    ///   every `projectiles_spawned` such a body held after a tick(). So the next round the new body
    ///   spawns has an id no earlier round of `agent_id` had in this world. resetWorld forgets it;
    ///   removeAgent forgets the agent's part.
    void resetAgent(std::uint64_t agent_id, PlayerState state);
```

### Blast radius

- `//src/unbound/server:game_server` (`game_server.hpp`: one private member and Doxygen): 62 dependents.
- Size: 2 files, 1 module, about 25 coder turns.

### Derived data

None: the kernel identity hash (`physics/kernel_identity_test.cc`) and the snapshot version stay. `stepWorld` is untouched and the field is already serialized. Replays recorded before simply show the old ids.

## Acceptance criteria

- After an agent's body spawned rounds with low halves 0..k-1 (through `tick()`), any body `resetAgent` later gives that agent id has `live.projectiles_spawned >= k`, whether the earlier body died, was removed, or is the body being replaced.
- A round spawned on the same tick its body died is covered: the next body's counter is past that round's low half.
- A `resetAgent` for an id the server never stepped keeps the given state's counter; after `resetWorld` the memory is empty.
- `bazel test //src/unbound/server/... //src/unbound/physics:kernel_identity_test` passes (kernel hash unchanged).

## Test contract

`GameServer::resetAgent` and `tick` (public API only):
- Counter remembered from a living body: a world whose agent starts with `projectiles_spawned` = k, one `tick()`, then `resetAgent` with a factory state of 0 -> the stored body has at least k.
- From fire events: an agent fires (an input or authored action that spawns a round), then its body is removed (suicide or `removeBody` path the existing tests use), `resetAgent` -> the body's counter is greater than the low half of every id in the earlier `events().fires` of that agent; the next fire's `FireEvent::projectile_id` differs from all earlier ones.
- Replacing a living body: `resetAgent` on an agent that has a body with counter k -> at least k.
- The given state's counter larger than the memory -> kept.
- Unknown id (never stepped) -> the given counter (0 stays 0).
- After `resetWorld`: memory gone (a reset agent keeps the given 0).
- Other agents: one agent's memory never changes another's counter.

Smoke: through `GameHost` with one joiner over `LoopbackLink`: the joiner fires one round (authored action), suicides, sends a new spawn request, fires again. The two `k_fire` game events it receives carry different `projectile_id`s, and a `RemoteProjectileReconstructor` fed both lives' events, with the despawn of each, ends both rounds.

Do not test: concrete id values beyond "different" and "at least", internal map contents.

## Playtest steps

P-NET-35 Remote rounds and mines across respawns (dedicated server on machine B, `./play --serve`, B's client and A's client joined, A on another machine; `game_mode = tdm`, `respawn_delay_s = 1`, A with a disc launcher and mines): A fires discs at walls and at B, throws mines, presses K and respawns at once, and repeats for a few minutes. On B's screen every A round ends where A sees it end, and every A mine that A sees blow up or vanish is gone for B too. On B, spool back (rewind) over the same span: identical. Wrong: an A round flying on through a wall or past B on B's view only; a hovering mine on B's screen that A does not see. If it still happens, note weapon, time and both views; the remaining cause is then not the id reuse.

## Sequencing

1. `game_server.hpp` member and `resetAgent` Doxygen; `game_server.cpp` tick recording, `resetAgent` seeding, `resetWorld` and `removeAgent` cleanup (one commit; builds and passes).

Disjoint from every other plan of this series. PLAN-go-live-respawn calls `resetAgent` and benefits without a change.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (the link between the id reuse and the observed symptoms is not proven; the playtest step decides it)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
