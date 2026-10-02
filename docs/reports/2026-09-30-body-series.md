# Run log 2026-09-30: the body series (14 plans)

Next: D44, O9

Started on the developer's word ("15 ready plans just landed, go orchestrate"), plans on main at `109ccd1`. 14 plans carry `Status: ready`; PLAN-deep-heavy-shell is `draft` and is not part of the run. Order from the plans' own "start only after" lines:

1. PLAN-animation-split
2. PLAN-skeleton-joint-tree, in parallel PLAN-steep-aim-standoff (High pair) if the file sets are disjoint
3. PLAN-human-proportions (High pair)
4. PLAN-human-hands (High pair)
5. PLAN-robot-grippers
6. PLAN-movable-rig (High pair)
7. PLAN-body-motion (High pair; needs movable-rig and steep-aim-standoff)
8. PLAN-death-debris, in parallel PLAN-stride-and-surface-lean if the file sets are disjoint
9. PLAN-suit-mesh-pipeline (High pair)
10. PLAN-limb-hinge-roll, in parallel PLAN-suit-shading (High pair) if the file sets are disjoint
11. PLAN-deep-plates

## Decisions (D)

- D1. Plan choice (orchestrator): "go orchestrate" is read as the go for the whole series in dependency order, since only PLAN-animation-split is eligible at the start and every other plan names its predecessor.
- D2. animation-split (orchestrator): merged with acceptance criterion 10 unmet, because `dependency-graph.sh --check` fails on main's 11 known render edges and the branch adds none (reviewer confirmed); the same holds for every later plan of the series and is not recorded again.
- D3. skeleton-joint-tree and steep-aim-standoff run one after the other, not in parallel: both edit `suit_geometry.hpp` and each plan forbids it.
- D4. skeleton-joint-tree: no art critic. The plan promises an unchanged picture and 48 before/after scene-viewer shots are byte-identical (again after the fix round).
- D5. skeleton-joint-tree fix round 1 (orchestrator): although the verdict was mergeable, the coder fixed the reviewer's two low-severity rotation defects with the five confirmed header gaps, because PLAN-human-hands hangs geometry on the forearm axes. The opposite-direction rule now differs from the plan's sketch (half turn about an axis orthogonal to the rest direction, not about `right`); later coders are told in their briefs.
- D6. steep-aim-standoff parked, the series continues with human-proportions, human-hands, robot-grippers and movable-rig, none of which names it as a prerequisite; step 1 is not merged alone (unused data whose numbers may change with the decision). PLAN-body-motion and everything after it wait on O2.
- D7. human-proportions (developer's decision on O3, recorded here for the follow-up plans): heavy chest depth 215 instead of 190 (abdomen 180, left-shoulder forward 305), medium arm split 360/305 instead of 365/295, the clamped two-bone rounding fixed in animation code, criterion 9 widened for that file and the kernel hash. PLAN-human-hands, PLAN-robot-grippers and PLAN-movable-rig quote the old table; their coders get the final numbers in the brief.
- D8. human-proportions: reviewer_high's two Doxygen must-fixes went back to the coder as a text-only round with criterion 9 widened to `arm_pose.hpp` for Doxygen; the art critic ran in parallel on the unchanged build; the text round was not re-reviewed.
- D9. Developer's decision on O2 (2026-09-30, quoted: "Re measure, ball launcher shall never block; if re measure did not fix things and if the body movement comes anyway, a temporary degradation (weapon out of hand) is accepted if the follow up plan has the fix as blocking again."). So: (a) the steep-aim step 2 is re-measured on main with the human-proportions arms; (b) the ball launcher leaves the reach contract, it never blocks a merge; (c) if a miss remains, PLAN-steep-aim-standoff may land with the right hand leaving the grip where it cannot reach, provided PLAN-body-motion carries restoring the grip as a blocking acceptance criterion (the planner adds it to that plan; the orchestrator does not merge steep-aim in degraded form before that line exists).
- D10. human-hands (orchestrator): the plan's palm-on-grip hand targets put the right wrist inside the arm's inner reach during an unequip swing past the shoulder (medium and heavy, pitch 30-45; palm miss up to 33.1 mm, `CarrierArmHandOverTest.EveryFrameOfAnUnequipTheOutgoingGunHasAHolder`). Taken: in exactly those frames the hand's forward tilts away from the shoulder by the least angle that puts the wrist back on the inner reach, palm stays on the grip (coder prototype: up to 14.5 degrees); the table's `f = X.forward` holds everywhere else. Not put to the developer: transient, a few frames of an unequip, no rule loosened.
- D11. PLAN-move-projectile-palette-narrow-overcharge (added by the developer mid-run, committed as `92e330d`) runs in parallel with human-hands; the only shared file is `scripts/dependency_rules.txt`. Acceptance 8 by byte-identical scene renders (21 PNGs, viewer deterministic across two runs on main), no art critic, as the plan says.
- D12. human-hands: reviewer_high's must-fix (the grip-plane sentence named the wrong bottom face) and six header nits went back as a headers-only round (not counted against the budget); D10's per-suit numbers and pitch threshold were turned from promise into dated measurement, and the tests pin only the 15.5-degree bound and the rule.
- D13. human-hands fix round 1 (functional, from the art critic, no blockers): the open steadying hand reaches past the muzzle and its thumb sticks out sideways, against the plan's "palm flat under the fore-end"; and the heavy's elbow flares to shoulder height for ~50 ms while unequipping the disc launcher M at 45 degrees up (D10 frames; main keeps it low). Sent to the coder before merge rather than filed, because the plan covers both.
- D14. steep-aim-standoff (orchestrator, within D9): the art critic found the heavy's left steadying hand dropping off the chaingun M at +60 only (on at +30 and +89); treated as the same accepted "weapon out of hand" degradation, recorded in ISSUES, and PLAN-body-motion criterion 12 extended to the steadying hand, instead of a fix round.
- D15. Developer's decisions on O4 (2026-09-30, all four recommended options): (1) the torso leans toward the look both ways, shares searched; (2) the steady check, reload clamp and laser W from the posed shoulder; (3) the left steadying hand may let go beyond measured, pinned ranges, criterion 12's left half narrowed, right half stays blocking; (4) the gun roll below -87 in physics is a separate later fix; (5) side view with the target behind is out of criterion 12, the reach test sets view_yaw. Written into PLAN-body-motion as a decision block by the orchestrator on the developer's word.
- D16. body-motion (orchestrator, within D15): the smallest-share search gave a downward torso share of 0 (no lean looking down), contradicting the developer's "lean toward the look both ways"; the orchestrator's own wording "smallest shares win" was the cause. Down share set to 30/90 (the probe's start, passes every promise, keeps the heavy's steadying hand far longer); up share stays 12/90 (smallest passing).
- D17. body-motion (orchestrator): criterion 12 applies with body motion on; `body_motion = off` reproduces today's upright body by design (criterion 7), whose right-hand misses (light side-arm thumper from +53, up to 35.4 mm; heavy chaingun M +80..+83, 0.4 mm) go to ISSUES.
- D18. body-motion fix round 1 (orchestrator, art critic's blocker and should-fix): the torso pitch pivoted about the shoulder line and opened the waist (see-through on the heavy) and read as a stoop at 30 degrees looking down; the chest now bends at the waist (chest/abdomen joint) and the downward bend is 15 degrees at straight down (developer's "lean toward the look both ways" kept; the critic reads 15 degrees as aiming). The up share 12 is re-verified under the new pivot.
- D19. body-motion (orchestrator, on the coder's stop in round 1): pivoting the chest on its back-bottom edge closes the waist but lowers the shoulders, and the light side-arm thumper then misses its grip at steep upward looks (10.9 mm at up share 12; no up share 11-30 passes, best 0.31 mm at 25). Taken: the coder's option 2, the upper body lifted back by the pivot's drop so the shoulders keep today's height and the waist overlaps; criterion 12 not narrowed, the body geometry in `//unbound/modelling` not touched.
- D20. body-motion: the heavy ball launcher's steadying range shrank to start at -49 with the 15-degree down lean; accepted (the ball launcher never blocks, D9).
- D21. death-debris and stride-and-surface-lean run in parallel: disjoint file sets (renderers and entity_effects vs `src/unbound/animation/` only), each told of the other.
- D22. stride-and-surface-lean (orchestrator): the plan's attach lean (20 degrees onto a vertical face) broke clearance and reach (heavy chaingun M 22.9 mm into the body, thumper reach 60 mm short); promises A, B, D extended to the attached state and the lean searched down: even 1 degree breaks the light side-arm thumper's skiing reach (baseline margin 1.0 mm), so the attach lean is removed and the stride kept; criterion 5 (lean on a face) and the wall picture are unmet by decision. The probe also found a pre-existing promise A break on main at -88 (medium chaingun M 2.67 mm into the body; the test samples every 5 degrees) - ISSUES.
- D23. Developer (2026-10-01): "Go to unattended mode, check if there are new ready plans landed if you are through". From here the orchestrator decides without asking and checks docs/plans/ for new ready plans after the series.
- D24. death-debris fix round 1 (orchestrator): the reviewer found pieces smaller than the 50 mm cast step resting inside the ground and pieces hitting a wall at scatter speed resting in mid-air; ruled: cast step at most the contact radius plus an end-point check; rest only after a hit while moving downward.
- D25. stride-and-surface-lean fix round 2 (orchestrator; art critic blocker and reviewer must-fixes): a sideways step must never cross the legs (side-step, each foot on its own side); walking keeps promises A and D over the full -89..+89 with no carve-out (the walking drop or half step may taper with pitch); an attached rider (structure or wall supported) never strides, although physics reports it grounded.
- D26. death-debris fix round 2 (orchestrator, correcting D24): "velocity z < 0 before the hit" is true for almost every falling piece, so slow sideways wall hits still rested in mid-air; a piece now rests only after a hit within 45 degrees of straight down (downward speed above horizontal speed) that leaves it slower than the rest speed.
- D27. stride-and-surface-lean after round 2 (orchestrator): the walker meets promises A and D at every pitch from -89 to +89 except -88, where it poses exactly like the standing body, and main's standing body already clashes there (medium chaingun M, 2.67 mm). Accepted as outside D25; filed under "Body-motion leftovers" (i); the stride branch is not held for it.
- D28. Order after the mesh merge (orchestrator): PLAN-limb-hinge-roll edits `body_motion.hpp`, which the stride branch also edits, so it waits for stride to land; PLAN-suit-shading (coder_high) and PLAN-config-panel-fixes (coder) start now, file sets disjoint. Marker critic should-fix 1 (third placement missing) settled by one top shot (`/tmp/unbound_sv/marker/r3_c_top/4000.png`: two turrets), a scene timing artefact.
- D29. marker-turret-fixes fix round 1 (orchestrator, reviewer F1): the joiner reproduction passed with and without the fix and the "until respawn" symptom was unexplained; ruled: trace the symptom through the four joiner states and make the reproduction fail without the fix (withheld full snapshots), name the root cause or the evidence for none.
- D30. marker-turret-fixes (orchestrator, coder's open question): no joiner test through a real kill-cam (needs a killer firing through GameHost); the path was checked by reading and goes to PLAYTEST.
- D31. stride-and-surface-lean after round 2 (orchestrator, correcting D25): D25's "an attached rider never strides" was written as `structure_supported`, which is also walking support on any roof or platform, so a suit never strode on a structure top (reviewer R2-1); and the look taper made the cadence unbounded (R2-2). The branch is merged (both rounds used, coder and reviewer agree, no impasse) and both are fixed forward on main by one small coder task before PLAN-limb-hinge-roll, which shares the file.
- D32. config-panel-fixes fix round 1 (orchestrator, reviewer finding 1): criterion 3 says the crosshairs kind shows only its editor, so it also hides the HUD file bar and help text; the copied 'marker' placeholder goes; the other nits are filed.
- D33. config-panel-fixes (orchestrator): the round's 8-line diff (two ids added to the hidden list, one placeholder emptied) was checked by the orchestrator against the two items instead of a reviewer re-run.
- D34. fov-sensitivity-and-spawn-key (orchestrator): no art critic; the only visible changes are a settings checkbox and the spawn button's hint text, both in PLAYTEST 992-993.
- D35. suit-shading (orchestrator, reviewer_high's analysis): criterion 1 accepted as met although 8 of 86 body frames differ by one 8-bit level on one pixel; the cause is float evaluation order under the plan's own cap, not a change in meaning.
- D36. suit-shading fix round 1 (orchestrator): the thruster-housing fix was checked by the orchestrator in the orbit pictures (housings now shade like the shin) and by a body-mode comparison (13 of 14 identical, the 14th the D35 pixel); no reviewer re-run for a one-function change.
- D37. advanced-options (orchestrator): the reviewer's one must-fix (a vacuous page test) and its confirmed contract gap (shorthand key list) were closed in a contract-only round (header and tests, no functional change; the coder also took two optional nits); merged without a reviewer re-run; no art critic, the viewer cannot show the ticked menu (PLAYTEST 999-1000).
- D38. stride fix-forward (orchestrator): the coder's 1-degree probe of promises A and D ran past 20 minutes and was stopped; accepted without it because only the phase rate changed (the reviewer confirmed the amplitudes are equal up to float order and the promises quantify over every phase).
- D39. stride fix-forward (orchestrator): the reviewer's one must-fix (the stance-foot direction in the Doxygen) was closed in a contract-only round with a world-motion test; merged without a reviewer re-run.
- D40. ski-dish-and-disc-glow (orchestrator): round 2 changed two render multipliers and the scene; judged by the art critic, gates green; merged without a reviewer re-run, shuriken face-on and the omni-to-directional evidence filed.
- D41. config-default-guard (orchestrator): fix round 1 (Start after an incomplete save; two contract sentences; help text) checked by the orchestrator in the diff; merged without a reviewer re-run; write-back short (PLAYTEST steps are the plan's six, in its git history).
- D42. limb-hinge-roll fix round 1 (orchestrator, reviewer F1): the plan's per-pose hinge sign (`dot(n, n0) < 0` -> negate) flips a bent arm a half turn when the wrist crosses the shoulder's frontal plane; the sign is now fixed once per limb from the rest joints so the raw bend axis stays continuous while bent; the snap at the straight threshold (F2) is documented, not removed (straight roll is unpromised by the plan); the criterion-4 tests are rewritten against the geometric bend plane.
- D43. limb-hinge-roll (orchestrator): no art critic; joint positions are unchanged and the reviewer expects only pixel-level differences (mesh facet roll, boot thrusters under strafing); PLAN-deep-plates' pictures will show the frames.

## Open points (O)

- O1. (settled: the developer committed them as `add4082`) Main had four unstaged deletions under `docs/backlog/` (add-glow, add-replay-capabilities, fix-arms-part-deux, organize-windows-test) when skeleton-joint-tree was merged; the orchestrator merged in the same command instead of waiting. They are untouched and unstaged. Are they yours to commit, and should merges wait while they are open?
- O2. (answered 2026-09-30, see D9) PLAN-steep-aim-standoff stopped at its fallback 3: the planned standoff clears the body but the right hand misses the grip by up to 73 mm (pistol, heavy) inside the tested +-45 degrees and up to 226 mm beyond (ISSUES "Steep-aim-standoff stopped"). Decision wanted: re-plan the standoff for the sidearm mount, or re-sequence the plan after PLAN-body-motion (shoulder follows the look) or PLAN-human-proportions (arm lengths), and whether the ball launcher is in the reach contract. Recommendation: re-measure after human-proportions lands, then let the planner revise; body-motion is blocked until then. Update: human-proportions landed (`511f321`); worst right-hand margin without a standoff 39.7 / 79.1 / 106.1 mm over -45..45 (ISSUES entry updated); the re-measure with the standoff is the planner's next step.
- O3. (answered 2026-09-30: the developer chose the tested remedies; the same coder continues) PLAN-human-proportions stopped at its fallback 5 (ISSUES "Human-proportions stopped"): the table breaks the heavy flag pull-in (15 mm), the heavy large draw head gap (3 mm), the medium unequip hand-over (10.8 mm) and exposes a pre-existing rounding fragility in the clamped two-bone solve. Tested remedies: heavy chest depth 215 (abdomen 180, left-shoulder forward 305) for the first two, medium arm split 360/305 for the third, an animation fix for the fourth, criterion 9 widened for the kernel hash and that animation file. Recommendation: take those remedies and continue on the same branch. Every remaining plan waits on this.
- O4. (answered 2026-09-30, see D15) PLAN-body-motion stopped at fallback 3 before any code (ISSUES "Body-motion stopped"): its torso rule (lean back looking up, upright looking down) makes the right hand's reach worse and cannot help downward; the left steadying hand fails on many heavy and medium guns at steep pitch; the held gun rolls up to ~90 degrees below -87 in physics. Decisions wanted: the torso rule (lean toward the look both ways, share searched), the steady check from the posed shoulder, a further lever for the heavy's steadying hand, the -89 gun roll (physics in or out of scope), side view with the target behind in or out of criterion 12. Every remaining plan of the series depends on this one.
- O5. Suit shading: dark-grey suits (the light and heavy bots' default primary) lost contrast against the night sky (legs 32 against a sky of 20, main 50; `/tmp/unbound_sv/suit-shading/after/suit_shading_b_flying/mesh_1920x1080/side/300.png`). Keep the plan's `ambient_ground`, or raise it so a shaded dark suit stays above the sky at 9-15 m? Recommendation: keep it until the colour plan sets the team tones (gray vs blue), then judge again; PLAYTEST 994.
- O6. Suit shading criterion 8 ("team colour recognisable at 50 m") cannot be met by shading: at 50 m a suit is ~20 px and only the nameplate tells the team, identical on main (`extra/after/far50_1080/100.png`). Soften the criterion or file it for the outline/enemy-colour work? Recommendation: file it with the colour plan (competitive mode's job).
- O7. Suit shading criterion 4: the highlight is invisible on the body with the plan's values (`tone_specular` 0.20, shininess 24); it shows only on the first-person gun barrel (`extra/after_r1/orbit_*`). Accept "dull in the beginning" or raise the values in a follow-up? Recommendation: accept for now and judge in-game (PLAYTEST 995) before PLAN-deep-plates adds plates that would carry it.
- O8. PLAN-deep-plates, the plan's first art-round decision: where the shoulder thrusters go. In round 1 they sit as lone portholes halfway down the pack's flat sides: invisible from front and back, half hidden by the carrier arm and stowed weapon, their flame runs down through the pack wall, and the heavy's two merge into one blob (`/tmp/unbound_sv/deep-plates/after/deep_plates_a_standing/heavy_1920x1080/side/100.png`, `deep_plates_e_thrusters/mesh_medium_1920x1080_jet/side/300.png`). The boot nozzles read well. Recommendation (art critic): move them up and out to the pack's top corners or the shoulder blades, facing back and down, in the boots' recessed-octagon language. This changes modelling thruster data (simulation-visible positions?) and needs your word.

## Plans

### PLAN-animation-split

`src/unbound/pose` is now `src/unbound/animation` with the same 28 target names; `muzzleIndexForShot` and `isDiscLikeProjectile` live in `//unbound/modelling`. No path or name deviates from the plan; no fix round, reviewer nits and both rejected contract gaps are in ISSUES "Animation-split leftovers".

MERGED `693a301`, 280 tests + smoke green on main.

- STATUS: touched: the `sub_tick.hpp` path in the dev-time-scale entry
- ISSUES: touched: new "Animation-split leftovers"; closed "`isDiscLikeProjectile` compares `k_disc` twice"
- PLAYTEST: touched: §FU step 935
- KEYS: unchanged: no binding
- MAP: touched: "animation" section (was "pose"), modelling paragraph, physics `weapon_pose.hpp` entry, diagram line
- graphs: touched: `docs/graphs/packages.{dot,svg}` regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written
### PLAN-skeleton-joint-tree

The suit body now sits on a 17-bone joint tree with one frame per bone, and every drawn part is placed through its bone's frame; the picture is byte-identical. One fix round (round 1 of 2); reviewer nits and planner items are in ISSUES "Skeleton-joint-tree leftovers".

MERGED `a712e3d`, 282 tests + smoke green on main.

- STATUS: touched: "A joint tree under the suit body"
- ISSUES: touched: new "Skeleton-joint-tree leftovers"; closes none
- PLAYTEST: touched: §FV steps 936-937
- KEYS: unchanged: no binding
- MAP: touched: modelling paragraph (`body_proportions.hpp`, `skeleton.hpp`, `suitSkeleton`, `bodyPartBones`), animation section (`:skeleton`, `:body`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written
### PLAN-steep-aim-standoff

Not merged. coder_high landed the standoff data (step 1) and stopped at the plan's fallback 3 when applying it broke arm reach; the branch is kept with step 2 as a red commit and its revert. No tester, reviewer or critic ran.

- STATUS: unchanged: nothing landed
- ISSUES: touched: "Steep-aim-standoff stopped"
- PLAYTEST, KEYS, MAP: unchanged: nothing landed
- plan file: status set to in-progress (stopped)
- worktree and branch: kept for the decision (O2)
- journals: the coder's `.handover/steep-aim-standoff.md` stays in the kept worktree; its content is in the ISSUES entry
### PLAN-human-proportions

Not merged. coder_high applied the plan's table and stopped at fallback 5 with four relation tests failing that no allowed input fixes; the branch holds one red WIP commit. No tester, reviewer or critic ran.

- STATUS, PLAYTEST, KEYS, MAP: unchanged: nothing landed
- ISSUES: touched: "Human-proportions stopped"
- plan file: status set to in-progress (stopped)
- worktree and branch: kept for the decision (O3)
- journals: `.handover/human-proportions.md` stays in the kept worktree; its content is in the ISSUES entry
### PLAN-human-proportions

The suits have human proportions held as static relations, with your heavy chest depth 215 and medium arms 360/305; the two-bone solve is straight at full reach. First attempt stopped at fallback 5, finished after your decision; one Doxygen-only round; art critic mergeable after two batches (at 50 m a lone heavy head-on reads like a large medium, left to the mesh plans).

MERGED `511f321`, 282 tests + smoke green on main, dependency check clean.

- STATUS: touched: "Human body proportions per suit"
- ISSUES: touched: new "Human-proportions leftovers"; closed "Human-proportions stopped"; "Steep-aim-standoff stopped" gains the new reach margins
- PLAYTEST: touched: §FW steps 938-943
- KEYS: unchanged: no binding
- MAP: touched: `solveTwoBone` full-reach band; no header added, moved or deleted
- graphs: unchanged: no BUILD edge changed
- plan file: deleted
- worktree and branch: removed
- journals: `.handover/human-proportions.md` folded into ISSUES, removed with the worktree
### PLAN-move-projectile-palette-narrow-overcharge

The projectile palette lives in `//unbound/common` as `Color`, the overcharge and hurt-ring leaves take values instead of a `PlayerState`, and the three temporary render rules lines are gone; nothing drawn changes (21 scene renders byte-identical, also after the fix round). One fix round (hud.cpp palette round trips, a dead Doxygen clause, nits).

MERGED `687613d`, 283 tests + smoke green on main, dependency check clean (406 edges).

- STATUS: touched: the palette path and `overchargeBlinkOn` shape in the colour entries
- ISSUES: touched: new "Palette-move leftovers"; closed "Disallowed edge `render:overcharge_visual -> world`" and Night2 leftover (f)
- PLAYTEST: touched: §FX step 944 (optional)
- KEYS: unchanged: no binding
- MAP: touched: `unbound/common` (`weapon/projectile_palette.hpp`), world (palette clause dropped), render (`overcharge_visual`, `hurt_ring`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written
### PLAN-human-hands

Each arm ends in a seven-box hand per suit, posed per hold: gripping right hand, cradling left hand (from the art round), laser box on the back of the left hand, melee fist, reload hand; D10 turns the hand up to 15.5 degrees where the wrist would fall inside the inner reach. Headers-only round (D12) and one fix round from the art critic (D13); art critic mergeable on re-shot pictures; merge needed one Doxygen conflict against the palette plan resolved in `render/renderer.hpp`.

MERGED `0d89b5b`, 285 tests + smoke green on main, dependency check clean.

- STATUS: touched: "Human hands"
- ISSUES: touched: new "Human-hands leftovers"; closes the D21/D22 laser promise note, eases Weapon-presentation (h)
- PLAYTEST: touched: §FY steps 945-949
- KEYS: unchanged: no binding
- MAP: touched: modelling (`suit/hand.hpp`, `suitHand`), animation (`:hand`, `human_arm_pose.hpp` additions, `k_wrist_joint`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: `.handover/human-hands.md` folded into ISSUES, removed with the worktree
### PLAN-steep-aim-standoff

Hand-held guns stand out in front of the body at steep pitch, so none enters its owner from -89 to +89 degrees; level aim pixel-identical. Landed degraded as the developer accepted (D9, extended by D14): the hands let go beyond measured ranges until PLAN-body-motion criterion 12. First attempt stopped at fallback 3; re-measured after human-proportions and human-hands (worst miss 169 -> 94 mm); no fix round; reviewer_high and art critic mergeable.

MERGED `a6a594f`, 286 tests + smoke green on main, dependency check clean.

- STATUS: touched: "Guns clear the body at every pitch"
- ISSUES: touched: new "Steep-aim-standoff leftovers"; closed "Steep-aim-standoff stopped"; the `k_hand` nit in Human-hands leftovers
- PLAYTEST: touched: §FZ steps 950-953
- KEYS: unchanged: no binding
- MAP: touched: modelling (`firingSteepStandoff` and friends), physics `weapon_pose.hpp` entry
- plan file: deleted; PLAN-body-motion criterion 12 updated with the ranges and the steadying hand (D14)
- graphs: unchanged: no edge changed
- worktree and branch: removed
- journals: `.handover/steep-aim-standoff.md` folded into ISSUES, removed with the worktree
### PLAN-robot-grippers

The robotic arms end in grippers (hand grippers on the utility and large arms, clamps on the carrier pairs) that open, cradle or close per state; carrier members report `holding`. No fix round; one test-only round (ratio-pinning tests replaced by relations); reviewer mergeable after it; art critic mergeable after a 100-picture close-up batch.

MERGED `da822bf`, 288 tests + smoke green on main, dependency check clean.

- STATUS: touched: "Grippers on the robotic arms"
- ISSUES: touched: new "Robot-grippers leftovers"
- PLAYTEST: touched: §GA steps 954-957
- KEYS: unchanged: no binding
- MAP: touched: modelling (`suit/gripper.hpp`), animation (`:gripper`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written
### PLAN-movable-rig

Every presentation pose takes a body motion and follows the torso skeleton; body-attached and world-referenced parts classified and documented per helper; zero motion byte-identical in 224 pictures. One fix round (gripper up rule misclassified, exact held box); reviewer_high mergeable; no art critic.

MERGED `07ef98a`, 291 tests + smoke green on main, dependency check clean.

- STATUS: touched: "A movable rig"
- ISSUES: touched: new "Movable-rig leftovers"
- PLAYTEST: touched: §GB step 958
- KEYS: unchanged: no binding
- MAP: touched: animation (`:skeleton_frame`, `:body_motion`, the chain)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written
### PLAN-body-motion

Not merged. coder_high measured before coding and stopped at fallback 3: the plan's torso rule cannot meet criterion 12 (see O4). No tester, reviewer or critic ran.

- STATUS, PLAYTEST, KEYS, MAP: unchanged: nothing landed
- ISSUES: touched: "Body-motion stopped"
- plan file: status set to in-progress (stopped)
- worktree and branch: removed automatically (no commit); a fresh coder restarted from ISSUES after D15
- journals: `.handover/body-motion.md` stays in the kept worktree; its numbers are in the ISSUES entry
### PLAN-body-motion

The body moves: head and waist follow the look (15 down, 12 up), ski crouch, air lean and roll, per-agent smoothing, a live `body_motion` setting; the right hand holds the grip at every pitch (steep-aim degradation lifted). First attempt stopped before code; restarted on the developer's D15 (after its worktree vanished); D16-D20 by the orchestrator; one fix round (waist gap and stoop, contract fixes); reviewer_high and art critic mergeable.

MERGED `37a7a34`, 292 tests + smoke green on main, dependency check clean.

- STATUS: touched: "The body moves"
- ISSUES: touched: new "Body-motion leftovers"; closed "Body-motion stopped" and Steep-aim-standoff leftovers (a)
- PLAYTEST: touched: §GC steps 959-964
- KEYS: unchanged: no binding (a graphics setting)
- MAP: touched: animation (`:body_motion` contents, `:body_motion_drive`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: none left (the first attempt's were lost with its worktree)
### PLAN-death-debris

A killed suit breaks into its drawn parts that fly, bounce, rest on the ground and fade (renderer only, `death_debris` setting). Two fix rounds (small pieces sinking; pieces resting on walls, re-ruled D26 after my D24 rule was wrong); the criterion-10 scene first drew nothing (it started one frame late); art critic and reviewer mergeable.

MERGED `6b5e2a3`, 295 tests + smoke green on main, dependency check clean (416 edges).

- STATUS: touched: "Death debris"
- ISSUES: touched: new "Death-debris leftovers"
- PLAYTEST: touched: §GD steps 965-969
- KEYS: unchanged: no binding (a graphics setting)
- MAP: touched: render (`:debris`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written
### PLAN-mortar-arming (from the developer's batch of seven)

The mortar arms at 0.5 s, bounces for 1 s with 0.75x restitution, and an unarmed shell bounces off agents with its direct hit. No functional fix round; one Doxygen round (a self-contradicting knockback sentence, owner grace stated); no art critic.

MERGED `690ce09`, 296 tests + smoke green on main, dependency check clean.

- STATUS: touched: "Mortar arming"
- ISSUES: touched: new "Mortar-arming leftovers"
- PLAYTEST: touched: §GE steps 970-972
- KEYS: unchanged: no binding
- MAP: touched: common (`Fuse::arm_delay`, `:fuse_test`)
- graphs: touched: regenerated
- plan file: deleted
- worktree and branches: removed (incl. the stray original worktree branch)
- journals: unchanged: none written

### PLAN-suit-mesh-pipeline

`suit_model = mesh` draws every body part, the first-person arms and the debris from generated undersuit meshes in a four-tone entity shader; `body` and `capsule` are byte-identical to before. High pair; reviewer_high's only must-fix was the first-person scene script (its light loadout was refused, so the scene drew nothing), fixed by coder_high; art critic mergeable. Mesh mode reads darker than the body colour (filed).

MERGED `8220c8c`, 299 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: suit body model paragraph (`suit_model = mesh`)
- ISSUES: touched: new "Suit-mesh-pipeline leftovers"; "Body-motion leftovers" (i) (the -88 clash, D27)
- PLAYTEST: touched: §GF steps 973-978
- KEYS: unchanged: no binding
- MAP: touched: render (`:entity_vertex`, `:suit_mesh`, 96-byte uniforms, `SuitModel` mesh)
- graphs: unchanged: regeneration produced no diff
- plan file: deleted
- worktree and branch: removed
- journals: touched: `.handover/suit-mesh-pipeline.md` folded into the leftovers, deleted with the worktree

### PLAN-stride-and-surface-lean

A grounded suit strides with its travel direction with stance feet that do not slide, side-steps without crossing its legs, lowers its body by `walkDrop` while walking and leans onto ridden faces; stride and drop taper away at steep looks so the gun promises hold. Two fix rounds (D25 for round 2), the -88 clash ruled pre-existing (D27), the reviewer's R2-1/R2-2 fixed forward (D31); art critic mergeable after a feet-in-frame shot.

MERGED `8931a30`, 299 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "Feet step, bodies lean onto faces"
- ISSUES: touched: new "Stride-and-surface-lean leftovers" (fix-forward (a)/(b) marked)
- PLAYTEST: touched: §GG steps 979-983
- KEYS: unchanged: no binding
- MAP: touched: animation `:body_motion_drive` (`walkDrop`, `walkLookScale`, stride)
- graphs: unchanged: no new edge
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none in the worktree

### PLAN-marker-turret-fixes (from the developer's batch of seven)

Turrets land exactly on their target, a marker draws its beam only while it tracks someone, overlapping placements are refused and refunded, and lean snapshots now carry deployables to joiners. One fix round (D29: the reproduction now fails without the fix; protector refusal tests; scenes reframed); D30 left the real kill-cam path to playtest; reviewer and art critic mergeable.

MERGED `f5cc1a0`, 299 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "Grapple aim help and the marker turret" (Fixes bullet)
- ISSUES: touched: new "Marker-turret-fixes leftovers"; "Arm-aim-aids leftovers" (a) and the targetless beam of (d) closed
- PLAYTEST: touched: §GH steps 984-988
- KEYS: unchanged: no binding
- MAP: unchanged: no header added or moved (`placementBlocked` in `physics/deployable_step.hpp`, `GameHost::k_full_snapshot_period` public)
- graphs: unchanged: no new edge
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

### PLAN-config-panel-fixes (from the developer's batch of seven)

In the browser panel, dragging a HUD element no longer scrolls the page, crosshairs have their own kind tab, and the loadout cards offer deployables like the in-game screen. One small round (D32), checked by the orchestrator (D33); no art critic (browser only, playtest steps 989-991 are the JavaScript's only check).

MERGED `b607824`, 300 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "Browser panel" (config-panel paragraph)
- ISSUES: touched: new "Config-panel-fixes leftovers"
- PLAYTEST: touched: §GI steps 989-991
- KEYS: unchanged: no binding
- MAP: touched: `unbound/game` (`deployable_choice.hpp`)
- graphs: unchanged: regeneration produced no diff
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

### PLAN-fov-sensitivity-and-spawn-key (from the developer's batch of seven)

Mouse look scales with the FOV target (`mouse_fov_scaling`, default on), and the rebindable SPAWN NOW key is gone: any key releases, Enter on the spawn screen, with the button hint to match. No fix round; reviewer mergeable with nits; no art critic (D34).

MERGED `1b5c282`, 300 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "FOV-scaled mouse look"
- ISSUES: touched: new "Fov-sensitivity-and-spawn-key leftovers"; "Playtest 2026-09-30" SPAWN NOW hint closed
- PLAYTEST: touched: §GJ steps 992-993
- KEYS: touched: SPAWN NOW row removed; spawn-screen Enter row; kill-cam paragraph
- MAP: unchanged: no header added or moved
- graphs: unchanged: no new edge
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

### PLAN-suit-shading

Mesh suits are lit (sky/ground ambient, diffuse, a soft per-tone highlight) and get a contact patch on the ground; everything else stays flat. High pair; one fix round (thruster housings suit-lit), checked by the orchestrator (D36); criterion 1 accepted up to one level of rounding (D35); three look questions for the developer (O5-O7).

MERGED `b77a209`, 303 tests + smoke green on main, dependency, unused-deps and shader checks clean.

- STATUS: touched: suit body model paragraph (suit shading)
- ISSUES: touched: new "Suit-shading leftovers"
- PLAYTEST: touched: §GK steps 994-998
- KEYS: unchanged: no binding
- MAP: touched: render (`:entity_lighting`, `:contact_shadow`, 144-byte uniforms, `setLighting`)
- graphs: unchanged: regeneration produced no diff
- plan file: deleted
- worktree and branch: removed
- journals: touched: `.handover/PLAN-suit-shading.md` (gitignored) folded into the leftovers (c), deleted with the worktree

### PLAN-advanced-options (from the developer's batch of seven)

An "advanced options" tick in the in-game settings and the browser page hides 25 detail fields (and in game the raw hud/loadout lines) until ticked; the tick is remembered, never written to a config. One contract-only round (header names the keys; page test made real), merged without re-review and without art critic (D37).

MERGED `43c729a`, 303 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "Advanced options tick"
- ISSUES: touched: new "Advanced-options leftovers"
- PLAYTEST: touched: §GL steps 999-1000
- KEYS: unchanged: no binding
- MAP: unchanged: no header added or moved
- graphs: unchanged: no new edge
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

### Stride fix-forward (D31, no plan file)

A suit on a walkable structure top now strides as on terrain, and the stride's cadence never exceeds the untapered stride's, so a fast look-up no longer makes the legs flutter. Reviewer confirmed it takes effect in play (physics sets `grounded` with `structure_supported`); one contract-only round fixed a wrong direction in the Doxygen (D39); the A/D probe was not re-run (D38).

MERGED `3ba1e3e`, 303 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "Feet step, bodies lean onto faces"
- ISSUES: touched: "Stride-and-surface-lean leftovers" (a) and (b) closed
- PLAYTEST: touched: §GG steps 982-983 updated
- KEYS: unchanged: no binding
- MAP: unchanged: `walksOnFoot` and `untaperedHalfStep` live in the existing `animation:body_motion_drive`
- graphs: unchanged: no new edge
- plan file: unchanged: none (ISSUES-driven)
- worktree and branch: removed
- journals: unchanged: none written

### PLAN-ski-dish-and-disc-glow (from the developer's batch of seven)

The ski dish blends its shape and axis over ~50 ms instead of snapping; discs glow as a shaded plate with a halo ring and a dimmed trail. Two fix rounds; merged without re-review of round 2 (D40); shuriken face-on and the uncaptured omni-to-directional blend filed.

MERGED `0785930`, 303 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: ski dish bullet
- ISSUES: touched: new "Ski-dish-and-disc-glow leftovers"
- PLAYTEST: touched: §GM steps 1001-1002
- KEYS: unchanged: no binding
- MAP: unchanged: no header added
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

### PLAN-limb-hinge-roll

Arm and leg bones now roll with their elbow and knee hinge, the frame armour plates in deep-plates will ride on. One fix round: the plan's per-pose hinge sign flipped bent arms a half turn in real poses, so the sign is fixed from rest (D42); no art critic (D43).

MERGED `4a8ac19`, 303 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: "Limb bones roll with their hinge"
- ISSUES: touched: new "Limb-hinge-roll leftovers"
- PLAYTEST: unchanged: nothing to see
- KEYS: unchanged: no binding
- MAP: unchanged: `limbFrames` is a detail of the existing `animation:skeleton_frame`
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

### PLAN-deep-plates

The mesh suits wear the Deep's armour (plate bands, chevron chest, caps, neck rings, faceted helmet, spine pack, boots, recessed nozzles) and `mesh` is now the default. Two fix rounds driven by the art critic and the reviewer (undersuit through chevrons and neck, plate slivers, a per-frame nozzle search, then broad shin plates, chevron lips, the ridge); the next art round's items and the shoulder-thruster decision (O8) are filed.

MERGED `a8c4ae0`, 304 tests + smoke green on main, dependency and unused-deps checks clean.

- STATUS: touched: suit body model paragraph (mesh default, the armour)
- ISSUES: touched: new "Deep-plates leftovers"
- PLAYTEST: touched: §GO steps 1008-1015
- KEYS: unchanged: no binding
- MAP: touched: modelling (`suit/armor.hpp`), render `:suit_mesh` builders and the new edge
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

## Points of attention

- Subagents follow the orchestrator's worktree: switching the session with EnterWorktree while a tester runs in another worktree takes that tester's write access away (the palette tester's first follow-up did nothing). With two plans in flight, run one tester or reviewer at a time, or stay out of `EnterWorktree` while another worktree's agent writes; the orchestrator's own git on main also fails while it stands in a worktree.
- Three High-pair plans in a row stopped on their own fallback (steep-aim, human-proportions) or on an unlisted rule (human-hands): relation tests written by earlier plans (reach, inner reach, clearance) bind later plans' numbers. A planner pass that lists every relation test a plan's values must satisfy, and their current margins, would have predicted all three stops.
- A coder that stops without a single commit loses its worktree when it ends (auto-cleanup of unchanged worktrees), gitignored `.handover` journals and probes included: the body-motion stop's worktree and probes were gone when the decisions came back, and a fresh coder had to start from the ISSUES entry. Stop reports must carry every number (this one did), and coder briefs now say to commit early; the ORCHESTRATION note "worktree kept for the decision" is only true once the branch has a commit.
- Spawning a coder while the orchestrator stands in another worktree branches the new worktree from that worktree's HEAD, not from main (the mortar coder started on a death-debris commit and re-branched by itself). Spawn coders only from main.
- For one Doxygen round three coders were live (stride, mesh pipeline, mortar), one over the limit of two; resuming a finished coder for a text round counts.
- Testers cannot write `scripts/unused_deps_allow.txt`, and every new smoke through `stepWorld` needs a link-only `:sim` line there: three times this run a finished branch went back to the coder for one line. Either the tester's path guard allows that file, or coder briefs pre-authorise the coder to add it for the tester's targets (done from body-motion on).
- Thin margins accumulate: after human-proportions three rules hold by 1-6 mm; later body plans should get the margin table in their brief.
- Resuming an agent with SendMessage gives it the orchestrator's current working directory: a tester resumed from main had every Bash call refused by the worktree guard, and one resumed while the orchestrator stood in its worktree worked. Resume testers and reviewers from inside their worktree; the "cd to the repo root before SendMessage" rule is right for coders (their isolation is pinned) and wrong for testers.
- The scene viewer is the slowest part of the loop and also the source of wrong judgements: shots fired during a weapon switch, a suit off the 16 m floor, shot times off the 10 ms tick silently dropped, `--distance` clamped, `--camera side` a rear three-quarter. Coders write scene scripts blind (no display in their sandbox); the orchestrator should look at one frame of every new script before the critic sees it, and the viewer should reject off-tick shot times and report clamped distances.
- Decisions taken by the orchestrator on wording later proved wrong twice (D24 -> D26, D25 -> D31): a decision that names a state flag (`structure_supported`) should be checked against that flag's other meanings before it goes into a brief.
- Plans that encode a sign or orientation rule (limb-hinge-roll's per-pose flip) should be probed over real poses before they are planned; the reviewer found the flip by algebra, the coder's probe confirmed 51 real crossings.
- `.git/config.lock` is a character device bound in from `/dev/null` (the sandbox's write guard), not a stale lock: every `git branch -d` prints a harmless "could not lock config file" warning.

## Outcome

All 14 body-series plans plus the developer's batch of seven and the palette cleanup are merged: animation-split, skeleton-joint-tree, human-proportions, move-projectile-palette-narrow-overcharge, human-hands, steep-aim-standoff, robot-grippers, movable-rig, body-motion, death-debris, mortar-arming, suit-mesh-pipeline, stride-and-surface-lean (+ fix-forward D31), marker-turret-fixes, config-panel-fixes, fov-sensitivity-and-spawn-key, suit-shading, advanced-options, ski-dish-and-disc-glow, config-default-guard, limb-hinge-roll, deep-plates. Main at the end: 304 tests + smoke green. Open for the developer: O5-O8. Playtest: PLAYTEST §GC-§GO (steps 959-1015). No ready plan is left; PLAN-deep-heavy-shell stays a draft.
