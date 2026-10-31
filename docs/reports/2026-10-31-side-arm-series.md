# Run log: side-arm series (2026-10-31)

Next: D7, O2

Plans, in merge order: arm-slot-weapons, sidearm-carrier-cases, wrist-crossbow. PLAN-wrist-laser-reload stays a draft and is not part of the run.

## Decisions taken without the developer

- D1: No debt-critic run offered: the last one (2026-10-21) is within two weeks.
- D2: The ready plans were uncommitted on `main` when the first coder branched (its branch holds the old arm-slot draft; it read the ready text from the main checkout). Committed the four plan files to `main` before the tester; the arm-slot agents read the plan by its main-checkout path.
- D3: Arm-slot commit c1114ba took the `capacityHolds` change without its fixtures, so it does not pass on its own (the coder says it was never built or tested alone); the final tree does. Branch history is never rewritten, so it stays. The coder tried `git commit --amend` on it, which the permission system refused.

- D4: No art-critic pass on arm-slot-weapons: no render code changed, and the visible changes (list contents, one info page sentence) are out of the viewer's reach. I ran the three changed scene scripts and looked at the pip row myself; the lists are P-WPN-43 and P-CFG-31.
- D5: Arm-slot round 1 closed a confirmed contract gap (`loadoutFromConfig`/`loadoutFromTokens` Doxygen: an ill-fitting fired arm weapon reads as the railgun) plus two comment nits; comments only, not counted against the budget, not re-reviewed.
- D6: No art-critic pass on sidearm-carrier-cases: the plan says nothing a player sees changes. The coder and reviewer warned that the stow list also feeds the pack shell carve, so I rendered each suit on `main` and the branch at 21 close cameras: pixel-identical. That checks the sampled views, not the whole shell. Round 1 closed one contract gap (`k_steady_pitch_intervals` Doxygen) plus a reflow; comments only, not counted, not re-reviewed.

## Open points for the developer

- O1: Bisecting across arm-slot commit c1114ba hits failing tests (D3).

## Plans

### arm-slot-weapons

A side arm now fits the side-arm carrier and nowhere else: at most `capacity.sidearm` in the positions, never on the arm, in every loadout path including wire decode (snapshot format 71), and the new `carrierTakes` states the rule for the next plan. Reviewer: mergeable after round 1 (D5); art critic skipped (D4). Browser lists and the info page sentence are checked by reading only (issue 26-10-31-02, P-CFG-31).

MERGED c92fa3f, 518 tests + 2 smoke.

Checklist: STATUS touched: versions (format 71, kernel hash), loadout bullet, arm bullet; issues touched: 26-09-07-18 retitled with its two code links, 26-10-18-09 by the coder, nit-26-10-31-02 filed with link; PLAYTEST touched: P-MOV-10, P-WPN-17, P-WPN-38, P-ARM-08 rewritten, P-WPN-43, P-MOD-40, P-CFG-31 added; KEYS unchanged: no bindings; MAP unchanged: headers modified only, `loadout.hpp` line still true; plan deleted; worktree and branch removed; no journal.

### sidearm-carrier-cases

The held, stow, mount, tube and hold enumerations read `carrierTakes`, so side arms appear on the side-arm carrier alone; 76 residual rows and 12 steady rows went, with every kept row unchanged by diff. Reviewer: mergeable after round 1; art critic skipped (D6).

MERGED fbe97d6, 518 tests + 2 smoke.

Checklist: STATUS touched: hands/arms bullet; issues touched: nit-26-10-31-03 filed with link; PLAYTEST unchanged: nothing a player sees; KEYS unchanged: no bindings; MAP touched: `steady_pitch.hpp`; plan deleted; worktree and branch removed; no journal.
