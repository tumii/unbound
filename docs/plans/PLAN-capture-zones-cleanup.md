# PLAN-capture-zones-cleanup: lost picks after a mode change, stale zones after a map change

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the material is "Leftovers for the cleanup plan" in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player whose picked side base is gone is never refused once per second after the mode changes. Nothing of the old map's side bases shows after a map change, and a side base that cannot be captured in the running mode is not on the spawn screen.

## Scope

In: the four fixes below, the comments and tests listed.

Out, accepted as they are (planner defaults of 2027-01-01, told to the developer):
- A joiner with a delayed view can learn a side base's live owner through spawn requests.
- A joined client whose very first spawn hold is ended by the loss sees the spawn screen about 300 ms late.

Out, as issue files the orchestrator files at the merge:
- low: in a clamped (2D) local session a respawn moved to another zone keeps the plane of the original pick (`session/local_session.cpp` `serve_ego_respawn`); the shell's own `active_slice` would have to move with it.
- nit: at go-live in local play a held body without a remembered request is refused where the host moves it; it needs two flag zones.
- nit: a CTF with kill scoring would need `isZoneFlag` in `flagKillMultiplier` and in the teamless hold score; no such mode exists.

Out, for the branch end or later: the row in `k_game_versions` (after `main` is merged in), everything at the join with the visual fidelity branch, a heavier rim for marked structures (waits for P-FUNNEL-46).

## Current state

- `src/unbound/session/host_session.cpp`, `client_session.cpp`, `local_session.cpp`: each keeps the last pick (`last_spawn_state`, `last_spawn_request`) for a duel promotion and passes `has_value()` as `has_confirmed_spawn` to `duelSpawnState`. A lost pick stays there, so after CTF changes to duel the session asks for it again each second and is refused each time. The host itself has forgotten it and would use its default pick (`game_host.hpp`, promotion entry).
- `client_session.cpp` `adopt_session_info`: on a new map name it only clears `mode_announced`. `announced_match_state` keeps the old map's `zone_owners`, and `zoneOwnersForMap` (`shell/funnel_state.hpp`) checks only their count.
- `match_event_ring` in all three sessions survives a map change, and the shell names a zone by the loaded map, so an old "[SIDE BASE FLAG]" line can turn into another zone's name for up to 15 s.
- `src/unbound/shell/frame_assembly.cpp` fills `spawn_zone_effective_teams`. In a team mode other than CTF a flag zone stays neutral all match, since only CTF seeds its flag (`seedsZoneFlags`, `src/unbound/server/flag_presence.cpp`).
- No issue file is closed.

**Depends on `main`.** `main` is not merged into the branch yet. It has changed `client_session.cpp` (among others the map change path and the team memory at a mode change), `local_session.cpp`, `frame_assembly.*`, `session_datums.hpp` and `game_host.hpp` since the fork. This plan starts after that merge, which the developer runs. The coder finds the places by the names above, not by line.

## Design

- **Lost pick at a promotion.** All three sessions ask one predicate whether the remembered pick is still usable, and pass the answer as `has_confirmed_spawn`. Nothing is cleared, so there is no new state. With an unusable pick the player picks on the spawn screen, or the host's ladder uses its default.
- **Map change, client.** Where `adopt_session_info` finds a new map name, it also empties `zone_owners` in `announced_match_state` and in the published match view. Empty means authored owners until the new map's match state arrives.
- **Map change, events.** Events that name a zone leave the ring: in the client at the same place, in the host and in local play where `HostCommandOutcome::world_rebuilt` is handled. All other lines stay. A `/restart` drops them too, which is harmless.
- **Side base out of play.** For a viewer on a numbered team, a neutral flag zone is passed on as `k_zone_closed` when the announced mode does not seed zone flags; `spawnZoneShown` then hides it. Spectators and team 0 see what they see today. Before the mode is announced nothing is hidden. Outlines do not change: neutral and closed both give the normal outline.
- The mode rule moves to a header both server and shell can use; `seedsZoneFlags` calls it. Existing module edges only (`server` and `shell` to `rules`, `session` to `rules`).

### Public API sketch

`src/unbound/rules/zone_flag_mode.hpp`, new leaf target `//src/unbound/rules:zone_flag_mode`, dependency `//unbound/game:game_mode`:

```cpp
/// \brief Whether a match of `mode` puts the flags of k_flag zones into the world, so that those
///   zones can be captured: true for k_ctf only. Pure.
[[nodiscard]] constexpr bool modePlaysZoneFlags(ModeKind mode);
```

`src/unbound/session/session_agent.hpp`:

```cpp
/// \brief Whether a pick at world point (x, y) can still be replayed for `local_team`:
///   !spawnSpotLost(map, local_team, owners, x, y), with `owners` = `state.zone_owners` when it has
///   one entry per map zone, else empty (the authored owners).
/// \detail What a session thread passes on as `has_confirmed_spawn` of a pick it holds. Pure.
[[nodiscard]] bool pickStillUsable(GameMap const& map, MatchStateData const& state,
                                   std::uint8_t local_team, double x_mm, double y_mm);
```

`duelSpawnState`'s comment: "whether the caller holds a funnel-confirmed spawn that is still usable (pickStillUsable)".

`src/unbound/session/session_feed.hpp`:

```cpp
/// \brief Removes from `ring` every event that names a zone (`zone_index != k_flag_no_zone`); the
///   rest keeps its order. For a map change: the index would name another map's zone.
/// \pre `ring` is non-null.
void dropZoneEvents(std::deque<MatchEventTag>* ring);
```

`src/unbound/shell/frame_assembly.hpp`, `spawn_zone_effective_teams`: "a k_zone_neutral entry becomes k_zone_closed when `spawn_zone_team` is a numbered team, `match.mode_announced` holds and !modePlaysZoneFlags(match.mode)".

Comments:
- `game_host.hpp`: "Delayed joiners" names the lost-spot line and refusal among the live answers, and that a delayed joiner can learn a zone's owner from them; "Lost spot" says that a joiner without a pending team is judged as team 0, and that a request `selectSpawn` moved into the zone stays on record; its wrap.
- `session_datums.hpp` `respawn_refusals`: add "a lost spawn spot".
- `host_session.cpp` and `client_session.cpp` at the remembered pick: a lost one is kept but not replayed (`pickStillUsable`).
- Wraps: `rules/match_stats.cpp` at `flagIndexOf`, `server/flag_denials.cpp`, `server/flag_presence.hpp` `seededFlags`, `server/game_server.hpp` `zoneOwners()`.

`src/unbound/render/team_outline.cpp` uses `toFloat(Color)` in place of its own division.

### Blast radius

Dependents, at 02c6a5395: `//src/unbound/server:game_server` 193, `//src/unbound/shell:session_datums` 162, `//src/unbound/server:game_host` 123 (all three comments only, in one commit), `//src/unbound/session:session_agent` 40, `client_session` 31, `host_session` 25, `frame_assembly` 22, `local_session` 17.
Size: 18 files, 7 of them with comments or one line only, in four modules, about 50 coder turns. It is above the usual dozen because each session has its own copy of the promotion and the event ring.

### Derived data

None.

## Acceptance criteria

1. After CTF with a lost pick changes to duel, no session asks for that pick again: no repeated refusal or chat line on the host, a joined client and in local play.
2. A usable pick is replayed at a promotion as before.
3. From the announcement of a new map until its match state, a client's view has no zone owners, also when both maps have the same number of zones.
4. After a map change no event in a session's match view names a zone of the old map; other events stay.
5. On `ubdev_side_base` in tdm a player on team 1 does not see the side base on the spawn screen, and a spectator sees it in grey; in ctf both see it.

## Test contract

- `modePlaysZoneFlags`: every `ModeKind`. `seededFlags` tests pass unedited.
- `pickStillUsable`: a point in a neutral, own and enemy side base, in the home zone, in no zone; owner lists of 0, the right and another size; team 0.
- `dropZoneEvents`: empty ring, none, some and all with a zone; order kept.
- Each session: CTF, pick in the side base, zone lost, change to duel in warmup: at most one refusal and one line over 3 s of ticks. The same with a home pick: one body, no refusal.
- Client session: two maps with equal zone counts; the view between session info and match state.
- Frame assembly: neutral zone in ctf, tdm and with the mode not announced, for viewers on team 1, team 0 and a spectator; an owned zone is never closed.
- `GameServer::resetWorld` on the same map: a captured zone is 0 after it and after the next tick. `withdrawHeldBody` keeps the uid.
- Smoke scenario: host and one client on `ubdev_side_base` in ctf: capture, lose, change to duel, both spawn.
- Do not test: line texts beyond `k_spawn_spot_lost_line`, retry intervals.

## Playtest steps

None new. P-FUNNEL-45 and P-FUNNEL-46 stay as the runway holds them and go into `docs/PLAYTEST.md` at the branch end: both judge what a person sees over a link. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `zone_flag_mode`, `seedsZoneFlags`, frame assembly.
2. `pickStillUsable` and the three promotion sites.
3. `dropZoneEvents`, the client's zone owners at a map change.
4. Comments and `team_outline.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No new number; every criterion was checked against `spawnSpotLost`, `spawnZoneShown` and `zoneOwnersForMap`.
- [x] Every "Current state" claim is cited from code read on the branch. Not established: how these places look after the merge of `main`.
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest IDs exist in the runway; no "with tests" in coder steps; no merge asked of the coder.
- [x] No new module edge.
- [x] Blast radius filled in; wide headers change in comments only, in one commit.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
