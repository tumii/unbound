# PLAN-backside-cleanup: the backside series' leftover nits

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md (closing the series): the nits and stale texts the series left behind.
Concept sources: none (docs, a dead render branch, scene scripts).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The backside series closes with no stale text and no dead code: one issue closed as not a defect, one dead render branch removed, one header promise stated as asserted, one ragged Doxygen wrap fixed, and two scene scripts that describe and frame what the game does today.

## Scope

- In:
  - Close ISSUE 26-11-17-04. Its scene draws the mortar (`switch:4@500` on `sword,chaingun_s,impaler_m,pistol,mortar,railgun`), so the swing over the left shoulder is the mortar's own draw (P-ARM-06), not a tube-switch defect (planner, 2026-11-26, with the developer).
  - ISSUE 26-11-18-08: drop the dead flattened branch in `addTubeArms`.
  - ISSUE 26-10-19-04 (g), first half: `k_switch_lift`'s doc states the lift clearance that `TubeLayoutTest` asserts.
  - ISSUE 26-11-16-18 (b) and (c): the heavy's framing in `tubes_b_hand_back.sh` and the ragged wrap in `tubeSwitchPosesAt`'s Doxygen.
  - ISSUE 26-11-23-10 (a): the stale "Correct" header of `tubes_a_switch.sh`.
- Out:
  - 26-11-16-18 (a) and 26-11-17-02 (b), the heavy's specular blobs: render shading, moved to `PLAN-backside-finish`.
  - 26-11-17-02 (a), barrels through the right forearm on the hand legs: path geometry, open.
  - 26-11-23-10 (b) and (c): taste rulings for the developer.
  - 26-10-19-04 (g), second half (`measureLiftArmClearance` re-derives the lift weight): code, open.
  - 26-11-26-02, the disc sight block: needs a measurement, open.
  - 26-11-17-12, gun against gun: needs the developer's direction (see the umbrella `PLAN-backside-handover`, 9d).

## Current state

- `unbound/modelling/suit/hold_table.hpp` lines 95–96 carry the plain comment `// ISSUE 26-11-17-04 Heavy's large gun swings up into a block above the left shoulder during a tube` / `// switch` above `struct HoldKey`. It is the issue's only code link. The other links are in `docs/plans/PLAN-backside-handover.md` (planner-owned; already updated) and in `docs/reports/` (history, not checked).
- `src/unbound/render/entity_effects.cpp` `addTubeArms`, from line 1382:
  - Both `AuxArmStyle` cases `continue` inside the `if (mesh)` switch, so the tail after it runs only for the capsule and body models, where `mesh` is false.
  - The tail calls `tubeDrawSegments(curve, mesh)`. `tubeDrawSegments`' Doxygen (entity_effects.hpp:976–992) says: "`flatten` false: every piece round, both `r`". So `round` is always true there, and the `addOrientedEllipticCylinder` branch cannot run.
  - The line `// ISSUE 26-11-18-08 capsule tube tail: mesh is always false here, flattened branch dead` sits above the tail.
- `src/unbound/animation/arm_rig.hpp` lines 146–149 (`armKeyframeDirections`, the `k_switch_lift` bullet): "clear of the stowed guns' swing (measured by `tools/arm_layout --tubes --report`, not promised)". Yet `tube_switch_test.cc` `TubeLayoutTest` asserts `measureLiftArmClearance(...).inside_ms <= k_switch_lift_inside_max_ms` and `.return_mm >= 0` for every suit, slot and gun.
- `src/unbound/animation/tube_switch.hpp` lines 254–256 at 6301cc5 (`tubeSwitchPosesAt` Doxygen) wrap as "(anchors, or muzzle face centres on the muzzle-" / "driven legs; end" / "tangents along the first and last leg: ...".
- `tools/scene_viewer/scenes/tubes_a_switch.sh` header (lines 4–16) still says stowed guns "point straight back from the pack with its grip to the right", the left tube holds "the barrel", and the utility arm "lifts over the right shoulder".
- `tools/scene_viewer/scenes/tubes_b_hand_back.sh` uses the same three views for every suit. Its `back` view is `-300,-1900,1300` looking at `-100,0,1000`. On the heavy the mortar on the large carrier (left of the back) hides the gun, and the helmet (top at 2140 mm above the feet; `suitCoreBody(k_heavy)` `k_head` ellipsoid at `a.up` 2020 + `half_extents.up` 120, probe large-lift-2) is cut off at the top.

## Design

- No behaviour change anywhere. The edits are a comment line, a dead branch, Doxygen and two shell scripts.
- `entity_effects.cpp` tail:
  - call `tubeDrawSegments(curve, false)`;
  - draw every piece with `addOrientedCylinder(middle, axis, segment.half_width_mm, length * 0.5, armor_color)`;
  - delete the `round` test, the `addOrientedEllipticCylinder` call in the tail (the one in the `k_striped_tube` case stays) and the ISSUE comment line.

  The capsule and body pictures are unchanged, because the removed branch never ran.
- `arm_rig.hpp`, the `k_switch_lift` bullet's last clause becomes: "clear of the stowed guns' swing: a switching gun is inside the turning arm for at most `k_switch_lift_inside_max_ms` samples of a switch and the arm's turn back clears it (`measureLiftArmClearance`, animation/tube_layout.hpp; asserted on the shipped rows)".
- `tube_switch.hpp`: rewrap the three lines to "(anchors, or muzzle face centres on the muzzle-driven legs; end tangents along the first and last leg: ...)". Only the line breaks change, within the 100-column limit.
- `tubes_a_switch.sh`, header lines 8–16, "Correct:" paragraph, describing today's motion:
  - at rest every stowed gun lies across the pack, barrel left, grip back, held at both end faces by two tubes from the ridge, each hooked over the gun's upper edge in a flat U;
  - drawing, the gun slides off its stow, swings about its right end to point back and tilts down beside the right hip (300 to 350), where the right hand takes it at 350 and brings it up to the aim (450);
  - on the second switch the outgoing gun goes from the right hand to the left hand in front of the chest (820), which leads it by its muzzle down to the left hip (900). There the left tube takes the muzzle and swings the gun back onto its stow (950), while the right tube reaches for its grip on the stow. Meanwhile the incoming gun runs the right-hand path;
  - during each switch the utility arm lifts its hand segment level, pointing back;
  - in mesh mode the tubes carry three glowing stripes.

  The "Wrong:" line stays. Remove the `# ISSUE 26-11-23-10` line from the script's top only if criterion 5 makes the whole issue closed. It does not ((b) and (c) remain), so that line stays.
- `tubes_b_hand_back.sh`:
  - Replace the fixed `views` array with a per-suit choice: light and medium keep today's three views; the heavy uses `front_left:-1300,1300,1600:-150,0,1250`, `left:-2100,200,1500:-150,0,1250` and `back_right:700,-2000,1600:0,0,1250`.
  - The back camera moves right of the mortar, and every heavy view looks 250 mm higher from about 0.2 m further out, so the helmet stays in frame.
  - Keep the shot list and the loadouts.
  - In the header, name the heavy's view names.
  - Its `# ISSUE 26-11-16-18` line stays, because (a) remains open, moved to `PLAN-backside-finish`.

### Public API sketch

No declaration changes. Doxygen changes are quoted under Design.

### Blast radius

| file | target | rdeps |
|---|---|---|
| `unbound/modelling/suit/hold_table.hpp` (comment only) | `//unbound/modelling:hold_table` | 523 of 1641 |
| `src/unbound/animation/arm_rig.hpp` (Doxygen only) | `//src/unbound/animation:arm_rig` | 194 |
| `src/unbound/animation/tube_switch.hpp` (Doxygen only) | `//src/unbound/animation:tube_switch` | 189 |
| `src/unbound/render/entity_effects.cpp` | `//src/unbound/render:entity_effects` | 23 |
| two scene scripts | none | 0 |

- `hold_table.hpp` is included by a third of the tree, so its one-comment edit is step 1 on its own.
- The two animation headers share step 3, so the tree rebuilds once for them.
- Size: 6 files plus 2 issue deletions, 3 modules, about 20 coder turns.

### Derived data

None. No table, layout, map, snapshot or kernel changes. The removed branch never ran, so no picture changes.

## Acceptance criteria

1. `docs/issues/nit-26-11-17-04-heavy-large-gun-switch-swing.md` and `docs/issues/low-26-11-18-08-tube-arm-capsule-tail-dead-branch.md` are deleted. `grep -rn '26-11-17-04\|26-11-18-08' src unbound tools docs/STATUS.md docs/status docs/PLAYTEST.md docs/issues` finds nothing. `python3 scripts/check_docs_refs.py --check` passes.
2. `addTubeArms`' tail calls `tubeDrawSegments(curve, false)`, has no `addOrientedEllipticCylinder` call and no `round` variable. The capsule and body models' tubes look the same: `tools/scene_viewer/scenes/tubes_a_switch.sh` with `--suit-model body` gives PNGs on `main` and on the branch whose pixel diff is zero, or which the art critic finds identical. The reviewer or the art critic runs both binaries.
3. `arm_rig.hpp`'s `k_switch_lift` bullet carries the sentence from Design and no "not promised".
4. `tube_switch.hpp` has no line ending in "muzzle-", and the `tubeSwitchPosesAt` paragraph's words are unchanged (`git diff --word-diff` shows only the joined "muzzle-driven").
5. `tubes_a_switch.sh`'s header contains none of "point straight back", "on the barrel", "by the barrel" or "over the right shoulder", and carries the "Correct:" paragraph from Design.
6. `tubes_b_hand_back.sh` gives the heavy the three views from Design and keeps light and medium as today. On the heavy, the art critic confirms that the helmet is in frame in every view and that the back view shows the gun at 900 to 960, not hidden by the mortar.
7. `tools/run_tests.sh` is green.

## Test contract

No public behaviour changes, so the tester adds nothing. The existing suites (`tube_switch_test`, `entity_effects_test`, `arm_layout_test`) must stay green. Do not add a test that pins scene-script text or camera numbers.

## Playtest steps

None new. P-ARM-63 and P-ARM-05 cover the scenes' motion.

## Sequencing

1. **`modelling: drop the 26-11-17-04 comment`.** Delete hold_table.hpp lines 95–96 and the issue file. `bazel build //...` (this rebuilds about 520 targets once).
2. **`render: tube tail draws round pieces only`.** Make the entity_effects.cpp tail change, remove its ISSUE line and delete the issue 26-11-18-08 file.
3. **`animation: lift clearance promise and a rewrapped switch doc`.** Edit arm_rig.hpp and tube_switch.hpp (Doxygen only).
4. **`tools: tube scene headers and heavy framing`.** Edit both scripts.
5. Run `python3 scripts/check_docs_refs.py --check` and `tools/run_tests.sh`.

Start after `PLAN-backside-handover-tubes` has merged: it edits `tube_switch.hpp`, and the new header text describes its right-tube rule. The plan can run in parallel with `PLAN-backside-slide-rows` (disjoint files), but not with `PLAN-backside-finish` if that plan edits `entity_effects.cpp`.

After the merge the orchestrator trims the issue files:
- 26-11-16-18: (b) and (c) are done, (a) moves to `PLAN-backside-finish`;
- 26-11-23-10: (a) is done;
- 26-10-19-04: (g)'s first sentence is done.

## Open questions

None.

## Ready checklist (planner)

- [x] No declaration changes; Doxygen changes quoted.
- [x] Every claim cited from the file and line read for this plan.
- [x] No geometry premise (camera framing is judged by the art critic, criterion 6).
- [x] Issue IDs exist; no new playtest step; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the 523-target header edit is a step of its own.
- [x] Presentation and docs only; simulation untouched.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
