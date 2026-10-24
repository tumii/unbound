Next: D4, O1

# HUD scale and audio series (unattended)

Plans, in order: `PLAN-hud-scale-and-overlaps`, then `PLAN-audio-events-and-thread`.

## Decisions

- D1: "PLAN-sound..." read as `PLAN-audio-events-and-thread.md`, the only new untracked plan (ready, Pair normal); no plan named `PLAN-sound*` exists.
- D2: both planner-written plans were untracked on `main`; committed them there before the coder spawned so its worktree carries the plan.
- D3: audio runs after the HUD plan, as the developer said, although the audio plan's "Parallel work" allows running both at once.

## Open points

## Per plan

## Points of attention
