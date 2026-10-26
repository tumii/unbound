# Run log: tutorial series (2026-10-26)

Next: D4, O3

Plans: `PLAN-tutorial-module.md` (Pair normal) and `PLAN-tutorial-dims.md` (Pair low) in parallel; then the planner session refines the next tutorial plans.

## Decisions taken without the developer

- D1: Committed the two ready plans to `main` before the coders started; the six draft tutorial plans stay uncommitted for the planner.

- D2: Accepted the dims coder's deviation from the plan's runner: jet is held from the tick after the jump, not on it, because a held jet takes the thrust branch in `step()` and the grounded jump never fires. Reviewer confirmed it in the code. The underlying behaviour is filed as issue 26-10-26-12 for a decision.
- D3: The reviewer's nit (`flyFromPlatform` takes the largest x where the header says the last x) is filed as issue 26-10-26-13 instead of a fix round; the two agree for every probe flown today.

## Open points for the developer

- O1: Issue 26-10-26-12: should jump and jet pressed on the same tick fire the jump? Today the jump is dropped. A player who presses both on one frame loses the jump.
- O2: The stale read-only `.git/config.lock` (2026-10-24 23:49, already O4 of the rubber series) is still there; every git config write fails on it, branch deletions included (harmless so far). Delete it when no git command is running.

## Plans

### PLAN-tutorial-dims (Pair low)

`tools/course_dims` flies scripted platform, disc-jump and jet-climb manoeuvres per suit through the real `GameServer::tick()` and prints JSON. One round, tester and reviewer_low clean, three nits. Measured (`bazel run -c opt //tools/course_dims:course_dims`, byte-identical on two runs): disc-jump reach light 206.7 m, medium 106.9 m, heavy 97.7 m; jump-jet reach 101.4 / 75.3 / 81.7 m; jet climb 43.8 / 32.4 / 40.7 m. Weakest disc jump is heavy (97.7 m), weakest climb is medium (32.4 m).

```
{"suits":[{"suit":"light","disc_jump_reach_mm":206735,"disc_jump_apex_mm":12316,"disc_jump_ticks":464,"disc_plan":{"jump_tick":2,"fire_tick":0,"aim_behind_mm":500},"jump_jet_reach_mm":101437,"jump_jet_apex_mm":13470,"jet_climb_mm":43811},{"suit":"medium","disc_jump_reach_mm":106873,"disc_jump_apex_mm":7408,"disc_jump_ticks":397,"disc_plan":{"jump_tick":0,"fire_tick":0,"aim_behind_mm":1500},"jump_jet_reach_mm":75336,"jump_jet_apex_mm":9214,"jet_climb_mm":32351},{"suit":"heavy","disc_jump_reach_mm":97729,"disc_jump_apex_mm":5473,"disc_jump_ticks":462,"disc_plan":{"jump_tick":10,"fire_tick":0,"aim_behind_mm":1000},"jump_jet_reach_mm":81698,"jump_jet_apex_mm":5789,"jet_climb_mm":40668}]}
```

MERGED babafb6, 477 tests + 2 smoke.
Checklist: STATUS unchanged (tool only, no game behaviour); issues touched: 26-10-26-12, 26-10-26-13 filed with code links; PLAYTEST unchanged (nothing a human sees); KEYS unchanged; MAP touched: tools `course_dims` entry; plan deleted; worktree and branch removed; no journals.
