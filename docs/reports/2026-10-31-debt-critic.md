# Debt-critic run 2026-10-31

Run on main at 7c2c96d; previous run `2026-10-21-debt-critic.md`. Findings were not checked by the orchestrator beyond what the follow-up work touched.

## Clusters proposed

| Cluster | Recurring | Developer verdict |
|---|---|---|
| fix-match-rules-and-lives | no | accepted: `docs/backlog/fix-match-rules-and-lives.md` |
| finish-tutorial-for-v0 | no | accepted: `docs/backlog/finish-tutorial-for-v0.md` |
| fix-muzzle-and-aim-line | no | accepted: `docs/backlog/fix-muzzle-and-aim-line.md` |
| clear-arm-ready-paths | no | accepted: `docs/backlog/clear-arm-ready-paths.md` |
| carry-remote-presentation | no | accepted: `docs/backlog/carry-remote-presentation.md` |

## Other findings put to the developer

- PLAYTEST: 374 steps, about 191 overdue, none confirmed since 10-21.
- 11 high issues without a plan, including 26-10-26-01, which gates a public v0.
- 11 Decide issues older than two weeks, all carried from the last run.
- 13 orphan issues; STATUS at 45,703 bytes.

## Developer verdicts

- Open decisions go through one planner session: `docs/backlog/open-decisions-review.md`.
- Ship-v0 and packaging moved back to `docs/backlog/ship-v0-and-packaging.md`; both plans deleted.
- Finished drafts and housekeeping lines removed; verify-map-editor-js renamed `FIX-` to be first in line.
- `.git/config.lock` and the worktree pile may be solved by the orchestration update: watched in `docs/backlog/watch-git-lock-and-worktrees.md`.
- Direct-hit damage goes to an upcoming rebalance: `docs/backlog/weapon-balance-pass.md`.
- New guidance category `guidance/under-playtest-*.md` for changes not finally decided; grapple shot count is its first entry.
- Stale default keys in PLAYTEST: `docs/plans/PLAN-playtest-default-keys.md`.
- Ski lock: pinning the height was not intended, steering up and down in pipes must work: issue 26-10-30-03 is now high, `docs/backlog/ASAP-ski-lock-steering.md` to be planned in a fresh session.
