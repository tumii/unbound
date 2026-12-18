# PLAN-own-team-spawn-markers: a player sees only their own side's spawn markers

Status: ready
Pair: low
Backlog source: docs/backlog/advent-18-spawning.md ("spawn locations shall only be drawn of the own team")
Concept sources: none (no `guidance/` row covers spawn markers; no deviation or under-playtest file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 1. Can run in parallel with `PLAN-own-team-spawn-zones` and `PLAN-role-counts` (disjoint files).

## Goal

On the spawn screen, a player on a numbered team today sees every player's chosen spawn point, the enemy's included. That leaks where the other team will appear. After this plan the host sends each joiner only the markers of its own side, and the client draws only those, so the listen host and local play hide them too. Spectators and players who have not picked a team yet still see all.

## Scope

- In: one shared predicate `spawnMarkerVisibleTo`; `GameHost::spawnMarkersFor(peer)` drops rows the peer may not see; the client's spawn-marker overlay (`shell/frame_assembly.cpp` `spawnMarkersOf`) drops rows the picking team may not see.
- Out: spawn-zone drawing (`PLAN-own-team-spawn-zones`); the record feed and replays (`GameHost::spawnMarkers()` stays whole: a replay is watched like a spectator); the reservation rule (`reservationBlocks` already ignores the other side); the slow-cadence resend timing.

## Current state

- `src/unbound/rules/spawn_select.hpp:37` `sameSide(team_id, other_team)`: equal teams, or either is 0 (a teamless mode keeps everyone apart). `reservationBlocks` uses it, so a pick is refused only near a same-side marker.
- `src/unbound/server/game_host.cpp:441` `GameHost::spawnMarkers()`: the host ego's marker (team `m_server.teamOf(k_ego_agent_id)`), then each joiner's marker with team `joiner.agent_id ? m_server.teamOf(*joiner.agent_id) : joiner.pending_team.value_or(0)`. `:457` `spawnMarkersFor(peer)`: that list without the peer's own entry when the peer has no agent id. Doc at `game_host.hpp:1150`.
- `GameServer::teamOf` returns `k_spectator_team` (255, `unbound/game/game_mode.hpp:114`) for a spectator (`assignSpectator`, `game_server.hpp:553`).
- The listen host's own view gets `host.spawnMarkers()` whole (`src/unbound/session/host_session.cpp:438`).
- `src/unbound/shell/frame_assembly.cpp:63` `spawnMarkersOf`: one `SpawnMarker` per `view.spawn_markers` entry, an exclusion ring when `sameSide(m.team_id, pickingTeam(funnel))`, plus the local remembered spawn. Reached through `assembleFrame` (`frame_assembly.hpp:385`), whose doc at `:364` describes the markers. `pickingTeam` (`shell/funnel_state.cpp:36`) is the funnel's team pick, else the server's team; it is `k_spectator_team` while watching.
- STATUS: `docs/status/presentation.md` "Join funnel" bullet (spawn reservations). Playtest P-FUNNEL-15 covers markers between teammates; it stays valid.

## Design

- New leaf header `src/unbound/rules/spawn_marker_visibility.hpp`, target `//src/unbound/rules:spawn_marker_visibility` (header-only, deps `:spawn_select`, `//unbound/game:game_mode`). A new header, not an edit to `spawn_select.hpp`: that target has 128 reverse dependencies.
- `server:game_host` and `shell:frame_assembly` depend on it. Both edges (`server -> rules`, `shell -> rules`) are already in `scripts/dependency_rules.txt` (lines 1085 and 632).
- Server: `spawnMarkersFor(peer)` computes the peer's viewer team with the same expression `spawnMarkers()` uses for a joiner's team, then keeps only rows that `spawnMarkerVisibleTo(row.team_id, viewer_team)` accepts (and still drops the peer's own id-less entry). A peer that is not a joiner keeps today's result.
- Client: `spawnMarkersOf` skips a `view.spawn_markers` entry unless `spawnMarkerVisibleTo(m.team_id, pickingTeam(funnel))`. That covers the listen host and local play, whose views carry the whole list. The local remembered-spawn marker is always the player's own and is not filtered.
- No wire, snapshot or config change; no thread change.

### Public API sketch

```cpp
// src/unbound/rules/spawn_marker_visibility.hpp
namespace unbound {

/// \brief Whether a viewer on `viewer_team` may see a spawn marker held on `marker_team`: true
///   when `viewer_team == k_spectator_team`, else exactly `sameSide(marker_team, viewer_team)`
///   (equal teams, or either is 0). The one rule the host's per-peer marker list and the
///   client's map overlay share. Pure, constexpr.
/// \detail So: a spectator sees every marker; a viewer on team 0 (teamless mode, or no team
///   picked yet) sees every marker; a marker on team 0 is seen by everyone; a viewer on team t
///   >= 1 sees markers on t and on 0 only. A marker held by a spectator (marker_team ==
///   k_spectator_team) is seen only by spectators and by team-0 viewers.
[[nodiscard]] constexpr bool spawnMarkerVisibleTo(std::uint8_t marker_team,
                                                  std::uint8_t viewer_team);

}  // namespace unbound
```

```cpp
// src/unbound/server/game_host.hpp (doc change only, signature unchanged)
/// \brief The spawn-marker rows sent to the joiner at `peer` (as k_spawn_markers_batch
///   datagrams, encodeSpawnMarkerBatches): the rows of spawnMarkers(), in that order, that
///   spawnMarkerVisibleTo(row.team_id, viewer) accepts, where viewer is the joiner's team as
///   spawnMarkers() computes it (teamOf(agent id) with an agent id, else its pending team, else
///   0); the joiner's own entry is also left out when it has no agent id (it cannot recognise an
///   entry under k_unspawned_agent_id as its own). spawnMarkers() unchanged when no joiner is at
///   `peer`.
[[nodiscard]] std::vector<SpawnMarkerEntryData> spawnMarkersFor(PeerId peer) const;
```

`assembleFrame`'s doc (`frame_assembly.hpp:364`) and the `FrameOverlays::spawn_markers` field doc (`:183`) gain: "only the view's entries that `spawnMarkerVisibleTo(entry.team_id, pickingTeam(funnel))` accepts; the local remembered spawn is never filtered."

### Blast radius

| header | target | rdeps |
|---|---|---|
| `rules/spawn_marker_visibility.hpp` (new) | `//src/unbound/rules:spawn_marker_visibility` | new leaf |
| `server/game_host.hpp` (doc only) | `//src/unbound/server:game_host` | 88 |
| `shell/frame_assembly.hpp` (doc only) | `//src/unbound/shell:frame_assembly` | 16 |

The edits that change behaviour are in the two `.cpp` files. Size: 6 files (new header, `rules/BUILD.bazel`, `game_host.hpp/.cpp`, `server/BUILD.bazel`, `frame_assembly.hpp/.cpp`, `shell/BUILD.bazel`), 3 modules but each a few lines, about 30 coder turns.

### Derived data

None. No sim, wire, snapshot, kernel hash or map data changes.

## Acceptance criteria

- `src/unbound/rules/spawn_marker_visibility.hpp` defines `spawnMarkerVisibleTo` as sketched; `GameHost::spawnMarkersFor` and `spawnMarkersOf` both call it. Neither repeats the rule inline.
- `GameHost::spawnMarkersFor` for a joiner on team 1 of a two-team mode returns no row with team 2; for a spectator joiner, and for a joiner with no team, it returns every row `spawnMarkers()` has (minus its own id-less entry).
- `GameHost::spawnMarkers()` is unchanged: the record feed still carries every marker.
- `assembleFrame` with a view holding markers on teams 1 and 2 and a funnel picking team 1 yields `spawn_markers` with no team-2 marker; picking `k_spectator_team` yields both.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- `spawnMarkerVisibleTo` (header-only, `static_assert`s or a gtest): classes (marker, viewer): (1,1) true; (2,1) false; (1,2) false; (0,1) true; (1,0) true; (0,0) true; (2, k_spectator_team) true; (k_spectator_team, 1) false; (k_spectator_team, 0) true; (k_spectator_team, k_spectator_team) true; a four-team case (3,4) false.
- `GameHost::spawnMarkersFor(peer)` (existing host test fixtures): two joiners on teams 1 and 2 with markers, plus the host ego on team 1 with a marker. The team-1 joiner's list holds its own and the host's rows, not team 2's. The team-2 joiner's list holds only its own. A third joiner moved to spectators gets all three. A joiner with no agent id and no pending team gets all rows except its own id-less entry. The order of the kept rows is `spawnMarkers()`'s order.
- `assembleFrame`: as in the acceptance criteria, plus a teamless mode (all markers on team 0, picking team 0): every marker drawn. Local play's remembered spawn is drawn while not playing whatever the picking team.
- Smoke: a `GameHost` with two joiners on opposite teams that both send spawn requests; after `tick()`, the `k_spawn_markers_batch` datagrams sent to each peer decode to rows of that peer's team only.
- Not tested: the slow-cadence resend timing, colours and exclusion-ring radius values.

## Playtest steps

- P-FUNNEL-25 Enemy spawn markers hidden (`./play --host` on `ubd_drop`, `bots 0`, tdm, 1280x720; a second `./play --connect 127.0.0.1` and a third client, the second on the host's team, the third on the other team). Every player picks a spawn point and stays on the spawn screen.
  - Correct: host and second client each see two markers (their own and the teammate's), never the third client's; the third client sees only its own. After the third client picks SPECTATE and presses M, it sees all three.
  - Wrong: a marker of the other team on any team player's map.
  - Over-corrected: the teammate's marker missing, or a spectator seeing none.

Supersedes no existing step (P-FUNNEL-15 stays: it covers markers within one side).

## Sequencing

1. Add `rules/spawn_marker_visibility.hpp` and its target in `src/unbound/rules/BUILD.bazel` (`hdrs`, deps `:spawn_select`, `//unbound/game:game_mode`, visibility as `:spawn_select`'s). Builds alone.
2. `server`: `game_host.cpp` `spawnMarkersFor` filter, `game_host.hpp` doc, the new dep in `src/unbound/server/BUILD.bazel` `:game_host`. `bazel test //src/unbound/server/...`.
3. `shell`: `frame_assembly.cpp` `spawnMarkersOf` filter, `frame_assembly.hpp` docs, the new dep on `:frame_assembly`. `bazel test //src/unbound/shell/...`, then `tools/run_tests.sh`.

Disjoint from `PLAN-own-team-spawn-zones` and `PLAN-role-counts`: they may run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
