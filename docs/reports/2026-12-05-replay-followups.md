# Run log 2026-12-05: replay follow-ups (fly-to speed, first-person viewmodel)

Next: D3, O3

## Decisions taken without the developer

- D1: Both ready plans run in parallel (they touch disjoint files): `PLAN-spectator-flyto-speed` (Pair: low) and `PLAN-follow-first-person-viewmodel` (Pair: normal). The viewmodel coder's brief adds the nameplate skip at `renderer3d_impl.cpp:621` (a second `insideFollowCamera` caller the plan does not list) as a binding addendum.
- D2: `PLAN-replay-highlights-scan` appeared ready during the run and was started as the second lane once fly-to merged (replay module only, disjoint from the viewmodel lane).

## Open points for the developer

- O1: The last debt-critic run is `2026-11-09-debt-critic.md`, more than two weeks old. An audit is offered for when you are back; it was not started unattended.
- O2: Fly-to: your gitignored `configs/tumi.game.cfg` and `configs/tester.game.cfg` still hold 60 and 30 for the two `spectator_flyto_*` keys and override the new defaults; P-REP-31 step 1 is that hand edit. Reviewer nit, for the planner: the plan's `//` comment inside `CameraTuning` is an inline comment GUIDELINES discourages (kept, as the plan asked for it).

## PLAN-spectator-flyto-speed

The fly-to glide's defaults are 139 m/s top speed and 60 m/s² acceleration in `CameraTuning`, `GameConfig` and `configs/default.game.cfg`; the glide's formula is unchanged. No new tests (the relational `FlyTo` tests cover the contract); reviewer_low mergeable with one nit; no art critic (camera motion, no picture to judge). Needs P-REP-31.

MERGED 6e10e38 (920 unit, 20 smoke).

- STATUS: unchanged (summary holds); touched `status/network.md` spectator cameras bullet (glide keys and defaults).
- issues: unchanged (none filed or closed).
- PLAYTEST: touched, P-REP-31.
- KEYS: unchanged (no binding).
- MAP: unchanged (no header added, moved or deleted).
- plan: deleted. Worktree and branch: removed. Journals: none.
