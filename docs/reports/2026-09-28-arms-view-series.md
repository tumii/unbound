# Run log 2026-09-28: ego-view-polish, folding-weapons, arm-aim-aids, utility-arm-rig

Next: D14, O9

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
- D9. The developer went unattended and added PLAN-ctf-overtime to the series, then the debt critic. ctf-overtime starts at once, in parallel with arm-aim-aids' fix rounds; its own sequencing allows that (shared only `game_config_fields.cpp` rows and `net/messages.cpp` in different functions). utility-arm-rig still waits for arm-aim-aids.
- D10. arm-aim-aids: the respawn pouch trim (D8) also applies to mine arms. A player who dies with all mines standing respawns with an empty pouch that refills as mines go. Accepted: it matches STATUS's living-agent rule (refill only up to capacity minus live mines) and closes the one-pouch-per-death pile-up (reviewer_high F3). Open for the developer as O4.
- D11. arm-aim-aids: marker tubes start outside the marked body, so a standing marked enemy gets no tube, only the beam. Art critic and reviewer accept it: a standing enemy's path is a point. Plan criterion 6 and playtest step 3 now read "while the marked enemy moves".
- D13. utility-arm-rig departures from the plan text, all taken to fix review findings. Criterion 4 and Scope 3's "swing: release → follow-through": the release now sits at `k_return` progress 0 (the spawn tick) and the follow-through inside `k_return` (reviewer_high M1). Criterion 11 and "Held placeable": the box hangs by its top-rear edge along the sight line, not centred under the hand (critic B1/B3). Criterion 9, third bullet: during the 300 ms pull-in the flag's grip travels straight from its stand (`flagPullInGrip`) and the hand may stretch short of it (critic B2). Playtest step 2: the grenade leaves at 660 ms, not 610. Also, `solveChain` convergence is narrowed, the placing and return paths go via fling-ready, the zigzag hint became a 24-direction candidate search, and the reach weight is measured from the feet. Critic item 6 (the outgoing side arm crossing the incoming pair gun at H) is filed as a design call: a plan gap, since the Out list covers only pair-to-pair overlaps.
- D12. ctf-overtime: no art-critic run. The scene viewer cannot script an overtime state (the `--match` score view has no overtime field), and the visible change is two strings in existing HUD elements (the "OVERTIME" banner, `overtime m:ss` in the score box), pinned by `renderer_test` and `score_clock_test`. The look, including whether `overtime m:ss` fits the score box, is a PLAYTEST step and is named unphotographed.

## Open points for the developer (O)

- O1. folding-weapons: does the 200 mm strapped sword stub read as a folded blade, or as a white wrist plate (PLAYTEST 752)? ANSWERED 2026-09-28: fine for now.
- O2. ego-view-polish: the ski dish follows `body.skiing`, which is measured from the start-of-tick contact, while `grounded` is end-of-tick. So the dish drops for one tick on every landing, and on rolling terrain (raindance) it blinks while the skier hops over crests (art critic should-fix; coder probe in round 2). The plan forbids sim changes to skiing. Accept it ("the dish means skiing this tick"), or ask for a presentation flag (ski held and grounded at end of tick; wire and kernel-hash change) or a render-side hold of a few ticks? ANSWERED 2026-09-28: add visual hysteresis (render-side hold and fade); the start-of-tick/end-of-tick inconsistency gets a backlog item (developer's) to investigate.
- O3. arm-aim-aids: `armCanHandleFlag(k_marker_turret)` is false, so a marker-turret arm cannot grab, return or capture a flag, unlike the protector arm. The plan does not say. Keep it, or allow flags? ANSWERED 2026-09-28: deployables still use the utility arm, so the marker arm can grab and return flags (`armCanHandleFlag(k_marker_turret)` = true).
- O4. arm-aim-aids (D10): a respawn with a mine or marker arm now starts with capacity minus your still-standing mines or markers, not a full pouch. Keep it, or restore full pouches for mines only? ANSWERED (debt critic 2026-09-29): `docs/backlog/housekeeping.md` says "grenade slot recovery shall persist over respawns" (developer's own draft, `be58f06`), so D10 stands; the draft asks more (the railgun pouch still refills on respawn).
- O5. utility-arm-rig criterion 7: the two-segment weapon arm (250 + 250 mm, fixed by the plan) reaches the held weapon's grip only at some pitches (measured at yaw 0 with the view aim): railgun, light every pitch, medium and heavy ≥ −15°; heavy large weapons, impalers every pitch, mortar ≥ −30°, launchers ≥ 0°, chaingun L ≥ +30°. Below that it is up to 143 mm (railgun) or 158 mm (large) short; seen as the arm ending in air below the rail in side view. Longer weapon-arm segments, a different mount, or accept?
- O6. utility-arm-rig criterion 16(c): on the medium default loadout the medium pair's right waypoint lies inside the chaingun S rest box (clearing it needs segments of ~360 mm against the rule's 170). The plan fixes the waypoint, lengths and rests. Visible as a small claw on the gun from behind. Move the rests or the waypoint, or accept? (The heavy's overlap is being fixed in round 1.)
- O7. utility-arm-rig: the held protector (heavy only) now hangs clear of the body, but in first person it covers about two thirds of the view (right side, top to bottom); with the mortar only the left third stays open. The plan accepted "may fill the lower half". Smaller hold, lower hold, or accept?
- O8. utility-arm-rig: walking within about 2.5 m of a flag, the utility arm reaching for it, and the pole, rise through the middle of the first-person view just left of the crosshair. Hide the reach in first person, or accept?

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

### PLAN-arm-aim-aids

Grapple aim help (reach shell and exact hit orb) and the marker turret: a 100 m laser that marks the nearest visible enemy, with a team path tube; turrets cost grenade slots per unit; live placed items hold their pouch slot across respawns. High pair. One normal fix round plus a contract-only round, which does not count against the budget: marker placement judged as a mine, marks on spawn-held enemies, markers piling up across respawns, the viewer's grapple orb, and the tube tinting the enemy. Reviewer_high and art critic: mergeable.
MERGED `f6414c0`, `bazel test //...` 244/244 on main.
- STATUS touched: new "Grapple aim help and the marker turret" entry; the mines paragraph (respawn pouch).
- ISSUES touched: new "Arm-aim-aids leftovers".
- PLAYTEST touched: new §EM, steps 761–765.
- KEYS unchanged: no new binding (F for the grapple charge and marker placement is the existing throw key).
- MAP touched: common `marker.hpp`, physics `laser_ray.hpp`, `stepMarker`/`turnYawLimited`, preview `grapple_aim.hpp`. Other changed headers need no MAP entry.
- Plan file deleted. Worktree and branch removed. No journals.

### PLAN-ctf-overtime

A tied or still-open CTF match goes into overtime: sudden death on a tie (timed or not, `ctf_overtime_min`), or play continues while a deciding flag is carried. There is an OVERTIME banner and `overtime m:ss` in the score box. One fix round: the dependency rule, the merge onto arm-aim-aids' v51 (now v52), docs. No art critic (D12).
MERGED `5ae87a1`, `bazel test //...` 246/246 on main.
- STATUS touched: new "CTF overtime" entry.
- ISSUES touched: new "Ctf-overtime leftovers".
- PLAYTEST touched: new §EN, steps 766–770.
- KEYS unchanged: no bindings.
- MAP touched: server `:overtime`, render `:score_clock` (new headers).
- Plan file deleted. Worktree and branch removed. No journals.

### PLAN-utility-arm-rig

The utility arm is posed from keyframes: the throw is released on the grenade's spawn tick, flags are reached for and pulled in from their stand, and placeables are held into view. Weapon arms hang from two segments; carrier pairs are 5 short segments with a hand-over at the flank, and the rests are central. High pair; two normal fix rounds (the throw timing, the heavy's rest clearance, reach wording, three visual blockers, then small code and doc items); reviewer_high and art critic mergeable. Four developer calls remain (O5–O8), and several plan departures are recorded (D13).
MERGED `110137f`, `bazel test //...` 247/247 on main.
- STATUS touched: new "Keyframed utility arm, hanging weapon arms, 5-segment carrier pairs" entry.
- ISSUES touched: new "Utility-arm-rig leftovers"; closed "Weapon-carrier-arms leftovers" (a), (b), (e), (g), "Suit-body-model leftovers" (e) and "Folding-weapons leftovers" (e).
- PLAYTEST touched: new §EO, steps 771–778; §EJ marked partly superseded.
- KEYS unchanged: no bindings.
- MAP touched: pose `:arm_chain` (new API), `:arm_rig`, `:handover` and `flag_grip.hpp` (new headers), `arm_pose.hpp`.
- Plan file deleted. Worktree and branch removed. Journal `.handover/utility-arm-rig.md` (worktree, gitignored) folded into ISSUES and the run log, deleted with the worktree.

## Points of attention

- The scene viewer silently drops `--at` values that are not multiples of 10 ms (STATUS knows; plans keep asking for 175/475 frames). Planners should write 10 ms multiples, or the viewer should reject others with exit 2.
- A render-only picture can lie about the sim: the "buried dish" (ego-view) and the "missing marker" (arm-aim-aids) were a landing tick and bad staging. Tracing the scene with `scene_trace`, and zooming into the debug panel, before the critic sees it saved a wrong round each time.
- The art critic caught three regressions on utility-arm-rig that no test could (protector swallowing the head, flag pop, mine blinding the view) and a real timing defect together with the reviewer (throw release). Keep both on every visible plan; ask critics to shoot first person for anything held.
- Two parallel plans took the same snapshot version twice (v51 twice, then 52/53). Briefing each coder with "you take N, the second to merge takes N+1" worked; the kernel-identity hash then needs a re-pin at every merge.
- Plans with geometric contracts (utility-arm-rig) again hit criteria the planner's estimates could not meet (weapon-arm reach, rest-box clearance, bit-exact tolerances). The previous run log's advice stands: a planner-side probe before `Status: ready`.
- About 17 worktrees under `.claude/worktrees/` from earlier sessions are still registered (not this run's); the developer may want them pruned.
- Orchestrator decisions taken without the developer this run: D1–D13; open for the developer: O4–O8 (O1–O3 answered).

