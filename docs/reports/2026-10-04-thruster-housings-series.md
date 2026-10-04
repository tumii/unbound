# Run log 2026-10-04: thruster-housings series

Next: D5, O4

Started on the developer's word ("start orchestrating in unattended mode (one subagent at a time). there should be at least one ready plan atm, at least one other is in the making and should be picked up after."). One subagent at a time. Ready at start: PLAN-thruster-housings (High pair: yes). The second plan gets picked up once it carries `Status: ready`.

## Decisions (D)

- D1 (PLAN-thruster-housings): `podKeepOuts` radius is the pod's ball radius `r`, not `k_housing_collar_share * r` (criterion 10, Part D), with a new `podScaleKeepOuts` (√2 r at the lip) for the scale mail and a strip-by-strip tube cut. The plan's value left a dark undersuit band between shin plates and collar (art blocker B1); the critic confirmed the fix closes it.
- D2 (PLAN-thruster-housings): the shoulder pods going dark in forward flight under the new yoke (art S1) is not sent to a fix round; the plan's Out list makes shoulder-pod clearance a follow-up. Filed as O1.
- D3 (PLAN-weapon-arm-rails): β = 30 rather than the fewest-failures β = 60 (41 vs 37 failing pairs). At 60 the body-fixed hint comes within 10° of the root-to-claws line on the heavy impaler S, a 28° elbow jump; at 30 the margin is ≥ 39.8°, worst jump 13.1°. reviewer_high recommended accepting it, as no-snap is D3's core.
- D4 (PLAN-weapon-arm-rails): taken under the developer's "land with honest promises": the heavy arm-slot impaler S / ex S hanging gun not held by the claws at any pitch (new; on main the hanging gun's rear sat on the idle effector), impaler L reached only from +15° (was 0°, from the folded-limb rail), impaler gun clearance counted against the spine only, and A6/A8 coverage gaps. All named in the Doxygen; filed for the modelling redesign pass.

## Open points (O)

- O1 (PLAN-thruster-housings, art S1): under the yoke's fore and aft bosses the light and medium shoulder pods cannot fire within about 65° of backward, so in forward flight they sit dark and the mains tilt only about 40° back. The light at full forward thrust shows one visible flame (`/tmp/unbound_sv/thruster-housings/pods_a/light_1920x1080_forward/side/300.png` against main's `/tmp/unbound_sv/plate-redesign-second-pass/pods/light_1920x1080_forward/side/300.png`). Accept, or write a backlog item (yoke pivot axis or boss shape) for the shoulder pods to trail back. ANSWERED (developer, 2026-10-04): "we will do a complete redesign pass after the current plans, but we must address this then." Deferred to the modelling redesign pass.
- O2 (PLAN-weapon-arm-rails): Design 6's stop condition hit. Over 42 cases, no β ∈ {0, 15, 30, 45, 60} passes A5 (body clearance, worst 2.2–21 mm), A6 (gun clearance, 39 fails, up to 190 mm) and A7 (no snap, 39 fails, 39–95°). Causes: (1) the arm-slot gun rolls about 150° between τ 0.47 and 0.53 of the draw in `armWeaponBoxPose` (grapple launcher similar near τ 0.17), and the bend hint `h = −box.up` follows that roll; the gun path is frozen by D3. (2) Near full reach the arm still turns 9–20° per 1 % step as the slide clamps. (3) Every impaler's rail hangs inside the limb envelope, so A6 as written cannot hold. (4) A8: smaller arm-slot guns are unreached at level aim on every suit. Decisions wanted: may the gun's roll during the draw change (path unchanged); a bend hint that does not roll with the gun; A6 against parts instead of the envelope; the reach range for small arm-slot guns. Steps 1–3 sit green and unmerged on the branch. ANSWERED (developer, 2026-10-04): "Some roll is fine; for impaler: can we re-interprete the folded limb as rail? Light weapons are accepted for now, see O1." Resumed on the same branch with these decisions; the small arm-slot guns' reach goes to the redesign pass. Second stop (the gun's fixed draw path passes through the arm root in 20 of 42 cases, so A6 cannot hold): developer chose "Land with honest promises": keep the gun path; linear roll over the draw, folded-limb impaler rail, body-fixed elbow hint, soft reach at full stretch, A6 counted only once the gun has cleared the root, Doxygen states the measured numbers, remaining failures filed for the redesign.
- O3 (PLAN-weapon-arm-rails, art critic): the accepted "small arm-slot guns out of reach at level aim" reads worse on screen than "stops short": the drawn pistol (the commonest arm-slot gun) hangs in mid-air about 200 mm above its open claws near the visor (`/tmp/unbound_sv/weapon-arm-rails/r0/rails_b_medium_pistol_draw/700.png`, `r1/b_closeup/700.png`). Keep the acceptance until the redesign pass, or reopen it.

## Plans

### PLAN-thruster-housings

Pods now ride the aim's torso, so they no longer drift against the pack in third person. Every pod sits in a surface-nets housing in armour tone (a collar or one fused pan for mains and boot pods, a yoke for shoulder pods), and the clearance rule treats housings as solid. Two fix rounds: the art critic's shin-gap blocker (D1), then a false closure claim in the housing header that the tester caught. reviewer_high mergeable; the art critic mergeable with O1 left to the developer.

MERGED `e38e08b` (High pair, two fix rounds); `tools/run_tests.sh` 327/327 + smoke 1/1 on main; `unused_deps.py --check` clean (592 targets).

- STATUS: touched: suit-model paragraph (housings, orb tone, attachment fix, `exhaustClearsBody`).
- ISSUES: touched: new "Thruster-housings leftovers"; closed "Body-motion leftovers" (f) `addThrusters` heading, "Ski-board-visuals leftovers" (g) pods turned 90° in the viewer, "Plate-second-pass leftovers" taste item "cups and orbs share a tone".
- PLAYTEST: touched: new §HE (1121–1124); §GX heading points to §HE.
- KEYS: unchanged: no binding added or changed.
- MAP: touched: `render:surface_nets` added; `render:suit_mesh` (dep, housing API, keep-outs); `animation:thruster_firing` (`thruster_housing.hpp`, `exhaustClearsBody` rule).
- Plan file: deleted (design via `git show e38e08b^2:docs/plans/PLAN-thruster-housings.md`).
- Worktree and branch: removed (`.claude/worktrees/agent-a11e30c9dcbc34d1b`, `worktree-agent-a11e30c9dcbc34d1b`).
- Journals: unchanged: none in `.handover/`.

### PLAN-weapon-arm-rails

Every gun on a robot carrier now rides a rail, and one rail-arm rule (body-fixed elbow hint, β 30, soft reach band) moves the utility and large arms; the gun's roll turns steadily over the draw. It hit its Design 6 stop condition twice, because the frozen gun path passes through the arm root, and landed on the developer's "honest promises" decision: the headers split promises from measurements, and the named failures wait for the redesign pass (O2, O3, D3, D4). Two fix rounds plus a header-only round: the heavy scene loadouts and Doxygen, then a `rollingWeaponBlend` jump the tester found. reviewer_high and the art critic found it mergeable.

MERGED `80092c6` (High pair, two fix rounds + one header-only round); `tools/run_tests.sh` 328/328 + smoke 1/1 on main; `unused_deps.py --check` clean (594 targets).

- STATUS: touched: new "Every robot-carried gun rides a rail" paragraph before "Large weapons ride a rail".
- ISSUES: touched: new "Weapon-arm-rails leftovers"; closed "Large-weapon-rail leftovers" (d) `TheMidDrawTargetLiesOnTheClawAnchorLine`.
- PLAYTEST: touched: new §HF (1125–1130).
- KEYS: unchanged: no binding added or changed.
- MAP: touched: `animation:rail_arm` added; `railClawAnchor` moved from `:carrier_arm`.
- Plan file: deleted (design via `git show 80092c6^2:docs/plans/PLAN-weapon-arm-rails.md`).
- Worktree and branch: removed (`.claude/worktrees/agent-a0e3505b06b369047`, `worktree-agent-a0e3505b06b369047`).
- Journals: folded: the coder's `.handover/PLAN-weapon-arm-rails.*` probe files (gitignored, in the worktree) are summarised in ISSUES; removed with the worktree.
- Merge note: the developer had an uncommitted edit to `docs/plans/PLAN-deep-heavy-shell.md` on main at merge time; the merge did not touch it and it was left uncommitted.

## Points of attention

- Arm-rails: the plan froze a gun path that already passed through the arm root, so no arm rule could meet its clearance promise. The stop condition caught it twice before any review, at the cost of two coder runs. A planner probe of the existing geometry before writing A5–A8 would have caught it.
- Arm-rails: the plan's own scene scripts carried a heavy loadout the game rejects. A planner check of scene loadouts against `weaponFitsLoadout` would help.

- Plans: both High-pair plans carried a numeric claim the code later contradicted. Thruster-housings said only the heavy's ankle pods get a bridge, and its `podKeepOuts` value left a visible gap. Weapon-arm-rails froze the gun's draw path (D3), which already rolls about 150° in about 30 ms, so its own clearance promises could not hold. A planner probe of the existing motion before freezing it would have caught the second one before a coder run.
- The stop condition in weapon-arm-rails did its job: the coder stopped with a probe table instead of guessing a β.
- Tools: the scene viewer cannot aim at the pack top or the shins (`--distance 1000 --fov 40` frames the hips), so yokes and shin close-ups rest on the playtest; this fits the pending `improve-scene-viewer-reach` cluster. In a worktree session, compound shell commands that compute paths are refused by the worktree guard; the picture scripts had to run as plain single commands.
- Agents: the tester's strict closure test caught a header claim the coder had added in the fix round itself. The tester stays worth re-running after header-only fix rounds.
