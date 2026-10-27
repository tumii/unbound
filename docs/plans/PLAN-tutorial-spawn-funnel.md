# PLAN-tutorial-spawn-funnel: the tutorial's spawn screen accepts loadout clicks and picks

Status: ready
Pair: low
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27): "Spawn screen does not allow changing load out (cannot click loadout slot X)"; "Respawn points after the legs are not selectable (roof should be one and bottom of volcano)". The developer reported: clicking the roof or the volcano bottom did nothing.
Concept sources: guidance/unbound - gameplay.csv rows `,loadout (quick/graphical),choose the loadout you are going to spawn in next (either with graphical mouse interface or quick)` and `,spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout`. No deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the tutorial's map screen the nine loadout buttons are clickable, like the 1-9 keys, and a click inside a pickable spawn zone is taken whether the ego is alive or dead. Both fail today for one reason: the join funnel never gets a team in a tutorial, because the director assigns DEEP server-side and the funnel's team picks are disabled. The CSV's "graphical" loadout choice and spawn-where-you-want must work in the course that teaches them.

## Scope

- In:
  - In a tutorial session the funnel adopts the server's playable team and counts the loadout step as done. So the loadout rows enable (`app/shell_panels.cpp` disables them while `funnel.team` is unset), and `ui::canRequestSpawn` holds while the ego is dead.
  - Reproduction tests for an alive pick at the roof (pickable after k_leg_e) and at the volcano bottom (after k_volcano), at the funnel and at the director.
- Out: the size of the tutorial's spawn zones (2 m circles; PLAN-tutorial-course-geometry enlarges them); the refused-pick veil (PLAN-spawn-zone-readability); team buttons (still hidden and dropped in a tutorial); any change outside tutorial sessions.

## Current state

- `ui/join_flow.hpp` `JoinFunnel {team_count, team, loadout_confirmed, has_body, watching, auto_pending}`, `joinStage`: watching -> has_body -> !team (k_pick_team) -> !loadout_confirmed -> k_pick_spawn. `canRequestSpawn` is true only for k_pick_spawn and k_playing.
- `shell/funnel.cpp`: `beginFunnelFrame(state, screen, death, view, session)` forces `k_playing` in a tutorial unless the spawn screen was opened by M. `syncFunnelFromView` copies `server_team` when playable but never sets `join_funnel.team`. `applyFunnelPanelActions` drops team/auto/spectate in a tutorial; `funnel_loadout` -> `chooseSavedLoadout` -> `chooseLoadout` (++`loadout_picks`). `publishRespawn` (`shell/funnel_state.cpp`): `canRequestSpawn` first, then `acceptSpawnPick`; in a tutorial every request is `reserve_only` and reaches `TutorialDirector::notePick` (`app/session.cpp` ~1520).
- `app/shell_panels.cpp` `drawFunnelPanel`: each loadout row is `BeginDisabled(!funnel.team.has_value() || !suitAllowedForTeam(...))`. In a tutorial the team is never set, so every row is disabled, while the 1-9 keys route around the panel.
- So while the ego is dead (has_body false, team unset -> k_pick_team) every pick is dropped at `canRequestSpawn`. While alive (k_playing) the funnel issues the request.
- `TutorialDirector::notePick` (director.cpp ~348) accepts a point inside a pickable spawn zone's footprint (`pointInOrOnPlanShape`).

## Design

- `shell/funnel.cpp` `beginFunnelFrame`: in a tutorial session (`session.tutorial_active`), when `ui::teamPlayable(view.local.server_team, view.team_count)`, set `join_funnel.team = view.local.server_team`, `join_funnel.loadout_confirmed = true` and `join_funnel.watching = false` every frame. No TeamRequest is issued: the director already put the ego on that team. Outside a tutorial nothing changes.
- No change to `drawFunnelPanel`: with the team set its existing predicate enables the rows (the tutorial ego's team serves every suit).
- Reproduction first: write the tests below before the fix. If the alive-pick tests fail, fix the cause they show, under the contract here (an alive tutorial pick inside a pickable zone issues one reserve-only request at that point, and the director accepts it). If they pass, the alive failure in playtest was a click outside the 2 m circle, which PLAN-tutorial-course-geometry's larger zones and PLAN-spawn-zone-readability's veil address. Nothing more is done here.

### Public API sketch

```cpp
// shell/funnel.hpp, beginFunnelFrame's \detail gains:
///   In a tutorial session (`session.tutorial_active`) whose view names a playable server team
///   (ui::teamPlayable(view.local.server_team, view.team_count)), the funnel takes that team as
///   its own (`join_funnel.team`), counts the loadout step as done (`loadout_confirmed`) and is
///   not watching -- every frame, without issuing a TeamRequest: the tutorial director owns the
///   ego's team, so the funnel never walks team -> loadout there, and canRequestSpawn holds
///   whether or not the ego has a body.
void beginFunnelFrame(FunnelState& state, ScreenState& screen, DeathState& death,
                      SessionView const& view, ShellSession const& session);
```

## Acceptance criteria

1. In the tutorial from k_map on, on the M screen, clicking loadout row N acts like pressing N: the row tints and the next pick uses it. This holds alive and dead.
2. A click inside a pickable spawn zone (any pillar, roof_edge, roof after leg E, top floor after the pipe, volcano bottom after the tunnel) is accepted alive and dead; the next respawn (K, or the automatic one after a death) is there.
3. Outside tutorials: the funnel walks team -> loadout -> spawn exactly as before (existing funnel tests unchanged).

## Test contract

- `beginFunnelFrame` (`shell/funnel_test.cc`):
  - tutorial session, view server team 2 of team_count 2: after the call `join_funnel.team == 2`, `loadout_confirmed`, not watching, and no TeamRequest was issued;
  - the same with an unplayable server team (0 under team_count 2, the spectator sentinel): the funnel is unchanged;
  - non-tutorial session: unchanged in both cases.
- Pick while dead (funnel_test): a tutorial session, `has_body` false, a fixture map with a spawn zone linked to an open course zone; MapPress then MapRelease inside the zone -> one RespawnRequest with `reserve_only`, at the pressed point.
- Pick while alive: the same with `has_body` true and `map_edit_mode` from M.
- Director (`director_test.cc`, existing harness on the tutorial map): after driving to k_map (leg E complete), `notePick` at the "roof" spawn zone's anchor is accepted and the next K respawn lands in that zone. After driving to k_grab (k_volcano complete), `notePick` at the volcano-bottom spawn zone's anchor is accepted likewise. Use the anchors from `map.spawn_zones`, never literals.
- Must not be tested: the panel's ImGui drawing (no test seam); colours.
- Smoke: the dead-pick funnel case above.

## Playtest steps

Tutorial past leg E (or `/map tutorial` in a dev build), 3D, 1280x720 and 1920x1080:
1. M: the loadout buttons are clickable; click row 2: it tints; press K: you respawn in the medium suit.
2. Fall off a pillar; while dead press M and click the roof's spawn disc: the respawn lands on the roof.
3. After the tunnel, M and click the volcano bottom's disc: K respawns there.

## Sequencing

1. Tests (funnel dead/alive picks, director roof/volcano notePick); run them to see which fail.
2. `beginFunnelFrame` adoption + its doc; any alive-pick fix the tests showed.
Builds alone after each step. Not in parallel with PLAN-spawn-zone-readability (both edit `shell/funnel.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none new).
- [x] No new dependency edge violates MAP.md.
- [x] Simulation invariants hold (shell only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
