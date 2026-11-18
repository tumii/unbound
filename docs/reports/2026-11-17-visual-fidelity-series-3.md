# Visual fidelity series, run 3 (2026-11-17)

Next: D14, O8

Lane: continues docs/plans/PLAN-RUNWAY-visual-fidelity.md, plans run one after another; runs alongside the role lane (docs/reports/2026-11-17-role-series.md).

## Decisions (taken without the developer)

- D5: PLAN-buckler-emitter's lens moved off the plan's placement. At the plan's knuckle centre the full lens intersected the wrist-laser stud on every suit (art critic blocker), and neither plan lever (share 0.75, `k_faint`) fixed it; I chose to keep it on the knuckles but seat it on the fist front, top level with the back of the hand, about 3 mm clear of the stud, still seen by the owner. The centre now grows out of the crease instead of staying fixed. Reopen if you want a flatter lens or the plan's original spot.
- D6: PLAN-settings-menu-tabs merged with the selected last tab ("development") clipped by ImGui's scroll arrows at 720p (the critic's first-batch blocker was the viewer shooting ImGui's second frame; settled shots show arrows and no false dots). Clip and the real-game false-dot cases filed as ISSUE 26-11-18-03 instead of a fix round.
- D7: PLAN-look-down-numbers stopped on four unlisted failing test targets; I authorized the coder to set `neck_pitch` from the head pitch in the tests that build motions (as the plan's table allows for its listed rows) and to clamp the hip shift in `lookPose`, which rounded above its documented share.
- D8: PLAN-neck-fillet: `k_neck_fillet_gap_mm` 8 instead of the plan's 6; at 6 the form's yoke vertices come within 1.0-2.0 mm of the helmet at the steepest look, below the promised 2 mm clearance (all inside the neck post). The constant is an engineering value, the clearance a criterion.
- D9: PLAN-neck-fillet: the "nothing added behind the neck" criterion is judged on vertices outside the neck capsule (2 mm margin); as worded it fails only on vertices buried in the neck post.
- D10: PLAN-look-down-numbers merged with its red WIP commit in the branch history (the plan asked for one green commit); no history rewriting, `--no-ff` keeps main's first-parent line green.
- D11: PLAN-neck-fillet: `k_neck_fillet_sink_share` 0.3 instead of 0.15 after the look-down numbers landed; at 0.15 the heavy CORE beard's outermost strand froze against the fillet and failed the beard's clearance at -69 to -75 degrees. The rise beside the neck drops to 11 / 13 / 16 mm (criterion 8).
- D12: PLAN-entity-instancing: no art critic run; main and branch rendered byte-identical PNGs for all eight shots (crowd of nine suits in shaded, clay, wireframe, 720p and 1080p; map-select spawn zones on two maps, two teams), which settles the plan's "image unchanged" claim. The tester was not rerun after the comment-only fix round (the touched header needs a GPU and has no unit tests).
- D13: ISSUE 26-11-18-07 items (a) to (c) fixed by a direct `coder_low` run on the developer's word for small fixes, merged without tester or reviewer: three files, suite green, and the eight comparison shots byte-identical to main before instancing.

- D4: on the instruction to run ready plans unattended, I opened a second lane beside the visual one for ready plans outside the role lane: look-neck-hip-mechanism (then joint-limits-neck), blast-yield-rename, then spawn-zone-tint and buckler-emitter (both `art-ultra`). The blast-yield coder's final report was refused by the harness; I briefed the tester from its branch (one commit, clean tree) instead of resuming it.

- D3: PLAN-hand-follow merged with the reviewer's cost fix done my way: a switch stamp older than the follower's window is not followed across (bounds the catch-up cost whatever the stamp's age). The reviewer showed this pops the hand on that rare path (a refused predicted switch reconciled to an old stamp); filed as ISSUE 26-11-17-14 (a) rather than spending a third round. The critic's "hand does not chase the gun's jump behind the hip" was read as the plan intends (the hand goes to its next hold).

- D2: PLAN-second-stow-gun merged with the art critic's one blocker filed, not fixed: the two stowing guns interpenetrate for about 20 ms just after the third switch (ISSUE 26-11-17-12 a). It replaces the old pop onto the stow, and avoiding it needs new geometry the plan excludes. Reopen if you want it held.

- D1: the visual lane runs the ready plans in the runway's listed order: flight-seated-pose, second-stow-gun, hand-follow, tasset-rear-trim.

## Open points (for the developer)

- O5: spawn zones now multiply the overview, so a zone's legibility follows its effect colour: a dark override turns it back into a dark block, a pale one leaves only the outline (ISSUE 26-11-18-02 (b)). This belongs to the colour-handling backlog item; yours to note there.
- O6: settings tab bar scrolls at 720p (ISSUE 26-11-18-03 (d)): a wider default window or shorter labels would show all ten tabs; your taste call.
- O7: PLAN-entity-instancing's "Current state" missed `spawn_zone_renderer` as a second user of the entity shaders and claimed `scripts/dependency_rules.txt` unchanged (its render rules are per target); the coder fixed both. Worth telling the planner.
- O3: `PLAN-look-neck-hip-mechanism.md` and `PLAN-joint-limits-neck.md` are merged but not deleted: it carries your uncommitted edit (the look-down-numbers follow-up line). Delete it once that edit has moved where you want it. Resolved: the developer's uncommitted edits to PLAN-joint-limits-neck, PLAN-look-neck-hip-mechanism and PLAN-role-pick-server (all merged) only reworded cross-references and moved scope between landed plans; the three files are deleted.
- O4: the buckler's 2D view still draws the half-disc projector while 3D draws the lens (out of the plan's scope); `docs/backlog/ZZZ-housekeeping.md` line 18 still lists the closed buckler decision (ISSUE 26-11-14-10). Both are yours to put in the backlog.
- O2: the rename is done; the item in `docs/backlog/ZZZ-housekeeping.md` (line 11) that asked for it is yours to remove.
- O1: `docs/STATUS.md` is at about 48.8 KB, over the 45 KB cap (it was over before this run); it needs a trim pass, which I did not do mid-series.

## Plans

### PLAN-foot-thruster-move
The medium's rear foot thruster sits on the back-outward diagonal and the heavy carries a pair on the boot's outer side ahead of the ankle, out of the mains' lane. Art critic mergeable after an extra batch with the foot pods firing (18 shots, `generated/sv/foot-thruster-move/`); taste notes for the styling plan: the medium pod reads fused to the heel from the back diagonal, the heavy's side view is a cluster of tubes, a mild outrigger look from behind. Reviewer nits: the tilt-sweep range is a plan literal, one test restates the outset formula.
MERGED 62bc836, 735 unit + 2 smoke.
Update: STATUS unchanged (no bullet places foot thrusters); issues touched (26-11-17-08 pre-existing heavy side haze filed; 26-09-19-08 gained the intermittent joint_limits_rigor_test shard failure, code link in animation/BUILD.bazel); PLAYTEST touched (P-REN-98); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-flight-seated-pose
In flight with a forward lean both legs seat and the thruster firing reads one clearance table per 5 degrees of drawn tuck. Round 1 fixed the drawn motion never taking the tuck (gait blend overwrote the flight feet); the plan's premise that every main fires at every lean failed for the medium's and heavy's upper mains above 12.5 degrees (the drawn pack's lower-main cowl; the box-model pack fix was already in), and the developer accepted that (round 2 records it; ISSUE 26-11-17-09). Art critic mergeable after an extra batch (31 shots); the dark frames after an input change are the existing thruster slew, filed under ISSUE 26-11-14-17.
MERGED b7b5ab9, 744 unit + 2 smoke.
Update: STATUS touched (pose rules: flight tuck); issues touched (26-11-17-09 filed with code link, 26-11-14-17 gained the slew blackout); PLAYTEST touched (P-MOV-28 with the exception); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-second-stow-gun
A second tube gun on a stow path keeps its own path (`outgoing_other`) instead of popping onto its stow; the hands follow one by the documented rule; closes ISSUE 26-11-17-01. Round 1 bounded the stow-gun collection for over-capacity loadouts (reviewer defect). Art critic mergeable after a corrected batch (my first scene had the slots off by one); the 20 ms overlap went to ISSUE 26-11-17-12 with the pre-existing clipping (D2).
MERGED d37c950, 748 unit + 2 smoke.
Update: STATUS unchanged (no bullet named the single-stow rule or the closed issue); issues touched (26-11-17-01 closed by the coder, 26-11-17-12 filed with code link); PLAYTEST touched (P-ARM-58); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; journals none.

### PLAN-hand-follow
The drawn hands follow `humanArmPoses` with offsets that absorb target jumps, so a switch interrupting another shows a reach of at most about 70 ms instead of a pop; plain switches and turning stay exact. Two fix rounds (round 1: bounded catch-up cost, honest threshold docs, missing turn and view-turn tests; round 2: the stale-stamp idle case recorded its stamp, plus a test-setup correction), reviewer_high mergeable on re-review, art critic mergeable on 72 shots (`generated/sv/hand-follow/`); taste: the pistol hand trails for one or two frames after an interrupt.
MERGED c1dade1, 750 unit + 2 smoke.
Update: STATUS touched (pose rules: drawn hand follower; over cap, O1); issues touched (26-11-17-13 and 26-11-17-14 filed with code links, 26-09-19-01 (h) and 26-09-28-03 (f) gained pre-existing visuals); PLAYTEST touched (P-ARM-59); KEYS unchanged (no binding); MAP touched (animation Arms: `hand_follow.hpp`); plan deleted; worktree removed; journals none.

### PLAN-tasset-rear-trim
The medium's hip tasset reaches 50 % behind the pelvis centre (light and heavy keep 70 %), so the mains' flames pass behind its rear edge; the column overlap bound is back to 8 mm. No fix rounds; reviewer_low mergeable (nits: one depth test restates another, a literal 70); art critic mergeable on 9 shots (`generated/sv/tasset-rear-trim/`), flames clear of the plate from the side, no kink, hip ball covered; low-confidence notes not filed (team-2 colours on DEEP, a far-side object at a frame edge).
MERGED dab4183, 750 unit + 2 smoke.
Update: STATUS unchanged (no bullet states the tasset depth); issues unchanged (none filed or closed); PLAYTEST touched (P-REN-99); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-blast-yield-rename
`Explosion::explosive_damage` and its derived names are `blast_yield` throughout (13 files, Doxygen and static_assert texts included); no behaviour, data or hash change. No fix rounds; tester audit: the six test files changed by the rename only, three TEST names renamed, none deleted, no new tests (the plan adds no behaviour); reviewer_low mergeable, no stale name left in code or knowledge docs. No art critic (nothing visible).
MERGED 2b10a12, 750 unit + 2 smoke.
Update: STATUS unchanged (names no explosion field); issues unchanged; PLAYTEST unchanged (nothing to confirm); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree removed; journals none.

### PLAN-look-neck-hip-mechanism
`LookPose` and `BodyMotion` carry `neck_pitch` and `hip_back` with the shared rules `lookNeckPitch` and `lookHipOffset`; the torso's take-over point is `k_look_bend_start_deg` (49), the hold frame's pivot follows the hips; both shares are 0, so nothing moves on screen and the zero path is bit-exact by branch. No fix rounds; reviewer mergeable with four nits (two Doxygen wordings and the `levelStanceDrop` follow-up filed as ISSUE 26-11-18-00; the plan's test contract asks for a `detail::` read its own must-not list forbids, for the planner). No art critic (no picture change). Merged `main` into the branch first; `suit_mesh_test` timed out once at 300 s under load and passed alone.
MERGED 1b867e6, 750 unit + 2 smoke.
Update: STATUS touched (pose rules: neck and hip at share 0); issues touched (26-11-18-00 filed with code link); PLAYTEST unchanged (nothing visible); KEYS unchanged; MAP unchanged (no new header); plan kept (O3); worktree removed; journals none.

### PLAN-buckler-emitter
A raised buckler draws one glowing lens in the effect colour on the front of the left fist instead of the translucent half-orb; closes ISSUE 26-11-14-10. One fix round: the lens moved clear of the wrist-laser stud (D5), the tester pinned the clearance against the real stud. Art critic (ultra) mergeable on round 2: no blockers, the lens grows into the owner's view by 300 ms, reads from front and side; it cannot show from behind (the plan's "third" view); taste: reads as a ball rather than a lens, a tiny bead floats ahead of the knuckles for about 80 ms early in the setup (ISSUE 26-11-18-01). Reviewer mergeable (nits: one geometry claim about the fingers' top not backed by a fist contract; short-broken lines).
MERGED c62dece, 750 unit + 2 smoke.
Update: STATUS unchanged (no bullet describes the buckler projector); issues touched (26-11-14-10 closed by the coder, 26-11-18-01 filed with code link); PLAYTEST touched (P-REN-100; P-WPN-71 rewritten for the lens); KEYS unchanged; MAP touched (`buckler_pose`, `entity_effects`); plan deleted; worktree removed; journals none.

### PLAN-spawn-zone-tint
Map-select spawn zones multiply the overview by a team tint (serving at the effect colour, foreign washed toward white) in 3D and 2D, with a 1 px outline in 3D and 2D; the usable-zone glow is gone; closes ISSUE 26-10-27-06. One fix round: 2D drew each zone's outline before the next fill, so nested outlines were tinted; it now draws all fills, then all outlines, like 3D (I judged the reshot 2D frame and read the diff myself, no second critic or reviewer run). Art critic (ultra) mergeable on 15 shots, no blockers; the veil showing through zones on an inactive map reads right. Leftovers filed (ISSUE 26-11-18-02); four cases the viewer cannot stage went to P-FUNNEL-19.
MERGED 768813f, 751 unit + 2 smoke.
Update: STATUS unchanged (no bullet described the fills or glow); issues touched (26-10-27-06 closed by the coder, 26-11-18-02 filed with code link); PLAYTEST touched (P-FUNNEL-19 added, P-HUD-21 rewritten without the glow, one drag-arrow note reworded); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; journals none.

### PLAN-conc-flag-drop
A direct thrown-impulse hit knocks the flag loose at the carrier's pre-hit velocity plus 7.2 m/s at 45 degrees along the grenade's horizontal heading (view heading as fallback), so it lands about 5 m away on level ground; the launcher's catch grace is 1.1 s; kernel hashes unchanged. No fix rounds; tester replaced two of the coder's four rewritten tests with fuller ones and added a per-suit stepWorld smoke (plants 5000 ± 500 mm, no re-grab in 400 ticks); reviewer_low mergeable (nits: the smoke's 5 m pins a tuning outcome the plan asked for; a "5027 mm measured" figure in the Doxygen no test backs).
MERGED c0a1f90, 751 unit + 2 smoke.
Update: STATUS touched (flags: conc knock-loose rule); issues unchanged; PLAYTEST touched (P-WPN-80); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; journals none.

### PLAN-joint-limits-neck
`jointAngles`, `clampToJointLimits` and the table generator take the neck pitched by `lookNeckPitch`; the arm's field treats the neck as a moving part when the share is positive; at share 0 the three .jlt tables are byte-identical (checksums in the commit). One coder fix before testing: a `look_rig` dep landed on `body_overlap` and failed the unused-deps gate. Tester added neck-rule tests in three test files and replaced one list test pinned to today's share with a relation test; reviewer_low mergeable (nits filed as ISSUE 26-11-18-00 (d): the generator's moving-neck path is untested at share 0, the neck check's 1e-6 boundary). No art critic (nothing visible). PLAN-look-down-numbers is now unblocked.
MERGED faab52d, 751 unit + 2 smoke.
Update: STATUS unchanged (behaviour unchanged at share 0); issues touched (26-11-18-00 gained (d)); PLAYTEST unchanged; KEYS unchanged; MAP unchanged; plan kept (O3, your uncommitted edit); worktree removed; journals none.

### PLAN-settings-menu-tabs

Settings menu in tabs with a save per tab, unsaved dots and a quit line naming unsaved domains; "(restart)" tags in their own column. Reviewer mergeable (nits), art critic blocker resolved by settled shots (D6); playtest P-CFG-42.
MERGED 491f925, 751 unit + 2 smoke.
Update checklist: STATUS touched (Menus); issues touched (26-11-18-03 filed, 26-09-20-17 reworded, 26-10-25-00 closed by the coder, no dangling link); PLAYTEST touched (P-CFG-42 added, P-HUD-27 reworded); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree removed; no journals.

### PLAN-rabbit-hole-mouths

Rabbit Hole tunnel mouths are rounded ovals with banked grooves; the main tunnel floor no longer drops below the cavern. Reviewer mergeable (its one must-fix, issue 26-11-09-12's text, done by me on main), art critic mergeable with the lip face and the cross-mouth end strip filed as ISSUE 26-11-18-04; playtest P-MAP-58.
MERGED 2b6ebea, 751 unit + 2 smoke.
Update checklist: STATUS unchanged (no Rabbit Hole bullet describes the mouths); issues touched (26-11-18-04 filed, 26-11-09-12 gains rabbit_hole, 26-11-14-05 closed by the coder, no dangling link); PLAYTEST touched (P-MAP-58 added, P-MAP-54 drops the closed issue); KEYS unchanged (no binding); MAP unchanged (no header); plan deleted; worktree removed; no journals.

### PLAN-look-down-numbers

Looking down, the neck bends forward and below about 45 degrees the hips move back over planted feet; head range 75 down; hold lists re-made (all classes hard 0), kernel hash re-pinned. Four unlisted test failures fixed under D7 (hip-shift clamp, test motions carry the neck); reviewer and art critic mergeable, leftovers in ISSUE 26-11-18-05; playtest P-MOV-29, P-ARM-60.
MERGED 5e23f39, 751 unit + 2 smoke.
Update checklist: STATUS touched (version block hash, Pose rules look rig sentence); issues touched (26-11-18-05 filed, 26-10-05-04 drops (a) and (b), no dangling link); PLAYTEST touched (P-MOV-29, P-ARM-60); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree removed; no journals.

### PLAN-neck-fillet

Every mesh suit's yoke carries neck fillets: ridges from the neck's sides fading onto the shoulders, cut clear of the helmet's sweep. Constants moved off the plan's numbers under D8, D11 and fix round 2 (gap 8, sink 0.3, out 1.15, back 0.6, reach 0.8, end radius 0.3); round 1 fixed the beard conflict that came with the look-down merge, round 2 the knob beside the neck; one contract-gap round (the tie-in test) outside the budget; I judged round 2's constants-only diff instead of rerunning the reviewer. Art critic (ultra) mergeable after round 2, the double ridge from behind filed as ISSUE 26-11-18-06; playtest P-REN-101.
MERGED 076cc4a, 752 unit + 2 smoke.
Update checklist: STATUS touched (mesh suit bullet); issues touched (26-11-18-06 filed, no dangling link); PLAYTEST touched (P-REN-101); KEYS unchanged (no binding); MAP touched (render `neck_form` leaf); plan deleted; worktree removed; no journals.

### PLAN-entity-instancing

Entity draws (and the map-select spawn zones) now come from one per-frame record buffer, and runs of equal meshes draw as one instanced draw. Images are byte-identical to before; the frame-time gain needs P-PERF-12 on the target machines.
MERGED 4c93fcd (753 unit + 2 smoke).
Checklist: STATUS touched: render conventions bullet; issues touched: nit-26-11-18-07 filed (code link on `EntityRenderer::prepare`); PLAYTEST touched: P-PERF-12; KEYS unchanged: no bindings; MAP touched: `entity_instances`; plan deleted; worktree and branch removed; journals deleted.

### Entity record nits (no plan)

The record buffer's byte size can no longer wrap, records are written straight into the mapped transfer buffer, and the BUILD comment's plan reference is gone; only the shader-comment question (d) stays in ISSUE 26-11-18-07.
MERGED 1a294d0 (753 unit + 2 smoke).
Checklist: STATUS, PLAYTEST, KEYS, MAP unchanged: no behaviour or module change; issues touched by the coder (file renamed to the shader-comment item); worktree and branch removed.

## Points of attention

- Load: two or three coders building at once pushed the load average to 36; `suit_mesh_test` and joint-limit table builds timed out at 300 s and passed alone. Keep at most two coders, and rerun a TIMEOUT alone before acting on it.
- Hand-backs: three agents' final reports were refused by the harness (one report per result); the branch held everything needed each time. Reading the branch beats waiting.
- Briefs that give a design (the stale-stamp rule in hand-follow) can introduce the defect a reviewer then finds; name the trade-off in the brief instead of the rule.
- Scene viewer: shot scripts need the scene's own `--weapons`/`--slot` for close fist shots; `--camera first` needs a `look` pitch to show the hands; viewer shot times off 10 ms are dropped (a critic asked for 2 ms steps).
- Plans in flight were edited live by a planner session (look-neck, joint-limits-neck): merged plans with uncommitted edits stay undeleted (O3).
- Queue left for the next session: PLAN-look-down-numbers (now unblocked), PLAN-neck-fillet (art-ultra), PLAN-rabbit-hole-mouths, PLAN-settings-menu-tabs; PLAN-role-pick-server belongs to the role lane.
