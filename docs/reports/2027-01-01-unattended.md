# Unattended run, from 2027-01-01

Next: D4, O4

The developer went unattended after the spawn marker merge. His words: coordinate with the capture zones planner for new plans (tell it when parts of its runway merged), and with the visual fidelity session when a calm machine is needed; he hopes no large smoke run is needed soon.

## Decisions taken without the developer

- D1 The order stays: `PLAN-rejoin-keeps-team`, `PLAN-missing-server-map`, then `feature/capture-zones` from piece 1 on.
- D2 No local smoke run after the three small network plans, although one was announced. The capture zones branch runs the full gate in the cloud at its end, with `main` merged in, and covers them. Until then these merges have no smoke coverage; each entry below says so.
- D3 One building worktree at a time, agreed with the visual fidelity session: 2 jobs and 2500 MB for actions until it frees the full 7 GB again, threads 6,7,14,15, and no new build below 5000 MB available. The kernel's OOM killer had ended two of its renders in this night, and my Bazel server on `main` was stopped twice for a reason not found.

## Open points for the developer

- O1 `feature/capture-zones` needs `main` merged in before its end. The merge changes files under `.claude/skills`, which my sandbox keeps read-only, and I may not go around that. One command from the repo root does it, when no agent works on that branch: `git -C .claude/worktrees/capture-zones merge main`. The first pieces can run without it.
- O2 To playtest: P-HUD-68, the large scoreboard on Shift+Tab, with game version 2653C on every machine.
- O3 The last debt-critic audit was on 2026-12-06, more than two weeks ago; I can run one on your word.

## Plans

### Spectator spawn marker

A player that starts to spectate outside a ladder mode frees its spawn spot at once. A rare rest is filed as ISSUE 27-01-01-01.
MERGED 8b5162d87; unit stage green (1218 tests pass), the other three gates green. No smoke coverage (D2).
Checklist: STATUS and status files unchanged (reservations are described in the header only); issues touched (26-12-31-02 closed, 27-01-01-01 filed); PLAYTEST unchanged (875 open, 0 added, 0 retired); KEYS, MAP unchanged; plan, worktree and branch removed.
Runs: coder_low 35 + 12 calls, 35 + 7 min; tester 31 + 4, 6 + 2 min; reviewer_low 13, 2 min; 5 files.
