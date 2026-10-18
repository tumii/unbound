# 2026-10-18 modelling intervention series

Next: D15, O5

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

## Open points (for the developer)

- O1: no `docs/reports/` file records a debt-critic run; one is offered (say the word and it runs alongside the series).
- O2: PLAN-review-cameras section E edits `.claude/agents/{orchestrator,art-critic,planner}.md` (exact replacements in the plan, section E); `.claude/` is read-only in this session, so they are yours to apply.
- O3: the model viewer's "body colour" (the player colour) only tints accents (visor dots, chevrons, pack struts, nameplate); the suit's main colour stays near-black. The art critic reads that as a field promising more than it does: rename the field, or make the player colour dominate the suit (colour-role question). Answered: the suit's base should rather show the team colour (CORE, DEEP; teams 3 and 4 have no palette yet and could get a brighter base); scheme changes are out of scope for this run. Folded into issue 26-10-18-08 (c).

- O4: PLAN-hold-aim-fire accepts 458 view-cover residuals (`k_hold_cover_residuals`), almost all hand and large guns looking down at -45..-89 with cover up to 0.48; the plan spoke of "edge-case residuals". Accept the count, or ask for a hold pass that weighs looking down (and the crosshair, issue 26-09-28-16 (c)).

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

## Points of attention
