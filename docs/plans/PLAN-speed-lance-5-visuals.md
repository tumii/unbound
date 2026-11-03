# PLAN-speed-lance-5-visuals: the drawn speed lance and its rings

Status: ready
Pair: normal (two modules, a first-person alignment rule and the swing suppression in a widely read header; no sim, wire or threading change)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance"; the developer's draft is quoted in full in the series' plan 4. Its visual part, verbatim:

> Visually, it is just a long thin white cylinder with a sharp  point (last meter grows every thinner). But it has three rings below the point that start glowing when enough speed is reached to one-shot a standing light/medium/heavy (in player color).
> It is held under the left arm, held by the left hand and supported by the right hand, facing directly at the view direction but so that the tip is actually in the center in 3m distance (so that visuals are identical to physical hit zone).

Concept sources: guidance/unbound - weapons - public summary.csv rows "melee weapons are mounted to left arm, always ready" and "(speed) lance,weapon with a bit of range, damage proportional to relative speed"; guidance/unbound - numbers - weapons.csv melee note "Here, a lot of visual customization could take place" (no skins here: one look in every faction). No deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5 of 6. Series: 1 wire -> 2 row -> 3 rules -> 4 sim (all landed) -> **5 visuals** (this: the drawn lance and rings) -> 6 hold (`PLAN-speed-lance-6-hold.md`, draft: both hands on the lance, the gun to its rest).

Decisions taken with the developer in planning:
- The series is split: this plan draws the lance and its rings. The arms are unchanged here: the hands stay where they are today and the lance passes under the left arm without them. Plan 6 puts both hands on it.
- Ring order: ring 0, nearest the tip, lights at the light suit's one-shot speed; ring 1 at the medium's; ring 2, nearest the wielder, at the heavy's. Each ring switches on and off at its threshold (no ramp).
- Deploy and retract snap: the drawn lance sits on the sim's axis from the commit tick and is gone on the retract tick. An eased retract would need a presentation field in `unbound/state` (follow-up).
- Rings are always drawn in a dark shade of the player colour; a lit ring adds the suit optics' glow (bloom halo), so it keeps the player's hue instead of clipping to white on the white shaft.
- The 2D slice view draws the shaft only (no taper, no rings). The first person draws the lance at every `SelfView` level except `none` (the held-items group), its tip on the crosshair.
- Not deployed: the grip stays on the left forearm rail as today (the blade's rest box).

## Goal

While the melee key holds the speed lance out, both renderers draw it exactly where the sim's hit zone is (`speedLanceAxis`): a white 3 m shaft from under the left arm whose last metre tapers to a point 3 m out on the view line, on the crosshair in first person. The 3D view adds three rings on the shaft behind the taper, one per target suit, in the wielder's player colour, glowing once the wielder's own speed along the lance would one-shot a standing light, medium or heavy. So the player can read the weapon's threat: TARGET's movement-skill reward, made visible to both the wielder and the target. Today a deploy plays the blade's grab-and-swing, which is wrong and hides the reach.

## Scope

- In:
  - `speedLanceOut(state)`; the blade's swing and put-back progress (`meleeSwingProgress`, `meleeStowProgress`) are `nullopt` for a hold-to-deploy weapon, so no swing, trail or grab plays on a deploy (both renderers, the arms).
  - `weaponBoxPoses` leaves the melee slot empty while the lance is out (the grip leaves the rail; the lance is drawn instead).
  - A new animation leaf `speed_lance_pose.hpp`: the drawn lance's shape constants, `SpeedLancePose`, `speedLancePose`, `speedLanceShaftBox`, `stateWithLook`.
  - 3D: `addSpeedLance` (shaft, taper, three rings) for every remote agent and for the ego in every view (first person: held-items group), the ego's on the frame's own look.
  - 2D: the shaft as a slice-projected quad.
  - Two canned scenes for the art critic.
- Out (non-goals; see follow-ups): arm poses and the held gun while the lance is out (plan 6); the `melee_hold` scene action (plan 6); an eased deploy or retract; rings in 2D; the loadout card's L / M / H wording; the booth's place; the blade's name; the deploy sound; bots using the lance; any change to the sim, `kinematics/speed_lance.hpp`, `modelling/weapon/speed_lance.hpp` or `game/speed_lance.hpp`.

## Current state

- The one definition of where the lance is: `unbound/kinematics/speed_lance.hpp` `speedLanceAxis(state)` -> `SpeedLanceAxis{butt, tip, direction}` (tip on the view ray at `k_speed_lance_tip_distance` from `eyePoint(state)`, the axis through `speedLanceTuckOffset(suit)` under the left arm, `|tip - butt| = k_speed_lance_length`, direction within 20 degrees of the view), and `speedLanceClosingSpeed(wielder_velocity, target_velocity, direction)`. `unbound/game/speed_lance.hpp`: `speedLanceOneShotSpeed(suit)` (strictly increasing over light, medium, heavy) and `holdsToDeploy(t)`. All three leaves landed with plan 3; do not edit them.
- `AgentMelee::deployed` (`unbound/state/agent.hpp`) is replicated; physics `step()` sets it true on a lance commit and on later ticks while the key is held; `resolveSpeedLanceHits` clears it on a landing hit. A lance commit resets `melee.cooldown_remaining` to `meleeCooldown(k_speed_lance)` and starts no swing (`swing_remaining_ns` stays 0).
- `src/unbound/animation/weapon_progress.hpp` (`//src/unbound/animation:weapon_progress`): `meleeSwingProgress(state)` and `meleeStowProgress(state)` are keyed off `melee.cooldown_remaining` and `meleeOf(w).swing`. `meleeOf(k_speed_lance)` is the blade's row, so a lance deploy today plays the full blade grab, arc and put-back. Readers: `animation/human_arm_pose.hpp` (melee override of the left arm), `animation/weapon_motion.hpp` (`meleeSlotBox`), `render/melee_trail.cpp`, `render/entity_effects.cpp` `addMeleeSwing`, `render/renderer.cpp` `drawMeleeSwing`.
- `src/unbound/animation/weapon_motion.hpp` (`:weapon`) `weaponBoxPoses(state, aim, now, motion, presentation)`: the melee slot -> `meleeSlotBox` (rest grip on the left forearm rail via `meleeRestBox`, or the blade in a swing); the arm slot is always `nullopt` ("callers draw it separately").
- 3D per-agent draws: `src/unbound/render/renderer3d_impl.cpp`, remote loop (search `render::addWeaponBoxes(*m_entity, agent.state`) and the ego block (search `render::addWeaponBoxes(*m_entity, s.ego`, inside `if (draw_held)`); both inside `beginSuitLighting(...)`/`endSuitLighting()`. Per-agent colours: `color` / `player_color` are the palette's `player` role ("emissives, lasers, names", `world/color_scheme.hpp`). `egoAim(s)` shows the rule this plan mirrors: in `ViewMode::k_side` the ego's state look, otherwise the frame's `s.look_heading_yaw` / `s.look_view_pitch`. The first-person camera sits at `eyePointForLook` of that look (`view_cameras.cpp` `updateFirstPersonCamera`), so a tip at `k_speed_lance_tip_distance` on that look's ray is the screen centre.
- `src/unbound/render/entity_effects.cpp`: `addWeaponPart` draws `k_cylinder` and `k_frustum` parts with `addOrientedCylinder` / `addOrientedFrustum` (`entity_renderer.hpp`; a frustum end radius of 0 is a point). `addEyeOrbs` draws the suit optics as `eyeOrbColor(body_color)` (`render/entity_visual_tuning.hpp`) at `glowForAlpha(k_glow_suit_optics, 1.0f)`: the rings reuse exactly this.
- 2D: `src/unbound/render/renderer.cpp` `drawPlayer` calls `drawMeleeSwing` then `drawWeaponBoxes`; `drawWeaponBoxRect(renderer, camera, slice, pose, color)` draws a `WeaponBoxPose`'s (forward, up) face projected into the slice.
- `weaponColor(k_speed_lance)` (`render/visuals.hpp`) is white (the kinetic payload's colour).
- Scene viewer: `--weapons speed_lance --slot 0` makes the melee slot current; `fire_hold:<ms>@<t>` then holds `fire_held`, which deploys the lance on the melee slot (`deploy_level = melee_held || (fire_held && current slot == k_melee)`). `--agent "...,z=<mm>,pitch=<deg>,slot=0,weapons=speed_lance"` with `1:fire_hold:...` does the same for agent 1; `--camera-agent 1` points the orbit cameras at it; `--trace <path>` writes per-tick state. Precedent scene: `tools/scene_viewer/scenes/shock_lance_a.sh`.
- STATUS "Melee" bullet ends "Own tutorial booth; drawn as the blade." PLAYTEST P-WPN-50 "Known: no lance is drawn yet; a deploy plays the blade's grip pose on the left forearm."
- Issues in the area, none closed by this plan: 26-09-20-11 (melee blade art), 26-09-15-12 item (c) (no melee key action in the scene viewer; plan 6), 26-09-20-10 (downward melee push into the floor, lance included), 26-11-03-07 (blade named "Melee").

## Design

Modules: `animation` (one header gains a predicate and a rule, one gains a rule, one new leaf) and `render` (one new 3D draw function, its two call sites, one 2D draw function). No new package edge: `animation -> kinematics, game, state, modelling` and `render:entity_effects / render:backend_2d / render:backend_3d -> animation` are allowed in `scripts/dependency_rules.txt` already. No config key, binding, wire or map change. Presentation only: nothing in physics reads any of it.

**Swing suppression** (`weapon_progress.hpp`). `speedLanceOut(state) = state.live.melee.deployed && holdsToDeploy(melee slot weapon)`. `meleeSwingProgress` and `meleeStowProgress` return `nullopt` whenever the melee slot's weapon `holdsToDeploy`, at every cooldown value. Every reader listed above then sees "no swing": no trail, no blade box, no left-arm grab. BUILD: `:weapon_progress` gains `//unbound/game:speed_lance`.

**Melee slot box** (`weapon_motion.hpp` `weaponBoxPoses`): the melee slot is `nullopt` while `speedLanceOut(state)`; otherwise unchanged (the rest grip on the rail, since no swing runs). Every other slot is unchanged in this plan.

**The drawn lance** (new `src/unbound/animation/speed_lance_pose.hpp`, header only, target `//src/unbound/animation:speed_lance_pose`, deps `:weapon_progress`, `//unbound/kinematics:speed_lance`, `//unbound/kinematics:weapon_pose`, `//unbound/game:speed_lance`, `//unbound/modelling:speed_lance`, `//unbound/common:angle`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/state:agent`; drop any that `scripts/unused_deps.py` flags). With `A = speedLanceAxis(state)`:
- shaft: a cylinder of radius `k_speed_lance_shaft_radius` from `A.butt` to `taper_start = A.tip - A.direction * k_speed_lance_taper_length`;
- taper: a frustum from `taper_start` (shaft radius) to `A.tip` (radius 0);
- ring `i` in 0..2: centre `A.tip - A.direction * (k_speed_lance_ring_offset + i * k_speed_lance_ring_spacing)`, a cylinder of radius `k_speed_lance_ring_radius`, half width `k_speed_lance_ring_half_width` along `A.direction`; lit iff `speedLanceClosingSpeed(state.live.body.velocity, zero, A.direction) >= speedLanceOneShotSpeed(k_speed_lance_ring_suits[i])`, with `k_speed_lance_ring_suits = {light, medium, heavy}`. The target is standing (zero velocity), as the draft says; the thresholds strictly increase, so the lit rings are always ring 0, then 0-1, then 0-2.

Numbers (all in the new leaf; engineering choices for the look, not tuning the sim reads):

| Constant | Value | Source |
|---|---|---|
| `k_speed_lance_shaft_radius` | 20 mm | "long thin": 4 cm across, about a third of the blade box's height; the sim's axis has no thickness |
| `k_speed_lance_taper_length` | 1000 mm | draft: "last meter grows ever thinner" |
| `k_speed_lance_ring_radius` | 28 mm | 8 mm proud of the shaft, so a ring reads as a band at 20 m |
| `k_speed_lance_ring_half_width` | 15 mm | a 3 cm band |
| `k_speed_lance_ring_offset` | 1080 mm | ring 0's centre, just behind the taper ("below the point"), 65 mm clear of the taper's start |
| `k_speed_lance_ring_spacing` | 80 mm | 50 mm gaps between bands |
| `k_speed_lance_ring_suits` | light, medium, heavy | developer: light nearest the tip |

`static_assert`s in the leaf: `k_speed_lance_taper_length + k_speed_lance_ring_half_width < k_speed_lance_ring_offset` (every ring behind the taper); `k_speed_lance_ring_offset + 2 * k_speed_lance_ring_spacing + k_speed_lance_ring_half_width < k_speed_lance_length` (every ring on the shaft); `k_speed_lance_ring_radius > k_speed_lance_shaft_radius`; `k_speed_lance_ring_spacing > 2 * k_speed_lance_ring_half_width` (rings do not touch); `k_speed_lance_taper_length < k_speed_lance_length`.

**3D** (`render/entity_effects.hpp/.cpp`, new `addSpeedLance(entity_renderer, state, player_color)`): nothing when `speedLancePose(state)` is `nullopt`. Else the shaft via `addOrientedCylinder` (centre the midpoint of butt and taper start, axis `direction`, radius shaft, half length half their distance) and the taper via `addOrientedFrustum(taper_start, tip, shaft radius, 0)`, both in `weaponColor(weapon::WeaponType::k_speed_lance)` with no glow. Each ring via `addOrientedCylinder(centre, direction, ring radius, ring half width, eyeOrbColor(player_color), lit ? glowForAlpha(k_glow_suit_optics, 1.0f) : 0.0f)`. Call sites in `renderer3d_impl.cpp`, each right after the existing `addWeaponBoxes` call and inside the same suit lighting:
- remote loop: `render::addSpeedLance(*m_entity, agent.state, color);`
- ego, inside `if (draw_held)`: `render::addSpeedLance(*m_entity, s.view_mode == ViewMode::k_side ? s.ego : stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch), player_color);` So the ego's lance follows the frame's look, as its held gun does, and its tip is the screen centre in first person. Between ticks the sim's hit zone trails it by at most the look change since the last committed tick.
`render:entity_effects` and `render:backend_3d` gain `//src/unbound/animation:speed_lance_pose`.

**2D** (`render/renderer.cpp`, new file-local `drawSpeedLance(renderer, camera, slice, state)`, called in `drawPlayer` right after `drawWeaponBoxes`): when `speedLancePose(state)` is engaged, `drawWeaponBoxRect(renderer, camera, slice, speedLanceShaftBox(*pose), weaponColor(weapon::WeaponType::k_speed_lance))`. `render:backend_2d` gains `//src/unbound/animation:speed_lance_pose`.

**Scenes** (new, executable, header comment in the style of `shock_lance_a.sh`: what each shot shows, what is wrong; the script only runs the built binary):
- `tools/scene_viewer/scenes/speed_lance_a_deploy.sh`: the ego, per suit, deploys at 100 ms and releases at 700 ms:
  ```bash
  out="${1:-/tmp/unbound_sv/speed_lance_a}"
  shift || true
  V=bazel-bin/tools/scene_viewer/scene_viewer
  for suit in light medium heavy; do
      for camera in side front first; do
          "$V" --out "$out/$suit/$camera" --map flat --suit "$suit" --weapons speed_lance --slot 0 \
              --camera "$camera" --do "fire_hold:600@100" --at 50,200,800 --size 1280x720 "$@"
      done
      "$V" --out "$out/$suit/look_up" --map flat --suit "$suit" --weapons speed_lance --slot 0 \
          --camera side --do "look:0,40@0,fire_hold:600@100" --at 200 --size 1280x720 "$@"
      "$V" --out "$out/$suit/2d" --map flat --suit "$suit" --weapons speed_lance --slot 0 \
          --backend 2d --do "fire_hold:600@100" --at 200 --size 1280x720 "$@"
  done
  ```
  50 ms: the grip on the rail, no lance. 200 ms: the lance out, rings unlit, no swing trail. 800 ms: retracted, the grip back on the rail.
- `tools/scene_viewer/scenes/speed_lance_b_rings.sh`: agent 1 (light, drawn through the remote path) falls from 200 m looking straight down with the lance held out, so its own speed along the lance rises through the light and medium thresholds:
  ```bash
  out="${1:-/tmp/unbound_sv/speed_lance_b}"
  shift || true
  "$V" --out "$out" --map flat --suit light \
      --agent "suit=light,team=2,x=0,y=4000,z=200000,pitch=-89,slot=0,weapons=speed_lance,body=#33ccff" \
      --do "1:fire_hold:6500@0" --camera side --camera-agent 1 --distance 4200 \
      --at 1000,3500,6000 --size 1280x720 "$@"
  ```
  1000 ms: no ring lit. 3500 ms: ring 0 (nearest the tip) glows. 6000 ms: rings 0 and 1 glow, ring 2 dark. The fall speeds assume no air drag (about 9.8, 34 and 59 m/s against thresholds of about 28.6 and 53.6 m/s). The coder runs the scene once with `--trace` and, if the traced speed differs, moves the shots so that each lies at least 300 ms past the tick its ring's threshold is crossed (and the 1000 ms shot at least 300 ms before the first). If the map refuses `z=200000`, the coder lowers it to the highest accepted value and recomputes the times. The heavy ring is shown by the unit tests and the playtest, not this scene.

**Docs (orchestrator, on landing):** MAP `animation` "Weapons" line: add `speed_lance_pose.hpp` (`:speed_lance_pose`: the drawn speed lance's shaft, taper and rings on `speedLanceAxis`, `stateWithLook`). STATUS "Melee": replace "drawn as the blade" with the drawn lance and rings sentence. PLAYTEST: replace P-WPN-50's "Known" line with "Known: the hands stay off the lance (plan 6)" and add the steps below.

### Public API sketch

```cpp
// src/unbound/animation/weapon_progress.hpp  (target //src/unbound/animation:weapon_progress)

/// \brief Whether `state`'s speed lance is held out: `state.live.melee.deployed` and the melee
///   slot's weapon `holdsToDeploy` (game/speed_lance.hpp). False for every swung melee weapon,
///   whatever `deployed` says. Pure.
[[nodiscard]] bool speedLanceOut(PlayerState const& state);

/// \brief Progress of the melee swing in flight or fading, per the "Melee swing" section:
///   `nullopt` when `state.live.melee.cooldown_remaining <= 0` or when the melee slot's weapon
///   `holdsToDeploy` (the speed lance is held out, never swung: no grab, arc, trail or put-back,
///   whatever its cooldown), else `clamp((cooldown - remaining) / swing, 0, 1)` with
///   `cooldown`/`swing` from `meleeOf` of the weapon in the melee slot.
[[nodiscard]] std::optional<double> meleeSwingProgress(PlayerState const& state);

/// \brief The put-back's progress: `nullopt` when `state.live.melee.cooldown_remaining <= 0`,
///   when `meleeOf(w).swing <= 0`, when `w` `holdsToDeploy`, or while the swing runs (`elapsed <
///   swing`); otherwise `clamp((elapsed - swing) / k_melee_stow_duration, 0, 1)`, with `elapsed =
///   meleeCooldown(w) - cooldown_remaining` and `w` the melee slot's occupant. So at `elapsed ==
///   swing` it is 0 while `meleeSwingProgress` is 1. Pure.
[[nodiscard]] std::optional<double> meleeStowProgress(PlayerState const& state);

// src/unbound/animation/weapon_motion.hpp  (target //src/unbound/animation:weapon), weaponBoxPoses'
// \brief gains, after "always, for `InventorySlot::k_arm`":
///   and for `InventorySlot::k_melee` while `speedLanceOut(state)` (the held-out lance is drawn
///   from `speedLancePose`, animation/speed_lance_pose.hpp, not as a slot box)

// src/unbound/animation/speed_lance_pose.hpp  (new, target //src/unbound/animation:speed_lance_pose)
// The drawn speed lance on the sim's own axis (kinematics/speed_lance.hpp): a shaft, a taper to the
// tip and three rings that light at the closing speeds that one-shot a standing light, medium or
// heavy suit. Presentation only.

/// \brief Radius of the drawn lance's shaft.
inline constexpr MilliMeterI32 k_speed_lance_shaft_radius = 20 * mm;
/// \brief Length of the taper: the lance's last stretch narrows from the shaft radius to a point.
inline constexpr MilliMeterI32 k_speed_lance_taper_length = 1000 * mm;
/// \brief Radius of each ring.
inline constexpr MilliMeterI32 k_speed_lance_ring_radius = 28 * mm;
/// \brief Half a ring's width along the lance.
inline constexpr MilliMeterI32 k_speed_lance_ring_half_width = 15 * mm;
/// \brief Distance from the tip back to ring 0's centre.
inline constexpr MilliMeterI32 k_speed_lance_ring_offset = 1080 * mm;
/// \brief Distance between consecutive ring centres.
inline constexpr MilliMeterI32 k_speed_lance_ring_spacing = 80 * mm;
/// \brief Number of rings.
inline constexpr std::size_t k_speed_lance_ring_count = 3;
/// \brief The suit whose one-shot speed lights ring `i`: ring 0 (nearest the tip) the light,
///   ring 1 the medium, ring 2 (nearest the wielder) the heavy.
inline constexpr std::array<suit::SuitType, k_speed_lance_ring_count> k_speed_lance_ring_suits{
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

/// \brief One ring of the drawn lance: its centre on the axis and whether it glows.
struct SpeedLanceRing {
    Vec3<Length> center;
    bool lit = false;
};

/// \brief The drawn lance: the sim's axis, where the taper starts, and the rings in ring order.
struct SpeedLancePose {
    SpeedLanceAxis axis;
    Vec3<Length> taper_start;
    std::array<SpeedLanceRing, k_speed_lance_ring_count> rings;
};

/// \brief `state`'s drawn speed lance: `nullopt` unless `speedLanceOut(state)`; else, with
///   `A = speedLanceAxis(state)` and `v = speedLanceClosingSpeed(state.live.body.velocity, zero,
///   A.direction)` (the wielder's own speed along the lance against a standing target):
///   `axis = A`; `taper_start = A.tip - A.direction * k_speed_lance_taper_length`; ring `i` has
///   `center = A.tip - A.direction * (k_speed_lance_ring_offset + i * k_speed_lance_ring_spacing)`
///   and `lit = v >= speedLanceOneShotSpeed(k_speed_lance_ring_suits[i])`.
/// \pre `state.spawn.suit_type` valid.
/// \detail `axis` equals `speedLanceAxis(state)` exactly, so the drawn tip is the hit zone's tip.
///   `taper_start` and every ring centre lie on the segment butt -> tip, every ring between the
///   butt and `taper_start`, ring centres strictly farther from the tip with growing `i` and
///   equally spaced. The lit rings are always a prefix: none, ring 0, rings 0-1, or all three,
///   since the one-shot speeds strictly increase over light, medium, heavy. At rest, moving away
///   from the tip (velocity against `A.direction`) or moving perpendicular to the lance: none lit.
///   The lit flags read only the velocity and the direction, so translating the body changes no
///   flag. Pure.
[[nodiscard]] std::optional<SpeedLancePose> speedLancePose(PlayerState const& state);

/// \brief The shaft as one box, for the 2D slice view: `center` the midpoint of `pose.axis.butt`
///   and `pose.axis.tip`, `forward = pose.axis.direction`, `(right, forward, up) =
///   detail::aimBasis(pose.axis.direction)` (kinematics/weapon_pose.hpp), `half_extents = (r, r,
///   |tip - butt| / 2)` with `r = k_speed_lance_shaft_radius` (x along `right`, y along `up`,
///   z along `forward`, as every `WeaponBoxPose`). Pure.
[[nodiscard]] WeaponBoxPose speedLanceShaftBox(SpeedLancePose const& pose);

/// \brief `state` with its committed look replaced: `live.look.view_yaw =
///   yawToQuantum(heading_yaw)` and `live.look.view_pitch = pitchToQuantum(view_pitch)`
///   (common/angle.hpp), every other field unchanged. For drawing the ego's lance on the frame's
///   own look, so its tip is the first-person camera's centre.
/// \pre `heading_yaw` and `view_pitch` finite (radians); `view_pitch` within the look's clamp of
///   +-pi/2.
/// \detail So `speedLanceAxis(stateWithLook(s, y, p)).tip` is `eyePointForLook(s, y', p') +
///   aimDirFromYawPitch(y', p') * k_speed_lance_tip_distance` with `y'`, `p'` the angles after the
///   quantum round trip (within 1 mm of the unquantized ray's point at that distance). Pure.
[[nodiscard]] PlayerState stateWithLook(PlayerState state, double heading_yaw, double view_pitch);

// src/unbound/render/entity_effects.hpp  (target //src/unbound/render:entity_effects)

/// \brief `state`'s held-out speed lance (animation/speed_lance_pose.hpp `speedLancePose`); draws
///   nothing when it is `nullopt`. The shaft is an `addOrientedCylinder` from the butt to
///   `taper_start` and the taper an `addOrientedFrustum` from `taper_start` (shaft radius) to the
///   tip (radius 0), both in `weaponColor(k_speed_lance)` without glow. Each ring is an
///   `addOrientedCylinder` about the lance's direction at its centre (radius
///   `k_speed_lance_ring_radius`, half length `k_speed_lance_ring_half_width`) in
///   `eyeOrbColor(player_color)`, glowing `glowForAlpha(k_glow_suit_optics, 1.0f)` when lit and
///   not at all when dark: the suit optics' look. `player_color` is the agent's palette `player`
///   colour. From state alone, so a joined client draws a remote lance and its rings identically.
void addSpeedLance(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor player_color);
```

`drawSpeedLance` in `renderer.cpp` is file-local (no header), with a `//` block comment like its neighbours.

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `animation/weapon_progress.hpp` | `//src/unbound/animation:weapon_progress` | 123 |
| `animation/weapon_motion.hpp` | `//src/unbound/animation:weapon` | 78 |
| `animation/speed_lance_pose.hpp` (new) | `//src/unbound/animation:speed_lance_pose` | 0 |
| `render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 18 |
| `render/renderer.cpp` | `//src/unbound/render:backend_2d` | 10 |
| `render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 9 |

None of the leaves the whole tree includes (`modelling:weapon` 398, `game:speed_lance` 321, `kinematics:speed_lance` 180, `modelling:speed_lance` 182, `render:glow_tuning` 49, `render:entity_visual_tuning` 53) is edited. The shape constants live in the new leaf, and the ring colour and glow reuse `eyeOrbColor` and `k_glow_suit_optics`. The two shared animation headers get one small, API-additive step each (steps 1 and 2), so later steps rebuild only the new leaf and render. Size: 9 source files + 2 scenes (11 files), 2 modules (animation, render) plus two scene scripts, about 80-110 coder turns.

## Acceptance criteria

1. For each suit (light, medium, heavy) and each scene camera (side, front, first) at 1280x720, `speed_lance_a_deploy.sh` at 200 ms shows one white lance with a pointed tip and three player-coloured bands behind its taper. It runs from under the left arm forward to a point straight ahead. No blade, no swing trail, and no grip box on the left forearm rail.
2. Same scene, `first` camera, 200 ms, every suit: the tip is at the image centre (within 4 px at 1280x720).
3. Same scene at 50 ms and 800 ms, every suit and camera: no lance; the grip box lies on the left forearm rail as before this plan.
4. Same scene, `look_up` (view pitch 40 degrees), every suit: the lance points up along the view and its tip is 3 m out on the view line.
5. Same scene, `2d`, every suit: a thin white shaft from the body toward the facing direction, about 3 m long in the slice, and no swing wedge.
6. `speed_lance_b_rings.sh`: at the first shot no ring glows, at the second only the ring nearest the tip glows, at the third the two nearest the tip glow and the third is dark. All rings are in the agent's body colour (#33ccff), dark when unlit.
7. `speedLanceOut`, `meleeSwingProgress`, `meleeStowProgress`, `weaponBoxPoses`, `speedLancePose`, `speedLanceShaftBox` and `stateWithLook` behave as their Doxygen states (test contract below), for every suit.
8. For the blade (`k_melee`) and the shock lance, `meleeSwingProgress`, `meleeStowProgress`, `weaponBoxPoses`, the swing trail and the arms are unchanged (all existing animation and render tests pass unchanged).
9. No file outside the Design's list changes. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Test from the headers only. Build agents with the existing test helpers (e.g. a spawn-state fixture): a lance loadout is `k_speed_lance` in the melee slot. "Out" means `live.melee.deployed = true` with the lance in the melee slot, and `melee.cooldown_remaining = meleeCooldown(k_speed_lance)` (as a commit tick leaves it) unless a case says otherwise.

- `speedLanceOut`: lance + deployed -> true; lance + not deployed -> false; blade or shock lance in the melee slot with `deployed = true` (inconsistent state) -> false.
- `meleeSwingProgress` / `meleeStowProgress`: lance in the melee slot -> `nullopt` at `cooldown_remaining` = full cooldown, within the swing window (full cooldown minus half the blade's swing), past the swing (cooldown minus swing minus half the stow duration), and 0. Each with `deployed` true and false. Blade and shock lance at the same cooldown values: unchanged (engaged and in [0, 1] inside the swing window; `meleeStowProgress` engaged after it).
- `weaponBoxPoses`: lance out -> melee entry `nullopt`. Lance not out with zero cooldown -> melee entry engaged and equal to the same state's blade-loadout melee entry (the rest grip). Lance out with a gun in `k_weapon_1` current -> the `k_weapon_1` entry equals the entry of the same state with `deployed = false` (plan 5 leaves every other slot alone). Arm entry always `nullopt`.
- `speedLancePose`:
  - `nullopt` when not out; `nullopt` for a blade with `deployed = true`.
  - Engaged when out, for every suit, at yaw 0 and a quarter turn, pitch 0, +60 and -60 degrees: `axis` equals `speedLanceAxis(state)` (butt, tip and direction exactly); `taper_start` on the segment butt -> tip, nearer the tip than the butt. Each ring centre lies on that segment (distance to the line under 0.01 mm), between the butt and `taper_start`. Ring distances from the tip strictly increase with the index and have equal gaps (within 0.01 mm).
  - Lit classes, per suit of the wielder, with the velocity `u * axis.direction` (round to the fixed-point velocity the state holds): `u = 0` -> none; `u = 0.99 * speedLanceOneShotSpeed(light)` -> none; `1.01 * light` -> ring 0 only; between `1.01 * medium` and `0.99 * heavy` -> rings 0 and 1; `1.01 * heavy` -> all three. Also: `-1.5 * heavy` along the direction (moving away from the tip) -> none; a large speed perpendicular to the direction -> none. In every case the lit set is a prefix.
  - Translating `live.body.position` moves `axis`, `taper_start` and every ring centre by the same vector and changes no `lit` flag.
- `speedLanceShaftBox`: `center` is the midpoint of butt and tip; `forward` equals `axis.direction`; `right`, `forward`, `up` unit and mutually orthogonal (1e-9); `half_extents.z` is half of `|tip - butt|`; `half_extents.x == half_extents.y > 0`.
- `stateWithLook`: every field but `live.look.view_yaw` / `view_pitch` equals the input's. For yaws 0, 1.0, -2.5 and pitches 0, 0.7, -1.2 rad: the tip of `speedLanceAxis(stateWithLook(s, y, p))` is within 1 mm of `eyePointForLook(s, y, p) + aimDirFromYawPitch(y, p) * k_speed_lance_tip_distance`.
- Smoke (one test, in the new leaf's test target): a light agent with the lance at rest -> `speedLancePose` `nullopt`, `weaponBoxPoses` melee entry engaged. Set it out (deployed, full cooldown) -> pose engaged with its tip at `speedLanceAxis(state).tip`; melee entry `nullopt`; `meleeSwingProgress` `nullopt`; no ring lit. Give it a velocity of `1.01 * speedLanceOneShotSpeed(medium)` along the axis direction -> exactly rings 0 and 1 lit. Retract (deployed false) -> pose `nullopt`, melee entry engaged again.
- Do not test: the values of the shape constants (`k_speed_lance_shaft_radius`, taper length, ring radius, width, offset, spacing), the one-shot speeds themselves (use `speedLanceOneShotSpeed`), the drawn colours or glow, `addSpeedLance`'s GPU draws, or `drawSpeedLance` (the scenes and the critic check those).

## Playtest steps

To be added as P-WPN-51 (the orchestrator numbers them):
- P-WPN-51 Speed lance look: `./play --host`, chat `/map rolling_hills`; loadout (L) light suit, melee Speed Lance; HUD speed in km/h; graphics `self_view` med.
  - First person, standing, hold E. Correct: a thin white lance from the lower left to the crosshair, pointed, its tip on the crosshair at every pitch you look at; three dark bands in your colour about a third of the way back from the tip; no blade swing. Release: it is gone at once. Wrong: a blade swing on press, the tip off the crosshair, bands white or in another colour. Over: the lance covers the crosshair or a large part of the view.
  - Ski downhill and hold E while looking along your travel. Correct: the band nearest the tip glows from about 103 km/h, the next from about 193, the last from about 300; they go dark again as you slow. Wrong: a band glows standing still, or the order runs from the hands toward the tip. Over: bands flicker on and off while the speed stays steady above a threshold.
  - Look backward over your travel (moving away from the tip) at high speed with E held. Correct: no band glows.
  - Third person (C) with E held: the lance passes under the left arm (the hands stay off it until plan 6), white, tip 3 m out on your aim.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.
1. `weapon_progress.hpp`: `speedLanceOut`, the `holdsToDeploy` rule in `meleeSwingProgress` and `meleeStowProgress`, their Doxygen; BUILD dep `//unbound/game:speed_lance`. (Shared header, 123 dependents: keep the step this small.)
2. `weapon_motion.hpp`: `weaponBoxPoses`' melee rule and its `\brief` line.
3. New `speed_lance_pose.hpp` with its `cc_library` in `src/unbound/animation/BUILD.bazel` (constants, static_asserts, structs, three functions).
4. 3D: `addSpeedLance` in `entity_effects.hpp/.cpp`; the two call sites in `renderer3d_impl.cpp`; BUILD deps on `:speed_lance_pose` for `:entity_effects` and `:backend_3d`.
5. 2D: `drawSpeedLance` in `renderer.cpp` and its call in `drawPlayer`; BUILD dep for `:backend_2d`.
6. Scenes: `speed_lance_a_deploy.sh`, `speed_lance_b_rings.sh` (`chmod +x`); build `//tools/scene_viewer`, run both outside the sandbox, fix the shot times of scene B as the Design says.
Steps 4 and 5 can run in either order. This plan shares no file with `PLAN-wrist-laser-reload.md` except possibly `human_arm_pose.hpp` readers (not edited here), so the two can run in parallel. Plan 6 must wait for this plan.

## Out of scope / follow-ups

- Plan 6 (`PLAN-speed-lance-6-hold.md`, draft): both hands on the lance, the current gun to its rest while out, a `melee` / `melee_hold` scene action (ISSUE 26-09-15-12 item (c)), and `k_speed_lance_tuck_drop` retuned if the arm needs it.
- An eased retract (and deploy arms) needs a "lance retracted at" field in `AgentPresentation` (`unbound/state`, wide blast radius): with the backlog bullet "animations shall always work with a target position", a plan of its own.
- Loadout card: "one-shot 103 / 193 / 300 km/h" does not say these are the target's light / medium / heavy, the order the rings use (`unbound/game/loadout_stats.cpp`, game module). Run-log point O4.
- The lance's tutorial booth stands under the explosive payload column (run-log O1).
- The deploy plays the blade's swing sound (`MeleeSwingEvent` per commit, `audio/sound_cues`): a lance sound is an audio follow-up.
- Rings in the 2D slice view, if the 2D view is to read the threat too.
- ISSUE 26-09-20-10 (downward lance push into the floor) is unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
