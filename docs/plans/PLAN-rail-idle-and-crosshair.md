# PLAN-rail-idle-and-crosshair: railgun idles behind the shoulder; dot-in-circle crosshair

Status: ready
High pair: no
Sequence: 2 of 12 from `polishing-and-overcharge.md` (after PLAN-rail-beam-visibility).
Backlog source: docs/backlog/polishing-and-overcharge.md ("idle railgun held very high, position shall be behind the shoulder such that the tip of the rail is slightly above the shoulder (same z max as when held in fireing position aiming straight forward)"; "rail shall get a dot and empty circle around it as crosshair")
Concept sources: none in `csvs/` for the pose (presentation); csvs/unbound - hud.csv has no per-weapon crosshair row — the crosshair file grammar (`render/hud_layout.hpp`) is the landed mechanism.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The idle arm-slot railgun towers over the head today. It moves down behind the right shoulder so its highest point equals the highest point of the same box when held level in the firing position. The railgun also gets its own crosshair: a centre dot inside an empty circle, so the precise weapon reads as precise.

## Scope

- In: a z cap on the idle arm-weapon box in `physics/arm_pose.hpp`; a `weapon:railgun` group in the default crosshair lines (`render/hud_layout` `defaultCrosshairLines`) and in `configs/default.crosshair.cfg`.
- Out: the arm chain's idle keyframes for other arm items, the heavy stow pose, first-person railgun framing, a `filled=` grammar key (not needed, see Design).

## Current state

- `physics/arm_pose.hpp` `armWeaponBoxPose` (L594-637): idle orientation = 20° back-tilt from vertical + 15° outward; `center = hand + forward * (half_extents.z - k_arm_grip_inset_mm)`, `hand = armPose(state, aim_dir).hand`. With a ~vertical box hanging UP from the idle hand, the tip is `~2 * half_extents.z * cos20` above the hand — over the head. `armPose`'s `k_weapon` branch targets the idle hand while the arm slot is neither current nor previous (`solvePosture` skipped there, bit-exact grip).
- Held pose: `weaponPose(state, aim_dir, InventorySlot::k_arm, WeaponMount::k_right_shoulder)`; its top z for a level aim is `held.center.z + half_extents.y` (box `up` half extent; confirm the axis naming in `weapon_pose.hpp`'s `WeaponBoxPose` before coding: `half_extents.z` is along `forward`).
- Crosshair file: `type=line|circle ... group=default | kind:<projectile> | family:<family> | weapon:<weapon>`; `resolveCrosshairGroup` picks the most specific group. `circle` is always stroked (ISSUES "HUD layout follow-ups": "the preview strokes a circle even at border=0"). `defaultCrosshairLines` seeds new files; `config/default_config_files_test` pins `configs/default.crosshair.cfg` against it.

## Design

Modules: `physics` (`arm_pose.hpp`, header-only, `:types`), `render:hud_layout`, `configs/`. No new edge.

- Pose: new pure helper `idleArmWeaponTopZ(state)` = the held box's top z for a LEVEL aim along the agent's current heading: `weaponPose(state, level_heading, k_arm, k_right_shoulder).center.z + half_extents.y`. In `armWeaponBoxPose`'s idle branch (and at blend weight toward idle), after computing `center`, the idle box is shifted straight down (world z only) by `max(0, top_z(idle box) - idleArmWeaponTopZ(state))`, where `top_z(box)` = max z over the box's eight corners. The grip no longer equals the hand in idle: the idle HAND target in `armPose`'s `k_weapon` branch is lowered by the same delta so grip == hand stays bit-exact (compute the delta in one shared `detail::idleArmWeaponDrop(state, heading)` both functions call; it depends only on `state.suit_type`, the weapon's half extents and the idle orientation — no recursion through `armPose`: evaluate the drop from the UNSHIFTED idle hand keyframe). If the lowered hand is outside the chain's reach, `solvePosture` is still skipped in idle (drawn arm segments come from the keyframe posture re-solved once via `solvePosture` for the lowered target; `postureViolation == k_none` must hold — if it cannot for a suit, clamp the drop to the largest reachable value and keep grip == hand; state the clamp in the Doxygen).
- The blend (`arm_current`/`arm_previous`) interpolates between the lowered idle and the held pose exactly as today.
- Crosshair: three lines appended to the defaults, colour and thickness as the existing groups:
  `type=circle name=rail_ring group=weapon:railgun anchor=center offset=0,0 color=#EBEBEBDC radius=11 thickness=1.5`
  `type=circle name=rail_dot group=weapon:railgun anchor=center offset=0,0 color=#EBEBEBDC radius=1 thickness=2`
  (a radius-1 circle stroked 2 px wide renders as a solid ~4 px dot; no grammar change. `circle` requires `radius=` — `hud_layout.cpp` L575 — and takes `thickness=`). Radius 11 matches the default cross's 11 px arm; engineering values.
- Personal crosshair files are not migrated (they are user data; the defaults only seed).

### Public API sketch

```cpp
/// \brief The highest world z the arm-slot weapon box reaches when held in the firing position
///   with a level aim along `heading` (unit, horizontal): the `k_right_shoulder` held pose's
///   centre z plus the box's up half extent.
/// \pre `state.arm_item == ArmItem::k_weapon` and the arm slot holds a weapon.
[[nodiscard]] Length idleArmWeaponTopZ(PlayerState const& state, Vec3<double> const& heading);

/// \brief (changed) ... idle: no corner of the returned box is above
///   `idleArmWeaponTopZ(state, heading)`; the box is the old idle box moved straight down by the
///   excess (never up), and its grip point still equals `armPose(state, aim_dir).hand` bit-exactly
///   while the arm slot is neither current nor previous. Held and blend behaviour unchanged.
[[nodiscard]] WeaponBoxPose armWeaponBoxPose(PlayerState const& state, Vec3<double> const& aim_dir);
```

## Acceptance criteria

- For light, medium, heavy with the railgun in the arm slot and another slot current: max corner z of `armWeaponBoxPose` <= `idleArmWeaponTopZ` + 1 mm, and > the shoulder thruster z (the tip still shows above the shoulder).
- Idle grip == `armPose().hand` bit-exact; `postureViolation(armPose) == k_none` on all three suits.
- Held pose (arm slot current, `slot_switch_ticks == 0`) byte-identical to before.
- A fresh crosshair file contains the `weapon:railgun` ring and dot; `resolveCrosshairGroup` for the railgun returns them and not the `default` cross.
- `default_config_files_test` green.

## Test contract

- `idleArmWeaponTopZ`: each suit; invariant under `aim_dir` pitch (only heading matters); precondition violation is undefined — do not test.
- `armWeaponBoxPose` idle: per suit, corner-z bound, grip equality, several aim pitches (-60°, 0, +60°); blend: at progress 0 equals idle, at 1 equals held (existing tests keep passing).
- Crosshair: parse `defaultCrosshairLines()` -> a `CrosshairSet` whose railgun candidates are exactly two circles; a non-railgun weapon still resolves to its old group.
- Smoke: scene `tools/scene_viewer` script `arm_e_railgun_back_idle` re-shot (side + back camera) — picture check by the art critic.
- Do not test: the 20°/15° tilt numbers, pixel sizes of the crosshair.

## Playtest steps

1. Loadout with arm = railgun, select slot 1, third person (`V`): the railgun sits behind the right shoulder, tip a hand above the shoulder line, never above the helmet. Wrong: tower over the head (today). Over-corrected: buried in the back stack / invisible from the front.
2. Select the arm slot: it swings to the firing position as before.
3. Crosshair with the railgun selected: small dot inside a thin ring; other weapons keep theirs.

## Sequencing

1. `detail::idleArmWeaponDrop` + `idleArmWeaponTopZ` + tests.
2. Apply in `armPose` (idle hand) and `armWeaponBoxPose`; update `arm_pose_test`.
3. Crosshair default lines + `configs/default.crosshair.cfg`; tests.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`/`\pre`.
- [x] Numbers sourced (draft rule for z; pixel sizes engineering, stated).
- [x] No new dependency edge.
- [x] Simulation invariants untouched (pose code is presentation-only, pure).
- [x] Criteria and tests cover both "In" lines.
- [x] Open questions empty.
- Not checked: whether the lowered idle hand is reachable on the heavy suit — the plan gives the rule for both outcomes (clamp the drop).
