# Run log: spawn funnel and faction series (2026-11-01)

Next: D8, O2

Plans, in run order: spawn-funnel 1, 3, 2, 4, 5, then faction style-axis, skins, skins-merc-core, helmet-core, helmet-merc, armour-merc, armour-core, armour-core-domes, arms-core, arms-deep, thrusters.

## Decisions taken without the developer

- D1: The two plan branches were merged into `main` first, so coders branch with the plans in place.
- D2: Funnel plan 3: no art-critic pass and no scene comparison of the Tab scoreboard yet; plan 4 shoots the board. The one-line round 1 fix was read by me against the finding and not re-reviewed.
- D3: The plan 3 coder tried `git commit --amend` after the hook rewrapped a comment; the permission system refused and nothing changed. Told it not to amend.
- D4: Funnel plan 1: the `auto_close_spawn_screen` live-apply line landed with plan 1 instead of plan 4, because `ConfigMenuFieldAppliesLiveTest` cannot stay green without it. Plan 4's step 1 is therefore done.
- D5: Funnel plan 1 closed confirmed contract gaps in a comment-only round (not counted, checked by suite and gate, not re-reviewed).
- D6: `PLAN-spawn-funnel-1-model` stays with `Status: done` until the series ends, because plans 2, 4 and 5 quote the developer's request from it.
- D7: The `STATUS.md` rewrite of the funnel waits for plan 4, when the behaviour is reachable by a player; the bullet is out of date between plans 2 and 4.

## Open points for the developer

- O1: `ui::reopenWithSpot` is true for a live player without a confirmed loadout (reachable through a suit-full refusal). With auto-close on, such a reopen closes on a loadout pick and returns to the body, instead of unlocking SELECT SPAWN. The plan's test contract asks for this, so it stays; say if you want otherwise.

## Plans

### spawn-funnel-3-render

`drawScoreboardIn` and the shared scoreboard body. Round 1 fixed a sizing-policy test that changed the Tab scoreboard's columns; the Tab board's output is still not compared by eye.
MERGED 9e33544, 520 + 2.
Checklist: STATUS, PLAYTEST, KEYS, MAP unchanged (nothing player-facing yet, no header added); issues none; plan deleted; worktree and branch removed.

### spawn-funnel-1-model

`ui::funnel_panels` pure rules and the `auto_close_spawn_screen` setting, not yet read by anything.
MERGED 22c6c40, 521 + 2.
Checklist: MAP touched (`ui` leaf list); STATUS, PLAYTEST, KEYS unchanged (not wired until plans 2 and 4); issues none; plan kept as done (D6); worktree and branch removed.

### spawn-funnel-2-shell

Panel state, auto-close and map gating in the shell. Round 1 fixed an auto-closing held loadout pick that never re-spawned and SPECTATE on an M-opened screen; two comment-only edits followed.
MERGED 5b4cea0, 521 + 2.
Checklist: issues touched (26-11-01-00, kill-cam M, code link); STATUS deferred (D7); PLAYTEST carried by plan 4; KEYS, MAP unchanged (no header added); plan deleted; worktree and branch removed.
