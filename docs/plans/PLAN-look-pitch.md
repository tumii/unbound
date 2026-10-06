# PLAN-look-pitch: the head and body follow the look, and the eye moves with them

Status: ready
High pair: yes (sim change with a kernel-hash re-pin, joint-limit tables rebuilt, three modules; the promise suites are the gate)
Backlog source: ISSUES.md "First-person view looks through the body at steep downward aims" (developer, 2026-10-06, defect, quoted under Goal); re-plan segment 2 of 4 of the developer's order of 2026-10-06 (run log `docs/reports/2026-10-05-player-model-redesign.md` D28 (2)). Planning decisions of 2026-10-06 with the developer: P1 the torso bends to 26° at a −89° look so the head follows to the bottom; P2 the hand-held guns follow the bent head in this plan; P3 looking up, the torso leans back to 13° ("thumper is side-arm => one handed, should be fine; also will snap on its own, so truely, only the streched arm must be able to follow").
Concept sources: csvs/unbound - core features.csv row "first person shooter with high skill ceiling with focus on..."; csvs/unbound - hud.csv row "artificial horizon, visualizing your feet's roll and pitch angles (since your view is not affected by that (apart from disableable/scalable (by default very slight) tilting)"; csvs/unbound - movement.csv row "general, puts you perpendicular to floor/wall, camera roll/pitch only influenced very little".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The developer's defect: "Right now, the eyes basically swivel inside the head downwards, leading to seeing the arm/the pack everything (it would be blocked if we drew the body in first person) => this is a defect, 1st person view must concide with what the head could see and does not look through the body. Task: model looking up and down as animation, head follows view port, as far as we manage with human motions (to conserve the classic fps feeling), but if it is not physically possible, the viewport may also change with pitch." Also: "can we have the ego bend down when aiming below the 60deg (or similar)?"

After this plan, the head turns with the view one to one. Below −60° the upper body bends further so the head follows to −89°. Above +60° the body leans back. The eye is a fixed point in the posed head, and the sim's `eyePoint`, the first-person camera, the aim ray, the marker laser and the throw origin all start from it. The hand-held guns keep clear of the bent head and out of the view ray. The view's direction stays exactly the look (concept rows: the body's pitch does not affect the view). Only the viewpoint's position moves. Segments 3 and 4 (pods and pack mounts, arm base and arm length) are planned against this body and eye.

## Scope

- In:
  - S1. A look rig in the simulation layer (`src/unbound/physics/look_rig.hpp`, new): the per-pitch torso bend and head pitch (`lookPose`) and the sagittal chain that carries a body point on the bent chest or the pitched head (`lookPointOffset`). Also the eye's offset from the feet (`lookEyeOffset`) and the look-aware steep standoff of the hand and side-arm mounts (`lookSteepStandoff`).
  - S2. Simulation follows (one sim commit, kernel hash re-pinned once): `eyePoint` becomes `feet + lookEyeOffset` along the view heading (new `eyePointForLook`), and `firingPoint` reads `lookSteepStandoff`.
  - S3. The drawn body follows the same schedule. `bodyMotionTarget` takes torso and head pitch from `lookPose` through the new `applyLookPose`. The joint-limit ranges are derived from the look constants (`k_torso_pitch_range` becomes [−14, 27]), and the tables rebuild.
  - S4. The first-person camera sits at the sim eye for the frame's look (`firstPersonEyeOffsetMm`, `updateFirstPersonCamera` by suit); the follow camera does the same. In first person the ego's look fields are not smoothed.
  - S5. The promises as tests: the drawn head carries the eye onto `eyePoint`; the view ray clears the own body and every held gun; the eye stays inside the hit capsule. Body-motion promises A, B, C and E still hold.
- Out (non-goals and follow-ups):
  - The utility arm, carrier arms, stowed guns, pack and pods are not re-laid out. The arm-layout and arm-ready searches are re-run in segment 4 (D28 (4)). `tools/arm_layout` and `tools/thruster_layout` are not run here, except under the rule in Sequencing step 3.
  - The eye's rest place in the head is unchanged: `(0, 0, eye_up)`, on the capsule axis, inside the helmet. The helmet, eyes and visor are not touched (O2).
  - No hip bend and no new `BodyMotion` field. The bend is the existing waist bend (`torso_pitch`).
  - The walking drop, ski crouch and airborne lean do not move the sim eye or the camera; they stay presentation-only, as today.
  - The third-person, chase and side-view cameras are unchanged.
  - The first-person gun's screen coverage (ISSUES "Steady-aim-frame leftovers" (d)) is measured, not fixed.
  - Remote agents' look fields stay smoothed (`k_body_motion_time_constant_ns`).

## Current state

- `src/unbound/animation/body_motion.hpp`: `BodyMotion` (`torso_pitch` positive forward, `head_pitch` relative to the chest, positive up). `torsoSkeletonPose` is the waist rule: the abdomen takes `k_waist_abdomen_share` (0.45) of the bend and turns about its bottom edge on the side away from the bend; the chest turns on top of it; the head is the chest's axes pitched by `−head_pitch` about the head joint `j[k_head]`.
- `src/unbound/animation/body_motion_drive.hpp`: `bodyMotionTarget`, where `torso_pitch = |θ|·15/90` looking down and `θ·12/90` looking up (never negative), and `head_pitch = clamp(θ·2/3, ±50°) + torso_pitch + root_pitch`. Constants `k_head_look_share`, `k_head_look_limit`, `k_torso_look_down_share`, `k_torso_look_up_share`. The file comment states promises A to G; `BodyMotionPromisesTest` (`src/unbound/animation/weapon_clearance_test.cc` ~l.817-938) tests A, B, C and E (clearance) and logs D (reach), which is measured, not promised, on the mannequin body.
- `src/unbound/animation/joint_limits.hpp`: `k_torso_pitch_range{-13, 16}` and `k_head_pitch_range{-63, 63}` (O4) are inputs to the generated joint-limit tables (`:joint_limit_gen` genrule, `joint_limit_build.cpp` poses the trunk with `torsoSkeletonPose`).
- `src/unbound/physics/weapon_pose.hpp`: `eyePoint(state) = feet + (0, 0, eyeHeightMm)`. It is read by the aim point (`effectiveAimTarget`, `weaponAim`'s elevation), the marker laser (`ballistic_aim.cpp`, `app/preview_overlays.cpp`), `firingPoint(k_throw)`, the melee pivot (`animation/weapon_motion.hpp`, `human_arm_pose.hpp`), `heldFlagPose` and `arm_pose.hpp`'s sight line. `firingPoint` turns every other mount about the shoulder line and adds `firingSteepStandoff(suit, mount)` (modelling, `unbound/modelling/suit/suit_geometry.hpp` ~l.1404, `derivedSteepStandoff` ~l.338) scaled by `aim_dir.z²`.
- `src/unbound/physics/suit.hpp`: `eyeHeightMm(t) = suitGeometry(t).eye_height` (1665 / 1840 / 2015), documented as "the one source for the first-person camera and `eyePoint`".
- `src/unbound/render/view_cameras.hpp`: `updateFirstPersonCamera(camera, ego_pos, eye_height_mm, yaw, pitch)` and `firstPersonEyeHeightMm(suit)`. Callers: `render/renderer3d_impl.cpp` l.267 (seed) and l.410, `app/follow_camera_pose.cpp` l.24. The renderer draws in first person (own body hidden) the held and stowed weapon boxes, `addFirstPersonArms`, the utility arm, the carrier arms and held items; they are posed with `ego_motion` (smoothed).
- Kernel hash `0x999096ef7d230c40` (`src/unbound/physics/kernel_identity_test.cc` l.48), unchanged by PLAN-body-proportions, which is assumed merged. That plan changes widths only; every height and depth this plan reads (`*_up`, `abdomen/chest.half_forward`, helmet) is unchanged.
- STATUS §"The body moves" (l.342: "The simulation, muzzle, held gun and camera do not move with it") and §"Guns clear the body at every pitch" (l.357) are the sections this plan changes. It closes ISSUES "First-person view looks through the body at steep downward aims".

## Design

### Decisions

- D1 (developer P1). Looking down, the torso bend is today's `|θ|·15/90` down to the knee at −60° (10°). From there it grows linearly to 26° at −89°, so `θ + torso` never passes the neck limit (−89 + 26 = −63). The head follows the look exactly over the whole downward range, and the eyes never swivel down.
- D2 (developer P3). Looking up, the torso stays upright (0) up to the knee at +60°. From there it leans back linearly to −13° at +89°. The head follows exactly while `θ + torso ≤ 63°`, which holds on all of [0, +65°]. Above that the head stays at its neck limit (world pitch up to +76° at +89°), and the eyes do the rest. The old forward bend looking up (`k_torso_look_up_share`) is deleted. Promise D (the right hand reaching the grip) is already measured only; a shortfall is logged and is no stop (the side arms snap one-handed, developer P3).
- D3. The eye is rigid in the head bone at its rest body-frame point `(0, 0, eye_up)`. The drawn head and the sim eye share one schedule (`lookPose`) and one chain formula (`lookPointOffset`). The chain repeats `torsoSkeletonPose`'s sagittal waist rule for the root-at-rest case (animation cannot be called from physics). A test ties the two together to 1e-6 mm (A3), and both Doxygen blocks name each other.
- D4. The sim eye depends only on (suit, view yaw, view pitch). It ignores drop, stride, airborne lean and ski lock, as the eye does today. The first-person camera is the same function evaluated at the frame's unquantised look, so the crosshair is the sim's aim ray.
- D5 (developer P2). The firing points follow: at a vertical downward aim, the hand and side-arm barrel lines stand in front of the bent head and bent chest by the same `clear` that `derivedSteepStandoff` keeps from the rest chest. Only `down` changes; `up` stays modelling's (leaning back moves head and chest away from an upward gun).
- D6. The head pitch is clamped to the neck limit including the airborne `root_pitch`: `head_pitch = clamp(θ + torso + root_pitch, −N, N)`. Today a leaning airborne head could leave the joint-limit range. Within the clamp, the head's world pitch is θ whenever `root_roll == 0`.
- D7. In first person, `applyLookPose` sets the ego's `torso_pitch` and `head_pitch` from the frame's pitch after smoothing, so the first-person arms never lag the camera. This applies only with the `body_motion` graphics setting on. With it off the drawn body stays upright and the camera still follows the sim eye.

### Numbers

| Constant (new home) | Value | Source |
|---|---|---|
| `k_look_neck_limit` (`physics/look_rig.hpp`) | 63° (radians in code) | O4, developer 2026-10-05 (today's `k_head_pitch_range`) |
| `k_look_bend_knee` | 60° | developer, ISSUES quote "below the 60deg (or similar)"; the same knee looking up (D2) |
| `k_torso_look_down_share` (moved from `body_motion_drive.hpp`) | 15/90 | D18 of PLAN-body-motion, unchanged |
| `k_look_bend_down_max` | 26° at the cap | D1: 89 − 63 |
| `k_look_lean_back_max` | 13° at the cap | D2, developer P3 (today's table bound) |
| `k_waist_abdomen_share` (moved from `body_motion.hpp`, same name and value) | 0.45 | D18/D19 of PLAN-body-motion |
| look cap | `k_aim_frame_max_elevation` (89°, `physics/sim_constants.hpp`) | existing |
| `k_torso_pitch_range` (`joint_limits.hpp`) | {−(13 + 1), 26 + 1} = {−14, 27}, as an expression of the look constants | J5 rule of PLAN-joint-limits: the driven extremes rounded outward, plus 1 |
| `k_head_pitch_range` | {−63, 63}, as an expression of `k_look_neck_limit` | unchanged value |

Deleted: `k_head_look_share`, `k_head_look_limit`, `k_torso_look_up_share`.

### Modules and dependencies

- `src/unbound/physics/look_rig.hpp` (new, header-only) goes into `//src/unbound/physics:types` next to `weapon_pose.hpp`. It includes `physics/suit.hpp`, `physics/sim_constants.hpp`, `unbound/modelling/suit/skeleton.hpp` (`suitSkeleton`), `suit_geometry.hpp` and `core/units.hpp`. These are existing edges (physics → modelling); no new package edge.
- `weapon_pose.hpp` includes `look_rig.hpp`.
- `animation/body_motion.hpp` includes `physics/look_rig.hpp` (animation → physics already exists) for `k_waist_abdomen_share`.
- `animation/joint_limits.hpp` includes it for the ranges.
- `render/view_cameras.hpp/.cpp` uses `look_rig.hpp` (render → physics exists).
- `modelling` gains one constexpr helper, `steepAimClear` (below), so physics and `derivedSteepStandoff` share `clear`. Modelling stays → common only.
- Threads: the sim reads `lookEyeOffset` and `lookSteepStandoff` inside `stepWorld` (pure; `lookSteepStandoff` caches per (suit, mount) in a function-local `static const` table built on first use, which is thread-safe and deterministic). The render thread calls the same functions.

### Public API sketch

`src/unbound/physics/look_rig.hpp`:

```cpp
/// \brief The upper body's bend and the head's pitch for one look: `torso_pitch` as
///   `BodyMotion::torso_pitch` (radians, positive bending forward at the waist), `head_pitch` as
///   `BodyMotion::head_pitch` (radians, the head relative to the chest, positive up).
struct LookPose {
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    constexpr bool operator==(LookPose const&) const = default;
};

/// \brief Which bone carries a body point in `lookPointOffset`.
enum class LookCarrier : U8 { k_chest, k_head };

/// \brief The torso bend and head pitch a body standing upright (no root motion) takes to look at
///   elevation `view_pitch` (radians, positive up).
/// \pre `view_pitch` finite.
/// \detail With `θ = clamp(view_pitch, -C, C)` (`C = k_aim_frame_max_elevation`), `K =
///   k_look_bend_knee`, `N = k_look_neck_limit`:
///   - `torso_pitch`: `-θ * k_torso_look_down_share` for `-K <= θ <= 0`; for `θ < -K`,
///     `K * k_torso_look_down_share + (-θ - K) * (k_look_bend_down_max - K *
///     k_torso_look_down_share) / (C - K)`; `0` for `0 <= θ <= K`; for `θ > K`, `-(θ - K) *
///     k_look_lean_back_max / (C - K)`.
///   - `head_pitch = clamp(θ + torso_pitch, -N, N)`.
///   Consequences: both fields are continuous in `view_pitch`; `torso_pitch` is non-increasing
///   in `view_pitch`, `0` exactly on `[0, K]`, `k_look_bend_down_max` at `-C` and
///   `-k_look_lean_back_max` at `+C`, and constant beyond `±C`; `lookPose(0)` is `LookPose{}`
///   exactly. `head_pitch - torso_pitch` (the head's world pitch) equals `θ` (1e-12) for every
///   `θ` with `|θ + torso_pitch| <= N`, which holds on all of `[-C, 65°]`; above that it is
///   `N - torso_pitch`, which is increasing and below `θ`. Pure; independent of the suit.
[[nodiscard]] LookPose lookPose(double view_pitch);

/// \brief Where body-frame point `rest_point` lies when carried by `carrier` of `suit`'s
///   skeleton bent by `pose` with the feet at the origin and no root motion: its offset from the
///   feet along the body's forward and world up (mm). The sideways component is unchanged by any
///   pitch and is not returned.
/// \pre `suit` valid; both fields of `pose` finite.
/// \detail The sagittal form of `torsoSkeletonPose` (animation/body_motion.hpp) for `BodyMotion{
///   .torso_pitch = pose.torso_pitch, .head_pitch = pose.head_pitch}` with `root_pitch ==
///   root_roll == 0` and no drop or stride (that function's waist rule, restated here because
///   the simulation cannot call animation; A3 ties the two to 1e-6 mm). Write `rot_x(f, u) = (f
///   cos x + u sin x, u cos x - f sin x)` for the pitch by `x` (positive forward) of a vector
///   `(forward, up)`. With `p = pose.torso_pitch`, `j = suitSkeleton(suit).joint` (every trunk
///   joint has forward 0), `a = abdomen.half_forward`, `c = chest.half_forward` of
///   `suitGeometry(suit).body_proportions`:
///   - `p == 0`: the chest origin `C = (0, j[k_chest].up)`.
///   - `p != 0`: `s = sign(p)`, `q = p * k_waist_abdomen_share`; the abdomen origin `A = (0,
///     j[k_abdomen].up) + rot_q(s a, 0) - (s a, 0)`; `J = A + rot_q(0, j[k_chest].up -
///     j[k_abdomen].up)`; `C = J - rot_q(s c, 0) + rot_p(s c, 0)`.
///   - `k_chest`: `C + rot_p(r.forward, r.up - j[k_chest].up)`.
///   - `k_head`: with the head joint `H = C + rot_p(0, j[k_head].up - j[k_chest].up)`, `H +
///     rot_{p - pose.head_pitch}(r.forward, r.up - j[k_head].up)`.
///   (`r = rest_point`; `rest_point.right` is ignored.) For `LookPose{}` the result is exactly
///   `(rest_point.forward, rest_point.up)`. Pure.
[[nodiscard]] LookOffset lookPointOffset(suit::SuitType suit, LookPose const& pose,
                                         LookCarrier carrier, FrameOffsetMm rest_point);

/// \brief A sagittal offset from the feet: `forward` along the body's horizontal heading and
///   `up` along world up (mm).
struct LookOffset {
    Length forward{};
    Length up{};
};

/// \brief The eye's offset from the feet of `suit` looking at elevation `view_pitch`:
///   `lookPointOffset(suit, lookPose(view_pitch), k_head, (0, 0, eyeHeightMm(suit)))`.
/// \pre `suit` valid; `view_pitch` finite.
/// \detail Exactly `(0, eyeHeightMm(suit))` at `view_pitch == 0`. Continuous in `view_pitch`.
///   For every suit and every `view_pitch`, `|forward|` is below `describe(suit).radius` (the eye
///   stays inside the hit capsule). Pure.
[[nodiscard]] LookOffset lookEyeOffset(suit::SuitType suit, double view_pitch);

/// \brief The steep-aim standoff the simulation uses for `mount` of `suit`: modelling's rest-body
///   `firingSteepStandoff(suit, mount)` with `down` raised, where needed, to clear the body bent
///   for a vertical downward look.
/// \pre `suit` valid; `mount != FiringMount::k_count`.
/// \detail `k_left_shoulder`, `k_right_shoulder`, `k_throw`: `{0, 0}`. `k_hand`, `k_sidearm`:
///   with `T = firingSteepStandoff(suit, mount)`, `L = bodyLandmarks(p)` (`p` the suit's body
///   proportions), `P = lookPose(-k_aim_frame_max_elevation)`, `clear = steepAimClear(h)` (`h`
///   the held half height `derivedSteepStandoffs` uses for that mount), `lift = o.up + eye_height
///   - p.shoulder_up` (`o = firingOffset(suit, mount)`), `F_head = lookPointOffset(suit, P,
///   k_head, L.head_center).forward + L.head_reach`, `F_chest = lookPointOffset(suit, P,
///   k_chest, (0, L.chest_front, p.shoulder_up)).forward`: `up = T.up`, `down = max(T.down,
///   ceil_mm(max(F_head, F_chest) + clear - lift))`. So at a vertical downward aim the barrel
///   line stands at least `clear` in front of both the bent head's reach and the bent chest's
///   front at shoulder height, and never closer than before. Computed once per (suit, mount);
///   deterministic. Pure.
[[nodiscard]] SteepStandoff lookSteepStandoff(suit::SuitType suit, FiringMount mount);
```

(Declare `LookOffset` before `lookPointOffset` in the header; the order above is for reading.)

`unbound/modelling/suit/suit_geometry.hpp`:

```cpp
/// \brief The clearance a steep-aim standoff keeps between a held gun of half height
///   `held_half_up` and the body: `held_half_up + 2 * k_weapon_trigger_half_extents.up +
///   k_steep_aim_margin`. `derivedSteepStandoff` and physics' `lookSteepStandoff` both use it.
/// \pre `held_half_up >= 0`.
[[nodiscard]] constexpr MilliMeterI32 steepAimClear(MilliMeterI32 held_half_up);
```

`firingSteepStandoff`'s `\brief` gains "the rest-body bound; the simulation reads physics' `lookSteepStandoff`". Its values do not change.

`src/unbound/physics/weapon_pose.hpp` (changed):

```cpp
/// \brief The eye point of `state`'s suit for a look of yaw `yaw` and elevation `pitch`
///   (radians): `feet + h * f + (0, 0, u)`, `h = (cos yaw, sin yaw, 0)`, `(f, u) =
///   lookEyeOffset(state.suit_type, pitch)`.
/// \pre `state.suit_type` valid; `yaw`, `pitch` finite.
/// \detail At `pitch == 0` exactly `feet + (0, 0, eyeHeightMm(state.suit_type))` (the eye of
///   before). Translating `state.body.position` translates the result; changing `yaw` turns it
///   about the vertical through the feet. Pure.
[[nodiscard]] Vec3<Length> eyePointForLook(PlayerState const& state, double yaw, double pitch);

/// \brief The suit's eye point for its committed look: `eyePointForLook(state,
///   yawFromQuantum(state.look.view_yaw), pitchFromQuantum(state.look.view_pitch))`.
[[nodiscard]] Vec3<Length> eyePoint(PlayerState const& state);
```

`firingPoint`'s Doxygen: replace `firingSteepStandoff` by `lookSteepStandoff` in the formula and in the vertical-aim paragraph ("at `(0, 0, -1)` the point lies `lift + T.down` in front …" is unchanged in form, with `T = lookSteepStandoff`). Add one sentence: "`T.down` clears the body bent by `lookPose` at a vertical downward look (`lookSteepStandoff`)". `k_throw` stays rigid about `eyePoint(state)`.

`src/unbound/physics/suit.hpp`: `eyeHeightMm`'s `\brief` becomes "The eye's rest height above `t`'s feet (a level look): `suitGeometry(t).eye_height`. The eye moves with the look: `lookEyeOffset`".

`src/unbound/animation/body_motion_drive.hpp`:

```cpp
/// \brief `motion` with its look fields set for elevation `view_pitch`: with `P =
///   lookPose(view_pitch)`, `torso_pitch = P.torso_pitch` and `head_pitch =
///   clamp(clamp(view_pitch, -C, C) + P.torso_pitch + motion.root_pitch, -N, N)` (`C =
///   k_aim_frame_max_elevation`, `N = k_look_neck_limit`); every other field unchanged.
/// \pre every field of `motion` finite; `view_pitch` finite.
/// \detail With `motion.root_pitch == 0` the result's look fields are exactly `lookPose`'s. With
///   `root_roll == 0` and the clamp inactive, the head bone's `forward` of `torsoSkeletonPose`
///   has world pitch `clamp(view_pitch, -C, C)`. Pure.
[[nodiscard]] BodyMotion applyLookPose(BodyMotion motion, double view_pitch);
```

`bodyMotionTarget`'s `\detail`: the `torso_pitch` and `head_pitch` bullets are replaced by "`torso_pitch` and `head_pitch`: `applyLookPose(m, θ)` applied last, `m` the motion of the other rules (so `head_pitch` sees the lean's `root_pitch`)". The rest of its contract is unchanged. The file comment's promise list keeps A to G; D's measured figures are re-measured and replaced (Sequencing step 3).

`src/unbound/animation/joint_limits.hpp`: `k_torso_pitch_range{-(k_look_lean_back_max_deg + 1), k_look_bend_down_max_deg + 1}` and `k_head_pitch_range{-k_look_neck_limit_deg, k_look_neck_limit_deg}`. Add whole-degree `constexpr double` twins `k_look_*_deg` next to the radian constants in `look_rig.hpp`, with the radian ones defined from them. Doxygen states the J5 rule against the new driven extremes.

`src/unbound/render/view_cameras.hpp` (`firstPersonEyeHeightMm` deleted):

```cpp
/// \brief The first-person eye's offset from the ego's feet (mm) for `suit_type` looking along
///   (`heading_yaw`, `view_pitch`): `(f cos heading_yaw, f sin heading_yaw, u)` with `(f, u) =
///   lookEyeOffset(suit_type, view_pitch)` in mm. The same point the simulation's
///   `eyePointForLook` gives for that look.
/// \pre `suit_type < suit::SuitType::k_count`; angles finite.
/// \detail At `view_pitch == 0`: `(0, 0, eyeHeightMm(suit_type))`. Pure.
[[nodiscard]] unbound::render3d::Vec3 firstPersonEyeOffsetMm(unbound::suit::SuitType suit_type,
                                                             double heading_yaw, double view_pitch);

/// \brief Positions the first-person camera at `ego_pos + firstPersonEyeOffsetMm(suit_type,
///   heading_yaw, view_pitch)`, looking along (`heading_yaw`, `view_pitch`). No dolly.
/// \detail Leaves `camera->vertical_fov` untouched and sets `camera->roll = 0`, as before.
void updateFirstPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos,
                             unbound::suit::SuitType suit_type, double heading_yaw,
                             double view_pitch);
```

`app/follow_camera_pose.hpp`: its first-person sentence becomes "at the anchor plus `render::firstPersonEyeOffsetMm(agent.suit_type, look yaw, look pitch)`".

Renderer (`render/renderer3d_impl.cpp`, no new public API): the seed call passes `suit::SuitType::k_light, 0.0, 0.0`. The frame call passes `anchor_suit, s.look_heading_yaw, s.look_view_pitch`. In first person, where `ego_motion` is resolved, set `ego_motion = applyLookPose(ego_motion, s.look_view_pitch)` when the `body_motion` setting is on and `s.view_mode == ViewMode::k_first`, before any ego draw reads it.

## Acceptance criteria

- A1. `lookPose`, `lookPointOffset`, `lookEyeOffset`, `lookSteepStandoff`, `eyePointForLook`, `applyLookPose`, `firstPersonEyeOffsetMm` and `steepAimClear` exist with the Doxygen above; `k_head_look_share`, `k_head_look_limit`, `k_torso_look_up_share` and `firstPersonEyeHeightMm` are gone; `k_waist_abdomen_share` and `k_torso_look_down_share` live in `physics/look_rig.hpp` only.
- A2. For every suit and every quantised view pitch with `pitchFromQuantum(view_pitch) == 0`, `eyePoint` is bit-identical to `feet + (0, 0, eyeHeightMm)`. The kernel hash changes in exactly one commit (Sequencing step 2) and is re-pinned there.
- A3. Drawn head = sim eye: for every suit, yaw in {0°, 37°, 200°} and view pitch from −89° to +89° in 1° steps, a grounded, still, not-skiing state with that look gives `bonePoint(head, (0, 0, eye_up) − j[k_head])` of `torsoSkeletonPose(state, aim.frame, bodyMotionTarget(state, aim))` equal to `eyePoint(state)` within 1e-6 mm.
- A4. View ray clear of the body: in the setting of A3 (also at view pitch exactly ±90° quantum), every sample of the view ray from `eyePoint(state)` along `aimDirFromViewAngles(state)` at 5 mm steps over (0, 3000 mm] lies outside (`posedBodyPartOutsideMm >= 0`) every part of `posedBodyPartPoses(state, aim, now, bodyMotionTarget(state, aim))` in the drawn layer except `k_head`, the backpack and feet included. This holds for every suit.
- A5. The eye stays in the hit capsule: for every suit and view pitch in [−90°, +90°] (1° steps plus both ends), `|lookEyeOffset(suit, θ).forward| < describe(suit).radius`.
- A6. Guns out of the view ray: in the setting of A3, with the aim target on the view ray at 10 m and at 1 km, for every suit, every hand and side-arm carrier class the suit has and every weapon such a carrier holds (`FiringWeaponPoseClearanceTest`'s enumeration), no ray sample of A4 lies strictly inside `firingWeaponPose`'s box.
- A7. Body-motion promises A (standing, −89..+89), B, C and E (clearance) hold. `BodyMotionPromisesTest` and `FiringWeaponPoseClearanceTest` pass unchanged in their predicates on the new schedule. D's reach figures are re-measured and the drive header's measured paragraph is rewritten with the new numbers.
- A8. The joint-limit tables are built for `k_torso_pitch_range == {-14, 27}` and `k_head_pitch_range == {-63, 63}`, both expressions of the look constants. For every suit the trunk posed at the four corners (torso −14 / 27 × head ±63) has no core-layer self-overlap among trunk parts (`bodySelfOverlaps` at the lattice the joint-limit tests use). Every existing joint-limit test passes.
- A9. `lookSteepStandoff(s, m).down >= firingSteepStandoff(s, m).down` and `.up ==` for the hand and side-arm mounts of every suit; `{0, 0}` for the others. `firingPoint` reads it.
- A10. The first-person camera position equals `ego_pos + firstPersonEyeOffsetMm(suit, yaw, pitch)`, and for a quantised look it equals `eyePoint` within 1e-6 mm. `follow_camera_pose` uses the same function.
- A11. In first person with `body_motion` on, the ego's drawn `torso_pitch` and `head_pitch` are `applyLookPose`'s for the frame's pitch on every frame (no lag); third person and remote agents keep the smoothed motion.
- A12. Logged, not promised (in the handover journal and the coder's report, per suit): the eye's offset at −89, −60, −30, 0, +60 and +89°; its largest movement per degree of pitch; the largest cone half angle about the view ray clear of the drawn body at −89, −75 and −60° (5° steps up to 45°, 64 rays per cone); the hand and side-arm `down` before and after; the thrown-round own-capsule cases of ISSUES "Thruster-orbs leftovers" (d) re-measured.

## Test contract

The tester works from the headers. Relations, not tuning values: do not pin 60, 26, 13, 15/90, 0.45, any eye coordinate, any standoff in mm, or the follow limit except as the documented "[−89°, +65°]" contract.

- `lookPose(view_pitch)`:
  - Classes: level; down within the knee; down beyond the knee; up within the knee; up beyond the knee; beyond ±cap; non-finite (precondition violation, undefined, not tested).
  - Assert: `lookPose(0) == LookPose{}` exactly. `torso_pitch` non-increasing over a 0.1° sweep of [−95°, 95°]; zero on [0, K] (sample K via the documented "zero exactly on `[0, K]`": test 0, 1°, 30° and the largest sampled value where it is still zero, never the literal knee); positive below 0, negative near +cap. Continuity: neighbouring 0.01° samples differ by < 0.01 rad in both fields. Constant beyond ±cap (95° equals 89°). `|head_pitch| <= k_look_neck_limit` everywhere. `head_pitch - torso_pitch == θ` (1e-12) on [−89°, 65°] at 1° steps. Above that `head_pitch == k_look_neck_limit` and the world pitch is below θ and increasing.
- `lookPointOffset`:
  - Classes: `LookPose{}` (exact rest point, both carriers); torso only; head only; both, either sign of torso.
  - Assert: exact identity at `LookPose{}`. A head-only change leaves every `k_chest` result unchanged and moves a `k_head` point on a circle about the head joint (`lookPointOffset(k_head, j[k_head])` is the joint and does not move with `head_pitch`). Distances between two points on the same carrier are preserved (1e-9). Tie to animation (this is A3's core, in an animation test): for torso and head pitches on a grid within the joint ranges, `torsoSkeletonPose` with `BodyMotion{.torso_pitch, .head_pitch}` at yaw 0 carries `(0, f, u)` on the chest or head bone onto `(f', 0, u')`-equivalent world offsets matching `lookPointOffset` within 1e-6 mm, for every suit.
- `lookEyeOffset`: exact `(0, eyeHeightMm)` at 0; continuity; A5. Forward at −89° is larger than at 0 (the eye moves forward when looking down), and up at −89° is lower than at 0. The direction is a contract statement; the amounts are not.
- `eyePointForLook` / `eyePoint`: A2's bit identity at pitch 0; translation; rotation about the vertical by the yaw (1e-9 mm); `eyePoint(state) == eyePointForLook(state, yawFromQuantum(...), pitchFromQuantum(...))` exactly.
- `lookSteepStandoff`: A9's relations for every suit and mount. At the vertical downward aim `(0, 0, -1)`, `firingPoint` for hand and side arm lies at least `steepAimClear(h)` in front of `max(F_head, F_chest)` along the heading (recompute F from `lookPointOffset` and the landmarks as the Doxygen says). It is not pinned in mm. `mount == k_count` is a precondition violation, not tested.
- `steepAimClear`: equals the documented sum; `derivedSteepStandoff` is unchanged for every suit (the modelling table and its tests stay green).
- `applyLookPose`: zero `root_pitch` gives exactly `lookPose`'s fields. Other fields are copied bit for bit. A positive `root_pitch` adds to `head_pitch` until the clamp. The clamp holds for `root_pitch = ±k_air_lean_max` at every pitch.
- `bodyMotionTarget`: replace `TheTorsoIsUprightAtALevelLookAndBendsMoreTheFurtherItLooksEitherWay`, `TheHeadsWorldPitchIsTheClampedShareOfTheLook` and `PastTheClampPitchTheHeadHoldsItsLimitOnBothSides` by tests of the new contract: look fields equal `applyLookPose(·, θ)`'s, and the head bone's world pitch equals θ on the follow range with `root_roll == 0`. `StandingTheChestMeetsTheAbdomenWithoutAGapAtEveryPitch` must now also cover the negative (lean-back) torso; it stays as is if it already sweeps −89..+89.
- `firstPersonEyeOffsetMm` / `updateFirstPersonCamera`: offset at pitch 0 is `(0, 0, eyeHeightMm)`; it equals `eyePointForLook(state at origin, yaw, pitch)` in mm doubles (1e-6); camera position, yaw, pitch and roll 0 as documented. Update `view_cameras_test.cc` l.156 and l.476 and `follow_camera_pose_test.cc` l.33 and l.69 to the new signature and relation (no literal eye heights).
- A4, A5, A6, A8 as their own tests (animation: `look_pitch_view_test.cc`, new). A7 by the existing suites.
- Smoke (`look_pitch_smoke_test.cc`, animation, through the entry points the app uses): for each suit, a grounded still state with a side arm in hand (`k_pistol` on the side-arm carrier) and view pitch −89°. Build `aim = weaponAim(state)` and `motion = bodyMotionTarget(state, aim)`. Check:
  - (i) `firstPersonEyeOffsetMm` plus the feet equals `eyePoint(state)`;
  - (ii) the posed head carries the rest eye there (A3);
  - (iii) the view ray clears the drawn body and the held pistol box (A4, A6);
  - (iv) the pistol box clears the posed body (the clearance predicate of `FiringWeaponPoseClearanceTest`);
  - (v) one `stepWorld` tick with the fire input spawns the round at `firingPoint(state, aim.frame, k_sidearm)`, outside every drawn part except the holding arm.
  The kernel identity test is re-pinned, not weakened.
- Must not be tested: the tuning constants' values, exact eye coordinates, the cone angles and per-degree speeds of A12 (logged only), table node counts, the smoothing time constant.

## Playtest steps

Settings: `./play --host`, map rolling hills, graphics `body_motion` on, `suit_model` body and then mesh, FOV default, first-person tilt default. Repeat for light, medium and heavy with the pistol (side arm) and a medium gun.

1. First person, standing still. Look slowly from level down to straight down.
   - Correct: down to about −30° the view feels like today; past −60° the viewpoint glides forward and lower. At straight down you see the ground just ahead of your toes; the gun stays in the upper right of the screen and never covers the crosshair; no utility arm, pack or carrier arm enters the picture.
   - Wrong: the gun or an arm slides across the crosshair, or something from your back appears.
   - Over-corrected: the view lurches or bobs noticeably between level and −45°, or the viewpoint jumps instead of gliding.
2. First person, flick the mouse between +60° and −89° quickly. Correct: the first-person arms and gun stay locked to the view, with no trailing. Wrong: the arms lag and catch up.
3. First person, look straight up. Correct: smooth; the gun stays visible on the right; nothing from the helmet or arm crosses the centre. (The utility arm at +70/+80 is a known segment-4 item; note it, do not fail it.)
4. Third person (`--configure` or Z), aim from +89° to −89°.
   - Correct: below −60° the upper body visibly bends forward, to about a quarter turn of the waist at straight down, and the helmet faces the look all the way. Above +60° the body leans back, and the helmet faces up until the last few degrees.
   - Wrong: the helmet points somewhere other than the crosshair below +65°, the chest folds into the hips, or the gun passes through the helmet at steep down.
5. Throw a grenade and fire the marker laser (if bound) at −80°: they leave from in front of the face/hands, not from inside the body.
6. Replays recorded before this plan no longer play (kernel change); expected.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own unless it says otherwise. Steps 1 → 2 → 3 → 4 → 5 run in order (each reads the previous step's declarations). The plan can run in parallel with no plan that touches `body_motion*.hpp`, `weapon_pose.hpp`, `joint_limits.hpp`, `view_cameras.*` or the kernel hash.

1. Look rig, no consumer (no behaviour change).
   - Add `src/unbound/physics/look_rig.hpp` to `:types` with the constants, `LookPose`, `LookCarrier`, `LookOffset`, `lookPose`, `lookPointOffset`, `lookEyeOffset` and `physics/look_rig_test.cc` (new `cc_test`).
   - Move `k_waist_abdomen_share` into it (same name and value; `body_motion.hpp` includes it, and its Doxygen points at `lookPointOffset` as the sagittal twin).
   - Add the animation tie test (`animation/look_rig_consistency_test.cc`, `lookPointOffset` against `torsoSkeletonPose` for arbitrary torso/head pitches).
   - Add `steepAimClear` and route `derivedSteepStandoff` through it (values identical; modelling tests green).
   - Add `lookSteepStandoff` with tests, not yet read by `firingPoint`.
   - Kernel hash unchanged.
2. Simulation follows (one commit, the only kernel-hash change):
   - `eyePointForLook`, `eyePoint` via `lookEyeOffset`; `firingPoint` reads `lookSteepStandoff`.
   - Update `eyeHeightMm`'s and `firingPoint`'s Doxygen; update `weapon_pose_test.cc` (l.550-736, l.1181) to the new accessor (relations, as before).
   - Re-pin `k_kernel_identity_hash`.
   - Run the arm-layout and arm-ready reproducibility tests (`layout_search_test`, `arm_ready_layout_test`). If one fails because the rows are no longer the search's output, regenerate the affected rows with the tool's documented command in this same commit, so the hash still changes once. Log the before/after violation counts in the handover journal.
   - Steadying-range and reach figures documented in `human_arm_pose.hpp` that move are re-measured and rewritten here.
3. Drawn body follows:
   - `applyLookPose`; `bodyMotionTarget` uses it; delete `k_head_look_share`, `k_head_look_limit`, `k_torso_look_up_share`; move `k_torso_look_down_share`.
   - `joint_limits.hpp` ranges from the look constants (the tables regenerate through the existing genrule).
   - Rewrite the three `bodyMotionTarget` tests (Test contract) and the drive header's promise D figures.
   - A7 and A8 must pass here.
   - No kernel-hash change (presentation only).
4. Camera:
   - `firstPersonEyeOffsetMm` and the new `updateFirstPersonCamera`; delete `firstPersonEyeHeightMm`.
   - Renderer seed and frame calls; `follow_camera_pose`; the first-person `applyLookPose` override (A11); tests.
5. Promise tests and measurements:
   - `look_pitch_view_test.cc` (A4, A5, A6, A8's trunk check if not already in step 3) and `look_pitch_smoke_test.cc`.
   - A12 logging (a throwaway probe or `RecordProperty` in the tests; nothing pinned).
   - Pictures for the art critic. Use `bazel run //tools/scene_viewer -- --out $TMPDIR/look_pitch/<suit>_<pitch>_<camera> --map $PWD/bazel-bin/maps/rolling_hills_1600x1600.fpsmap --suit <light|medium|heavy> --camera <first|side|front> --do 0:look:0,<pitch>@0 --at 500`, run for pitch in {−89, −75, −60, −30, 0, 60, 89}. Add `--suit-model mesh` for one extra set of first-person pictures at −89 and +89.

Stop conditions (stop, report, wait for the developer):
1. Any trunk self-overlap at the new torso extremes (A8), or a joint-limit rest/scenario test fails because of the wider range. Report suit, pair and depth.
2. A7 fails: a gun enters the body standing at any pitch or in B, C or E. Report suit, gun, pitch and depth, and whether the head or chest is hit.
3. A4 or A6 fails on any suit or pitch. Report the part (or gun) and the pitch range.
4. A5 fails (the eye leaves the capsule).
5. The kernel hash changes in any step other than 2.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
