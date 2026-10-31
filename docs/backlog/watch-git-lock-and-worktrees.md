# Keep an eye on the git lock and the worktrees

Developer note from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md): both may be resolved by the latest orchestration update. This is a watch item, not work; delete it once a few series have run clean.

## What to watch

- `.git/config.lock`: an empty read-only file left by sandboxed git, raised in run logs from 2026-09-27 on. `git branch -d` warns and git config writes fail.
- `.claude/worktrees/`: held 25 directories on 10-28 and 50 on 10-31, while `git worktree list` shows only the main checkout, so these are leftovers that git no longer tracks.

## Done when

The next few series report no config warning on branch deletion and `.claude/worktrees/` is empty after each merge. If either comes back, this becomes a fix.
