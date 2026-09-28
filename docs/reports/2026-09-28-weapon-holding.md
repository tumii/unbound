# Run log 2026-09-28: PLAN-held-weapon-poses, then PLAN-weapon-carrier-arms

Next: D7, O4

Plans committed to main as `ae7dce2`. Sequential by the plans' own order (carrier-arms builds on `carrierClass`, `humanArmPoses`, `solveTwoBone` and the posed body); both name the High pair (`coder_high`, `reviewer_high`). All agents are briefed from the repo root with the worktree path; the orchestrator does not `EnterWorktree` or `cd` into a worktree while an agent runs (lesson of the previous run).

## Decisions (D)

- D1. held-weapon-poses: first person shows no hands for two-handed small and medium weapons (grips sit below the gun and out of frame; art critic S2). Recorded as a known limit of scope item 8, not fixed here: making them visible means moving the approved firing rows.

- D2. carrier-arms criterion 3 clause 3 amended: a strapped sidearm/sword rest may also enter every part the own posed forearm already enters (pitch −45..+45°); the own upper arm stays covered. The 253 torso cases come from `humanArmPoses` (previous plan) under the developer's "downward aims may clip".
- D3. carrier-arms: the light's idle arm railgun sits ~180 mm above its cap (the derived 190 mm utility segment cannot reach the idle target; no keyframe retune can fix it). Accepted as a light-only documented exception; the cap test stays strict for medium and heavy. SUPERSEDED by the developer 2026-09-28 (O2 answered): no exception; grip the idle railgun nearer its middle (one rule for every suit), and scale the railgun body only if that is not enough; the cap test stays strict for all suits.
- D4. carrier-arms: criterion 2's reach set is each carrier's own class and the class directly below (large arm: medium + large); smaller boxes on larger carriers take the solver's stretch fallback. The literal reading (a sidearm on the large carrier) had grown the large arm to 2×470 mm against "short, sturdy".
- D5. carrier-arms: the strapped sword points back along the left forearm (tip past the elbow) so it stays off the chest, face and first-person view (art critic S2).
- D6. carrier-arms B1 (pairs through the chest while firing; wrapping the flanks needed 1.2–1.9 m chains): developer 2026-09-28 chose "hand over and fold": the pair carries the gun to the hands during the switch, lets go and folds flat while firing, takes it back on a switch away; pairs may be thinner with more joints; small and medium rests vertical, muzzle up, top faces toward each other, one member at the gun's bottom, the other steadying its front end. Implemented as fix round 2 (the last normal round).

## Open points for the developer (O)

- O1. held-weapon-poses: the heavy's left hand cannot steady chaingun S/M, disc/shuriken/grenade launcher S/M at any pitch (the bottom-left edge sits ~660 mm from the left shoulder, the steadying reach is 655 mm), so it stays in the ready pose (the plan's documented fallback; only the impalers get a steadying hand on the heavy). Options: a larger steadying fraction, a steady point off the edge, or a different heavy `k_hand` row.

- O2. ANSWERED 2026-09-28 (developer: "we can a) scale the railgun body, b) grip it not necessarily at the end"; see D3). Was: accept the light railgun exception (D3), or choose a different idle hold (changes every suit) or a longer light utility arm (~250 mm+, against the CSV's "same size as a normal arm").
- O3. Follow-up for `docs/backlog/` (developer's to add; animation, not this plan), verbatim from 2026-09-28: "the idle small getting held in a vertical position (so it is not grilled by the shoulder thrusters) by two arms, handed forward around the right side, caught and moved backwards around the left side (basically, if we switch back and forth the gun rotates around the torso); the medium slot is also vertical, both guns point upwards, their "top" sides facing each other. The guns are held in the idle position by the arm swinging them forward at the very bottom. the medium slot then swings around the left and is returned the other way around. the second arm holding the guns steadies it always at the front end (i.e., it also catches the gun there) => for the animation the real arms shall really drop the gun and the aux arms catch them just moments later."

## Plans

### PLAN-held-weapon-poses
Weapons now ride carriers and fire from the carrier's mount (a new sidearm mount; a medium weapon on the heavy's large carrier fires from the left shoulder); held weapons pivot about the shoulder line; two-bone IK poses the human arms on the grip, under the barrel, along the aim or on the sword, in third person and (forearms, hands) in first person. One fix round (a steady-edge rounding case; wrists one hand radius below the box so hands never show through a thin gun; the melee scene script); art critic and reviewer_high both mergeable.

MERGED `89b8fdd`, `bazel test //...` 238/238.

Write-back (`1e0072a`):
- touched: STATUS "What works today" (new entry)
- touched: ISSUES new "Held-weapon-poses leftovers"; closed "Suit-body-model leftovers" (b); narrowed "Held-weapon audit" (2), (9)
- touched: PLAYTEST §EI 736–742
- unchanged: KEYS (no binding)
- touched: MAP `### pose` (`:weapon_progress`, `:weapon_parts`, `:human_arm`, `solveTwoBone`, `posedBodyPartPoses`) and physics `firingPoint`/`firingMountForSlot`; no header deleted
- touched: plan file deleted
- touched: worktree and branch removed
- touched: journal `.handover/held-weapon-poses.md` folded into ISSUES, removed with the worktree

### PLAN-weapon-carrier-arms
Carried weapons now hang on thin robotic arm pairs and a large arm from the pack, rest upright behind the pack or strapped to the forearms, and the utility arm is human-sized with an inward throw point. Two fix rounds shaped by developer decisions (railgun gripped at 1/5; pairs hand the gun over and fold while firing; upright rests with top faces toward each other); reviewer_high and the art critic both mergeable, silhouette items to ISSUES.

MERGED `b26d6ba`, `bazel test //...` 240/240.

Write-back (`d2c32e1`):
- touched: STATUS "What works today" (new entry)
- touched: ISSUES new "Weapon-carrier-arms leftovers"; closed "Modelling-firing-positions leftovers" (b); narrowed "Suit-body-model leftovers" (e)
- touched: PLAYTEST §EJ 743–749
- unchanged: KEYS (no binding)
- touched: MAP modelling:suit (carriers, rests, derivations, `:suit → :weapon`) and pose (`:carrier_arm`); `carrier_arm_pose.hpp` added, no header deleted
- touched: plan file deleted
- touched: worktree and branch removed
- touched: journal `.handover/weapon-carrier-arms.md` folded into ISSUES, removed with the worktree

## Points of attention

- Standing instruction from the developer (2026-09-28): "default to working around active changes" -- merge into main while the developer has uncommitted files, as long as the merge touches none of them; ORCHESTRATION.md's step 6 ("say so and wait") should say this (the orchestrator could not save it to memory: the memory directory is not writable from the sandbox).
- The art critic's first pass on both plans caught blockers no test could (hands through a thin gun; carrier pairs through the torso); the reviewer's arithmetic caught the carrier pairs passing through the other rest. Keep both on every visible plan.
- Two plans in a row hit a geometric contract the planner's estimates could not meet (steadying reach on the heavy; pairs wrapping the chest). Plans with IK or reach numbers would benefit from a planner-side probe before `Status: ready`.
- Agents briefed from the repo root with an explicit worktree path worked without the cut-off seen in the previous run.
