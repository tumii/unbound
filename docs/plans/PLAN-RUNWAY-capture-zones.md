# PLAN-RUNWAY-capture-zones: spawn zones captured by flag, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/capture-zones`, worktree `.claude/worktrees/capture-zones`
Concept rows: `guidance/unbound - gametypes.csv` row 15 "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones"; `guidance/unbound - gameplay.csv` row 23 "spawn-where-you-want, after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout". No `guidance/deviation-*.md` touches either row.
Source: the developer's request, quoted:

> 2-team maps can optionally have neutral spawn zones (team 0) that can be captured. How is it captured: by bringing its attached flag to your base; once you touched it to your home team flag at its stand, the spawn zone is yours (still flies a merc flag but in your team's color); you can now not pick that flag up, but the enemy can, to bring it home to capture that spawn zone from you.
> Captured spawn zones work like normal ones as long as you own them. If the territory is captured while you spawn, the spawn is aborted and you need to re-pick your spawn location. Same if you die and [had] that location picked -> back to picking a new one since you[r] last one was invalidated.
> Prepare also that territories owned by one team get e.g. outlines in that team's color (that should be generally the case for bases, if you set that option in the map: outline color: team (rather than the map default)

Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").

## Goal of the series

In CTF, a map can carry neutral side bases. A team captures one by carrying its MERC flag to its own flag at home, spawns there while it owns it, and loses it when the enemy does the same. A spawn into a lost zone is aborted and the player picks again. Marked structures show the owner's colour.
Every existing map plays and looks as before: no shipped map gets such a zone or a marked structure in this series.

## Decisions that bind

Chosen by the developer, 2026-12-31:

1. **No point.** A zone capture gives no team score. Capture stats and flag-held overtime count only the two team flags.
2. **Only marked structures** take the owner's outline colour (a per-structure mark in the map file), not every structure in the zone.
3. **First map:** a generated internal test map (`ubdev_side_base`). No shipped map changes.
4. **Four plans on this branch**, merged into `main` once.

Planner defaults, told to the developer on 2026-12-31 with no objection; he may still change them:

5. A neutral zone serves neither team. An agent of team 0 (every agent of a teamless mode) may spawn there.
6. The zone's flag is in the world only in CTF. In the other team modes the zone stays neutral, so closed to both teams.
7. An owner's touch on its zone's flag lying in the field returns it to its stand. The zone stays the owner's until the enemy has brought the flag home.
8. Capturing needs the carrier's own **team** flag at home at its stand. The stand of an owned zone does not count.
9. Going live from warmup makes every zone neutral again. A player whose pick lies in one starts in its team's nearest zone (what `selectSpawn` does today); nobody is sent back to the spawn screen at that moment.
10. A marked structure uses its normal outline while its zone is neutral.

## Measured facts

No probe so far. Dependents (`bazel query 'rdeps(//..., <target>)' | wc -l`, at 499d64a59):

| Target | Dependents | Piece |
|---|---|---|
| `//unbound/structure:structure_style` | 1167 | 4 |
| `//src/unbound/world:map_data` (`spawn_zone.hpp`, `map_data.hpp`) | 1111 | 1, 4 |
| `//unbound/state:flag` | 871 | 2 |
| `//unbound/kinematics:flag` | 593 | 2 |
| `//src/unbound/net:messages` | 323 | 3 |
| `//src/unbound/world:map_compile_lib` | 289 | 1, 4 |
| `//src/unbound/rules:match` | 203 | 2 |
| `//src/unbound/rules:spawn_select` | 167 | 3 |

What the code already does, so no piece rebuilds it:

- Live zone ownership: `MatchState::zone_owners` -> `MatchStateData::zone_owners` (one byte per zone, `net/messages.cpp`) -> `SessionView::match.zone_owners` -> the spawn pick (`shell/funnel_state.cpp` `acceptSpawnPick`) and the zone overlay (`shell/frame_assembly.cpp`).
- `GameHost::respawnHeld` answers a death in its own tick with a held body at the last requested spot, or with `k_respawn_refused`; the client then opens the spawn screen (`shell/death.cpp`). Local play has its own copy of this path (`session/local_session.cpp` `answer_ego_death`, `serve_ego_respawn`).
- `selectSpawn` silently pulls a request outside the team's zones to the nearest zone. Piece 3 has to refuse before it.
- The 3D flag takes its cloth from `factionOfTeam(flag.spawn.team_id)` and its colour from `paletteTeam(palette, flag.spawn.team_id)`, two separate reads (`render/renderer3d_impl.cpp`), so a MERC flag in a team's colour is a change of the second alone.

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes. `feature/visual-fidelity-opus-5-6` also changes the renderers; whichever merges second resolves.
- Kernel hash and snapshot format: may change (piece 2). Map format version: may change (pieces 1 and 4).
- Issue IDs and playtest step IDs: take the next free ones on the branch; the branch end checks them against `main`.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".

## Pieces

1. **Map format and test map**: `PLAN-capture-zones-1-map.md`, `Pair: normal`, no dependency. State: ready.
   Zone kind `flag`, a flag stand's zone link, the neutral value of `effectiveSpawnZoneTeam`, bake checks, editor, `ubdev_side_base`.
2. **Flag and match rules**: `PLAN-capture-zones-2-flag.md`, needs 1. State: planned (not written).
   - `FlagLive::owner_team` (0 = nobody), on the wire: snapshot version, kernel hashes and replays change together. A capture of a team-0 flag sets it to the capturer's team.
   - One predicate for "whose flag is this": `spawn.team_id` when numbered, else `owner_team`; `flagIsOwn` and `flagHandleable` follow it. The CAPTURE rule in `resolveFlagTouches` takes the first flag that `flagIsOwn`; it must instead ask for the flag whose `spawn.team_id` is the agent's team (decision 8).
   - `seededFlags`: CTF also seeds the stands linked to a zone; every other mode leaves them out, the MERC-flag modes included.
   - `stepMatch`: a linked zone's owner is its flag's `owner_team`; owners reset in the same step as a `ResetFlags`, because `respawnForLive` reads them in that tick.
   - Decision 1: the `k_captures` bank, `rules/stats.cpp` captures and returns, `rules/match_stats.cpp` role points and `carriedFlags()` for overtime skip zone flags. The rabbit and ftdm presets keep scoring their MERC flag.
3. **Spawning**: `PLAN-capture-zones-3-respawn.md`, needs 2. State: planned (not written).
   - One shared predicate "this spot lies in a flag zone that does not serve this team, and in no zone that does", used by the host, by local play and by the client.
   - The host refuses such a spot with a new `RespawnRefusalReason`, at a death and at a request. It takes a body out of the world while its spawn hold runs, with no death counted. The match state is sent at once on an owner change.
   - The client forgets the remembered spot, so the spawn screen opens without a pick. The client session decodes the refusal's reason today but publishes only a count.
4. **Look**: `PLAN-capture-zones-4-look.md`, needs 2. State: planned (not written). Recommended `Pair: art-ultra`, for the developer to decide.
   - MERC flag cloth in the owner's colour in 3D, 2D, minimap and compass; flag markers for an owned zone flag; event log and announcement wording for a zone capture.
   - The structure mark in the map format, resolved to the owner's outline colour each frame.
5. **Cleanup**: `PLAN-capture-zones-cleanup.md`, written at the branch end.

## Branch state (orchestrator)

- Forked from `main` at 7a2dc00e8; `main` last merged in: never.
- On the branch so far: `.smoke-deferred`, this runway and the plan of piece 1; no code.
- Open issue files the branch filed: none.
- Overlap with `feature/visual-fidelity-opus-5-6` (its session, 2026-12-31), for pieces 2 and 4: that branch has rebuilt the flag drawing and none of it is on `main`: new `flag_form.*` and `flag_cloth.*`, `flag_mesh.*` mostly rewritten, uploads in `suit_mesh_upload.*`, drawing in `renderer3d_impl.cpp`. Keep the owner-colour rule in one small function outside `flag_mesh.*`, so it can be put onto the new meshes. Open there now, best left alone: `entity_effects.*`, `entity_renderer.*`, `primitives.*`, `renderer.*`, `renderer3d_impl.cpp`, `ski_dish.*`. The orchestrator writes to that session before a piece that changes the flag's state or colour in the renderers starts.

## In flight (orchestrator)

Nothing.

## Resume here (orchestrator)

Piece 1 is queued behind the three large-scoreboard plans on `main` (`PLAN-live-match-counts`, `PLAN-large-scoreboard-view`, `PLAN-large-scoreboard-key`) and starts once this session has its quarter of the machine. Before its coder: merge `main` into the branch, so the scoreboard's message and shell changes are in, and read piece 1's "Current state" against the result. The planner writes piece 2 next.

## Leftovers for the cleanup plan (orchestrator)

None.

## Held playtest steps (orchestrator)

None.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches". The merge into `main` waits for the developer's word.

## Open decisions for the developer

None that blocks a piece. The pair of piece 4 is asked when it is written.
