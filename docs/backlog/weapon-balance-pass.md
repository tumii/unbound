# Weapon balance pass

Developer decision from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md): the open direct-hit question goes into an upcoming rebalance plan. This list saves searching for the issues again.

## Absorbs

- [26-10-28-09](../issues/low-26-10-28-09-decide-direct-hit-balance.md): Decide: direct-hit damage and the rating, from the info page's numbers
- [26-10-28-08](../issues/low-26-10-28-08-loadout-readouts-nominal-dps.md): Loadout screen, browser loadout tab and signs show the rated DPS, not the sim's
- [26-07-19-06](../issues/low-26-07-19-06-weapon-csv-tuning-pass.md): Weapon numbers vs CSV: tuning, turn rate
- [26-10-28-06](../issues/low-26-10-28-06-clamped-impact-below-table.md): A clamped session's point-blank direct hit deals less than the table
- [26-10-28-10](../issues/nit-26-10-28-10-ttk-model-gaps.md): Time to kill is not modelled for mortar at arming range, melee swings and the railgun pouch
- [26-10-31-01](../issues/low-26-10-31-01-weapon-table-blank-cells.md): Weapon table cells read blank without saying why
- [26-09-20-19](../issues/low-26-09-20-19-tuning-coupled-weapon-tests.md): Weapon tests coupled to tuning

Also: the "balance pass" items in `ZZZ-housekeeping.md`. Related: [26-10-01-09](../issues/low-26-10-01-09-impact-armor-cost-decisions.md): Decide: surface impact and dash armor cost

## What already rests on the current numbers

A rebalance has to carry these along: the info page's DpS and TTK table, the damage-over-time viewer, the wrist crossbows' rated targets.

## Starting point

Disc, thumper, grenade launchers and mortar deal the 1-hp floor on a direct hit, while the weapons CSV gives discs "medium direct hit dmg". No deviation file covers this, and each new weapon adds to what a CSV-faithful answer would have to re-tune.

## Decide first

What a direct hit is worth per weapon family, and whether the rating factors in splash and knockback; the rest of the numbers follow from that.
