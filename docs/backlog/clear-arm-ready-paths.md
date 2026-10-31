# Clear the arm ready paths

Draft from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-10-20-03](../issues/high-26-10-20-03-light-arm-ready-path-through-bracket.md): Light utility arm's ready path passes through its shoulder bracket
- [26-10-20-04](../issues/high-26-10-20-04-heavy-gun-ready-path-through-pack.md): Heavy guns 18/21 ready path passes through the pack body
- [26-10-20-05](../issues/low-26-10-20-05-ready-paths-graze-brackets.md): Ready paths graze the shoulder brackets on medium and heavy
- [26-10-19-02](../issues/low-26-10-19-02-tube-clearance-residuals.md): Tube clearance residuals
- [26-10-06-05](../issues/low-26-10-06-05-arm-firing-ready-violations.md): Arm firing/ready pose clip violations and clearance promise
- [26-10-04-00](../issues/low-26-10-04-00-rail-arm-clearance.md): Rail arm: gun path, no-snap, test nits
- [26-09-29-11](../issues/low-26-09-29-11-large-draw-clearance-and-rail-grip.md): Large draw clearance and rail grip precision
- [26-10-13-02](../issues/low-26-10-13-02-ready-arm-segment-lengths.md): Ready-arm segment lengths

Also: PLAYTEST P-REN-23, P-ARM-23, P-ARM-05.

## Goal

No gun or arm passes through the pack, a bracket or a thruster on a ready or draw path, and the depths are measured past the current floor.

## Decide first

Is clearance a hard asserted rule on every path (`k_pack_clear_mm`), or is there an accepted depth below which a graze stays measured only?
