# PLAN-suit-body-model: suits drawn as a primitive body, with the capsule kept as a low-fidelity graphics option

Status: ready
High pair: no
Depends on: PLAN-modelling-firing-positions (merged first; this plan builds on its `//unbound/modelling:suit`, `FrameOffsetMm`, `bodyPoint` and firing positions).
Backlog source: docs/backlog/NEXT--3--major-rendering-pass.md, section "better suit approx" (quoted under Goal).
Concept sources:
- csvs/unbound - armors - public summary.csv rows:
  - ",differences,"silhouette of light/medium/heavy armor is distinct, notable difference in size...""
  - ",thrusters, general,"build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""
  - ",utility arm, general,"...along the 'spine' of the armors there is an array of small robotic arms. in addition to those, there is one major (main-) arm at the top of the array (between upper shoulders).""
- csvs/unbound - numbers - armors.csv rows ",heigth [m],1.8,2,2.2" and ",#thrusters,2,4,8".
- csvs/unbound - artwork prompt draft.md:
  - "main thruster is the bottom of the backpack"
  - "secondary thrusters are embedded into shafts of the boots and shoulders"
  - "All suits feature a deeply integrated backpack, i.e., rather a ridge along the upper spine."
  - "prominent robotic arm ... situated at the top of the backpack"
  - "the secondary color is used for the thrusters and visor/eyes only"
  - heavy: "Shoulds are built up for mounting heavy weaponary"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Today every suit is drawn as its collision capsule, so light, medium and heavy differ only in size and a player cannot read facing, limbs or where a weapon is held. The draft asks for a "better suit approx":
- "model suits as set of capsules; arms and legs are two capsules; all joints are orbs; lower and upper torso maybe blocks; head as orb, neck as cylinder; feet as lying capsules (or blocks)"
- "adapt positions of thrusters and utility arm"
- "no animations for the suit in the first pass, utility arm stays animated, but parameter might change"

This plan adds that body to `modelling:suit` as integer data, poses it in `pose`, and draws it in both backends. The developer's instruction for this plan (2026-09-27): "the capsule render shall remain in-game as low-fidelity graphics option".

## Scope

In:
1. `modelling:suit`:
   - per-suit `BodyProportions` (integer mm)
   - body part data types
   - a constexpr builder producing each suit's 26 body parts
   - `suitBody(t)`
2. `modelling:suit`: the thrusters, the utility-arm root and the idle weapon positions are **derived from the body proportions**. They replace the literal tables of PLAN-modelling-firing-positions. Firing positions and eye height are unchanged.
3. `pose`: `pose/body_frame.hpp` (`bodyPoint`, moved from `weapon_motion.hpp`) and `pose/body_pose.hpp` (`bodyPartPoses`: world-space parts from state and heading).
4. `render:api`: `SuitModel { k_body, k_capsule }` with tokens, and `FrameScene::suit_model`.
5. `config`: graphics key `suit_model = body | capsule`, default `body`, applies live.
6. 3D backend draws the body (`render::addSuitBody`) for every agent and the ego, or the capsule when `suit_model = capsule`.
7. 2D backend draws the body projected into the slice, or the capsule.
8. `tools/scene_viewer`: flag `--suit-model body|capsule` (default `body`).
9. The utility arm's idle keyframes may be retuned (Light-suit mm) only where an existing arm invariant fails because the root moved.

Out (do not add):
- **The hit and collision volume stays the capsule** (developer decision 2026-09-27; fitting hits to the body is a balance change for its own plan).
- The shield shell, the overcharge outline, the spawn-hold shell and the skiing glow stay capsule-derived in both modes: they represent the hit volume and effects, not the body.
- No suit animation: the body is static in the heading frame. It ignores pitch and does not walk, lean or react to aim. The arms hold a static ready pose (developer decision).
- The utility arm's size stays 300/500/700 mm segments (developer decision). Resizing it to "a normal arm" goes with the throw-origin and return-trajectory follow-up.
- The arm array (small back arms, 1/2/3 pairs), hands gripping the held weapon (IK), a reload animation, rounded blocks, and faction silhouettes (core/deep) are not in scope.
- The own body in first person stays hidden, as the capsule is today.
- No wire, map-format or key change.

## Current state

After PLAN-modelling-firing-positions:
- `unbound/modelling/suit/suit_geometry.hpp` holds `SuitGeometry` with `eye_height`, `thrusters` (literal table), `arm` (literal root; segment length/radius 300/500/700 and 40/67/93), `firing` (literal, developer-approved) and `idle` (literal) for each suit, plus `k_suit_geometries` with its static_asserted invariants.
- `src/unbound/pose/weapon_motion.hpp` has `detail::bodyPoint(state, heading, FrameOffsetMm)`, `idleWeaponPose`, and so on.
- `src/unbound/pose/arm_pose.hpp` reads `ArmGeometry` (root, `armKeyframeScale`).
- `render/entity_effects.cpp` draws thrusters from `suitThrusters`.

Suit drawing today:
- **3D** (`render/renderer3d_impl.cpp`, agent loop ~line 1188 and ego block ~line 1229): `m_entity->addCapsule(render::suitMeshIndex(suit), feet, color)`, then the shield shell (`addTranslucentCapsule`, `k_shield_shell_inflate_scale`), the overcharge outline (`addOutlineCapsule`), `render::addSkiingGlow`, `addThrusters`, `addMeleeSwing`, `addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addGrappleLine`. The ego's body is skipped in first person.
- `EntityRenderer` (`render/entity_renderer.hpp`) offers `addSphere`, `addOrientedBox`, `addOrientedCylinder` and the capsule-mesh calls. The arm's segments are already drawn as a cylinder plus end spheres (`entity_effects.cpp` `addArmSegment`).
- **2D** (`render/renderer.cpp` `drawPlayer` ~line 1357): shield and overcharge borders as larger `drawCapsule`s behind, then `drawCapsule(... color)`, `drawBottomCapGlow`, weapons, arm, and `drawCapsuleStatusBars` above the capsule top. Available projections:
  - `drawSweptCapsule(from_s, from_z, to_s, to_z, radius)`
  - `drawSegmentRect`
  - `drawScreenFilledCircle`
  - `drawWeaponBoxRect(slice, WeaponBoxPose)` (projects the forward×up face)
  - `sliceCoordinate(slice, x, y)` = `dot(p - origin, slice.direction)`, screen-right = `slice.direction`, screen-up = world z
- **Config**: `GameConfig` graphics fields (`config/game_config.hpp`); descriptors in `config/game_config_fields.cpp` (`EnumField` as for `render_mode`/`view_mode`); `app/config_menu.cpp` `fieldAppliesLive`; `configs/default.graphics.cfg` is pinned complete by `config:default_config_files_test`.
- `render/entity_visual_tuning.hpp` has `k_arm_darken_scale = 0.8`.

## Design

### Body data (`unbound/modelling/suit/body.hpp`, in target `:suit`)

```cpp
enum class BodyPartShape : U8 { k_sphere, k_capsule, k_cylinder, k_box };
enum class BodyPartKind : U8 { k_head, k_visor, k_neck, k_chest, k_abdomen, k_backpack,
                               k_shoulder_joint, k_upper_arm, k_elbow_joint, k_forearm, k_hand,
                               k_hip_joint, k_thigh, k_knee_joint, k_shin, k_foot };
enum class BodySide : U8 { k_center, k_left, k_right };
struct BodyPart {
    BodyPartKind kind; BodySide side; BodyPartShape shape;
    FrameOffsetMm a;            // sphere/box: centre; capsule/cylinder: axis start
    FrameOffsetMm b;            // capsule/cylinder: axis end; zero otherwise
    MilliMeterI32 radius;       // sphere/capsule/cylinder; zero for a box
    FrameOffsetMm half_extents; // box: axis-aligned in the body frame; zero otherwise
};
struct BodyProportions { /* the fields of the table below, all MilliMeterI32 or FrameOffsetMm */ };
inline constexpr std::size_t k_body_part_max = 26;
```

All points are in the body frame of PLAN-modelling-firing-positions: origin at the feet, `right`/`forward` along the horizontal heading, `up` world up.

`SuitGeometry` gains:
- `BodyProportions body_proportions`
- `std::array<BodyPart, k_body_part_max> body`, filled by `constexpr std::array<BodyPart, k_body_part_max> buildBody(BodyProportions const&, MilliMeterI32 eye_height)`

Its `thrusters`, `arm.root` and `idle` are filled by constexpr derivations from the same proportions (below). `eye_height`, `firing`, `arm.segment_length` and `arm.segment_radius` stay literal and unchanged. All arithmetic is integer; `/` is integer division (floor for positive operands), exactly as written.

#### Proportions per suit (engineering choice; the design data are the heights and the relative silhouettes)

| field | light | medium | heavy |
|---|---|---|---|
| `head_radius` | 130 | 145 | 150 |
| `neck_radius` | 55 | 70 | 90 |
| `shoulder_up` | 1470 | 1620 | 1780 |
| `shoulder_half_width` (`shw`) | 210 | 330 | 460 |
| `shoulder_joint_radius` | 60 | 95 | 140 |
| `upper_arm_length` | 300 | 330 | 360 |
| `forearm_length` | 270 | 300 | 330 |
| `arm_radius` | 50 | 75 | 105 |
| `chest_half` (right, forward, up) | (190, 120, 170) | (300, 180, 200) | (420, 250, 230) |
| `abdomen_half` | (150, 100, 110) | (240, 150, 130) | (340, 210, 150) |
| `hip_half_width` (`hhw`) | 110 | 170 | 240 |
| `hip_joint_radius` | 70 | 100 | 140 |
| `knee_up` | 490 | 520 | 550 |
| `ankle_up` | 90 | 110 | 130 |
| `leg_radius` | 65 | 95 | 130 |
| `foot_half` (right, forward, up) | (55, 120, 45) | (80, 150, 55) | (110, 180, 65) |
| `foot_forward` | 50 | 60 | 70 |
| `backpack_half` (right, forward, up) | (110, 70, 190) | (170, 100, 220) | (240, 130, 250) |

#### `buildBody` (order: the six centre parts, then the ten left parts, then the ten right parts in the same kind order)

Notation: `(right, forward, up)`; `±` is `-` for left and `+` for right.

Derived heights:
- `chest_top = shoulder_up + 30`
- `chest_c = chest_top - chest_half.up`
- `chest_bottom = chest_c - chest_half.up`
- `abd_c = chest_bottom - abdomen_half.up`
- `hip_up = abd_c - abdomen_half.up`
- `pack_f = -(chest_half.forward + backpack_half.forward - 20)`

| kind | shape | geometry |
|---|---|---|
| head | sphere | `a = (0, 0, eye_height)`, `r = head_radius` |
| visor | box | `a = (0, head_radius*3/4, eye_height)`, `half = (head_radius*3/5, 25, head_radius/4)` |
| neck | cylinder | `a = (0, 0, chest_top)`, `b = (0, 0, eye_height - head_radius/2)`, `r = neck_radius` |
| chest | box | `a = (0, 0, chest_c)`, `half = chest_half` |
| abdomen | box | `a = (0, 0, abd_c)`, `half = abdomen_half` |
| backpack | box | `a = (0, pack_f, chest_c)`, `half = backpack_half` |
| shoulder_joint | sphere | `a = (±shw, 0, shoulder_up)`, `r = shoulder_joint_radius` |
| upper_arm | capsule | `a` = shoulder, `b = elbow = (±shw, upper_arm_length/5, shoulder_up - upper_arm_length*49/50)`, `r = arm_radius` |
| elbow_joint | sphere | `a` = elbow, `r = arm_radius` |
| forearm | capsule | `a` = elbow, `b = wrist = (±(shw - forearm_length/10), elbow.forward + forearm_length, elbow.up)`, `r = arm_radius*9/10` |
| hand | sphere | `a` = wrist, `r = arm_radius*6/5` |
| hip_joint | sphere | `a = (±hhw, 0, hip_up)`, `r = hip_joint_radius` |
| thigh | capsule | `a` = hip, `b = knee = (±hhw, 20, knee_up)`, `r = leg_radius` |
| knee_joint | sphere | `a` = knee, `r = leg_radius` |
| shin | capsule | `a` = knee, `b = (±hhw, 0, ankle_up)`, `r = leg_radius*9/10` |
| foot | box | `a = (±hhw, foot_forward, foot_half.up)`, `half = foot_half` |

The static ready pose (developer decision): upper arms hang, forearms point forward and level.

Resulting check values (light / medium / heavy), for the reviewer, not for tests:
- `chest_c` 1330 / 1450 / 1580
- `hip_up` 940 / 990 / 1050
- elbow (±210, 60, 1176) / (±330, 66, 1297) / (±460, 72, 1428)
- wrist (±183, 330, 1176) / (±300, 366, 1297) / (±427, 402, 1428)
- backpack centre forward −170 / −260 / −360; backpack top 1520 / 1670 / 1830
- head top 1780 / 1995 / 2200

#### Derived attachments (replace PLAN-modelling-firing-positions' literal tables)

Notation: `pack_bottom = chest_c - backpack_half.up`, `pack_top = chest_c + backpack_half.up`, `back_r = backpack_half.right*4/5`.

Thrusters (flames and sides unchanged: back 2/4/4 `k_none`; shoulders 1/1/2 `k_left`/`k_right`; boots medium 1, heavy 4 `k_down`):
- back: `center = (0, pack_f, pack_bottom)`, `radius = back_r`. This is "the bottom of the backpack".
- shoulders: `center = (±shw, -chest_half.forward, shoulder_up)`, `radius = shoulder_joint_radius*4/5`.
- boots (medium, heavy): `center = (±hhw, -leg_radius, (knee_up + ankle_up)/2)`, `radius = leg_radius*4/5`. These are "shafts of the boots".
- Check values:
  - back (0, −170, 1140) r 88 / (0, −260, 1230) r 136 / (0, −360, 1330) r 192
  - shoulders (±210, −120, 1470) r 48 / (±330, −180, 1620) r 76 / (±460, −250, 1780) r 112
  - boots (±170, −95, 315) r 76 / (±240, −130, 340) r 104

Utility arm root, "top of the backpack, between the shoulders": `arm.root = (0, pack_f, pack_top)`. Check: (0, −170, 1520) / (0, −260, 1670) / (0, −360, 1830).

Idle positions (rear-face centres, as in PLAN-modelling-firing-positions):
- `right_side = ((hhw + leg_radius + 90), 0, hip_up - 250)`, tilt 0; `left_side` is its mirror.
- `back[i] = ((2*i - 3) * back_r / 2, pack_f - backpack_half.forward - 40, pack_bottom + back_r + 40)`, tilt 0, for i = 0..3.
- `left_shoulder_stowed = (-(shw*3/5), -(chest_half.forward + 2*backpack_half.forward), shoulder_up - 150)`, tilt 20°.
- Check values:
  - right side (265, 0, 690) / (355, 0, 740) / (460, 0, 800)
  - back rights ∓132, ∓44 / ∓204, ∓68 / ∓288, ∓96; back forward −280 / −400 / −530; back up 1268 / 1406 / 1562
  - stowed (−126, −260, 1320) / (−198, −380, 1470) / (−276, −510, 1630)

Changed static_assert invariants of `k_suit_geometries`. Replace the idle clauses of the previous plan. Everything else, including the thruster, arm-root and firing clauses, stays.
- `idle.right_side.rear_face.right > hhw + leg_radius` (the box stands outside the thigh).
- The four `idle.back` entries share `forward`/`up`/0° tilt with strictly increasing `right`, and `forward < pack_f - backpack_half.forward` (behind the backpack).
- `idle.left_shoulder_stowed`: `back_tilt > 0`, `right < 0`, `forward < -chest_half.forward`.
- New body clauses:
  - exactly `k_body_part_max` parts, kinds and sides in the documented order
  - every left part is `mirroredAcrossRight` of its right counterpart (`a`, `b`; same radius/half_extents)
  - the foot box bottom is `0` (`a.up == half_extents.up`)
  - head top `eye_height + head_radius <= describe(type).height`
  - every sphere/capsule/cylinder radius `> 0`; every capsule/cylinder has `a != b`
  - every part except forearms and hands lies within `describe(type).radius` of the vertical axis: `sqrt(right² + forward²)` of its farthest extent, checked on the axis-aligned bound (`|a.right| + |extent.right|`, `|a.forward| + |extent.forward|`, both `<=` radius; for a capsule, both ends)
  - the elbow is below the shoulder; the wrist is forward of the elbow
  - the backpack's front face is at or behind the chest's back face plus 20 mm
- New attachment clauses:
  - `arm.root.up == pack_top` and `arm.root.forward == pack_f`
  - the back thruster centre `up == pack_bottom`
  - boot centres lie between `ankle_up` and `knee_up`

### Pose

- `pose/body_frame.hpp`, new target `//src/unbound/pose:body_frame` (deps `physics:types`, `//unbound/modelling:frame_offset`): `detail::bodyPoint` moves here from `weapon_motion.hpp`, unchanged. `:weapon` and `:pose` depend on it.
- `pose/body_pose.hpp`, new target `//src/unbound/pose:body` (deps `:body_frame`, `physics:types`, `//unbound/modelling:suit`):
  ```cpp
  struct BodyPartPose { BodyPartKind kind; BodySide side; BodyPartShape shape;
                        Vec3<Length> a; Vec3<Length> b; Length radius; WeaponBoxPose box; };
  struct BodyPartPoses { std::array<BodyPartPose, k_body_part_max> parts{}; std::size_t count = 0; };
  [[nodiscard]] BodyPartPoses bodyPartPoses(PlayerState const& state, Vec3<double> const& aim_dir);
  ```

### Render

- `render/suit_model.hpp`, in target `render:api`, no deps: `enum class SuitModel : std::uint8_t { k_body, k_capsule }`, `suitModelFromToken`, `suitModelToken`. `FrameScene` gains `SuitModel suit_model = SuitModel::k_body;`.
- **3D**: `render::addSuitBody(EntityRenderer&, PlayerState const&, Vec3<double> const& aim_dir, SuitModel, SDL_FColor body_color, SDL_FColor effect_color)` in `render/entity_effects.hpp/.cpp` (`render:entity_effects` already depends on `pose`; add `pose:body`).
  - `k_capsule` → exactly today's `addCapsule(suitMeshIndex(suit), feet, body_color)`.
  - `k_body` → for each `bodyPartPoses` part:
    - sphere → `addSphere(a, radius)`
    - capsule → `addOrientedCylinder(mid(a,b), normalize(b-a), radius, |b-a|/2)` plus `addSphere` at `a` and at `b`
    - cylinder → `addOrientedCylinder` only
    - box → `addOrientedBox(box.center, box.half_extents, box.forward, box.right, box.up)`
  - Tone per kind:
    - `k_visor` → `effect_color` (artwork prompt: secondary colour "for the thrusters and visor/eyes only")
    - `k_shoulder_joint`, `k_elbow_joint`, `k_hip_joint`, `k_knee_joint`, `k_hand`, `k_backpack` → `body_color` scaled by `render::k_arm_darken_scale` (same shade as the utility arm's joints)
    - every other kind → `body_color`
  - Both call sites in `renderer3d_impl.cpp` (agents with the remote aim `aimDirFromViewAngles`, the ego with the aim it already passes to `addWeaponBoxes`) replace their `addCapsule` with `addSuitBody(..., s.suit_model, ...)`. The shells, glow and attachments that follow are unchanged.
- **2D**: in `drawPlayer`, the `drawCapsule(... color)` fill becomes a dispatch on `scene.suit_model` (thread it through the existing parameters of `drawPlayer`).
  - `k_capsule` → unchanged.
  - `k_body` → project each part into slice coordinates, with `s = sliceCoordinate(slice, x, y)` and `z` = world z:
    - sphere → `drawScreenFilledCircle` at the projected centre, radius `r * camera.pixels_per_mm`
    - capsule → `drawSweptCapsule`
    - cylinder → `drawSegmentRect`
    - box → `drawWeaponBoxRect(camera, slice, part.box, tone)`
  - Draw order and far side: the viewer looks along `-cross(slice.direction, world_up)` (screen-right is `slice.direction`, screen-up is world z, so toward-viewer is `cross(slice.direction, world_up)`). The **far side** is the `BodySide` whose shoulder joint has the smaller `dot(point, cross(slice.direction, world_up))`. Draw the far side's parts first, tinted by `k_body_far_side_darken = 0.75` (new constant in `render/entity_visual_tuning.hpp`, engineering choice) on top of their kind tone; then the centre parts; then the near side.
  - Shield and overcharge borders (larger capsules behind), the skiing glow and the status bars (above the capsule top) stay as they are in both modes.
- **Capsule mode keeps attachments at the body-derived positions.** Thrusters, idle weapons and the arm root now sit on the body, so in `k_capsule` mode some (the heavy's back thruster and back stack) are partly inside the drawn capsule. Jet flames still show. This is accepted for the low-fidelity option (decided here; see the handover).

### Config and app

- `GameConfig::suit_model` (`std::string`, default `"body"`), graphics section, comment in the style of the neighbouring fields.
- Descriptor `{"suit_model", ConfigSection::k_graphics, EnumField{&GameConfig::suit_model, {"body", "capsule"}}}`.
- `fieldAppliesLive` returns true for `suit_model`.
- `configs/default.graphics.cfg` gains `suit_model = body`.
- `app` sets `scene.suit_model = render::suitModelFromToken(config.suit_model).value_or(SuitModel::k_body)` every frame where the scene is filled (main.cpp; `frame_scene` if it owns the graphics fields).
- A new app test pins that the config field's token list and `suitModelFromToken` agree in both directions. The tokens are spelled twice (config and render may not depend on each other), and this test is the guard.
- `tools/scene_viewer/scene_script.hpp`: `--suit-model body|capsule` (default `body`, any other value is a parse error with the usual message), passed into the scene.

### Dependency edges

New targets:
- `pose:body_frame`, `pose:body`
- `render:api`'s new header (no deps)

New package edges: none beyond `pose -> modelling` and `render:entity_effects -> pose` (both exist after PLAN-modelling-firing-positions). If `render:backend_2d` reaches `pose:body` directly, `render:backend_2d -> pose` already exists. `scripts/dependency-graph.sh --check` must pass.

### Threads, wire, keys

- Render thread only.
- No wire or map-format change.
- KEYS.md unchanged (no binding; the option is in the Settings menu and the config file).

### Public API sketch

`unbound/modelling/suit/body.hpp`
```cpp
/// \brief A body primitive's solid. `k_sphere`: centre `a`, `radius`. `k_capsule`: segment
///   `a`-`b` swept by `radius` (hemispherical ends). `k_cylinder`: segment `a`-`b`, `radius`, flat
///   ends. `k_box`: centre `a`, `half_extents` along the body frame's axes.
enum class BodyPartShape : U8 { k_sphere, k_capsule, k_cylinder, k_box };

/// \brief What a body part is; renderers pick its tone by kind.
enum class BodyPartKind : U8 { /* as in Design */ };

/// \brief Which half of the body a part belongs to; `k_center` parts lie on the mirror plane.
enum class BodySide : U8 { k_center, k_left, k_right };

/// \brief One static primitive of a suit's body, in the body frame (origin at the feet,
///   `right`/`forward` along the horizontal heading, `up` world up). Fields a shape does not use
///   are zero.
struct BodyPart { /* as in Design */ };

/// \brief Number of parts every suit's body has: 6 centre parts (head, visor, neck, chest,
///   abdomen, backpack), then 10 per side (shoulder joint, upper arm, elbow joint, forearm, hand,
///   hip joint, thigh, knee joint, shin, foot), left before right.
inline constexpr std::size_t k_body_part_max = 26;

/// \brief The body of `proportions` for a suit whose eye is `eye_height` above the feet, in the
///   documented order (see `k_body_part_max`). Pure, constexpr, integer arithmetic.
/// \detail The head sphere is centred on the eye. The arms hold a static ready pose: the upper
///   arm hangs from the shoulder joint with the elbow below it; the forearm points forward, level
///   with the elbow. The feet stand on `up == 0`. Every left part is `mirroredAcrossRight` of its
///   right counterpart. The formulas are those of PLAN-suit-body-model's Design table.
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildBody(
    BodyProportions const& proportions, MilliMeterI32 eye_height);
```

`unbound/modelling/suit/suit_geometry.hpp` (additions)
```cpp
/// \brief `suitGeometry(t).body`: the 26 body parts of `t`.
/// \pre as `suitGeometry`.
/// \detail Beyond `buildBody`'s own guarantees, per suit (static_asserted):
///   - the head top (`eye_height + head_radius`) is at most `describe(t).height`;
///   - every part except forearms and hands lies within `describe(t).radius` of the vertical
///     axis;
///   - the backpack lies behind the chest.
///   The suit's thrusters, utility-arm root and idle positions are derived from the same
///   proportions: the back thruster at the backpack's bottom centre, the shoulder thrusters
///   behind the shoulder joints, the boot thrusters (medium, heavy) between knee and ankle, the
///   arm root at the backpack's top centre, the back stack behind the backpack, the side mounts
///   outside the thighs.
[[nodiscard]] constexpr std::span<BodyPart const> suitBody(suit::SuitType t);
```
The `k_suit_geometries` `\detail` invariants list is updated as described in Design ("Changed static_assert invariants").

`src/unbound/pose/body_pose.hpp`
```cpp
/// \brief One body part in world space. Sphere: centre `a`. Capsule/cylinder: axis `a` to `b`.
///   Box: `box` (centre, heading-frame basis, `half_extents` in the `WeaponBoxPose` convention
///   x = right, y = up, z = forward). `radius` is zero for a box.
struct BodyPartPose { /* as in Design */ };

/// \brief `count` valid entries of `parts`, in `suitBody` order.
struct BodyPartPoses { /* as in Design */ };

/// \brief `state`'s static body in world space, facing the horizontal heading of `aim_dir`.
/// \pre `aim_dir` unit; `state.suit_type` valid.
/// \detail For each `suitBody(state.suit_type)` part, with `heading = detail::headingBasis(aim_dir)`:
///   `a`/`b` are `detail::bodyPoint(state, heading, part.a / part.b)`, `radius` the part's own,
///   `kind`/`side`/`shape` copied. A box gets `box.center = bodyPoint(part.a)`,
///   `box.forward = heading.horizontal`, `box.right = heading.right`, `box.up = world up`,
///   `box.half_extents = weaponFrameVec(part.half_extents)`. `count == k_body_part_max`.
///   Pitch-invariant (only the heading matters). Rigid: rotating the heading by an angle rotates
///   every point about the vertical line through the feet by that angle; translating
///   `body.position` translates every point.
[[nodiscard]] BodyPartPoses bodyPartPoses(PlayerState const& state, Vec3<double> const& aim_dir);
```

`src/unbound/render/suit_model.hpp`
```cpp
/// \brief How suits are drawn: `k_body` (the primitive body, default) or `k_capsule` (the
///   low-fidelity option: the collision capsule). The `graphics` config's `suit_model` tokens
///   are "body" | "capsule", in this order.
enum class SuitModel : std::uint8_t { k_body, k_capsule };

/// \brief "body" -> k_body, "capsule" -> k_capsule; anything else (case-sensitive, untrimmed,
///   including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<SuitModel> suitModelFromToken(std::string_view token);

/// \brief The token of `model`; inverse of `suitModelFromToken`. Pure.
[[nodiscard]] constexpr std::string_view suitModelToken(SuitModel model);
```

`src/unbound/render/renderer_api.hpp` (`FrameScene`)
```cpp
    /// How every suit body draws this frame (`graphics` config `suit_model`, applied live).
    /// Shield, overcharge and spawn shells, the skiing glow and status bars are capsule-shaped
    /// in both modes.
    SuitModel suit_model = SuitModel::k_body;
```

`src/unbound/render/entity_effects.hpp`
```cpp
/// \brief Adds `state`'s suit body facing `aim_dir`'s heading. `k_capsule`: the suit's capsule
///   mesh in `body_color` (exactly the pre-plan draw). `k_body`: every `bodyPartPoses` part as
///   documented in PLAN-suit-body-model (spheres, cylinder plus end spheres for capsules, oriented
///   boxes). Tone: `effect_color` for the visor; `body_color * k_arm_darken_scale` for joints,
///   hands and the backpack; `body_color` otherwise.
void addSuitBody(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                 SuitModel model, SDL_FColor body_color, SDL_FColor effect_color);
```
(`EntityRenderer` has no unit-testable seam, see ISSUES "Weapon-box follow-ups (c)"; its draw is checked by scenes.)

`tools/scene_viewer/scene_script.hpp`: document `--suit-model body|capsule` in the grammar comment and on the `SceneScript` field (`render::SuitModel suit_model = k_body`).

## Acceptance criteria

1. `suitBody(t)` has 26 parts for every suit, in the documented order, and satisfies every static_asserted body clause. `unbound/modelling` still contains no floating-point type.
2. For every suit, the thrusters, `arm.root` and idle positions equal the Design derivations (check values match). Firing positions, eye height and arm segment sizes are unchanged from PLAN-modelling-firing-positions.
3. `bodyPartPoses` returns world parts per its Doxygen for every suit and several headings and pitches.
4. With `suit_model = body` (default), both backends draw every suit (agents and ego in third person and in the 2D slice) as the body. With `suit_model = capsule`, the suit draws exactly as before this plan. Switching in the Settings menu applies on the next frame without restart.
5. Shields, overcharge, spawn shell, skiing glow and status bars look the same in both modes.
6. `configs/default.graphics.cfg` contains `suit_model = body`; `config:default_config_files_test` and the new token-consistency test pass; an unknown token is rejected by the config parser.
7. `scene_viewer --suit-model capsule` reproduces today's capsule pictures; the default draws bodies.
8. Every existing `arm_pose_test` invariant (segment lengths, bend and cone limits, z band, throw release at `throwOrigin`) holds after the root move. Any keyframe retune is listed in the handover, with the invariant that required it.
9. `bazel build //...` and `bazel test //...` are green after every sequencing step; `scripts/dependency-graph.sh --check` passes.

## Test contract

Pin relations; do not pin the proportions table, the check values or the tone constants.

**`buildBody` / `suitBody`** (all three suits; for `buildBody` also one hand-made `BodyProportions`, e.g. the light row with every length +10 mm, to show the rules are formulas, not a table):
- Count and order of `kind`/`side`.
- Mirror pairs: every left/right pair is `mirroredAcrossRight`; centre parts have `right == 0` at `a` and `b`.
- Feet: foot box bottom `a.up - half_extents.up == 0`.
- Head: centred on `eye_height`; head top `<= height` (suitBody only).
- Shape/field consistency: boxes have zero radius and non-zero half extents; spheres, capsules and cylinders have zero half extents and a positive radius; capsules and cylinders have `a != b`.
- Ready pose: elbow `up <` shoulder `up`; wrist `forward >` elbow `forward`; wrist `up ==` elbow `up`.
- Adjacency: the neck starts at the chest top and ends inside the head sphere; the thigh starts at the hip joint centre; the shin starts at the knee joint centre.
- Within the capsule radius as documented; the backpack behind the chest.

**Derived attachments** (per suit):
- The back thruster centre is on the backpack's bottom face at its centre line.
- Shoulder thrusters are mirrored, at shoulder height, behind the chest front.
- Boots (medium/heavy) lie between ankle and knee.
- Flame sum is `2 * thruster_count` (still).
- `arm.root` is on the backpack's top face centre.
- Back-stack entries are behind the backpack and symmetric about `right == 0` (i and 3−i mirrored).
- Side mounts are outside the thigh and mirrored.
- The stowed position is left, behind the chest, and tilted.

**`bodyPartPoses`**:
- Classes: headings 0°, 90°, 225°; pitch 0 and ±60°; a translated `body.position`.
- `count == 26`.
- Each point == `bodyPoint` of its data; kind/side/shape copied.
- Box basis == heading basis, with the WeaponBoxPose half-extents convention.
- Pitch invariance; rotation about the vertical through the feet; translation.
- Near-vertical `aim_dir` (±z) is finite (headingBasis fallback).

**`suitModelFromToken` / `suitModelToken`**: both tokens round-trip; `""`, `"Body"`, `" body"` and `"capsules"` give nullopt.

**Config** (`config:game_config_test`, `app:config_menu_test`):
- Default `"body"`.
- `suit_model = capsule` parses.
- An unknown value is rejected (keeps the default, as the other EnumFields).
- `fieldAppliesLive` is true for `suit_model`.

**App token test**: the `suit_model` descriptor's token list equals `{suitModelToken(k_body), suitModelToken(k_capsule)}`, in order.

**`scene_script`**: default `k_body`; `--suit-model capsule` → `k_capsule`; `--suit-model x` → parse error.

**`arm_pose_test`**: unchanged relations (root == `bodyPoint(arm.root)` already reads the data). If a keyframe is retuned, the coder lists it and the tester re-audits the affected invariant.

Must not be tested: pixel output; `k_body_far_side_darken`; `k_arm_darken_scale` reuse; the proportions; the ready-pose angles beyond the relations above.

**Smoke scenario**: `bodyPartPoses` over a `PlayerState` stepped by `stepWorld` for 50 ticks on the flat test map while it runs forward. Every part's position equals the same pose computed from the stepped state's position and view yaw. The foot boxes' bottoms stay at `body.position.z` (grounded).

## Playtest steps

The orchestrator copies these into PLAYTEST.md.

1. **Default look.** `./play`, local, `testbed`, `view_mode = third`. Spawn as Light, Medium, Heavy in turn; orbit with the mouse.
   - Correct: a head with a coloured visor facing forward, neck, chest and abdomen blocks, a backpack ridge, two-segment arms in a ready pose with forearms forward, two-segment legs on block feet. The three suits read clearly different in bulk. Thrusters sit at the backpack bottom, behind the shoulders and (medium/heavy) on the shins. The utility arm starts at the top of the backpack.
   - Wrong: parts floating apart, left and right swapped, the visor facing backward, feet below the ground, the body turning with pitch.
2. **Low-fidelity toggle.** Settings (Esc) → graphics → `suit_model` = capsule, then back to body, without restarting.
   - Correct: switches on the next frame. Capsule mode looks like before this plan, except that thrusters and back weapons are partly hidden inside the capsule (accepted).
   - Wrong: needs a restart; the capsule or the body is missing in one mode.
3. **Effects.** Take damage (shield flash), overcharge with a dash, respawn (spawn shell), ski.
   - Correct: these still draw as capsule shells or glows around the body in both modes.
4. **Weapons and arm on the body.** Cycle all slots; throw a grenade; equip the railgun and the grapple.
   - Correct: idle weapons sit at the hips, in the back stack behind the backpack, and stowed behind the left shoulder; the held weapon floats in front of the ready-pose hands (hand-on-weapon IK is a follow-up); the arm's throw still reaches over the shoulder.
   - Wrong: a back-stack weapon buried in the backpack, or side weapons inside the thighs.
5. **2D slice view.** `render_mode = 2d`, or toggle the slice view in 3D. Walk both directions along the slice.
   - Correct: the far-side arm and leg draw darker and behind the torso, the near side in front; flipping direction swaps them.
6. **Performance.** Local game with 8 bots (`/bot spawn` or the lobby default), third person.
   - Correct: frame rate within a few percent of `suit_model = capsule`. Report both numbers.

Art critic: re-shoot `weapons_a_heavy_default.sh`, `stack_a_back_clearance_jet.sh`, `thruster_a_idle.sh` … `thruster_f_backfire.sh`, `arm_a_throw.sh`, `arm_e_railgun_back_idle.sh`, `arm_j_railgun_idle_side.sh`, `shield_flash_a_t0.sh`, `flag_a_stand_third_person.sh`, once with the default and once with `--suit-model capsule`. Also add one new scene, `body_a_three_suits.sh`: three agents (light, medium, heavy) side by side, front, side and back cameras. This is the "very preliminary art work" the draft asks for.

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. **Body data.**
   - `unbound/modelling/suit/body.hpp` (types, `BodyProportions`, `buildBody`).
   - `SuitGeometry::body_proportions` and `body` filled for all suits; `suitBody`.
   - The body static_asserts; the body tests in `:suit_geometry_test`.
   - Nothing else reads them yet.
2. **Derived attachments.**
   - Replace the literal thruster, arm-root and idle tables with the derivations.
   - Update the static_asserted invariants and the modelling tests.
   - Run the arm, weapon-motion and entity-effects tests. Retune `armKeyframes` idle offsets only if an arm invariant fails, and list each change.
   - The thruster and idle-weapon scenes change visibly from here on (still drawn on the capsule).
3. **Pose.**
   - `pose:body_frame` (move `bodyPoint`; `:weapon` and `:pose` depend on it).
   - `pose:body` with `bodyPartPoses` and its test, plus the smoke scenario.
4. **Option plumbing.**
   - `render/suit_model.hpp`, `FrameScene::suit_model`.
   - The config field, default cfg line and live-apply; app wiring and the token test; the scene_viewer flag.
   - Both backends still draw the capsule for either value.
5. **3D body.** `render::addSuitBody` and the two `renderer3d_impl.cpp` call sites.
6. **2D body.** The `drawPlayer` dispatch, the far-side ordering and `k_body_far_side_darken`.

Steps 5 and 6 touch disjoint files and may run in parallel after step 4. The plan cannot run in parallel with anything touching `unbound/modelling/suit`, `src/unbound/pose/*`, `render/entity_effects*`, `render/renderer3d_impl.cpp`, `render/renderer.cpp`, `config/game_config*` or `tools/scene_viewer/scene_script*`.

## Out of scope / follow-ups

- Fit the hit volume to the body (balance plan with playtest).
- Arms gripping the held weapon (IK), arms holding idle weapons, and the arm array on the back (housekeeping "animations (after remodel)").
- Resize the utility arm to "a normal arm" together with the throw origin and its return trajectory (NEXT--3 "final minor point").
- Idle mounts per the armor CSV (melee attached to the left arm, sidearm to the right arm) instead of the hips.
- Rounded blocks, faction silhouettes (core/deep), and a visible own body in first person.
- In capsule mode, attachments partly hidden inside the capsule: if unwanted, a capsule-surface placement set for that mode.

## Open questions

None. Decisions recorded, 2026-09-27, developer:
- The capsule stays as a low-fidelity graphics option.
- The arms take a static ready pose.
- The hit volume stays the capsule.
- The utility arm keeps its size, with the root moved to the backpack top.

Planner decisions:
- Shells and glows stay capsule-shaped.
- In capsule mode, attachments stay at their body positions.
- Tone per part kind.
- In 2D, the far side is drawn darker and first.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (CSV heights and thruster counts, artwork-prompt placements, a stated engineering choice, or derived by a stated formula).
- [x] No new dependency edge violates MAP.md; no include cycle (new targets only; `config` and `render` stay independent via the app-side token test).
- [x] Simulation invariants hold (render/pose only; `stepWorld` untouched; integer data).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
