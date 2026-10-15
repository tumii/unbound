# PLAN-arm-actions: the melee swing and the two reloads move the left arm in eased phases on searched presentation knobs, clip-free, within the joint limits and even

Status: superseded (developer 2026-10-14, docs/backlog/intervention.md: the carrier pairs are removed; PLAN-core-tube-arms replaces them. Do not implement.)
High pair: no (presentation only; the rule shapes exist and gain eased phases and per-suit knobs; the predicates and the search pattern are 5a's)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5: Animate the weapon handover" ("the correct animation of the real arms that shall not clip and move with reasonable speed to human-reachable positions"). This is plan 5d, the follow-up the developer chose on 2026-10-05 (D-5c-2).
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",melee weapon,is attached to left arm such that it can be drawn at any time" (the left arm swings).
- `csvs/unbound - numbers - weapons.csv` rows ",pistol,sa,..." and ",shotgun,sa,..." (the two hand-reloaded side arms).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions

- Inherited (recorded in PLAN-carrier-pairs, "Inherited for step 5"): D-5-2 (speed is the relative rule of PLAN-arm-weapon-ready R5), D-5-3 (test-time promises only; joint-limit table with the anatomy greenlight; no runtime collision check).
- D-5c-2 (2026-10-05) Reload and melee arm motion get their own plan after 5c (this one). The side-arm snap is plan 5e. Side arms in the utility arm come later (an edge case).

## Planner decisions for this plan

- A1 **No sim change.** The swing duration (250 ms), the latched swing direction, the reload timers and the blade's tip on the sim's range (`meleeBladeReachPose`) are untouched. Only the left hand's path and the arm's bend change.
- A2 **Eased phases** with `armReadyEase` (PLAN-arm-weapon-ready R2):
  - Reload: phase "in" `p ∈ [0, k_reload_hand_in]`, "work" `[in, out]`, "out" `[out, 1]`. The two blends become eased, and the work phase follows the plan point as today.
  - Melee: the hand's sweep parameter is `ease(q)` in place of `q`, for the hand only (the blade tip keeps `q`, A1).
  - The elbow blend of a reload from the ready pose uses the same eased share.
- A3 **Searched presentation knobs per suit**, by `tools/arm_layout --actions` as in 5a, 5b and 5c:
  - Reload: `magazine_drop` (replacing the global `k_pistol_magazine_drop_mm` 150) and the reload elbow hint (polar, azimuth in the chest frame, as `ArmFireHint`), replacing `−K.right − K.up`.
  - Melee: `hand_pivot_drop` (the hand's sweep pivot below the eye; a new constant beside `k_melee_pivot_below_eye_mm`, which stays for the tip), `hand_radius_share` (the sweep radius as a share of `forearm_length`, in percent, today 100), and the melee elbow hint.
- A4 **Predicates are 5a's**: `k_reach` (the reload's plan point within `k_hold_reach_fraction · R`), `k_limits` with the greenlight, `k_limb`, `k_arm_gun` (the left upper arm, elbow and forearm against the held gun; hands exempt), plus R5's `k_uneven` and `k_long` per phase. The melee adds `k_blade_body`: a sample of the drawn blade box (`meleeBladePose`) inside a drawn-layer part other than the left arm's.

## Goal

The two hand reloads and the melee swing read as human motions. The left hand eases into the reload and out again. The sword arm sweeps without its forearm passing through the helmet or chest and without its elbow flipping, and the blade never cuts the own body. All of it holds at every aim the game produces, proven in tests only.

## Scope

- In:
  - The eased phases (A2) in `humanArmPoses` (`k_reload`, `k_melee`) and `meleeHandPoint`.
  - `ArmActionGeometry` per suit with the A3 knobs; `k_melee_hand_pivot` wiring.
  - The model `animation:arm_action_model` (cases, violations, consistency), the search stage `--actions`, the rows, the assertions.
  - One scene script at 720p.
- Out:
  - The sim (A1).
  - The magazine's and the breech's own geometry (`pistolMagazineCenter`, `shotgunBreechPoint`).
  - The right hand (a reload leaves it unchanged).
  - The side-arm snap (5e).
  - The melee blade's tip, the trail, and the strapped melee rest on the left forearm.
  - Runtime checks.

## Current state (after 5a, 5b, 5c)

- `src/unbound/animation/human_arm_pose.hpp`:
  - `k_pistol_magazine_drop_mm` 150, `k_reload_hand_in` 0.2, `k_reload_hand_out` 0.8, `k_pistol_magazine_seated_from`, `k_shotgun_break_open_at`/`close_from`, `shotgunBreakShare`, `detail::pistolMagazineCenter`, `detail::shotgunBreechPoint`;
  - `detail::meleeHandDirection`, `meleeHandPoint(state, progress, motion)` (pivot `eyePoint − (0, 0, k_melee_pivot_below_eye_mm)`, radius `forearm_length`, hint `−C.right − C.up`);
  - `humanArmPoses`' "Reload" paragraph (linear `p/0.2` and `(p − 0.8)/0.2` blends, the elbow blend toward the ready elbow, hint `readyElbowHint` when `N` was ready) and "Melee" paragraph.
- `src/unbound/animation/weapon_parts.hpp`: `k_melee_pivot_below_eye_mm` 400.
- `src/unbound/animation/weapon_motion.hpp`: `meleeBladePose` (extends over `k_melee_extend_fraction`), `meleeBladeReachPose` (rear = `meleeHandPoint`, tip on the sim range), `pistolMagazinePose`, `shotgunBreakRad`.
- `src/unbound/animation/weapon_progress.hpp`: `ReloadKind {k_pistol_magazine, k_shotgun_break}`, `reloadMotion`, `meleeSwingProgress`.
- `src/unbound/animation/held_arm_model.hpp` (5a): cases, predicates, the report's reload and melee counts (Design §6 of 5a; the run log has them).
- `unbound/common/weapon/melee.hpp`: swing 250 ms. The pistol's magazine reload and the shotgun's cooldown are the reload timers.

## Design

### 1. Data (modelling, `suit_geometry.hpp`)

```
struct ArmActionGeometry { MilliMeterI32 magazine_drop; ArmFireHint reload_hint;
                           MilliMeterI32 melee_hand_pivot_drop; U8 melee_hand_radius_percent;
                           ArmFireHint melee_hint; };
```

- `SuitGeometryInputs::arm_actions`, `SuitGeometry::arm_actions`. `ArmFireHint`'s convention (PLAN-utility-arm-layout) is read for the left arm (side −1, azimuth toward the left).
- Static_asserted:
  - `magazine_drop` a multiple of 10 in [50, 300];
  - `melee_hand_pivot_drop` a multiple of 10 in [200, 700];
  - `melee_hand_radius_percent` in [60, 140], a multiple of 5;
  - hint angles in range, multiples of 5.
- The starting rows reproduce today's motion: drop 150, pivot drop 400, radius 100 %, and the hints nearest `−right − up` (polar 135, azimuth 90).
- `k_pistol_magazine_drop_mm` is removed; its readers take the suit's `magazine_drop`.

### 2. Rules (animation)

- Reload (`humanArmPoses`, A2):
  - `blend(N, K(p), ease(p / in))` for `p < in`, `K(p)` for `in <= p < out`, `blend(K(p), N, ease((p − out)/(1 − out)))` after.
  - The elbow share toward the ready elbow is `1 − ease(p / in)` and `ease((p − out)/(1 − out))`.
  - The reload arm's hint is `leftArmHint(K, arm_actions.reload_hint)`, both when `N` was ready and otherwise. `leftArmHint` is a new helper in `human_arm_pose.hpp` with `railArmFireHint`'s formula at side −1. It is computed locally, so `:human_arm` gains no `:rail_arm` dependency.
- Melee (`meleeHandPoint`):
  - pivot `eyePoint − (0, 0, melee_hand_pivot_drop)`;
  - target `pivot + meleeHandDirection(state, ease(q)) · forearm_length · percent / 100`;
  - hint `leftArmHint(C, melee_hint)`.
  - `meleeBladeReachPose`' tip still uses `k_melee_pivot_below_eye_mm` and `q`, so the tip stays on the sim's range; its rear (the hand) moves.
- The Doxygen paragraphs are rewritten to these rules, and their promises point at A3 of this plan.

### 3. Model (animation, new `src/unbound/animation/arm_action_model.hpp/.cpp`, target `:arm_action_model`)

- Cases per suit (model frame, standing `bodyMotionTarget`, pitches of `k_arm_ready_pitches`, laser off):
  - Reload: the pistol on the side-arm carrier, and the shotgun on the side-arm and the small carrier where the suit has them. Progress `p = k/100`.
  - Melee: the melee slot's occupant swung with `swing_pitch` = each pitch of the set and `swing_yaw` = the heading, while (a) no gun is current, (b) the pistol is current, (c) the largest small gun is current, (d) the largest medium gun is current (medium, heavy). Progress `q = k/100`.
- The arms are `humanArmPoses` of a state whose reload timer or swing progress sets that progress (settled switch). The knob overrides go through a seam `detail::humanArmPosesWith(state, aim, now, motion, ArmActionGeometry const&)`; `humanArmPoses` calls it with the row (bit-identical).
- Violations `ArmActionViolationKind { k_reach, k_limits, k_limb, k_arm_gun, k_blade_body, k_uneven, k_long }` (A4), one per `(case, pitch, kind)` with the worst depth:
  - Evenness is per phase: reload in, work and out; the melee's whole swing.
  - The quantities are the left palm and the left upper-arm and forearm directions, with floors 1 mm and 0.5°.
  - `k_long` uses the 2× + 200 mm bound on the palm.
  - The reload's work phase follows the plan point by design, so its evenness is not counted when the plan point itself jumps (the magazine seated at `k_pistol_magazine_seated_from`); that instant is excluded.
- `armActionViolations(table, actions, suit)` → sorted vector, pure, deterministic. Consistency: for the row's knobs it equals the evaluation through `humanArmPoses`.

### 4. Search (`tools/arm_layout --actions`)

- `searchArmActions(type, table)` runs two independent descents:
  - reload: `(magazine_drop, reload_hint.polar, .azimuth)`;
  - melee: `(melee_hand_pivot_drop, melee_hand_radius_percent, melee_hint.polar, .azimuth)`.
- Moves: 10, 20, 40 mm for lengths; 5, 10, 20 for the percent; 5, 15 degrees for angles; minus first. The objective is (violations of that family, the L1 distance from the starting row in mm and degrees). Start: the row. Ties go to the earliest move; apply only if strictly better.
- Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --actions [--verbose]`. It prints `.arm_actions = {...}`, the counts and, with `--verbose`, the violations as `case pitch progress kind depth`.
- `ArmActionSearchResult { ArmActionGeometry actions; std::size_t reload_violations, melee_violations; }`.

### 5. Scene shot (art critic; 1280×720)

`actions_a.sh`, output `generated/sv/arm-actions/<suit>/`, `--suit-model body`, cameras `front` and `side`:
- the pistol reload: `--weapons melee,pistol`, `--do "switch:1@0,fire@300"`, then times spread over the magazine reload (the coder reads `magazineReload(k_pistol)` and writes seven evenly spaced `--at` times);
- the melee swing: `--do "switch:0@0,fire@300"`, `--at 300,340,380,420,460,500,550` (the 250 ms swing);
- pitches 0 and −45 (`look:0,<p>@0`).

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp
/// \brief A suit's searched presentation knobs for the left arm's actions (PLAN-arm-actions A3):
///   how far the old pistol magazine drops (`magazine_drop`, replacing the former global 150 mm),
///   the reload arm's elbow hint, the melee hand's sweep pivot below the eye, its radius as a
///   percent of `forearm_length`, and the melee arm's elbow hint (`ArmFireHint` convention, left
///   side). Ranges static_asserted (Design §1).
struct ArmActionGeometry { MilliMeterI32 magazine_drop; ArmFireHint reload_hint;
    MilliMeterI32 melee_hand_pivot_drop; U8 melee_hand_radius_percent; ArmFireHint melee_hint;
    constexpr bool operator==(ArmActionGeometry const&) const = default; };

// src/unbound/animation/human_arm_pose.hpp
/// \brief (changed) The left wrist at swing `progress`: the `solveTwoBone` effector from the
///   left shoulder toward `pivot + meleeHandDirection(state, armReadyEase(progress)) * r`, `pivot
///   = eyePoint - (0, 0, arm_actions.melee_hand_pivot_drop)`, `r = forearm_length *
///   melee_hand_radius_percent / 100`, hint `leftArmHint(C, arm_actions.melee_hint)`.
///   Within reach of the shoulder always. \pre as before.
[[nodiscard]] Vec3<Length> meleeHandPoint(PlayerState const& state, double progress,
                                          BodyMotion const& motion = {});
/// \brief The left arm's elbow hint `hint` on `frame`: `boneDirection(frame, (-sin(polar) *
///   sin(azimuth), sin(polar) * cos(azimuth), cos(polar)))` (`railArmFireHint`'s convention at
///   side -1). Unit. Pure. \pre `frame` orthonormal.
[[nodiscard]] Vec3<double> leftArmHint(BoneFrame const& frame, ArmFireHint hint);
/// \brief (changed) ... Reload: eased in and out phases (PLAN-arm-actions Design §2), the
///   magazine drop `arm_actions.magazine_drop`, the hint `leftArmHint(K,
///   arm_actions.reload_hint)` ...
[[nodiscard]] HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim,
                                          TickPoint now, BodyMotion const& motion = {});
namespace detail {
/// \brief `humanArmPoses` with the action knobs `actions` in place of the suit's (its seam;
///   bit-identical for the suit's own). \pre as `humanArmPoses`.
[[nodiscard]] HumanArmPoses humanArmPosesWith(PlayerState const& state, WeaponAim const& aim,
    TickPoint now, BodyMotion const& motion, ArmActionGeometry const& actions);
}

// src/unbound/animation/arm_action_model.hpp  (new target :arm_action_model)
enum class ArmActionKind : U8 { k_pistol_magazine, k_shotgun_break, k_melee };
enum class ArmActionViolationKind : U8 { k_reach, k_limits, k_limb, k_arm_gun, k_blade_body,
                                         k_uneven, k_long };
/// \brief One violation: action, held gun (`k_none` for none), its carrier, pitch, kind, worst
///   depth (mm; 0 for `k_limits`). Ordered by these fields but depth.
struct ArmActionViolation { ArmActionKind action; weapon::WeaponType held;
    weapon::WeaponCategoryType carrier; I32 pitch_deg; ArmActionViolationKind kind; double depth_mm; };
/// \brief Every violation of `actions` over the cases of PLAN-arm-actions Design §3, sorted.
///   Empty means every reload and melee swing keeps the left arm in comfortable reach, within the
///   joint limits (or greenlit), clear of the other limbs and the held gun, the blade clear of the
///   own body, and evenly eased (A3). Pure, deterministic. \pre `table.suit == suit`.
[[nodiscard]] std::vector<ArmActionViolation> armActionViolations(JointLimitTable const& table,
    ArmActionGeometry const& actions, suit::SuitType suit);

// tools/arm_layout/layout_search.hpp
struct ArmActionSearchResult { ArmActionGeometry actions; std::size_t reload_violations;
                               std::size_t melee_violations; };
/// \brief Design §4; deterministic. \pre `type` valid; `table.suit == type`.
[[nodiscard]] ArmActionSearchResult searchArmActions(suit::SuitType type, JointLimitTable const& table);
```

## Acceptance criteria

For every suit, every case of Design §3, every pitch of `k_arm_ready_pitches`:

- A1 The `arm_actions` rows are the tool's output (or a logged hand edit), with the ranges static_asserted.
- A2 The eased phases and the hints are as Design §2. At `p = 0` and `p = 1` the left arm equals its non-reload hold exactly, and at swing `q = 0` and `1` the hand is on the swing's two ends.
- A3 `armActionViolations(table, row, suit)` is empty: asserted.
- A4 The blade's tip stays on the sim's range at every progress (`meleeBladeReachPose`' existing promise), and no sim value or hash changes.
- A5 5a's A4 and A5, 5b's A3 and 5c's A3 still hold.
- A6 `tools/run_tests.sh`, the dependency check and `unused_deps` pass. The scene script runs at 1280×720.

## Test contract

Never pin the searched knobs. Pin the ease, the phase bounds (`k_reload_hand_in`, `k_reload_hand_out` as named relations) and the starting-row equivalence.

- `meleeHandPoint`: within reach for every progress; equals its formula when in reach; ends at `q` = 0 and 1 as the swing ends; zero hand speed at both ends (finite difference); with the starting knobs, the targets at `q` = 0, 1/2, 1 equal today's within 1e-9 mm (the ease fixes those three points).
- Reload rule: exact ends (A2); at `p = in` and `p = out` the palm is on `K(p)`; zero palm speed at `p = 0` and `1`; the right arm unchanged.
- `detail::humanArmPosesWith`: bit-identical to `humanArmPoses` for the row.
- `armActionViolations`:
  - A3;
  - hand-made breaks:
    - `melee_hand_pivot_drop` 200 with radius 140 % sweeps through the head: `k_limits` or `k_limb` or `k_blade_body`;
    - a reload hint pointing into the chest gives `k_limits`;
    - `magazine_drop` 300 at pitch −89 gives `k_reach` or `k_limits`;
  - sorted, deterministic.
- `searchArmActions`: determinism, recount, admissibility.
- Smoke: `stepWorld` per suit; the pistol and the shotgun fired empty and reloaded while standing and walking at pitches −45, 0, 45; melee swings with each held class. Every frame's arms are finite, the left wrist is within reach, and the blade tip is on the range.
- Must not be tested: knob values, exact paths beyond the formulas, the right hand.

## Playtest steps

Each suit, 1280×720, third person (side, front) and first person.

1. Empty and reload the pistol, then the shotgun, at level aim and looking down 45°.
   - Correct: the left hand eases down to the gun, pulls the magazine (breaks the barrels), and eases back; the elbow stays low and outward, never through the chest.
   - Wrong: the hand popping into place, the elbow flipping up, the forearm through the gun.
2. Melee at level, up 45° and down 45°, with no gun, with the pistol and with a medium gun held.
   - Correct: one smooth sweep of the left arm with the sword, starting and ending gently; the forearm clears the helmet; the blade never passes through the own body; the trail still shows the reach.
   - Over-corrected: a short, cramped sweep that no longer reads as a cut.

## Sequencing

1. **Seams and data (green, no behaviour change).** `ArmActionGeometry` with the starting rows (Design §1), `detail::humanArmPosesWith`, the knob readers (the pivot drop of 400, the percent of 100, the hints equal to today's directions; the hint equivalence asserted).
2. **Eased phases (green; presentation).** Design §2; tests.
3. **Model (green).** `:arm_action_model` (deps `:held_arm_model`, `:human_arm`, `:weapon`, `:body_overlap`, `:joint_limits`, `:arm_ready`, modelling); breaks; a `[measured]` log.
4. **Search (green).** `--actions`; all suits with `--verbose`, saved in the run log.
5. **Rows and assertions (green).** Paste; A3 asserted.
6. **Picture.** `actions_a.sh`.

Not parallel with any plan touching `src/unbound/animation/{human_arm_pose,weapon_motion,weapon_parts,held_arm_model}`, `unbound/modelling/suit/` or `tools/arm_layout`.

Stop conditions:
- (1) Violations remain for some suit. Paste the best rows anyway, mark A3 as measured for that suit, and report them grouped by (action, kind, held gun, pitch range).
- (2) A melee case can only be cleared by moving the blade's tip (A1 forbids it). Report the swing and pitch; the developer decides.
- (3) Any test outside this plan's families fails.

## Out of scope / follow-ups

- 5e PLAN-sidearm-snap: the wrist harness and the snap draw.
- Reload help by the small pairs (concept row).
- Reload animations for other guns (none exist; their reload is off-hand and unanimated).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - inherited: today's 150, 400, `forearm_length`, the phase bounds, the ease, R5's factors, 13 pitches;
  - engineering: the ranges and moves.
- [x] No new dependency edge violates MAP.md: `animation:arm_action_model` → animation targets and modelling; `tools/arm_layout` → it.
- [x] Simulation invariants hold: presentation only; the blade's tip is unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
