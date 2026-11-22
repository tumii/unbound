# Run log: overview lighting and classic map imports

Next: D1, O3

## Decisions

## Open points

- O1: `.claude/agents/orchestrator.md` line 69 still says to ask for scene-viewer permission in unattended runs, though `.claude/settings.local.json` already allows and excludes `bazel-bin/tools/scene_viewer/scene_viewer *` from the sandbox; a fresh orchestrator would stop and ask needlessly.
- O2: `docs/ORCHESTRATION.md` line 117 has dropped words ("builds `//tools/scene_viewer` in the, ... hands over one of PNGs ... switches the HUD or a on").

## Plans

### PLAN-far-view-clear (lane A)

In progress.

## Points of attention
