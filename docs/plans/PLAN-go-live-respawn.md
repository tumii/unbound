# PLAN-go-live-respawn: every body respawns in its spawn hold when warmup ends; a promoted duelist gets a Welcome

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-04.md: "duel: initial body does not work (warmup does not kill/get killed and HOST cannot get any points) => general rule: AFTER WARMUP, RESPAWN EVERYONE in their spawn-hold capsule". Developer, planning session: on the dedicated server only the first body (the warmup body) malfunctioned; the rule is every agent with a body when warmup ends (humans and bots, every mode with a warmup) gets a fresh body at its last spawn pick, re-placed through the normal spawn select, in the timed spawn hold of the session's respawn delay, each joiner with a Welcome; bodiless players stay bodiless.
Concept sources: guidance/unbound - gametypes.csv rows "general,in contrast to most arena-type shooters here you will spawn in your chosen loadout" and "no-item maps (duel-mode),round-based gameplay, you have to do with what you spawn". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every live phase starts from fresh bodies standing in their spawn orbs, as a round start should. Warmup damage, spent pouches, positions and any oddity of a warmup body no longer carry into the scored match. A duelist promoted off the ladder is also told about its new body by a Welcome, like every other body the host gives a joiner.

## Scope

- In: on the tick a match goes from warmup to live, `GameHost` replaces every body in the world (ego, joiners, bots) with a fresh one from its spawn factory at a re-selected spawn point, and sends each joiner whose body was replaced a `k_welcome`.
- In: `GameHost::spawnPromoted` sends the promoted joiner a `k_welcome` after giving it a body.
- Out: local play (`session/local_session`, no `GameHost`). The rule is not applied there yet; follow-up below.
- Out: respawning at the intermission -> live round start of later duel rounds (the developer asked for after warmup only), clearing deployables at go-live, issue 26-11-03-15 (match state lagging a phase change).

## Current state

- `src/unbound/server/game_host.cpp` `GameHost::tick` (line 1239): releases timed-out joiners, `m_server.tick(...)` (line 1267), `settleVote`, loadout changes, verdicts, `k_player_joined`, then `m_match_events = m_server.matchEvents()` and the k_up_next loop that calls `spawnPromoted(event.subject_agent)` (line 1303). Then come the game events, summaries and, on the snapshot cadence, `sendSnapshotTo` for every joiner. The phase is read through `m_server.match().phase`.
- `GameHost::spawnPromoted(std::uint64_t)` (line 169): returns when the agent already has a body; takes the ego's `m_local_last_spawn_request` or the joiner's `last_spawn_request`, and returns without one; `selectSpawn(m_server.map(), teamOf, zoneOwners, request x/y, reservationsExcept(agent_id), m_reservation_mm, constraint.plane)`; updates the ego's or joiner's spawn marker and `m_spawn_markers_dirty`; on `spawnRefusalFor` sends the refusal line and returns; else `m_server.resetAgent(agent_id, m_spawn_factory(request->loadout, point.x_mm, point.y_mm))`. **It sends no `k_welcome`.** Every other body a joiner gets does: the `k_spawn_request` path ends with `m_link->sendTo(peer, encodeWelcome(*joiner->agent_id, m_server.state(), m_map_generation))` (line 892).
- A duel joiner's first spawn request (`poll`, lines 860-893): `addAgent` mints the id with a body, then `m_server.joinQueue` moves it to `k_spectator_team`. `rules/match.cpp` `joinQueue` -> `assignSpectator` -> `removeBody`, so the Welcome that follows carries the id without its body. The body it plays the warmup with then comes from `spawnPromoted`, and the joiner learns it only from snapshots. This is the path of the dedicated server's "first body". It was not reproduced; this plan aligns it with every other body path and also replaces that body at go-live.
- Spawn factories: `session/host_session.cpp` line 118 and `session/dedicated_server.cpp` line 74, both `makeSpawnState(*active_map, x, y, loadout, spawnHoldFromDelay(respawn_delay_s))`. `shell/spawn_hold.hpp` `spawnHoldFromDelay`: `llround(s * 1e9)` ns, 0 for a non-positive delay. Shipped `configs/default.server.cfg`: `respawn_delay_s = 3`, `warmup_s = 5`, `game_mode = duel`.
- `GameServer::resetAgent(agent_id, state)` (`server/game_server.cpp` line 515): no body for a spectator, an eliminated agent or a refused spawn; carries the pouch record (`carriedPouchFor`); applies the team; drops the old life's inputs and authored queues; replaces the body wholesale in place (same id). Going live from warmup emits `RefillPouches` (rules `beginRound`), and `GameServer::refillPouchesForNewRound` clears `m_pouches`, so a body reset after that tick starts with a full pouch.
- Joining client: a Welcome for its own id with a newer world tick and the same map generation is adopted as a same-session Welcome (`session/joiner_link.hpp` `adoptWelcome`, `keepsWorld()`), and `session/client_session.cpp` rebuilds its `GameClient` from `mergeWelcomeWorld` and resets its correction smoother ("a respawn is a teleport, not a correction"). So a Welcome for a body that replaces a live body needs no client change.
- STATUS "Game modes, match flow": warmup -> live -> intermission; "Going live from warmup emits `ResetFlags` in every mode". Roam has no warmup (`stepMatch` keeps it live), so it has no warmup -> live edge.

## Design

Module `server` only (`game_host.hpp`, `game_host.cpp`); no new dependency edge, no wire format or snapshot change (the `k_welcome` is the existing message), no sim change.

- `GameHost::tick`: read `MatchPhase const phase_before = m_server.match().phase;` before `m_server.tick(...)`. After the k_up_next loop, when `phase_before == MatchPhase::k_warmup && m_server.match().phase == MatchPhase::k_live`, call the new private `respawnForLive()`. This is before the game events and snapshots of the tick, so this tick's snapshots already carry the fresh bodies.
- `respawnForLive()`: take the agent ids of `m_server.state().agents` in world order (a copy, since resets mutate the world). For each id:
  - Hint and loadout. The ego (`k_ego_agent_id`) uses `m_local_last_spawn_request`'s x/y; a joiner's agent uses its `last_spawn_request` x/y; any agent without a recorded request (bots, or an ego or joiner whose body came another way) uses its current body position (`toMillimeters` of `live.body.position.x/.y`). The loadout is always the current body's: `Loadout{body.spawn.suit_type, body.spawn.loadout.weapons}` (what `respawnLocal` builds).
  - `point = selectSpawn(m_server.map(), m_server.teamOf(id), m_server.zoneOwners(), hint_x, hint_y, reservationsExcept(id), m_reservation_mm, m_server.state().rules.constraint.plane)`.
  - On `m_server.spawnRefusalFor(id, m_server.teamOf(id), suit)`, skip: the warmup body stays, and nothing is sent.
  - Update the ego's `m_local_spawn_marker` or the joiner's `spawn_marker` to `{point, the request's dir_x_milli/dir_y_milli (0 without a request), suit}` and set `m_spawn_markers_dirty`. Bots have no marker.
  - `m_server.resetAgent(id, m_spawn_factory(loadout, point.x_mm, point.y_mm))`. The factory's body has `hold_until_release == false` and the factory's timed hold.
  - For a joiner's agent, `m_link->sendTo(joiner.peer, encodeWelcome(id, m_server.state(), m_map_generation))`, sent after that agent's reset. The ego and bots get no message.
- `spawnPromoted`: after its `resetAgent`, when the agent is a joiner's (`joinerForAgent(agent_id) != nullptr`), send the same plain `encodeWelcome(agent_id, m_server.state(), m_map_generation)` to it.
- Order note: in a round-based mode the go-live gate requires every duelist to have a body, so promotion bodies always exist before this edge. Spectators and eliminated agents have no body and are not in the list.
- The respawn delay 0 gives a fresh body without an orb; that is the session's own respawn rule and is kept.

### Public API sketch

No new public function. `GameHost::tick`'s Doxygen gains:

```cpp
    /// \detail (added) Go-live respawn: on the tick whose server step moves the match from
    ///   MatchPhase::k_warmup to k_live (never in roam, which has no warmup), after the k_up_next
    ///   promotions and before the tick's game events and snapshots, every agent with a body is
    ///   given a fresh one, in world order: the spawn factory's body for its current body's suit
    ///   and weapons (Loadout{suit_type, loadout.weapons}) at selectSpawn(map, its team, zone
    ///   owners, hint, reservationsExcept(it), reservation distance, constraint plane), hint = the
    ///   ego's last respawnLocal request, a joiner's last k_spawn_request, else its body's current
    ///   x/y (bots). The agent keeps its id and team; the body has the factory's spawn hold and
    ///   hold_until_release false. Its spawn marker becomes that point (bots have none). A joiner's
    ///   agent is sent one plain k_welcome (its id, the state after its reset, the current map
    ///   generation). An agent whose spawn spawnRefusalFor refuses keeps its body and is sent
    ///   nothing. Agents without a body stay without one.
```

and its class detail on promotions (the "Spawn-on-promotion" text) states: "a promotion that gives a joiner's agent a body sends that joiner one plain k_welcome, as a k_spawn_request does".

### Blast radius

- `//src/unbound/server:game_host` (`game_host.hpp`: a private method declaration and Doxygen): 34 dependents. No other header changes.
- Size: 2 files, 1 module, about 40 coder turns.

### Derived data

None: no snapshot, kernel, replay, map or config change. `docs/PLAYTEST.md` P-MOD-13 and P-MOD-01 say "after warmup the round starts with both bodies"; the orchestrator rewrites them to "with fresh bodies in their spawn orbs" when the plan lands.

## Acceptance criteria

- On the tick a hosted match goes from warmup to live, every agent that had a body after the server step has a body with the same id and team whose `spawn_hold_remaining_ns` equals the spawn factory's hold (positive with the shipped `respawn_delay_s = 3`), with `hold_until_release == false`, armor and shield at the suit's full values and a full arm pouch. This holds for the ego, for joiners and for bots, in duel, tdm, ctf and arena alike.
- On that tick each joiner whose body was replaced receives exactly one `k_welcome` carrying its own agent id and the current map generation; joiners without a body receive none from this rule.
- The fresh body's position is `selectSpawn`'s point for the agent's recorded request (ego, joiner), or for its previous body position (bot).
- A roam session never runs the rule; a live match never runs it again without a new warmup.
- A ladder promotion that gives a joiner's agent a body is followed, in the same `tick()`, by one `k_welcome` to that joiner carrying its id and a world that contains the body.
- `bazel test //src/unbound/server/...` passes.

## Test contract

Through `GameHost` over a `LoopbackLink` (the existing `game_host_test` and `net_session_test` fixtures; a test spawn factory that stamps a recognisable positive hold):
- Go-live classes: an agent with a body (ego with a recorded request, a joiner with one, a bot without one); an agent without a body (spectator); a ladder entrant behind the duelists. Assert after the go-live tick: the bodied agents' `spawn_hold_remaining_ns` is the factory's hold, `hold_until_release` is false, the id and team are kept; bodiless ones stay bodiless; each bodied joiner's link side received exactly one `k_welcome` with its id (`decodeWelcomeAgentId`), and nobody else got one from the rule.
- Phase edge boundaries: the tick before the edge (still warmup) replaces nothing; the edge tick replaces; the following live ticks replace nothing. Reach the edge through the go-live rules of `rules/match.hpp` (the ready gate with `/force ready`, or a bots-only warmup on its clock).
- Modes: one continuous mode (tdm or arena) and duel. Roam: no replacement ever.
- Placement: a joiner whose last request lies inside its team's zone gets that point (no other reservation near); a bot gets a point in a zone of its team.
- Promotion: a duel joiner that sent a spawn request and is promoted gets a `k_welcome` with its id whose world (`decodeWelcomeWorld`) contains its agent, in the same `tick()` that promoted it.

Smoke: a `GameHost` in duel with two joiners (no ego body, like the dedicated server), both promoted and spawned in warmup, then `/force ready` until live. Each joiner has received a `k_welcome` at go-live; a joiner-authored fire action aimed at the other duelist (as `client_actions_smoke_test` drives one) damages it after the spawn hold has run out, and its death ends the round with `k_round_end` naming the shooter's team.

Do not test: the hold's length (a factory value), exact spawn coordinates beyond "selectSpawn's point", marker message bytes.

## Playtest steps

P-MOD-56 Go-live respawn (two machines; first `./play --host` + `./play --connect <ip>`, then `./play --serve` (or `server_main`) on one machine with two `./play --connect`; `game_mode = duel`, `warmup_s = 5`, `respawn_delay_s = 3`, then again with `game_mode = tdm`, `bots = 2`):
- In warmup, shoot each other: damage lands and a kill kills (dedicated included).
- Type `/ready` on both: after 3, 2, 1, everyone (bots too) stands in a fresh spawn orb at their pick for about 3 s with full health, shield and grenades, then plays on. The first kill of the live round scores, on both hosts.
- Wrong: a body keeps its warmup damage or position into live; a player stays bodiless; a body that cannot hit or be hit in live; a joiner's view jumps without the respawn feel (camera correction slide instead of a cut). Over: a respawn at a later round start or mid-live.

## Sequencing

1. `game_host.hpp` private `respawnForLive()` declaration and the Doxygen above; `game_host.cpp` `respawnForLive` and the `tick()` edge (builds and passes).
2. `spawnPromoted` sends the Welcome (builds and passes).

Disjoint from every other plan of this series. PLAN-unique-round-ids edits `game_server.*`, which this plan only calls.

## Out of scope / follow-ups

- Local play (`session/local_session.cpp`) does not run the rule: its ego respawns through `session/local_respawn.hpp` `respawnLocalEgo` and its bots through the session's roster. A follow-up plan should share the per-agent placement rule (hint, loadout, selectSpawn) between `GameHost` and local play.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (no geometry; the dedicated warmup-body cause was not reproduced, stated above)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
