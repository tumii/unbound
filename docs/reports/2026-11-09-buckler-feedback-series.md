Next: D7, O4

# Buckler feedback series

Plans: `PLAN-buckler-block-event` and `PLAN-buckler-shot-drop` (both Pair normal, run in parallel, disjoint files in `physics`), then `PLAN-melee-toggle` (Pair low).
Continued with the block feedback plans: `PLAN-buckler-break-stamp` (low) and `PLAN-buckler-block-marker` (normal) in parallel, then `PLAN-buckler-block-flash` (low, after break-stamp) and `PLAN-buckler-block-sounds` (low, after marker).

## Decisions (D)

- D1. No art critic for any of the three: block-event changes nothing on screen, shot-drop is a sim rule with no render change, melee-toggle is an input option. Their visible checks are the playtest steps.
- D2. Shot-drop's tester round (commit proof in the same-tick and smoke tests, inline comments removed) was judged from the diff by the orchestrator, without a second reviewer run.
- D3. Block-event's criterion "an own disc blast at the feet while looking down gives a `BucklerBlockEvent`" can no longer be reached by firing, since shot-drop (merged first) drops the buckler on the wielder's own shot. The tester covers own-splash attribution at the emitter level instead. P-WPN-69's disc-jump-under-the-buckler line was deleted for the same reason.
- D4. No art critic for block-marker: the scene viewer has no hit-confirmation path and cannot draw the hit marker, so the blue X is unphotographed; P-HUD-37 is its visual check.
- D5. Block-marker's round-1 fix (drawHitMarker now draws in its `color` argument; `color.hpp` include and dep) was judged from the diff by the orchestrator, without a second reviewer run.
- D6. Block-flash: the round-1 fix replaced the first-person view dome's 18 flat bands with one per-fragment ramp (a shader branch), going beyond the plan's file list, to clear the art critic's ring blocker; round 2 only recompiled the stale checked-in `entity.frag.spv`. Issue 26-11-07-03 item (a) closed with it.

## Open points (O)

- O1. The dome flash, marker and sounds are merged; PLAN-buckler-block-net (`NetEventKind::k_buckler_block` carrying `dropped`, `HitConfirmData::blocked`, joiner and replay sounds) is still to be planned. Its outline is in the deleted plans' "Out of scope / follow-ups" (`git show f4b448a^2:docs/plans/PLAN-buckler-block-flash.md`, `cb0db4b^2:docs/plans/PLAN-buckler-block-sounds.md`).
- O2. The `KeyMapper` class Doxygen in `src/unbound/input/keymap.hpp` reads run-on after the formatter reflowed the toggle rule (item (1) starts mid-line, one verbless sentence). Content is complete; a hand tidy is optional, not filed.
- O3. Art-critic taste items on the flash for the developer: the break pop is the block flash brighter and shorter, same shape and colour, and in third person under a chaingun stream the dome is already bright just before the break; the break dome washes the wielder to cyan for about 80 ms; the first-person break tint covers about 55% of the periphery for 150 ms (maybe dimmable for competitive play); the projector over the fist, the biggest shell in first person, never flares (out of scope by plan). P-WPN-73 asks the lengths question.

## Plans

### PLAN-buckler-shot-drop

Every round fired, arm release or grapple cast drops a raised buckler and restarts its 700 ms melee cooldown. One coder pass, one tester pass and one tester fix round from the review (verdict mergeable); the coder also rewrote the pistol reload-retract test, which the plan did not name. The tester's throw-sequence contract gap in `arm_step.hpp` is pre-existing and filed as ISSUE 26-11-09-08.

MERGED 40aecfc (644 unit + 2 smoke).
- touched: STATUS weapons bullet (buckler); PLAYTEST P-WPN-68 rewritten, P-WPN-69 disc-jump line deleted, P-WPN-72 added; issue 26-11-07-02 reduced to item (b), renamed, code link retitled.
- unchanged: KEYS (no binding), MAP (no new header), journals (none).
- plan file deleted; worktree and branch removed at series end.

### PLAN-buckler-block-event

Every damage instance a raised buckler absorbs now raises a `BucklerBlockEvent` and stamps the wielder's presentation; nothing consumes it yet. One coder pass and one tester pass; review round 1 had no code defect but sent five test items to the tester (two-event disc order, own splash at emitter level per D3, every suit, positive controls, full determinism check) and one shadowed name to the coder; the re-review found the 500/496 blast gap to be the reference run's shield clamp, not the emitter, and the false test comment was corrected.

MERGED 20ebf43 (645 unit + 2 smoke).
- touched: STATUS weapons bullet (buckler; also trimmed to stay under the 45 KB cap).
- unchanged: PLAYTEST (nothing visible), KEYS (no binding), MAP (no new header), issues (none filed or closed), journals (none).
- plan file deleted (follow-ups in O1); worktree and branch removed at series end.

### PLAN-melee-toggle

Input setting `melee_deploy_toggle` (default off): the melee key toggles the buckler and speed lance, and the latch clears when the sim drops the weapon. One coder_low pass, one tester pass, review mergeable with one Doxygen nit (O2); no fix round. The reviewer confirmed that the setting reaches the mapper at runtime through the shell, which the tester had doubted.

MERGED 96b508e (645 unit + 2 smoke).
- touched: KEYS melee row; PLAYTEST P-CFG-38 added.
- unchanged: STATUS (input toggles live in KEYS), MAP (no new header), issues (none), journals (none).
- plan file deleted; worktree and branch removed at series end.

### PLAN-buckler-break-stamp

`AgentPresentation::last_buckler_break` is stamped on the step a `BucklerBlockEvent` with `dropped` lands and cleared on spawn hold, from `PresentationSample::buckler_broke` set in `stepWorld`; nothing draws it yet. One coder pass, one tester pass, reviewer_low mergeable with three test nits (an energy literal in the kill-on-break setup, only the default suit in the sample tests, trailing inline comments).
MERGED 30a324e, 645 unit + 2 smoke.
Update: STATUS touched (buckler bullet); issues unchanged (none filed or closed); PLAYTEST unchanged (nothing visible; block-flash carries it); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

### PLAN-buckler-block-marker

On a tick whose only hit on another agent the buckler absorbed whole, the attacker's hit-marker X draws in the buckler's colour (local play and listen host). Review round 1 found `drawHitMarker` ignoring its new colour argument (an X still red); fixed and judged from the diff (D5). No art critic (D4).
MERGED 917546b, 646 unit + 2 smoke.
Update: STATUS touched (buckler bullet, hit marker); issues unchanged; PLAYTEST touched (P-HUD-37 added, P-WPN-69 setup note); KEYS unchanged; MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### PLAN-buckler-block-sounds

A buckler block plays a short falling ping per wielder per tick (centred for the wielder, placed for others), and a tick whose only hit by the local agent was blocked plays a lower "blocked" cue in place of the hit duo; local play and listen host only. One coder pass, one tester pass (one allowlist line back to the coder), reviewer_low mergeable with no defects; the reviewer read only the size of the unit-test diffs, not each contract bullet.
MERGED cb0db4b, 647 unit + 2 smoke.
Update: STATUS touched (Audio, buckler bullet); issues unchanged; PLAYTEST touched (P-AUD-17 added, P-WPN-69 setup note); KEYS unchanged; MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### PLAN-buckler-block-flash

The buckler dome flares for 400 ms on each block and pops brighter for 150 ms on the breaking block although the buckler is down, in 3D outside, first person and 2D. Coder, tester, reviewer_low mergeable; art critic blocked on hard rings in the first-person tint (the flat 5-degree bands times the flash gain) and a one-tick-late shot timing. Round 1 replaced the bands with a per-fragment ramp (D6) but left the checked-in `.spv` stale, so the second batch still showed four bands; round 2 recompiled it. Tester follow-up pinned the CPU ramp; re-review and re-critique both mergeable. Pictures in `generated/sv/buckler-block-flash/r3/`.
MERGED f4b448a, 649 unit + 2 smoke.
Update: STATUS touched (buckler bullet: flash, first-person ramp); issues touched (26-11-07-03 item (a) closed by the coder, items (b) and (c) extended with the reviewer's two nits; low-26-10-12-01 extended with the view-dome draw gap; low-26-11-09-09 filed: a blocked round's tracer runs through the dome); PLAYTEST touched (P-WPN-73 added, P-WPN-69 setup note); KEYS unchanged; MAP touched (render `buckler_flash.hpp`, `addTranslucentHemisphereRamp`); plan deleted; worktree and branch removed; no journals.

## Points of attention

- A plan's criterion can be overtaken by a sibling plan in the same series: block-event's own-splash scenario became unreachable once shot-drop merged (D3). The planner could cross-check sibling plans' criteria when writing a series meant to run in parallel.
- Testers miss criteria that sit in "Acceptance criteria" but not in the "Test contract" list (block-event's two-event disc, own splash, every suit); the reviewer caught all three. Briefing the tester with both sections as the must-write list would save a round.
- `FrameInputs::keymap_settings` versus `ControlsContext::keymap_settings` misled the tester; both are real, the shell copies one into the other.
- STATUS sat at its 45 KB cap before the series; every new behaviour now needs an equal trim elsewhere.
- A shader edit is invisible until `tools/shaders/recompile.sh` regenerates the checked-in `.spv`, and no merge gate runs `recompile.sh --check`: a coder without a display cannot see it, and the tests stay green. Adding `--check` to the gate (or to `tools/run_tests.sh`) would have saved a round.
- The scene viewer's shot at m ms draws world tick m+10; the plan's "T-10" baseline shot therefore landed on the event. Plans that time shots from a trace should subtract 20, not 10, for the last pre-event frame.
- The art critic found what reviewer and tester could not (pixels excluded by the plan); both block-marker's ignored colour argument and block-flash's stale shader passed a green suite.
- Two sibling plans' test smokes needed the same `unused_deps_allow.txt` link line for `physics:sim`; a planner hint ("a smoke that calls `stepWorld` needs this allow line") would spare the coder a resume.
