# 2026-09-20 night series (night1 to night10), unattended

Next: D3, O1

## Decisions (D)

- D1: The night plans are untracked on `main`, so worktrees do not contain them. Agents are briefed with the absolute path `/ai/unbound/docs/plans/PLAN-night<n>-*.md`; the plan files are not committed by the orchestrator mid-run.
- D2: `main` carries uncommitted developer edits (`configs/default.hud.cfg`, backlog, two plans). The run merges anyway as long as git reports no overlap with those files; an overlap stops that plan's merge and becomes an open point.

## Open points (O)

## Plans

### night1-launcher-kinetic

Thumper and grenade launchers are kinetic at half damage and half cooldown, the forced flag drop is thrown-only, and the fired push is capped against a disc blast. Review mergeable; one header-only round (stale `impulse_percent` comment, agent falloff point documented) that does not count against the budget; no art critic, nothing visible changed.

MERGED `ca30532`, 181/181 tests on main.

- STATUS: touched: "Fired grenades are kinetic" before "Shock payload and forced flag drops"
- ISSUES: touched: "Night1-launcher-kinetic leftovers" under Weapons / gunplay; closes none
- PLAYTEST: touched: §CS steps 543-544
- KEYS: unchanged: no binding
- MAP: unchanged: no header added, moved or deleted
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written
