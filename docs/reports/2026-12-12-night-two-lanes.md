# Unattended run 2026-12-12: two lanes (perf, playtest automation)

Next: D3, O2

Lanes: perf plans from planner-12-12-perf; playtest-automation plans from planner-12-12.
Each planner is pinged when one of its plans merges or runs into trouble.

## Decisions (D)
- D1: Merged PLAN-arc-overlap-early-out although it is not bit-identical in one degenerate case (capsule axis on a pipe's axis line, short of the band): the old solve's fallback reported a hit against the axis point, the pre-test now reports a miss. That spurious hit is the likely cause of ISSUE 26-12-11-63, so the change is taken as a fix; the issue stays open until its repro is re-run (scene_trace wrote no trace from this session).
- D2: Committed the planners' ready plans and the two runway files they cite (PLAN-RUNWAY-perf, the playtest-automation runway edit) on main so coders' worktrees hold them; ran PLAN-scene-bench-frames and PLAN-pa7a-perf-gate first, since PLAN-perf-gate waits on both.

## Open points (O)
- O1: Re-run ISSUE 26-12-11-63's repro (`scene_replay --map ubdev_rolling_hills --spawn-xy -300000,601000,152500`) and close it if the body falls; the reviewer reads the arc change as fixing it.

## Plans
- PLAN-arc-overlap-early-out (perf lane): an exact annulus pre-test skips the arc solve for capsules that cannot reach a pipe's band. Firefight bench: sim.projectiles 1555 -> 492 us mean (0.32x, gate 0.6x), sim.step_world -68 %, no regressed row. Review mergeable after D1; contract gaps filed as ISSUE 26-12-13-01, the end-face gap was already ISSUE 26-10-11-10.
  MERGED e0946d7, 1039 unit + 22 smoke.
  Checklist: STATUS unchanged (cost only, no behaviour bullet holds the pre-test); issues touched (26-12-13-01 filed and linked, 26-12-11-63 and 26-10-11-10 annotated); PLAYTEST unchanged (no visible change); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.

## Points of attention
