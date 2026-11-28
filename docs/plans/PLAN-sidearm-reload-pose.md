# PLAN-sidearm-reload-pose: the side arm comes in for its reload (SA-7a)

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md ("magazines: ... heavy pistol has a cylindrical magazine ... that is swapped whole when reloading (cylinder is ejected to the right, left hand puts a new one into the square hole)"; "light pistol magazine becomes box within grip")
Concept sources: none (presentation only; `guidance/` rows unchanged). Runway: `docs/plans/PLAN-RUNWAY-sidearms.md` decision 28.
Owner of the plan: planner + developer.

## Goal

During a pistol or revolver magazine reload, the drawn side arm and the right arm move to a reload pitch the left hand can work at, then back. Today, at steep pitches, the left hand stops up to 176 mm short of the gun (light at -60) and the loose magazine floats away from it. A gun cannot fire while reloading, so the drawn pose may leave the firing pose with no simulation change. This plan is the first half of SA-7. SA-7b (`PLAN-sidearm-reloads.md`, next) puts the magazine on the left palm and gives the revolver its drum, on top of this pose.

## Scope

- In:
  - A new leaf `src/unbound/animation/reload_pose.hpp` (+ `.cpp`, target `:reload_pose`) with:
    - the per-suit, per-side-arm reload pitch bands;
    - the reload pose share (smoothstep in over the reload's first fifth, out over its last);
    - `reloadHoldAim`: the aim whose elevation is moved toward the band.
  - These read the hold aim during a side-arm magazine reload:
    - in `humanArmPoses`: the current slot's held box, its right elbow pole, its settled hold targets and the left hand's reload gun;
    - `weaponBoxPoses`' current side-arm box;
    - `pistolMagazinePose`'s gun.
- Out:
  - The magazine's path, the left hand's hold on it, the revolver drum, a new `ReloadKind`, ISSUE 26-11-28-10: all SA-7b.
  - The shotgun break and the wrist crossbow fold (no change).
  - A pistol or revolver on a `k_small`/`k_medium` carrier: no reload pose; it keeps today's pose.
  - The large arm, the arm slot, every other slot's box.
  - The first-person view of the reload at steep pitches. The gun leaves the view looking far down or up; accepted, see Playtest.

## Current state

- `humanArmPoses` (`src/unbound/animation/human_arm_pose.cpp` around lines 255-264):
  - It poses the current slot's held box as `held = firingWeaponPose(state, aim, current)` for a hand-held carrier.
  - It computes `detail::settledHoldTargets(state, aim, held, torso, steadyPitchInterval(...), holdElbowPole(state, aim.frame, holdClassForSlot(...)))`.
  - Its reload block (around line 517) poses the reload gun again as `reload_held = firingWeaponPose(state, aim, current)`. The left hand's `k_reload` targets are built on it: `detail::pistolMagazineCenter` for `k_pistol_magazine`, `detail::shotgunBreechPoint` for `k_shotgun_break`.
- `weaponBoxPoses` (`src/unbound/animation/weapon_motion.hpp` line 864): the side-arm carrier branch sets the current slot's settled box (`!drawing`) to `heldWeaponPose(state, aim)` (about line 937).
- `pistolMagazinePose` (same file, line 296) builds the loose magazine on `G = heldWeaponPose(state, aim)`.
- `heldWeaponPose`/`firingWeaponPose` (`unbound/kinematics/weapon_pose.hpp`) read `aim` only through `holdAimFrame(aim, cls)`, which is `aim.frame` for the side-arm class. The hold curve is read at `detail::aimElevationDeg(aim.frame)`. The hold frame's axes are the aim heading's (`detail::holdFrame`: `right`, `forward` horizontal, `up` world z); only its pivot follows the elevation (look hip shift).
- `torsoSkeletonPose(state, aim_dir, motion)`: "only the heading of `aim_dir` matters" (`src/unbound/animation/body_motion.hpp`). So changing only the elevation of the aim frame does not move the torso, the shoulders or the ready arms.
- `reloadMotion(state, now)` (`src/unbound/animation/weapon_progress.hpp`): engaged exactly while `leftHandReloading` holds, which never happens during a switch. For a pistol or revolver it is `{k_pistol_magazine, 1 - remaining / magazineReload(w)}`. The reload timer `slots.magazine_reload_remaining` is in the snapshot (`src/unbound/sync/serialization.cpp` line 696), so remote viewers pose it too.
- `stepMagazine` (`src/unbound/physics/physics_world.hpp`): `can_fire` is false while `reload_remaining > 0`. No round leaves a reloading gun.
- `k_reload_hand_in` 0.2 and `k_reload_hand_out` 0.8 (`src/unbound/animation/reload_hand.hpp`): the left hand's reload windows.

## Design

### Rule

The reload pitch of a side arm is its view elevation clamped to the band of its suit and weapon. During its magazine reload, the current side arm and every pose built on it use an aim whose elevation is moved from the view elevation `e` toward the reload pitch `r = clamp(e, lo, hi)` by the share `s(p)`:

`q = e + (r - e) * s(p)`

At `s = 0`, or with `e` inside the band, the aim is the view aim, unchanged. Every intermediate pose is the settled side-arm hold of some pitch, so the right arm passes only through holds the hold table already promises (A4).

### Bands

Bands in degrees, `{lo, hi}`; probe `sidearm-reload-6`, `generated/probe/sidearm-reload-6/`, BASE `019caa6`. Each band is the largest run of pitches containing 0 over which SA-7b's left-hand reload path (below) passes on today's settled side-arm hold:
- the left wrist target within reach;
- no left-hand box inside a right-hand box or a gun part by more than 1 mm;
- the loose part clear of the right hand once out;
- `heldArmPoseViolations` with no `k_limits`, `k_limb` or `k_arm_gun` finding.

| suit | pistol | revolver | first failure below / above the band |
|---|---|---|---|
| light | {-31, 31} | {-43, 54} | pistol: out point joint limits / out point reach; revolver: seat reach / seat reach |
| medium | {-39, 29} | {-32, 77} | pistol: seat limb 4.1 mm / out point reach; revolver: seat reach / fetch point limits |
| heavy | {-7, 82} | {-64, 67} | pistol: out point limits / seat limits; revolver: limits / limits |

The SA-7b path the bands were measured for:
- Pistol: the magazine slides along the gun's `-up` from its seat to `fist bottom + 10 mm` (`grip_span + palm_half.right + 10`: 101 / 110 / 119 mm) and back. The palm is up under it and never closer to the seat than 20 mm.
- Revolver: the new drum comes from 131 mm left of its seat (`20 + 41 + 10 + 60`), through 71 mm left of it, to the seat. The palm is on its left side.

Points were checked at the quarter fractions of each path, the in-between points included. Every band contains 0, so the level aim never moves.

### Share

`s(p)`, with `p = clamp(progress, 0, 1)` and `h(x) = x² (3 - 2x)`:
- `h(p / 0.2)` on `[0, 0.2)`;
- 1 on `[0.2, 0.8]`;
- `h((1 - p) / 0.2)` on `(0.8, 1]`.

It is continuous with continuous slope, 0 at `p = 0` and `p = 1`, and equal to 1 exactly where the left hand holds its reload target (`k_reload_hand_in`, `k_reload_hand_out`). The windows are `k_reload_pose_in = 0.2` and `k_reload_pose_out = 0.8` in `reload_pose.hpp`. `reload_hand.hpp` static_asserts that they equal `k_reload_hand_in` and `k_reload_hand_out`; `:reload_pose` sits below `:human_arm`, so it cannot include `reload_hand.hpp`.

Engineering numbers:
- Largest gun move: the light pistol at view -89 goes to -31, 58 degrees in 130 ms (0.2 of 650 ms). That is about 0.67 degrees per ms at the smoothstep's peak.
- The muzzle moves under 30 mm per degree of hold pitch (`HoldContinuityTest`), so under about 20 mm per ms.

### Where it is read

Nothing else changes.
1. `humanArmPoses`: with `A = reloadHoldAim(state, aim, now)`:
   - `held = firingWeaponPose(state, A, current)`;
   - the settled targets `detail::settledHoldTargets(state, A, held, torso, steadyPitchInterval(...), holdElbowPole(state, A.frame, ...))`;
   - the reload block's `reload_held = firingWeaponPose(state, A, current)`.

   Every other use of `aim` keeps `aim`: torso, ready arms, tube, carry, snap, lance, buckler, laser, melee, hand follow.
2. `weaponBoxPoses`: the side-arm carrier branch's current settled box becomes `heldWeaponPose(state, reloadHoldAim(state, aim, now))`.
3. `pistolMagazinePose`: `G = heldWeaponPose(state, reloadHoldAim(state, aim, now))`.

### Modules and dependencies

- New target `//src/unbound/animation:reload_pose`, visibility public. Deps:
  - `:weapon_progress` (`reloadMotion`);
  - `//unbound/game:loadout` (`carrierClass`);
  - `//unbound/kinematics:weapon_pose` (`WeaponAim`, `headingBasis`, `detail::aimElevationDeg`);
  - `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/common:units`, `//unbound/common:vec3`;
  - `//unbound/state:agent`.
- `:human_arm` and `:weapon` gain `:reload_pose`.

All edges are inside `animation` or `animation -> kinematics/game/common/state`, as today. No threads, config, keys, wire or map format.

### Public API sketch

```cpp
// src/unbound/animation/reload_pose.hpp
// The side arm's reload pose: during a pistol or revolver magazine reload the drawn gun and the
// arms holding it take the settled side-arm hold of a reload pitch the left hand can work at.
// Presentation only; pure.

/// \brief A side arm's reload band: the view elevations (degrees) at which its settled hold lets
///   the left hand do the whole reload. `lo_deg <= 0 <= hi_deg`.
struct ReloadPitchBand {
    double lo_deg;
    double hi_deg;
};

/// \brief The reload progress by which the reload pose is fully in, and from which it eases out;
///   equal to the left hand's reload windows (`k_reload_hand_in`, `k_reload_hand_out`,
///   static_asserted in reload_hand.hpp).
inline constexpr double k_reload_pose_in = 0.2;
inline constexpr double k_reload_pose_out = 0.8;

/// \brief The reload band of `weapon` held by `suit`: per suit (light, medium, heavy) the pistol's
///   {-31, 31}, {-39, 29}, {-7, 82} and the revolver's {-43, 54}, {-32, 77}, {-64, 67} (measured:
///   the bands over which the left hand's reload path keeps reach, clearance and the joint limits
///   on the settled hold). Every band contains 0.
/// \pre `weapon` is `k_pistol` or `k_revolver`; `suit` valid.
[[nodiscard]] ReloadPitchBand reloadPitchBand(suit::SuitType suit, weapon::WeaponType weapon);

/// \brief How far the reload pose is in at magazine reload progress `progress`: with `p =
///   clamp(progress, 0, 1)` and `h(x) = x * x * (3 - 2 * x)`, `h(p / k_reload_pose_in)` for `p <
///   k_reload_pose_in`, 1 for `k_reload_pose_in <= p <= k_reload_pose_out`, `h((1 - p) / (1 -
///   k_reload_pose_out))` for `p > k_reload_pose_out`. In [0, 1]; 0 exactly at `p <= 0` and `p >=
///   1`; non-decreasing on [0, 0.2], non-increasing on [0.8, 1]; `share(p) == share(1 - p)`.
///   Pure.
[[nodiscard]] double reloadPoseShare(double progress);

/// \brief The aim the current side arm is held and drawn at during its magazine reload at `now`.
///   Engaged when `reloadMotion(state, now)` is engaged, the current slot's weapon `w` is
///   `k_pistol` or `k_revolver`, and `carrierClass(suit, weapons, current)` is `k_side_arm`.
///   Otherwise it returns `aim` unchanged: no reload; a shotgun or another weapon; another
///   carrier; a switch in progress, during which `reloadMotion` is never engaged.
///   When engaged, with `e = detail::aimElevationDeg(aim.frame)`, `b = reloadPitchBand(suit,
///   w)`, `r = clamp(e, b.lo_deg, b.hi_deg)` and `s = reloadPoseShare(progress)`: `aim` unchanged
///   (every member equal) when `s == 0` or `r == e`; otherwise `aim` with `frame = H cos(q) +
///   (0, 0, 1) sin(q)`, where `q = e + (r - e) s` in degrees and `H =
///   headingBasis(aim.frame).horizontal`. `target` and `large_frame` are unchanged. So the
///   frame is unit, has `aim.frame`'s heading and the elevation `q`; at `s == 1` the elevation is
///   `r`. Pure.
/// \pre `aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; `now >= *state.live.slots.switched_at` when set.
/// \detail `heldWeaponPose`, `firingWeaponPose` and `holdElbowPole` read the side arm's aim only
///   through its frame, and `torsoSkeletonPose` only through its heading. So the result poses
///   the gun and the right arm as the settled hold at elevation `q`, on an unmoved body.
[[nodiscard]] WeaponAim reloadHoldAim(PlayerState const& state, WeaponAim const& aim,
                                      TickPoint now);
```

Doxygen sentences to add:
- `human_arm_pose.hpp`, `humanArmPoses`' "Reload." paragraph:

  "The current side arm's held box, its elbow pole and its settled hold targets, and the reload gun `G` of this rule, are posed for `A = reloadHoldAim(state, aim, now)` (reload_pose.hpp) instead of `aim`. During a pistol or revolver reload on the side-arm carrier, the gun and the right arm take the settled hold of the reload pitch, eased in over `p < 0.2` and out over `p > 0.8`; elsewhere `A == aim`. Every other part of this rule reads `aim`."

  Its "The right arm is unchanged by a reload" becomes:

  "The right arm is the settled right arm for `A`: `humanArmPoses(state, aim, now, motion, presentation).right` equals `humanArmPoses(S, A, now, motion, presentation).right`, with `S` the same state with no reload running."
- `weapon_motion.hpp`, `weaponBoxPoses`: in the side-arm carrier sentence, "exactly `heldWeaponPose(state, aim)` from `t = 1`" becomes "exactly `heldWeaponPose(state, reloadHoldAim(state, aim, now))` from `t = 1` (`aim` itself outside a side-arm magazine reload)". The settled-state sentence at the end gets the same qualification.
- `weapon_motion.hpp`, `pistolMagazinePose`: "`G = heldWeaponPose(state, reloadHoldAim(state, aim, now))`" in place of "`G = heldWeaponPose(state, aim)`".

### Blast radius

| Header | Target | Dependent targets |
|---|---|---|
| `reload_pose.hpp` (new) | `//src/unbound/animation:reload_pose` | new; everything under `:human_arm` and `:weapon` |
| `human_arm_pose.hpp`, `reload_hand.hpp` | `//src/unbound/animation:human_arm` | 184 |
| `weapon_motion.hpp` | `//src/unbound/animation:weapon` | 134 (inside the 184) |
| `weapon_progress.hpp` | `//src/unbound/animation:weapon_progress` | untouched (196) |

- No header the whole tree includes; the hold table and the kernel are not touched.
- Size: 7 files, one module plus the BUILD file, about 50 to 70 coder turns.

### Derived data

None.
- No hold table, steady table or residual change, and no kernel hash or snapshot version change.
- The relation tests on settled holds (A4, A7, `HoldMatrixTest`, support tests) are untouched: no settled state changes.
- held_arm_model_test's reload report counts (measured, not asserted) may change.

## Acceptance criteria

1. `//src/unbound/animation:reload_pose` exists with the API above. `reload_hand.hpp` static_asserts `k_reload_pose_in == k_reload_hand_in` and `k_reload_pose_out == k_reload_hand_out`.
2. For every suit, the pistol and the revolver on the side-arm carrier, and every view elevation, the current slot's `weaponBoxPoses` entry during the reload equals `heldWeaponPose(state, reloadHoldAim(state, aim, now))`. With a progress in [0.2, 0.8] and an elevation outside the band, that is the settled side-arm hold at the band's nearer edge (test).
3. With no reload, a shotgun break, a wrist crossbow reload, a pistol on a `k_small` carrier, a view elevation inside the band, or progress 0, `humanArmPoses` and `weaponBoxPoses` are bit for bit what they are with `reloadHoldAim` returning `aim` (test).
4. The right arm during a side-arm reload equals the settled right arm of the same state without a reload at `reloadHoldAim(...)` (test).
5. The left hand's `k_reload` target is built on `firingWeaponPose(state, reloadHoldAim(state, aim, now), current)` (test: the clamped wrist on the `pistolMagazineCenter` of that gun at progress in [0.2, 0.8)).
6. `tools/run_tests.sh` green. `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- `reloadPitchBand`: for each suit, the pistol and the revolver, `lo_deg <= 0 <= hi_deg` and `lo_deg < hi_deg`. Do not pin the values.
- `reloadPoseShare`:
  - 0 at `p` -1, 0, 1, 2;
  - 1 at 0.2, 0.5, 0.8;
  - strictly between 0 and 1 at 0.1 and 0.9, with `share(0.1) == share(0.9)` within 1e-12;
  - non-decreasing on a sweep of [0, 0.2] and non-increasing on [0.8, 1];
  - no step larger than 0.01 between neighbours 1e-3 apart (continuity).
- `reloadHoldAim`:
  - Returned unchanged, with members equal bit for bit:
    - no reload;
    - a full magazine;
    - a shotgun with its break running;
    - a wrist crossbow reloading;
    - a pistol in a `k_small` slot, if a loadout allows it (else skip);
    - progress 0 (remaining equal to the full reload);
    - a view elevation inside the band (pitch 0 for every suit and side arm);
    - a reload whose switch is still in progress (`reloadMotion` not engaged).
  - Engaged, at a view pitch 10 degrees outside each band edge, where the band edge is inside -89..89:
    - at progress 0.5 the frame's elevation equals the edge within 1e-9 degrees, with the same heading (horizontal component parallel, positive dot) and unit length;
    - at progress 0.1 the elevation lies strictly between the view elevation and the edge;
    - `target` and `large_frame` equal the input's.
  - Edge: a view elevation exactly at `lo` or `hi` returns `aim` unchanged.
- `humanArmPoses` and `weaponBoxPoses`, through the public functions:
  - Acceptance 2 to 5 as relations: compare against `heldWeaponPose`, `firingWeaponPose` and `humanArmPoses` evaluated at `reloadHoldAim(...)`.
  - The shotgun's break and every other slot's box are unchanged by a pistol reload.
  - Across the ease, at progress steps of 1e-3 from 0 to 0.2, the current side-arm box centre moves continuously: no step over the bound the muzzle continuity gives, 30 mm per degree times the elevation step.
- Smoke: through `stepWorld`, a light suit with the pistol drawn and view pitch -70 fires its 16 rounds. The automatic reload then starts. At the tick at progress 0.5, the drawn pistol box (`weaponBoxPoses`) equals `heldWeaponPose` at elevation -31. Do not pin the number: read the band from `reloadPitchBand`. At the tick after the reload ends, it equals `heldWeaponPose(state, aim)`.
- Do not test: the band values, the share's exact shape beyond the relations above, held_arm_model_test's reload counts.
- Expected test changes:
  - `reload_motion_test.cc` and `hand_pose_test.cc` reload tests aim level (pitch 0, inside every band), so they keep passing.
  - A test that asserts "the right arm is unchanged by a reload" at a pitch outside a band must be rewritten as relation 4.

## Playtest steps

P-ARM-76 Side-arm reload pose.

Scene viewer (the art critic):
```
bazel run //tools/scene_viewer -- --suit light --suit-model mesh --weapons sword,pistol --slot 1 --do look:0,-70@0 --do fire@0 --do reload@100 --camera side --at 100,160,230,430,690,760
```
- The reload starts on the tick of the press, so a shot is within a tick of the progress it is named for:
  - 100 ms: start;
  - 160 ms: easing in;
  - 230 ms: progress 0.2, the gun at the band edge;
  - 430 ms: 0.5;
  - 690 ms: 0.9, easing out;
  - 760 ms: done, back at the aim.
- The same with `--suit heavy`.
- The same with `--weapons sword,revolver` and `--at 100,150,200,350,550,600`.
- The same with `--camera first` at -70 for the first-person view.

In game: `./play --host` on `drop`, light suit, pistol drawn.
1. Look straight down and press R after one shot. The gun and the right arm rise to about 30 degrees below level within about a seventh of a second. The left hand works at the gun's grip, and the gun drops back to your aim as the reload ends.
   - Wrong: the gun stays at your aim while the left hand reaches for it, or the gun snaps up and down without easing.
   - Over-corrected: the gun moves when you reload at level aim.
2. Same looking straight up: the gun comes down to about 30 degrees above level.
3. A second player watches you reload: they see the same.
4. In first person, looking far down, the gun leaves the bottom of the view during the reload and comes back. Accepted.

The magazine still floats ahead of the left fist until SA-7b (ISSUE 26-11-28-10).

## Sequencing

1. **Leaf.**
   - Add `reload_pose.hpp`, `reload_pose.cpp` and the `cc_library` `reload_pose` in `src/unbound/animation/BUILD.bazel`.
   - Add `:reload_pose` to `:human_arm`'s deps, and the static_asserts in `reload_hand.hpp`.
   - Builds green; nothing reads it yet.
2. **Arms.**
   - `human_arm_pose.cpp`: `A = reloadHoldAim(state, aim, now)` for `held`, the settled targets with their elbow pole, and `reload_held`.
   - `human_arm_pose.hpp`: the Doxygen sentences above.
   - Green.
3. **Boxes.**
   - `weapon_motion.hpp`: `weaponBoxPoses`' side-arm settled current box and `pistolMagazinePose`'s `G`, with their Doxygen.
   - Add `:reload_pose` to `:weapon`'s deps.
   - Green.

Not beside SA-7b or SA-6 (both edit `human_arm_pose.cpp` and `weapon_motion.hpp`). Beside map or render plans: fine.

## Open questions

None.

## Not established (planner)

- **Head pose:** the probe checked each band edge on a state whose view pitch equals that edge. The reload state keeps the real view pitch, so the head's pose differs. That can only matter to the head part of the limits greenlight check (`heldArmPoseViolations`). The band edges have 0 mm limits margins on some suits.
- **Left hand in the ease windows:** while the gun moves and the left hand blends from its normal hold to the reload target, the arms were not checked for clipping. Only the settled endpoints were.
- **The look:** P-ARM-76.
