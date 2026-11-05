# PLAN-side-view-aim-sim: steep aims stay in the slice in a clamped world (kinematics and sim)

Status: ready
Pair: normal
Backlog source: docs/backlog/fix-muzzle-and-aim-line.md (part 2a of 3; runs after `PLAN-muzzle-origin.md`; `PLAN-side-view-aim-draw.md` follows it)
Concept sources: none. No row of guidance/*.csv names the aim frame or the side view's gun heading; the decisions below are the developer's in the planning session.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In side view, a cursor steeply above or below the player on the side behind the slice direction swings the held gun out of the slice. The probe below shows up to 90° out at 80° of elevation. The cause is the steep aim band, which blends the gun's heading toward the view yaw, and the view yaw is always the slice direction in side view.

This plan gives the aim helpers an optional clamp plane. In a clamped world the steep band blends toward the slice end on the target's side, so the gun and the hold frame stay in the plane at every elevation. The sim passes the world's plane, so rounds, throws, flags and the grapple leave from the in-plane pose. Drawing follows in `PLAN-side-view-aim-draw.md`.

The plan also closes the aim-basis contract gaps of 26-09-29-20.

## Scope

- In:
  - `weaponAim`, `weaponAimOf` and `weaponAimForLook` take an optional clamp plane (default: none, today's rule). A new `detail::steepBlendYaw` picks the yaw the steep band blends toward.
  - The physics launch bases and `spawnFromBasis` take the plane (default none). The decide path, the server judge and the grapple rope's owner end pass `effectiveConstraint` of the world. The grapple aim preview passes the plane of the world it receives.
  - 26-09-29-20 is closed by Doxygen statements and tests:
    - `aimBasis(aim, heading)`'s fallback is unreachable from its two callers;
    - a promised `right` for the held gun;
    - `steepAimFrame` gets a direct contract.
- Out (do not add):
  - Every renderer, `FrameScene`, the shell and the app overlays (`PLAN-side-view-aim-draw.md`).
  - The ballistic aim files: `ballisticAimApplies` is false in a clamped world, so `ballistic_aim.cpp` and `app/ballistic_tilt.cpp` keep the default.
  - A joiner using side view on an unclamped server (the world has no plane, so nothing changes for it).
  - Making `view_yaw` face the cursor: rejected in the issue, because the sim reads `view_yaw` for wall ride, melee, placement and launch bases.
  - A scene-viewer clamp option.

## Current state

Verified by reading `main` at `60cbfb8`.

- **The steep band.** `unbound/kinematics/weapon_pose.hpp:318-333` `weaponAim(state, target, view_dir)`: with `d = target - eyePoint(state)` and `e = atan2(d.z, |d.xy|)`:
  - `|d| <= 5 mm` gives `view_dir`;
  - `|e| <= 75°` gives `normalize(d)`;
  - steeper calls `detail::steepAimFrame(d, e, yawFromQuantum(view_yaw))` (:276-287): azimuth `a_t + w * wrap(a_v - a_t)`, `w = smoothstep((|e| - 75°) / 10°)`, elevation clamped to ±89° (`k_aim_frame_*`, kinematics/tuning.hpp:30-41).
  - The doc (:310-317) already names the side-view discontinuity.
  - `weaponAimOf` (:337-340) and `weaponAimForLook` (:365-370) forward to it.
- **Probe** (the header's formula evaluated for an in-plane target exactly behind the view yaw). The heading leaves the slice plane by 5.0° at 76°, 38.9° at 78°, 90.0° at 80°, 38.9° at 82° and 5.0° at 84°, and lies on the far slice end from 85° on.
- **Side view inputs.**
  - `src/unbound/shell/controls.cpp:91-95`: in side view `view_yaw` = the slice direction's yaw and `view_pitch` = 0 (`side_view_yaw`, shell.cpp:618-619), and `aim_target` = the cursor's point on the slice plane.
  - Bodies are re-constrained to the slice line every tick (`Slice` doc, common/types.hpp:51-57).
- **A clamped world means side view for humans.**
  - `shell/cameras.hpp:258-266`: ToggleView/SelectView from side is refused "unless the session is clamped (sessionFreeHeading false)".
  - Local play and a listen host unclamp the world when entering mouselook (`enterMouselook`, :195-198) and re-clamp on leaving (:205-207).
  - So in a world whose `effectiveConstraint` has a plane, every human is in side view and aims at points of the plane.
- **The world's plane.** `kinematics/constraint.hpp` `effectiveConstraint(world)` returns `clampedTo(world.rules.slice)` or `freeHeading()`. `MovementConstraint::plane` is `std::optional<Slice>` (state/rules.hpp:32-52). `stepWorld` computes `constraint = effectiveConstraint(prev)` (world_step.cpp:160).
  - Do not default-construct `MovementConstraint`: its default is *clamped* to `Slice{}` (rules.hpp:36). Use `std::optional<Slice>`.
- **Sim callers of the aim** (non-test):
  - `src/unbound/physics/projectile.cpp`: 1234 `fireLaunchBasis`, 1240 `throwLaunchBasis`, 1250 `spawnFromBasis`;
  - `src/unbound/physics/action_gate.cpp`: 231 `flagThrowLaunchBasis`, 236 `grappleLaunchBasis`;
  - `src/unbound/physics/grapple_step.cpp:95-97` `ropeOwnerEnd(owner)`, called at :639, :788 and :817 inside functions that hold a `WorldState`.
  - Basis users: world_step.cpp :298, :352, :395, :312/:399 (`spawnFromBasis`) and :432 (`grappleLaunchBasis`); `judgeBasis` in action_gate.cpp:55-100 (reached from `stepAuthored`, which takes `constraint`).
  - `src/unbound/preview/grapple_aim.cpp:24` `grappleLaunchBasis(ego, …)` inside `previewGrappleAim(WorldState const& world, …)` (grapple_aim.hpp:60-62). The `//src/unbound/preview:preview` target lacks a `//unbound/kinematics:constraint` dep today; physics `:sim` has it (BUILD.bazel:131).
- **26-09-29-20 facts.**
  - `detail::aimBasis(aim_dir, heading)` (:128-142) is called only by:
    - `throwOrigin` (:643-644), whose heading is `headingBasis(aim_dir).horizontal`, the aim's own horizontal;
    - `speedLanceAxis` (speed_lance.hpp:52-53), whose forward is `aimDirFromViewAngles` and heading the view yaw.

    In both, the aim's horizontal part points along the heading, so the short-vector fallback is never reached.
  - The held gun no longer uses it: `detail::heldGunAt` (:468-481) builds `right = normalize(cross(barrel, up))`.
  - Existing tests of `aimBasis(aim, heading)`: weapon_pose_test.cc:262-340. `steepAimFrame` has no direct test.
- Issues closed: `docs/issues/high-26-09-29-19-side-view-gun-heading-swings.md` (sim half; its drawing half closes with `PLAN-side-view-aim-draw.md`, which deletes the file) and `docs/issues/low-26-09-29-20-aim-basis-steep-frame.md` (this plan). Neither has a code link.

## Design

- **Rule.** `detail::steepBlendYaw(d, view_yaw_rad, clamp)` gives the yaw the steep band blends toward:
  - with no clamp: `view_yaw_rad`, today's rule;
  - with a clamp plane of direction yaw `a_s = atan2(dir.y, dir.x)`: `a_s` when `dot(d.xy, dir.xy) >= 0`, else `a_s + pi` wrapped into (-pi, pi]. That is the slice end on the target's side; a target straight above or below (`d.xy` zero) gives `a_s`.

  `weaponAim` passes it to `steepAimFrame` in place of the view yaw. For a target in the plane (`d.xy` along ±`dir`) the target azimuth already equals that end, so the blend changes nothing: the frame is `normalize(d)` with its elevation capped at ±89°, and its heading stays in the plane.
  - The facing flips when `dot(d.xy, dir.xy)` changes sign: the cursor crossing straight above or below the eye. That is the developer's decision ("flip at the vertical").
  - Off-plane targets cannot occur in a clamped world, apart from the ≤ 1 mm rounding of the cursor point. They still get a defined result.
- **Where the plane comes from.** Physics passes `constraint.plane` (`effectiveConstraint` of the stepped world). Every new parameter is `std::optional<Slice> const& clamp = std::nullopt`, so tests and presentation callers compile unchanged and keep today's rule until `PLAN-side-view-aim-draw.md` passes the plane.
- **Signatures gaining the trailing `clamp` parameter (default `std::nullopt`):**
  - kinematics: `weaponAim`, `weaponAimOf`, `weaponAimForLook`;
  - physics: `fireLaunchBasis`, `throwLaunchBasis`, `flagThrowLaunchBasis`, `grappleLaunchBasis`, `spawnFromBasis`;
  - physics, file-local: `ropeOwnerEnd` (grapple_step.cpp) and `judgeBasis` (action_gate.cpp).

  `muzzlePoint`, `throwOrigin` and `grappleMuzzlePoint` keep taking an aim frame and stay unchanged.
- **After `PLAN-muzzle-origin.md`** the decide path reads `tickStartLaunchBasis(agent, fireLaunchBasis(agent, …, id, constraint.plane))`; this plan adds only the last argument.
- **Dependency edges.** New BUILD dep `//src/unbound/preview:preview` → `//unbound/kinematics:constraint`. That is an allowed direction (preview → kinematics; `scripts/dependency_rules.txt` already lets preview reach kinematics, it depends on `kinematics:weapon_pose`). No other new edge.
- **Numbers.** None new. 75°, 85° and 89° are `k_aim_frame_blend_start`, `k_aim_frame_blend_end` and `k_aim_frame_max_elevation`.
- **Wire and versions.** No wire change. The kernel hash changes only if `kernel_identity_test`'s scenario has a clamped world with a target above 75°: run it and re-pin only if it fails.

### Public API sketch

`unbound/kinematics/weapon_pose.hpp`, in `namespace detail` before `steepAimFrame`:

```cpp
/// \brief The yaw (radians) the steep aim band blends a target's heading toward, for the
///   eye-to-target offset `d` (mm): `view_yaw_rad` without a clamp; with a clamp plane of
///   direction yaw `a_s = atan2(clamp->direction.y, clamp->direction.x)`, `a_s` when
///   `d.x * clamp->direction.x + d.y * clamp->direction.y >= 0` and `a_s + pi` otherwise,
///   wrapped into (-pi, pi]: the slice end on the target's side.
/// \pre With a clamp, `clamp->direction` has a non-zero horizontal part (`Slice` keeps it a
///   unit horizontal vector). Its length and `z` do not matter.
/// \detail A `d` with zero horizontal part (target straight above or below) gives `a_s`. The
///   result jumps by pi where the dot product changes sign: the target crossing the vertical
///   plane through the eye perpendicular to the slice. `clamp->origin` is not read. Pure.
[[nodiscard]] inline double steepBlendYaw(Vec3<double> const& d, double view_yaw_rad,
                                          std::optional<Slice> const& clamp);
```

`detail::steepAimFrame(d, elevation, toward_yaw_rad)`: only the third parameter is renamed. Its Doxygen becomes a direct contract:

```cpp
/// \brief The steep-band aim frame (see `weaponAim`) for the eye-to-target offset `d` (mm), its
///   elevation `elevation` and the yaw `toward_yaw_rad` the heading blends toward.
/// \pre `d` is non-zero and `|elevation| > k_aim_frame_blend_start` (the domain `weaponAim` calls
///   it on); `elevation` is `atan2(d.z, |d.xy|)`.
/// \detail With `a_t` the azimuth of `d.xy` (`toward_yaw_rad` when `|d.xy| < 1e-9 mm`) and `w =
///   smoothstep(clamp((|elevation| - 75 deg) / 10 deg, 0, 1))` (`smoothstep(x) = 3x^2 - 2x^3`):
///   azimuth `a_t + w * wrap(toward_yaw_rad - a_t)` (`wrap` into (-pi, pi]), elevation
///   `clamp(elevation, -k_aim_frame_max_elevation, k_aim_frame_max_elevation)`, as
///   `aimDirFromYawPitch`. Unit. At `|elevation| >= 85 deg` the azimuth is `toward_yaw_rad` up to
///   rounding. When `toward_yaw_rad` equals `a_t` (mod 2 pi) the azimuth is `a_t` at every
///   elevation. Continuous in `d` except where `wrap` switches arcs (`a_t` exactly opposite
///   `toward_yaw_rad`). Pure.
[[nodiscard]] inline Vec3<double> steepAimFrame(Vec3<double> const& d, double elevation,
                                                double toward_yaw_rad);
```

`weaponAim`:

```cpp
/// \brief The aim of `state` toward `target` with view direction `view_dir`, under the clamp
///   plane `clamp` of the world it acts in (none: a free-heading world).
/// \pre `view_dir` is a unit vector; with a clamp, as `detail::steepBlendYaw`.
/// \detail (Today's text, with the steep bullet reading:) steeper: `frame =
///   detail::steepAimFrame(d, e, detail::steepBlendYaw(d, a_v, clamp))`, `a_v =
///   yawFromQuantum(state.live.look.view_yaw)`. Without a clamp this is bit-identical to the
///   rule before the clamp existed. With a clamp, for a target whose `d.xy` is parallel or
///   anti-parallel to the clamp direction (every target in a clamped world, where bodies and
///   aim points lie in the plane), the frame's azimuth is the azimuth of `d.xy` and its heading
///   lies in the plane at every elevation. The facing flips between the two slice ends where the
///   target crosses straight above or below the eye (see `steepBlendYaw`). The rest of the
///   paragraph (translation invariance, continuity) stands. The side-view sentence becomes: "a
///   caller that passes no clamp in a clamped world sees the discontinuity behind the slice
///   direction; the sim and the renderers pass the world's plane".
[[nodiscard]] inline WeaponAim weaponAim(PlayerState const& state, Vec3<Length> const& target,
                                         Vec3<double> const& view_dir,
                                         std::optional<Slice> const& clamp = std::nullopt);

/// \brief `weaponAim(state, toLength(effectiveAimTarget(state, state.live.look.aim_target)),
///   aimDirFromViewAngles(state), clamp)`: the aim every viewer poses an agent with.
[[nodiscard]] inline WeaponAim weaponAimOf(PlayerState const& state,
                                           std::optional<Slice> const& clamp = std::nullopt);

/// \brief (Today's text; the forwarding sentence becomes `weaponAim(s, target,
///   aimDirFromYawPitch(heading_yaw_rad, view_pitch_rad), clamp)`.) The 2e-3 rad promise for a
///   target on the view ray holds for `clamp` none, and for a clamp whose direction is
///   parallel or anti-parallel to the heading.
[[nodiscard]] inline WeaponAim weaponAimForLook(PlayerState state, Vec3<Length> const& target,
                                                double heading_yaw_rad, double view_pitch_rad,
                                                std::optional<Slice> const& clamp = std::nullopt);
```

Doc-only additions (26-09-29-20):

- `detail::aimBasis(aim_dir, heading)`: append "Its two callers (`throwOrigin`, with the aim's own horizontal as heading, and `speedLanceAxis`, with forward on the view-yaw heading) only pass aims whose horizontal part points along `heading`, so the short-vector fallback is never reached from them."
- `heldGunMuzzleAnchor`: append "With `b` the hold row's barrel and `(R, F, U)` the hold frame's right, forward and up, `basis.right = normalize(b.y * R - b.x * F)`: horizontal at every aim, at the angle `atan2(b.x, b.y)` from the hold frame's right (which turns with the aim heading), however close to vertical the barrel is (`|b.z| < 1`)."

`src/unbound/physics/action_gate.hpp`: append a trailing `std::optional<Slice> const& clamp = std::nullopt` to `fireLaunchBasis`, `throwLaunchBasis`, `flagThrowLaunchBasis`, `grappleLaunchBasis` and `spawnFromBasis`. Each `\brief` reads "aim as in fireLaunchBasis"; `fireLaunchBasis`' aim becomes `weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp)`, and `spawnFromBasis`' `weaponAim(…, clamp)`. Add one `\detail` sentence to `fireLaunchBasis`: "`clamp` is the plane of the world the author acts in; `stepWorld` and the server judge pass `effectiveConstraint(world).plane`."

`stepAuthored`: "the server origin … derived with the plane of `constraint`."

`world_state.hpp` decide-path paragraph: "every basis and spawn takes the stepped world's plane (`effectiveConstraint`)."

`src/unbound/physics/projectile.hpp` `spawnFiredProjectile` / `spawnThrownProjectile`: "free heading (no clamp)".

`src/unbound/preview/grapple_aim.hpp` `previewGrappleAim`: "the basis is `grappleLaunchBasis(ego, effectiveAimTarget(ego, held_aim_target), effectiveConstraint(world).plane)`".

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `unbound/kinematics/weapon_pose.hpp` | `//unbound/kinematics:weapon_pose` | 334 |
| `src/unbound/physics/action_gate.hpp`, `.cpp`, `projectile.cpp`, `world_step.cpp`, `grapple_step.cpp` | `//src/unbound/physics:sim` | 199 |
| `src/unbound/physics/world_state.hpp`, `projectile.hpp` (docs) | `//src/unbound/physics:types` | 206 |
| `src/unbound/preview/grapple_aim.cpp`, `.hpp`, `BUILD.bazel` | `//src/unbound/preview:preview` | 25 |
| `src/unbound/physics/kernel_identity_test.cc` (only if the hash moves) | test | – |

- 10 to 11 files, three packages: kinematics, physics, and preview (one line plus a dep).
- `weapon_pose.hpp` is the tree-wide header. It changes in step 1 alone, API-stable: defaulted parameters, behaviour bit-identical without a clamp.
- Expected 40-70 coder turns.

### Derived data

- Kernel hash: unchanged unless the identity scenario aims steeply in a clamped world. Re-pin only if `kernel_identity_test` fails, and name both values in the commit message.
- Snapshot 76 and replay 5: unchanged.
- Hold tables, arm layouts and baked maps: none. The hold table is read at the frame's elevation, which this plan does not change for a free world. In a clamped world the elevation is the target's, capped at 89°, as today.
- Relation tests: `animation/weapon_clearance_test` and the hold relation tests pose free-heading aims and are unaffected.

## Acceptance criteria

1. `detail::steepBlendYaw` exists in `weapon_pose.hpp` with the sketch's Doxygen. `weaponAim`, `weaponAimOf` and `weaponAimForLook` have the trailing defaulted `clamp`. `steepAimFrame`'s third parameter is `toward_yaw_rad` with the direct contract.
2. With `clamp` none, every existing test of `weaponAim`, `weaponAimOf` and `weaponAimForLook` passes unchanged: no expectation in `weapon_aim_test.cc`, `weapon_pose_test.cc` or `frame_scene_test.cc` is edited.
3. The five physics basis functions and `spawnFromBasis` have the trailing defaulted `clamp`. In `world_step.cpp` every call of them, and of `spawnFromBasis`, passes `constraint.plane`. `judgeBasis` receives and passes the `constraint` plane from `stepAuthored`. `ropeOwnerEnd` takes the plane, and its three callers pass `effectiveConstraint(*world).plane` (or the `next` world they hold).
4. `previewGrappleAim` passes `effectiveConstraint(world).plane`, and `//src/unbound/preview:preview` lists `//unbound/kinematics:constraint`.
5. `ballistic_aim.cpp` and `app/ballistic_tilt.cpp` are untouched.
6. The Doxygen additions for `aimBasis(aim_dir, heading)` and `heldGunMuzzleAnchor` are in place.
7. `docs/issues/low-26-09-29-20-aim-basis-steep-frame.md` is deleted. `docs/issues/high-26-09-29-19-side-view-gun-heading-swings.md` stays, with one line appended by the coder: "Sim half done; drawing in PLAN-side-view-aim-draw." The issue's "Where" remains.
8. `tools/run_tests.sh` and the four merge-gate scripts pass.

## Test contract

**`detail::steepBlendYaw(d, view_yaw_rad, clamp)`**
- No clamp: returns `view_yaw_rad` for any `d`.
- Clamp with direction at yaw `a_s` (use a yaw off the axes, e.g. 30°):
  - `d.xy` along `+dir` returns `a_s`;
  - along `-dir` returns `a_s + pi` wrapped (check the wrap at `a_s` near ±pi too);
  - an off-plane `d.xy` with positive dot returns `a_s`, negative returns the opposite end;
  - exactly perpendicular (dot 0) returns `a_s`;
  - `d.xy` zero returns `a_s`.
- A non-unit direction (scaled by 3, or with a non-zero `z`) gives the same result as the unit one.
- `clamp->origin` is not read.

**`detail::steepAimFrame(d, e, toward)`** (direct, new)
- Unit for every input in its domain.
- Elevation of the result: `e` for 75° < `|e|` ≤ 89°; ±89° beyond.
- `toward == a_t`: azimuth `a_t` at every `|e|` in (75°, 90°).
- `toward` 90° off `a_t`: at `|e|` 80° (`w` = 0.5) the azimuth is halfway (45° off `a_t`). At 85° and above it is `toward` within 1e-9.
- The wrap side: with `toward − a_t` just under +180° the arc runs positive, just over it runs negative.
- `|d.xy| < 1e-9 mm` uses `toward` as `a_t`.

**`weaponAim(state, target, view_dir, clamp)`**
- No clamp equals today's results bit for bit (classes: degenerate, `|e|` ≤ 75°, steep).
- Clamp at yaw 30°, body in the plane, target in the plane:
  - ahead of and behind the eye, at every elevation from −89° to 89° in 1° steps (75° to 85° included) and at ±89.5°;
  - the frame's azimuth equals the azimuth of `d.xy` within 1e-9 rad (heading in the plane);
  - its elevation is `e` capped at ±89°.
- Same with the view yaw the slice yaw and with the view yaw opposite: no effect.
- Flip: an in-plane target at 88° just behind and just ahead of the vertical through the eye gives headings on opposite slice ends.
- `|e|` ≤ 75°: `normalize(d)` exactly, clamp or not.
- Translating body and target by the same vector leaves the frame unchanged.
- `weaponAimOf(s, c)` equals `weaponAim(s, toLength(effectiveAimTarget(s, s.live.look.aim_target)), aimDirFromViewAngles(s), c)`.
- `weaponAimForLook(…, c)` equals its documented forward, with `c`.

**`heldGunMuzzleAnchor`** (26-09-29-20 b). For every suit and hold class, at aim elevations −89°, −85°, 0°, 85° and 89° and two yaws:
- `basis.right.z == 0` within 1e-12;
- `dot(basis.right, R) = b.y / hypot(b.x, b.y)` within 1e-9, with `R = detail::holdFrame(state, frame).right` and `b = holdAt(suit, cls, aimElevationDeg(frame)).barrel`.

**`detail::aimBasis(aim, heading)`** (26-09-29-20 a). For aims whose horizontal part points along `heading` at pitches from −89.999° to 89.999° (include 1e-6 rad from vertical), and the exact verticals: `right` equals `cross(heading, up)` within 1e-9. The fallback branch is not exercised by these callers' class. Do not test the fallback's internal threshold.

**Sim through `stepWorld`.** World with `rules.constraint` clamped and `rules.slice` at yaw 30° through the origin. Shooter in the plane with side-view controls: `view_yaw` the slice yaw, `view_pitch` 0, `aim_target` in the plane behind the shooter at elevations 76°, 80°, 84° and 89° from its eye. Fire one shot each:
- `weaponAimOf(A, effectiveConstraint(world).plane).frame` has its azimuth on the slice line.
- The `FireEvent` position equals the decide-path origin built from `fireLaunchBasis(A, aim, id, plane)` (with `PLAN-muzzle-origin`'s `tickStartLaunchBasis` around it).
- The same scene with a free-heading world gives an azimuth more than 45° off the line at 80° (shows the case is real).
- Projectile throw, flag throw and grapple cast in the same clamped scene: the basis origin equals the corresponding `…LaunchBasis(A, aim, plane)` (with the tick-start shift where `PLAN-muzzle-origin` applies it); for the grapple, the hook's launch origin.

**Judge.** The decided action list of that clamped shooter (fire, throw, cast), applied as authored actions with the same constraint, is accepted and spawns bit-identically.

**Grapple preview.** `previewGrappleAim` on the clamped world: its path's first point equals `grappleLaunchBasis(ego, aim, plane).origin`.

**Do not test.** The values of 75°, 85° and 89°, the 1e-9 horizontal threshold's exact value, `smoothstep` coefficients beyond the halfway point, or internal helpers of grapple_step.cpp.

## Playtest steps

None of its own: nothing drawn changes until `PLAN-side-view-aim-draw.md`, whose step covers both.

## Sequencing

Run after `PLAN-muzzle-origin.md` has merged (shared lines in `world_step.cpp`, `action_gate.*`, `projectile.cpp`). Each step builds and leaves `tools/run_tests.sh` green.

1. **`weapon_pose.hpp` alone.** Add `steepBlendYaw`, rename `steepAimFrame`'s parameter, add the defaulted `clamp` to the three aim functions, and add the Doxygen (26-09-29-20 included). No caller changes. Rebuilds 334 targets once.
2. **Physics.**
   - Add the defaulted `clamp` to the five basis functions and `spawnFromBasis` (`action_gate.hpp`, `action_gate.cpp`, `projectile.cpp`).
   - Pass `constraint.plane` at every call in `world_step.cpp` and in `judgeBasis`/`stepAuthored`; thread the plane into `ropeOwnerEnd` and its callers in `grapple_step.cpp`.
   - Doc lines in `world_state.hpp` and `projectile.hpp`.
   - Run `kernel_identity_test` and re-pin only on failure.
3. **Preview.** `grapple_aim.cpp` passes the world's plane; add the BUILD dep; doc line in `grapple_aim.hpp`. Run `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check`.
4. **Issues.** Delete `docs/issues/low-26-09-29-20-aim-basis-steep-frame.md`; append the progress line to 26-09-29-19; run `python3 scripts/check_docs_refs.py --check`.

May run beside `PLAN-chaingun-barrel-phase.md` (disjoint files). Must not run beside `PLAN-side-view-aim-draw.md`, which needs step 1 merged.

## Out of scope / follow-ups

- `PLAN-side-view-aim-draw.md`: `FrameScene` carries the world's plane, every renderer and the app overlays pass it, and it closes 26-09-29-19.
- A joiner in side view on an unclamped server: its world has no plane, so its steep aims behind the slice still swing for every viewer. It needs the session to know a player's slice; no issue filed, the developer decides.
- A scene-viewer clamp option (`scene_runner` always builds a free-heading world, scene_runner.cpp:174), so clamped aims can be pictured.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the `k_aim_frame_*` constants); the probe's angles were computed from the header's own formula.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise carries a probe (heading off the plane per elevation); derived data listed.
- [x] Issue IDs exist (26-09-29-19, 26-09-29-20); no playtest ID; no "with tests" in coder steps.
- [x] One new dependency edge, allowed (preview → kinematics:constraint); no cycle.
- [x] Blast radius filled in; the tree-wide header is step 1 alone; the plan fits the size limit.
- [x] Simulation invariants hold (pure, deterministic; a float decision on double aim math as today, no new state).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
