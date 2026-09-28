# Run log 2026-09-28: ego-view-polish, folding-weapons, arm-aim-aids, utility-arm-rig

Next: D9, O4

The developer chose four of the five ready plans (PLAN-ctf-overtime skipped). Order from the plans: ego-view-polish ∥ folding-weapons, then arm-aim-aids (after ego-view: wire version, renderer entity block), then utility-arm-rig (after arm-aim-aids and folding-weapons). arm-aim-aids and utility-arm-rig name the High pair. Agents are briefed from the repo root with the worktree path.

## Decisions (D)

- D1. folding-weapons: `meleeBladeReachPose` stays public (the plan's non-goal "trail keeps the sim-range arc" needs it; reviewer: a cross-module `detail::` call would be worse).
- D2. ego-view-polish: the mortar crosshair group is `kind:mortar` (the projectile's name), not the plan's `kind:mortar_shell`, which never parses.
- D3. ego-view-polish: the round-1 terrain lift of the ski dish (not in the plan; reviewer G1) is kept, capped at rim height + 30 mm: the flat cap otherwise cuts concave terrain, and the clearance avoids z-fighting. Its original trigger (a "buried" frame) turned out to be a landing tick with no dish (O2).
- D4. ego-view-polish: the art critic's "dish buried in terrain" blocker was closed without a code change for its cause. The frame was a landing tick (skiing=0, grounded=1); the drawn mesh and sampleGround agree to 0.1 mm. The critic re-judged from r2 frames and accepted.
- D5. ski-dish hysteresis (developer O2 answer): `render:backend_3d -> render:ski_dish` declared as an allowed edge (already implied through entity_effects, inside render) instead of the coder's IWYU re-export (reviewer G1).
- D6. ski-dish hysteresis: no art-critic run. The dish's look is unchanged; the orchestrator checked dense 10 ms frames on raindance (`/tmp/unbound_sv/ski-dish-hold/sheet_dense.png`: a dish on every frame from 820 to 1100 ms, including the landing tick at 1000) and the release sequence (gone by 450 ms after release at 300).
- D7. arm-aim-aids: `turnYawLimited` keeps its extracted rule (the plan forbids changing protector behaviour). Its Doxygen is rewritten to what the rule does: it may pass the target by up to about |rate|·dt and then cycles within about accel·dt² near the target. A rule change that lands without dither, for both turrets, is an ISSUES follow-up (reviewer_high M2).
- D8. arm-aim-aids: the respawn or arm-switch pouch refill is fixed in this plan (the pouch starts at capacity minus live placed items) rather than deferred. Without it markers, which never expire, pile up beyond capacity by one per death (reviewer_high M5; criterion 3).

## Open points for the developer (O)

- O1. folding-weapons: does the 200 mm strapped sword stub read as a folded blade, or as a white wrist plate (PLAYTEST 752)? ANSWERED 2026-09-28: fine for now.
- O2. ego-view-polish: the ski dish follows `body.skiing`, which is measured from the start-of-tick contact, while `grounded` is end-of-tick. So the dish drops for one tick on every landing, and on rolling terrain (raindance) it blinks while the skier hops over crests (art critic should-fix; coder probe in round 2). The plan forbids sim changes to skiing. Accept it ("the dish means skiing this tick"), or ask for a presentation flag (ski held and grounded at end of tick; wire and kernel-hash change) or a render-side hold of a few ticks? ANSWERED 2026-09-28: add visual hysteresis (render-side hold and fade); the start-of-tick/end-of-tick inconsistency gets a backlog item (developer's) to investigate.
- O3. arm-aim-aids: `armCanHandleFlag(k_marker_turret)` is false, so a marker-turret arm cannot grab, return or capture a flag, unlike the protector arm. The plan does not say. Keep it, or allow flags? ANSWERED 2026-09-28: deployables still use the utility arm, so the marker arm can grab and return flags (`armCanHandleFlag(k_marker_turret)` = true).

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

### PLAN-ego-view-polish

Three third-person ports cycled with Z (plus four unbound direct keys), a translucent ski dish (round, or an ellipse along the steer axis, on the wire at v50), and a crosshair per projectile family. Two normal fix rounds: spectator view state, dependency rules and header gaps in round 1, plus a dish terrain lift; the lift cap, a dead field and the landing-tick diagnosis in round 2. Reviewer and art critic: mergeable. Main was merged into the branch once (folding-weapons).
MERGED `5422e54`, `bazel test //...` 242/242 on main.
- STATUS touched: "What works today", new "Third-person view ports, a ski dish, a crosshair per projectile family" entry.
- ISSUES touched: new "Ego-view-polish leftovers"; "Trajectory-preview leftovers" (h) ski glow closed.
- PLAYTEST touched: new §EL, steps 754–760.
- KEYS touched: Z row, and a new row for the four direct view keys.
- MAP touched: app `:view_cycle` (new header), render `:ski_dish`, `:ski_dish_tuning` (new headers), `buildSphericalCapMesh`. Changed headers need no MAP entry beyond these.
- Plan file deleted. Worktree and branch removed. No journals.

### Ski-dish hysteresis (no plan; developer answer to O2)

The dish holds 100 ms, then fades over 50 ms after `body.skiing` drops, per agent, in render only. One review round (G1 edge declared, G2 reference, docs); the tester added a re-arm test and the per-case entry-state tests.
MERGED `3854e1d`, `bazel test //...` 242/242 on main.
- STATUS touched: the ego-view-polish entry (dish bullet).
- ISSUES touched: "Ego-view-polish leftovers" (a), presentation closed; the sim inconsistency awaits the developer's backlog item.
- PLAYTEST touched: §EL step 758.
- KEYS unchanged: no bindings.
- MAP touched: render `:ski_dish` (hold types). No header added or moved.
- No plan file. Worktree and branch removed. No journals.

## Points of attention
