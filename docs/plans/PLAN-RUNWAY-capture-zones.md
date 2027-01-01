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

Chosen by the developer, 2027-01-01:

11. Piece 2 runs as two plans (2 and 2b), so the branch has five plans before the cleanup instead of decision 4's four.
12. A zone flag gives its carrier and its hunters nothing for now: no capture, grab or return count, no role points, no carrier kill, no flag denial (decision 1 applied to every flag stat). He may add a score later; that is not part of this series.
13. An owned zone's stand detects enemies for its owner like a team's own flag stand, with half the radii (50 m full, 125 m sparse).

Planner defaults, 2027-01-01, told to the developer with plans 3 and 3b; he may still change them:

14. A lost pick is forgotten for good: taking the zone back does not restore it. A living player whose pick is lost gets the chat line at once and the spawn screen at his next death.
15. Only a body still in its spawn hold is taken out; a player whose hold is over stays in the lost base.
16. Piece 3 runs as two plans (3 the host, 3b local play and the client), so the branch has six plans before the cleanup.
17. Piece 4 is split too (4 data, 4b messages and markers, 4c look), so the branch has at least eight plans before the cleanup.
18. Messages call a side base's flag by the zone's name in the map. The HUD score panel keeps showing only the two team flags.

Chosen by the developer, 2027-01-01:

19. Every player sees a neutral side base on the spawn screen, in grey and not pickable.
20. Piece 4c runs with the `normal` pair.

Planner defaults, 2027-01-01, told to the developer with plans 4c to 4e; he may still change them:

21. The look is three plans (4c flag and zone, 4d the mark in the map, 4e drawing it), all `normal`, so the branch has ten plans before the cleanup.
22. The mark is `"outline_color": "team"` on a structure (the request's own words) and works for every base, home bases included: the structure belongs to the nearest spawn zone and takes that zone's live team. So a marked home base has its team's colour in every mode.
23. A side base the enemy owns is not on the spawn screen, like every enemy spawn zone.

Planner defaults for the leftovers marked "Decide", 2027-01-01, told to the developer, no answer yet; he may still change them:

24. In a team mode that cannot capture side bases, players do not see them on the spawn screen; spectators do.
25. The bake rejects a mirrored spawn zone linked to a flag zone.
26. A joiner with a delayed view may learn a side base's live owner through spawn requests; accepted.
27. The spawn screen about 300 ms late, when the loss ends a joined client's very first spawn hold; accepted.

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
| `//unbound/state:events` | 668 | 2 |
| `//src/unbound/sync:serialization` | 374 | 2 |
| `//src/unbound/rules:match` | 203 | 2b |
| `//src/unbound/rules:spawn_select` | 167 (168 at 7910b5a03) | 3 |
| `//src/unbound/server:game_server` | 189 (at 7910b5a03) | 2b, 3 |
| `//src/unbound/server:game_host` | 121 (at 7910b5a03) | 3 |
| `//src/unbound/shell:funnel` | 24 (at 7910b5a03) | 3b |
| `//src/unbound/session:local_session` | 16 (at 7910b5a03) | 3b |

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

1. **Map format and test map**, `Pair: normal`, no dependency. State: merged (db1bd9b4a), plan deleted.
   Zone kind `flag`, a flag stand's zone link, the neutral value of `effectiveSpawnZoneTeam`, bake checks, editor, `ubdev_side_base`.
2. **The flag, in the sim and on the wire**: `Pair: normal`, needs 1. State: merged (8883af23e), plan deleted.
   `FlagSpawn::zone_index` (which zone a flag captures), `FlagLive::owner_team`, `FlagEvent::zone_index`; `isZoneFlag` and `flagTeam` ("whose flag is this"); the touch rules; snapshot version and kernel hashes; the owned stand's detection. Touches no renderer.
2b. **Match rules**: `Pair: normal`, needs 2. State: merged, plan deleted.
   CTF seeds the zone flags; `zone_owners` follows their owners and is neutral on the go-live tick; zone flags count for no score, stat or overtime.
3. **Spawning, the host**: `Pair: normal`, needs 2b. State: merged, plan deleted.
   One shared predicate `spawnSpotLost`. The host refuses a request for a lost spot, forgets a lost pick and takes a held body out of the world with no death counted; `k_match_state` goes out at once on an owner change. No new wire reason (`k_no_spot`), the chat line says why.
3b. **Spawning, local play and the client**: `Pair: normal`, needs 3. State: merged, plan deleted.
   The shell forgets the remembered spot; local play's own respawn path follows the host's rule. Adds P-FUNNEL-45.
4. **Whose flag, in the data**: `Pair: normal`, needs 2b. State: merged, plan deleted.
   `MatchEventData::zone_index` on the wire, and `winner_team` = the zone's owner at the event, so the owner hears the flag alarm; the overview's flag team is the owner; replay facts leave zone flags out of passes.
4b. **Messages and markers**: `Pair: normal`, needs 4. State: merged, plan deleted.
   Log and announcement name the base ("[SIDE BASE FLAG]") with a tone per viewer; flag markers, spectator rows and voice timers follow the owner.
4c. **Look of flag and zone**: `Pair: normal`, needs 2b. State: merged, plan deleted. The neutral zone is a hueless grey (`spawnZoneEffect`), the flag MERC's red.
   The MERC flag in its owner's colours in 3D, 2D and on the compass; the neutral zone on every player's spawn screen; the scene viewer's `--zone-owner`. Touches the renderers: write to the visual fidelity session first.
4d. **The structure mark in the map**: `Pair: normal`, needs 1. State: merged, plan deleted. Map format version 3.
   `"outline_color": "team"` on a structure, resolved by the bake to the nearest spawn zone; map format version 3; editor; the three boxes of `ubdev_side_base`. Rebuilds nearly everything and bakes every map again.
4e. **Team outlines drawn**: `Pair: normal`, needs 4c and 4d. State: merged, plan deleted.
   Marked structures take the live team colour of their base in 3D, the 3D map view and the 2D side view. Adds P-FUNNEL-46. Touches the renderers, as 4c.
5. **Cleanup, maps and tools**: `PLAN-capture-zones-cleanup-maps.md`, `Pair: low`, needs 4e. State: ready; can run before `main` is merged in.
   Bake errors for side bases that cannot work, the route runner, scene tools, the editor check.
5b. **Cleanup, play**: `PLAN-capture-zones-cleanup.md`, `Pair: normal`, needs `main` merged into the branch (the developer runs that merge). State: ready.
   A lost pick after a mode change, the old map's zones after a map change, side bases hidden in team modes that cannot capture them. Names three issue files for the orchestrator to file.

## Branch state (orchestrator)

- Forked from `main` at 7a2dc00e8; `main` last merged in: never.
- On the branch so far: `.smoke-deferred`, this runway, pieces 1, 2, 2b, 3, 3b, 4, 4b, 4c, 4d and 4e (snapshot format 91, both kernel hashes moved by the layout alone). Unit stage 1226 of 1226. Smoke has not run on any of it.
- Open issue files the branch filed: none.
- Overlap with `feature/visual-fidelity-opus-5-6` (its session, 2026-12-31), for pieces 2 and 4: that branch has rebuilt the flag drawing and none of it is on `main`: new `flag_form.*` and `flag_cloth.*`, `flag_mesh.*` mostly rewritten, uploads in `suit_mesh_upload.*`, drawing in `renderer3d_impl.cpp`. Keep the owner-colour rule in one small function outside `flag_mesh.*`, so it can be put onto the new meshes. Open there now, best left alone: `entity_effects.*`, `entity_renderer.*`, `primitives.*`, `renderer.*`, `renderer3d_impl.cpp`, `ski_dish.*`. The orchestrator writes to that session before a piece that changes the flag's state or colour in the renderers starts.

## In flight (orchestrator)

`PLAN-capture-zones-cleanup-maps.md`, coder in a worktree of its own (`git worktree list`), branched from this commit. `PLAN-capture-zones-cleanup.md` waits for the merge of `main`.

## Resume here (orchestrator)

Order: the developer merges `main` in (below), best while no agent works here; `PLAN-capture-zones-cleanup-maps.md`, which can run before that merge; `PLAN-capture-zones-cleanup.md`, which needs it; then the branch end. The visual fidelity session (`free-12-21`) offers to join the renderers when the second of the two branches reaches `main`. Scene viewer pictures on the real card only (`UNBOUND_GPU_SYNC=1` if ever on the software driver, which grew to 11 GB). After each merge tell the planner (`planner-12-31`). The machine is shared with the visual fidelity session: 2 jobs, 2500 MB, `taskset -c 6,7,14,15`, no build below 5000 MB available, until that session frees more.
`main` is not merged in yet: the merge touches `.claude/skills`, which the sandbox protects, so the developer runs `git -C .claude/worktrees/capture-zones merge main`. Until then the branch's agent files still name the older smoke rule, so briefs state the test rule themselves: `bazel test --config=quiet //...` (cached), no smoke. Piece 2 overlaps `main` in `unbound/state/BUILD.bazel` only.

## Leftovers for the cleanup plan (orchestrator)

From piece 1:
- `map_compile_lib.cpp`, both `"zone"` parsers (spawn zone, objective): a value above the int32 range wraps without an error (4294967296 becomes zone 0). Fail before the cast, with one documented message.
- A spawn zone with `"mirror": true` linked to a flag zone opens both halves of the map for one base, since zones and stands are never mirrored. Decide: reject it in the bake, or leave it (documented in `map_compile_lib.hpp`; no shipped map does it).
- `map_flag_modes.hpp` lines 10-14: `one_flag` needs a team-0 stand that links no zone.
- Tests: the whole message for a non-integer objective `zone`; a mirrored copy keeps its zone link and bake messages count in the baked list.
- The uneven comment above `validateSpawnZones` in `map_compile_lib.cpp`.

From piece 2:
- `route/route_follow.cpp` `startRouteRun` seeds `initialFlags` unfiltered: a runner touching a linked stand grabs the zone flag and jumps to its return legs.
- Scene viewer: event digest and expectations do not show `zone_index`.
- Tests: two lines for the new fields in `WelcomeWorldHoldsOnlyTheRecipientTheFlagsAndTheHeadFields`; `AChangedZoneFlagOwnerReachesTheReceiverThroughADelta` sits in the wrong suite.

From piece 2b:
- Broken comment wraps: `match_stats.cpp` 135-137, `flag_denials.cpp` 62-64, `seededFlags` in `flag_presence.hpp`, `zoneOwners()` in `game_server.hpp`.
- Test: a captured zone is 0 after `GameServer::resetWorld` on the same map, and stays 0 after a tick.
- A CTF with kill scoring (none exists) would need `isZoneFlag` in `flagKillMultiplier` and in the teamless hold score.

From piece 3:
- The sessions' promotion memory (`host_session.cpp` 297, 488-491; `client_session.cpp` 1475, 1495-1498) keeps a lost pick: after CTF changes to duel, a player who dies in warmup before picking again gets one chat line and one refusal per second until he picks. Clear it on a refusal for a lost spot, or on a mode or map change.
- The bake accepts a two-team map whose only spawn zones belong to flag zones; its players are refused at go-live. Require a zone that serves each of teams 1 and 2 while the flag zones are neutral.
- Decide: a delayed joiner with a pending team can learn a zone's live owner by sending `reserve_only` requests into it (`applySpawnRequest`). Accept it, or answer a delayed joiner without the line.
- `game_host.hpp`: "Delayed joiner" does not name the lost-spot answer among the live ones; "Lost spot" says nothing of a joiner without a pending team (team 0), nor that a request moved into the zone by `selectSpawn` stays on record; the uneven wrap before "Lost spot".
- Test: `withdrawHeldBody` keeps the uid.

From piece 3b:
- The promotion memory of local play does the same (`local_session.cpp`, `last_spawn_state`, about 908): after CTF changes to duel with a lost pick, the ego gets a held body there and loses it again once per second until he picks.
- In a clamped (2D) session a respawn moved to another zone keeps the plane of the original pick (`serve_ego_respawn`, `clampedTo(request.slice)`): after the move at go-live the first live tick projects the player onto it, up to 90 m from his zone on `ubdev_side_base`.
- At go-live in local play a held body without a remembered request is refused, where the host moves it (needs two flag zones).
- Decide: a joined client whose first spawn hold is ended by the loss sees the spawn screen about 300 ms late (`shell/death.cpp`; the refusal arrives before the body leaves the view). The smallest fix delays genuine refusals of a re-pick.
- `shell/session_datums.hpp`, `respawn_refusals`: its list of reasons lacks the lost spot.


From piece 4:
- `net/messages.hpp` `encodeMatchEvent`: name the legal range of `zone_index` (-1 to 254); the bake has no limit on the number of zones, and a flag event of a zone past 254 would be dropped by every reader.
- Recordings and builds of this branch from before piece 4 (snapshot format 91 already) open, but lose their match events without a message. Nothing to fix; keep no such recordings.

From piece 4b:
- After a map change an event line still on screen (up to 15 s, an announcement 2.5 s) looks its zone up in the new map, so "[SIDE BASE FLAG]" can turn into another zone's name: `shell.cpp`, the `announcementsFrom` and `eventLogFrom` calls. Neither the host, local nor client session empties `match_event_ring` on a map change.
- A cap on the length of a zone name in the bake (the plan's own follow-up).

From piece 4c:
- `tools/scene_replay` refuses `--flag-ahead` but silently ignores `--zone-owner`: add it to `firstStagingOption` (`scene_replay_args.cpp` 46), the header's list and the test.
- Decide: in a team mode other than CTF a map with a flag zone keeps it neutral all match, so players see a grey side base nobody can take. Hide it there, or leave it.
- At the join with the visual fidelity branch: `addFlag` needs two teams, `flagTeam(flag)` for the colours and `flag.spawn.team_id` for the faction (mesh, glow, skin); the marker's colour read must end up as `flagTeam`, too. An owned side base flag is hard to tell from that team's home flag beyond about 10 m (same cloth, only the pole differs): the rebuilt MERC flag should be known by its outline alone. Shoot both from 60 m after the join (P-FUNNEL-46 names that distance).
- Seen in the pictures, older than this branch: the red CAPTURE marker is dim on a night sky (about 2.9:1), and a carrier's nameplate is hard to read on the bright cloth (ISSUE 26-12-17-03 is near it).

From piece 4d:
- `transformMapOrientation`'s Doxygen does not say that it keeps the order of structures and spawn zones, on which the baked index depends (the code does).
- The layout comment at the top of `world/map_data.cpp` leaves out each layer's `fade_color`, `fade_start_mm` and `fade_full_mm`.
- A bad outline value in a feature block ("Team") is refused with a message that offers "team", which is refused there, too.
- The editor's checkbox was never seen in a browser: a check in `maps/tools/editor_check/check.py` (drives Chromium) for showing it, hiding the colour field and undo, or a playtest step.

From piece 4e:
- Two maps with the same number of spawn zones: after a map change a joined client uses the old map's zone owners until the new map's match state arrives, now also for the outlines (`client_session.cpp` 529, `announced_match_state`; `zoneOwnersForMap` only compares the count).
- `render/team_outline.cpp` divides by 255 by hand; `toFloat(Color)` exists.
- At the join with the visual fidelity branch: the team colour replaces the outline colour only, stays flat (not shaded, bloomed or thinned; teal has the least contrast), closes at 60 m, and shows even where the new look turns default outlines off; neutral stays clearly different from both teams; 3D, spawn screen and 2D agree. Reshoot `structure_team_outline_a_side_base.sh` and the 60 m shots (`generated/sv/capture-zones-4e/far.sh`) for all three owners.
- If the 1 px line proves too weak in motion (P-FUNNEL-46): a heavier rim for marked structures only.

For the branch end: the event layout and the snapshot format changed on this branch, so after merging `main` a new row in `k_game_versions` is required. `git merge-tree` against `main` conflicts in `docs/STATUS.md` and `server/game_host.hpp`.

## Held playtest steps (orchestrator)

Area FUNNEL:

- P-FUNNEL-45 Losing a side base over a link. `./play --host` with mode ctf, `bots 0`, `respawn_delay_s = 8`, kill cam off, then `/dev_test_map ubdev_side_base`; a second client `./play --connect 127.0.0.1`. Host on CORE, client on DEEP, both in the light suit. The host carries the side base's flag to its own flag at home, then presses K and picks a spot in the side base; while the host waits there for SPAWN NOW, the client carries the side base's flag to its own flag.
  Correct: the host's waiting view ends at once, the spawn screen opens with the side base no longer marked as the host's and no spot of its own on the map; the chat says "that spawn zone is not your team's: pick a new spot"; a pick at home spawns as usual. Repeat with the host alive outside the side base when it falls: nothing interrupts play, the chat line appears, and the next death lands on the spawn screen.
  Wrong: a kill or death is announced, the camera jumps or stays black, the host is put at another base without asking, or the screen closes by itself. Over-corrected: a host standing in the side base with its spawn over is thrown out of play.

- P-FUNNEL-46 A side base changes hands in play. `./play --host`, mode ctf, `bots 0`, default graphics, 1280x720, 3D, then `/dev_test_map ubdev_side_base`; a second client `./play --connect 127.0.0.1`. Host on CORE, client on DEEP. The host carries the side base's flag to its own flag at home while the client watches the side base from about 60 m, skiing past it; then the client does the same.
  Correct: from that distance the client can tell at a glance who holds the base, by the flag and by the box's outline, also while moving; both change together at the capture; the flag reads as a MERC flag; the spawn screen shows the neutral base in grey, clearly not one's own.
  Wrong: the outline is lost against the ground or the sky or flickers in motion, the owned flag is taken for a team's home flag, or the grey zone looks open for a pick. Over-corrected: the coloured outlines draw more attention than players do.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches". The merge into `main` waits for the developer's word.

## Open decisions for the developer

None that blocks a piece.
