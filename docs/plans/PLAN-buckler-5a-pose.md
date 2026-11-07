# PLAN-buckler-5a-pose: the raised buckler's left arm, its grip in the fist, and the shell geometry

Status: ready
Pair: normal
Backlog source: none. The developer asked for the buckler in the planning session that wrote `PLAN-buckler-1-wire` .. `PLAN-buckler-4-block` (landed); the run report `docs/reports/2026-11-07-buckler-series.md` (O1, O3) carries the open visuals part. The request bullets this plan and `PLAN-buckler-5b-dome` deliver, verbatim: "player model holds forward the left hand holding a shield projector (grip that unfolds  a round shape (half orb) covering the fist pointing forward in shield = effect color)" and "while buckler is deployed, an additional half-orb shield is drawn in front of ego (view direction)". Developer decision applied in 5b: in first person the ego's dome is a faint effect-colour tint, nearly clear at the centre of the view and brighter toward the edges ("Faint tint, bright rim").
Concept sources: guidance/unbound - weapons - public summary.csv rows "buckler,energy-based shield that can absorb some frontal damage at the cost of energy" and "melee weapons are mounted to left arm, always ready". No `guidance/deviation-*.md` or `under-playtest-*.md` touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5a of the buckler visuals: **5a pose** (this; animation only) -> `PLAN-buckler-5b-dome` (render only). `PLAN-buckler-5-visuals.md` was the draft of both and is superseded by them; the orchestrator deletes it.

## Goal

Today a raised buckler draws nothing and the left arm hangs at its rest (run report O3). After this plan, the left fist is held straight out along the aim with the buckler's grip closed in it, while the gun stays in the right hand. The plan also adds the pure geometry of both half-orb shells (the projector over the fist and the dome in front of the body) and of their 2D cut, so that 5b only draws. Everything is a pure function of the state, so every viewer poses a remote buckler exactly like its own.

## Scope

- In:
  - The "Buckler" left-arm rule in `humanArmPoses` (`HandHold::k_buckler`).
  - The melee slot's box in the raised left fist (`weaponBoxPoses`).
  - A new leaf `src/unbound/animation/buckler_pose.hpp` with the setup share, both shells and the 2D slice arc.
  - A scene-viewer script.
- Out:
  - Any drawing of the shells (5b).
  - Block feedback (a flash or sound on an absorbed hit, the shooter's hit marker).
  - Buckler sounds, bots.
  - The rested grip's readability and colour (critic taste item from plan 2; the row colour lives in `//unbound/common:weapon`, 904 dependents).
  - The tick-look lag of ego poses (ISSUE 26-11-03-12, unchanged).
  - Any sim, wire or HUD change.

## Current state

- `unbound/kinematics/buckler.hpp`:
  - `bucklerUp(state)` is `live.melee.deployed` with `k_buckler` in the melee slot.
  - `bucklerBlocking(state, now)` is up, `deployed_at` set, and `now - *deployed_at >= k_buckler_setup`.
  - `bucklerCentreMm(state)` is the feet raised by half the capsule height (`Vec3<double>`, mm).
  - `bucklerCovers(state, toward_source_mm)` is `|t| >= 1 && dot(aimDirFromViewAngles(state), t) > 0`.
- `unbound/game/buckler.hpp`: `k_buckler_setup = 200'000'000 * ns`.
- `src/unbound/animation/weapon_progress.hpp:83-142`: `meleeSwingProgress` and `meleeStowProgress` return `nullopt` for every `holdsToDeploy` weapon, so no melee swing rule ever runs with the buckler in the melee slot.
- `src/unbound/animation/human_arm_pose.hpp`:
  - `HandHold` (56-64) ends with `k_lance`. No production code switches over it; tests compare values only (`src/unbound/app/human_arm_pose_test.cc`, `hand_pose_test.cc`, `skeleton_pose_test.cc`, `motion_relations_test.cc`).
  - `k_laser_reach_fraction = 49.0 / 50.0` (177). The doc of `k_hold_reach_fraction` (179-183) exempts the laser arm ("it points by design").
  - The laser rule in `detail::settledHoldTargets` (1237-1243): the target `handFromWrist(suit, ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction), aim.frame, levelUp(aim.frame, chest.right), k_fist)`, solved by `detail::solvedHoldArms` with the left hint `-K.right - K.up`.
  - `held_arm_report_test` asserts no upper arm, elbow or forearm entering the held gun over its settled cases, laser off and then on (`HeldCasesTest.SearchCasesAreSettledStandingAtAscendingLayoutPitchesLaserOffThenOn`, `src/unbound/animation/held_arm_report_test.cc:249`).
  - The lance rule (1719-1731) replaces both arms first and returns.
  - `detail::solvedHoldArms` runs at 1922-1923, then the melee override, then the return.
  - `meleeGripInHandBox(suit, w, left_arm)` (928-941): the melee grip across the closed left fist. Its `forward` is `cross(f, u)`, its centre is `palmCenter - u * (palm_half.up + h.x)`, and its half extents are `weaponFoldedHalfExtents(w)`, which is `k_melee_grip_half_extents = (15, 50, 10)` for every melee weapon (`unbound/modelling/weapon/weapon_geometry.hpp:809, 828-834`).
- `src/unbound/animation/weapon_motion.hpp:772`: `weaponBoxPoses` skips the melee slot while `speedLanceOut`, and otherwise draws `meleeSlotBox` (the rest on the left forearm for the buckler, since it never swings).
- `src/unbound/animation/hand_pose.hpp:105-140` `handPose`:
  - In the hand's coordinates about the palm centre `P`, a `k_fist` hand has its fingers' proximal boxes straight down the palm side at `forward = b ± t`, spanning `up` from `0` to `-l1`.
  - Their distal boxes run back toward the palm at `up = -l1 ± t`.
  - The thumb lies within `right` from `-(a + t)` to `-a + l2`, `forward` within `±t` and `up` down to `-(Lh/4 + t)`.
  - No corner is beyond `forward = b + t`, above `up = c`, or wider than `a` on the finger side.
- `unbound/modelling/suit/hand.hpp:48-60` `buildHand`: `Lh = forearm_length * 18 / 25`, `(a, b, c) = (Lh * 11/50, Lh/4, Lh/12)`, `t = Lh/16`, finger `l1 = Lh * 3/10`. With forearms 255/280/305 mm (`suit_geometry.hpp:417, 495, 573`):

  | Suit | `Lh` | `a` | `b` | `c` | `t` | `l1` |
  |---|---|---|---|---|---|---|
  | light | 183 | 40 | 45 | 15 | 11 | 54 |
  | medium | 201 | 44 | 50 | 16 | 12 | 60 |
  | heavy | 219 | 48 | 54 | 18 | 13 | 65 |

- Suit capsules (`unbound/common/suit/suits.hpp:35-76`): height 1800/2000/2200 mm, radius 300/500/700 mm. Eye heights 1665/1840/2015 mm (`suit_geometry.hpp:403, 481, 559`).
- `unbound/common/types.hpp:58` `Slice{origin, direction}`. The 2D renderer's horizontal coordinate is `dot((x, y, 0) - origin, direction)` (`src/unbound/render/renderer.cpp:596`). `appendArcFan` angles run from 0 along +s to pi/2 along +z (`renderer.cpp:85-106`).
- Precedent: `src/unbound/animation/speed_lance_pose.hpp`, a pure presentation leaf over `kinematics/speed_lance.hpp`, read by both renderers.

## Design

All changes are in `//src/unbound/animation` plus one scene script, and are presentation only: no sim, wire, kernel or snapshot change.

### 1. Left arm (`human_arm_pose.hpp`)

- `HandHold` gains `k_buckler` after `k_lance`, documented as "the left fist holding the raised buckler's projector out along the aim".
- **Rule.** In `humanArmPoses`, directly after `HumanArmPoses arms = detail::solvedHoldArms(...)` (before the melee override): when `bucklerUp(state)`, set
  `arms.left = detail::solvedArmPose(state, ready_left, detail::handFromWrist(suit, ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction), aim.frame, detail::levelUp(aim.frame, chest.right), HandGrip::k_fist), -chest.right - chest.up, HandHold::k_buckler, chest.right)`,
  with `open_share` 0, then return `arms`.
- **Why the laser's own target.** It is a fist pointed along the aim at 98 % of the arm's reach, it is always within reach, and its clearance against the held gun is already asserted by `held_arm_report_test`'s laser cases. Its solve (hint `-K.right - K.up`) is the one `solvedHoldArms` gives the laser arm, so for a settled state the buckler arm equals the laser arm except for the hold tag.
- **Right arm.** It is computed before the override and nothing above reads the buckler, so it is exactly the right arm with the buckler down: the gun stays gripped through every switch, side-arm and tube rule.
- **What else drops.** The left steady drops (the left arm is replaced). The reload rule's left hand is replaced too, although the sim never has both, because plan 3 retracts the buckler on a left-hand reload.
- **Snaps.** The arm snaps on the deploy and retract ticks, as the lance does.
- **Docs to update.**
  - Add a "Buckler." paragraph after "Lance." in the `humanArmPoses` doc, worded as above, including the right-arm equality.
  - The `k_hold_reach_fraction` doc exempts "the laser and buckler arms".
  - The "Steady" paragraph adds "and never while `bucklerUp(state)`".
- **BUILD.** `:human_arm` gains `//unbound/kinematics:buckler`.

### 2. Grip in the fist (`weapon_motion.hpp`)

- In `weaponBoxPoses`, the melee slot while `bucklerUp(state)` is `meleeGripInHandBox(state.spawn.suit_type, weapon::WeaponType::k_buckler, humanArmPoses(state, aim, now, motion, presentation).left)` instead of `meleeSlotBox`. That is the projector's grip, across the fist, its face on the palm.
- Numbered slots are unchanged: their branches read no left arm (only `meleeSlotBox` and the melee idle case at 498-501 do).
- Doc: one sentence next to the `speedLanceOut` sentence.
- Both renderers already draw `weaponBoxPoses`, so the grip appears in the hand in 3D and 2D with this step alone.
- BUILD: `:weapon` gains `//unbound/kinematics:buckler`.

### 3. Shell geometry (new `src/unbound/animation/buckler_pose.hpp`, `cc_library(name = "buckler_pose")`)

- Header-only and pure.
- Deps:
  - `:human_arm` (`HumanArmPose`, `palmCenter`)
  - `//unbound/kinematics:buckler`, `//unbound/kinematics:suit` (`suitCapsule`), `//unbound/kinematics:volume`, `//unbound/kinematics:weapon_pose` (`aimDirFromViewAngles`)
  - `//unbound/modelling:suit` (`suitHand`)
  - `//unbound/common:types` (`Slice`), `//unbound/common:units`, `//unbound/common:vec3`
  - `//unbound/game:buckler`, `//unbound/state:agent`
- Visibility public; 5b's `render:entity_effects` and `render:backend_2d` read it. Their package-level edges to `animation` are already allowed (`scripts/dependency_rules.txt:616-618`), so there are no new rules.
- **Projector.** The half-orb's flat face lies on the palm's rear face, and it opens forward along the fist.
  - Radius `3 * palm_half.forward`: 135/150/162 mm (light/medium/heavy).
  - The farthest closed-fist corner from the shell centre is a finger proximal box's front corner at `(a, 2b + t, -l1)` in hand coordinates about the centre: 121.3/134.5/145.5 mm.
  - So the margins are 13.7/15.5/16.5 mm.
  - The grip box's farthest corner `(50, b + 10, -(c + 30))` is at 86.9/90.6/94.3 mm.
  - Every corner lies at or ahead of the flat face: the palm's rear face is on it; every other part lies at least `b - t` ahead.
  - The shell grows from radius 0 to full over the setup, so "fully open" is "blocking" (`bucklerOpenShare == 1` exactly when `bucklerBlocking`).
- **Dome.**
  - Centre `bucklerCentreMm`, pole `aimDirFromViewAngles(state)`: the same half-space as `bucklerCovers`.
  - Radius `1.1 * height / 2`: 990/1100/1210 mm, against the capsule's farthest point from its centre, `height / 2` = 900/1000/1100 mm.
  - So the margins are 90/100/110 mm: the whole capsule lies inside the sphere, and its front inside the dome.
  - The dome's radius stays fixed; 5b scales its alpha by the share.
- **2D arc.** The cut of a half-orb through its centre by the slice plane is a half disc. Its straight edge is perpendicular to the pole's in-plane part `(h, pole.z)`, with `h = pole.x * slice.direction.x + pole.y * slice.direction.y`.

Numbers and their sources:

| Constant | Value | Source |
|---|---|---|
| `k_buckler_projector_radius_palm_halves` | 3 | engineering; covers the closed fist with the margins above |
| `k_buckler_dome_margin_scale` | 1.1 | engineering; between the flash shell's 1.08 inflate and the spawn shell's 1.35 |
| `k_laser_reach_fraction` | 49/50 | existing |
| setup | 200 ms | `k_buckler_setup` (game/buckler.hpp) |

### Public API sketch

`src/unbound/animation/human_arm_pose.hpp`:

```cpp
/// \brief ... `k_lance` a hand on the held-out speed lance (both arms); `k_buckler` the left fist
///   holding the raised buckler's projector out along the aim.
enum class HandHold : std::uint8_t { k_ready, k_grip, k_steady, k_laser, k_melee, k_reload, k_lance, k_buckler };

// humanArmPoses \detail, new paragraph after "Lance.":
///   Buckler. While `bucklerUp(state)` (kinematics/buckler.hpp) the left arm is replaced once every
///   rule above has run (no melee rule runs: a hold-to-deploy weapon never swings). With `L_r` the
///   ready left arm of `T` and `R = upper_arm_length + forearm_length` it is
///   `detail::solvedArmPose(state, L_r, detail::handFromWrist(suit, L_r.shoulder + aim.frame * (R *
///   k_laser_reach_fraction), aim.frame, detail::levelUp(aim.frame, K.right), k_fist), -K.right -
///   K.up, k_buckler, K.right)`, `open_share` 0: the laser arm's own target, the fist pointed
///   along `aim.frame` with the back of the hand up. So its palm centre is `L_r.shoulder +
///   aim.frame * (R * k_laser_reach_fraction + wrist_to_palm)` and its `hand_forward` is
///   `aim.frame` (the wrist target is always within reach). For a settled state (no switch, no
///   reload) the left arm equals, in every joint and axis, the left arm of the same state with the
///   buckler down and the laser shown; only `hold` differs. The right arm is exactly the right arm
///   of the same state with the buckler down (`live.melee.deployed` false): the gun stays in the
///   right hand through every switch, side-arm and tube rule, and no hand steadies it. The left
///   arm snaps onto the target on the deploy tick and back on the retract tick. Not up: this rule
///   changes nothing.
```

`src/unbound/animation/weapon_motion.hpp`, `weaponBoxPoses` `\brief` gains:

```cpp
///   ... and, while `bucklerUp(state)`, `InventorySlot::k_melee` is `meleeGripInHandBox(suit,
///   k_buckler, humanArmPoses(state, aim, now, motion, presentation).left)`: the projector's grip
///   closed in the raised left fist, not its rest on the forearm. Every numbered slot's box is the
///   one of the same state with the buckler down.
```

`src/unbound/animation/buckler_pose.hpp` (new):

```cpp
// The raised buckler as drawn: how far its setup has run, the projector's half-orb over the left
// fist, the dome in front of the body (the half the block covers) and their cut in the 2D slice
// view. Presentation only; pure functions of the state.
namespace unbound {

/// \brief The projector shell's radius in halves of the palm's length (`palm_half.forward`): 3.
inline constexpr int k_buckler_projector_radius_palm_halves = 3;

/// \brief The dome's radius over half the suit capsule's height: 1.1.
inline constexpr double k_buckler_dome_margin_scale = 1.1;

/// \brief A half-orb: the points `x` with `|x - center| <= radius` and `dot(x - center, pole) >= 0`.
///   `open` is the setup share it was built at.
struct BucklerShell {
    Vec3<Length> center;
    Vec3<double> pole;  ///< unit
    Length radius;
    double open = 0.0;  ///< in (0, 1]
};

/// \brief How much of the buckler's setup has run at `now`: 0 unless `bucklerUp(state)` and
///   `state.live.melee.deployed_at` is set; else `clamp((now - *deployed_at) / k_buckler_setup, 0,
///   1)`, computed as a double from the integer nanoseconds.
/// \detail Non-decreasing in `now`. 0 at and before `deployed_at`; 1/2 at `deployed_at +
///   k_buckler_setup / 2`; strictly below 1 before `deployed_at + k_buckler_setup` and exactly 1
///   from it on. So `bucklerOpenShare(state, now) == 1.0` exactly when `bucklerBlocking(state,
///   now)`. Pure.
[[nodiscard]] double bucklerOpenShare(PlayerState const& state, TickPoint now);

/// \brief The projector shell's full radius for `suit`: `k_buckler_projector_radius_palm_halves *
///   suitHand(suit).palm_half.forward`. Pure.
/// \pre `suit` valid.
[[nodiscard]] Length bucklerProjectorRadius(suit::SuitType suit);

/// \brief The dome's radius for `suit`: `suitCapsule(suit).heightMm() / 2 *
///   k_buckler_dome_margin_scale`. Larger than half the capsule's height, so every point of the
///   capsule lies within it of the capsule's centre. Pure.
/// \pre `suit` valid.
[[nodiscard]] Length bucklerDomeRadius(suit::SuitType suit);

/// \brief The projector's half-orb over the left fist of `left_arm` (the caller's `humanArmPoses(
///   state, aim, now, motion, presentation).left`): `nullopt` when `s = bucklerOpenShare(state,
///   now)` is 0; else `center = palmCenter(suit, left_arm) - left_arm.hand_forward *
///   suitHand(suit).palm_half.forward` (on the palm's rear face), `pole = left_arm.hand_forward`,
///   `radius = bucklerProjectorRadius(suit) * s`, `open = s`.
/// \pre `left_arm`'s hand axes unit and orthogonal; `state.spawn.suit_type` valid.
/// \detail Grows from nothing to full over the setup and is full exactly while the buckler blocks.
///   At `s == 1`, with `left_arm` the buckler arm (`humanArmPoses` while `bucklerUp`), every
///   corner of every box of `humanHandPoses(...).left` (animation/hand_pose.hpp, the closed fist)
///   and of `weaponBoxPoses(...)[k_melee]` (the grip) lies in the shell's closed half-ball, for
///   every suit. Moves rigidly with the hand. Pure.
[[nodiscard]] std::optional<BucklerShell> bucklerProjectorShell(PlayerState const& state,
                                                                HumanArmPose const& left_arm,
                                                                TickPoint now);

/// \brief The dome in front of `state`'s body: `nullopt` when `s = bucklerOpenShare(state, now)`
///   is 0; else `center = bucklerCentreMm(state)` (as lengths), `pole =
///   aimDirFromViewAngles(state)`, `radius = bucklerDomeRadius(suit)`, `open = s`.
/// \pre `state.spawn.suit_type` valid.
/// \detail The dome's half is the block's: for every `t` with `|t| >= 1 mm`, `dot(pole, t) > 0`
///   exactly when `bucklerCovers(state, t)`. Its radius does not change over the setup (the
///   drawing fades it in by `open`). Reads the committed look; a caller drawing the ego on the
///   frame's look passes `stateWithLook(...)` (animation/speed_lance_pose.hpp). Pure.
[[nodiscard]] std::optional<BucklerShell> bucklerDomeShell(PlayerState const& state, TickPoint now);

/// \brief The angles of the half disc in which a half-orb with pole `pole`, centred on the slice
///   plane, cuts the 2D slice view, in the view's (s, z) plane (0 along +s, the slice direction;
///   pi/2 along +z): with `h = pole.x * slice.direction.x + pole.y * slice.direction.y` and
///   `phi = atan2(pole.z, h)`, `{phi - pi/2, phi + pi/2}`. `nullopt` when `hypot(h, pole.z) <
///   1e-6` (the pole across the slice: the cut is the whole disc's diameter, nothing to fill).
/// \pre `pole` unit; `slice.direction` unit with `z == 0`.
/// \detail `second - first == pi`; the mid angle points along `(h, pole.z)`. Pure.
[[nodiscard]] std::optional<std::pair<double, double>> bucklerSliceArc(Vec3<double> const& pole,
                                                                       Slice const& slice);

}  // namespace unbound
```

### Blast radius

| Target | Header | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `//src/unbound/animation:human_arm` | `human_arm_pose.hpp` | 123 (78 tests) |
| `//src/unbound/animation:weapon` | `weapon_motion.hpp` | 86 |
| `//src/unbound/animation:buckler_pose` | new | 0 |

- No header that most of the tree includes is touched; `human_arm` is the widest, at 123 of 1118.
- Size: 4 changed files and 1 new (header, BUILD, two headers, scene script); one module; about 60 coder turns.

### Derived data

- Kernel hash, snapshot version, wire: unchanged (animation is not in the kernel).
- Hold tables (`unbound/modelling/suit/hold_table.hpp`, searched by `tools/arm_layout` over settled holds with the buckler down): unchanged. View cover (`animation/view_cover.hpp`): unchanged; it measures guns and arms of the settled holds, and the buckler arm is not in its set.
- Relation tests the new numbers must satisfy, with their margins:
  - Projector covers the closed fist and grip: 13.7/15.5/16.5 mm (light/medium/heavy).
  - Dome encloses the capsule: 90/100/110 mm.
  - The buckler arm equals the laser arm: exact, so `held_arm_report_test`'s laser clearance carries over.

## Acceptance criteria

- `HandHold` has `k_buckler`, and `humanArmPoses` documents the "Buckler." paragraph as in the sketch.
- With `bucklerUp(state)`, `humanArmPoses(...).left.hold == HandHold::k_buckler`, `grip == k_fist`, and `open_share == 0`, for every suit and every current carrier (side arm, small, medium, large).
- The right arm with the buckler up equals the right arm with `live.melee.deployed` false, for every suit, carrier, a settled hold, a running switch, and view pitch -60/0/60.
- `weaponBoxPoses(...)[k_melee]` while up equals `meleeGripInHandBox(suit, k_buckler, left)`; every numbered slot's box equals the buckler-down one.
- `src/unbound/animation/buckler_pose.hpp` exists with the five functions and two constants of the sketch, in target `//src/unbound/animation:buckler_pose`.
- The fist containment and the dome-covers-capsule relations hold for light, medium and heavy (tests named in the test contract).
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- `tools/scene_viewer/scenes/buckler_a_pose.sh` exists with the shots of Sequencing step 4.

## Test contract

**`bucklerOpenShare(state, now)`.** Build the state with `k_buckler` in the melee slot, `deployed` true and `deployed_at = T`:

| Case | `now` | Expected |
|---|---|---|
| before the commit | `T - 1 ns` | 0 |
| commit tick | `T` | 0 |
| mid-setup | `T + 100 ms` | 0.5 |
| setup ends | `T + 200 ms - 1 ns` | strictly below 1 |
| setup ends | `T + 200 ms` | 1 |
| later | `T + 1 s` | 1 |

- 0 at every `now` when:
  - `deployed` is false;
  - `deployed_at` is unset;
  - the melee slot holds `k_speed_lance` with `deployed` true.
- Relation over every `now` above: `== 1.0` exactly when `bucklerBlocking(state, now)`.

**`bucklerProjectorRadius` and `bucklerDomeRadius`.**
- Assert the relations, not the numbers:
  - the dome radius is greater than `suitCapsule(suit).heightMm() / 2` for every suit;
  - the projector radius grows with the suit (light < medium < heavy).
- Do not pin 135/150/162, 990/1100/1210, 3 or 1.1.

**`bucklerProjectorShell(state, left_arm, now)`.**
- `nullopt` when not up, and at `now == deployed_at`.
- At open `s` in {0.5, 1}:
  - `center == palmCenter(suit, left_arm) - left_arm.hand_forward * palm_half.forward` (1e-6 mm);
  - `pole == left_arm.hand_forward` (1e-12);
  - `radius == bucklerProjectorRadius(suit) * s` (1e-9 mm);
  - `open == s`.
- **Containment (the probe as a test).** For each suit, with `s == 1` and `left_arm = humanArmPoses(state, aim, now).left` (`aim = weaponAimOf(state)`), every corner of all seven boxes of `humanHandPoses(state, aim, now).left` and of `weaponBoxPoses(state, aim, now)[k_melee]` satisfies:
  - `|corner - center| <= radius + 1e-6 mm`;
  - `dot(corner - center, pole) >= -1e-6 mm`.
  - Cases: view pitch -60, 0, +60 degrees; light with a pistol current, medium with chaingun M, heavy with the mortar.
- A copy of the arm translated by a vector moves `center` by that vector.

**`bucklerDomeShell(state, now)`.**
- `nullopt` when not up or at open 0.
- Otherwise:
  - `center == bucklerCentreMm(state)` (1e-6 mm);
  - `pole == aimDirFromViewAngles(state)` (1e-12);
  - `radius == bucklerDomeRadius(suit)` at both open 0.5 and 1 (unchanged by the share).
- Same half as the block: for 26 directions `u` (the 6 axes, the 12 edge diagonals, the 8 corner diagonals) at view yaw 0 and pitch 0, +45 and -60 degrees, `dot(pole, u * 1000 mm) > 0 == bucklerCovers(state, u * 1000 mm)`.

**`bucklerSliceArc(pole, slice)`, with `slice.direction = (1, 0, 0)`:**

| Pole | Expected |
|---|---|
| `(1, 0, 0)` | `{-pi/2, pi/2}` |
| `(-1, 0, 0)` | `{pi/2, 3pi/2}` |
| `(0, 0, 1)` | `{0, pi}` |
| `(0, 0, -1)` | `{-pi, 0}` |
| `(0, 1, 0)` | `nullopt` |
| unit `(0, 1, 2e-6)` | a value |
| unit `(0, 1, 5e-7)` | `nullopt` (just past the `1e-6` boundary on either side) |

- Any unit pole with a value: `second - first == pi` (1e-12), and the mid angle's `(cos, sin)` is parallel to `(h, pole.z)` (1e-9).
- With `slice.direction = (0, 1, 0)`, pole `(0, 1, 0)` gives `{-pi/2, pi/2}`.
- Undefined: a non-unit pole or slice direction (do not test).

**`humanArmPoses` while up.** For each suit:
- Pitches -60/0/+60, carriers pistol and disc launcher S (light), chaingun M (medium), mortar (heavy):
  - `left.hold == k_buckler`, `left.grip == k_fist`, `left.open_share == 0`;
  - `|palmCenter(suit, left) - (left.shoulder + aim.frame * (k_laser_reach_fraction * (upper_arm_length + forearm_length) + wrist_to_palm))| <= 1e-6 mm`;
  - `left.hand_forward == aim.frame` (1e-9);
  - `left.hand_up` unit, orthogonal to `aim.frame`, with `z > 0` and `cross(aim.frame, left.hand_up).z == 0` (1e-9);
  - bone lengths equal the suit's (1e-6 mm).
- Equal to the laser arm: on a settled state, compare with the same state, buckler down, `look.laser_on` true and `laser_warmup_ns = k_laser_warmup_ns`. Shoulder, elbow, wrist, hand axes, grip and open share are equal (1e-9 mm and 1e-12); `hold` is `k_buckler` against `k_laser`.
- The right arm is equal to the buckler-down right arm, every field, on:
  - a settled hold;
  - mid-switch to a tube gun;
  - a side-arm draw.
- Not up: `deployed` false or `k_speed_lance` in the melee slot never gives `k_buckler`.

**`weaponBoxPoses` while up.**
- The melee box equals `meleeGripInHandBox(suit, k_buckler, humanArmPoses(...).left)` exactly.
- Every numbered slot equals the buckler-down state's (1e-6 mm, 1e-9).
- With the buckler down, the melee box is the forearm rest (`meleeSlotBox`).

**Smoke (scene runner, as `tools/scene_viewer/speed_lance_hold_scene_test.cc`).** Script: `--suit light --weapons buckler,pistol --slot 1 --do melee_hold:300@0`, stepped tick by tick with `tools::stepScene`.

| Tick | Expected |
|---|---|
| 10 | `bucklerUp` |
| | left hold `k_buckler`, right hold `k_grip` |
| | `weaponBoxPoses[k_weapon_1] == heldWeaponPose(ego, aim)` (the pistol stays in the hand) |
| | melee box is the grip in the fist |
| | `bucklerDomeShell(ego, world.tick)->open` and the projector shell's `open` strictly between 0 and 1 |
| 25 | both shells at `open == 1` |
| | `bucklerBlocking(ego, world.tick)` |
| 40 | released (key up at 300 ms): no shells |
| | left hold not `k_buckler` |
| | melee box is the forearm rest |

Premises checked: the pistol spawns with a full magazine (no left-hand reload); a light's 1000 energy minus at most 1 unit per tick of drain stays above 0; the first press has no cooldown.

**Must not be tested:**
- `k_buckler_projector_radius_palm_halves`, `k_buckler_dome_margin_scale`, the radii themselves, and any pixel or colour.
- Internals of `detail::` beyond what the relations above state.

## Playtest steps

- `P-WPN-70` Buckler pose (`testbed`, `bots 1`, tdm, 3D, 1280x720; loadout melee Buckler, weapon 1 disc launcher, side arm pistol; each suit). Hold melee (E) in first person (`self_view` med), then third person (C). Look level, up about 60 degrees, down about 60 degrees, then switch to the pistol and back while holding.
  - Correct:
    - the left fist straight out along the view, back of the hand up;
    - the buckler grip closed across the fist (gone from the forearm);
    - the gun stays in the right hand and fires;
    - on release the left arm returns to its rest and the grip to the forearm.
  - Wrong:
    - the left arm through the body or through the gun at any pitch;
    - the grip left on the forearm;
    - the left hand steadying or grabbing the gun while the buckler is up;
    - the laser beam showing while up.
  - Over-corrected: the arm locked so straight it reads as a pointing laser pose without a fist. Expected: until 5b no shell or dome is drawn.

## Sequencing

1. **`src/unbound/animation/human_arm_pose.hpp`.**
   - `HandHold::k_buckler` and the buckler rule in `humanArmPoses`.
   - The docs: the "Buckler." paragraph, the `k_hold_reach_fraction` exemption, and the "Steady" note.
   - `//unbound/kinematics:buckler` added to `:human_arm` in `src/unbound/animation/BUILD.bazel`.
   - `bazel build //...` green.
2. **`src/unbound/animation/weapon_motion.hpp`.**
   - The melee-slot branch while `bucklerUp` and its doc sentence.
   - `//unbound/kinematics:buckler` added to `:weapon`.
   - `bazel build //...` green.
3. **New `src/unbound/animation/buckler_pose.hpp` and its `cc_library(name = "buckler_pose")`** with the deps listed in Design §3, visibility public.
   - `bazel build //src/unbound/animation:buckler_pose`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` green.
4. **New `tools/scene_viewer/scenes/buckler_a_pose.sh`**, modelled on `speed_lance_c_hold.sh` (header comment with what each shot shows and what is wrong):
   - `run light buckler,pistol,disc_launcher_s 1` and `2`;
   - `run medium buckler,pistol,chaingun_s,chaingun_m 1` and `3`;
   - `run heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 1`, `3` and `4`;
   - each with `--camera side|front|first|third --do "melee_hold:600@100" --at 50,200,400,800 --size 1280x720`;
   - per suit, side camera at 400 ms with `--do "look:0,60@0,melee_hold:600@100"` and `look:0,-60@0,...`.
   - At 50 ms the grip rests on the forearm; at 200 and 400 the fist is out with the grip in it; at 800 everything is back at rest.

No step can run in parallel with `PLAN-buckler-5b-dome`, which depends on step 3. Disjoint from `PLAN-small-6`/`PLAN-small-7` only if those do not touch `human_arm_pose.hpp`; the orchestrator checks this before running a second lane.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result: fist and grip containment computed corner by corner from `buildHand` and `handPose` (margins above), reach by construction (98 % of the arm), clearance inherited from the laser arm's asserted cases. Derived data listed.
- [x] Playtest ID `P-WPN-70` is free (last used P-WPN-69); scene shot times 50/200/400/800 ms are multiples of 10; no "with tests" in coder steps.
- [x] No new dependency edge outside `scripts/dependency_rules.txt`; no include cycle (`buckler_pose` sits above `human_arm`, and nothing below includes it).
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
