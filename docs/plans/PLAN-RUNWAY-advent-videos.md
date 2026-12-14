# PLAN-RUNWAY-advent-videos: the advent video branch rule and what is left

Status: runway (not implementable; no coder reads this as a task)
Backlog source: `docs/backlog/short-videos.md` (human-owned; the series blueprint, videos 2–5, titles, transitions, ad still).
Owner: planner + developer. The orchestrator may edit only the "Branch state" block; everything else is the planner's.

Videos 02–05 are rendered and assembled (`generated/advent/final/02.mp4` 31.97 s, `03.mp4` 28.52 s, `04.mp4` 30.68 s, `05.mp4` 28.4 s, main checkout); their scripts are under `tools/capture/advent/02`–`05`, the series data in `tools/capture/advent/series.json`, the assembly in `tools/capture/advent/assemble.py`.
No advent plan for 02–05 is open. What is left is the developer's acceptance, any re-render it asks for, and the merge-back.
Videos 06 and later run on `main` under `PLAN-RUNWAY-advent-learn.md`; this branch rule covers 02–05 only.

## Branch state

- Phase: **B**. `feature/advent-videos` holds the working kernel; its worktree is `.claude/worktrees/advent-videos`. Recordings made with a `main` binary do not play on the branch.
- Working kernel (the branch): `k_kernel_identity_hash` = `0xee984015f120775c`, `k_ski_lock_identity_hash` = `0xeab0b9a4ca1916aa` (`src/unbound/physics/kernel_identity_test.cc`), `k_snapshot_format_version` = 84 (`src/unbound/sync/serialization.hpp`).
- Fork commit: `32b0615`.
- `main` for reference: `k_kernel_identity_hash` = `0x8c43565b2cb25b1f`, `k_ski_lock_identity_hash` = `0xee43f59fd28bb8c6`, `k_snapshot_format_version` = 86.

## Branch rule (phase B)

Why: the 12-01 and 12-02 playtest replays (snapshot 84, main checkout's `replays/`, git-ignored) are the only source of the gameplay and shenanigans scenes; bot routes, capture windows, camera-track times and edit-list cuts, and the scripted choreography of 03–05 are tuned to the branch kernel. `tools/capture/advent/02/feature.sh` stops when the digest differs from its edit list.

- **Where advent 02–05 plans run.** On the branch only, with `Branch: feature/advent-videos` under the plan's `Status:` line.
  - The orchestrator runs them from a session started inside the branch worktree (`cd .claude/worktrees/advent-videos && claude --agent orchestrator`), merges into the branch with `--no-ff` and runs the full merge gate there.
  - A `main` session never spawns a branch plan, and a branch session never spawns any other plan.
- **The branch keeps the working kernel.** `kernel_identity_test` stays green with the values above; a branch plan that would change either hash goes back to the planner.
- **No merges from `main` into the branch.** A non-sim fix the videos need goes over with `git cherry-pick -x <commit>`, only if it does not touch `kernel_identity_test.cc` or `serialization.hpp`. A tooling fix needed first is made on the branch and reaches `main` with the merge-back.
- **Ids.** Issues filed on the branch take `NN` from 50 up; playtest steps on the branch take area `VID`. The orchestrator keeps the branch's knowledge docs current.
- **Recordings.** Only snapshot-84 replays play on the branch. A playtest recorded with a post-fork binary is usable only through a capture made on `main`; the plan says which checkout captures which clip.
- **Outputs.** Intermediates go to `generated/advent/NN/` of the running checkout; a finished video is copied to the main checkout's `generated/advent/final/NN.mp4` via `$(git rev-parse --path-format=absolute --git-common-dir)/../generated/advent/final/`.

## Merge-back (when the developer accepts 02–05)

1. Tag the branch tip `advent-batch-1` (on `main` the 02–05 scripts no longer run; the tag is where they do).
2. On `main`: `git merge --no-ff feature/advent-videos`. Expected conflicts are in the knowledge docs only: keep `main`'s sim facts (the version block in `STATUS.md`, `status/*.md` numbers), add the branch's tooling lines. Run the full gate on `main`.
3. `bazel clean --expunge` in the branch worktree, `git worktree remove .claude/worktrees/advent-videos` (outside the sandbox), `git branch -d feature/advent-videos`. The tag stays.
4. Delete this runway in the merge's docs commit; name the tag in the run log.

## Replays (main checkout `replays/`, snapshot 84)

Spare material for a re-render; `replay_info --highlights FILE` and `--kills FILE` list midairs and kills.

| file | content |
|---|---|
| `20261202-211148-ubd_drop-client-low.ubreplay` | 5 exact midair kills (best 90.0 m disc, fire 210100, kill 210740); used by 02 |
| `20261202-214646-ubd_drop-client-low.ubreplay` | 115.2 m impaler S kill (fire 102870, kill 104080), the longest |
| `20261202-212413-ubd_drop-client-low.ubreplay` | 81.6 m disc candidate at 518050 |
| `20261202-204524-raindance_ta-client-low.ubreplay` | 47.3 m disc kill at 217390; 79.4 m candidate at 210170 |
| `20261202-202000-arx_novena_ta-client-low.ubreplay` | two disc kills of about 22 m; 62–66 m candidates |
| `20261202-203218-ubd_rabbit_hole-client-low.ubreplay` | two disc hits of 41.6 and 46.8 m |

## Open issues from the videos

26-12-06-05 (slowed capture draws discs at whole ticks, no blast), 26-12-06-06 (follow camera inside walls). A re-render that hits one names it.

## Open decisions for the developer

- Accept videos 02–05 (P-REP-39, P-REP-48 to 58). Acceptance triggers the merge-back; P-REP feedback that asks for a re-render runs on the branch (expected to touch only the 05 scenes).
- Not planned, comes back only on request: animate one logo letter per video instead of the colour fade.
