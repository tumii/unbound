# Void-span series (2026-11-10)

Next: D3, O2

Plans in order: `PLAN-void-span-walls`, `PLAN-void-span-render`, `PLAN-structure-carve-key`; then `planner-11-10` finishes the draft of `PLAN-tutorial-sw-carve` against `main`.

## Decisions (D)

- D1: void-span-walls: the plan's wall rule (rock overlap of more than 2 mm within the body's height) never held a cylinder 2 mm tall or less, so zero-height shockwave parts crossed a pit's rock laterally. Fixed in round 1 as a 2 mm step tolerance at the feet (`fb > z_bottom + min(2 mm, height)`). Side effect accepted by reviewer_high: a face thinner than 2 mm above the feet now also holds a tall body. The plan's Design formula is superseded by the code and its Doxygen.
- D2: STATUS was over its 45 KB cap before this series; I cut the stress-harness bandwidth figures and the `RecordDeltaMemo` sentence from the snapshot bullet to make room.

## Open points (O)

- O1: no plan in this series has a playtest step yet; void-span-walls changes no shipped map (no open void exists until plan 3).

## Plans

### PLAN-void-span-walls

An open void (`k_void` with `k_z_span` or `k_layer_offset`) is a lateral wall only where rock stands outside it at the body's height; outside bodies are no longer pulled in. One fix round (the zero-height hole, a false sweep sentence) plus a header-only contract-gap round.
MERGED e586f09, 677 unit + 2 smoke.
Checklist: STATUS touched (world-volume bullet; snapshot bullet trimmed for the cap); issues unchanged (none filed or closed); PLAYTEST unchanged (no shipped map has an open void); KEYS unchanged; MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.

## Points of attention
