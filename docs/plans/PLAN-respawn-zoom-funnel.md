# PLAN-respawn-zoom-funnel: K and clicks during the death zoom-out

Status: draft (parked by the planner: both defects need a reproduction before a design can be decided; see "Open points")
Pair: not decided
Backlog source: docs/backlog/playtest-findings-11-25.md ("respawn funnel defects: you can k while the camera zooms out and get another k animation and zoom out and message; if you click during the zoom out, you may end up below the map (screenshot_20261125_222425) and cannot k to respawn, via the M screen you can recover")
Concept sources: none.
Owner of the plan: planner + developer. Nothing here is for a coder yet.

## What was found (code at `250348b`)

Both defects run through the death and funnel state machine: `shell/death.{hpp,cpp}` (`updateDeath`, `applyDeathCommand`), `shell/funnel.hpp` (`RespawnKey`), `shell/routing.hpp` (stages `k_killcam`, `k_respawn`) and `shell/killcam.hpp` (`classifyKillCamInput`).

- **K during the zoom-out.**
  - Routing during the after-death view sends K through `k_killcam`. `classifyKillCamInput` gives `k_skip` (`k_skip_and_release` when `body_held`). A `k_skip` of the respawn key resumes at `k_killcam_repeat` and, not being a repeat, reaches `k_respawn`, so one press issues `KillCamSkip` and then `RespawnKey`.
  - In `RespawnKey`, "waiting" is `heldForRelease(view.local) || death.automatic_respawn_in_flight`. When neither holds and the funnel has a body off the spawn screen, the key is a `SuicideRequest`.
  - So a second K suicides again whenever, during the zoom, the local view has a live body that is not held for release and no automatic respawn is in flight. Examples: a timed hold (`had_real_spawn` false: the first spawn after a join or map change), or a held body whose hold already ran out.
  - Which of these held in the playtest is not established.
- **A click during the zoom-out.**
  - A left press that is not over a HUD action is `k_skip` without a held body. `KillCamSkip` ends the zoom and lands the death; with `death_respawn_published`, `afterDeathView` lands in play (`k_playing`) without a body.
  - The screenshot shows that state: K/M prompt, "imot k'ed out", and a camera under the terrain surface (`katab_ta_ctf`).
  - "K does nothing" matches ISSUE 26-10-03-07 (a): an automatic respawn that never arrives leaves `automatic_respawn_in_flight` set, and K only latches a release that never comes. It is not established why the published held re-spawn did not arrive here (refused by the server, or never published), nor where the bodiless play camera is placed (below the ground).
- Related open issues: 26-10-03-07 (refused respawn, zoom, grace), 26-09-30-35 (held re-spawn stale state), 26-09-30-03 (spawn-hold latch and tests), 26-10-17-15 (death interim hand-offs), nit 26-11-01-03 (respawn key during AUTO pending).

## Open points

1. **Reproduction (planner, needs a Bazel slot).** A probe that drives `stepShell` (or `updateDeath` + routing) through: alive, K, the zoom-out running, then (a) K again, (b) a left click. It records per frame `has_body`, `heldForRelease`, `automatic_respawn_in_flight`, `death_respawn_published`, `death_zoom`, app_mode, the published requests, and the camera pose. Run it for both a first spawn after joining (timed hold) and a later spawn (hold until release), local and hosted. The design depends on which state the probe shows. It was not run in this session: the developer was away and the coder lane was building.
2. **Developer (when back).** Which suit, mode and spawn were in play, and was it right after joining or after earlier deaths? Did the double K happen on the first death of the session? Was the click a left click anywhere on screen?
3. **Decision likely needed.** Should K during the zoom-out ever suicide a freshly spawned body? The planner's default would be no: K during the after-death view only asks for the release (`KillCamSkipAndRelease`) and never reaches `k_respawn`. Confirm once the probe shows the body state.

## For the orchestrator

Not ready. Wake the planner for this once a probe slot is free (no other Bazel build running on either lane); the probe in open point 1 comes first.
