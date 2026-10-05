# PLAN-arm-weapon-ready: an arm-driven ready and stow for every robot-carried gun, gliding on its rail, clip-free and even at every aim; both robot draws take 400 ms

Status: ready
High pair: yes (a new motion rule replaces three draw paths in animation; a searched via path pasted into the suit table; a sim timing change with a kernel-hash update)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 3: model the utility arm and weapons" (plan 3b of step 3; runs after docs/plans/PLAN-utility-arm-layout.md is merged)
Concept sources:
- `csvs/unbound - gunplay.csv` row ",time-to-switch-weapons,really short". It still holds at 400 ms for the two robot-arm carriers. The hand-held switch keeps its 150 ms.
- As PLAN-utility-arm-layout for the arm itself.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Inherits PLAN-utility-arm-layout D1 to D8 and L1 to L8. This plan relies on its merged state:
- the hang (`k_weapon_idle` FK, `hangingWeaponPose` muzzle up, `railHangSlide`);
- the drawn pose (`railReachSlide`, `railArmSolve`, `railArmFireHint`);
- the layout model `animation:arm_layout` (`ArmLayout`, `armGunSet`, solids, sampling, `ArmViolation`);
- the tool `tools/arm_layout`;
- its "Measured" table of mid-draw items, which this plan turns into promises.

The draft, quoted (the part this plan delivers):
- "The stowing and readying animation for the arm weapons shall fulfill the following requirements:"
- "* when hanging, the stowed arm weapon shall not clip any other stowed weapon (though there does not need to be any margin between them)". This is held by PLAN-utility-arm-layout A4 and kept here.
- "* there shall not be clipping when readying the weapon and no extensive/snappy motion of any part. Utilize the rail under the weapons for a smooth forward glide while the arm moves from hanging (muzzle up) to firing (muzzle forward) position. Some roll etc. is accpeted and preferable to too fast motions. Note that there are two parts to consider: light and medium where the stow is central and the aim is over the right shoulder and heavy where the stow hangs left and right of the center and the fireing position is left and right of the head."
- Orchestrator brief, done-for-step: "Scene-viewer shots per suit: stowed loadouts, and the ready sweep sampled across its duration at aims straight down, level and straight up."

## Developer decisions (planning session 2026-10-05)

- D9 "both large draw and 'arm draw' should consolidate at 400ms". The arm slot (500 ms today) and the heavy's large carrier (the suit's 150 ms today) both draw in 400 ms. This is a sim change: the earliest fire after the switch moves.

## Planner decisions for this plan

- R1 The arm drives the gun. The gun no longer follows a fixed box blend that the arm chases; that is the root cause in ISSUES "Weapon-arm-rails leftovers" (b): "the gun path sweeps through the arm root". Per frame:
  - the claws follow a smooth effector path from the hang effector to the drawn claw anchor;
  - the gun turns at an eased rate from muzzle up to the aim;
  - the claws slide along the rail from the hang slide to the drawn slide (the draft's "forward glide");
  - the gun is placed so its rail passes through the claws at that slide.
- R2 One ease for every quantity: `s = 3τ² − 2τ³`. It has zero speed at both ends, so the start and end never snap, and its peak rate is 1.5 times the average.
- R3 The gun's turn is a pitch about the chest's `right` axis (muzzle up, over to the aim) plus the small remaining rotation onto the exact held axes, both eased. There is no roll beyond that remainder, and nothing passes through the 180° ambiguity: at -89 the pitch turn is 179°.
- R4 The effector path is a quadratic Bézier from the hang effector through one via point to the drawn anchor. The via is body-attached and searched per suit, as a level part plus a part linear in the aim's elevation, so straight-down and straight-up draws can take different routes.
- R5 "No snappy motion" is relative to each draw's duration (D9 makes both robot draws 400 ms). Over every hundredth of the draw, no arm segment, gun axis or gun point moves more than twice its average rate, plus a small floor. "No extensive motion" is a path no longer than twice the straight distance plus 200 mm.
- R6 The stow is the ready played backwards (`τ = 1 − stow progress`). The just-left robot-carried slot's put-away also takes 400 ms (presentation only), so on the heavy a left-to-right or right-to-left switch moves both guns in lockstep, and their mutual clearance is checked.
- R7 The grapple launcher uses the same ready rule with `τ = grappleReadyWeight`. Its three-leg via path is removed.

## Goal

Drawing and stowing an arm gun reads as one deliberate motion. The arm lifts the gun off the back, the gun tips forward over the shoulder (light and medium: the right; heavy: its side of the head) while sliding forward through the claws, and it settles at the aim. Nothing passes through the body, the pack, the orbs, a stow or the other gun, and no part jumps. This makes the arm guns presentable for the demo and closes the open mid-draw leftovers of PLAN-weapon-arm-rails.

## Scope

- In:
  - `k_robot_arm_draw_duration` (400 ms) for the `k_arm` and `k_large` carriers' draw and put-away, with the hash commit.
  - The ready rule (`armReadySolve`, `armReadyPose`) and its wiring into `armWeaponBoxPose`, `armPose`, `weaponBoxPoses`, `carrierArmPoses` (large arm).
  - Removal of `detail::rollingWeaponBlend`, `detail::grappleLauncherVias`, `largeDrawBow` and `k_large_draw_bow_mm`.
  - `ArmGeometry::ready` (searched), the model's ready predicate `armReadyViolations`, the tool's ready stage, and the assertions.
  - Two scene scripts at 720p.
- Out (do not add):
  - Changing the hang, the drawn pose, the firing offsets, the arm lengths or the bases (PLAN-utility-arm-layout's). If no ready path exists for them, that is a stop.
  - The hand-held switch path and human arms (step 5).
  - Side arms in the arm slot (L8: they run the same rule, no promise).
  - Thruster obstacles (D6).
  - Sounds.

## Current state (after PLAN-utility-arm-layout)

- `unbound/game/loadout.hpp`: `k_arm_slot_draw_duration` (500 ms), `slotSwitchDuration` (`k_arm` → it; `k_large` → the suit's 150 ms). Readers: `physics/physics_world`, `physics/state.hpp` Doxygen, `render/hud_bar_values` (`armRowReadiness`), `app/loadout_config_test`, `physics/authored_actions_test`, `game/loadout_test`.
- `src/unbound/animation/weapon_progress.hpp`: `slotSwitchProgress`, `slotStowProgress` (suit duration for every just-left slot).
- `src/unbound/animation/arm_pose.hpp`:
  - `armWeaponBoxPose`: arm slot via `detail::rollingWeaponBlend(hanging, held, t)`; grapple via `grappleLauncherVias` legs.
  - `armPose` (k_weapon/k_grapple): `railArmPose` chasing that box with a lerped slide, exact FK at τ 0 and the drawn solve at τ 1.
- `src/unbound/animation/weapon_motion.hpp` `weaponBoxPoses`: the large slot uses `blendWeaponPose(idle, held, t) + largeDrawBow`. `carrierArmPoses` (large arm) chases it like `armPose`.
- `src/unbound/animation/arm_layout.hpp`: the model with `armLayoutHang`, `armLayoutDrawn`, the solids, `armGunSet`, `ArmViolation`. `tools/arm_layout/` holds the search.
- The "Measured" table of PLAN-utility-arm-layout (moved to ISSUES at its merge): mid-draw gun clearance, no-snap and body clearance for arm-slot guns, grapple and large guns.

## Design

### 1. Timing (game, animation; sim change)

- `k_robot_arm_draw_duration = 400'000'000 * ns` replaces `k_arm_slot_draw_duration` (D9). Its Doxygen: "the utility arm's and the heavy's large arm's draw (developer 2026-10-05, PLAN-arm-weapon-ready); a whole multiple of `k_slot_switch_granularity`". The static_assert stays.
- `slotSwitchDuration`: `k_arm` and `k_large` → `k_robot_arm_draw_duration`. The side arm keeps its rule; every other class keeps the suit's duration.
- `slotStowProgress`: when `carrierClass` of `slots.previous` is `k_arm` or `k_large`, it divides by `k_robot_arm_draw_duration`; otherwise by the suit's duration, as today. Presentation only.
- Every reader of the old name moves to the new one (HUD `armRowReadiness` included). Tests pin the relation (`slotSwitchDuration == k_robot_arm_draw_duration` for those carriers), not 400.
- `k_kernel_identity_hash` is updated in its own commit, "sim change: robot-arm draws take 400 ms (PLAN-arm-weapon-ready)".

### 2. Ready rule (animation, new `src/unbound/animation/arm_ready_pose.hpp`, target `:arm_ready`)

Data (modelling, `suit_geometry.hpp`):
- `struct ArmReadyPath { FrameOffsetMm via_level; FrameOffsetMm via_pitch; }`, both body frame, for side +1. Side -1 uses `mirroredAcrossRight` of each.
- `ArmGeometry` gains `ArmReadyPath ready`, and `SuitGeometryInputs` gains `arm_ready`.
- Static_asserted: every component is a multiple of 10 mm with magnitude at most 1500 mm.

Pure core `armReadySolve`. Inputs:
- the chest frame `Q`, root `R`, segment length `l`, side `s`;
- the hang FK joints `J` (`J[2] = E0`) and hang box `B0`, hang slide `g0`;
- the held box `B1`, drawn slide `g1` and its anchor `T1 = railClawAnchor(B1, rail, g1)`;
- the rail, the via `V` (world), the fire hint `h1` and `τ`.

Rules:
- `τ <= 0`: exactly the hang. The joints are `J`, the gun is `B0`.
- `τ >= 1`: exactly the drawn pose. The joints are `solveTwoBone(R, T1, l, l, h1)`, the gun is `B1`.
- Otherwise, with `s = 3τ² − 2τ³`:
  - Effector `P = (1−s)² E0 + 2 s (1−s) V + s² T1`.
  - Slide `g = g0 + (g1 − g0) s`.
  - Gun axes: `θ = atan2(dot(B1.forward, Q.forward), dot(B1.forward, Q.up))`.
    - `Rp(φ)` is the right-hand rotation about `−Q.right` by `φ`; it turns `Q.up` toward `Q.forward`.
    - `M = Rp(θ)` applied to `B0`'s axes.
    - `D` is the rotation taking `M`'s axes onto `B1`'s, as a unit quaternion with `w >= 0` (its angle is at most 180° and in practice small).
    - The axes are `D^s · Rp(θ s)` applied to `B0`'s axes (`D^s` the slerp from identity), re-orthonormalised as `forward`, then `right` orthogonal to it, then `up = cross(right, forward)`.
  - Gun: half extents `B1.half_extents` (they differ from `B0`'s only for the impalers, whose drawn parts do not read them). The centre is such that `railClawAnchor(gun, rail, g) == P` within 1e-9 mm.
  - Arm:
    - `h0` = the unit part of `J[1] − R` orthogonal to `E0 − R`;
    - `h = slerpUnit(h0, h1, s, Q.right)`;
    - joints `solveTwoBone(R, P, l, l, h)`, so the effector is on `P` whenever `|P − R| <= 2l`.
- Both ends are continuous with the interior: at `τ → 0` the two-bone solve with `h0` is `J` (the FK elbow lies on `h0`'s side of the chord), and at `τ → 1` the interior equals the drawn pose.

Runtime `armReadyPose(state, aim, side, type, τ, motion)`:
- `Q` and `R` from `torsoSkeletonPose(state, aim.frame, motion)` and `weaponArmRoot`.
- `J`, `B0` and `g0` from the hang (`armForward` of `k_weapon_idle`, `hangingWeaponPose`, `railHangSlide`).
- `B1`:
  - `firingWeaponPose(state, aim, slot)` (`slot` = `k_arm` for side +1, the large carrier's slot for side -1);
  - for `k_grapple`, `detail::grappleLauncherHeldPose(state, aim)`.
- `g1 = railReachSlide(R, comfort, B1, rail)`, `comfort = (1 − k_rail_arm_soft_reach_band) · 2l`.
- `V = restPointOn(suit, torso, k_chest, o)` with `o = via_level + via_pitch · (e / 89)`, rounded to whole mm per component; mirrored for side -1. `e` is the aim frame's elevation in degrees (`asin(aim.frame.z)`) clamped to ±89.
- `h1 = railArmFireHint(Q, arm.fire_hint, side)`.
- Body motion: `J`, `B0`, `V` and `Q` follow the chest; `B1` and `T1` are world-referenced (as before).

Wiring:
- `armWeaponBoxPose` and `armPose` (`k_weapon`, `k_grapple`) are `armReadyPose(...).gun` / `.arm` (segment count 2). For `k_weapon`, `τ` is:
  - `slotSwitchProgress` while the arm slot is current;
  - `1 − slotStowProgress` while it is the just-left previous slot with `slotStowProgress < 1`;
  - 0 otherwise.
  For `k_grapple`, `τ = grappleReadyWeight`.
- `weaponBoxPoses` (the large carrier's slot, side -1) and `carrierArmPoses` (the large arm): the same with the large slot's `τ`. With the slot empty, the large arm is the FK hang as before.
- `idleWeaponPose` (`k_large`) is `armReadyPose(..., 0).gun`, the hang.
- Removed: `detail::rollingWeaponBlend`, `detail::grappleLauncherVias`, `GrappleLauncherVias`, `largeDrawBow`, `k_large_draw_bow_mm`, and their tests. `detail::rotatedAbout` and `detail::transported` stay only if `armReadySolve` uses them.
- The Doxygen of `armPose`, `carrierArmPoses` and `armWeaponBoxPose` loses the PLAN-weapon-arm-rails promise/measurement lists and the PLAN-utility-arm-layout "measured" mid-draw wording. It states the ready rule and points at `armReadyViolations` (A3) for the promises.

### 3. Ready promises (model, `arm_layout.hpp`)

- `ArmLayout` gains `ArmReadyPath ready`, and `suitArmLayout` fills it.
- `armLayoutReady(layout, suit, w, side, pitch, τ)` is the model-frame pose. It calls `armReadySolve` with the model's hang and drawn inputs; `V` is computed as above with the model chest.
- `k_arm_ready_pitches` = -89, -75, -60, -45, -30, -15, 0, 15, 30, 45, 60, 75, 89 (13 values).
- Clip samples at `τ = k/40` (`k = 1..39`; the ends are PLAN-utility-arm-layout's A3 and A4). Evenness samples at `τ = k/100`.
- The open fraction of the gun's parts at progress `τ` is `weaponOpenFraction`'s for a non-pair carrier (`τ`, with no reload), so impaler limbs open during the draw.

`armReadyViolations(layout, suit)` records one entry per `(side, gun, pitch, kind)` with the first obstacle, over `armGunSet` and `k_arm_ready_pitches`:
- `k_unreached`: `|P − R| > comfort` at a clip sample (the claws would leave the rail).
- `k_hint_chord`: the angle between `h` and `P − R` is below `k_arm_hint_chord_min_deg`.
- `k_arm_body`, `k_arm_orb`, `k_arm_stow`, `k_arm_gun`, `k_gun_body`, `k_gun_orb`, `k_gun_stow`: exactly PLAN-utility-arm-layout's definitions and solids (drawn body without the human arm kinds; for the arm, `k_backpack` excepted; `k_arm_gun` ignores samples within `2 · segment_radius` of the effector).
- Heavy only:
  - `k_gun_gun` and `k_arm_other` against the other side's hanging gun and resting arm, for every gun of the other side's set;
  - `k_gun_gun_moving` (new): for each pair (side +1 gun `a`, side -1 gun `b`) at pitches -89, 0 and +89 and every clip sample, `a` drawn at `τ` and `b` stowed at `1 − τ` (R6), and `b` drawn with `a` stowed. A gun sample of one inside the other's parts, or an arm-segment sample within `segment_radius` of the other gun or of the other arm's segments, is one violation.
- `k_uneven` (R5): over `τ_k = k/100`, `k = 0..100`, for each quantity `q` ∈ {segment 1 direction, segment 2 direction, gun `forward`, gun `up`} (turn in degrees), the gun's centre and the effector (distance in mm). With `total(q)` the sum of its 100 steps, any step above `2 · total(q) / 100 + f` is a violation, `f` = 0.5° for directions and 1 mm for points.
- `k_long`: the gun centre's path (the sum of its 100 steps) is longer than `2 · |B1.center − B0.center| + 200 mm`, or the effector's is longer than `2 · |T1 − E0| + 200 mm`.

The new kinds are appended to `ArmViolationKind`, and the ordering and sorting are as there.

Consistency: for the table's layout, `armLayoutReady` equals `armReadyPose` on the model state at every pitch of the set and `τ = k/10`, within 1e-6 mm.

### 4. Search (tools/arm_layout, ready stage)

- `searchArmReady(type)` takes the suit's merged row (hang, drawn and firing fixed) and descends on `x = (via_level.right, .forward, .up, via_pitch.right, .forward, .up)`.
- Objective (lexicographic): (`armReadyViolations` count, `score_r`). `score_r` = the sum over every covered (side, gun, pitch) of the gun centre's and the effector's path lengths (whole mm), so shorter paths win.
- Moves in that order: ±10, ±20, ±40, ±80 per component, minus first. Admissible iff every component stays within ±1500 mm. Take the best move (ties go to the earliest), apply it only if strictly better, and repeat. An evaluation may stop counting once it exceeds the current count.
- Starts (all run; the best final is kept by count, score, start order). `H = describe(type).height`; `m` is the midpoint of `E0` and `T1` of the side's first gun at pitch 0 (body frame). Every start has `via_pitch = (0, 0, 0)`:
  - (s1) `via_level = (m.right, m.forward, H)`;
  - (s2) `(firing[k_right_shoulder].right, root.forward, H + 100)`;
  - (s3) `(root.right, root.forward, H + 200)`;
  - (s4) `(firing[k_right_shoulder].right, 0, H)`.
- On the heavy one via pair serves both sides (mirrored for side -1), so both sides' violations count.
- Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --ready [--verbose]`. It prints `.arm_ready = {...}` ready to paste, the count and the score, and with `--verbose` every violation as `side weapon pitch kind obstacle`.
- `ArmReadySearchResult { ArmReadyPath ready; std::size_t violations; I64 score_r; }`. Deterministic.

### 5. Scene shots (art critic; `--size 1280x720` only, STATUS "Scene viewer" rule)

Loadouts as PLAN-utility-arm-layout Design §10. Output under `generated/sv/arm-weapon-ready/<script>/<suit>/`.

| Script | What | Settings |
|---|---|---|
| `arm_ready_a_sweep.sh` | The ready sampled across its duration at straight down, level and straight up, per suit; heavy both arms | `--arm-item weapon`, `--do "look:0,<p>@0,switch:5@100"` with `<p>` in -89, 0, 89, `--at 100,180,260,340,420,500` (τ = 0, 0.2, …, 1 of the 400 ms draw), cameras `side`, `back` and `front`; heavy also with `switch:4@100` (the mortar) and with `switch:4@0,switch:5@500` (left stows while right draws, `--at 500,580,660,740,820,900`) |
| `arm_ready_b_stow_grapple.sh` | The stow at level (`switch:5@0,switch:1@600`, `--at 600,680,760,840,920,1000`) and the grapple ready (`--arm-item grapple`, `--do "throw_hold:800@100"`, `--at 100` plus five evenly spaced times up to the launcher's spin-up (`armSpinupNs(k_grapple)`)), per suit, camera `side` | as stated |

### Public API sketch

```cpp
// unbound/game/loadout.hpp
/// \brief How long the utility arm's and the heavy's large arm's draw takes (developer
///   2026-10-05, PLAN-arm-weapon-ready D9: "both large draw and arm draw should consolidate at
///   400ms"). A whole multiple of `k_slot_switch_granularity`.
inline constexpr NanosecondI64 k_robot_arm_draw_duration = 400'000'000 * ns;
/// \brief (changed) ... `k_arm` and `k_large` -> `k_robot_arm_draw_duration`; `k_side_arm` as
///   before; every other class the suit's duration ...
[[nodiscard]] constexpr NanosecondI64 slotSwitchDuration(suit::SuitType suit,
    SlotWeapons const& weapons, InventorySlot slot);

// src/unbound/animation/weapon_progress.hpp
/// \brief (changed) ... the put-away runs over `k_robot_arm_draw_duration` when `carrierClass`
///   of `slots.previous` is `k_arm` or `k_large`, over the suit's `slot_switch_duration`
///   otherwise ... \pre as before.
[[nodiscard]] double slotStowProgress(PlayerState const& state, TickPoint now);

// unbound/modelling/suit/suit_geometry.hpp
/// \brief The searched via of the ready path (PLAN-arm-weapon-ready R4), body frame, side +1
///   (side -1 mirrored): the via is `via_level + via_pitch * e / 89` for an aim of elevation `e`
///   degrees. Every component a multiple of 10 mm, `|.| <= 1500 mm`.
struct ArmReadyPath { FrameOffsetMm via_level; FrameOffsetMm via_pitch;
                      constexpr bool operator==(ArmReadyPath const&) const = default; };

// src/unbound/animation/arm_ready_pose.hpp  (new target :arm_ready)
/// \brief The ease every ready quantity follows: `3 τ² − 2 τ³` for `τ` clamped to [0, 1].
[[nodiscard]] constexpr double armReadyEase(double tau);

/// \brief A weapon arm and its gun along the ready path.
struct ArmReadyPose { WeaponBoxPose gun; std::array<Vec3<Length>, 3> joint; Length slide{}; };

/// \brief The ready pose at progress `tau` (Design §2 "Pure core"): exactly the hang (`hang_joints`,
///   `hang_box`, slide `hang_slide`) at `tau <= 0`; exactly the drawn pose (`solveTwoBone(root,
///   T1, l, l, fire_hint)`, `held`, slide `drawn_slide`) at `tau >= 1`; between, with `s =
///   armReadyEase(tau)`, the effector on the quadratic Bezier `E0 -> via -> T1` (whenever within
///   `2 l` of `root`), the slide `g0 + (g1 - g0) s`, the gun axes the eased pitch about `-chest.right`
///   then the eased remainder onto `held`'s axes, the gun placed so `railClawAnchor(gun, rail,
///   slide)` is the effector (1e-9 mm), the elbow hint `slerpUnit(h0, fire_hint, s, chest.right)`
///   (`h0` the hang elbow's bend direction). Continuous in `tau` on [0, 1]; segment lengths exact
///   (relative 1e-9); gun axes unit, orthogonal, right-handed. Pure, deterministic.
/// \pre `chest` orthonormal; `l > 0`; `hang_joints` an exact two-segment chain from `root` whose
///   elbow is off its chord; `fire_hint` unit; boxes' axes unit and orthogonal; `rail` a
///   `weaponRail` result.
[[nodiscard]] ArmReadyPose armReadySolve(BoneFrame const& chest, Vec3<Length> const& root, Length l,
    std::array<Vec3<Length>, 3> const& hang_joints, WeaponBoxPose const& hang_box, Length hang_slide,
    WeaponBoxPose const& held, Length drawn_slide, WeaponPart const& rail, Vec3<Length> const& via,
    Vec3<double> const& fire_hint, double tau);

/// \brief The world via of the ready path of `state`'s suit on `side` for `aim` (Design §2):
///   `restPointOn(suit, torso, k_chest, round(via_level + via_pitch * e / 89))`, mirrored for
///   side -1, `e` the aim frame's elevation in degrees clamped to [-89, 89]. Pure.
/// \pre `aim.frame` unit; `side` +1, or -1 on a suit with a large carrier; `motion` finite.
[[nodiscard]] Vec3<Length> armReadyVia(PlayerState const& state, WeaponAim const& aim, double side,
                                       BodyMotion const& motion = {});

/// \brief The ready pose of gun `type` on `side` of `state` at `tau` (Design §2 "Runtime"):
///   `armReadySolve` of the hang, the held pose (`firingWeaponPose` of the side's slot, the
///   grapple's held pose for `k_grapple`), the reach-midpoint drawn slide, `armReadyVia` and the
///   suit's fire hint. Body-attached inputs follow `motion`, the held pose is world-referenced.
/// \pre as `hangingWeaponPose` and `firingWeaponPose`; `type` on that side's slot (or `k_grapple`
///   with the arm item `k_grapple`).
[[nodiscard]] ArmReadyPose armReadyPose(PlayerState const& state, WeaponAim const& aim, double side,
    weapon::WeaponType type, double tau, BodyMotion const& motion = {});

// src/unbound/animation/arm_layout.hpp  (additions)
/// \brief The ready pitches: -89, -75, -60, ..., 60, 75, 89 (13 values, ascending).
inline constexpr std::array<I32, 13> k_arm_ready_pitches = /* ... */;
/// \brief (ArmViolationKind gains) `k_gun_gun_moving`, `k_uneven`, `k_long`.
/// \brief The model-frame ready pose of `layout` (Design §3). \pre as `armLayoutDrawn`.
[[nodiscard]] ArmReadyPose armLayoutReady(ArmLayout const& layout, suit::SuitType suit,
    weapon::WeaponType w, double side, double pitch_deg, double tau);
/// \brief Every ready violation of `layout` (Design §3), one per `(side, gun, pitch, kind)` with
///   the first obstacle, sorted. Empty means every covered arm gun readies and stows clip-free,
///   on its rail, evenly and without a detour at every pitch of `k_arm_ready_pitches` (A3).
///   Pure, deterministic. \pre `suit` valid.
[[nodiscard]] std::vector<ArmViolation> armReadyViolations(ArmLayout const& layout, suit::SuitType suit);

// tools/arm_layout/layout_search.hpp  (addition)
struct ArmReadySearchResult { ArmReadyPath ready; std::size_t violations; I64 score_r; };
/// \brief `score_r` of Design §4. \pre `type` valid.
[[nodiscard]] I64 readyScore(suit::SuitType type, ArmLayout const& layout);
/// \brief The ready descent of Design §4 on `type`'s row: every visited state admissible;
///   `violations == armReadyViolations(layout with result.ready, type).size()`, not above the
///   best start's count; `score_r == readyScore`. Deterministic. \pre `type` valid.
[[nodiscard]] ArmReadySearchResult searchArmReady(suit::SuitType type);
```

## Acceptance criteria

Each holds for every suit, and on the heavy for both sides.

- A1 The arm-slot draw and the large-carrier draw take `k_robot_arm_draw_duration` (400 ms), and so does their put-away. Every other switch is unchanged. The hash changes once, in the named commit.
- A2 `ArmGeometry::ready` is the tool's output (or a logged hand edit), with its relations static_asserted.
- A3 `armReadyViolations(suitArmLayout(suit), suit)` is empty: asserted. It covers no clip, on the rail, no snap and no detour for the ready, the stow (the same path) and on the heavy the lockstep switch.
- A4 The ends are exact: at `τ = 0` the arm and gun equal PLAN-utility-arm-layout's hang, and at `τ = 1` its drawn pose (bit for bit through `armReadyPose`). Its A3 to A7 still hold unchanged.
- A5 Consistency: `armLayoutReady` equals `armReadyPose` (Design §3).
- A6 `armWeaponBoxPose`, `armPose`, `weaponBoxPoses` (large slot), `carrierArmPoses` (large arm) and `idleWeaponPose` (`k_large`) are the documented `armReadyPose` calls. The removed helpers are gone, and the grapple uses the same rule.
- A7 PLAN-utility-arm-layout's "Measured" items for mid-draw arm guns, grapple and large guns are closed by A3: they leave ISSUES at merge, and no Doxygen says "measured" for them any more.
- A8 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The two scripts of Design §5 run at 1280×720 into `generated/sv/arm-weapon-ready/`.

## Test contract

Never pin the via values, the step sizes or the start order beyond determinism. Pin `k_robot_arm_draw_duration`'s 400 ms (the developer's number), the ease formula, the pitch set and the evenness and detour formulas (documented contracts).

- `slotSwitchDuration`: `k_arm` and `k_large` carriers give `k_robot_arm_draw_duration`; side-arm, small, medium and melee unchanged (every suit).
- `slotStowProgress`: a just-left `k_arm` or `k_large` slot reaches 1 at `switched_at + k_robot_arm_draw_duration`; any other at the suit's duration; monotone.
- Sim: the arm slot and the heavy's large slot fire on the first tick at or after `switched_at + 400 ms` (the existing `authored_actions_test` pattern, rewritten to the constant). The HUD arm readiness follows the constant.
- `armReadyEase`: 0 at 0, 1 at 1, 1/2 at 1/2, zero slope at both ends (finite difference), monotone, clamped outside.
- `armReadySolve` (hand-made inputs):
  - exact ends;
  - the effector on the Bézier at `τ` = 1/4, 1/2, 3/4 when it is within reach;
  - the claw anchor of the gun on the effector (1e-9 mm);
  - axes orthonormal and right-handed;
  - for a hang and held pair differing only by a pitch about `−chest.right`, the gun's axes are exactly that pitch eased (no roll);
  - segment lengths exact;
  - continuity: no jump between `τ = 1e-6` and 0, or between `1 − 1e-6` and 1, beyond 1e-3 mm;
  - deterministic.
- `armReadyVia`: equals its formula at `e` = -89, 0, 89 and clamped beyond; mirrored for side -1; rides the chest under a motion.
- `armReadyPose`: equals `armReadySolve` of its documented inputs. With a motion, the hang end follows the chest and the drawn end is unchanged.
- Wiring (A6): each listed function equals the documented `armReadyPose` call for current, just-left and resting slots and for the grapple.
- `armLayoutReady`: A5.
- `armReadyViolations`:
  - Rows: A3, asserted empty for every suit.
  - Hand-made breaks that each give the named kind:
    - a via 1500 mm in front gives `k_unreached` or `k_long`;
    - a via inside the head gives `k_arm_body` or `k_gun_body`;
    - a via that drives the gun through the stows gives `k_gun_stow`;
    - a via 1500 mm behind and below the root (the path loops out and back) gives `k_long`, and on that layout at least one quantity's largest 1/100 step exceeds twice its average, giving `k_uneven`;
    - on the heavy, a via mirrored to the wrong side gives `k_gun_gun_moving`.
  - Sorted, deterministic.
- `searchArmReady`, `readyScore`:
  - determinism;
  - the documented recount;
  - admissibility;
  - `readyScore` equals the sum of the model's path lengths on a hand-made layout.
  - The light run is required in the test (may be `size = "large"`).
- Smoke: a `stepWorld` scenario with one agent per suit.
  - Each agent draws the arm gun at pitch -89, then 0, then +89 (stowing in between); the heavy also the large slot, and a direct large↔arm switch.
  - Every frame's `armPose`, `carrierArmPoses` and `weaponBoxPoses` are finite, segment lengths are exact, and each weapon arm's effector is within 1e-6 mm of its gun's claw anchor whenever `|P − R| <= 2l`.
  - During each draw, the arm-gun box centre's step between consecutive ticks is at most `3 · S / N + 1 mm`, with `S` the sum of its steps over that draw and `N` the draw's tick count (`k_robot_arm_draw_duration` over the tick length). That is twice the ease's peak-to-average ratio of 1.5, at the tick rate.
- Must not be tested:
  - the via values;
  - the exact shape of the path beyond the documented formula;
  - human arms and hand-held switches;
  - side arms in the arm slot.

## Playtest steps

Settings as PLAN-utility-arm-layout Playtest, each suit, 1280×720.

1. Look level and draw the arm gun (arm slot key). Then look straight down and draw, then straight up and draw. Stow each time with a hand-held slot key.
   - Correct:
     - the arm lifts the gun off the back and the gun tips forward over the shoulder (heavy: its side of the head) while sliding forward through the claws;
     - it settles at the aim in about 0.4 s;
     - the stow is the same motion backwards;
     - nothing passes through the helmet, the shoulders, the pack, the orbs or a stowed gun.
   - Wrong: a jump at the start or end, the gun through the head, the claws off the rail, the elbow flipping, a wide loop out to the side.
   - Over-corrected: so slow or round-about that it reads as hesitant.
2. Heavy: switch directly between the large slot and the arm slot, both ways, at level and looking down.
   - Correct: one gun stows while the other draws, and they never touch.
3. Grapple (`--arm-item grapple` loadout): hold the grapple key, release, let the cord retract.
   - Correct: the launcher readies along the same kind of path and returns to the hang.
4. Timing: after a switch to the arm slot or the large slot, the first shot comes about 0.4 s later. For the arm slot that is faster than before; for the large slot it is slower.

## Sequencing

1. **Timing (sim change, green).** Design §1, the readers and tests; the hash update in its own commit.
2. **Ready rule with a placeholder via (green; no further sim change).**
   - `ArmReadyPath` data with the placeholder `via_level = (root.right, root.forward, describe(type).height + 200)` (start s3) and `via_pitch = 0`.
   - `:arm_ready` (`armReadyEase`, `armReadySolve`, `armReadyVia`, `armReadyPose`), the wiring, the removals and the tests of each.
3. **Model (green).** `armLayoutReady`, `k_arm_ready_pitches`, `armReadyViolations`, the consistency test (A5), and a measured test that logs the placeholder's counts.
4. **Search stage (green).** `searchArmReady`, `readyScore`, `--ready`, the library test (light). Run all three suits with `--verbose` and save the outputs in the run log.
5. **Rows (green; presentation only).** Paste `.arm_ready` per suit.
6. **Assertions (green).** A3 as an assertion replacing step 3's log. Close the measured items (A7).
7. **Pictures.** The two scripts at 1280×720 for the art critic.

The plan cannot run in parallel with any plan touching `unbound/game/loadout.hpp`, `unbound/modelling/suit/`, `src/unbound/animation/{arm_*,rail_arm,carrier_arm_pose,weapon_motion,weapon_progress}` or `tools/arm_layout`. It runs after PLAN-utility-arm-layout is merged.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards it to the developer):
- (1) The best ready via leaves violations on some suit. Paste it anyway, mark A3 as measured for that suit only, run `arm_ready_a_sweep.sh` for it, and report the `--verbose` list grouped by (side, kind, gun, pitch). Include the picture paths. If the violations are all `k_unreached` or all against the hang or the drawn pose itself, say so: the fix then lies in PLAN-utility-arm-layout's values, which this plan may not move.
- (2) `k_uneven` remains only on the heavy's lockstep switch. Report it; the developer decides whether the two draws may be staggered.
- (3) Any test outside the families of this plan fails: sim other than the switch timing and the hash, net, replay, body-motion promises, thruster fields or coverage, or PLAN-utility-arm-layout's A3 to A10.

## Out of scope / follow-ups

- Step 4: arm, claw and pack meshes in high detail. Step 5: the hand-held switch motion and human arms, side arms in the utility arm's end effector.
- A sound cue on the robot-arm draw (sound design pass).
- If stop (2) is hit: a staggered lockstep (the incoming gun starts after the outgoing one clears), not designed here.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: 400 ms;
  - engineering: the ease, the 13 pitches, the 1/40 and 1/100 samples, the factor 2 with floors 0.5° and 1 mm, the 2× + 200 mm detour bound, ±1500 mm, the steps and starts;
  - inherited: the 20° chord angle, the comfort band, the solids.
- [x] No new dependency edge violates MAP.md: `animation:arm_ready` → animation (`:rail_arm`, `:arm_rig`, `:arm_chain`, `:body_motion`, `:skeleton_frame`), physics:types, modelling; `animation:arm_layout` → `:arm_ready`; `:pose`, `:weapon`, `:carrier_arm` → `:arm_ready`; no cycle, because `:arm_ready` does not include `arm_pose.hpp`, `weapon_motion.hpp` or `carrier_arm_pose.hpp`. The grapple's held pose (`detail::grappleBoxAt`) is in physics since PLAN-utility-arm-layout.
- [x] Simulation invariants hold: `stepWorld` changes only in the switch duration; one hash commit.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
