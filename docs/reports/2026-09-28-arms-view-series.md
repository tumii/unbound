# Run log 2026-09-28: ego-view-polish, folding-weapons, arm-aim-aids, utility-arm-rig

Next: D3, O2

The developer chose four of the five ready plans (PLAN-ctf-overtime skipped). Order from the plans: ego-view-polish ∥ folding-weapons, then arm-aim-aids (after ego-view: wire version, renderer entity block), then utility-arm-rig (after arm-aim-aids and folding-weapons). arm-aim-aids and utility-arm-rig name the High pair. Agents are briefed from the repo root with the worktree path.

## Decisions (D)

- D1. folding-weapons: `meleeBladeReachPose` stays public (the plan's non-goal "trail keeps the sim-range arc" needs it; reviewer: a cross-module `detail::` call would be worse).
- D2. ego-view-polish: the mortar crosshair group is `kind:mortar` (the projectile's name), not the plan's `kind:mortar_shell`, which never parses.

## Open points for the developer (O)

- O1. folding-weapons: does the 200 mm strapped sword stub read as a folded blade, or as a white wrist plate (PLAYTEST 752)?

## Plans

### PLAN-folding-weapons

Impaler limbs fold along the spine at rest, on the switch away and through the magazine reload; the hands grip the spine; the sword is a 200 mm stub that extends early in the swing. Reviewer and art critic: mergeable, no blockers; one contract-only fix round (headers, no functional change; does not count against the budget).
MERGED `fbc98e0`, `bazel test //...` 240/240 on main.
- STATUS touched: "What works today", new "Folding impaler limbs" entry.
- ISSUES touched: new "Folding-weapons leftovers"; "Held-weapon-poses leftovers" (c) partly closed; "Weapon-carrier-arms leftovers" (c) narrowed.
- PLAYTEST touched: new §EK, steps 750–753.
- KEYS unchanged: no bindings.
- MAP touched: modelling `:weapon` (folded/grip envelopes), pose `:weapon` (`meleeBladeReachPose`, `weaponOpenFraction`, fold argument). No header added, moved or deleted.
- Plan file deleted. Worktree and branch removed. No journals.

## Points of attention
