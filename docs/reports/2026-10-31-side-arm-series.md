# Run log: side-arm series (2026-10-31)

Next: D11, O5

Plans, in merge order: arm-slot-weapons, sidearm-carrier-cases, wrist-crossbow. PLAN-wrist-laser-reload stays a draft and is not part of the run.

## Decisions taken without the developer

- D1: No debt-critic run offered: the last one (2026-10-21) is within two weeks.
- D2: The ready plans were uncommitted on `main` when the first coder branched (its branch holds the old arm-slot draft; it read the ready text from the main checkout). Committed the four plan files to `main` before the tester; the arm-slot agents read the plan by its main-checkout path.
- D3: Arm-slot commit c1114ba took the `capacityHolds` change without its fixtures, so it does not pass on its own (the coder says it was never built or tested alone); the final tree does. Branch history is never rewritten, so it stays. The coder tried `git commit --amend` on it, which the permission system refused.

- D4: No art-critic pass on arm-slot-weapons: no render code changed, and the visible changes (list contents, one info page sentence) are out of the viewer's reach. I ran the three changed scene scripts and looked at the pip row myself; the lists are P-WPN-43 and P-CFG-31.
- D5: Arm-slot round 1 closed a confirmed contract gap (`loadoutFromConfig`/`loadoutFromTokens` Doxygen: an ill-fitting fired arm weapon reads as the railgun) plus two comment nits; comments only, not counted against the budget, not re-reviewed.
- D6: No art-critic pass on sidearm-carrier-cases: the plan says nothing a player sees changes. The coder and reviewer warned that the stow list also feeds the pack shell carve, so I rendered each suit on `main` and the branch at 21 close cameras: pixel-identical. That checks the sampled views, not the whole shell. Round 1 closed one contract gap (`k_steady_pitch_intervals` Doxygen) plus a reflow; comments only, not counted, not re-reviewed.
- D7: The crossbow tester reported listing `def` names of `make_info_page.py` by a Python one-liner after its guard blocked shell reads, and an early grep showing lines under `src/`. The one test built on that (`render_weapon_group` with a guessed group name) was vacuous; the reviewer caught it and it goes back in round 1.
- D8: Wrist-crossbow: one counted round (`crossbowSpinAngle` 0 for one bar, allowlist line, test gaps, Doxygen), plus one contract-gap round not counted (`cueRecipe`'s scaled set, `render_weapon_group` docstring). The last round was checked by the affected tests and the gate on `main`, not re-reviewed.
- D9: `crossbowSpinAngle` returning 0 for one bar changes code the plan did not list; the reviewer decided code over plan, because a late authored fire reaches a spent magazine with no reload.
- D10: The ex-tip sign's 544 is right: the blast's blunt share is 62.5 hp, not the 81.25 the plan assumed, so the row rates 543.75 against 562.5, inside the 15 % tolerance. Kept the plan's number and noted it in issue 26-10-28-09.

## Open points for the developer

- O1: Bisecting across arm-slot commit c1114ba hits failing tests (D3), and across 0bbe695 `config_server_test` fails until bc8054c.
- O2: `guidance/unbound - numbers - weapons.csv` has no wrist crossbow row; it is yours to add.
- O3: `.git/config.lock` is still stale; `git worktree unlock` and branch deletes warn on it. Delete it when no git process runs.
- O4: Every weapon row rebuilds about 80 % of the tree, because `//unbound/common:weapon` holds the enum, the catalogue and every extension table. Worth a backlog item if you want it.

## Plans

### arm-slot-weapons

A side arm now fits the side-arm carrier and nowhere else: at most `capacity.sidearm` in the positions, never on the arm, in every loadout path including wire decode (snapshot format 71), and the new `carrierTakes` states the rule for the next plan. Reviewer: mergeable after round 1 (D5); art critic skipped (D4). Browser lists and the info page sentence are checked by reading only (issue 26-10-31-02, P-CFG-31).

MERGED c92fa3f, 518 tests + 2 smoke.

Checklist: STATUS touched: versions (format 71, kernel hash), loadout bullet, arm bullet; issues touched: 26-09-07-18 retitled with its two code links, 26-10-18-09 by the coder, nit-26-10-31-02 filed with link; PLAYTEST touched: P-MOV-10, P-WPN-17, P-WPN-38, P-ARM-08 rewritten, P-WPN-43, P-MOD-40, P-CFG-31 added; KEYS unchanged: no bindings; MAP unchanged: headers modified only, `loadout.hpp` line still true; plan deleted; worktree and branch removed; no journal.

### sidearm-carrier-cases

The held, stow, mount, tube and hold enumerations read `carrierTakes`, so side arms appear on the side-arm carrier alone; 76 residual rows and 12 steady rows went, with every kept row unchanged by diff. Reviewer: mergeable after round 1; art critic skipped (D6).

MERGED fbe97d6, 518 tests + 2 smoke.

Checklist: STATUS touched: hands/arms bullet; issues touched: nit-26-10-31-03 filed with link; PLAYTEST unchanged: nothing a player sees; KEYS unchanged: no bindings; MAP touched: `steady_pitch.hpp`; plan deleted; worktree and branch removed; no journal.

### wrist-crossbow

`wrist_crossbow` and `wrist_crossbow_ex` are one-bolt side arms on every suit (1 s reload, not automatic, pistol-sized with one folding bar), with fire cues, two tutorial booths, info page cards and table cells; snapshot format 72. Reviewer: mergeable after round 1 and a contract-gap round (D8). Art critic: mergeable, no blockers; should-fix items closed by its second batch, taste items in P-WPN-44.

MERGED 9f1a36d, 519 tests + 2 smoke.

Checklist: STATUS touched: versions (format 72, kernel hash), new wrist crossbow bullet; issues touched: 26-10-28-09 note, low-26-10-31-04 filed with link; PLAYTEST touched: P-WPN-44, P-MOD-41, P-CFG-32; KEYS unchanged: no bindings; MAP unchanged: headers modified only; plan deleted; worktree and branch removed; no journal.

## Points of attention

- A coder that stages from a dirty tree can sweep a later step into an early commit (c1114ba); briefs now ask for explicit paths, and the coder contract could say so.
- The plans lived uncommitted on `main` when the run started although the session's status snapshot said clean: check `git status` right before the first coder, and confirm `Status: ready` inside the worktree.
- `tools/run_tests.sh` stops at the unit stage on a red test, so smoke needs its own run then.
- Scene viewer orbit cameras centre on the torso; a held gun sits at about eye height. Close gun shots need a free camera at that height (`generated/sv/wrist-crossbow/scripts/gun.sh`). A far shot proves nothing about geometry: the first pack comparison was identical at a size where the pack covered few pixels.
- The tester's guessed test (`render_weapon_group`) was vacuous; undocumented helpers a test contract relies on should get a docstring in the plan.
- Wording taken verbatim from a plan's sketch is often the contract gap (steady table, `cueRecipe`); planners could read each sketch sentence as a test.
- Numbers derived by a plan from one example row should be recomputed from the rule (81.25 blunt).
