# PLAN-RUNWAY-death-respawn: a body at every death and the death cam timeline, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/death-respawn`, worktree `.claude/worktrees/death-respawn`
Concept rows: guidance/unbound - gameplay.csv row "respawn (k-out),there is a bind for suiciding and respawning; in a game where teamplay and positioning means more than k/d-ratio this is paramount" (K stays suicide and release); no deviation file touches it. The camera timeline has no concept row: the developer's request below is the source.
Source: the developer's request of 2026-12-20, quoted:

> Scrutinize the spawn funnel fix that landed earlier this week. I feel it is only a bandaid (you go to M screen automatically if client does not get a body).
> The real fix is probably that at a player death, instantly a new body shall be provided in spawn lock; the zoom out shall be timed as follows: for 2s zoom out to orbit, stay until 3s before respawn timer ends, slerp to ego view for 2s, in user camera mode (usually 1st), stay for the final second. I.e., you only stay static in overview for respawn times >5s; for shorter periods, always the latest part wins (so 1s and below you instantly are in ego in hold; for 3s and below you instantly slerped to ego, for 4 you would move up, but halfway up would be slerped to the body.
> Kill cam is an additional overlay that does not influence these timings, you join the camera once you closed/aborted the killcam and are at the same position you were if you had killcams disabled.

Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").
A planner or orchestrator that picks the series up starts cold from the usual cold start plus this file, read on the branch; nothing that matters may live only in a session or in `.handover/`.

Bootstrap: the branch and its worktree were made from `main` at `50a713fc4`; this runway, its plans and `.smoke-deferred` were written into the worktree uncommitted. The orchestrator's first act on the branch is to commit them together.

## Goal of the series

After a death a human player always has a body: the server gives it, in the death's own tick, a body held until release at the player's last spawn pick and loadout.
The client never asks for a re-spawn after a death any more, so the class of defect behind the playtest report (a published re-spawn that never became a body, the camera stuck at the world origin under the map, only M helping) has no path left to happen; where the server cannot give a body it says so, and the shell opens the spawn screen at once.
The 2 s arrival fallback that landed on 2026-12-16 (`k_respawn_arrival_timeout_ns`) goes.
On top of the guaranteed body the death view becomes one camera timeline, timed against the respawn hold, with the kill-cam as an overlay that never shifts it.

Must not change: the simulation kernel and its hash, the snapshot format, bots (they still do not respawn), the shootout fighter flow, the tutorial's own respawn, the 2D backend's death view, the K suicide while alive.
The wire gains one message type (`k_respawn_refused`); the game version is cut at the merge into `main`.

## Why the bandaid is a bandaid (findings, 2026-12-20)

- The 2026-12-16 plan (`PLAN-respawn-arrival-fallback`, deleted at `67074417e`) recorded "Not established: why the body did not arrive in the playtest". Its probe `probes/funnel-camera-fov-1/` showed only the symptom: a held re-spawn published at the death edge that never turns into a body leaves `awaiting_respawn`/`automatic_respawn_in_flight` set forever.
- Today the after-death body is client-initiated: `shell/death.cpp` `updateDeath` publishes the held re-spawn on the death edge only with `had_real_spawn` and a remembered spot, `GameHost::applySpawnRequest` (`server/game_host.cpp`) applies it subject to the spawn-request spacing, a held team request, `spawnRefusalFor` and `resetAgent`'s silent gates, and a refusal reaches the client only as a chat line plus a Welcome that looks like success (ISSUE 26-08-04-11 (b)). Every one of these is a place where the body can silently not come; the shell then has no way to tell "late" from "never".
- A server-made body in the death tick removes the request, its refusal paths on the client side and every shell flag that waits for it. The one remaining "no body" outcome is a server decision, and the server now states it (`k_respawn_refused`).
- The same flow already exists for one case: the go-live respawn (`GameHost::respawnForLive`) gives every agent a body from its last spawn request and sends the joiner one plain Welcome. The death respawn follows it.

## Decisions that bind

All taken with the developer on 2026-12-20.

- D1 Series shape: a runway on `feature/death-respawn`, merged into `main` once at its end.
- D2 Always a body: on every death of a human (local play's ego, a listen host's ego, a joiner's agent) outside the tutorial and outside `k_shootout`, the server gives the agent a body held until release (`AgentSpawn::hold_until_release`) in the death's own tick, at its last spawn request's spot and loadout, with the session's spawn hold (`respawn_delay_s`). The client never publishes a re-spawn because of a death.
- D3 Refusal is explicit: when the server gives no such body (no spawn request on record, out of lives, suit full, a round gate), a joiner gets `k_respawn_refused` and the ego's session view counts it; so does a refused non-reserve spawn request from the spawn screen. The shell opens the spawn screen at once on a refusal (after a kill-cam on screen ends).
- D4 The 2 s arrival fallback is removed (developer: "Remove it"). M stays the manual way out.
- D5 Death cam timeline (developer's words above): rise from the death to the top view in 2 s; hold the top view until 3 s before the hold ends; descend to the ego view in 2 s; the ego view, still held, for the final second. Phases are anchored to the end of the hold and the later phase wins, so the static top view only shows for holds over 5 s. The formal rule is in `PLAN-death-cam.md`.
- D6 The kill-cam is an overlay: the timeline runs beneath it from the death; when the kill-cam ends, is skipped or aborted, the camera is where it would be with kill-cams off.
- D7 The death cam runs for every death cause (killed, suicide, crater) and whether the `kill_cam` setting is on or off (today the zoom-out follows only suicide and crater, and only with `kill_cam` on).
- D8 A re-pick during the hold (M then a spot, or a loadout pick) resets the hold, as today. Coming back from the spawn screen to play with the body still held counts as a finished rise: the camera is at the top view and stays there until 3 s before the hold ends (developer: "if you re-picked, you were on the M screen, that is to be equivalent to the full zoom out").
- D9 K during the death cam or a kill-cam cuts to the ego view of the held body at once and latches the release; a click (any other input that requests the release in play) latches the release only, and the camera stays on the timeline. M opens the spawn screen.
- D10 Bots are unchanged: they do not respawn.

Engineering choices of the planner (the developer may overrule; each is restated in its plan):

- E1 Holds between 1 s and 3 s: the descent starts at the death and is squeezed into the time left before the final second (never starts part-way, which would jump). 2 s hold: a 1 s descent, then 1 s ego.
- E2 Side view (`ViewMode::k_side`): there is no ego pose to descend to through `app::followCameraPose`; the death cam ends where the descent would start (a cut to the chase camera).
- E3 The 2D backend keeps today's death view (no timeline), as the zoom-out needs `supports_mouselook` today.
- E4 The rise starts where today's zoom-out starts (`ui::deathZoomStartPose`, 6 m behind and 4 m above the last live feet position).
- E5 A refusal that arrives while the predicted body still lives waits until there is no live body (the reliable message can overtake the snapshot that shows the death).
- E6 (developer, 2026-12-20) The prefix-pack maps (`t1_*`, `t2_*`, `ta_*`) are outside the default rotation and block nothing on this branch. Performance gates such as the death cam's cleared start (2 ms) apply to the other maps (the postfix defaults `*_t1`, `*_t2`, `*_ta`, and `ubd_*`, `ubdev_*`).

## Measured facts

Dependents (`bazel query 'rdeps(//..., T)' | wc -l` at `50a713fc4`):

| Target | Dependents |
|---|---|
| `//src/unbound/net:messages` | 253 |
| `//src/unbound/shell:session_datums` | 133 |
| `//src/unbound/server:game_host` | 88 |
| `//src/unbound/session:session_view` | 65 |
| `//src/unbound/ui:death_zoom` | 22 |
| `//src/unbound/shell:death` | 20 |
| `//src/unbound/shell:frame_assembly` | 16 |
| `//src/unbound/session:local_respawn` | 14 |

Code facts the plans rest on (read at `50a713fc4`):

- `stepWorld` prunes a dead body; `WorldStepEvents::deaths` (`unbound/state/events.hpp` `DeathEvent`) names each victim of the tick; `GameServer::events()` returns the last tick's.
- A body with `hold_until_release` set never counts its hold below one tick (`physics/physics_world.hpp`); `LocalPlayerView::spawn_release_ready` is `hold_until_release && 0 < hold <= k_physics_tick_ns` (`session/session_view.cpp`).
- A held body takes no damage (`applyDamage` no-ops while `spawn_hold_remaining_ns > 0`), so a player cannot die again before release.
- A joined client keeps its agent id across deaths (only a map change resets `JoinerLink::local_id`); `GameClient::applySnapshot` adopts the local agent from every snapshot, so a lost Welcome does not lose the body.
- `app::deathCamClearStart` at `e315376c9` (probe `probes/death-respawn-5-1/`, `-c opt`, best of 3, deaths at map corners and centre): worst 28.7 ms on a default map (`ubd_skatepark`), 244 ms on a prefix pack (`ta_sun_star`). DR-5 carries the bounded search and the orchestrator's round 2.
- Default `respawn_delay_s` is 3.0 (`config/game_config.hpp`): with the default, the death cam is a 2 s descent from the death pose and 1 s in the ego view; the top view only shows with a configured delay over 5 s.

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes.
- Kernel hash and snapshot format: must stay as on `main`. One new message type (`k_respawn_refused = 47`); the game version is cut at the merge into `main`.
- Playtest step IDs taken on the branch: `P-FUNNEL-40` to `P-FUNNEL-49`. Issue files: the usual date IDs.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".

## Pieces

| Id | Plan | Pair | Depends on | State |
|---|---|---|---|---|
| DR-1 | the host's death respawn, `k_respawn_refused`, refusals of spawn requests | normal | none | merged |
| DR-2 | local play's death respawn, the refusal count in the session view (local, host, client, kill-cam spool) | normal | DR-1 | merged |
| DR-3 | the shell on the always-a-body flow, refusal to the spawn screen, the fallback removed | high | DR-2 | merged |
| DR-4 | `PLAN-death-cam.md`: the death cam timeline, kill-cam overlay, K cut | normal | DR-3 | merged |
| DR-4b | `PLAN-death-cam-descent-orientation.md`: the descent's look at the held body's view target | normal (tie-breaker used) | DR-4 | merged |
| DR-4c | `PLAN-death-cam-rise-framing.md`: the rise looks at the death site for its first second (ISSUE 26-12-20-12) | normal | DR-5 | merged |
| DR-6 | `PLAN-slice-wars-round-end-bodies.md`: every human duelist gets a held body at a slice-wars round end | normal | DR-3 | merged |
| DR-7 | `PLAN-death-respawn-cleanup.md` (branch-end cleanup; the name is free again since DR-5's plan was deleted) | low | all others | ready (2026-12-21): the spawn retry's first wait includes the host's interval, two doc fixes, one shell nit, three tightened tests; every other leftover was checked as already fixed, dropped, or kept as an issue file (listed in the plan) |
| DR-5 | `PLAN-death-respawn-cleanup.md` (the earlier plan of that name) | low | DR-6 | merged. Probes 5-2 and 5-3 (2026-12-20): the bounded search with a precomputed max terrain returns identical results and is faster on every map (the `ubd_rabbit_hole` slowdown was the per-call `maxTerrainHeightMm`). The worst default map is `ubd_skatepark` at 5.4 ms, so ISSUE 26-12-20-10 is narrowed. |

DR-1 and DR-2 touch disjoint files but DR-2 reads DR-1's GameHost API: run them in order. DR-3 and DR-4 both change `shell/death.*`: in order.
Between DR-1 and DR-3 the branch is in a mixed state on purpose (the old shell still publishes a re-spawn on a bodiless death edge, which the host answers as a re-placement of the held body); nothing ships from the branch before DR-4.

## Branch state (orchestrator)

- Forked from `main` at `50a713fc4`; `main` last merged in: never.
- Branch head after the last merge: b9eb0ddeb (DR-4c), unit gate green at 1100 tests.
- Open issue files the branch filed: 26-12-20-10 (rise path build up to 7.4 ms on `ubd_skatepark`), 26-12-21-10 (back-off frame inside a wall), 26-12-21-04 (`death_cam_posed` on DeathState), 26-12-21-05 (viewmodel pop-in at the hand-off), 26-12-21-06 (terrain tone changes with camera height), 26-12-21-07 (no tutorial-director fixture), 26-12-20-12 (Decide: rise framing), 26-12-20-14 (local play never fills the ladder, so the local round-end respawn never fires).

## In flight (orchestrator)

None.

## Resume here (orchestrator)

Every piece is merged (DR-4c last). Left: the branch-end steps (merge `main`, reconcile docs, final cleanup of the leftovers below, cloud gate). The branch merges into `main` only on the developer's word. Before the branch end: time `deathCamClearStart` (ISSUE 26-12-20-10) and settle the two open decisions below (slice-wars round end, shootout waiter refusal).

## Leftovers for the cleanup plan (orchestrator)

- DR-4c: the art critic's shots took only yaw pi/2 (equal to the top view's yaw), so the travel's yaw blend and a death on the ground surface are unphotographed (P-FUNNEL-41 covers them); the critic's in-wall frame is ISSUE 26-12-21-10. Review nits: `shell.hpp` does not promise the frame's top view stays constant while the cam is in play (the from-top shell test assumes it); `cam.rise.value_or(openDeathCamRise(...))` in `shell.cpp` builds the fallback each call; the coder's commits do not name a shot point.

- DR-5: `round_ids_smoke_test.cc:160-163` loop can run zero times (vacuous; the plan's "bodiless after the death" premise was false: the death respawn answers in the same tick); a replacement spawn request to a joiner with a body never moved it to x=1000 in 2000 steps (unexplained, likely ignored while bodied). Test-only pins: the remaining-hold "one tick left" case cannot tell flooring from no subtraction; the skatepark test picks fov 1.0 and aspect 16/9.

- DR-6 review nits: `local_session.hpp` refusals paragraph leaves a stray short line "///   `tutorial` (default"; the plan's "depending on `:game_server` only" was too narrow (`round_end_respawn` also needs `physics:types` and `game:match_event`); the plan's "Smoke:" case is covered by `RoundEndHostTest.TheIntermissionEndsInTheNextRoundsStart` in the unit stage.

- DR-1 tests call `GameHost::resetTeamsForNewMode()` outside its `\pre` (after `setModeRules` and `changeMap`) as the public way to clear last spawn requests while bodies stay (`snapshot_delta_test.cc`, `net_session_test.cc` `k_gone` row, the two `k_no_spot` tests in `death_respawn_test.cc`): relax the `\pre` or route them through `changeMap`.
- DR-2 untested: a tutorial death gets no death respawn (no tutorial-director fixture in `src/unbound/testing/`), the remembered pick kept across `/map` and `/restart`, and the session-hold branch of a local death respawn whose `selectSpawn` point is not the pick (`local_session.hpp`; header-only fix, tester not rerun on it).
- `death_respawn_smoke_test` (seven loopback cases with 0.5 to 2 s wall-clock bounds) runs in the unit stage; move it to `manual` + `smoke` if it flakes.
- A client spawn request sent within the host's 250 ms spawn-request interval is re-sent once by the spawn retry before its deferred answer arrives (harmless; decide whether the retry should respect the interval).
- DR-3 departs from its plan's wording on purpose: any armored body (held or not) clears `awaiting_respawn`; only a live body clears `after_death` and `respawn_refused` (orchestrator's call, reviewer_high agreed).
- DR-3 nits: `refused_before_death` can outlive a refusal that answered no death edge until a live body (harmless; a later held-body death would land on the spawn screen); `respawn_refused` Doxygen no longer covers every way it is set; `funnel.hpp` class Doxygen reflowed into one paragraph ("Frame order" and tutorial sentences); `StepShellTest` smoke allows 4 frames for the zoom start where the header promises the count frame; suicide detection is this frame's count rise only (a client K suicide whose count precedes the held snapshot starts a needless grace).
- Nit: `AnEgoOutOfALiveShootoutRoundCountsARefusedRespawnLocal` could check that the private round line arrives (`takeLocalChat`), not its wording.
- Nits: vacuous body checks after the rewrite in `game_host_hardening_test.cc` (`ARawAndAReliable...`, `AThrowingWelcome...`; a position check against the new request restores them) and the zero-trip `!j.hasBody()` loop in `round_ids_smoke_test.cc`.
- DR-4 departs from its plan on purpose (plan deleted): the descent is a quadratic arc lifted above the straight line from low starts, and the start moves past solid geometry on its line to the top view (`app::deathCamClearStart`, new edge `shell -> render:camera_arm`); both art-critic blockers.
- DR-4 nits: `DescendDeathCamPoseTest` calls into `ui::detail`; `/*repeat=*/true` argument comments in `routing_test.cc`; `DeathState::death_cam_posed` is shell frame state on the death module's struct (routing reads last frame's value); `deathCamClearStart`'s `\pre` names `buildRegionIndex` where `cameraPointClear` needs `validateLayerOrder`; the shell test for the rise passing the cleared start checks height, not equality; the remaining hold's one-tick offset, floor and nullopt untested; the kill-cam skip delay counts from the death (up to 300 ms earlier than before).

- DR-4b departs from the developer's "one rotation" wording, accepted by the developer: yaw and pitch blend separately (one rotation spins the picture through the pole), the view target is pushed at least 10 m ahead of the camera along the own heading, and the first turn's direction is fixed once. Known limitations, judged in playtests, no blocker: a death ahead of the spawn glides in backwards looking down at ground ahead (reads as a lost camera); a spawn facing its own map edge passes a frame about two-thirds sky at s ≈ 0.84; deaths 2 m apart on either side of the own line half-turn opposite ways; the turn reaches about 5–6° per frame.
- DR-4b nits: `BeforeTheTurnEndsThePitchFollowsTheDocumentedBlend` checks the pitch only, no yaw value inside the blends (a long-arc σ would pass); `k_death_cam_view_target_mm`'s `\brief` omits its role as the minimum lead ahead of the camera; the plan's per-frame figures come from an uncommitted model.
- Pre-existing, seen by the DR-4b critic: the first-person viewmodel pops in at the death cam's hand-off (about 170 px in 10 ms); terrain shade and grid change with camera height, so the descent flickers in tone.

## Held playtest steps (orchestrator)

### Funnel

- P-FUNNEL-40 Death loop over a real link: `./play --host` (ctf, `dangerous_crossing_ta`, `bots = 4`) and a second machine `./play --connect <host IP>`; on the client, die twenty times by every cause (shot by a bot, K, crater from the highest point), half of them clicking repeatedly and pressing K during the zoom-out and kill-cam. Correct: every time the client ends up in play on a held body at its last pick (SPAWN NOW countdown, then release on K or click), or with M on the spawn screen; the camera is never under the terrain or below the map; passing through a building is expected; no spawn screen opens by itself. Wrong: any death that leaves the client in play without a body, a K/M prompt with an empty timer, or a camera at the map's origin.

- P-FUNNEL-41 Death cam timing (local play `./play`, ffa, `bots = 2`, `respawn_delay_s = 8`, first person): press K. Correct: the camera backs straight away from the body for about 1 s without turning, keeping the body in the centre, then travels to the top view, arriving about 2 s after the death; it stays still, at "spawning in 3.0 s" glides down into first person on the held body in about 2 s, arriving at "spawning in 1.0 s" with no jump or turn at the arrival; sounds follow the camera. Wrong: any cut, a turn by more than half a circle, arriving early or late by more than a quarter second. Repeat with `respawn_delay_s = 4` (the camera backs away for 1 s without turning, then glides down onto the body, no pause), `3` (a short hop through the sky from the death site to the body, coming down from above), `1` (first person at once). Then `view_mode = third`: the glide ends exactly in the third-person view behind the body. Die once well ahead of your spawn along the way it faces, and once behind it: the glide down turns one way only, never flips or spins, and ends on your own view; note whether the backwards glide over ground ahead reads acceptably.
- P-FUNNEL-42 Kill-cam overlay (same, `respawn_delay_s = 8`, kill cam on): get shot by a bot; click once the kill-cam may be skipped. Correct: the camera is where it would be without the kill-cam: at the top view if the death was more than 2 s ago, part-way up otherwise; the countdown is unaffected. With the kill cam off the lift starts at the death for a shot death too. Wrong: the lift starts over after the kill-cam, or the camera snaps to first person.
- P-FUNNEL-43 K, click and M during the hold (same, `respawn_delay_s = 8`): a click while the camera is up keeps it moving and the body starts moving at "ready" without another input; K cuts to first person at once and the body starts at "ready"; M opens the spawn screen, a new pick returns to play at the top view with the countdown restarted, and the glide down comes 3 s before its end. In the last second (first person on the held body) the player HUD shows, not the spectator HUD.

- P-FUNNEL-44 Slice-wars round end: `./play --host` with `game_mode = slice_wars` on `ubd_slice_valley`, plus one `./play --connect` client; both pick a spawn. Correct: when one kills the other, both screens show the death cam down onto a held body (the winner's too, with no death counted); after the intermission both release and the next round runs; the front has moved one slice. Wrong: the winner stays in play on its old body, either player is left without a body, or a spawn screen opens by itself. Then switch the host to another mode and back to slice wars (both clients now spawned by the default pick, no pick of their own) and play a round end: if a player stays bodiless, the spawn screen must open so they can pick.

Notes: on `main` these supersede P-AUD-15 (the 4 s zoom listener) and the zoom-out parts of P-REP-09; at the branch end the orchestrator checks the rest of `PLAYTEST.md`'s "zoom-out" steps (P-REN-147 and the cutaway steps): they keep their purpose (a high camera after a death) but need "with the kill cam on" and "4 s" wording dropped and `respawn_delay_s = 8` set so the top view shows.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches". The orchestrator merges into `main` only on the developer's word. No tag, no recordings to re-capture (old client recordings play: replay ignores the new message type, DR-2 asserts it).

## Open decisions for the developer

None. Decided:
- Slice-wars round end: everyone gets a held body at round end (the winner included); goes into DR-5.
- Shootout waiters: the refusal and spawn screen stay on this branch; the upcoming friendly-spectator plan (on `main`) puts queued players into a pseudo-spectator mode that observes only their own team.
- Death-cam rise (ISSUE 26-12-20-12): the camera keeps the death site in view for the first 1 s of the rise, then turns toward the top view; goes into DR-4c.
- Death-cam rise, revised (developer, 2026-12-21). Probe death-rise-1 showed that looking at the site while flying the straight line flips by 180° and whips by up to 17° per frame. The new rule:
  - For the first 1 s the camera backs straight away from the site along its start view line, 50 m, with no rotation ("no rotation => easy for players to understand").
  - From 1 s to 2 s it goes along the path to the top view.
  - Buildings are passable; only terrain ("floors") blocks. The developer: "go through buildings, but not through floors => that way bases do not pose camera path issues". So an indoor death backs out through the walls, and the structure part of the cleared start goes.
  - Terrain in the way: the path from 1 s arcs up over it; if the arc is blocked too (a cave ceiling), the camera cuts past the blockage as today.
  - Out of scope: flying out through a base's hallways and door ("would be cool … not in scope now").
- Branch end (developer, 2026-12-21): the branch merges into `main` after the cleanup plan (DR-7).
  - The 7.4 ms rise-path hitch on `ubd_skatepark` is accepted for the merge; ISSUE 26-12-20-10 stays open.
  - The grey in-wall frame of an indoor back-off ships; ISSUE 26-12-21-10 stays open.
  - The client's spawn retry respects the host's spawn-request interval (in DR-7).
