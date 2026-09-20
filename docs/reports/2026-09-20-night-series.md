# 2026-09-20 night series (night1 to night10), unattended

Next: D5, O3

## Decisions (D)

- D1: The night plans are untracked on `main`, so worktrees do not contain them. Agents are briefed with the absolute path `/ai/unbound/docs/plans/PLAN-night<n>-*.md`; the plan files are not committed by the orchestrator mid-run.
- D2: `main` carries uncommitted developer edits (`configs/default.hud.cfg`, backlog, two plans). The run merges anyway as long as git reports no overlap with those files; an overlap stops that plan's merge and becomes an open point.
- D3: night2's plan gave the scene scripts to the tester, whose write guard excludes `tools/`. The coder committed them in fix round 1; later coders are briefed to write scene scripts themselves.
- D4: night2 merged without a second reviewer pass on fix round 1 (an axis swap confirmed by pictures, one `static_assert`, two nits, four scripts); suite and art critic were rerun.

## Open points (O)

- O1: night2 colour decisions from the art critic, ISSUES "Night2-color-redesign leftovers" (a) to (e): overcharge hides the pip payload colour, cyan collides with the core faction emissive and the shield blue, explosive red is the dimmest hue, rail and mortar differ by brightness only, minimap dots stay orange. (b) wants an answer before night8.
- O2: night1's fired push cap never binds with today's yield table; PLAYTEST 543 decides whether the push is right.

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

### night2-color-redesign

Grenades, blasts, mine cores and arm pips are coloured by payload, the rail is yellow-green and overcharge is cyan. One fix round: the art critic blocked on the 3D mine core drawn as an upright card and on two unusable shots, the reviewer on a missing kind-byte `static_assert`; after the re-shoot the critic cleared all three blockers. The 2D view has no picture and is PLAYTEST 548.

MERGED `924850c`, 182/182 tests on main.

- STATUS: touched: "Payload colour language"
- ISSUES: touched: "Night2-color-redesign leftovers" under Rendering; closes none
- PLAYTEST: touched: §CT steps 545-548
- KEYS: unchanged: no binding
- MAP: touched: `overcharge_visual` dependency note; no header added, moved or deleted
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written
