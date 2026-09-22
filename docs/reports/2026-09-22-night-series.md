# 2026-09-22 night series (dash energy, HUD overcharge ring, loadout pips, scoreboard presence), unattended

Next: D3, O3

## Decisions (D)

- D1: dash plan: the reviewer confirmed the tester's contract gap (step() never stated the dash cost or the dash tick's own regen) but called it non-blocking; by the loop rule I ran it as a contract-gap round (headers + `energyDrainPerSecond()` accessor, tester re-pointed and fixed three test nits). Not counted against the budget. I read the one-line-code diff myself instead of a second reviewer pass.
- D2: dash plan had no art critic: nothing a player sees changes except the existing HUD energy bar holding longer.

## Open points (O)

- O1: dash balance is one knob, `k_dash_jet_efficiency` = 0.9: heavy lunge ~32 m/s with a 3.2 s dead arm, light ~5.3 m/s (PLAYTEST 598, 599).
- O2: the light dash may no longer clear the tutorial dash wall; if so it is a map-editor change for you (PLAYTEST 600).

## Plans

### PLAN-dash-energy-and-magazine-swap

A dash now costs its CSV energy, adds 0.9 of what jetting that energy would add, and pauses regen for the time regen needs to earn it back (light 0.6 s, medium 1.07 s, heavy 3.2 s). Switching back to a partly spent magazine weapon cancels its passive reload. One contract-gap round (D1), no fix rounds, reviewer: mergeable with nits.

MERGED `46fffd6`, `bazel test //...` 194/194.

- STATUS touched: overcharge/dash paragraph, magazine paragraph.
- ISSUES touched: "Overcharge-state leftovers" (d) closed, (e) re-judged (still needed); new "Dash-energy leftovers".
- PLAYTEST touched: 524, 528 superseded, 525 amended, new §DI 598-601.
- KEYS touched: `dash_while_carrying` note (overcharge durations).
- MAP unchanged: headers modified only, none added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.
