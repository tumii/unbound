# PLAN-death-respawn-shell: the shell on the always-a-body flow; a refusal opens the spawn screen

Status: ready
Branch: feature/death-respawn
Pair: high
Backlog source: the developer's request of 2026-12-20, quoted in `docs/plans/PLAN-RUNWAY-death-respawn.md` (piece DR-3; decisions D2, D3, D4).
Concept sources: guidance/unbound - gameplay.csv row "respawn (k-out),there is a bind for suiciding and respawning; ..." (K stays suicide while alive and release while held).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After DR-1 and DR-2 the server answers every death in its own tick: a body held until release, or a refusal the session view counts.
The shell still behaves as if it had to ask: it publishes a held re-spawn on the death edge, waits on `automatic_respawn_in_flight`, and gives up after 2 s (`k_respawn_arrival_timeout_ns`).
This plan removes all of that: the shell recognises a death from the server's answer, waits only for that answer, and opens the spawn screen the moment a refusal arrives. The 2 s fallback goes (developer, D4).
The camera stays today's zoom-out; DR-4 replaces it.

## Scope

- In: `shell/death.{hpp,cpp}` death edge, landing, refusal handling and the removal of the death-edge publish, the automatic in-flight flag, the arrival fallback and `death_respawn_published`; the same flags' readers in `shell/funnel.{hpp,cpp}` and `shell/shell.cpp`; `app::afterDeathView` / `AfterDeathView` removed from `shell/killcam.{hpp,cpp}`; the ego's last live pose for the zoom start (`shell/cameras.{hpp,cpp}`); closing ISSUE 26-09-30-35.
- Out: the camera timeline, the kill-cam overlay rules and K's cut (DR-4). Picks from the spawn screen, the loadout re-pick and the loadout reservation keep publishing as today (they are the player's own requests). The tutorial's respawn. 2D.

## Current state

Read at `50a713fc4` plus DR-1/DR-2 (on the branch):

- `shell/death.cpp` `updateDeath`: the death edge is `ego_had_body_last_frame && !local.has_body` (not tutorial, not watching); on it the shell ends map-edit mode and, not waiting for a turn, after a real spawn with a remembered spot, publishes the held re-spawn (`publishHeldRespawn`), sets `awaiting_respawn` (`noteRespawnPublished`), `automatic_respawn_in_flight` and `death_respawn_published`; in play with no kill-cam on it starts the kill-cam grace (`app::k_killcam_start_grace_ns`, 300 ms) when the held re-spawn was published and a kill-cam can follow, else lands (`landAfterDeath`, which opens the spawn screen per `app::afterDeathView(death_respawn_published)`). The body chain then clears the flags on a live body, clears them while waiting for a turn, opens the spawn screen when bodiless in play with nothing awaited and no kill-cam/grace/zoom/crater zoom, and runs the 2 s "stalled" fallback.
- With DR-1/DR-2 the server builds the held body in the death's tick, so the shell mostly never sees `has_body` false after a death: it sees a live body replaced by one that is `heldForRelease`; the local death count (`SessionView::local_death.count`, from the kill event over the reliable stream) may come a few ticks before or after that snapshot; a client that predicted the lethal hit sees the body vanish first.
- `LocalPlayerView::respawn_refusals` (DR-2) rises once per refused spawn request or death respawn.
- Readers of `automatic_respawn_in_flight`: `shell/funnel.cpp` line 248 (`waiting` for RespawnKey), `shell/shell.cpp` line 235 (`m_body_waiting`), line 868 (the death prompt), line 919 (`spawning_in_flight` label). `app::afterDeathView` is read by `death.cpp` and documented in `session_datums.hpp` line 298 and `killcam.hpp`.
- `shell/cameras.cpp` `updateListener` sets `last_ego_pos_mm` / `last_body_yaw` from any body, held ones included; `leaveMouselook` also reads `last_ego_pos_mm` for the side slice and must keep doing so.
- ISSUE 26-09-30-35 (`docs/issues/low-26-09-30-35-held-respawn-stale-state.md`, one item (b) about a stale `death_respawn_published`), linked from `shell/death.hpp`.

## Design

Module `//src/unbound/shell` only (death, funnel, killcam, cameras, shell, session_datums comment). No new dependency edge, no wire or sim change.

### DeathState

Removed: `automatic_respawn_in_flight`, `bodiless_wait_since_ns`, `death_respawn_published`, and the constant `k_respawn_arrival_timeout_ns`.
Added:

- `bool after_death`: the current life's death has been taken (a death edge ran); cleared by a live body (armor above 0 and not `spawnHeld`). A death edge runs only while it is false, so the several signals of one death start one edge.
- `bool death_answer_pending`: a death was taken while the view had no body, and neither a body nor a refusal came since. It takes over every reader of the in-flight flag: K latches while it is set; the bodiless-in-play rule does not open the spawn screen while it is set.
- `bool ego_unheld_body_last_frame`: last frame's view had a body that was not `spawnHeld`.
- `std::optional<std::int64_t> vanish_wait_until_ns`: a body vanished in play with no death counted; until this time the shell waits for the death's count or a body before treating it as no death.
- `std::uint32_t seen_respawn_refusals`: `LocalPlayerView::respawn_refusals` as last consumed.
- `bool respawn_refused`: a refusal came for this death while a kill-cam or the grace was on; the landing opens the spawn screen. Cleared by `openSpawnScreen`, `forgetSpawnPicks` and a live body.

`forgetSpawnPicks` also clears `after_death`, `death_answer_pending`, `vanish_wait_until_ns` and `respawn_refused`; it leaves `seen_respawn_refusals` alone (the view's count is per session and never goes back).

### The death edge (updateDeath)

Not in a tutorial, not watching, `after_death` false, and one of:

- (a) held: `ego_unheld_body_last_frame` and `heldForRelease(view.local)` (the server's answer arrived as a snapshot);
- (b) counted: the local death count rose this frame and the view has no live body (no body, or a `spawnHeld` one);
- (c) a body vanished (`ego_had_body_last_frame && !has_body`) with no count rise: not an edge yet. Set `vanish_wait_until_ns = now + app::k_killcam_start_grace_ns` (the same bound the kill-cam grace uses for the kill event trailing the snapshot) if unset. While it runs, (a) or (b) take the edge as usual; when it passes without either, it is cleared and the view is treated as a non-death body loss (a team move, a round reset): the bodiless-in-play rule below applies as today.

On the edge: `after_death` true; map-edit mode ends; `vanish_wait_until_ns` cleared; `death_answer_pending = !view.local.has_body && !waiting`; nothing is published. In play with no kill-cam on: when `session.killcam_possible`, not a counted suicide this frame and `app::killCamLead(context.respawn_hold) > 0`, the kill-cam grace starts (as today, without today's "a held re-spawn was published" condition); otherwise the death lands.

The zoom-out start (the `death_counted` block) is unchanged except its start pose: `ui::deathZoomStartPose(cameras.last_live_ego_pos_mm, cameras.last_live_body_yaw)` (new fields, below), so a death answered by a held body does not start the zoom at the spawn point.

### Landing (landAfterDeath, and applyDeathCommand's "land")

Waiting for a turn: play. `respawn_refused`: the spawn screen (`openSpawnScreen`) with `funnel.reopen_with_spot = ui::reopenWithSpot(join_funnel, remembered spot)`, as the map key. Otherwise play (`enterPlay`): the body is held, or the answer is pending, or there was no death (the bodiless rule then decides).

### Refusals

Each frame, after the death edge and before the body chain: when `view.local.respawn_refusals != seen_respawn_refusals` and the view has no live body (E5 of the runway: a refusal that overtakes the death's snapshot waits), consume it: `seen_respawn_refusals` takes the value; `death_answer_pending`, `awaiting_respawn` and `spawn_release_latched` clear; then, not in a tutorial and not watching: with a kill-cam on or the grace running, `respawn_refused` is set; else in play the spawn screen opens as in "Landing"; on the spawn screen nothing more happens (the server's line says why).

### The body chain

- A body sets `had_real_spawn` and clears `death_answer_pending`.
- A live body (armor above 0, not `spawnHeld`) clears `awaiting_respawn`, `after_death`, `respawn_refused`, and leaves a spawn screen for play unless in map-edit mode (unchanged otherwise).
- Waiting for a turn clears `awaiting_respawn`, `death_answer_pending` and the latch (as today for the in-flight flag).
- Bodiless, outside a tutorial, in play, `awaiting_respawn` and `death_answer_pending` false, no vanish wait, not watching, no kill-cam, grace, zoom-out or crater zoom: the spawn screen opens (today's rule with the new flag).
- The stalled fallback block is deleted.

### Latch and re-pick

- A latched release lapses when nothing is held and no death answer is pending (`!(held || death_answer_pending)`), off `k_playing` or with a kill-cam on (today with the in-flight flag).
- The loadout re-pick also publishes while `death_answer_pending` (spot remembered, hold kind `had_real_spawn`), so a pick made in the frames before the held body arrives is not lost; the host re-places the body then (DR-1's request path).

### Readers in the shell

`funnel.cpp` RespawnKey `waiting` = `held || death.death_answer_pending`; `shell.cpp` `m_body_waiting` and the death prompt read `death_answer_pending` where they read the in-flight flag; the `spawning_in_flight` label becomes `death.awaiting_respawn && !local_view.has_body` (only a pick from the spawn screen awaits now).

### Cameras

`CameraState` gains `last_live_ego_pos_mm` and `last_live_body_yaw`, set by `updateListener` exactly like `last_ego_pos_mm` / `last_body_yaw` but only from a body that is not `spawnHeld`. `last_ego_pos_mm` keeps its meaning and readers (`leaveMouselook`).

### Deletions

`app::AfterDeathView`, `app::afterDeathView` (`killcam.hpp/.cpp`) and their tests; the `session_datums.hpp` line 298 sentence names the landing instead ("the shell lands the death"). ISSUE 26-09-30-35: the file and its link in `death.hpp` are deleted (the field it is about no longer exists).

### Public API sketch

`shell/death.hpp` (the `DeathState` Doxygen's list of fields the funnel writes changes accordingly: `death_answer_pending` replaces `automatic_respawn_in_flight`):

```cpp
struct DeathState {
    /// A respawn picked by the player (spawn screen, loadout re-pick) was published and its body
    /// has not arrived alive yet. A death publishes nothing.
    bool awaiting_respawn = false;
    bool had_real_spawn = false;
    std::optional<std::int64_t> killcam_grace_until_ns;
    /// The current life's death was taken (a death edge ran); cleared by a live body (armor above
    /// 0, not spawn-held). One death starts one edge, whichever of its signals comes first.
    bool after_death = false;
    /// A death was taken with no body in the view and neither a body nor a refusal has come since
    /// (the server answers every death with one of them, in the death's tick).
    bool death_answer_pending = false;
    /// Last frame's view had a body that was not spawn-held.
    bool ego_unheld_body_last_frame = false;
    /// A body vanished in play with no death counted: until this wall time the shell waits for
    /// the death's count or a body before treating it as a body loss without a death.
    std::optional<std::int64_t> vanish_wait_until_ns;
    /// LocalPlayerView::respawn_refusals as last consumed (see updateDeath).
    std::uint32_t seen_respawn_refusals = 0;
    /// A refusal came for this death while a kill-cam or the grace was on: the landing opens the
    /// spawn screen.
    bool respawn_refused = false;
    // ... ego_had_body_last_frame, dismissed_killcam_death_ns, shown_killcam_death_ns,
    // killcam_shown_at_ns, death_zoom, pending_crater_zoom, seen_local_deaths, seen_killcam_ends,
    // spawn_release_latched, loadout_repick_pending, loadout_reservation_pending, killcam_on,
    // killcam_skip_allowed unchanged ...
};
```

`updateDeath`'s Doxygen is rewritten to the order of "Design" above: kill-cam enter/leave (unchanged), the death edge (a/b/c) and the vanish wait, the zoom-out start on a count rise (unchanged but for the live pose), the refusal consumption, the latch, the loadout re-pick (with `death_answer_pending`), the loadout reservation (unchanged), the body chain, the grace end (unchanged), the waiting crater zoom (unchanged), the zoom-out end (unchanged), the after-death clock (unchanged). `forgetSpawnPicks` and `applyDeathCommand` ("land") Doxygen follow "Design". `openSpawnScreen` adds "clears respawn_refused".

`shell/cameras.hpp`:

```cpp
    Vec3d last_live_ego_pos_mm{};   ///< the ego's last feet position with a body not spawn-held (render mm)
    double last_live_body_yaw = 0.0;  ///< the view yaw at that position
```

### Blast radius

`//src/unbound/shell:death` (20 dependents), `shell:funnel`, `shell:killcam`, `shell:cameras`, `shell:shell`; `session_datums.hpp` one comment line (133 dependents: in the last step, alone). Changed files about 10 plus the tests the coder must follow (death_test, funnel_test, killcam_test, shell_test: the arrival-fallback cases of 2026-12-16 are deleted, listed under "Tests I rewrote or deleted"). One module, about 80 coder turns.

### Derived data

None.

## Acceptance criteria

- `grep -rn 'automatic_respawn_in_flight\|bodiless_wait_since_ns\|death_respawn_published\|k_respawn_arrival_timeout_ns\|afterDeathView\|26-09-30-35' src docs` is empty, and the issue file is gone.
- In every death flow (killed with kill-cam, suicide K, crater; local, listen host, joined client) the shell publishes no `RespawnRequest` because of the death.
- A death answered by a held body: the frame the held body appears (or the count rises, whichever first) takes one death edge; a second signal of the same death takes none; play continues on the held body after the kill-cam or zoom as today; K, a click or SPAWN NOW release it when ready.
- A predicted vanish followed within 300 ms by the held body or the count: no spawn screen opens in between.
- A body loss with no death (a forced team move in play): the spawn screen opens 300 ms after the vanish (the vanish wait), not at once and never later.
- A refusal (count rise) with no live body and no kill-cam: the spawn screen opens that frame, with the remembered spot as M opens it; latch, pending and awaiting cleared. During a kill-cam: the kill-cam stays; when it ends or is skipped the death lands on the spawn screen.
- A refusal arriving while the predicted body still lives is consumed the first frame without a live body.
- The zoom-out of a suicide answered by a held body starts behind the place of death, not at the spawn point.

## Test contract

`updateDeath` / `applyDeathCommand` (directly, `death_test.cc` style), classes:

1. live -> held-for-release in one frame, no count yet: one edge, no publish, grace when a kill-cam can follow; the count rising two frames later: no second edge.
2. count rise first with no body (predicted vanish already in the vanish wait): edge, `death_answer_pending`; held body next frame: pending cleared, no spawn screen at any frame.
3. vanish with no count for exactly `k_killcam_start_grace_ns`: the last frame before the bound is still `k_playing`, the frame at the bound opens the spawn screen; a count at the bound minus one frame instead gives an edge and no spawn screen.
4. refusal: no live body, no kill-cam -> spawn screen this frame, `reopen_with_spot` as KillCamMapKey sets it; with a kill-cam on -> no change until the kill-cam ends on its own or by KillCamSkip, then the spawn screen; with a live body -> unconsumed until the body goes.
5. K (LatchSpawnRelease) while pending, then the held body arrives release-ready: one SpawnReleaseRequest; pending with a refusal: the latch lapses.
6. waiting for a turn after a count rise: play, no pending, latch cleared (unchanged behaviour).
7. tutorial and watching: no edge, no refusal handling (unchanged).
8. loadout re-pick while pending: one RespawnRequest at the remembered spot with `hold_until_release == had_real_spawn`.
9. `updateListener`: `last_live_ego_pos_mm` follows a live body, stays during a spawn hold; `last_ego_pos_mm` follows both.

Smoke (`shell_test.cc` StepShellTest, local mode with DR-2's session behaviour emulated through views): pick and spawn, live frames, then a view whose body is held for release at the pick with the count risen and cause crater: no RespawnRequest issued, the zoom-out runs, K latches, the release fires when `spawn_release_ready`; then a refusal view (no body, `respawn_refusals` +1): the spawn screen.

Do not test: the 300 ms value beyond "app::k_killcam_start_grace_ns".

## Playtest steps

- P-FUNNEL-40 Death loop over a real link: `./play --host` (ctf, `dangerous_crossing_ta`, `bots = 4`) and a second machine `./play --connect <host IP>`; on the client, die twenty times by every cause (shot by a bot, K, crater from the highest point), half of them clicking repeatedly and pressing K during the zoom-out and kill-cam. Correct: every time the client ends up in play on a held body at its last pick (SPAWN NOW countdown, then release on K or click), or with M on the spawn screen; the camera is never under the map or inside a structure; no spawn screen opens by itself. Wrong: any death that leaves the client in play without a body, a K/M prompt with an empty timer, or a camera at the map's origin. Supersedes nothing (the 2026-12-16 fallback had no step).
Refusals are covered by the test contract and DR-1/DR-2's tests; no manual setup reaches them reliably (a team out of lives usually ends the match).

## Sequencing

1. `shell/cameras.{hpp,cpp}`: the two live-pose fields.
2. `shell/killcam.{hpp,cpp}`: delete `AfterDeathView` / `afterDeathView` (with their test cases).
3. `shell/death.{hpp,cpp}`: the fields, edge, landing, refusal, body chain, latch, re-pick; the fallback and the death-edge publish deleted; ISSUE 26-09-30-35 removed. Follow the existing tests.
4. `shell/funnel.{hpp,cpp}`, `shell/shell.cpp`: the readers.
5. `shell/session_datums.hpp`: the comment.

After DR-2; before DR-4 (both change `shell/death.*`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source (`app::k_killcam_start_grace_ns` for the vanish wait: the same "the kill event trails the snapshot" bound).
- [x] Current state cited from code read at `50a713fc4`.
- [x] No probe needed: the flows are checked by the test contract.
- [x] Playtest steps hold only the real-link feel.
- [x] Issue 26-09-30-35 exists; P-FUNNEL-40 is in the branch's range.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared header comment is its own step.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
