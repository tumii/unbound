Next: D3, O1

# Guided shoulder weapons series

Plans: PLAN-guided-arm-frame, PLAN-guided-toggle, PLAN-guided-reach, PLAN-guided-crosshair, in that merge order.

## Decisions

- D1: arm-frame (coder_low) and toggle (coder) run in parallel, as both plans allow; toggle keeps the old field name and gets main merged in before its merge.

- D2: the arm-frame review's two non-blocking findings (renderer_api brief names only the large gun; withLaunchFrame's arm-slot muzzle claim has no test) went to the toggle lane, where the arm first gets a launch frame.

## Open points

## Plans

### PLAN-guided-arm-frame
The pose code reads `WeaponAim::launch_frame` (renamed from `large_frame`) for the arm hold class as well as the large one; the arm side of `armReadyPose` follows it, the grapple does not. No visible change until toggle. Pair low, one round, no fix round.
MERGED 3aab0e1 (962 unit, smoke 21/21; suit_mesh_quality_test timed out under host load in the gate run and passed alone uncached).
Checklist: STATUS unchanged (no behaviour change; the toggle merge rewrites the combat laser bullet); issues none filed (nit: launch_frame_test.cc header and helper names still say "large"); PLAYTEST, KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

## Points of attention
