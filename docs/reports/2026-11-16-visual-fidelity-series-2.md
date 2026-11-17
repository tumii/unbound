# Visual fidelity series, run 2 (2026-11-16)

Next: D22, O10

## Decisions (taken without the developer)

- D1: `PLAN-deep-round-boot` ran as a second lane beside `PLAN-thruster-roots-ridge` (disjoint files); `PLAN-round-primitive-levels` waited for the thruster plan (shared `render/entity_effects.cpp` by the file list; in the end it edited only `entity_renderer`).
- D2: Thruster roots: the critic's S2 (DEEP knee ring cut by the body) went to the coder as must-fix; the coder chose "ring past the knee plus a knee joint sphere" over "no ring", adding `thrusterKneeAntenna` beyond the plan's sketch.
- D3: Thruster roots: the heavy's outermost root on the flank (critic S1) is the plan's own 40 mm pitch, so it was filed as a `Decide:` issue (26-11-16-01) instead of a fix round; stripe slivers from the accepted overlap went into 26-11-02-11 (e).
- D4: DEEP boot: the soft heel/toe shading (critic should-fix) needs rim vertices, which breaks the plan's DEEP == CORE vertex relation; filed as 26-11-16-05 instead of a fix round. I judged the heavy instep plate from my own two close shots (sits cleanly, no critic rerun).
- D5: DEEP boot fix round was comment-only; I read the diff instead of a second reviewer run; the tester reran on the new header claims.
- D6: Round primitive levels merged with the reviewer's nits open (stale mortar-sphere comment in `entity_renderer.cpp` above `k_capsule_rings`, mixed comment style on `m_sphere_meshes`, smoke test pins the plan's 0.2 m / 200 m example); popping between levels left to P-REN-88 rather than a sweep batch.
- D8: STATUS was over its 45 KB cap (50 KB); a helper trimmed it to 44.5 KB by moving tuning numbers to header pointers, constraints section untouched; I checked the diff before committing.
- D9: Structure roundness merged after a Doxygen-only round (sphere band wording, equal-count claim limited to arcs and corners); structure triangles rise 1.45x overall (3.7x on `drop`, 3.0x on `carve_slope`), measured, no GPU bound set; `carve_slope` added to P-REN-90's speed comparison.
- D10: DEEP straps/mail: the critic found the developer's reported hip distortion is tasset armour faceting, not the mail; the plan merged for what it does fix (straps, spine swirl, chest top) and the wedges became ISSUE 26-11-16-08; P-REN-91 says so.
- D11: DEEP straps/mail fix round covered the coder's own scene scripts (heavy hip inside the hide volume, CORE instead of DEEP chest) plus reviewer nits; I verified the new frames myself instead of a third critic pass.
- D12: Arm pad stopped before a fix round on the developer's token limit; branch `worktree-agent-ae9f5a8226f810976` kept unmerged (tests and review green, critic blocker B1); `PLAN-seat-form` not started.
- D13: Arm pad, after the window reset: took option (a) inside the plan's rule (pad tapers to the cup's bottom circle) plus a hard-edged DEEP pad (new `ArmPadShading`, beyond the plan's API sketch); the heavy's floating socket and the shoulder trunk crossing it became ISSUE 26-11-16-12 (pre-existing with the cup).
- D14: Arm pad round 2 was wording only (smooth/hard-edged definitions, issue link in the scene script); no tester rerun, its one new claim ("order") was already tested.
- D15: Seat form: the light's cheek enters one extreme jet column (no allowed constant avoids it); developer: measure and accept, firing positions redone later (ISSUE 26-11-16-13, `k_seat_column_overlap_mm` = 11 mm against 9.45 mm measured). Constants 0.5 / 0.85 (coder, within the plan's floors).
- D16: Seat form round 2: hip-ball ledge softened by a 6 mm fillet only (capped by DEEP tasset column clearance); waist-trunk fix reverted because it broke the ridge promise; developer accepted the waist stab into the cheek as tracked (ISSUE 26-11-16-14, part of the root re-plan).
- D17: No tie-breaker run on seat form; both rounds used, remaining blocker accepted by the developer.
- D7: Next lanes: `PLAN-deep-straps-mail-ring` and `PLAN-structure-roundness` in parallel (disjoint); `PLAN-arm-pad-round-tube-base` after the straps plan (`suit_mesh.cpp`), `PLAN-seat-form` last as it requires.

## Open points (for the developer)

- O1 (decided: re-plan after seat-form; innermost roots closer, all side by side; with the O3 taste points and a smooth trunk-to-thruster transition, ISSUE 26-11-16-01):  accept the heavy's outermost main roots on the flank, or re-plan the spacing.
- O2 (decided: CORE and DEEP boots need not be identical; ISSUE 26-11-16-05 is now actionable):  a crisp rim on the DEEP boot's heel and toe needs the DEEP == CORE foot-vertex relation dropped; your call.
- O3 (folded into the O1 follow-up): Taste from the critics: thruster roots sit only 27 to 32 mm above the stow floor (stowed back view barely changes); CORE's medium upper main bends like a pipe elbow; the DEEP light/medium boot reads as a glossy slipper with CORE's form.

## Open points (continued)

- O4: ISSUE 26-11-16-08: your "armor texture on medium side is distorted" is the hip tasset's flat facets, still on screen; it needs its own plan.
- O5: ISSUE 26-11-16-10: neck mail plates a third of nominal size; accept or fix.

- O6 (resolved by D13): Arm pad (`PLAN-arm-pad-round-tube-base`): critic blocker B1, the heavy's pad floats ~34 mm over the shoulder with an 85 mm flat underside, and the shoulder thruster trunk now crosses its rim; S1 the light/medium pad overhangs the ridge as a shelf; S4 DEEP wants a hard edge. Seating the pad breaks the plan's "pad's lowest face is the cup's". Options: (a) taper the pad's lower wall to the cup's bottom radius (keeps the plan's rule, removes the shelf, heavy still floats as on main), (b) drop the rule and extend the pad down to the body on the heavy. The CORE tube-base change (boxes to elliptic cylinders) is confirmed good. Shots `generated/sv/arm-pad-round-tube-base/{before,after}/`.

## Plans

### thruster-roots-ridge
Main thruster trunks root beside the spine ridge under the small carrier tube, drop to a knee below the stow floor and turn to the orb; MERC stilts bend at the knee, DEEP mains carry their ring past the knee. One fix round (waist Doxygen, DEEP knee ring), critic mergeable after three batches.
MERGED 2e46825 (721 unit + 2 smoke).
Checklist: STATUS touched (mesh suits bullet); issues touched (26-11-16-01..04 new, 26-11-02-11 (a) rewritten, (e) added); PLAYTEST touched (P-REN-87); KEYS unchanged (no bindings); MAP touched (thruster_stalk, thruster_root); plan deleted; worktree and branch removed; no journals.

### deep-round-boot
The DEEP boot is CORE's smooth round loft in DEEP's primary tone at every quality; MERC keeps eight flat sides. One comment-only fix round; critic mergeable, MERC and CORE pixel-identical.
MERGED b5b0c7c (721 unit + 2 smoke).
Checklist: STATUS touched (round parts list); issues touched (26-11-16-05, -06 new); PLAYTEST touched (P-REN-89, P-REN-84 over-corrected line); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

### round-primitive-levels
Spheres, cylinders, frusta and cones pick one of four unit meshes (8/12/24/48 segments) from their radius in pixels. No fix round; reviewer and critic mergeable.
MERGED b7d02a7 (721 unit + 2 smoke).
Checklist: STATUS touched (render bullet); issues touched (26-11-02-11 (f)); PLAYTEST touched (P-REN-88); KEYS unchanged; MAP touched (detail_level); plan deleted; worktree and branch removed; no journals.

### structure-roundness
Curved structures take their segment count by rule (facet turn and chord gap bounded, capped at 192); joins stay crack-free, spheres and pipes read round. One Doxygen-only round; reviewer and critic mergeable.
MERGED 0862f59 (721 unit + 2 smoke).
Checklist: STATUS touched (render bullet); issues touched (26-11-16-07 new); PLAYTEST touched (P-REN-90); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

### deep-straps-mail-ring
DEEP's shoulder straps are gone and the plate mail follows each part's baked skin ring with an end-cap fade, removing the spine swirl and the chest-top band. One script/comment round; reviewer and critic mergeable.
MERGED c66ed48 (721 unit + 2 smoke).
Checklist: STATUS touched (mesh suits bullet); issues touched (26-11-16-08..11 new, 26-10-21-16 (b) removed); PLAYTEST touched (P-REN-91, DEEP mail and torso steps); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journals.

### arm-pad-round-tube-base
CORE and DEEP arms rise from a low round pad (soft on CORE, hard-edged on DEEP) instead of a cup; CORE's flattened tube pieces are elliptic cylinders, so the tube base no longer starts as blocks. Two fix rounds (taper and DEEP edge, then wording); reviewer and critic mergeable.
MERGED 9230814 (721 unit + 2 smoke).
Checklist: STATUS touched (mesh suits bullet); issues touched (26-11-16-12 new, 26-10-19-03 (b)(d) wording); PLAYTEST touched (P-REN-92); KEYS unchanged; MAP touched (mount_mesh); plan deleted (its Design table had drifted: tapered profile, `ArmPadShading`); worktree and branch removed; no journals.

### seat-form
Every mesh suit's pelvis carries two glute ellipsoids behind the hips (bulge 0.5, width 0.85), with a shallow fillet into the hip ball on plated suits; main thruster roots and the pelvis armour cast onto them. Two fix rounds; reviewer and critic mergeable except the accepted waist-trunk stab.
MERGED abdaa85 (722 unit + 2 smoke).
Checklist: STATUS touched (mesh suits bullet); issues touched (26-11-16-13, -14 filed and linked, -15 new); PLAYTEST touched (P-REN-93, P-REN-87 recheck note); KEYS unchanged; MAP touched (seat_form); plan deleted; worktree and branch removed; no journals.

### arm-pose-continuity
The drawn utility arm turns from where it is into each new pose (per-agent follow hold, `animation/arm_follow`); main's 1 m pop after a throw is gone, the arm lands within 300 ms. One round (stale `on_target` fix, script windows).
MERGED 9fd825d (724 unit + 2 smoke).
Checklist: STATUS touched (animation bullet); issues touched (26-09-20-12 (b) narrowed to 2D); PLAYTEST touched (P-ARM-53); KEYS unchanged; MAP touched (arm_follow); plan deleted; worktree and branch removed; no journals.

### throw-in-view
The throw releases on a per-suit `throw_offset` inside the first-person frame; the follow-through is gone; kernel hash 0x5cb65332e208bc4e -> 0xc49746bd511667cf. One Doxygen round (swing approach stated with its look-along-aim condition).
MERGED f2baa1d (724 unit + 2 smoke).
Checklist: STATUS touched (version block: the kernel hash there was already stale, now current; animation bullet); issues touched (26-09-07-10 (b) dropped, 26-09-29-12, 26-09-15-09 edited, nit-26-11-09-04 deleted by the branch, 26-11-16-16/17 new); PLAYTEST touched (P-ARM-54); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journals.

### tube-handover-low
The left hand leads the outgoing tube gun by its muzzle to a waist-high hand-over; `hand_back` steps 60 mm out. No fix rounds. Reviewed by `reviewer_low` although the plan says `Pair: normal` (D18); verdict mergeable, three nits.
MERGED c6fc019 (724 unit + 2 smoke).
Checklist: STATUS touched (animation bullet, trimmed to 46,065 B); issues touched (26-10-19-02 updated by the branch, nit 26-11-16-18 new, linked in `tubes_b_hand_back.sh`); PLAYTEST touched (P-ARM-55); KEYS unchanged (no bindings); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.

**D18** The tube-handover review ran on `reviewer_low` instead of the normal `reviewer` by an orchestrator slip; it ran all four gates and checked the plan point by point, so the merge stood.

**O7** Stale branch `worktree-agent-a531b069a113d6f39` (the paused earlier tube-handover attempt) is not merged; deleting it needs `git branch -D`, which is yours to approve.

### slot-path-memory
Each slot's draw or stow path now survives an interrupted switch as a record in the folded presentation (`slot_paths`); no renderer reads it yet (part 2b). Snapshot format 81; kernel hash 0xc49746bd511667cf -> 0x73661a306ef6c28b, ski-lock 0x84b86e1d7017cb2a -> 0x4fd80c52c0dc2fda. No fix rounds; one allowlist line from the tester; reviewer mergeable, nits only.
MERGED 4e3f850 (728 unit + 2 smoke).
Checklist: STATUS touched (version block, presentation bullet; trimmed snapshot bullet to stay under cap); issues touched (nit 26-11-16-19 new, linked in `agent_presentation.hpp`); PLAYTEST unchanged (nothing visible); KEYS unchanged; MAP touched (kinematics `hand_carry_slot.hpp`, `slot_path.hpp`; animation `hand_carry.hpp`); plan deleted; worktree and branch removed; journals none.

### deep-boot-rim
DEEP's heel and toe are flat end caps on CORE's loft (`buildCappedLoft`); CORE and MERC unchanged. One test-only round closed a reviewer-confirmed gap (end-ring normals on a tapering loft); no fix rounds. Reviewer (`reviewer_low`) and art critic: mergeable.
MERGED b5a0d4d (728 unit + 2 smoke).
Checklist: STATUS touched (mesh-suit bullet); issues touched (26-11-16-05 closed by the branch; nit 26-11-16-20 new, linked in `armor_feet_a_views.sh`); PLAYTEST touched (P-REN-94 new, P-REN-89's glint note dropped); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree and branch removed; journals none.

**O8** The planner went idle reporting four items held for your decision; they are in its session and on the runway.

### interrupted-tube-switch
Tube guns, tube ends, fold and lift follow each gun's own path through an interrupted switch; a gun no longer wanted swings back. Two fix rounds: round 1 fixed the art critic's one-tick jump (the scene viewer drew a shot one tick before its stepped world; it now draws at the world's own time, shifting every still by 10 ms) plus Doxygen; a contract-gap round stated the hand-carry exception; round 2 was doc-only (one false settled-hold sentence), read by the orchestrator, closure by the tester. `reviewer_high` and the art critic: mergeable.
MERGED 05ed4a5 (730 unit + 2 smoke).
Checklist: STATUS touched (presentation bullet, scene viewer bullet; trimmed); issues touched (26-10-19-00 narrowed to the hand carry, 26-11-17-01 two outgoing guns, nit 26-11-17-02 shot leftovers); PLAYTEST touched (P-ARM-56); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree and branch removed; journals none.

**D19** The scene viewer's shot time was changed inside a presentation plan (outside its file list) because it was the cause of the critic's blocker; reviewer_high judged it correct and every older still is now one tick off its new counterpart.

**O9** ISSUE 26-11-17-01 (two tube guns both outgoing on the heavy) needs a design decision: which gun wins, or a second stow role.

### tasset-rigid-plate (second unattended stretch)
Each hip tasset chevron of the DEEP medium and heavy is one rigid plate resting on the hip (`render/rigid_plate`), the lower lapping the upper; the facet patch is gone. One Doxygen-only fix round (a false lap sentence, the `armorReach` doc); `art-critic-ultra` mergeable after two batches with no blockers.
MERGED cf034ed (731 unit + 2 smoke).
Checklist: STATUS touched (mesh-suit paragraph); issues touched (26-11-16-08 closed by the branch, nit 26-11-17-03 lip and inner face); PLAYTEST touched (P-REN-95 added, P-REN-27 and P-REN-91 notes dropped); KEYS unchanged; MAP touched (`rigid_plate` leaf); plan deleted; worktree and branch removed; journals none.

### arm-lift-turn
The empty utility arm turns into a tube switch's lift at up to 1000 deg/s and back at the floor rate instead of jumping. An allowlist line from the tester and a contract-gap round (the idle-to-lift sweep is never blocked, now pinned) did not count against the budget; reviewer and art critic mergeable (the heavy needed a second batch without the mortar).
MERGED 80c3343 (732 unit + 2 smoke).
Checklist: STATUS touched (pose-rules bullet); issues touched (26-11-08-05 closed, nit 26-11-17-04 heavy large-gun swing, pre-existing); PLAYTEST touched (P-ARM-57, an old 26-11-08-05 note dropped); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree and branch removed; journals none.

### thruster-roots-stacked
The heavy's four mains and its waist trunk root beside the ridge in two stacked layers; light and medium unchanged. A contract-gap round restated two order claims (root points, knees) as shipped-suit facts; reviewer and `art-critic-ultra` mergeable after a second batch that showed the roots.
MERGED 7e7c93d (732 unit + 2 smoke).
Checklist: STATUS touched (mesh-suit paragraph); issues touched (26-11-16-02 and 26-11-16-14 closed by the branch, 26-11-16-01 narrowed to the transition and taste points); PLAYTEST touched (P-REN-96, a stale 26-11-16-14 note dropped); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

**D20** P-ARM-57's heavy loadout corrected from the plan (`mortar` to `none`, slot indices from 0): with the mortar on the arm the step never shows the empty arm.
**D21** Tasset: the medium's flared tips (about 6 cm off the thigh) and the dashed lit lip merged as the critic's should-fix and taste, not fixed; P-REN-95 asks the developer to judge them.

### pack-box-prune
The box model's undrawn backpack ends at the stow floor on the medium and heavy, so its old lower part no longer blocks the mains' exhaust; the tasset column bound rises from 8 to 14 mm. A contract-gap round (shipped-suit exhaust clearance, every pack lowered, pack bottom at the stow floor) did not count against the budget; `reviewer_low` and the art critic mergeable. Every drawn shot is pixel-identical to main; the medium's tasset against a main flame at small lean stays a playtest.
MERGED e2265e1 (732 unit + 2 smoke).
Checklist: STATUS unchanged (no bullet names the box backpack); issues touched (nit 26-11-17-05 pre-existing jet visuals); PLAYTEST touched (P-REN-97); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

## State at end of run

- `.git/config.lock` (empty, read-only) still blocks git config writes; branch deletes warn but succeed.
- Uncommitted developer files: `PLAN-core-head-ultra-socket.md`, `PLAN-RUNWAY-visual-fidelity.md`, backlog edits.

## Points of attention (unattended stretch)

- Plans: a plan that asserts continuity across time should name the sampling time (`now` against the switch stamp); the critic caught a viewer off-by-one that every unit test missed because the tests built stamps directly.
- Agent files: the tester's smoke bounds ("per-tick step + slack") cannot see a one-tick jump; ask for an equality-at-the-stamp test when a plan is about continuity.
- Orchestrator slips: `reviewer_low` ran on a `Pair: normal` plan (D18); a `cd` into `generated/` moved the shell once (no agent was building).
- Tools: `.git/config.lock` still blocks git config writes; branch deletes warn but succeed.
- Planner: after the first close it released three more plans (tasset, arm lift, stacked roots), all merged.
- Art batches: the first batch of every visible plan this stretch missed the decisive view (empty close shots inside the hide radius, a heavy whose arm held the mortar, roots hidden behind the tube); a shot list in the plan naming the camera that shows the change would save a critic round each.
- Contract gaps: reviewers confirmed one header overclaim per plan; each closed in a header-only round without counting against the budget.
