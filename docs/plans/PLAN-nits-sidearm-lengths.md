# PLAN-nits-sidearm-lengths: 23 cm side arms, 13 cm wrist crossbow arms

Status: ready (on the developer's word, without a planner probe; see "Brief for the orchestrator")
Pair: normal (developer's choice)
Backlog source: docs/backlog/some-additional-nits.md:
> * shorten the pistol to 23cm, other sidearms may be affected (also shortened since none shall be longer)
> * increase the lengths of the wrist crossbow arms to 13cm each

Developer decisions (planning session): its own plan, pair normal; "Let the orchestrator do the side arm -- mark ready and brief it".
Planner decisions, recorded for veto:
- The side-arm class length is 23 cm, so every gun on it (pistol, shotgun, ball launcher, both wrist crossbows) is 23 cm long; the thumper (22 cm) is unchanged.
- "Each wrist crossbow arm 13 cm" is each half-limb, hinge to tip; the open bar is then 26 cm across.
- The 23 cm limit is on the gun body. Folded, a 13 cm arm lies along the 23 cm spine from a hinge at its centre and reaches 15 mm past each spine end. So the folded crossbow is 26 cm long: longer than the pistol, still shorter than today's 31.2 cm side arms.

Concept sources: `guidance/unbound - weapons - public summary.csv` (the side-arm and wrist-crossbow rows name no lengths); no deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Brief for the orchestrator

- This plan changes sim-visible geometry. Muzzles follow the gun box (`heldGunMuzzleAnchor`), so the kernel hash changes. The hold table's side-arm rows may need `tools/arm_layout search --hold --class side` re-run per suit.
- The planner could not measure relation margins: that needs the code change. Step 1 is the probe:
  - change the three numbers;
  - run the relation tests listed under "Derived data";
  - report each failing test with its measured violation.
- Stop rule: if a relation test fails and step 2's hold re-search does not fix it, the coder stops and reports. Changing a body or stow number is a developer decision, not part of this plan. Most likely candidates: the open 26 cm crossbow bar against the body or the other hand, and the folded 15 mm overhang against a stow.
- Expected: clearances mostly gain room (every side arm gets 8 cm shorter). The risk is the open crossbow bar, 26 cm wide where today's is 15.6 cm.
- The three planner decisions above are not the developer's words; if the developer vetoes one, the plan's numbers change accordingly.

## Goal

Side arms read as small guns next to the 40-60 cm main weapons, and the wrist crossbow reads as a crossbow (arms as long as half its body).

## Scope

- In:
  1. `weaponClassTarget(k_side_arm).forward` 156 -> 115 mm (half extents): 23 cm side arms.
  2. `detail::impalerLimbHalfSpan` for one bar (the wrist crossbows): 65 mm (a half-limb spans `2 * 65` = 130 mm hinge to tip), no longer `pistol.forward / 4`.
  3. The folded wrist crossbow's envelope and box follow the overhang (Design); the static_asserts are restated.
  4. Hold rows (step 2, only if needed); kernel hash re-pinned.
- Out: every other class length, the thumper, magazines and trigger boxes, the impalers' limbs, the speed lance, melee.

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp` (`//unbound/modelling:weapon`, 407 dependents):
  - `weaponClassTarget` side arm `{48, 156, 54}` ("6/5 of (40, 130, 45)", line 125);
  - `weaponBoxHalfExtents` gives side arms the class length, except the thumper (`k_thumper_half_length`, 110);
  - the wrist crossbows: `(max(spine.right, 2 s), spine.forward, max(spine.up, r + t))` with `spine = classRuleHalfExtents(k_pistol)`;
  - `impalerLimbHalfSpan` case 1 is `classRuleHalfExtents(k_pistol).forward / 4` (39 mm today);
  - `k_wrist_crossbow_parts` (line 601): spine, then two half-limbs at `offset.right = ±half_span`, folding;
  - `weaponFoldedHalfExtents` (line 809): the crossbow is `(max(spine.right, w), spine.forward, max(spine.up, r + t))`;
  - static_asserts (lines 849-854): the crossbow box is never longer than the pistol's; the folded crossbow is never wider than the pistol.
- Side-arm weapons (`common/weapon/weapons.hpp`, category `k_side_arm`): pistol, shotgun, thumper, ball launcher, wrist crossbow, wrist crossbow ex.
- `unbound/modelling/suit/hold_table.hpp`: per-suit, per-class hold rows. They are hand-seeded and refined by `tools/arm_layout` (`search --hold [--suit ...] [--class side|small|medium|large|arm] [--report]`), output pasted, with `k_hold_cover_residuals`.

## Design

- `weaponClassTarget(k_side_arm)` = `{48, 115, 54}`. The `\brief`/`\detail` say "side arm (48, 115, 54) ... the side arm's length is 23 cm (developer); its cross-section is 6/5 of (40, 45)".
- `impalerLimbHalfSpan` case 1 returns `k_wrist_crossbow_limb_half_span` = 65 mm, a new named constant: "a wrist crossbow half-limb spans 130 mm hinge to tip (developer)".
- Folded wrist crossbow:
  - `weaponFoldedHalfExtents` forward = `max(spine.forward, 2 * half_span)` = 130;
  - the box (`weaponBoxHalfExtents`) forward likewise, so "folded never larger than the box" still holds.
  - The static_assert "the wrist crossbow is never longer than the pistol" becomes: the crossbow's spine (`k_wrist_crossbow_spine.half_extents.forward`) is never longer than the pistol's. Its message: "the wrist crossbow's body is never longer than the pistol".
  - "Folded never wider than the pistol" stays.
- If the open bar or the fold overhang breaks a relation test, that is step 1's stop rule, not a design change.

### Public API sketch

```cpp
/// \brief The class target envelope (half extents) of `category`: side arm (48, 115, 54), small
///   (80, 200, 80), medium (100, 250, 95), large (130, 300, 120) ... (rest unchanged; the side
///   arm's length is 23 cm, its cross-section 6/5 of (40, 45)).
[[nodiscard]] constexpr FrameOffsetMm weaponClassTarget(weapon::WeaponCategoryType category);

/// \brief A wrist crossbow half-limb's half span: each half-limb spans 130 mm from hinge to tip.
inline constexpr MilliMeterI32 k_wrist_crossbow_limb_half_span = 65 * mm;
```

The `weaponBoxHalfExtents` and `weaponFoldedHalfExtents` `\detail` for the wrist crossbows: `forward = max(spine.forward, 2 s)`, with the sentence "the folded arms reach past the spine's ends; the body (spine) is never longer than the pistol (static_asserted)".

### Blast radius

`//unbound/modelling:weapon`, 407 dependents, edited once, in step 1. Expected size: `weapon_geometry.hpp`, maybe `hold_table.hpp`, `kernel_identity_test.cc`, and the retargeted relation tests; about 80-120 coder turns, most of them test runs.

### Derived data

- Kernel hash: re-pinned; the commit names "side-arm length 23 cm, wrist crossbow limbs 13 cm".
- Hold table: side-class rows re-searched only if step 1 shows a failure. If so, `k_hold_cover_residuals` is updated from the search output.
- Relation tests to run in step 1, report all (pass, or fail with the violation):
  - `src/unbound/animation`: `weapon_clearance_test`, `body_no_clip_test`, `sidearm_snap_test`, `forearm_mount_test`, `held_arm_model_test`, `held_arm_report_test`, `arm_layout_test`, `arm_pose_test`, `look_pitch_view_test`, `weapon_motion_test`, `weapon_parts_test`, `reload_motion_test`, `tube_switch_test`, `melee_mount_test`;
  - `unbound/modelling`: `hold_table_test`, `tube_arms_test`, `weapon_geometry_test`;
  - `tools/arm_layout`: `hold_search_test`, `hold_search_smoke_test`.

  Tests that pin a side-arm length or the old 39 mm half span as a literal are rewritten as relations (coder contract), not counted as failures.
- Snapshot: unchanged (no serialized field).

## Acceptance criteria

1. `weaponBoxHalfExtents(t).forward` is 115 mm for pistol, shotgun and ball launcher; the thumper's is unchanged.
2. The wrist crossbows' half-limbs span 130 mm hinge to tip: `weaponParts` limb `half_extents.right` is 65 mm.
3. The static_asserts compile as restated.
4. Every relation test listed above passes, or the coder stopped under the stop rule with a report naming each failure.
5. `kernel_identity_test` passes with the re-pinned hash; `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `weaponClassTarget`: side arm forward 115, still strictly increasing side arm -> small -> medium -> large on every axis.
- `weaponBoxHalfExtents`:
  - every side arm except the thumper has the class length; the thumper's is shorter;
  - the wrist crossbows' forward is `max(spine.forward, 2 * half_span)` and their right is `max(spine.right, 2 * half_span)`.
- `weaponFoldedHalfExtents`: never larger than the box on any axis (every weapon); the folded crossbow's right never exceeds the pistol's.
- Must not be tested: the literals 115 and 65 beyond those relations (the developer's numbers live in the header).

## Playtest steps

P-WPN-55 (P-WPN-54 is the flag plan's):
- Setup: `./play`, 1280x720, loadouts with the pistol, the shotgun and the wrist crossbow on each suit.
- Correct: side arms look clearly shorter than small guns, in first and third person and stowed; the crossbow's open arms read as a bow about as wide as the gun is long.
- Wrong: a gun clipping the hand or the body; the folded arms sticking through a holster.
- Art critic: `held_a_holds.sh`, `sidearm_a_snap.sh`, `hands_a_pistol_pitch.sh`.

## Sequencing

1. `weapon_geometry.hpp`: the three changes and the restated asserts. Build. Run the relation tests listed above and record the results in the commit message. If only literal-pinning tests fail, retarget them; then re-pin the kernel hash. Commit.
2. Only if a hold-related test failed: `bazel run //tools/arm_layout:search -- --hold --class side --suit <suit>` for each failing suit. Paste the rows into `hold_table.hpp`, re-run the step 1 tests. Commit.
3. Stop rule: anything still failing after step 2 is reported (test, measured violation), not fixed by changing body or stow numbers.

Shares no file with any other ready plan; it rebuilds 407 targets once.

## Out of scope / follow-ups

- Re-tuning the side-arm stows or the forearm mount for the 26 cm open bar, if step 1 shows it is needed (developer).

## Open questions

None for the coder; the planner decisions above are open to the developer's veto via the orchestrator.
