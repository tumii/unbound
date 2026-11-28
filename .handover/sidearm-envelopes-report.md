# Round 1 fix report (sidearm-envelopes)

## Outcome
Both round-1 findings are fixed (Doxygen only) in commit f4f6e70.
`bazel test --config=quiet //...` exit 0: "Executed 3 out of 850 tests: 850 tests pass."

- Worktree: /ai/unbound/.claude/worktrees/agent-a6203ad30f3b9c599
- Branch: worktree-agent-a6203ad30f3b9c599
- History: f500866 (mine), then the tester's 751c5bf, ab7212e and 3526402, then f4f6e70 (this fix).

## Changes
Both are in `unbound/modelling/weapon/weapon_geometry.hpp`.

1. `weaponBoreHalfExtents` (around line 213): the single-bore bullet now says the bore is on the
   envelope axis for the pistol, thumper, grenade launchers s/m/l, mortar and railgun, and for the
   revolver `k_revolver_chamber_ring_radius` above it (the top chamber's line). The size
   `(r + w, r + w)` is unchanged.
2. `weaponParts`, wrist-crossbow bullet (around line 773): rewrapped so `spins == false`,
   `folds == true`, the hinge `up` expression and `k_wrist_crossbow_limb_half_width` each stay on
   one line.

The tester's `human_arm_pose_test` is left as the tester wrote it.
No public API changed; no tests rewritten or deleted this round; kernel hash unchanged.
Gates were not rerun for this Doxygen-only change.
