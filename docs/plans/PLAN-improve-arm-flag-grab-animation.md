# PLAN-improve-arm-flag-grab-animation: the utility arm leans beside the head toward a flag

Status: ready
Pair: normal (one module; a closed-form pose rule with probe-picked numbers; existing tests whose pins move)
Backlog source: docs/backlog/improve-arm-flag-grab-animation.md: "new flag-reach animation is too passive, when the utility arm can reach beside the head, it should, when it can reach further forward by moving the lower joint and minimizing the margin between head and arm, do so. (This should be mathematically describable, so do the math first (assuming the BODY shape head, which angles the arm joints should be able to use for with flag position (yaw)))"
Concept sources: none (presentation pose; no sheet row on arm animation; no deviation or under-playtest file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

While the utility arm reaches for a flag, segments 1 and 2 no longer stay upright behind the head.
The arm leans from its root toward the flag's bearing:
- sideways beside the head, for a flag to the side;
- back, for a flag behind;
- on the heavy (root right of the head), also forward on its right side.

The lean stops where the arm would come within 10 mm of the drawn helmet, so the hand ends 200 to 217 mm closer to the flag on average (up to 272 mm for a flag behind). This holds without the arm entering the head, neck, yoke or pack any deeper than the flag carry does. The rule is closed form: angles from the flag's bearing and a line/ellipsoid tangency against the helmet.

## Scope

- In:
  - the approach reach (reach weight `w >= 1/2`) and the pull-in of an `armCanHandleFlag` arm, every suit, every bearing, aim pitch in [-80, +45] degrees;
  - the new constants and helpers in `arm_reach.{hpp,cpp}`, `armPose`'s two flag sites and their Doxygen;
  - existing tests in `arm_pose_test.cc` that pin "segments 1 and 2 are the carry's" or the old reach pose (coder adapts them);
  - one extra shot in `tools/scene_viewer/scenes/rig_f_flag_reach.sh`.
- Out:
  - the flag-carry pose itself and its graze of the light's and medium's helmet (ISSUE 26-11-09-03 stays open);
  - `detail::flagReachJoints` (unchanged, still the hand direction source);
  - `flagPullInGrip` (the flag's own travel path) and `heldFlagPose`;
  - the throw, the human arms, 2D;
  - flags with `|dz|` above `k_flag_grab_half_height_mm / 2` (not promised, as today);
  - the large arm on the heavy (it is not a body part; the heavy's lean is outward, away from it).

## Current state (read on `main` f4934c9; the probes ran on b5b8576, and no file below changed between them)

- `src/unbound/animation/arm_reach.hpp` (target `//src/unbound/animation:pose`):
  - `k_flag_reach_lead_mm = 3000 mm` (`:27`), `k_flag_pull_in_ns = 300 ms` (`:41`), `k_flag_reach_hand_floor_deg = 15.0` (`:48`).
  - `detail::flagReachJoints(root, grip, lengths, chest)` (`:83`):
    - segments 1 and 2 go straight up the chest;
    - the hand runs from the elbow `root + chest.up (l1 + l2)` toward `grip`, its elevation floored at `φ = 15° · max(0, dot(h, chest.forward))`;
    - the body is in `arm_reach.cpp:25-45`.
  - `detail::flagPullInShare` (`:91`), `detail::flagReach` (weight `w`).
- `src/unbound/animation/arm_pose.cpp`, `armPose` idle phase:
  - pull-in (`:161-176`): `blend(flagReachJoints(R, G0, lengths, Q), FK(k_flag_carry), s)`, `G0 = standingFlagGrip(grabbed_from)`, `s = flagPullInShare(..)`;
  - approach (`:183-195`): `w < 0.5 ? blend(I, carry, 2w) : blend(carry, flagReachJoints(R, G, lengths, Q), 2w - 1)`;
  - `blend` is `blendArmJoints` (per-segment `slerpUnit` about `chest.right`, `arm_rig.hpp:250`).
- `arm_pose.hpp:203-219` documents both sites. `:271-282` is the "Flag reach" clearance clause:
  - head and jaw are no deeper than `FK(k_flag_carry)`, and not inside where the carry is outside;
  - the clause also says "Segments 1 and 2 are the carry's from the reach weight 1/2 on" (`:279-280`).
- Geometry (`unbound/modelling/suit/suit_geometry.hpp`):
  - arm 200/200/400 mm, segment radius 35 mm;
  - `arm_root` (right, forward, up): light (0, -140, 1465) `:465`, medium (0, -175, 1615) `:543`, heavy (230, -150, 1850) `:621`;
  - `helmet_half` light (78, 98, 110), medium (80, 100, 115), heavy (83, 103, 120); `inflation` 20/40/60.
  - The drawn helmet is the ellipsoid at `bodyLandmarks(p).head_center` with semi-axes `helmet_half + inflation`, carried by the head bone. `drawnInflation(k_head)` is the full inflation (`unbound/modelling/suit/body.hpp:230-240`, `:551`; `body_proportions.hpp:196-198`).
- `restPointOn(suit, pose, bone, offset)` (`src/unbound/animation/skeleton_frame.hpp:223`) places a rest point on a posed bone. `torsoSkeletonPose(..).bones[k_head]` is the posed head bone, which the view pitch tilts.
- Tests:
  - `src/unbound/animation/arm_reach_test.cc` covers `flagReachJoints` (unchanged here).
  - `src/unbound/animation/arm_pose_flag_clearance_test.cc` holds:
    - the head clause, `:182` approach and `:202` pull-in;
    - continuity, `:230` approach (1 mm steps against 10 mm) and `:257` pull-in (1 ms frames against 10 ms);
    - the walk-up smoke, `:285`.
  - Pinned to the old pose in `arm_pose_test.cc`:
    - `AFlagWithinTheGrabRadiusGivesTheFullReachPose` (`:1092`);
    - `InsideTheLeadTheArmBlendsFromTheIdleThroughTheCarryToTheReach` (`:1105`);
    - `StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` (`:1183`);
    - `SegmentsOneAndTwoAreTheCarrysAndTheEndMeetsTheCarry` (`:1226`);
    - `TheApproachWeightClassesPassThroughTheCarry` (`:1266`);
    - the `reachPose` helper (`:1069`).
- Playtest: `P-ARM-50` describes the over-head reach. Next free ID: `P-ARM-51`.

## Decisions taken (developer, 2026-11-14)

- Only the root joint moves: segments 1 and 2 stay in line and lean together.
- The arm keeps 10 mm from the drawn helmet.
- The arm leans toward every bearing (side, back, and forward where the head allows).
- The lean cap is picked by probe. Probe 4 picked 45 degrees.
- Middle-joint pivot: probed and rejected; it reaches about half as far.

## The math (what the coder implements)

Frame: `U = chest.up`, `F = chest.forward`, `Rt = chest.right` of the posed chest; root `R`; grip `G`; lengths `l1, l2, l3`; cap `α = k_flag_reach_lean_cap_deg`.
The root's side is `ρ = sign(suitGeometry(suit).arm.root.right)`: 0 on the light and medium, +1 on the heavy.

1. **Head ellipsoid** `H`:
   - centre `C = restPointOn(suit, torso, Bone::k_head, bodyLandmarks(p).head_center)`;
   - axes `e_i` = the posed head bone's (`right`, `forward`, `up`);
   - semi-axes `a_i = helmet_half_i + p.inflation + segment_radius + k_flag_reach_head_margin_mm`, with `p = suitGeometry(suit).body_proportions`.
   - Write `M(x) = (dot(x - C, e_i) / a_i)_i` for points and `m(v) = (dot(v, e_i) / a_i)_i` for directions.
2. **Fit**:
   - with `p0 = M(R)` and `q = m(U)`, `g = |p0|² - (p0·q)² / |q|²`;
   - if `g < 1`, scale every `a_i` by `sqrt(max(g, 0)) (1 - 1e-9)`;
   - so the upright line `R + t U` lies just outside, and the carry's own graze never blocks a lean.
3. **Blocked arc** of the sweep `d(x) = cos x · V + sin x · W` from `R` (`flagLeanBlockedArc`):
   - with `p0 = M(R)`, `qv = m(V)`, `qw = m(W)`: `A = p0·qv`, `B = p0·qw`, `P = |qv|²`, `Q = qv·qw`, `S = |qw|²`, `γ = |p0|² - 1`;
   - if `γ <= 0`, the arc is `(-π/2, π/2)`;
   - else `τ = tan x` is blocked iff `(B² - γS) τ² + 2 (AB - γQ) τ + (A² - γP) > 0` and `A + Bτ < 0` (the line meets `H`, ahead of `R`);
   - the blocked `τ` form one interval; the arc is `atan` of its ends (`±π/2` for an unbounded end), `nullopt` when empty.
4. **Limit** (`flagLeanLimit`): lean from 0 toward `want >= 0`, stop at first contact.
   - `want` when there is no arc, or `hi <= 0`, or `lo >= want`;
   - else `max(0, lo)`.
5. **Wanted lean** toward `G`'s bearing:
   - with `v = G - R`, `f = v·F`, `r = v·Rt`, `ℓ = hypot(f, r)`;
   - `ℓ <= 1e-9 mm`: `σ* = ω* = 0`, `side = +1`;
   - otherwise `cψ = f / ℓ`, and:
     - `ρ = 0`: `side = r >= 0 ? +1 : -1`, `sψ = |r| / ℓ`;
     - `ρ = +1`: `side = +1`, `sψ = max(0, r) / ℓ`;
     - `ρ = -1`: `side = -1`, `sψ = max(0, -r) / ℓ`.
   - Then `σ* = atan2(sin α · sψ, cos α)` and `ω* = asin(sin α · cψ)`.
   - That is the direction `cos α U + sin α (cψ F + sψ side Rt)` written as a side tilt `σ` followed by a forward swing `ω`. An off-midline root (the heavy) never tilts across the head.
6. **Full lean** (`flagLean`), with `S = side · Rt`:
   - `σ1 = flagLeanLimit(σ*, flagLeanBlockedArc(H_fit, R, U, S))`;
   - `V = U cos σ1 + S sin σ1`;
   - `ω1` = `ω*` if `ω* < 0` (lean back); else 0 if `ρ = 0`; else `flagLeanLimit(ω*, flagLeanBlockedArc(H_fit, R, V, F))`.
   - Why `ω1 = 0` on a midline root: the root rests on the yoke, and probes 1 and 2 show a forward swing from there cuts the yoke and neck (up to 32 and 34 mm deeper than the carry). The heavy's root sits beside them.
7. **Pose at share `k`** (`flagLeanJoints`):
   - `d = (U cos kσ1 + S sin kσ1) cos kω1 + F sin kω1`, `J1 = R + d l1`, `E = J1 + d l2`;
   - `u` = the hand direction of `flagReachJoints(R, G, lengths, chest)` (from the upright elbow; probe 4: aiming from the leaned elbow puts the pull-in hand up to 47 mm into the helmet);
   - `J3 = E + slerpUnit(-F, u, k, Rt) · l3`.
   - `k = 0` is `FK(k_flag_carry)`, and `k = 1` with `σ1 = ω1 = 0` is `flagReachJoints`.
8. **`armPose`**:
   - approach `w >= 1/2`: `flagLeanJoints(R, G, lengths, Q, flagLean(R, G, Q, flagLeanHead(state, torso), ρ), 2w - 1)`;
   - `w < 1/2` is unchanged;
   - pull-in: the same toward `G0` with share `1 - s`.
   - The lean is solved once per frame toward the grip and only scaled by the share. So the pull-in never re-aims from a moving elbow, which caused the 790 mm jumps of probes 1 and 2.

## Probe results

All four probes ran at BASE `b5b8576`, with `-c opt` and no prober fixes that could move a number. The outputs are in `generated/probe/flag-lean-{1,2,3,4}/`.

Sanity, every round:
- `armPose` today and the cap-0 rule agree within 1.5e-12 mm (approach and pull-in);
- `k = 0` equals `FK(k_flag_carry)` to 0 mm;
- the head model matches the drawn helmet's vertices within 4e-13 mm;
- the carry's head+jaw margin at pitch 0 is -8.4 / 3.6 / 91.4 mm (light / medium / heavy), as probe small-6-3 measured.

Grid: pitches -80/-45/-20/0/+20/+45 with `bodyMotionTarget`; 24 bearings; `dz` in {-1500, 0, +1500}; approach `d` = 1501..3001 mm in 100 mm steps; pull-ins from 300, 750 and 1500 mm every 10 ms.

- Probe 1: lean caps 45/60/75 from the root, helmet limit only.
  - Pull-in jumps of about 790 mm per 10 ms.
  - Yoke+chest down to -32 mm at cap 45 (today -5).
  - Heavy bearing-sweep jumps of 84 to 386 mm.
- Probe 2: added the fit and the outward-only rule. The middle-joint pivot gives only 104-163 mm of gain. A numeric oracle stops the lean at the first real contact. It shows that light and medium can tilt 60 degrees sideways or back but stop the forward swing at about 0.5 degrees (yoke and neck), while the heavy swings forward up to about 59 degrees on its right.
- Probe 3: the scaled lean with the hand aimed from the leaned elbow. The approach passes at cap 45. The pull-in hand reaches into the helmet: light 8.5 mm below its floor, medium 46.8, heavy 31.3.
- Probe 4 (`generated/probe/flag-lean-4/`, the shipped rule `T45`).
  - Decision rule, fixed before the run: the largest cap in {45, 60} with, on every suit:
    - (h1) head+jaw >= min(10, carry) - 0.5 at every pitch;
    - (h2) neck, yoke+chest, pack and other >= min(10, cap 0's) - 0.5;
    - (h3) every 0.25-degree bearing-sweep step <= 15 mm;
    - (h4) pull-in step <= 60 mm per 10 ms.
  - T60 fails h1 on the heavy (8.9 mm at pitch 0). **T45 passes**:

| suit | head+jaw reach / pull (worst over pitches, minus floor) | neck | yoke+chest | other | sweep max (mm / 0.25°) | pull step (mm / 10 ms) | mean hand-to-grip gain at d = 1501, pitch 0 |
|---|---|---|---|---|---|---|---|
| light | 0.0 / 0.0 (equal to the carry) | 40.0 | -5.0 (= carry) | 90.2 | 7.0 | 40.0 | 201.3 mm |
| medium | 0.0 / 0.0 | 55.0 | -5.0 (= carry) | 122.8 | 6.9 | 40.0 | 214.0 mm |
| heavy | +2.7 / +2.2 (>= 12.2 mm absolute) | 84.6 | -1.8 (= carry) | 24.8 | 7.0 | 48.8 | 216.5 mm |

T45 lean at pitch 0, `d = 1501`. Each entry is `σ / ω` in degrees, then `|hand - grip|` in mm, with today's distance in brackets. Bearings: positive is left, negative is right.

| suit | 0 | ±60 | ±90 | ±135 | 180 |
|---|---|---|---|---|---|
| light | 0/0, 1256 (1256) | 39.5/0, 983 (1181) | 44.9/0, 839 (1108) | 37.1/-27.6, 736 (1005) | 0/-45, 693 (961) |
| heavy, right (`-`) | 0/44.5, 1059 (1358) | 37.4/27.1, 782 (1088) | 44.8/4.8, 646 (952) | 34.0/-31.5, 597 (904) | 0/-44.2, 736 (1032) |
| heavy, left (`+`) | (same) | 0/21.0, 1365 (1437) | 0/3.5, 1383 (1385) | 0/-24.1, 1139 (1231) | (same) |

## Design

- Module `src/unbound/animation`, target `:pose` only. No BUILD change: `:pose` already depends on `//unbound/modelling:suit` (`bodyLandmarks`, `suitGeometry`), `:skeleton_frame` (`restPointOn`) and `:arm_chain` (`slerpUnit`). No new dependency edge.
- `arm_reach.hpp`:
  - adds two constants, three plain structs and five `detail` functions (sketch below);
  - updates the file comment to "armPose poses both flag reaches through flagLeanJoints";
  - leaves existing signatures unchanged.
- `arm_reach.cpp`: the bodies, exactly the math above.
  - `flagLeanJoints` takes the hand direction from `flagReachJoints` (`unit(j[3] - j[2])`).
  - `flagLeanHead` reads `suitGeometry(state.spawn.suit_type)`.
- `arm_pose.cpp`, at the two sites (`:161-176` and `:183-195`):
  - compute `detail::flagLeanHead(state, torso)` and `ρ` (as a `double`: the sign of `geometry.arm.root.right.numerical_value_in(mm)`);
  - call `flagLeanJoints` per the math, step 8;
  - leave the `w < 1/2` branch and the no-pull-in branch unchanged.
- `arm_pose.hpp`, `armPose` Doxygen:
  - rewrite both flag bullets (`:203-210`, `:215-219`) to the `flagLeanJoints` forms;
  - in the "Flag reach" clause, delete "Segments 1 and 2 are the carry's from the reach weight 1/2 on." and add the other-parts sentence (sketch below).
- `tools/scene_viewer/scenes/rig_f_flag_reach.sh`:
  - add a fourth command: `--out "$out/side" --suit medium --flag-ahead 1600 --do look:60,0@0 --camera side --size 1280x720 --at 50`;
  - extend the header comment by one sentence: "With the flag 60 degrees to the side the upper arm leans out beside the head toward it."
  - 50 ms is a multiple of 10. At 1600 mm, `w = (4500 - 1600) / 3000 = 0.967`, so the share is 0.93.
- Numbers:
  - `k_flag_reach_lean_cap_deg = 45.0`: probe 4, the largest tried cap meeting h1-h4;
  - `k_flag_reach_head_margin_mm = 10 mm`: developer decision;
  - `1e-9` (fit factor and degeneracy thresholds): engineering, as in `slerpUnit`.

### Public API sketch

```cpp
// arm_reach.hpp

/// \brief How far the utility arm's segments 1 and 2 lean from the chest's up toward a flag's
///   bearing at full reach, in degrees, before the head limits the lean (`detail::flagLean`).
///   Engineering, picked by a throwaway probe: the largest tried cap (45, 60) that keeps every
///   approach and pull-in pose of every suit within `armPose`'s flag clearance clause.
inline constexpr double k_flag_reach_lean_cap_deg = 45.0;

/// \brief The gap the flag lean keeps between the utility arm's surface and the drawn helmet
///   (`detail::flagLeanHead`). Developer decision.
inline constexpr MilliMeterF64 k_flag_reach_head_margin_mm = 10.0 * mm;

namespace detail {

/// \brief An ellipsoid in world space: `centre`, orthonormal `axes`, semi-axes in mm along them.
struct LeanEllipsoid {
    Vec3<Length> centre;
    std::array<Vec3<double>, 3> axes;
    std::array<double, 3> semi_axes_mm;
};

/// \brief The drawn helmet of `state`'s suit on the head bone of `torso`, grown by the utility
///   arm's segment radius plus `k_flag_reach_head_margin_mm`: centre `restPointOn(suit, torso,
///   Bone::k_head, bodyLandmarks(p).head_center)`, axes the posed head bone's `(right, forward,
///   up)`, semi-axes `helmet_half.{right, forward, up} + p.inflation + segment_radius + margin`
///   (mm), `p = suitGeometry(suit).body_proportions`. Grown by 0 instead, it is exactly the drawn
///   `k_head` part of `bodyPartPosesOn(state, torso, BodyLayer::k_drawn)`. Pure.
/// \pre `torso` a pose of `state`'s suit.
[[nodiscard]] LeanEllipsoid flagLeanHead(PlayerState const& state, SkeletonPose const& torso);

/// \brief A closed arc of sweep angles, radians, `lo <= hi`, both in [-pi/2, pi/2].
struct LeanArc {
    double lo;
    double hi;
};

/// \brief The sweep angles `x` in (-pi/2, pi/2) for which the ray from `from` along
///   `cos x * v + sin x * w` meets `e` (closed form). `nullopt` when no such `x` exists. Pure.
/// \pre `v`, `w` unit and orthogonal; `e`'s axes orthonormal, semi-axes positive.
/// \detail With `p0_i = dot(from - e.centre, axes_i) / s_i`, `qv_i = dot(v, axes_i) / s_i`, `qw_i =
///   dot(w, axes_i) / s_i` (`s = semi_axes_mm`, lengths in mm), `A = p0·qv`, `B = p0·qw`, `P =
///   |qv|²`, `Q = qv·qw`, `S = |qw|²`, `γ = |p0|² - 1`:
///   - `γ <= 0` (`from` inside or on `e`): `{-pi/2, pi/2}`;
///   - else `x` is blocked iff `τ = tan x` has `(B² - γS) τ² + 2 (AB - γQ) τ + (A² - γP) > 0`
///     (the line meets `e`) and `A + Bτ < 0` (ahead of `from`). The blocked `τ` form one interval;
///     the result is `{atan(lower end), atan(upper end)}`, an unbounded end giving `∓pi/2`.
///   So for every `x` strictly inside the result the ray meets `e`, and for every `x` outside it
///   the ray misses `e`, up to rounding at the ends.
[[nodiscard]] std::optional<LeanArc> flagLeanBlockedArc(LeanEllipsoid const& e,
                                                        Vec3<Length> const& from,
                                                        Vec3<double> const& v,
                                                        Vec3<double> const& w);

/// \brief How far a lean from 0 toward `want` gets before the blocked `arc` stops it: `want` when
///   `arc` is `nullopt`, `arc->hi <= 0` or `arc->lo >= want`; otherwise `max(0, arc->lo)`. Pure.
/// \pre `want >= 0`.
[[nodiscard]] double flagLeanLimit(double want, std::optional<LeanArc> const& arc);

/// \brief The full flag lean of segments 1 and 2: the side `side` (+1 toward `chest.right`, -1
///   away), the side tilt `sigma` and the forward swing `omega` (radians, `sigma >= 0`).
struct FlagLean {
    double side;
    double sigma;
    double omega;
};

/// \brief The full lean of the utility arm rooted at `root` toward the flag grip `grip`, limited
///   by `head` (`flagLeanHead`). `root_side` is the sign of the arm root's `right` offset (0 for a
///   root on the body's midline). Pure.
/// \pre `chest` orthonormal; `root_side` in {-1, 0, +1}; `head` as `flagLeanHead` returns it.
/// \detail `U, F, Rt` = `chest.up, forward, right`; `α = k_flag_reach_lean_cap_deg` (radians);
///   `v = grip - root`, `f = dot(v, F)`, `r = dot(v, Rt)` (mm), `ℓ = hypot(f, r)`.
///   - Fit: with `p0`, `q` as in `flagLeanBlockedArc` for `from = root`, `v = U`, `g = |p0|² -
///     (p0·q)² / |q|²`; when `g < 1` every semi-axis of `head` is scaled by `sqrt(max(g, 0)) (1 -
///     1e-9)`, so the upright line from `root` is outside the fitted `H`.
///   - Want: `ℓ <= 1e-9`: `σ* = ω* = 0`, `side = +1`. Otherwise `cψ = f / ℓ`; `root_side == 0`:
///     `side = r >= 0 ? +1 : -1`, `sψ = |r| / ℓ`; `root_side == ±1`: `side = root_side`, `sψ =
///     max(0, side · r) / ℓ` (a grip across the head gives no side tilt). `σ* = atan2(sin α sψ,
///     cos α)`, `ω* = asin(sin α cψ)`.
///   - `sigma = flagLeanLimit(σ*, flagLeanBlockedArc(H, root, U, side Rt))`; with `V = U cos sigma
///     + side Rt sin sigma`: `omega = ω*` when `ω* < 0`; `0` when `root_side == 0` (a root on the
///     yoke does not swing forward); otherwise `flagLeanLimit(ω*, flagLeanBlockedArc(H, root, V,
///     F))`.
///   So `sigma <= α`, `|omega| <= α`; `omega > 0` only for `root_side != 0`; the lean is
///   continuous in `grip` (bearing) across the chest's mid-plane, where `σ* = 0`.
[[nodiscard]] FlagLean flagLean(Vec3<Length> const& root, Vec3<Length> const& grip,
                                BoneFrame const& chest, LeanEllipsoid const& head,
                                double root_side);

/// \brief The utility arm at share `share` of the flag lean `lean` toward `grip`: segments 1 and 2
///   along `d = (U cos(share σ) + side Rt sin(share σ)) cos(share ω) + F sin(share ω)` from
///   `root` (`joint[1] = root + d l1`, `joint[2] = joint[1] + d l2`), the hand `joint[3] =
///   joint[2] + slerpUnit(-F, u, share, Rt) l3` with `u = unit(j[3] - j[2])` of
///   `flagReachJoints(root, grip, lengths, chest)` (the hand direction from the upright elbow).
///   `armPose` poses both flag reaches through it. Pure.
/// \pre `chest` orthonormal; `lengths` positive; `share` in [0, 1].
/// \detail `share == 0` is `FK(k_flag_carry)` (`armForward(root, chest,
///   armKeyframeDirections(k_flag_carry, suit, 1), lengths, 3)`) within 1e-9 mm; `share == 1`
///   with `lean.sigma == lean.omega == 0` is `flagReachJoints(root, grip, lengths, chest)` within
///   1e-9 mm. Segment lengths are exact (relative 1e-9) at every share; the joints are continuous
///   in `share`.
[[nodiscard]] std::array<Vec3<Length>, 4> flagLeanJoints(Vec3<Length> const& root,
                                                         Vec3<Length> const& grip,
                                                         std::array<Length, 3> const& lengths,
                                                         BoneFrame const& chest,
                                                         FlagLean const& lean, double share);

}  // namespace detail
```

`armPose` Doxygen, the two flag bullets become (with `ρ` the sign of `suitGeometry(suit).arm.root.right`, `Hd = detail::flagLeanHead(state, torsoSkeletonPose(state, aim.frame, motion))`, and `Lean(G, k) = detail::flagLeanJoints(R, G, lengths, Q, detail::flagLean(R, G, Q, Hd, ρ), k)`):
- `k_flag` pull-in: `Lean(G0, 1 - s)`;
- approach: `blend(I, FK(k_flag_carry), 2w)` for `w < 1/2`, `Lean(G, 2w - 1)` from `w = 1/2` on (exactly `FK(k_flag_carry)` at `w == 1/2`).

The "Flag reach" clause keeps its head-and-jaw sentence and grid, drops the "Segments 1 and 2 are the carry's" sentence, and adds:

```text
///   On the same grid, for each group of the other drawn parts except the human arm (upper arm,
///   elbow joint, forearm, hand): the neck; the yoke and chest; the backpack; every remaining part
///   -- the smallest clearance of any segment-axis point, segment radius subtracted, is at least
///   min(10 mm, the same for FK(k_flag_carry) at that aim and motion).
```

### Blast radius

- `arm_reach.hpp` and `arm_pose.hpp` (`//src/unbound/animation:pose`): 46 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:pose)' | wc -l` on f4934c9).
  - The header edit adds declarations only; no existing signature changes.
  - `arm_pose.hpp` changes Doxygen only.
  - It is a leaf-ward module (render and tools include it), not a tree-wide header.
- Files:
  - `arm_reach.hpp`, `arm_reach.cpp`, `arm_pose.cpp`, `arm_pose.hpp`;
  - `arm_pose_test.cc` (adapt pins);
  - `rig_f_flag_reach.sh`.
- That is 6 files in one module plus one script, about 50-70 coder turns.

### Derived data

- None of the following reads the flag reach, so none is invalidated:
  - hold tables, `arm_layout` (passes no flags), baked maps, the kernel hash, the snapshot, the wire format;
  - `model_shot`, which poses a carried flag without a grab stamp, i.e. the carry.
- Relation margins this change moves (probe 4, worst over the grid):

| margin | light | medium | heavy |
|---|---|---|---|
| head+jaw | equal to the carry | equal to the carry | from 26.5 down to 12.2 mm |
| neck | 40.0 (unchanged) | 55.0 (unchanged) | 124.6 → 84.6 |
| other (shoulders) | 125.2 → 90.2 | 172.0 → 122.8 | 30.5 → 24.8 |

- Yoke+chest and pack are unchanged.
- `PLAYTEST.md` `P-ARM-50` describes the upright reach. The orchestrator amends it from "Playtest steps".

## Acceptance criteria

1. `arm_reach.hpp` declares the sketch's two constants, `LeanEllipsoid`, `LeanArc`, `FlagLean`, `flagLeanHead`, `flagLeanBlockedArc`, `flagLeanLimit`, `flagLean` and `flagLeanJoints`.
   - Their Doxygen is the sketch's, and `k_flag_reach_lean_cap_deg` names the probe as its source without a plan name.
   - `arm_reach.cpp` implements "The math" steps 1-7.
2. `armPose` calls `flagLeanJoints` at both flag sites as in step 8.
   - The `w < 1/2` approach, the no-pull-in carry and every non-flag phase are unchanged.
   - `arm_pose.hpp`'s bullets and clause read as in the sketch.
3. `arm_pose_flag_clearance_test.cc` passes unchanged: the head clause, the approach and pull-in continuity, and the smoke.
4. `arm_pose_test.cc`'s flag tests listed in "Current state" are adapted to the lean (helper `reachPose` → `flagLeanJoints(.., 1)`; "segments 1 and 2 are the carry's" assertions removed or restricted to light/medium flags straight ahead, where `sigma = omega = 0`) and listed in the coder's hand-off under "Tests I rewrote or deleted".
5. `rig_f_flag_reach.sh` has the `side` command with `--at 50` and the extended comment.
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

The tester works from `arm_reach.hpp` and `arm_pose.hpp`.

`detail::flagLeanHead(state, torso)`, every suit, `torso` from `torsoSkeletonPose` at pitches -80 and +45:
- the axes are the head bone's;
- each semi-axis minus `segment_radius + k_flag_reach_head_margin_mm` gives an ellipsoid whose six vertices lie on the drawn `k_head` part (`posedBodyPartOutsideMm` within 1e-6 mm).

`detail::flagLeanBlockedArc(e, from, v, w)`. Use a unit sphere-like ellipsoid with semi-axes (100, 150, 200) mm and a generic orientation.
- Classes:
  - `from` inside the ellipsoid: the full arc `{-pi/2, pi/2}`;
  - the ellipsoid behind `from` (every `cos x v + sin x w` points away): `nullopt`;
  - the ellipsoid straight along `v`: an arc containing 0;
  - the ellipsoid along `w` only: an arc with `lo > 0`;
  - a plane that misses the ellipsoid: `nullopt`.
- Oracle: for 2000 angles `x` evenly in (-pi/2, pi/2) not within 1e-6 rad of an end, "x inside the arc" equals "the ray meets the ellipsoid" as an independent ray/ellipsoid quadratic computes it.

`detail::flagLeanLimit(want, arc)`:
- `nullopt` → `want`;
- `hi <= 0` → `want`;
- `lo >= want` → `want`;
- `0 < lo < want` → `lo`;
- `lo <= 0 < hi`, `want > 0` → 0;
- `want = 0` → 0 for every arc.

`detail::flagLean(root, grip, chest, head, root_side)`. Use `armPose`'s inputs: the root `restPointOn(.., arm.root)`, the chest and the head of the posed torso, `bodyMotionTarget` at pitch 0 and +45.
- Light and medium (`root_side` 0):
  - a grip straight ahead → `sigma == 0`, `omega == 0`;
  - straight behind → `sigma == 0`, `omega == -α` (1e-9);
  - at ±90 degrees → `side` = the grip's side, `omega == 0`, `0 < sigma <= α`;
  - every grip has `omega <= 0`;
  - mirror symmetry: a grip and its mirror across the chest's mid-plane give the same `sigma`, `omega` and opposite `side`.
- Heavy (`root_side` +1):
  - every grip has `side == +1`;
  - a grip on the left gives `sigma == 0`;
  - a grip straight ahead gives `omega > 0`.
- All suits:
  - `sigma` in [0, α], `|omega| <= α` (1e-12);
  - a grip at `root` (`ℓ = 0`) gives all zeros and `side +1`;
  - bearing continuity: a 360-degree bearing sweep at 0.25-degree steps of a grip 1500 mm out has no step in `sigma` or `omega` above 2 degrees.
- Not tested: the values 45 and 10 beyond the stated bounds, or exact angles.

`detail::flagLeanJoints(root, grip, lengths, chest, lean, share)`:
- `share = 0` → `FK(k_flag_carry)` (1e-9 mm);
- `share = 1` with a zero lean → `flagReachJoints` (1e-9 mm);
- every share → segment lengths exact (relative 1e-9), `joint[0] == root`, segments 1 and 2 parallel;
- `share = 1` → the segment-1 direction equals the documented `d` of `lean` (1e-9);
- continuity → steps of `share` at 1e-3 against 1e-2: the largest joint step ratio is at most 1/5.

`armPose`, the flag sites (existing helpers in `arm_pose_test.cc` and `arm_pose_flag_clearance_test.cc`):
- Approach weight classes:
  - `w == 0` → `I` exactly;
  - `w == 1/2` (3000 mm) → `FK(k_flag_carry)` exactly;
  - `w = 3/4` (2250 mm) → `flagLeanJoints(.., 1/2)` toward that grip;
  - `w == 1` → share 1.
  - These follow from `w = (4500 - d) / 3000`.
- Pull-in:
  - at and before the grab → share 1 toward `grabbed_from`'s grip;
  - at `s = 1/2` → share 1/2;
  - at `k_flag_pull_in_ns - 1 ns` → within 0.01 mm of the carry;
  - from `k_flag_pull_in_ns` on → the carry exactly.
- The extended clearance clause (the other-parts sentence) over the existing grid of `arm_pose_flag_clearance_test.cc`, all three suits.
- Reach gain (relation, the feature's purpose), at pitch 0 and `d = 1501`, comparing the hand's distance to the grip with `flagReachJoints`'s:
  - light and medium: strictly smaller for every bearing with `|sin ψ| >= 0.5` and for a flag straight behind, equal straight ahead;
  - heavy: strictly smaller for every bearing on its right (`r > 0`) and straight ahead.
- Smoke: through `armPose` as `render/entity_effects.cpp` calls it.
  - A medium with grenades, level aim, `bodyMotionTarget`.
  - It walks toward an enemy flag 60 degrees left of ahead, from 4400 to 1501 mm in 100 mm steps; then the flag is grabbed and pulled in over 0..300 ms in 10 ms frames.
  - Every frame meets both clearance sentences.
  - At 1501 mm the arm's segment 1 points left of the chest's mid-plane.
  - The last approach frame and the first pull-in frame differ by less than the largest approach step.
  - The 300 ms frame is the carry.
- Must not be tested: the cap 45, the margin 10, any probe angle or margin size beyond the stated relations, or which helper a site calls.

## Playtest steps (the orchestrator takes `P-ARM-51` when the plan lands)

- `P-ARM-51` Flag reach leans beside the head.
  - Setup: light, medium and heavy with a grenade arm on a CTF map, an enemy flag at home.
  - Walk at it with the flag straight ahead, then 60 degrees left, then 60 degrees right, then from behind it (turn your back while walking backward). Look level, then 45 down.
  - Correct:
    - flag ahead: as today (the arm upright behind the head, the hand over the helmet toward the flag);
    - flag to the side: from about 3 m the upper arm tilts out beside the head toward it, up to about 45 degrees, and the hand reaches past the shoulder;
    - flag behind: the arm tips back;
    - heavy, flag ahead or to its right: the arm swings forward on its right of the head; flag to its left: the arm stays upright and the hand points across over the helmet;
    - on the grab the arm folds back into the upright carry over 300 ms with no pop.
  - Wrong: the arm passes through the helmet, neck or shoulders; the arm flips sides when the flag crosses straight ahead; a pop at the grab.
  - Over-corrected: the arm lies flat sideways or points forward through the face.
  - Third person: `bazel build //tools/scene_viewer && tools/scene_viewer/scenes/rig_f_flag_reach.sh`; in `side` the upper arm leans out beside the head.
- The orchestrator appends to `P-ARM-50`: "for a flag to the side or behind, see P-ARM-51".

## Sequencing

1. `arm_reach.hpp`: the constants, structs and five declarations with their Doxygen. `arm_reach.cpp`: their bodies (math steps 1-7). Nothing calls them yet, so the tree stays green. Run `bazel test //src/unbound/animation:arm_reach_test`. Commit `animation: the flag lean beside the head (closed form against the helmet)`.
2. `arm_pose.cpp`: both flag sites through `flagLeanJoints`. `arm_pose.hpp`: the bullets and the clause. Adapt the `arm_pose_test.cc` tests listed in "Current state" to the lean, keeping their intent. Run `//src/unbound/animation:arm_pose_test` and `:arm_pose_flag_clearance_test`, then `tools/run_tests.sh`. Commit `animation: the flag reach leans toward the flag`.
3. `rig_f_flag_reach.sh`: the `side` command and comment. Run acceptance criterion 6's commands. Commit `tools: flag reach scene shows the side lean`.

Each step leaves the tree green. The files are disjoint from `PLAN-carve-normals`, `PLAN-finite-heights`, `PLAN-rabbit-hole-v2`, `PLAN-stress-host-profile` and `PLAN-view-through-geometry`, so it can run in parallel with them.

## Out of scope / follow-ups

- The carry pose's helmet graze (ISSUE 26-11-09-03). The fitted helmet keeps the lean no deeper than the carry, but the carry itself still grazes.
- The heavy's left side: the arm stays upright and the hand points across the head (the forward swing alone still gains 261 mm at 15 degrees left, falling to 72 mm at 60 and 2 mm at 90). A lean across needs the large arm as an obstacle and is not done here.
- Forward swing on the light and medium: blocked by the yoke and neck at the root. A lifted root or a two-joint lean would need its own plan (probe 2's middle-joint pivot reached half as far).
- Clearance at the zero motion and at the clearance test's exact `d` values was not probed (the probes used `bodyMotionTarget` and 100 mm steps). The existing clearance test covers them, and a failure there goes back to the planner.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; `w` classes recomputed from `w = (4500 - d) / 3000` (2250 → 3/4, 1600 → 0.967).
- [x] "Current state" cited from code read on f4934c9 (line numbers above).
- [x] Geometric premise carries probe results with passed sanity lines (`generated/probe/flag-lean-1..4/`, BASE b5b8576).
- [x] `P-ARM-51` free (last `P-ARM-50`); ISSUE 26-11-09-03 exists; shot time 50 ms; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants: presentation only, the sim is untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
