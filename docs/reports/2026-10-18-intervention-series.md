# 2026-10-18 modelling intervention series

Next: D20, O8

Scope: the four plans of the modelling intervention, in the order the plans fix: PLAN-review-cameras, PLAN-model-viewer, PLAN-hold-aim-fire (High pair), PLAN-core-tube-arms.

## Decisions (taken without the developer)

- D1: the plans run one after another (each later plan builds on the previous one's tools or tables), so only one coder is live at a time.
- D2: the orchestrator shoots 1280x720 only, plus 1920x1080 for HUD and menu elements, from now on (PLAN-review-cameras section E), ahead of the agent-file edits in O2.
- D3: PLAN-review-cameras' debug-spectate leaf lives in `//src/unbound/shell:debug_spectate` (the F5 logic moved from `app/main.cpp` to shell since the plan was written; shell may not depend on app).
- D4: accepted unplanned choices in that leaf: the keypad loadout picks (KP7-9) are off in debug spectate, the sound listener stays on the ego, the no-input route keeps the live input tick and also clears jump/fire/throw/switch/reload intents.
- D5: scene viewer `--agent yaw=`/`pitch=` now hold until that agent's first `look` (before, the input's zero view overwrote them on tick 0); this changes scenes that set `yaw=` with neither `look` nor `aim_at`.
- D6: PLAN-model-viewer: a model shot draws no nameplate, health bar or flag marker, and the default camera and the page's side presets are pulled back so the heavy's overhead item and a carried flag fit (the plan's 0,3000,1300 default cropped them); the art critic asked for both.
- D7: PLAN-model-viewer keeps three unplanned choices: `renderModelShot` takes a timeout (testable), `runAndWait` resets SIGCHLD for the call (the panel's `spawnSelf` ignores it; zombie side effect filed), and the spec has no team field.
- D8: PLAN-hold-aim-fire's fire smoke fires from a resting shooter; the 1.5-2.5 mm offset of a vertically moving shooter is the fire-origin read-order question of issue 26-09-03-22, which the plan leaves open.
- D9: `tools/arm_layout` (testonly) may depend on `game`, `kinematics` and `state`; the edges are added to `scripts/dependency_rules.txt` deliberately.
- D10: PLAN-hold-aim-fire keeps unplanned choices: the hold search starts at 80 mm / 8 deg steps; the ball launcher (dev tool) stays outside the hold rules (main's reach rules already excluded it); `weaponGripPoint` is the trigger-box centre and takes the carrier; `HoldKey` has no end extension (the utility arm reaches every key); the steady intervals were re-searched on the new holds.
- D11: the keys moved by hand after the search stay; the residual list is regenerated from the shipped rows and the header names the hand-moved keys, instead of folding the body-motion promises into the search.
- D12: the heavy impalers' 14 hard samples get one bounded remedy attempt in fix round 1 (the plan's grip-point or mount-shape change); whatever remains merges as a documented exception with an issue file and goes to the developer as an open point.
- D13: the art critic's last PLAN-hold-aim-fire blocker (large impalers through the helmet at -80/-85) is a projection seen from the right-hand side camera; a top shot shows the gun clear of the helmet (`r1/confirm` shots), matching the reviewer's geometry; not a clip.
- D14: PLAN-hold-aim-fire removes `firingPoint` and `FiringMount` instead of changing them (every non-throw mount had become the same held-gun expression); `throwOrigin` keeps main's throw formula.
- D15: PLAN-core-tube-arms: an interrupted switch restarts the outgoing gun from its held pose (the header's wording) instead of the plan's continuation; continuing would add state to `AgentPresentation`, which replays carry. Filed as an issue, the header links it.
- D16: PLAN-core-tube-arms: the idle utility arm clips the rear-pointing stows on light and medium; fix round 1 changes the idle arm pose, not the stows (the developer chose the stow orientation).
- D17: PLAN-core-tube-arms: the search refines only the swing, hand-over and take-over anchors (not the directions, tube bases or rest ends the plan names); the header is corrected and the rest filed.
- D18: PLAN-core-tube-arms: take_over stays at shoulder height so the gun anchor keeps under 20 mm per ms at pitch +-60 (criterion 2); the one-frame first-person flash of the left hand there is filed. The outgoing left tube end at up to 54 mm per ms is inherent to the plan's hand_back and 50 ms leg and is filed.
- D19: with PLAN-core-tube-arms merged, the plans the developer marked superseded by it (PLAN-weapon-handover, PLAN-link-mesh, PLAN-arm-actions) are deleted; git keeps them.

## Open points (for the developer)

- O1: no `docs/reports/` file records a debt-critic run; one is offered (say the word and it runs alongside the series).
- O2: PLAN-review-cameras section E edits `.claude/agents/{orchestrator,art-critic,planner}.md` (exact replacements in the plan, section E); `.claude/` is read-only in this session, so they are yours to apply.
- O3: the model viewer's "body colour" (the player colour) only tints accents (visor dots, chevrons, pack struts, nameplate); the suit's main colour stays near-black. The art critic reads that as a field promising more than it does: rename the field, or make the player colour dominate the suit (colour-role question). Answered: the suit's base should rather show the team colour (CORE, DEEP; teams 3 and 4 have no palette yet and could get a brighter base); scheme changes are out of scope for this run. Folded into issue 26-10-18-08 (c).

- O4: PLAN-hold-aim-fire accepts 458 view-cover residuals (`k_hold_cover_residuals`), almost all hand and large guns looking down at -45..-89 with cover up to 0.48; the plan spoke of "edge-case residuals". Accept the count, or ask for a hold pass that weighs looking down (and the crosshair, issue 26-09-28-16 (c)).

- O5: PLAN-core-tube-arms: the plan's `low-26-10-12-08` ("pair-switch hand snap") is a wrong ID; that file is the left-hand steady release. Planner: check plan references against `ls docs/issues` when drafting.
- O6: PLAN-core-tube-arms: plan text contradictions the coder resolved (stow `up = +right` vs grip right; `swing_back` as a plain mirror; criterion 3's "hand on the grip" vs the left hand at the frontal upper point; the API sketch's destination duration vs criterion 1); for the planner when the tube plan is revisited.
- O7: PLAN-core-tube-arms: the attached left tube now runs straight along the barrel (the plan's Design: "tangent along the gun's axis"), which conflicts with the Goal's "curling into a U around the stowed gun"; the art critic reads the straight rod as a rail. Filed; the planner picks which wins.

## Plans

### PLAN-review-cameras
The scene viewer gained a placed look-at camera (body, world or another agent's frame), per-agent colours and `pitch=`; F5 in play is now a local debug spectate on the spectator camera set and HUD while the body keeps playing. One fix round (a dangling followed-agent pointer that hit every spectator follow, the ego's body hidden and its aim taken from the followed agent in debug spectate, a one-frame route lag) plus the tester's contract-gap pass; the five canned viewer shots compared stay byte-identical to main. F5 itself is unphotographed (P-HUD-14, P-HUD-15).
MERGED ec383a9, 406 tests + smoke.
Updates: STATUS touched (cameras, debug spectate, join funnel, scene viewer; trimmed to the cap); issues touched (26-09-03-15, -03-17, -16-09 trimmed; 26-10-18-02..05 filed); PLAYTEST touched (P-HUD-14, -15; stale "F5 fly" wording); KEYS touched (F5, keypad note); MAP touched (render `look_at.hpp`, shell `debug_spectate`); ORCHESTRATION touched (shot sizes); plan deleted; worktree and branch removed; journals unchanged (none).

### PLAN-model-viewer
The configure page has a "model" tab that renders one suit through the client's new `--model-shot` mode; the scene viewer shares the extracted offscreen renderer, and its five canned shots stay byte-identical. Two fix rounds: round 1 removed duplicated aim and tick constants, a crash on near-coincident camera points, and in-match overlays (nameplate, flag markers) leaking into shots; round 2 set the art critic's rendered and checked camera numbers after round 1's reframing over-corrected. The browser page itself is unphotographed (P-CFG-16, P-CFG-17).
MERGED cff8adf, 410 tests + smoke.
Updates: STATUS touched (browser panel tabs; trimmed to the cap); issues touched (26-10-18-06..08 filed, 26-09-15-07 (d) added); PLAYTEST touched (P-CFG-16, -17); KEYS unchanged (no bindings); MAP touched (world `flat_map`, serve `model_shot_spec`, app `offscreen_renderer`/`model_shot`/`launch`, platform `runAndWait`); plan deleted; worktree and branch removed; journals unchanged (none).

### PLAN-hold-aim-fire
Every gun is held by a per-suit hold table (grip, barrel and elbow hint per hold class at 7 key pitches); the right hand grips at every pitch, rounds and grapple casts leave the held gun's drawn muzzle, and a first-person view-cover metric judges the holds. One fix round (held right axis made horizontal, stale residual list regenerated, the heavy's large-carrier crossbows re-held until no hard failure remains, dead firing-mount API removed) plus a headers-and-tests-only contract-gap pass; the art critic's last blocker was a camera projection (D13). Rounds from a vertically moving shooter still leave 1.5-2.5 mm off the muzzle (issue 26-09-03-22); host-and-client muzzles are unphotographed (P-WPN-29).
MERGED 2c3c4fb, 414 tests + smoke.
Updates: STATUS touched (modelling, aim, look rig, utility arm, hands bullets; trimmed to the cap); issues touched (26-10-18-09..15 filed with links; 26-09-28-16 extended; 26-09-28-03, -30-11, -10-05-04, -10-06-05, -10-12-08 trimmed; the 11 closed issues' leftovers re-filed in -13, -14, -09); PLAYTEST touched (P-ARM-22 rewritten, P-ARM-03, P-ARM-07 reworded, P-WPN-28, -29 added); KEYS unchanged (no bindings); MAP touched (modelling `hold_table`, `steady_pitch`, `suit_geometry`; kinematics `weapon_pose`; animation `view_cover`, `human_arm_pose`, `held_arm_model`; tools `search --hold`); plan deleted; worktree and branch removed; journals folded (coder's notes on the rail grip end and the hand-moved keys are in the code and STATUS) and deleted.

### PLAN-core-tube-arms
CORE-style tubes from the pack's sides replace the carrier pairs: stowed guns point straight back, a switch runs right tube, right hand / right hand, left hand, left tube, and the utility arm lifts during it and now stands its hand segment up at rest on light and medium to clear the stows (D16). Two fix rounds (round 1: gun anchors under 20 mm per ms, tube clearance measured, heavy tubes off the large gun, idle arm, tube release, continuous stripes; round 2: an unused dep, dead helpers, two headers' wording); the interrupted switch, the outgoing left tube end speed, tube clearance and the straight-rod look are filed (D15, D18, O7). The heavy's waist path is promised clear by 3.6 mm in the model but looked like a graze from one low camera (P-ARM-23).
MERGED 9bc27ae, 414 tests + smoke.
Updates: STATUS touched (tube arms bullet rewritten, utility arm, modelling; trimmed to the cap); issues touched (26-10-19-00..06 filed with links; 26-09-28-10 deleted; 26-10-13-02, -09-29-11, -10-10-01 rewritten and linked; -09-15-06, -09-15-09, -10-05-01, -10-06-04, -10-01-15, -09-29-01, -09-29-03, -09-07-07, -10-12-02, -09-27-00, -10-18-10, -10-18-13 trimmed of pair items; the coder deleted -10-12-09 and -10-13-01); PLAYTEST touched (P-ARM-05 and P-ARM-23 replaced by the tube steps); KEYS unchanged (no bindings); MAP touched (modelling `tube_arms`; animation `large_arm_pose`, `tube_switch`, `tube_layout`, `weapon_blend`; tools `search --tubes`); plan deleted, with the three it superseded (D19); worktree and branch removed; journals folded (the coder's anchor, grip and `swing_back` notes are in the headers) and deleted with the worktree.

## Points of attention

- Agent reports go missing: a hand-back often never arrives even when the notice says it was delivered; the hold-aim-fire round-1 report cost three hours of waiting while the coder had long finished. When an agent stops without a report, read its branch (`git log`, `git status`) and run the gate at once; every brief now asks for the full report in the final message, and from then on every report arrived.
- Testers skip the plan's matrix and smoke tests unless the brief names the plan's test contract as a must-write list; with that line the first pass delivers them.
- Plans that both draw a picture and pin a measured promise conflict at their edges: the tube plan wanted a U curl and a tangent along the gun, a 20 mm per ms bound and a fixed 50 ms barrel-up leg. Planners should check each Design sentence against the numbers before `ready`; plan issue IDs should be checked against `ls docs/issues` (O5).
- Scene viewer: times off the 10 ms tick write nothing and exit 0 (issue 26-10-18-13); arm-slot guns need `switch:5`; a chaingun L fire shot must wait out the 750 ms spin-up; `--camera side` stands on the right, so a left or top shot settles clipping questions (D13). The first tube batch lost half its frames to off-tick times before I checked the count.
- A coder told to keep a promise it cannot keep weakens the test into a log line; the reviewer caught both cases. Briefs should say "stop and report numbers; do not weaken" for any asserted promise the plan touches.
- `.git/config.lock` stays stale; worktree removal and branch deletion still succeed.
