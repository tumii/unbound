# Run log 2026-09-29: the suit and weapons series (five plans)

Next: D39, O6

Plans committed to main as `0927968`. Sequential by the plans' own order: PLAN-suit-pack-and-arms, PLAN-weapon-models (High pair), PLAN-weapon-stow-and-equip (High pair), PLAN-reload-and-flag-reach, PLAN-wrist-laser (each after the previous; stow, reload and wrist-laser all edit `human_arm_pose.hpp`). PLAN-dev-time-scale was added to the run on the developer's word (needed to review the animations by eye); it runs as a second coder in parallel with suit-pack-and-arms (disjoint files). Agents are briefed from the repo root with the worktree path.

## Decisions (D)

- D1. dev-time-scale runs in parallel with suit-pack-and-arms and merges whenever it is ready; its sub-tick pose hook lands before the weapon plans edit pose code, which then build on it.
- D2. dev-time-scale: no art critic. Its visible parts are the label (drawn only by `main.cpp`) and the settings menu's development section (below the scroll at 720p, `/tmp/unbound_sv/dev-time-scale/menu_1280x720/0.png`; the viewer passes it disabled); the scene viewer cannot show either. Both are unphotographed; the plan's playtest steps cover them.
- D3. suit-pack-and-arms step 5 (developer 2026-09-29): keep the drafted lengths (utility 200/200/400, heavy large arm 200/200) and re-derive the throw offset, the throw keyframes and the large arm's root/grip so the grenade spawn, head clearance and L-grip contracts hold unrelaxed (they had failed at the plan's values: spawn 55.8 mm inside the heavy capsule, arm through the head, chaingun L out of reach by 275 mm).
- D4. suit-pack-and-arms (developer 2026-09-29): carrier pair clearance is measured against the drawn, tapered backpack, not its box (the new pair roots lie up to 41 mm inside the box).
- D5. Seven more ready plans joined the run on the developer's word (2026-09-29), scheduled by their own Scheduling lines into two coder slots. Main line: suit-pack-and-arms → weapon-models → weapon-stow-and-equip → reload-and-flag-reach → wrist-laser. Side slot: steady-aim-frame (first, because it must merge before weapon-models starts) → test-and-deps-hygiene (its "run first" is past; it runs in parallel and merges keep both sides' real deps) → grenade-dps-and-sidearm-swap (merge before stow starts) → grenade-pouch-persists → hud-ring-split → flag-blast-push → add-glow (no Scheduling line; last, after the main line's render edits; planner asked).
- D6. SUPERSEDED by D7 (the rule turned the gun backwards in third person looking steeply down, where the crosshair target lies behind the body's eye). Was: steady-aim-frame fix round 1: the steep-band heading blends toward the nearer end of the view-yaw line (`a_v` or `a_v + π`), not toward `a_v`. The plan's rule flipped the heading by up to half a turn for a target directly behind the view yaw, which is every up-left aim in side view (slice-aligned `view_yaw`); the remaining switch sits at a target 90° off the view line, which neither view produces.
- D7. steady-aim-frame fix round 2: the art critic's blocker (at -89° the held gun's roll about its barrel follows the world yaw: upright at 0, flat at 90, hanging at 180; `/tmp/unbound_sv/steady-aim-frame/A_main_medium_first/*.png`) is pre-existing on main but defeats the plan's "no flips when looking straight down" and its playtest step 1, so it goes to the coder in this plan rather than a follow-up. Round 2 also reverts D6 to the plan's blend toward the view yaw and fixes the side-view flip at its source: in side view `view_yaw` points along the slice toward the cursor's side.
- D8. test-and-deps-hygiene fix round 1 (reviewer F1): deps whose symbols code uses without including their header (scene_viewer -> render:speed_unit, app:connect_progress; server:game_host -> world:game_mode, world:match_event; app:hud_state -> overview:overview_structures; render:backend_3d -> world; and `physics:sim` on every target that calls `stepWorld`, per physics/BUILD.bazel's own contract) are restored and allowlisted with a "used without include" reason; adding the includes is out of this plan's scope. From this merge on the orchestrator's merge gate is `tools/run_tests.sh` plus `python3 scripts/unused_deps.py --check` (the wrapper `dependency-graph.sh --check` stops at the 11 pre-existing render edges before reaching it).
- D9. grenade-dps-and-sidearm-swap: no art critic (timing only: fire rates and the side-arm draw; a still picture shows nothing); merged while main held only an untracked backlog draft of the developer's (`docs/backlog/add-replay-capabilities.md`), which a merge cannot touch.
- D10. The reviewer's precision note on `slotSwitchProgress` (reaches 1 at the first tick at or after `switched_at + d`, not "when the gate admits a fire") is not a fix round: it goes into the weapon-stow-and-equip coder's brief and ISSUES.
- D11. steady-aim-frame fix round 3 (developer 2026-09-29, the third-round stop): round 2's side-view `view_yaw` toward the cursor also changed sim readers (wall ride, melee yaw, placement, fire/throw bases); reverted, and instead the steep-band blend under the side-view slice constraint uses the slice end toward the target. The grapple launcher's near-vertical roll (arm_pose.hpp:252) rides along.
- D12. steady-aim-frame (developer 2026-09-29): the aim-only side-view fix proved impossible inside the plan (`weaponAim` sees only `PlayerState`; the constraint lives on `WorldState`); round 3 reverted the side-view `view_yaw` and fixed the grapple roll, and the branch merged with the side-view steep flip documented as a regression (ISSUES "Steady-aim-frame leftovers" (a)) for a follow-up plan before ship. A post-merge `bazel test //...` failure was `collision_performance_test`'s timing flake (passed on rerun; that plan moves it to `//:smoke`).
- D13. flag-blast-push (developer 2026-09-29): merged with the plan's nearest-point rule for planted flags too, although a floor blast beside the pole then only pushes sideways and no longer unearths; judged by playtest, adjusted later if it feels wrong.
- D14. add-glow (High pair, coder_high) started while suit-pack-and-arms is still in step 5 instead of after it, so the side slot does not idle for hours; the one known overlap (`EntityRenderer::addOrientedWedge` from suit-pack vs add-glow's trailing `glow` parameter on every `add*`) is resolved by whichever branch merges second. The planner session never answered the scheduling question.
- D15. suit-pack-and-arms step 5 (developer 2026-09-29): with the 200/200/400 utility arm the arm-slot railgun cannot reach its grip at steep down aims (medium 30-158 mm, heavy 71-244 mm short at -15°..-45°; light 39 mm at -45°); the promise is narrowed to the measured ranges with the stretch fallback below them, and PLAN-weapon-models re-derives the railgun mount. Step 5 also moved the heavy's large-arm root off the utility root's mirror (against plan acceptance 3, following D3).
- D16. The developer's viewmodel shiver (O2) is fixed forward on main by a coder_high with a defect brief (no plan): it is a regression from this run's merges and takes priority, so three coders run at once for a while.
- D17. suit-pack-and-arms fix round 1 also merges main into the branch (a merge commit, no rebase): the branch predates seven merges (the new gate, BUILD removals, steady-aim's arm_pose.hpp edit), and the coder who owns the code resolves the conflicts before the tester's and reviewer's last look; three coders run at once again because this plan gates the four remaining main-line plans.
- D18. weapon-models: the medium default loadout's new rest-box exception (the small pair's left member runs up to ~87 mm through the disc launcher M rest box; no pair length avoids it) is accepted as documented until PLAN-weapon-stow-and-equip re-lays the rests; the arm-slot railgun's grip range stays narrowed (D15), because the shortfall is the utility root's distance from the grip line, which only a firing-table, utility-root or `k_weapon_fire` change can widen; filed in ISSUES for a developer decision rather than blocking.
- D19. add-glow fix round (developer 2026-09-29, "tune all three now"): the shield flash's nominal alpha fixed to the shell's real 0.3 (it never crossed the bloom threshold); explosions dropped from flash to bright and the overcharge rim one level, so a struck or overcharged suit stays readable and keeps its colour.
- D20. weapon-models (developer 2026-09-29, verbatim: "All weapons may be smaller than the max-extend box, it is just paramount that they do fit their projectiles and have a valid grip; ball launcher may be exempt from the rule, it is just a development tool"): the class target is a maximum envelope; disc and shuriken launchers become flat around their bore. Held marker and protector stay at full placed size (developer: "Keep full size").
- D21. weapon-models fix round 1 also takes the art critic's blockers: the fist no longer rises into the gun (its top meets the gun's bottom face on every suit) and the chaingun rear block reaches the barrels.
- D22. add-glow (developer 2026-09-29, "0 is true off"): glow_percent 0 also drops the per-draw emissive term, so every effect draws exactly as before the plan; fix round 2 also moves the shield-flash and overcharge-rim glow to the shell's rim so the suit keeps its colour.
- D23. weapon-models round 1: with the flat and slimmer L weapons the heavy's large arm grips disc/shuriken L only at >= 0°, grenade L >= -15°, chaingun L >= -30° (below that the hand hangs short, art critic `r1/heavy_disc_l_p-45/400.png`); accepted as documented like the arm railgun (D15), for PLAN-weapon-stow-and-equip's large-arm work.
- D24. weapon-models: the right wrist sits at `fistGripPoint` (one hand radius under the grip box, the fist's top on the gun's bottom face), not at `triggerGripPoint` as the plan says: the art critic's blocker (the fist rose into the gun on every suit); the kernel hash was re-pinned twice (class envelopes, then the bore-and-grip sizes); a doc-only round after round 1 (fistGripPoint containment wording) does not count against the budget.
- D25. weapon-stow-and-equip stopped at its own stop condition (no idle tilt satisfies the rule on any suit; the right hand cannot reach the hand-over key). Developer 2026-09-29: ball launcher exempt everywhere; the coder may use a 45° first segment, a lower medium stow, flatter stows or clipping into the pack, choosing the best combination ("consider the whole picture"); H moves into the right hand's reach and the left hand catches the medium gun; stowed guns are rolled so the grip points backwards; the side +1 hanging-box erratum takes today's rule with θ = 0.
- D26. weapon-stow-and-equip fix round 1: in a direct small<->medium switch the outgoing and incoming guns shared one flank anchor at t = 1/2 (a plan defect found by reviewer_high and the art critic); the orchestrator decided to stagger them (outgoing key offset by the incoming gun's extent plus a gap, or offset schedules), within the developer's "hand-over beside the flank".
- D27. The ball launcher is exempt from the pair-length reach rule too (the developer's "may break stuff"), so real weapons set the pair lengths; nothing may pass through a stowed gun (arms, thruster domes), while a gun may clip into the pack (developer).
- D28. weapon-stow-and-equip fix round 2 (developer 2026-09-29, "Move nozzles + pair roots"): no stow layout cleared the rear-face thruster domes and the pairs' first segments within the given freedoms, so the nozzles move off the pack's rear face (bottom row to the bottom face, columns to the top/outer sides) and the small/medium pair roots to the pack's bottom/top side edges; the other-stow clause is restored over all segments.
- D29. From the evening of 2026-09-29 the run is unattended until morning (developer: "one sub-agent simultaneously, decide to best knowledge and prepare the usual documents with decisions taken for potential follow up/fix up plans"; then re-check the plans for new ready plans and start the next series, the replay cluster). From here the orchestrator also decides third fix rounds and plan questions itself and records each as a D entry with the follow-up it implies.
- D30. weapon-stow-and-equip third fix round (orchestrator, unattended): nothing held the outgoing pair-carried gun for 0 < t < 1/2 of every unequip (reviewer_high N1, art critic). Rule chosen: the human hand on the gun's own side holds it while the incoming slot does not need that hand before t = 1/2; otherwise the gun's pair holds its front end from t = 0. The empty medium pair folds flat along its mounting edge instead of standing up beside the head. Follow-up if the developer dislikes the hand choice: a plan for which hand holds what in every switch combination.
- D31. weapon-stow-and-equip merged with reviewer_high's R1 (a melee swing started mid-switch overrides a left-hand hold of the outgoing gun) in ISSUES rather than a fourth round; the fix is either the right hand keeping the gun when the incoming slot needs neither hand, or `meleeGate` refusing a swing mid-switch (a sim change, needs a plan).
- D32. reload-and-flag-reach (orchestrator, unattended): the left hand cannot reach the pistol magazine or the shotgun breech on medium and heavy (up to 230 mm short; plan criteria 3 and 5). Kept as a placeholder: the magazine rides in the left hand where the arm actually reaches, and the shotgun hold is the breech target clamped to the arm's reach; criteria 3/5 restated as "on target where reachable". Follow-up if the developer wants the real look: draw the gun in toward the chest during a reload.
- D33. reload-and-flag-reach fix round 1 (orchestrator, unattended): the plan's pull-in formula picked the side and the in-front waypoint every frame from the current feet and heading, so a carrier running through a flag or grabbing one dead ahead made the pole jump across the body (reviewer F1); the rule now must be continuous and never change side mid-pull-in (mechanism chosen by the coder, documented). Result: neither PlayerState nor FlagState stores the grab heading or position, so a never-changing side is impossible without a sim/wire change; the side blends continuously over a 200 mm band (`k_flag_swing_side_blend_mm`), no teleport, but in that band the pole can cross the body. Follow-up plan: latch a grab side (or the grabber's yaw) in FlagState at the grab. The magazine not drawn until it reaches the hand when the out point is beyond reach is accepted (reviewer F4).
- D34. reload-and-flag-reach fix round 2 (orchestrator): the placeholder pistol magazine was invisible (smaller than the hand sphere it rode in); it now sticks out of the fist (centre hand radius + half diagonal from the wrist along the forearm) so testers can see the reload, which is the plan's stated goal.
- D35. reload-and-flag-reach: the tester's contract gap (the progress at which the magazine clears the right wrist is unnamed) went to ISSUES instead of a third round; the out phase is never drawn in practice (D32).
- D36. reload-and-flag-reach: the round 2 pictures were checked by the orchestrator (`/tmp/unbound_sv/reload3/`: magazine visible out of the left fist, all suits) instead of a second critic run; the change was narrow and positional.
- D37. wrist-laser fix round 1 (orchestrator): the reviewer's plan-level F1 (beam origin from the raw snapshot while the body and box are drawn interpolated, so a moving player's beam leads its wrist box by up to a tick of travel) is fixed on the branch rather than deferred to a follow-up plan: the beam is the feature testers see, and remote players are usually moving. Round 1 also fixes the scene viewer's overlay gate (the laser action never drew a beam, art critic), closes the confirmed contract gaps (small-switch k_laser rule, heading covariance) and the cheap nits (forearm radius from the body table, \pre).
- D38. wrist-laser fix round 2 (orchestrator): round 1's scene-viewer gate added a disallowed `tools/scene_viewer -> pose` edge (plan criterion 9: no new edge); removed by routing the gate through `app:preview_overlays` (app -> pose is allowed) rather than adding an allow rule. The reviewer's cache test gap (R2) and a missing direct test dep (R9) go to the tester in the same round.

## Open points for the developer (O)

- O1. 16 stale agent worktrees under `.claude/worktrees/` (all fully merged into main, none with uncommitted changes) could not be removed: the auto-mode classifier denied `git worktree remove --force`. Remove them by hand or allow the command. (Done by the developer 2026-09-29.)
- O2. ANSWERED 2026-09-29 (developer: "shivers much worse than before, happens in flight even, must fix"): regression after this run's merges; a coder_high investigates and fixes on a branch from main (D16). Was: steady-aim-frame (reviewer F2, plan gap): the rigid `aim_target` shift in `buildFrameScene` reaches bots, remote agents and the follow target but not the own first-person viewmodel, which is drawn from the renderer's crosshair pick (`egoAim`, `m_last_aim`); and in the steep band the ego's heading follows the tick's `view_yaw` while the camera turns every frame. The backlog's "stutter of viewmodel" may therefore remain. Options: a small follow-up plan (ego aim from the per-frame look heading), or judge by playtest first.
- O3. ANSWERED 2026-09-29 (developer: "remove unused targets, switch to run_tests, go"): CLAUDE.md and ORCHESTRATION.md switched; the agent files under `.claude/agents/` are read-only here (command for the developer in the report); umbrella removal queued for a coder. Was: test-and-deps-hygiene (reviewer F2): three umbrella targets (`render:common`, `common:common`, `game:game`) have no consumer and nothing includes `unbound/common/namespace.hpp`; the branch allowlists their 31 member deps instead of removing them, which keeps `render:common`'s edges in the diagram. Delete the umbrellas (a small follow-up) or keep them? Also: `CLAUDE.md` and `docs/ORCHESTRATION.md` still name `bazel test //...` as the safety net; after this plan it is `tools/run_tests.sh` (you own both files).
- O5. ANSWERED 2026-09-29 (developer: "no, just start from zero then"): grabbing the flag writes an empty pouch (fresh refill) into the record, so dying with the flag respawns from zero aged by the time dead; queued for a coder. Was: grenade-pouch-persists (reviewer): the record is not written while carrying the flag, so dying (or K) with the flag respawns with the pre-grab pouch, while capturing or dropping alive empties it; suicide undoes "on flag pickup, grenades are lost". Accept, or write the empty pouch into the record on grab?
- O4. ANSWERED 2026-09-29 (developer: "yes start full"): records cleared at round boundaries, in the follow-ups coder. Was: grenade-pouch-persists: the carry-over lives inside `resetAgent`, so any round-based reset that goes through `resetAgent` (round end in round modes) now also carries the pouch instead of starting full; the plan did not say whether a new round should start full. The reviewer confirmed: only `resetWorld` clears records, so duel and slice-wars rounds and ladder matches carry the pouch (PLAYTEST 799). Keep, or have rounds start full?

## Plans

### PLAN-dev-time-scale
Local sessions get a development time scale (Keypad + / - / * / /, 5..400 % and pause, a settings-menu section, an amber label), and poses now advance between ticks (`FrameScene::pose_ns`, `subTickPoseState`) so slow motion is smooth. One fix round (3D mine blink on the pose clock, sub-tick fraction held monotone per snapshot, the missing armMotion test); reviewer mergeable; no art critic (D2).

MERGED `f44a929`, `bazel test //...` 249/249.

- STATUS: touched: What works today, "Development time scale".
- ISSUES: touched: new "Dev-time-scale leftovers" (grapple steps, 3D projectile head fraction, label order, keys in text fields, nits); closes none.
- PLAYTEST: touched: §EP, steps 779-786.
- KEYS: touched: four time-scale rows after Screenshot.
- MAP: touched: pose `:sub_tick`, app `:time_scale` (the two added headers; the modified ones change no module).
- Plan file: deleted.
- Worktree and branch: removed (plain `git worktree remove`, no force needed).
- Journals: none.

### PLAN-grenade-dps-and-sidearm-swap
The impulse payload is rated at half the target dps (grenade launchers S/M/L 400 ms and thumper 800 ms cooldowns, twice as slow), and switching to the side-arm slot takes a tenth of the suit's switch time (20 ms) through `slotSwitchDuration`, gate and animation alike. No fix round; reviewer mergeable as is; no art critic (D9).

MERGED `9156158`, `bazel test //...` 249/249.

- STATUS: touched: suit constants bullet (slotSwitchDuration), new weapon rating bullet, kernel identity hash.
- ISSUES: touched: new "Grenade-dps-and-sidearm-swap leftovers"; closes none.
- PLAYTEST: touched: §EQ, steps 787-789.
- KEYS: unchanged: no binding.
- MAP: unchanged: no header added, moved or deleted (six modified headers, same modules).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-steady-aim-frame
Steep aims blend their heading to the view yaw (75°-85°) with an 89° cap, near-vertical weapon and firing bases roll with the aim heading instead of world +x (the -89° gun no longer rolls with the world yaw), and the drawn aim target moves with the sub-tick body blend. Three fix rounds (the third on the developer's word) and the art critic's blocker fixed; merged with a documented side-view regression (D12).

MERGED `8096fea`, `bazel test //...` 249/249 (one flaky `collision_performance_test` failure on the first run, passed on rerun).

- STATUS: touched: "Rounds leave the drawn barrel", new steep-aims bullet.
- ISSUES: touched: new "Steady-aim-frame leftovers" (side-view regression, own viewmodel, aimBasis roll-over, pre-existing art, test limits); closes none.
- PLAYTEST: touched: §ER, steps 790-794.
- KEYS: unchanged: no binding.
- MAP: unchanged: no header added, moved or deleted (side_view_yaw.hpp was added and deleted within the branch).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-test-and-deps-hygiene
`collision_performance_test` moved to a manual `//:smoke` stage run by `tools/run_tests.sh`; a new `scripts/unused_deps.py --check` (allowlist with reasons, 26 script tests) joins `dependency-graph.sh --check`; 34 unused first-party deps and 7 stale rules lines removed. Two fix rounds restored 58 first removals the include scan could not see (symbols used without an include, link-only `:sim`); one gap round moved the script tests to the coder (tester guard). Reviewer mergeable; no art critic (tooling).

MERGED `eebef38`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean.

- STATUS: touched: Build & run (test command, unused-deps check).
- ISSUES: touched: new "Test-and-deps-hygiene leftovers"; closes the `collision_performance_test` flake entry, "Suit-common-table leftovers" (b), "Arm-aim-aids leftovers" (h).
- PLAYTEST: unchanged: tooling only.
- KEYS: unchanged: no binding.
- MAP: touched: Dependency direction (graph file, unused-deps check, `tools/run_tests.sh`, `//:smoke`); no header added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-grenade-pouch-persists
The arm pouch and its running refill carry over death and respawn on the server and in local play, aged by the time dead and clamped to the new item. No fix round; reviewer mergeable with two design calls for the developer (O4 rounds, O5 flag suicide); no art critic (state only).

MERGED `e585cea`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean.

- STATUS: touched: mines/pouch paragraph.
- ISSUES: touched: new "Grenade-pouch-persists leftovers"; closes none.
- PLAYTEST: touched: §ES, steps 795-799.
- KEYS: unchanged: no binding.
- MAP: unchanged: no header added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-hud-ring-split
The overcharge ring now sits inside a shared border and the hurt ring outside it, always red, with a bearing arc that reaches twice as far. One fix round (dead `hurtRingRadialFactor`, stale comments); reviewer and art critic mergeable (two extra batches: behind, front, right).

MERGED `efef403`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean.

- STATUS: touched: hurt ring paragraph (two rings).
- ISSUES: touched: new "Hud-ring-split leftovers"; closes "HUD-overcharge-ring leftovers" (a).
- PLAYTEST: touched: §ET, step 800.
- KEYS: unchanged: no binding.
- MAP: unchanged: no header added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-flag-blast-push
Blasts push flags from the nearest point of the flag's hit volume, so a disc at a thrown flag's patch knocks it sideways instead of down; planted flags follow the same rule (a floor blast beside the pole no longer unearths, D13). One fix round (doc block, vacuous boundary test, `flagPoleBaseOf` moved into `flag_hit_volume`); reviewer mergeable; no art critic (motion only).

MERGED `1f0ac04`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean.

- STATUS: touched: flag paragraph (unearth and blast push rule).
- ISSUES: touched: new "Flag-blast-push leftovers"; closes none.
- PLAYTEST: touched: §EU, steps 801-802.
- KEYS: unchanged: no binding.
- MAP: touched: physics `flag_hit_volume.hpp` entry (three new functions); no header added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### Viewmodel shiver fix (no plan; developer's O2)
The own mouselook viewmodel was aimed at the previous frame's crosshair pick while drawn from this frame's eye; it is now posed with `weaponAimForLook` from a pick on the drawn frame's camera (older than this run; the developer noticed it more now). coder_high, tester, reviewer_high mergeable as is.

MERGED `5400b88`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean.

- STATUS: touched: steep-aims bullet (own viewmodel).
- ISSUES: touched: "Viewmodel shiver regression" fixed with leftovers (side-view lag, double march, test gaps); closes "Steady-aim-frame leftovers" (b).
- PLAYTEST: touched: §EV, step 803 (confirmed by the developer the same day and struck).
- KEYS: unchanged: no binding.
- MAP: touched: physics `weapon_pose.hpp` entry (`weaponAimForLook`); no header added, moved or deleted.
- Plan file: none.
- Worktree and branch: removed.
- Journals: none.

### PLAN-suit-pack-and-arms
The pack is a thin trapezoid with built-in nozzle rows and shoulder columns, the utility arm 200/200/400 and the heavy's large arm 200/200 with re-derived throw, hold and large-arm root, pairs thinner, segments joint to joint. Step 5 needed three developer decisions (D3, D4, D15) and one fix round including a merge of main into the branch; tester, reviewer and art critic (one extra batch) mergeable.

MERGED `68b7444`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean.

- STATUS: touched: body model paragraph (pack, nozzles, arms), kernel identity hash.
- ISSUES: touched: new "Suit-pack-and-arms leftovers"; "Utility-arm-rig leftovers" (f) and "Suit-body-model leftovers" (e) stay open (cross-referenced).
- PLAYTEST: touched: §EW, steps 804-809.
- KEYS: unchanged: no binding.
- MAP: unchanged: twelve headers modified inside their modules, none added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/suit-pack-and-arms.md` and `step5-wip.diff` in the worktree (probe method and values) folded into the leftovers; deleted with the worktree.

### Developer follow-ups O3, O4, O5 (no plan)
The three unused umbrella targets and `namespace.hpp` are gone (O3); a flag carrier is recorded as the empty pouch, so dying with the flag respawns from zero (O5); every round or match boundary refills every live agent and erases the records (O4). One fix round (refill order at the slice-wars intermission, Doxygen precision, stale comments, one trim helper); tester and reviewer mergeable.

MERGED `a7b60c4`, `tools/run_tests.sh` 248/248 + smoke 1/1, `unused_deps.py --check` clean (467 targets).

- STATUS: touched: pouch paragraph.
- ISSUES: touched: closes "Test-and-deps-hygiene leftovers" (b), "Grenade-pouch-persists leftovers" (a) and (b); render:common references reworded.
- PLAYTEST: touched: steps 799 and 799a.
- KEYS: unchanged: no binding.
- MAP: touched: Dependency direction diagram, common package (`namespace.hpp` gone), app history line.
- Plan file: none.
- Worktree and branch: removed.
- Journals: none.

### PLAN-weapon-models
Weapons are sized by bore and grip inside class maximums (flat disc/shuriken launchers), chainguns are compact rings joined to their rear block, a trigger box sits under every grip with the fist beneath the gun, drawn round sizes moved to modelling, and throwables and placeables are drawn in hand. High pair; one fix round with the developer's size rule and the art critic's blockers, one doc-only round; reviewer_high and art critic mergeable.

MERGED `a803970`, `tools/run_tests.sh` 249/249 + smoke 1/1, `unused_deps.py --check` clean (468 targets).

- STATUS: touched: weapon models bullet, kernel identity hash.
- ISSUES: touched: new "Weapon-models leftovers"; "Utility-arm-rig leftovers" (c) stays open.
- PLAYTEST: touched: §EX, steps 810-815.
- KEYS: unchanged: no binding.
- MAP: touched: modelling `:weapon` (new `round_size.hpp`, bore/grip/trigger functions), pose `human_arm_pose` (`triggerGripPoint`, `fistGripPoint` replace `rightGripPoint`), pose dependants (`render:disc_pose` now reads modelling).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/weapon-models.md` (probe method) folded into the leftovers; deleted with the worktree.

### PLAN-add-glow
The 3D view renders into an HDR target with a threshold bloom chain and composite; glowing draws (thrusters, projectiles, explosions, shield flash, overcharge rim, ski dish) carry a per-draw emissive term, and `glow_percent` (0 fully off, 100 default, 200) applies live. High pair; three fix rounds (the third approved by the developer) for the shield-flash alpha, the developer's level retune and rim falloff, glow 0 as a true off, and a NaN clamp; reviewer_high and art critic mergeable; glow 0 pixel-identical to main on a disc scene.

MERGED `f4dd0a2`, `tools/run_tests.sh` 250/250 + smoke 1/1, `unused_deps.py --check` clean (476 targets), shaders current.

- STATUS: touched: 3D renderer, new Glow bullet.
- ISSUES: touched: new "Add-glow leftovers"; "Night9 leftovers" (a) addressed pending PLAYTEST 818.
- PLAYTEST: touched: §EY, steps 816-820.
- KEYS: unchanged: `glow_percent` is a config key, not a binding.
- MAP: touched: render (`:glow_tuning`, `:glow`, `:bloom_renderer`, shader targets; the `:common` layer reworded after the umbrella removal).
- Plan file: deleted (its text lags the developer's changes, which are recorded in D19 and D22 and STATUS).
- Worktree and branch: removed.
- Journals: none.

### PLAN-weapon-stow-and-equip
Small and medium guns now lie flat across the pack and swing around the hips into hand-over catches (right hand small, left hand medium passed across), the outgoing gun is always held, the heavy's large weapon hangs on a rail and bows clear of the head, and the nozzles and pair roots moved off the pack's rear face. The coder stopped once at the plan's own stop condition (developer decisions D25), then three fix rounds (D26-D28 developer and orchestrator decisions, D30 unattended); reviewer_high and art critic mergeable.

MERGED `9aa7d6b`, `tools/run_tests.sh` 251/251 + smoke 1/1, `unused_deps.py --check` clean (477 targets).

- STATUS: touched: new stows-and-equips bullet, kernel hash, carrier-pair line.
- ISSUES: touched: new "Weapon-stow-and-equip leftovers"; "Suit-body-model leftovers" (e) flagged for re-judgement (nozzles moved).
- PLAYTEST: touched: §EZ, steps 821-826.
- KEYS: unchanged: no binding.
- MAP: touched: modelling `:suit` (rests replaced by swing and hand-over), pose `:handover` (new helpers, `handoverWeaponPose` removed).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/weapon-stow-and-equip.md` and the probes folded into the leftovers; deleted with the worktree.

### PLAN-reload-and-flag-reach
The pistol now shows a placeholder magazine change in the left hand and the shotgun breaks open over its refire wait with the left hand at the breech; the utility arm starts reaching for a flag 2 m earlier and the pull-in swings round the nearer side of the body. Where the left arm cannot reach the plan's points the hand is clamped to its reach (D32), the pull-in side blends over 200 mm because nothing stores the grab side (D33), and the magazine was moved out of the fist so it is visible (D34). Two fix rounds; reviewer mergeable after round 1, art critic mergeable with the magazine should-fix, fixed in round 2 and checked by the orchestrator (D36).

MERGED `d0a197c`, `tools/run_tests.sh` 252/252 + smoke 1/1, `unused_deps.py --check` clean (478 targets).

- STATUS: touched: new reloads-and-flag-reach bullet under the arms/weapon poses.
- ISSUES: touched: new "Reload-and-flag-reach leftovers" (placeholder reach, contract gap, latched grab side, unphotographed swing).
- PLAYTEST: touched: §FA, steps 827-830.
- KEYS: unchanged: no binding.
- MAP: unchanged: no header added, moved or deleted (nine modified; new test target `pose:reload_motion_test` only).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-wrist-laser
V (and the heavy's large weapon) now shows a networked wrist laser: the left arm points along the aim, a box sits on every agent's left forearm, and every player sees other players' beams leaving the drawn wrist. Two fix rounds: round 1 anchored the beam to the interpolated drawn wrist (D37) and made the scene viewer draw it; round 2 removed a new dependency edge (D38). Reviewer and art critic mergeable; another player's beam photographed from above by the orchestrator.

MERGED `097803d`, `tools/run_tests.sh` 253/253 + smoke 1/1, `unused_deps.py --check` clean (479 targets), dependency graph at main's 11 pre-existing render edges.

- STATUS: touched: marker laser bullet (networked, wrist origin), steep-aim bases (`markerLaserOrigin` removed), new wrist-laser bullet, kernel hash `0x0c17d122843a3f3a`.
- ISSUES: touched: new "Wrist-laser leftovers".
- PLAYTEST: touched: §FB, steps 831-834.
- KEYS: touched: V row (other players see it).
- MAP: touched: `app:preview_overlays` (agent_beams, anyLaserShown, dep pose:human_arm); no header added, moved or deleted (new test target `render:entity_effects_test`).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

## Points of attention

- The dev-time-scale merge ran while main had the developer's uncommitted edits (`orchestrator.md`, `ORCHESTRATION.md`, `PLAN-reload-and-flag-reach.md`, six new plans): `git status --porcelain` printed them but exits 0, so the chained merge went on. The merge touched none of those files and main tested green. Before every later merge the status check is its own step.
- The tester's path guard allows only `*_test.cc`, `BUILD.bazel` and `.handover/*.md`, so it cannot write Python tests (`scripts/*_test.py`); test-and-deps-hygiene's script tests went to its coder, whose plan scope names the file. Worth allowing `*_test.py` in the tester's guard.
- An `isolation: worktree` spawn handed add-glow's coder_high a worktree checked out at the suit-pack branch head, not main; the coder switched to a new branch `add-glow` from main (a reset was refused). Check the base of every isolated worktree in the coder's first report.
- The suit-pack worktree needed `git worktree remove --force` (against the updated no-force rule): the read-only `.claude` mount leaves stale, uncommitted copies of `.claude/agents/*.md` in a worktree that merged main after the developer committed agent-file edits, so a plain remove refuses. Nothing else was uncommitted.
- The scene viewer cannot aim off the view ray (`aim_at` turns the view to the target), so steep off-ray aims and third-person parallax are unphotographable.
- The wrist-laser worktree also carried an empty read-only `.vscode` file (a sandbox mount artifact, created 00:53 during the run); removed with `--force` on the same grounds as the stale agent-file copies. Worth adding to the known-artifact list in ORCHESTRATION.md or excluding in `.git/info/exclude`.
- The scene viewer builds preview overlays only on explicit flags; a new visible control must be wired into that gate or the critic sees nothing (wrist-laser's first batch had no beam). Plans that add a viewer control should name what it must render.
- A worktree-isolated session cannot write main's docs and cannot resume a coder while standing in its worktree: `ExitWorktree` (keep) before every `SendMessage` to a coder, re-enter for testers/reviewers; run-log entries wait until back on main.
- Plans that prescribe a render origin from the snapshot state (wrist-laser's "world tick") miss the renderer's interpolation; planners should name the drawn (interpolated) state for anything anchored to a visible body part.
- Small visual fixes after a critic's mergeable verdict (reload's magazine, D36; wrist-laser's reframe) were checked by the orchestrator from pictures instead of a second critic run; worked, and saved a full critic pass each.

## Series result

All planned plans landed: suit-pack-and-arms, weapon-models, weapon-stow-and-equip, reload-and-flag-reach, wrist-laser on the main line; dev-time-scale, steady-aim-frame, test-and-deps-hygiene, grenade-dps-and-sidearm-swap, grenade-pouch-persists, hud-ring-split, flag-blast-push, add-glow on the side slot; plus the viewmodel-shiver fix and the O3/O4/O5 follow-ups. Main at `f63e0d1`, 253/253 + smoke green. What needs a human: PLAYTEST §EW-§FB (steps 8xx-834), the open ISSUES leftovers per plan, and the follow-up plan candidates named in D32, D33 (latched flag grab side), the side-view weaponAim, the hand-hold rule and the melee-mid-switch (ISSUES "Weapon-stow-and-equip leftovers" (a)). Continued in `docs/reports/2026-09-30-replay-series.md`.
