# Fix muzzle and aim line

Draft from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-09-03-22](../issues/high-26-09-03-22-fire-origin-not-at-muzzle-moving.md): Fired projectile does not start at the muzzle while moving
- [26-09-29-19](../issues/high-26-09-29-19-side-view-gun-heading-swings.md): Side view: gun heading swings out of the slice at steep cursor angles
- [26-10-31-04](../issues/low-26-10-31-04-side-arm-shots-left-of-crosshair.md): Side-arm shots fly a fixed angle left of the crosshair
- [26-10-18-14](../issues/low-26-10-18-14-chaingun-rounds-between-barrels.md): Chaingun rounds spawn between barrels
- [26-10-28-07](../issues/low-26-10-28-07-held-fire-ignores-aim-height.md): Held fire with a level view ignores the aim point's height after the first shot
- [26-09-29-20](../issues/low-26-09-29-20-aim-basis-steep-frame.md): Aim basis roll flip and steep frame test gap

Also: PLAYTEST P-WPN-10, -11, -29, P-ARM-04.

## Goal

A round leaves the drawn muzzle and lands on the crosshair for every gun, moving or still, in first person and side view.

## Decide first

Fix the moving-shooter origin (26-09-03-22) now, or wait for the shooter-authored shots of `LATER-revisit-event-handling.md` and fix only the aim half here?
