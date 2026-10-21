# Harden the scene viewer

Draft from the bookkeeping audit (docs/reports/2026-10-21-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-09-03-13](../issues/low-26-09-03-13-scene-viewer-defects-hygiene.md)
- [26-09-03-14](../issues/low-26-09-03-14-scene-viewer-side-profile-camera.md)
- [26-09-03-15](../issues/low-26-09-03-15-scene-viewer-top-and-distance-camera.md)
- [26-09-03-16](../issues/low-26-09-03-16-scene-viewer-held-box-missing.md)
- [26-09-03-17](../issues/low-26-09-03-17-scene-viewer-spawn-and-ego-setup.md)
- [26-09-03-18](../issues/low-26-09-03-18-scene-viewer-thrown-flag-regrab.md)
- [26-09-08-02](../issues/low-26-09-08-02-scene-viewer-box-and-floor-staging.md)
- [26-09-15-12](../issues/low-26-09-15-12-scene-viewer-state-flags.md)
- [26-09-16-07](../issues/low-26-09-16-07-weapon-scene-scripts-fixes.md)
- [26-09-16-08](../issues/low-26-09-16-08-scene-runner-semantics.md)
- [26-09-16-09](../issues/low-26-09-16-09-scene-grammar-gaps.md)
- [26-09-19-12](../issues/low-26-09-19-12-scene-viewer-render-every-tick.md)
- [26-10-19-11](../issues/low-26-10-19-11-viewer-stage-reads.md)
- [26-10-19-12](../issues/low-26-10-19-12-scene-scripts-on-the-stage.md)
- [26-10-20-02](../issues/low-26-10-20-02-scene-viewer-teamless-and-laser-aim.md)
- [26-10-21-02](../issues/low-26-10-21-02-scene-viewer-no-profile-or-tab.md)

Also: Checks the viewer cannot photograph become human steps today: PLAYTEST P-MAP-22, P-VIS-04, P-VIS-05, P-HUD-01.

## Goal

The art critic and the orchestrator can photograph every state a plan changes (teamless ego, laser on a mover, clamped top camera, ...) without a human playtest step.

## Decide first

Is the viewer a regression oracle (canned shots compared in the test suite, so every camera/grammar gap is must-fix), or the art critic's manual camera (fix only what blocks a review)?
