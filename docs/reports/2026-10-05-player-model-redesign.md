# Run log 2026-10-05: player-model redesign

Next: D51, O31

Developer rule (2026-10-11 morning): the short-arm heavy search then running is the last run over ~10 minutes started without the developer's approval. Any longer search or sweep is proposed (what, why, expected duration) and waits.
Developer rule (same morning): after PLAN-armor-refit the run ends. No small issue fixes; the log is closed and the next work starts as a new run with its own log.

Source: `docs/backlog/remodelling-prompt.md` (five steps). The developer refines each step with the planner, one step at a time, and the planner is reset between steps. The orchestrator holds the big picture, hands each step to the planner, and runs the resulting plans one subagent at a time.
Steps handed to the planner:
- Step 1 → PLAN-mannequin-skeleton, PLAN-joint-limits
- Step 2 → PLAN-thruster-orbs, PLAN-thruster-layout
- Step 3 → PLAN-utility-arm-layout, PLAN-arm-weapon-ready
- Step 4 → PLAN-anatomy-mesh, PLAN-utility-arm-mesh, PLAN-pack-mounts, PLAN-armor-refit
- Step 5 → handed over 2026-10-05; drafts PLAN-joint-limits-roll (fixes O5), PLAN-held-arm-reach, PLAN-arm-actions, PLAN-carrier-pairs, PLAN-link-mesh, PLAN-sidearm-snap, PLAN-weapon-handover

Developer rule (2026-10-05): 3D scenes without HUD are shot and judged at 720p only; 1080p is for HUD only (STATUS "Scene viewer").

## Decisions (D)

- D1 (PLAN-mannequin-skeleton): the mesh cost is must-fix in round 1, beyond the plan's literal `k_mannequin_cell_mm = 4.0`. The 4 mm cell gave 0.77M / 1.32M / 2.15M triangles per suit and about 1 s to build the heavy. Round 1 replaces it with reviewer_high's curvature-based per-part cell (`mannequinCellMm`), a documented budget of about 60k triangles per suit, and the stand-in vertex cap restored.
- D2 (PLAN-mannequin-skeleton, reviewer G1): the heavy's first-person windup frame (hand at 0.567 against the frame's 0.5625) is accepted as a family (b) demotion, not stop condition 2. It is 0.4 % over the edge, and step 3 re-derives the arm.
- D3 (PLAN-mannequin-skeleton): the art critic runs after round 1, so it judges the meshes at the resolution that lands.
- D4 (PLAN-mannequin-skeleton, art critic): in mesh mode the eye orbs float in front of the core helmet. Accepted under the plan's D4 (mesh-mode artifacts) and handed to step 4. Round 2 fixes the joint-ball blocker, the eye-orb hue and the scripts' `--suit-model body`.
- D5 (PLAN-mannequin-skeleton): the orchestrator session crashed (machine hang) after round 2's coder and tester commits (50421e5, 3b0cadb). The new session started a fresh reviewer and art critic on round 2 and reshot all six scenes into `/tmp/unbound_sv/mannequin-skeleton/r2/`. The earlier findings text, the tester's lists and the coder's Demoted/tuning-knob notes were lost; they are rebuilt from the commit bodies and the HEAD test logs at write-back (reviewer F2).
- D6 (PLAN-mannequin-skeleton): the round 2 re-review ran on the plain `reviewer` although the plan is a High pair; round 3 was re-reviewed by `reviewer_high` over the whole branch. Clearance consumers keep the full-inflation envelope (`envelopePart`), so the developer's per-part inflation changes only the picture and not the sim. The reviewer_high guideline finding (stale reach figures in `weapon_pose.hpp`'s Doxygen) and the art critic's should-fix items (side-view joint patches, jagged band edges) were filed rather than sent to a fourth round.
- D7 (PLAN-joint-limits): accepted the coder's uniform-children merge in the table (a split whose 16 children end as leaves of one state is stored as one leaf). It changes no `limbAllowed` answer and keeps `k_max_depth` at 2; without it the light came out at 32.0M arm / 13.4M leg nodes, 8x over A2's budget.
- D8 (PLAN-joint-limits): the rigor test is split. The smoke, A1, A5, A6 and A7 move to a medium target; A4 stays alone in the large target, so a kernel change no longer reruns the ~3,900 s CPU A4 shards. A4 keeps the plan's full sample size.
- D9 (PLAN-joint-limits, reviewer_high finding 2): the plan's roll reference drifts with hip/shoulder flexion and rejects ordinary bent-knee and bent-elbow poses (skiing all_ok exactly 0.5). The no-clip guarantee is unaffected and nothing uses the tables yet (J4), so this does not block the merge. It is filed as O5, and the planner is told so for step 5.
- D10 (PLAN-thruster-orbs): accepted the coder's `waist_back = inflation / 2` instead of the plan's full inflation. Since mannequin round 3 the drawn torso is half inflated; with the literal formula the pack would float 10/20/30 mm behind the drawn abdomen, against P6.
- D11 (PLAN-thruster-orbs): after the developer chose "spawn at the hand" (O6 revised), the restated invariant (clear of the own capsule before the owner grace) did not hold for steep downward throws on any suit; it also fails on main. The orchestrator bounded the promise to pitch >= -60 deg, at the last graced tick (reviewer N1), and filed the steeper cases as pre-existing (ISSUES "Thruster-orbs leftovers" (d), PLAYTEST 1139).
- D12 (PLAN-thruster-orbs): the art critic's layout and stow findings (buried medium upper mains, a weak back-up jet, an upward ankle flame, the shoulder flame along the gun) and reviewer F1 (cell ties) go to PLAN-thruster-layout and step 3, not to a fix round here. The two kernel-hash commits stay (no history rewrite).
- D13 (PLAN-thruster-layout): the clearance-cell tie defect (reviewer F1 on thruster-orbs) is fixed as step 0 of this plan, before the layout search. It is a lookup correctness fix, not a fire-rule change, and L4's lean coverage depends on it.
- D14 (PLAN-thruster-layout): the art critic's should-fix is that the heavy hip orbs float behind the waist in profile, caused by the developer's hand edit. It is not sent back. PLAN-pack-mounts (step 4) adds struts from the pack to the shoulder and waist pods, which bridge it. Filed as ISSUES "Thruster-layout leftovers" (a), with PLAYTEST 1140.
- D15 (run mode): from here on the developer asked for unattended mode (2026-10-05). The orchestrator decides plan stop conditions and third rounds itself and logs each as D, with an O when the developer should review the call. Plans still run one at a time (developer, usage).
- D16 (PLAN-utility-arm-layout, stops 1 and 2): firing violations remained on every suit (light 160, medium 195, heavy 100; arm into head/neck/yoke at steep pitches; A6 continuity off on light 13.5 and medium 12.4 deg). The heavy has no clean hang (4 large guns graze the left hip orb that the developer moved back, O7). The orchestrator ordered one bounded retry with engineering parameters only (firing window 200 -> 400 mm, hang scan over all candidates instead of the 2000 cap; `l` stays in [150, 450], orbs untouched). After it, the plan's stop-1 procedure applies (paste, A3 measured per failing suit), with no further stop. The coder's deviations are accepted: left-flank return keys on the old anchor (`derivedHandBack`), the `k_arm_body` root-region exclusion within 2r of the root, the medium pair at k_hip_up measured, and the holder invariant logged past the right hip.
- D17 (PLAN-utility-arm-layout): after D16's retry the rows were pasted on violation count (light 160 -> 129, medium 195 -> 164, heavy 100 -> 72; heavy hang 4 -> 0), although A6 drawn continuity regressed at pitch -88..-87 (light 13.5 -> 20.1, medium 12.4 -> 14.4 deg). A6 is measured on light/medium and asserted on the heavy (9.88).
- D18 (PLAN-utility-arm-layout, reviewer_high M2): the search anchored on the table it writes, so it had no fixed point. Fix round 1 freezes the anchors to the developer-approved rows from main and pastes the tool's output exactly (a third hash change), with reproducibility over counts. The plan merges with A3 (clip-free firing at every pitch) measured on every suit, per its stop-1 procedure, because steps 3b-5 build on it. This is O10 for the developer.
- D19 (PLAN-arm-weapon-ready, stop 1): the best ready via left 225 / 188 / 298 violations. The coder traced the interior head and yoke hits to the plan's elbow-hint rule (`slerpUnit(h0, h1, s, Q.right)` pushes the light's elbow into the back of the head mid-draw), which no via can fix. The orchestrator amended the rule to a searched mid-path hint (h0 -> via_hint -> h1) for one bounded attempt, accepted `via_level.up` in [0, 3000] mm (the plan's own starts need it), and kept the stop-1 procedure for what remains.
- D20 (PLAN-arm-weapon-ready, reviewer_high M1 and art critic): the plan's turn rule took theta = atan2 on the wrong branch at steep downward aims, because the held gun leans 1.6-2 deg backward. The gun pitched backward and could snap ~356 deg across about -88. The orchestrator amended it so theta stays in (-90, 270], i.e. forward over the top. The coder also applies the remainder in the hang frame: the merged firing pose rolls ~130 deg about the barrel near -89, and the old code turned that roll into a sideways swing. Re-searched: A3 169/187/232 -> 122/176/215.
- D21 (PLAN-arm-weapon-ready): the medium's railgun passes through the helmet crown mid-draw at -89 (gun_body 1 -> 22 after D20). It is accepted as part of the measured A3 shortfall rather than spending a second fix round on a re-search that cannot guarantee it, and listed for the developer with O10.
- D22 (PLAN-anatomy-mesh, stop 3): the documented undersuit cell rule (smallest cell over host and muscles) measured 298k / 388k / 505k triangles against the 60k budget, because the elongated muscle ellipsoids clamp to the 4 mm minimum. The orchestrator chose the host-only rule (`mannequinCellMm(anatomyHost(part))`, 43.9k / 45.5k / 44.4k), kept the D1 budget, and accepted coarser muscle relief for the art round to judge. The render_sim envelope check measures the undersuit against the drawn part, which the plan allows, and the armour against core + reach. The coder's muscle retuning (biceps/triceps/latissimus, because the rest upper arm is not vertical) and rounding order are accepted.
- D23 (PLAN-anatomy-mesh, round 1): accepted the coder's dark (undersuit-tone) helmet shell, so that the plates read within the 0.5 mm envelope. Reversed by D24.
- D24 (PLAN-anatomy-mesh, round 2): the art critic found that the dark shell made the helmet a black ball from the side, broke the primary-colour rule and ignored colour overrides. The shell is back to team colour (`k_primary`) and every plate is in the secondary tone (`k_helmet_plate_tone`). The critic then rated it mergeable. The render_sim envelope exception (A12) and the coder's muscle and helmet-constant moves are recorded in ISSUES "Anatomy-mesh leftovers" (c).
- D25 (PLAN-pack-mounts, stops 1 and 4 at step 2): no mount pair on any suit fits a pan of 30 deg or more. The plan's Q3 (firing directions keep a cone around the mount axis free) does not hold on the step-2 fields, and even bare stems and yokes are hit. The medium and heavy ankle bosses are longer than 2r (82.4 vs 80; 101.4 vs 90, no knob fixes it). Every way out is a redesign, so the orchestrator parked the plan as blocked with its WIP branch kept, held PLAN-armor-refit (it depends on pack-mounts), and continued with step 5 (PLAN-joint-limits-roll onward), which depends on neither.
- D26 (step 5 order): PLAN-held-arm-reach's status assumes PLAN-pack-mounts and PLAN-armor-refit merged, but neither is referenced in any step 5 plan's content (grep), and held-arm reach works on the drawn/core body, not on armour meshes. The orchestrator runs step 5 on the current main; the coder stops if it finds a real dependency.
- D27 (2026-10-06, developer back): the orchestrator stopped PLAN-held-arm-reach (two steps committed on branch worktree-agent-aafe7bf045ed5da98, kept), because the developer is revisiting the pod layout and arm length it builds on.
- D28 (2026-10-06, developer decisions; re-plan order): (1) a body-proportions pass (trunks, V-taper, pear-shaped heavy, waist ring); (2) a look-pitch animation: head, then body (bend down below ~-60 deg) follow the view pitch as far as human motion allows, and beyond that the viewpoint moves with pitch. The first-person view must not see through the body (ISSUES defect); firing positions follow; (3) re-plan step 2b + pack-mounts: a compact pod layout (hard compactness limit), flames clear only along the 26 jet directions, struts allowed in non-jet directions (O13 answered); (4) re-plan step 3: the arm base higher (directly behind the neck, visible at or above the shoulders; the first segment tilts back to reach over the stows), then the shortest arm under clip-free firing within a pitch band (O10 answered). Each segment goes to the planner in this order; PLAN-armor-refit and step 5 wait.
- D29 (PLAN-body-proportions, stop 4): the heavy utility arm passes 0.30 mm into the widened right upper arm (part 20). This is downstream arm-layout clearance, re-planned in segment 4, so it is added to that test's demoted set. The plan-family demotions (pelvis armour reach, the step_world pelvis, the heavy hip jet into the abdomen, the carrier hand-back reach) proceed as the plan allows.
- D30 (2026-10-06, developer): run order PLAN-look-pitch -> PLAN-compact-pods -> PLAN-body-flow -> PLAN-high-base-short-arm, so body-flow runs before the arm plan. Then the refreshed PLAN-armor-refit and the step 5 refresh.
- D33 (2026-10-06, developer): PLAN-armor-refit re-planned and approved (39e37df, High pair); it runs after PLAN-high-base-short-arm. Planning is paused: the step 5 plans (held-arm-reach, carrier-pairs, weapon-handover, arm-actions, sidearm-snap, link-mesh) are refreshed only once more has merged, to avoid re-iterating twice.
- D34 (2026-10-06): PLAN-compact-pods no longer stops on residual excess or on mount hits other than the shoulders' own strut and yoke (heavy shoulder gap 90.8 over the loosened 70 bound, heavy upper main 10.8 mm into the body, medium strut grazing the body, heavy outer-main connector and pan hits). The coder seeds the heavy from the feasible shoulder point first; whatever remains is pasted and measured as a demotion to PLAN-high-base-short-arm, which re-searches the layout anyway. Stops 3 (coverage) and 4 (kernel) stay.
- D35 (2026-10-06): PLAN-compact-pods review round 1. On the heavy the search raised main_upper (1575 to 1716) and main_upper_outer (1655 to 1765) above the pack top of 1720, reversing A11 (reviewer_high S2). Read as a breach of the developer's C6 ("let it move but never up in z"): no main twin may end above its main-row height, and the heavy is re-searched. The extra excess is measured and demoted under D34.
- D31 (PLAN-look-pitch): the left (steadying) arm also crosses the first-person view ray at steep downward looks (heavy up to 74 mm at -89; medium 29 mm; light at -90 only). The art critic found it pre-existing on main and worse with the eye forward. The orchestrator applied the developer's O18 rule ("arm in view: demote, fix later"): measured in promise H, for PLAN-held-arm-reach and segment 4.
- D32 (PLAN-look-pitch, reviewer_high F4): two demotions the coder made under O18's consequences are accepted.
  - The medium's full-windup utility-arm hand is 0.58 against the 0.5625 frame edge since the eye moved forward; D2 (heavy 0.567) is the precedent.
  - The left steadying hand lets go ten times as often: 254 / 1464 / 1364 pitches against 14 / 150 / 170.
  Both go to segment 4 and PLAN-held-arm-reach. Reported to the developer: under the O17 limits (neck 49, bend 25) the head follows the look only to -74; below it the eyes still swivel up to 15 deg (documented).
- D36 (PLAN-thruster-relocation): the Test contract's "every coordinate a multiple of 5 except the foot pods' right" does not hold for `up` (belt-height mains are `abdomen_joint_up - R`); the coder documents the true grid property on `derivedThrusterLayout` and the tester pins that.
- D37 (PLAN-body-flow): the plan text says it runs after PLAN-high-base-short-arm, but D30 (developer) orders body-flow first. The orchestrator follows D30; the coder applies the short-arm-dependent steps to the arm layout on main and stops if one cannot be done without short-arm.
- D38 (PLAN-body-flow, coder stop A): E3 (`waist_back` at the drawn back at `backpack_bottom_up`) is not kept. Since thruster-relocation, the pack bottoms hang low (the medium below the crotch), so E3 moves the pack 19-32 mm forward. That breaks the thruster-relocation jet criterion on the medium, buries the heavy pack top in the chest, and fails carriers, hang, idle tilt and head clearance. Option C is kept instead: today's formula `max(abdomen, pelvis half_forward) + inflation/2` on the new rows. The pack clause in `bodyHolds` is restated so it holds under C (the heavy misses the old +20 mm by 1 mm). The plan's E3 forward move is not delivered.
- D39 (PLAN-body-flow, coder stop B): E1 is kept, and the heavy `abdomen.top_half_right` is narrowed from 200 to 190 mm (inside P1). That clears the heavy rest upper arm by 27.6 mm, so A8 holds on every suit. The plan's thigh and shin fallback cannot reach the arm table. The kernel hash is re-pinned once on the final step-5 state (re-pins are allowed in this redesign).
- D40 (PLAN-body-flow, reviewer F3): the heavy utility arm now goes 6.12 mm into its own right upper arm on the throw path (was <= 0.5). On the new body this case is logged instead of asserted. The demotion is accepted rather than counted as a stop: the throw rule is outside this plan, and PLAN-high-base-short-arm re-does the arm next. Issue 26-10-06-04 (a) is updated with the new numbers.
- D41 (PLAN-body-flow, reviewer F4): the light-witness clause of the arm-root exemption test no longer exists on the new rows. The tester restores the "only" half with a hand-made layout instead of the plan's "asserted again exactly as merged".
- O26 (STATUS size): after the body write-back `docs/STATUS.md` is 45540 bytes, under 45 KiB (46080) but over 45000. Still open from the previous plan: does the cap mean KiB? If it means 45000, the orchestrator trims at the next write-back.
- D42 (PLAN-high-base-short-arm, coder stop 1): with the search exactly as specified, stage 1 never clears on any suit at any `l` (150-450): the highest admissible root touches the posed helmet when looking up, and 5-20 mm root steps leave the count flat. Two engineering amendments are adopted; neither changes a promise. (A) A root is admissible only while it stays r + 20 clear of the posed helmet and jaw at every pitch of the set. (B) Stage 1 adds 88 hint starts on a 30 deg grid.
- D43 (same stop): two ready-stage residuals become measured, not asserted, and are filed: the light impaler S / EX S pass through the helmet at -89 while readying (`k_gun_head`, outside the fire band), and the heavy impaler M/L/EX limbs open into the large arm while readying (side -1 `k_arm_gun`, the known issue 26-10-06-05 (c)). The search still takes the shortest `l` at which everything asserted is clean.
- D44 (same stop): the medium has no solution under the plan's rules. Firing needs `l` 450, and at 450 idle clause (c) (head centre) fails at look 60-65 for every tilt. G1 (root on the yoke) and G3 (shortest `l`) are kept; the medium's idle clause (c) at those pitches is measured instead of asserted. Filed as a Decide issue: the developer picks which rule gives (the idle shape, the clause (c) margin or the root region).
- O27 [WITHDRAWN]: D44 was superseded by D45 before landing; nothing to ratify.
- D45 (same plan, coder stop 1 again): D44 was sized on the first failing look only; the medium idle clause (c) actually fails at looks 10-89 for every tilt. Adopted A': a root is admissible only while it also stays `head_reach + r + 20` from the posed head centre at every look (idle clause (c)'s sphere applied to the root). The medium then has a clean solution at `l` 450 (firing, hang, idle, ready, hand, root all 0 asserted). D44's exemption and its Decide issue are dropped; no promise is relaxed for the medium.

- **D46** (short-arm): the A9 socket burial fails on the light (7.12 mm outside the pack) and the medium (12.45 mm); both are ~32 mm outside the yoke, roots on the yoke's back face just above the pack top. Kept asserted on the heavy, `[measured]` on light and medium; issue filed at write-back. A re-search with burial as a root constraint is long and needs the developer (O28).
- **D47** (short-arm): the full search reproduction (A2) is a `manual` target and was not run (est. light 45 min, medium 1 h, heavy 5-6 h); the in-suite light fixture at l 150 stays.

- **D48** (short-arm review): ratified three search deviations reviewer_high found: the heavy root start is sought from `right` 200 (main's real heavy root), not the plan's 215; stage 3 (idle) runs per collected hang, since the heavy's idle depends on its hang; the hang grid's arm-alone filter also drops `k_arm_head`. The light D43 exemption and the D46 socket gap get issue links at write-back.

- **D49** (short-arm contract round): three contract gaps are left after the free round and filed as one issue at write-back instead of a second round: `k_view` at −89 is tested on the light only (the steep-aim mount basis is not documented well enough to place a gun on the view ray from the header), A8's 200-point body-distance tie is untested, and `k_root` obstacle 2 (neck) has no hand-made break. The implementation matches the Doxygen on all three (reviewer_high read it).

- **D50** (armor-refit): coder_high hit stop condition 2 at step 3; the plan is set to blocked and the branch parked (steps 1-3 green), and steps 4-6 were not started although they do not depend on the mail, so the next run starts from one planner decision rather than a half-built armour. The run ends here, per the developer.

## Open points (O)

- O1 [ANSWERED 2026-10-06: accepted; standing rule: any firing position or trajectory FOLLOWS the redesign] (PLAN-mannequin-skeleton, reviewer G2): the kernel change is larger than the plan's "no other kernel change". Thrown items spawn from `derivedThrowOffset(derivedArmRoot)`, which reads the backpack landmarks and so moved 10 / 15 / 5 mm back and 18 / 15 / 25 mm down (light / medium / heavy). Implied by D2 of the plan; recorded here and in STATUS at write-back.
- O2 [ANSWERED 2026-10-06 with O12(b): a body-proportions pass comes NOW, before re-planning steps 2-3 (trunks, V-taper, pear-shaped heavy, waist ring); the elbow ring stays at +6 mm; keep the helmet as is for now. When the helmet is next touched, the eyes go back to the old V forms, and the heavy gets one extra eye out of line, forming a flat triangle with the lower two] (PLAN-mannequin-skeleton, art critic, taste): the helmet does not read as a helmet. From the side it is a near-sphere and the jaw disappears; from the front the jaw box reads as a snout. The heavy's neck is as wide as its head, the heavy's hands read as boxing gloves, the pelvis underside reads as trunks, and the medium's V-taper is faint. Pictures `/tmp/unbound_sv/mannequin-skeleton/r1/mannequin_b_heads/`. Developer's call: an art round now, or with step 4.
- O3 (PLAN-mannequin-skeleton): two rounds are spent and two must-fix items remain. Reviewer F1: light `thigh_radius.start` is 66 mm against a 15 % floor of 66.3. Art critic A3: the eye-orb cores still clip to white, because the shader adds the glow on top of the lit colour, so `k_faint` changed only the halo. Taste: the heavy arm reads as beads after the joint retune, and the heavy hip ball dominates the side view. Third round or accept: developer's call. Answered 2026-10-05: third round (coder_high). Head and feet keep the full inflation and every other part gets half. Joints may be smaller than the limbs, so only a hint of the colour shows. The deflation is for looks only. Done and merged.
- O4 (PLAN-joint-limits, stop condition 3): the rest pose is not `all_ok` on any suit. The core elbow ball is 3-6 mm from the abdomen or pelvis against a needed ~18-21 mm. Nearly straight legs sit on the 5 deg roll-rule threshold. The heavy hip ball touches the abdomen at the torso-pitch ends (0.01 mm). The driven head pitch reaches ~62 deg against a +-51 deg range. Answered 2026-10-05: abduct the rest upper arm ~4 deg with the elbow ball at the capsule end; a leg roll threshold of ~12 deg; heavy hip ball down to the capsule end plus a few mm; head pitch range +-63 deg. Sent back to the coder.
- O5 (PLAN-joint-limits): the roll reference must keep a lateral hinge at constant psi across flexion (for the leg, e.g. the lateral axis projected onto the plane perpendicular to u; the arm needs its own choice), and the bound term s_u/cos(theta_u_max/2) must be re-derived. This needs a planner/developer amendment before steps 3 and 5 adopt `limbAllowed` or the clamp for bent limbs. Closed 2026-10-06 by PLAN-joint-limits-roll (`31ec031`).
- O6 (PLAN-thruster-orbs, stop condition 1): P7's arm root on the pack's top rear edge put the heavy's horizontal throw spawn 6.13 mm inside its own capsule (sim invariant). The slim pack's rounding pushed light/medium over the 60k mannequin triangle budget (70.9k / 60.5k), and the mesh-mode pack shell renders inside out. Answered 2026-10-05: the throw spawn is pushed out of the own capsule along the aim (a generic rule, sim change); the pack gets a floor on its mesh cell (~8 mm), with the budget unchanged; the mesh-mode pack shell is demoted until step 4 (PLAN-pack-mounts). Revised the same day: the along-aim push put steep downward throws up to 1.7 m away below the feet, so the developer chose "spawn at the hand" (projectiles already pass through their owner for the grace); see D11.
- O7 (PLAN-thruster-layout, stop conditions 1 and 2): the searched heavy kept 2 strict violations (the lower outer main's flame into the hip orb at (-1,-1,-1)). The searched light fired no orb when hovering with the body pitched forward (the shoulder twin pulled in from 215 to 185 mm) and when thrusting backward pitched back (already dark on the first pass). Answered 2026-10-05: hand-edit the heavy hip twin to about (245, -490, 1375) (0 violations, logged under B1); the light shoulder twin back to right = 215 (22 mm outside the capsule accepted); the pitched-back light case stays measured.
- O9 (PLAN-utility-arm-layout): please confirm the `k_arm_body` root-region exclusion. The fixed arm root on the pack's top rear edge sits within the 35 mm segment radius of the drawn chest (24.0 / 27.1 / 30.0 mm) and of the medium's yoke (32.6 mm). Applied literally, every pose would violate and hide head and neck clips from the search. Samples within 2r of the root are ignored, mirroring the plan's claws-region rule. Also review the results of D16's retry when this plan lands.
- O10 [ANSWERED 2026-10-06, D28 (4)] (PLAN-utility-arm-layout): the plan's central goal A3 is met on no suit. The arm clips the head, neck and yoke at steep pitches, plus some gun-arm and unreached cases, with grouped lists on `armFiringViolations`. It was merged as measured (D18), so it needs a design decision: a wider l range than [150, 450] (light and medium sit near the cap), a different arm base, or accepting the clips at extreme pitches. Look first at `/tmp/unbound_sv/utility-arm-layout/extra/light_slot5/pitch80/front/1400.png` (the light's arm through its helmet) and `.../light_slot5/pitch-89` against `pitch-88` (the elbow snap). After re-anchoring (D18) the counts are 185 / 195 / 326, and A6 is measured on every suit.
- O11 (PLAN-arm-weapon-ready): (a) The light's hang touches stow 2 with zero margin (A4 allows that), so the first ready motion clips the stow; adding a margin would change PLAN-utility-arm-layout's reproducible rows. (b) The medium and heavy vias sit about 1 m behind the body; judge whether the ready reads as a loop. (c) Review D19's elbow-hint amendment.
- O12 (PLAN-anatomy-mesh): (a) the colour of the helmet crest and chin plates (secondary tone, outside the strict three-colour rule); (b) the taste list in ISSUES "Anatomy-mesh leftovers" (a): muscles legible only within ~3 m (D22), trunks, V-taper, pear-shaped heavy, waist ring, faint crest.
- O13 [ANSWERED 2026-10-06, D28 (3)] (PLAN-pack-mounts, blocked): per right pod, the nearest firing direction to the mount axis / the largest empty cap on the sphere (deg):
  - light: main 44.3 / 71.8, shoulder 15.6 / 31.3;
  - medium: main_lower 48.8 / 72.2, main_upper 33.3 / 49.2, shoulder 28.9 / 31.8, ankle 32.1 / 38.9;
  - heavy: main_lower 43.3 / 65.6, main_upper 28.5 / 50.2, lower_outer 12.4 / 35.1, upper_outer 28.0 / 36.2, shoulder 30.6 / 31.4, hip 19.3 / 31.4, ankle_outer 27.6 / 36.0, ankle_inner 51.0 / 71.2.
  A pan needs about beta + 37-41 deg. Options from the coder:
  - (a) mounts as obstacles of the firing rule (changes A3/B2/B3);
  - (b) clearance only for the 26 jet directions (saves the mains, not shoulders/hips);
  - (c) another anchor/axis rule (saves at most the lower mains);
  - (d) accept flames near the pans, or drop the pans and keep struts for the yoked orbs;
  - (e) move the shoulder/hip/ankle orbs (reopens step 2).
  Also: the chest base and sockets are hit in corner directions, and the plan asks for a render:mount_mesh <-> render:suit_mesh cycle. Pictures: /tmp/unbound_sv/pack-mounts/r1/free_cones/. Still open from earlier plans: the mesh-mode pack inside out and the heavy's floating hip orbs (D14). PLAN-armor-refit waits on this.
- O14 [ANSWERED 2026-10-06] (PLAN-body-proportions, stop 4): the narrower V-pelvis let the glute poke 15-16 mm out of the drawn pelvis on every suit. Developer: seat the pelvis muscles on the pelvis width at the muscle's own height (an anatomy rule change, no muscle numbers moved).
- O15 [ANSWERED 2026-10-06] (PLAN-body-proportions, stop 2): with the telescoping torso, the heavy's chest clips its pelvis by 4.4 mm at -89 (the pelvis rounding of 55 reaches into the shortened abdomen span). Developer: treat chest and pelvis as adjacent parts (partsAdjacent), not a rounding change.
- O16 [ANSWERED 2026-10-06] (PLAN-body-proportions, art): the medium V-taper and the heavy's pear shape are fixed. Still open: the pelvis reads as a high-cut leotard/thong; the abdomen shows as a band (a measured 4-6 mm groove remains above the abdomen seam); the heavy's legs read thin. The rectus abdominis and gluteus re-seated 18-42 mm higher on the telescoped boxes. Developer: merge, with these as one follow-up proportions pass judged after PLAN-look-pitch (which also lets the critic see the torso bend).
- O17 [ANSWERED 2026-10-06] (PLAN-look-pitch, stop 1). With the head following the look:
  - the light jaw sank into the yoke beyond ~50 deg head-on-chest pitch (7.2 mm at -89; medium 0.2);
  - the heavy abdomen touched the hip balls at the table's torso 27 (0.6-0.8 mm; the joint-limit rest/rigor tests broke);
  - the sphere-based steep standoff left hand-held guns 164-189 mm short at -89.
  Developer:
  - limit head-on-chest pitch to ~-50 and bend the torso more;
  - drop the +1 torso margin (range 26);
  - size the standoff from the actual helmet shape and demote the remaining reach for PLAN-held-arm-reach.
- O18 [ANSWERED 2026-10-06] (PLAN-look-pitch, stop 3): the view ray at steep downward looks crossed the neck part (the eye sits inside it on medium/heavy), the jaw below -74, and the holding right arm and held gun from about -50. Developer:
  - move the eye to its actual location at the front of the helmet behind the optics, so looking down sees less of the body and a future first-person body draw works;
  - demote the arm/gun in view for PLAN-held-arm-reach and segment 4;
  - standing rule: kernel hashes may be re-pinned freely throughout this redesign (no cross-version playtests in this phase; the version resets before going public).

- O19 [ANSWERED 2026-10-06] (PLAN-compact-pods, stops 1 and 2 after step 5): medium and heavy shoulders cannot meet C1 and R4 together (minimum gap 50.3 / 65.8 mm against r 40 / 45); every suit's shoulder flames hit their own downward strut and yoke; the heavy mains cannot get under the stows (they would need to drop 540 mm); the light ends 0.6 mm past the limit on the 5 mm grid. Developer: loosen C1 for shoulders only (R4 kept); the strut runs down-inward at about 45° in both planes ("fill the capsule"; the orb stays over the shoulder at shoulder width, clear of the stows), and the coder rotates it toward horizontal inward only as far as the fired flames require; the heavy stow fit is deferred to PLAN-high-base-short-arm (directional fit confirmed, no cluster moves); add a 1 mm search step. Coder calls accepted: own connector counted outside its ball, the flame length as a parameter, extra public helpers.
- O20 [ANSWERED 2026-10-06] (PLAN-compact-pods, stop 2 again): no shoulder strut direction (5° scan, even the thinnest knob) stays out of the shoulder's own fired flames; at φ ≈ 25° below horizontal-inward only the inward family hits. Developer: forbid (-1,0,-1), (-1,-1,-1), (-1,-1,0), (-1,0,+1) for the shoulder role, next to the existing (-1,0,0). Coverage stays asserted (stop 3 guards it).
- O21 [ANSWERED 2026-10-06] (PLAN-compact-pods, stop 3 coverage): inside the 70 mm shoulder bound no orb fires world-forward (0,1,0) in 7–8 of 9 poses; the drawn shoulder joint blocks the flame (arms and guns are not obstacles). Raised just clear of the joint (gap about 76 / 101 / 125 mm) only the lean-back poses (root_pitch−, stand_view+89) still lack it; full coverage needs about 103 / 148 / 122 mm. Developer: the orbs rest on the joint (bound derived from the joint, R4 kept), and the lean-back gap is design, not a finding: the shoulders tilt the body back, then the mains brake down-forward (exempt in coverage, forward-down still asserted).
- O22 [ANSWERED 2026-10-10] (queue): the developer planned PLAN-thruster-relocation (one Ø80 pod, rule-placed orbs, stalks instead of mounts) and ordered it first in the queue; PLAN-body-flow, PLAN-high-base-short-arm and PLAN-armor-refit carry amendment blocks for it. Order: thruster-relocation, body-flow, high-base-short-arm, armor-refit.
- O23 [ANSWERED 2026-10-10] (PLAN-thruster-relocation, stop 1, A2): the heavy waist's straight-down exhaust passed 20 mm from the `k_foot_outer` centre (needs 65). Options: V1 waist rule clears the foot twin (waist to forward -70), V2 foot_outer to forward -70. Developer: V2 (foot_outer at (270, -70, 180)).
- O24 [ANSWERED 2026-10-10] (PLAN-thruster-relocation, stop 2, A4): with belt-height mains the unchanged `derivedStowFloor` seats the small stow 6 mm into the medium's `k_main_upper` ball; moving the orb cannot fix it (down breaks D5, up adds stow-field hits). Same cause: `carrier_arm_pose_test` medium carrier 3 enters slot 3's rest box by 6 mm. Developer: both measured on the medium (and ball-vs-stow on the heavy), asserted on the light; the step 5 stow re-lay owns them.
- O25 [ANSWERED 2026-10-10] (session): unattended mode from here. The orchestrator takes stops on its own (logged as D), continues the queue (body-flow, high-base-short-arm, armor-refit), then other ready plans. Then low-hanging issue fixes, oldest first, that need no plan and no human decision: one subagent at a time, no High pair, preferably sonnet. No debt critic today.
- **O28** (short-arm): socket burial on light/medium: re-search with burial as a root constraint (long run, needs approval), change the socket geometry (out of the plan's scope), or accept the measured gap.
- **O29** (short-arm, art critic taste): the high base passes every measured promise, but the pictures show the silhouette the plan called wrong: the medium's arm rises up the helmet's back like a fin, the heavy's twin first segments stand as posts beside the head, the idle arm runs back as a long boom (medium ~0.7 m behind the back; heavy a gallows frame), the drawn arm gun rides above the helmet at level aim (taller outline, nameplate on it), the light's hanging railgun hides the head from behind. PLAYTEST P-ARM-19 asks for the in-game judgement.
- **O30** (armor-refit, for the planner): mail design. Gap samples at defaults medium/heavy: neck 46/3, yoke 99/20, chest 138/61, pelvis 104/152 (limbs ~0-2); at knob limits still chest 95/62, yoke 126/35, pelvis 54/42. Causes: equal-angle columns on a box torso (chest top corners), the yoke's sloping trapezius and short range, the crotch and inner thighs. Arc-length columns (tried) clear most of the chest only. The layer bound (`4 ts + 0.5` = 12.5 mm) measures 14-31 mm on every part: flat scales over tight curvature. Questions: arc-length columns; a yoke axis or dropping the yoke from coverage; a crotch exemption or a different pelvis cast; a larger layer bound, draped scales or narrower scales; whether steps 4-6 (stack, pieces, R5, smoke) go ahead first.

## Plans

### PLAN-mannequin-skeleton

- Tuning-knob move (plan §Tuning knobs, coder): heavy `abdomen.rounding` 55 → 50 mm; the rounding must stay below the 55 mm half height.
- Result: athletic 176/192/208 cm skeletons drawn as a 30-part rounded mannequin in two layers. The core carries the no-clip promise and mesh mode; the drawn layer inflates the helmet and feet fully and everything else by half. Joints show as a player-colour band and the eye orbs take the player colour. Three fix rounds (the third approved by the developer); reviewer_high and art critic mergeable, with no blockers.
- MERGED `6b21e70`, main green: `bazel test //...` 333/333, `//:smoke` 1/1, unused deps clean (601 targets).
- Write-back:
  - STATUS: touched (§What works today, the suit-body bullets: new "Mannequin skeleton" entry; the stale `bodyPartTone` tone sentence removed).
  - ISSUES: touched ("Mannequin-skeleton leftovers": art should-fix, orb taste, stale `weapon_pose.hpp` figures, Demoted table and tuning moves rebuilt from the coder's round 3 report, nits, three pre-existing items). It closes no entry.
  - PLAYTEST: touched (§HG, steps 1131-1134).
  - KEYS: unchanged (no bindings).
  - MAP: touched (modelling `:body_solid` and `body.hpp` additions, animation `:body_overlap`, render `:mannequin_mesh`; no header moved or deleted).
  - Plan file: deleted (design in `git show 6b21e70^2:docs/plans/PLAN-mannequin-skeleton.md`).
  - Worktree and branch: removed.
  - Journals: `.handover/PLAN-mannequin-skeleton.md` folded into ISSUES (f)-(g) and STATUS, deleted with the worktree.

### PLAN-joint-limits

- Result: a joint-angle model and a per-suit joint-limit table baked at build time. An allowed cell is proven clip-free against the trunk, with the clamp to the nearest allowed pose. Stop condition 3 was answered by the developer (O4: rest arm abducted, leg roll threshold, heavy hip ball, head range). Two fix rounds: the clamp wrap, the A7 held set, the rigor split (D8), and the elbow z-fighting, settled at +6 mm. The roll-reference drift (O5) is filed and planned as PLAN-joint-limits-roll.
- MERGED `b955e4a`, main green: `bazel test //...` 338/338, `//:smoke` 1/1, unused deps clean (610 targets).
- Write-back:
  - STATUS: touched (§What works today, a new "Joint limits" entry after "Mannequin skeleton").
  - ISSUES: touched (new "Joint-limits leftovers"). It closes no entry; O5 is planned, not closed.
  - PLAYTEST: touched (§HG step 1135, rest arms).
  - KEYS: unchanged (no bindings).
  - MAP: touched (animation `:joint_angles`, `:joint_limits`, `:joint_limit_build`, `:joint_limit_gen`, the genrules, `:joint_limit_tables`; modelling headers changed only in data and rules, nothing moved).
  - Plan file: deleted (design in `git show b955e4a^2:docs/plans/PLAN-joint-limits.md`).
  - Worktree and branch: removed.
  - Journals: `.handover/PLAN-joint-limits.md` folded into ISSUES and the run log (O4, D7), deleted with the worktree.

### PLAN-thruster-orbs

- Result: free thruster orbs with per-role fields of fire, an exact firing rule, dimmed idle dishes, housings removed, and the slim rounded pack. Stop condition 1 was answered by the developer (O6); the spawn rule was revised to "at the hand", with a bounded invariant (D11). Two fix rounds plus two contract rounds; the arm and stow cases and the mesh-mode pack are demoted until steps 3/4.
- MERGED `f1f4cc6`, main green: `bazel test //...` 339/339, `//:smoke` 1/1, unused deps clean (610 targets).
- Write-back:
  - STATUS: touched (§What works today: a new "Thruster orbs and the slim pack" entry; "Gimballed thruster pods" marked superseded).
  - ISSUES: touched (new "Thruster-orbs leftovers"; "Thruster-housings leftovers" closed).
  - PLAYTEST: touched (§HG steps 1136-1139).
  - KEYS: unchanged (no bindings).
  - MAP: touched (`:thruster_firing` rewritten, `thruster_housing.hpp` removed, `:thruster_clearance` without `nearest`, modelling `thruster_field.hpp` and the layout API).
  - Plan file: deleted (design in `git show f1f4cc6^2:docs/plans/PLAN-thruster-orbs.md`).
  - Worktree and branch: removed.
  - Journals: none committed; the worktree `.handover/` was folded via the coder's reports and deleted with the worktree.

### PLAN-thruster-layout

- Result: orb rows searched with every allowed field of fire strictly clear on every suit and at least two firing orbs per exhaust and pose (one light pitched-back case logged). It includes the search tool, the clearance-cell tie fix (D13) and the developer's two hand edits (O7). One fix round.
- MERGED `7d3eb97`, main green: `bazel test //...` 340/340, `//:smoke` 1/1, unused deps clean (613 targets).
- Write-back:
  - STATUS: touched (§What works today, a new "Thruster layout" entry).
  - ISSUES: touched (new "Thruster-layout leftovers"; "Thruster-orbs leftovers" (a) closed).
  - PLAYTEST: touched (§HG 1140).
  - KEYS: unchanged (no bindings).
  - MAP: touched (`tools/thruster_layout/`).
  - Plan file: deleted (design in `git show 7d3eb97^2:docs/plans/PLAN-thruster-layout.md`).
  - Worktree and branch: removed.
  - Journals: none committed.

### PLAN-utility-arm-layout

- Result: utility-arm layout (length, hang, fire hint, idle tilt, heavy twin roots, right-shoulder mounts) as the reproducible output of `tools/arm_layout`. The hand-over key moved to the right hip with promised clearance, the railgun is 80 cm, and several thruster-orbs demotions are restored. A3 (clip-free firing at every pitch) and A6 (drawn continuity) are measured on every suit, not met (D16-D18, O10). One fix round plus a script fix.
- MERGED `26420d7`, main green: `bazel test //...` 343/343, `//:smoke` 1/1, unused deps clean (619 targets).
- Write-back:
  - STATUS: touched (§What works today, a new "Utility-arm layout" entry).
  - ISSUES: touched (new "Utility-arm-layout leftovers").
  - PLAYTEST: touched (new §HH, 1141-1144).
  - KEYS: unchanged (no bindings).
  - MAP: touched (animation `:arm_layout`, `:rail_arm` additions and moves; `tools/arm_layout/`).
  - Plan file: deleted (design in `git show 26420d7^2:docs/plans/PLAN-utility-arm-layout.md`).
  - Worktree and branch: removed.
  - Journals: the coder's `.handover/utility-arm-layout.md` (first run only) was folded via its reports and deleted with the worktree.

### PLAN-arm-weapon-ready

- Result: one arm-driven ready/stow rule for every robot-carried gun and the grapple, gliding on the rail through a searched via, with a searched mid-path elbow hint (D19) and a forward-over-the-top turn (D20). Robot-arm draws take 400 ms. A3 (clip-free ready at every aim) is measured, not met: 122 / 176 / 215 (D21, with O10). One fix round.
- MERGED `697ffa3`, main green: `bazel test //...` 346/346, `//:smoke` 1/1, unused deps clean (623 targets).
- Write-back:
  - STATUS: touched (§What works today, a new "Arm weapon ready" entry).
  - ISSUES: touched (new "Arm-weapon-ready leftovers", including the dropped large-draw head gap).
  - PLAYTEST: touched (§HH 1145-1147).
  - KEYS: unchanged (no bindings).
  - MAP: touched (animation `:arm_ready`).
  - Plan file: deleted (design in `git show 697ffa3^2:docs/plans/PLAN-arm-weapon-ready.md`).
  - Worktree and branch: removed.
  - Journals: the coder's `.handover/arm-weapon-ready.md` was folded via its reports and deleted with the worktree.

### PLAN-anatomy-mesh

- Result: mesh mode in two layers per part (`--mesh-armor`), a muscled undersuit base (host-only cell, D22), a helmet shell with chin guard in team colour and secondary-tone plates (D24), optics on each mode's helmet (6 or 8) and drawn hands. Sim unchanged. Two fix rounds.
- MERGED `e1c005d`, main green: `bazel test //...` 348/348, `//:smoke` 1/1, unused deps clean (627 targets).
- Write-back:
  - STATUS: touched (§What works today, a new "Anatomy mesh" entry).
  - ISSUES: touched (new "Anatomy-mesh leftovers").
  - PLAYTEST: touched (§HH 1148-1150).
  - KEYS: unchanged (`mesh_armor` is a graphics config value and a scene-viewer flag, not a key).
  - MAP: touched (modelling `:anatomy`, render `:anatomy_mesh`).
  - Plan file: deleted (design in `git show e1c005d^2:docs/plans/PLAN-anatomy-mesh.md`).
  - Worktree and branch: removed.
  - Journals: `.handover/anatomy-mesh.md` was folded via the coder's reports and deleted with the worktree.

### PLAN-utility-arm-mesh

- Result: mesh-mode meshes for the utility arm and the heavy's large arm (sleeves with lips, joint balls, chamfered gripper blocks), matched per pose element. No fallback over the asserted pose set. Render only, no fix round.
- MERGED `74e7ef0`, main green: `bazel test //...` 351/351, `//:smoke` 1/1, unused deps clean (630 targets).
- Write-back:
  - STATUS: touched (§What works today, a new "Utility-arm mesh" entry).
  - ISSUES: touched (new "Utility-arm-mesh leftovers").
  - PLAYTEST: touched (§HH 1151).
  - KEYS: unchanged.
  - MAP: touched (render `:arm_mesh`).
  - Plan file: deleted (design in `git show 74e7ef0^2:docs/plans/PLAN-utility-arm-mesh.md`).
  - Worktree and branch: removed (the coder's branch was named `utility-arm-mesh`).
  - Journals: none.

### PLAN-joint-limits-roll

- Result: a per-kind roll reference that keeps a sagittal hinge at constant roll, the roll bound measured from it, and public anatomy predicates. With the regenerated tables, skiing and walking with arms at rest are all_ok on every suit (closes O5). One header-only round; the sim is unchanged.
- MERGED `31ec031`, main green: `bazel test //...` 351/351, `//:smoke` 1/1, unused deps clean (630 targets).
- Write-back:
  - STATUS: touched ("Joint limits": the known-defect sentence replaced).
  - ISSUES: touched ("Joint-limits leftovers" (a) closed; new "Joint-limits-roll leftovers").
  - PLAYTEST: unchanged (nothing visible).
  - KEYS: unchanged.
  - MAP: unchanged (no header added, moved or deleted; `LimbKind` moved between two headers of the same package).
  - Plan file: deleted (design in `git show 31ec031^2:docs/plans/PLAN-joint-limits-roll.md`).
  - Worktree and branch: removed.
  - Journals: none.

### PLAN-body-proportions (re-plan segment 1)

- Result: a graded V-taper per class and a telescoping torso. Pelvis muscles sit on the local width (O14) and chest-pelvis is adjacent (O15). The leotard pelvis, the waist band and the thin heavy legs are deferred to a follow-up after look-pitch (O16). Downstream cases are demoted narrowly. One fix round; the sim is unchanged.
- MERGED `3c97737`, main green: `bazel test //...` 351/351, `//:smoke` 1/1, unused deps clean (630 targets).
- Write-back:
  - STATUS: touched (a new "Body proportions" entry; the arm-layout and ready provenance qualified).
  - ISSUES: touched (new "Body-proportions leftovers"; the arm-weapon-ready provenance note).
  - PLAYTEST: touched (§HH 1152).
  - KEYS: unchanged.
  - MAP: touched (`tools/arm_layout` provenance wording).
  - Plan file: deleted (design in `git show 3c97737^2:docs/plans/PLAN-body-proportions.md`).
  - Worktree and branch: removed.
  - Journals: none.

### PLAN-look-pitch (re-plan segment 2)

- Result: the head and body follow the look (neck 49, bend 25, follow range -74..65.4). The eye sits at the front of the helmet, and the sim eye, aim and first-person camera follow it without lag. No first-person view into the body (the developer's defect closed). The arms and guns in the steep-down view and the hand reach are demoted for segment 4 / PLAN-held-arm-reach (O17, O18, D31, D32). Three hash re-pins.
- MERGED `afcd8e3`, main green: `bazel test //...` 354/354, `//:smoke` 1/1, unused deps clean (633 targets).
- Write-back:
  - STATUS: touched (a new "Look pitch" entry).
  - ISSUES: touched (new "Look-pitch leftovers"; the first-person defect closed).
  - PLAYTEST: touched (§HH 1153).
  - KEYS: unchanged.
  - MAP: touched (physics `look_rig.hpp`).
  - Plan file: deleted (design in `git show afcd8e3^2:docs/plans/PLAN-look-pitch.md`).
  - Worktree and branch: removed.
  - Journals: `.handover/look-pitch*.md` folded via the coder's reports, deleted with the worktree.

### PLAN-compact-pods (re-plan segment 3)

- Result: the thruster layout is compact under real mounts. The shoulder orbs rest on the shoulder joint, on down-inward struts (26-29°) with Y-yokes. Mains sit in pans or on bosses low on the pack, ankle orbs in pans, hips on struts. The pack is integrated into the chest base, and a buried harness is added. The sim is unchanged. Three design stops were answered by the developer (O19-O21) and D34/D35 were set. Two fix rounds. Residuals and art should-fix items (struts crossing in an X, illegible forks, mains behind the pack in profile) are demoted to PLAN-high-base-short-arm.
- MERGED `0890a65`, main green: `bazel test //...` 359/359, `//:smoke` 1/1, unused deps clean (642 targets).
- Write-back:
  - STATUS: touched (a new "Compact pods" entry).
  - ISSUES: touched (new "Compact-pods leftovers"; "Thruster-orbs leftovers" (e)(d) closed).
  - PLAYTEST: touched (§HH 1154).
  - KEYS: unchanged (no bindings).
  - MAP: touched (animation `:thruster_mount`, `:thruster_layout_check`; render `:loft_mesh`, `:mount_mesh`).
  - Plan files: PLAN-compact-pods deleted (design in `git show 0890a65^2:docs/plans/PLAN-compact-pods.md`); PLAN-pack-mounts deleted (superseded).
  - Worktree and branch: removed. The parked pack-mounts worktree `agent-a5221ce7ec4ba9cdf` is kept: its branch has unmerged WIP, so deleting it is the developer's call.
  - Journals: `.handover/compact-pods.md` folded via the coder's reports, deleted with the worktree.

### PLAN-thruster-relocation

- Result: one Ø80 pod on every suit, every orb placed by rule from `BodyProportions` (`derivedThrusterLayout`), per-suit fields of fire with zero rest exhaust hits on orbs, body and stows (asserted on every suit). Plain stalks replace the mounts, and the layout search tool is deleted (+1650/-5288). The kernel hash is unchanged. Two design stops were answered by the developer (O23, O24), plus one contract-gap round (relation tests, not counted against the budget) and comment-only nits. Art critic: no blockers.
- MERGED `c0b8664`, main green: `bazel test //...` 358/358, `//:smoke` 1/1, unused deps clean (639 targets), docs refs clean.
- Write-back:
  - STATUS: touched (Thrusters bullet rewritten; modelling, utility-arm and suit_model bullets).
  - ISSUES: touched. The coder closed `low-26-09-29-04`, `low-26-10-05-03` and `low-26-10-05-08`. New: `low-26-10-10-01` (belt mains vs stows, measured), `-02` (vacuous stow-violation tests, unwritable monotonicity tests), `-03` (art should-fix: heavy backpedal dark, medium pack edge below the mains, shoulder stalk length, lean shots), `-04` (dark patches on mesh legs, pre-existing). Trimmed: `low-26-10-05-01` (a)(c), `low-26-10-01-16` (c), `low-26-10-01-04` (b)(c), `nit-26-10-05-07` (b).
  - PLAYTEST: touched (P-REN-09 rewritten for the new layout, plus an arm/gun-vs-orb check).
  - KEYS: unchanged (no bindings).
  - MAP: touched (modelling `thruster_placement.hpp`; animation thrusters; render `mount_mesh`; `tools/thruster_layout` removed).
  - Plan file: deleted (design in `git show e2449e3:docs/plans/PLAN-thruster-relocation.md`).
  - Worktree and branch: removed.
  - Journals: none.
- Taste for the developer: the heavy jetting up is a curtain of about 12 parallel flames; chase-camera foot flames on `forward_left_down` look as if they cross the other foot's orbs (they do not); looking down while jetting up drops the mains (light/medium) or the shoulders (heavy), pre-existing.
- Arm/gun vs new orbs (input for PLAN-high-base-short-arm and step 5): the heavy waist flame runs behind or through the right forearm and the held pistol; heavy carrier fingers overlap the upper-main and waist orbs at rest; the light/medium forward shoulder flames run at neck height through the held rifle.

### PLAN-body-flow

The torso blocks taper in depth along one side-profile line, so the pelvis meets the thighs flush, the hip ball is hidden inside the thigh, the torso muscles sit on their joint spans and the heavy's legs are thicker. The hand-over and swing anchors follow the leg's outer edge, the arm rows were re-searched on the new body, and the kernel hash was re-pinned once. The planned forward move of the pack was dropped (D38); the heavy abdomen top was narrowed to 190 (D39); the throw-path and arm-root demotions were accepted (D40, D41).
MERGED `509ed03`: 358/358 + smoke, unused deps clean (639), docs refs clean. One contract-gap round (Doxygen F1/F2 plus test items F4/F6/F9), outside the budget; reviewer_high mergeable; art critic mergeable after a main-vs-branch comparison (the pack wedge at look -89 is pre-existing).
Write-back:
- touched: STATUS modelling bullet.
- issues:
  - new 26-10-11-00 (chest armour untapered, stepped abdomen at +89), 26-10-11-01 (picture leftovers: knee rings, translucent ego, arm behind head, pack tone, light splash, heavy flank ball) and 26-10-11-02 (smoke probes rigid), with code links;
  - 26-10-06-01 trimmed to (c);
  - 26-10-06-04 (a) new throw numbers;
  - 26-10-10-03 (e) pack standoff;
  - 26-10-10-04 patches larger.
- touched: PLAYTEST P-REN-03 waist and hips sub-step.
- unchanged: KEYS (no bindings); MAP (headers only modified, none added, moved or deleted).
- plan deleted.
- worktree and branch removed; no journals on main (the coder's `.handover/body-flow.md` lived in the worktree).
Taste for the developer:
- the pelvis reads as a V "brief" over the thighs in front view, and as a codpiece in armour mode;
- the abdomen ledge at +89 looks more stepped than on main (filed with the chest armour);
- the reviewer's wording nit: the `waist_back` comment says "near" where the test proves exact equality.
Not photographed: the in-game motion (walk, ski) and the first-person view; they are in P-REN-03.

### PLAN-high-base-short-arm

MERGED 0e48db5, 359 tests + smoke, unused deps clean (641), docs refs clean. High pair; one free contract-gap round (header Doxygen + tester breaks, smoke scenario), reviewer_high re-review mergeable; art critic mergeable after the heavy idle-arm margin was measured (elbow ball 3.4 mm under the helmet top). The utility-arm root sits on the yoke behind the neck, the arm is judged on the look-posed body, and the searched shortest arms are light 310, medium 450, heavy 340 mm (D42, D43, D45-D49).
Update checklist: STATUS touched: utility-arm bullet (45627 bytes, O26). Issues: new 26-10-11-03 (socket burial, D46) and 26-10-11-04 (loose contract tests, D49 + reviewer F1/F2/F4) with code links; 26-10-05-01 (b)(c), 26-10-06-04 (a) updated; 26-10-06-05 rewritten to the D43 exemptions and the clearance promise; 26-10-03-04 (a) nameplate on the raised gun, new (c) drawn gun reads stowed at +30/+60; 26-10-11-01 new (g). PLAYTEST touched: new P-ARM-19, P-ARM-12 roots. KEYS unchanged: no bindings. MAP unchanged: headers only modified. Plan deleted; worktree and branch removed; journals were in the worktree's `.handover/`.
Taste for the developer: O29; the arm gun never shows in first person; the arm reads as sprouting from the crown seen from the front. Reviewer nits not acted on: 400 mm start depth restated rather than named, smoke test literals and size large, inline comments in tests, plan-criterion labels in test comments.

### PLAN-armor-refit

MERGED d301174 as status quo on the developer's word (steps 1-3 only, unreviewed and without tester pass), 359 tests + smoke, unused deps clean (643), docs refs clean. Stopped on stop condition 2 at step 3 (D50, O30); handover for the re-plan in `.handover/armor-handover.md`. Steps 1-3 green (359 + smoke, deps and docs clean): the `render:plate_mesh` leaf, `render:armor_fit` with the cast solids, keep-outs, bounds and `mailScales`/`mailGaps` (not yet wired into `buildSuitMeshes`). Baseline armour envelope excess (today's armour, mm, light/medium/heavy): chest 7.78/22.86/11.75, abdomen -/14.99/1.99, shin 21.62/20.26/2.07; kernel hash `0x6db74f0eb58d3f5e`, helmet layer hashes in the coder's report and journal.
Update checklist: STATUS unchanged: nothing merged. Issues unchanged: 26-10-11-00, 26-10-05-01 (a)(b), 26-10-10-03 (e) stay open. PLAYTEST, KEYS unchanged. MAP touched: render mesh builders (`plate_mesh`, `armor_fit`). Plan status blocked, pointing at the handover. Worktree and branch removed; journal and probe folded into the handover.

## Points of attention (session 2026-10-06)

- Search-driven plans stop on design conflicts the planner could not foresee (three stops here). The answers came fastest when the coder measured the developer's proposed alternative before I asked.
- A coder tried `git commit --amend`, which was refused. The agent files could restate "no amend" for coders.
- The art critic needs close 1080p mesh shots for mounts; the plan's 720p scripts at 3 m were too small to judge from.

## Points of attention (session 2026-10-11, run closed)

- The developer capped unattended runs: no single run over ~10 minutes without approval. The short-arm heavy search (about an hour, plus earlier hour-long medium and light searches and repeated re-runs after each rule amendment) burned most of the night for one plan. Search-driven plans should state expected run times per step, and the planner should prefer analytic placement or a coarse-to-fine search over brute force.
- Rule amendments mid-search (D42, D44 then D45) each forced a re-run. Exemptions sized on the first failing case (D44) were wrong; measure the full failing range before granting one.
- The tester can only pin what a header documents; steep-aim mount geometry (`detail::mountPoint`) undocumented left `k_view` tested on one suit. Plans that ask for hand-made breaks should name the public function that places the part.
- Art-critic extra batches paid off once (the heavy idle-arm margin); asking the coder for one measurement settled a picture question cheaply.
- Plans whose design rests on an unproven geometric promise (armour coverage A2) should prove it on a probe before the plan is called ready; armor-refit stopped at step 3 on exactly that.
- Run closed after armor-refit's stop. Open for the developer: O26, O28, O29, O30.
