# PLAN-flag-reach-around: the utility arm reaches around the helmet for the flag

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session, quoted under Goal)
Concept sources: guidance/unbound - armors - public summary.csv row "main arm": "... by default a multifunctional 'hand' that can toss grendes/grab the flag ..."; guidance/unbound - weapons - public summary.csv row "general": "... flag grabbing/retrieval is done with arm, i.e. without arm, no grabbing ...". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer's request: "currently, the lower two segments stay upright (together), this means the arm is seldomly visible from ego perspective ... if the player stands close to a flag and rotates their view, the arm shall always trail the flag, moving up and around the helmet ... For other directions where the helmet is not in the way, heading straight for the flag should still be the trivial best solution (back hemisphere) ... the forward/downward quarter sphere [uses] the upper solution ... In addition, start reaching for the flag 2m earlier than today."

So the reach becomes a three-segment chain:
- Segment 1 tilts out beside the helmet, on the side the flag is on.
- Segments 2 and 3 turn toward the flag until they touch the helmet.
- Where the helmet is not in the way, segment 1 heads straight for the flag.

The player then sees the claw reach past the helmet toward a flag a little off the view centre. The reach starts 5 m outside the grab radius instead of 3 m.

## Scope

- In:
  - A new reach chain `detail::flagReachChain` replaces `flagLean`/`flagLeanJoints`/`flagReachJoints` in `armPose`'s approach and pull-in.
  - `k_flag_reach_lead_mm` goes from 3000 to 5000 mm.
  - `armPose`'s flag clauses are rewritten to the measured contract, including a first-person visibility promise.
  - The removed functions and constants are deleted, along with the tests of them.
  - The flag-reach scene script gets two first-person side shots.
  - Close issues 26-11-08-03 and 26-11-08-04.
- Out:
  - The carry pose itself (ISSUE 26-11-09-03 stays).
  - The heavy's large arm as an obstacle (ISSUE 26-11-14-06 stays open).
  - The arm root's position on the yoke.
  - The pull-in grip path `flagPullInGrip`.
  - The arm follow (`arm_follow.hpp`; its authored rate reads the lead symbolically and is not edited).
  - 2D.
  - Any reach that tracks the drawn view rather than the chest.

## Current state

- `src/unbound/animation/arm_reach.hpp/.cpp` (target `//src/unbound/animation:pose`, together with `arm_pose.hpp/.cpp`, `flag_grip.hpp`, `flag_pose.hpp`, `grapple_pose.hpp`) holds:
  - `k_flag_reach_lead_mm = 3000 mm`.
  - `k_flag_reach_hand_floor_deg = 15`.
  - `k_flag_reach_lean_cap_deg = 45`.
  - `k_flag_reach_head_margin_mm = 10 mm`.
  - `detail::armReachJoints` (used by the throw release, unchanged).
  - `detail::flagReachJoints`: segments 1 and 2 upright, the hand toward the grip with a 15° floor ahead.
  - `LeanEllipsoid` and `detail::flagLeanHead`: the drawn helmet grown by `inflation + segment_radius + 10 mm`.
  - `LeanArc`, `detail::flagLeanBlockedArc` and `detail::flagLeanLimit`.
  - `FlagLean` and `detail::flagLean`: side tilt σ and forward swing ω, with ω = 0 for a root on the midline.
  - `detail::flagLeanJoints`, `flagPullInShare`, `standingFlagGrip`, `flagReach`, `carriedFlag` and `flagPullInGrip`.
  - The fit that shrinks the head so the upright line from the root clears it is the anonymous `flagLeanFitted` in `arm_reach.cpp`.
- Why the arm is invisible today:
  - The light's and medium's root is on the midline (`arm.root.right == 0`, forward −140 and −175 mm, `unbound/modelling/suit/suit_geometry.hpp`). The fitted helmet touches the upright line from the root.
  - So `flagLean` returns σ = 0 (the lateral sweep is blocked at 0) and ω = 0. Segments 1 and 2 stay upright and the hand points over the helmet: never in the first-person frame (probe round 1, OLD rows below).
  - The heavy's root is at right 230 mm.
- `armPose` (`src/unbound/animation/arm_pose.cpp`, the `lean_pose` lambda) poses the approach and the pull-in:
  - Approach, reach weight `w`: `blend(I, FK(k_flag_carry), 2w)` for `w < 1/2`, `Lean(G, 2w − 1)` from 1/2 on.
  - Pull-in: `Lean(G0, 1 − s)`.
  - The weight is `w = clamp((grab + lead − d) / lead, 0, 1)` (`detail::flagReach`), with the grab radius `k_flag_grab_radius_mm = 1500` (`unbound/game/flag.hpp`).
- Segment lengths are 200, 200 and 400 mm with radius 35 (`suit_geometry.hpp`). The flag grip is 1900 mm above the flag base (pole 3000 − patch 1000 − 100, `flag_grip.hpp`).
- `armPose`'s Doxygen "Flag reach" clause promises, on the grid, head and jaw no deeper than the carry, and each other group at least min(10 mm, the carry's).
- `arm_follow.hpp` `armAuthoredRate` uses `2 pi v / k_flag_reach_lead_mm`. It is unchanged, so its value drops to 3/5 of today's.
- Issues:
  - 26-11-08-03: broken wraps in `arm_reach.hpp` briefs; closed here.
  - 26-11-08-04: `armPose`'s reach-weight paragraph says `FK(k_idle)` instead of `I` and repeats `flagReach`'s rule; closed here.
  - 26-11-14-06 (heavy left side; its `\todo` sits on `flagReachJoints`): stays open, and the link moves to `flagReachChain`.
  - 26-11-09-03 (the carry inside the helmet): unchanged.
- PLAYTEST: P-ARM-11, P-ARM-20, P-ARM-50 and P-ARM-51 describe today's reach (3 m, upright arm, lean beside the head). P-ARM-61 is the next free ID.

## Design

All in `//src/unbound/animation:pose` (`arm_reach.hpp/.cpp`, `arm_pose.hpp/.cpp`), plus the scene script `tools/scene_viewer/scenes/rig_f_flag_reach.sh`. There are no new targets, deps or dependency edges, and nothing changes in the sim, wire or config.

### The chain (the probe's function, which the implementation copies)

Notation:
- `U, F, Rt` = `chest.up, forward, right`.
- `R` = the root, `G` = the grip.
- `b(φ) = F cos φ + Rt sin φ`: azimuth φ measured from forward toward right.
- `rot(v, w, x) = v cos x + w sin x`.

Steps:
1. `H = flagLeanFitted(head, R, U)`: today's fit, made public. The upright line from the root lies just outside `H`.
2. With `g = G − R`, `f = g·F`, `r = g·Rt` and `z = g·U` (mm), and `ℓ = hypot(f, r)`: `ψ = ℓ > 1e-9 ? atan2(r, f) : 0`, and the elevation is `e = max(0, atan2(z, ℓ))`.
3. `band = flagLeanBand(H, R, chest)`. This gives the helmet's azimuth `centre` and the two tangent azimuths `lo ≤ centre ≤ hi` of its shadow along `U`: the vertical planes through `R` that touch `H`.
4. `rel = remainder(ψ − centre, 2π)`.
   - If `lo − centre < rel < hi − centre` (the helmet is in the way): `φ = rel ≥ 0 ? hi : lo` and `fade = min(1, |rel| / k_flag_reach_fade)`.
   - Otherwise `φ = ψ` and `fade = 1`.
5. `τ = share · fade · min(k_flag_reach_tilt_cap, π/2 − e)`. `a1 = rot(U, b(φ), τ)` and `j1 = R + a1 l1`.
6. `t2 = level(unit(G − j1))`, where `level(t)` is `t` when `t·U ≥ 0` and otherwise `unit(t − U (t·U))`. `a2 = flagReachSweep(H, j1, a1, t2, share)` and `j2 = j1 + a2 l2`.
7. `t3 = level(unit(G − j2))` and `a3* = flagReachSweep(H, j2, a2, t3, 1)`. Then `a3 = unit(−F (1 − share) + a3* share + U · 2 share (1 − share))`, so the hand lifts through up between the carry's straight-back hand and the reach. `j3 = j2 + a3 l3`.

What this does per class:
- Flag behind or beside, helmet not in the way: segment 1 tilts toward the flag's azimuth by up to 45° and segments 2 and 3 point at the grip. That is "straight for the flag", with the bend at joint 1 that the cap leaves.
- Light and medium, flag in front: the band is the whole front half, `lo ≈ centre − 90°` and `hi ≈ centre + 90°`. Segment 1 tilts straight out on the flag's side, and segments 2 and 3 come forward past the helmet's side.
- Within ±10° of the helmet's azimuth, the tilt fades to 0 and the arm goes over the top. That is the developer's choice; dead ahead the arm is out of view on light and medium.
- Heavy: the band is about [−103°, −13°]. Flags ahead and to the right are reached straight. Flags across the helmet on the left get the route past the helmet's right side, with segments 2 and 3 coming across the front.
- No segment ever points below the chest's horizontal; a low flag gets a level reach toward its bearing.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_flag_reach_lead_mm` | 5000 mm | developer: "2 m earlier" than 3000 |
| `k_flag_reach_tilt_cap_deg` (new) | 45 | probe rounds 1 and 4: caps 60/75/90 put the arm into the thigh, pelvis or orbs group (`rest`) on every suit; cap 30 loses visibility |
| `k_flag_reach_fade_deg` (new) | 10 | developer decision (dead-ahead fade) |
| `k_flag_reach_head_margin_mm` | 10 mm | unchanged |
| removed | `k_flag_reach_hand_floor_deg`, `k_flag_reach_lean_cap_deg` | replaced by the chain |

`k_flag_pull_in_ns`, `k_flag_swing_*` and the carry keyframe are unchanged.

### Probe results

Probes `generated/probe/flag-reach-around-{1..5}/`, all at BASE `5da7d67c0ef0929926e20f98aaea89a7a9102a30`, all sanity lines passed, no fixes. The sanity lines:
- The carry's head margin on the light at pitch 0 is −8.42 mm, the issue 26-11-09-03 value.
- Production full reach equals `flagLeanJoints(1)` (0 mm).
- The chain at share 0 equals the carry (0 mm).

**Round 1:** a hand slerp `slerpUnit(−F, a3*, share, Rt)` swings the hand down through the chest at mid-share. **Round 2:** the lifted blend above fixes it. **Round 3:** every remaining yoke violation is segment 1, 60–75 mm from the root, tilting along the yoke. **Round 4:** pushing the tilt back (band margin 20/35/50°) trades that graze for visibility. The developer chose the maximum visibility: no margin, the graze accepted.

Round 5 checked the final chain on the contract grid (7200 poses per suit). The rows below are deficits against each threshold, so a negative worst value means clear:

| suit | head < min(0,carry) − 0.5 | neck < min(0,carry) | min neck margin | yoke+chest < min(10,carry) | backpack, rest < min(10,carry) |
|---|---|---|---|---|---|
| light | 0 (worst −0.29) | 0 | 0.84 mm | 4116, worst 32.70 mm | 0, 0 |
| medium | 0 (worst −0.43) | 0 | 1.96 mm | 2516, worst 33.62 mm | 0, 0 |
| heavy | 0 (worst −3.91) | 0 | 8.80 mm | 0 | 0, 0 |

Visibility: whether the hand is inside the 90° × 16:9 first-person frame from `eyePoint`. Level aim, flag at 1501 mm, dz 0, bearing positive = left. The marked bearings have the hand in frame:

| suit | today (production) | new chain |
|---|---|---|
| light | none | ±5 … ±25 (±10: 17 % of the arm's axis samples, ±20: 8 %) |
| medium | none | ±10 … ±20 (±10: 12 %, ±20: 5 %) |
| heavy | −15, 0 | −25 … +45 |

At 3000 mm (share 0.4) none is in frame.

Continuity:
- In distance (4000 → 1501 mm, 1 mm vs 10 mm steps, bearings 0/±90/180): ratio 0.100–0.113 on every suit.
- In the pull-in share (1/300 vs 1/30): ratio 0.100–0.103.
- In bearing:
  - Light and medium: no 0.1° step above 5.6 mm at d ∈ {1501, 2250, 3000, 3750}.
  - Heavy, at full reach (d 1501): steps of 85.14 mm at bearing 5.5° left and 105.32 mm at 110.4° left. A sweep stops on the helmet in a plane that just touches it. At d ≥ 2250 no step is above 3.7 mm.
  - The drawn arm's follow (`arm_follow.hpp`, 540°/s floor) turns through these steps.

### Public API sketch

In `src/unbound/animation/arm_reach.hpp`. Delete `k_flag_reach_hand_floor_deg`, `k_flag_reach_lean_cap_deg`, `flagReachJoints`, `FlagLean`, `flagLean` and `flagLeanJoints`. Keep `LeanEllipsoid`, `flagLeanHead`, `LeanArc`, `flagLeanBlockedArc`, `flagLeanLimit` and the rest unchanged. Add:

```cpp
/// \brief How far past the grab radius (horizontal) the arm starts reaching for a flag; presentation
///   only, the grab radius is unchanged.
inline constexpr MilliMeterF64 k_flag_reach_lead_mm = 5000.0 * mm;

/// \brief The largest tilt of the utility arm's segment 1 from the chest's up toward its route
///   azimuth in the flag reach, degrees (`detail::flagReachChain`). Engineering, picked by a
///   throwaway probe: the largest of 30/45/60/75/90 that keeps the thigh, pelvis and orb clearance
///   of `armPose`'s flag clause.
inline constexpr double k_flag_reach_tilt_cap_deg = 45.0;

/// \brief Within this angle of the helmet's azimuth seen from the arm root, the flag reach's tilt
///   of segment 1 fades linearly to 0, so the arm passes over the helmet as the flag crosses it
///   (`detail::flagReachChain`). Developer decision.
inline constexpr double k_flag_reach_fade_deg = 10.0;

namespace detail {

/// \brief `head` shrunk about its centre so the line through `from` along `along` lies just
///   outside it. Pure.
/// \pre `along` unit; `head`'s axes orthonormal, semi-axes positive.
/// \detail With `p0_i = dot(from − centre, axes_i) / s_i` and `q_i = dot(along, axes_i) / s_i` (mm),
///   `g = |p0|² − (p0·q)² / |q|²`. For `g < 1` every semi-axis is multiplied by
///   `sqrt(max(g, 0)) (1 − 1e-9)`; otherwise `head` is returned unchanged. Centre and axes are
///   always unchanged. So afterwards the line is outside or tangent: the smallest of
///   `|p0 + τ q|²` over τ, in the result's unit-sphere coordinates, is at least `1 − 1e-6`, and
///   for `g >= 1` it is `g`.
[[nodiscard]] LeanEllipsoid flagLeanFitted(LeanEllipsoid head, Vec3<Length> const& from,
                                           Vec3<double> const& along);

/// \brief Azimuths (radians, from `chest.forward` toward `chest.right`) of `head` seen from
///   `root` in the chest's horizontal plane: `centre` its centre's, `lo <= centre <= hi` the two
///   vertical planes through `root` that touch it.
struct LeanBand {
    double centre;
    double lo;
    double hi;
};

/// \brief The azimuth band `head` covers seen from `root`, as `LeanBand` documents. Pure.
/// \pre `chest` orthonormal; `head`'s axes orthonormal, semi-axes positive; `head.centre − root`
///   has a horizontal part longer than 1e-9 mm.
/// \detail With `d = head.centre − root`, `c = (d·F, d·Rt)` (mm), `S = Σ_i s_i² (a_i·F, a_i·Rt)
///   (a_i·F, a_i·Rt)ᵀ` (the shadow ellipse of `head` along `chest.up`; `a_i, s_i` its axes and
///   semi-axes), `L` the lower Cholesky factor of `S` (`l11 = sqrt(S11)`, `l21 = S12 / l11`,
///   `l22 = sqrt(max(S22 − l21², 1e-12))`), `c' = L⁻¹ c`:
///   - `centre = atan2(c_r, c_f)`;
///   - `|c'| <= 1` (root's shadow point on or inside the shadow): `lo = centre − π/2`,
///     `hi = centre + π/2`;
///   - else, with `δ = asin(1 / |c'|)` and `β = atan2(c'_2, c'_1)`, the edges are the azimuths
///     `atan2(l21 cos x + l22 sin x, l11 cos x)` for `x = β − δ` and `x = β + δ`, each taken within
///     π of `centre`; `lo` is the smaller, `hi` the larger.
///   Equivalently, the vertical plane through `root` with horizontal normal `n = −sin φ F +
///   cos φ Rt` meets `head` iff `(n·d)² <= nᵀ S n`. For |c'| > 1 that holds for φ in `[lo, hi]`
///   (and their opposites), and for no other φ, up to rounding at the edges.
///   For an unmoved, unrolled body with the root on the chest's mid-plane, the band is symmetric
///   about `centre == 0`.
[[nodiscard]] LeanBand flagLeanBand(LeanEllipsoid const& head, Vec3<Length> const& root,
                                    BoneFrame const& chest);

/// \brief The direction reached turning from `v` toward `t` along their great circle by `share`
///   of the angle between them, stopped at the first direction whose ray from `from` meets
///   `head`. Pure.
/// \pre `v`, `t` unit; `share` in [0, 1]; `head`'s axes orthonormal, semi-axes positive.
/// \detail `θ = acos(clamp(v·t, −1, 1))`. If `θ <= 1e-12` or `|t − v cos θ| <= 1e-12` (equal or
///   opposite directions), the result is `v`. Else `w = unit(t − v cos θ)`, `h = share θ / 2`, and:
///   - `x1 = flagLeanLimit(h, flagLeanBlockedArc(head, from, v, w))`; if `x1 < h` the result is
///     `rot(v, w, x1)`;
///   - else `v2 = rot(v, w, h)`, `w2 = w cos h − v sin h`, `x2 = flagLeanLimit(h,
///     flagLeanBlockedArc(head, from, v2, w2))`, and the result is `rot(v2, w2, x2)`.
///   So the result is unit, lies on the arc from `v` toward `t` within angle `share θ` of `v`, is
///   `v` for share 0, is `rot(v, w, share θ)` when no ray of that arc meets `head` (`t` itself for
///   share 1), and is `v` when `from` is inside `head`. If the ray along `v` misses `head`, the
///   ray along the result misses it too or touches it (a stop direction is an arc end).
[[nodiscard]] Vec3<double> flagReachSweep(LeanEllipsoid const& head, Vec3<Length> const& from,
                                          Vec3<double> const& v, Vec3<double> const& t,
                                          double share);

/// \brief The utility arm at share `share` of its reach for the flag grip `grip` around the
///   helmet: joints root, j1, j2, hand. `armPose` poses the approach and the pull-in with it.
///   Pure.
/// \pre `chest` orthonormal; `lengths` positive; `share` in [0, 1]; `head` as `flagLeanHead`
///   returns it for the torso `chest` belongs to; `grip − root` has a horizontal part longer than
///   1e-9 mm or none at all.
/// \detail `H = flagLeanFitted(head, root, chest.up)`. `ψ` is the grip's azimuth from `root`,
///   and `e = max(0, its elevation above the chest's horizontal)`. Then:
///   - `band = flagLeanBand(H, root, chest)` and `rel = remainder(ψ − band.centre, 2π)`. For `rel`
///     strictly inside `(band.lo − centre, band.hi − centre)`: `φ = rel >= 0 ? band.hi : band.lo`
///     and `fade = min(1, |rel| / k_flag_reach_fade_deg)`. Otherwise `φ = ψ` and `fade = 1`.
///   - `τ = share fade min(k_flag_reach_tilt_cap_deg, 90° − e)` (as radians). `a1 = rot(U, b(φ),
///     τ)` with `b(φ) = F cos φ + Rt sin φ`, and `j1 = root + a1 l1`.
///   - `level(t)` is `t` when `t·U >= 0`, else `unit(t − U (t·U))`. `a2 =
///     flagReachSweep(H, j1, a1, level(unit(grip − j1)), share)` and `j2 = j1 + a2 l2`.
///   - `a3* = flagReachSweep(H, j2, a2, level(unit(grip − j2)), 1)`, `a3 = unit(−F (1 − share) +
///     a3* share + U 2 share (1 − share))` and `hand = j2 + a3 l3`.
///   Promised:
///   - `joint[0] == root`; every segment is its length (relative 1e-9).
///   - Share 0 is `FK(k_flag_carry)` (`armForward(root, chest, armKeyframeDirections(k_flag_carry,
///     suit, 1), lengths, 3)`) within 1e-9 mm.
///   - Every segment direction has `dot(·, U) >= −1e-9` (never below the chest's horizontal).
///   - At share 1 no point of any segment axis lies inside `H` (unit-sphere radius below
///     `1 − 1e-6`).
///   - For a grip outside the band, segment 1 lies in the vertical plane of the grip's azimuth
///     and tilts toward it: `dot(j1 − root, b(ψ)) > 0` for share > 0 and `e < 90°`.
///   - For a grip inside the band with `|rel| >= k_flag_reach_fade_deg`, segment 1 tilts by
///     `share min(cap, 90° − e)` toward the band edge on the grip's side.
///   - With `head` symmetric about the mid-plane through a midline root, mirrored grips give
///     mirrored joints.
///   - The joints are continuous in `share`. They are continuous in `grip` except where a sweep
///     first touches `H` side-on.
///   Measured, not promised: such steps occur only on the heavy at full reach, 85 and 105 mm at
///   bearings of about 5.5 and 110 degrees left of the heading at 1501 mm. No 0.1-degree step
///   exceeds 5.6 mm on light and medium.
/// \todo ISSUE 26-11-14-06 Heavy's flag reach on its left: no lean, claw on the large arm's load
[[nodiscard]] std::array<Vec3<Length>, 4> flagReachChain(Vec3<Length> const& root,
                                                         Vec3<Length> const& grip,
                                                         std::array<Length, 3> const& lengths,
                                                         BoneFrame const& chest,
                                                         LeanEllipsoid const& head, double share);

}  // namespace detail
```

`detail::flagReach` keeps its signature. Its Doxygen becomes the single statement of the candidate and weight rule, with the brief rewrapped (closes 26-11-08-03 together with `flagPullInGrip`'s brief rewrap).

`armPose` keeps its signature. In its Doxygen:

- Define `Reach(G, k) = detail::flagReachChain(R, G, lengths, Q, detail::flagLeanHead(state, torsoSkeletonPose(state, aim.frame, motion)), k)`. It replaces `Lean(G, k)`, `ρ` and `Hd` in both the carry/pull-in bullet and the approach bullet; the weight bounds are unchanged.
- "Reach weight" paragraph: replace it with a reference to `detail::flagReach`, and say that no candidate gives `I` (closes 26-11-08-04).
- Replace the "Flag reach" clearance paragraph with the following.

  Grid:
  - Aim yaw 0, pitch −80, −45, 0 and +45 with `bodyMotionTarget(state, aim)`, plus pitch 0 with the zero motion.
  - Bearings every 22.5° from −180 plus ±5° and ±10°.
  - `dz` in {−1500, 0, +1500} mm.
  - The approach of one handleable flag at horizontal distance `d` in (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm + k_flag_reach_lead_mm`).
  - The pull-in of a flag grabbed at up to `k_flag_grab_radius_mm`.

  On this grid, with the carry `FK(k_flag_carry)` at the same aim and motion, margins are the smallest clearance of any segment-axis point from the drawn parts (`bodyPartPosesOn(state, torsoSkeletonPose(...), k_drawn)`), segment radius subtracted:
  - (1) head and jaw: at least `min(0, carry's) − 0.5 mm`;
  - (2) neck: at least `min(0, carry's)`, so outside wherever the carry is outside (smallest measured 0.84, 1.96 and 8.80 mm on light, medium and heavy);
  - (3) backpack, and every part other than head, jaw, neck, yoke, chest and the human arm: at least `min(10 mm, carry's)`;
  - (4) yoke and chest: at least `min(10 mm, carry's)` on the heavy. On light and medium this is measured, not promised: segment 1, tilting out along the yoke from the root, comes up to 32.70 and 33.62 mm below that.
- Add a "First person" sentence:
  - Setup: aim yaw 0, pitch 0, the zero motion or `bodyMotionTarget`, a handleable flag standing on the feet's level at 1501 mm horizontal distance, 10° or 20° either side of the heading, `flags` holding only it.
  - Frame: let `e = eyePoint(state)`, `fw = aim.frame`, `rt = detail::headingBasis(aim.frame).right`, `up = cross(rt, fw)`, `p = joint[3]`.
  - Promise: on every suit the hand is inside the 90° × 16:9 first-person frame, i.e. `z = dot(p − e, fw) > 30 mm`, `|dot(p − e, rt)| <= z` and `|dot(p − e, up)| <= 0.5625 z`.
  - Measured: dead ahead (bearing 0) the light's and medium's hand is above the frame (the fade's over-the-top route).

### Blast radius

- `arm_reach.hpp` and `arm_pose.hpp` are in `//src/unbound/animation:pose`: `bazel query 'rdeps(//..., //src/unbound/animation:pose)' | wc -l` gives 53, all in animation, app smoke and render tests, render backends, `tests/render_sim` and `tools/scene_viewer`. No header outside `:pose` changes, and no tree-wide header is touched.
- Size: 4 source files, 1 scene script and 3 existing test files the coder retargets; one module. About 80–110 coder turns.

### Derived data

- No hold table, layout, baked map, kernel hash or snapshot version is involved (presentation only, not on the wire).
- Invalidated, out of the coder's scope (the orchestrator updates them):
  - `docs/status/animation.md` and the STATUS bullet "Flag reach: the arm leans from its root toward the flag (`flagLean`)…";
  - PLAYTEST P-ARM-11 ("about 3 m out"), P-ARM-20 ("about 4.5 m"), P-ARM-50 and P-ARM-51 (upright arm, lean beside the head), which P-ARM-61 supersedes;
  - `generated/sv/arm-lean/*` screenshots, which are stale.
- Relation tests whose margins move are the `armPose` flag clauses above, with the new values in the round-5 table.

## Acceptance criteria

- `src/unbound/animation/arm_reach.hpp`:
  - declares `k_flag_reach_lead_mm = 5000 mm`, `k_flag_reach_tilt_cap_deg = 45` and `k_flag_reach_fade_deg = 10`, plus `flagLeanFitted`, `LeanBand`, `flagLeanBand`, `flagReachSweep` and `flagReachChain` with the Doxygen above;
  - no longer declares `flagReachJoints`, `FlagLean`, `flagLean`, `flagLeanJoints`, `k_flag_reach_hand_floor_deg` or `k_flag_reach_lean_cap_deg` (`grep -rn` over `src unbound tools tests` finds none).
- `armPose` poses the approach (`w >= 1/2`) and the pull-in through `detail::flagReachChain`, with share `2w − 1` and `1 − s` (`arm_pose.cpp`). The `blend(I, FK(k_flag_carry), 2w)` part below `w = 1/2` is unchanged.
- `armPose`'s Doxygen carries:
  - the four-part flag clause, which holds on the stated grid on every suit;
  - the first-person sentence, which holds on every suit at ±10° and ±20°;
  - the reach-weight reference that says `I`.
- Issue files 26-11-08-03 and 26-11-08-04 are deleted, along with their code links (`grep -rn 'ISSUE 26-11-08-0[34]'` is empty). The 26-11-14-06 `\todo` sits on `flagReachChain`.
- `tools/scene_viewer/scenes/rig_f_flag_reach.sh`:
  - its header comment describes the new reach (5 m lead, segment 1 out beside the helmet, the claw past the helmet);
  - it adds shots `first_l15` and `first_r15`: `--suit medium --flag-ahead 1600 --do look:-15,0@0` and `look:15,0@0`, `--camera first --size 1280x720 --at 50`.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- **`flagLeanFitted`:**
  - A line missing the head (`g >= 1`) returns `head` unchanged.
  - A line through the centre (`g = 0`) gives zero semi-axes times `(1 − 1e-9)`; assert the degenerate result rather than tangency.
  - A line cutting the head (`0 < g < 1`): the result's minimum normalized squared distance of the line is in `[1 − 1e-6, 1]`, and centre and axes are unchanged.
- **`flagLeanBand`:**
  - A sphere head ahead of the root on the mid-plane: `centre == 0`, symmetric `lo == −hi`, and `hi == asin(radius / distance)` within 1e-9.
  - A root whose shadow point is inside the shadow: `hi − lo == π`.
  - For φ one milliradian inside each edge the vertical plane meets the head (`(n·d)² <= nᵀ S n`); one milliradian outside it misses.
  - Mirror: mirrored head and root give `centre`, `lo`, `hi` negated and swapped.
- **`flagReachSweep`:**
  - Share 0 gives `v`; `t == v` gives `v`; antiparallel gives `v`.
  - A head far off the arc gives `rot(v, w, share θ)` for share 0.5 and `t` for share 1.
  - `from` inside the head gives `v`.
  - A head blocking the middle of the arc: the result's ray touches the head (blocked arc end within 1e-9 rad) and lies between `v` and the head.
  - Arcs above 90° (`θ` up to 135°) are handled: the unblocked result for share 1 is `t`.
  - The result is unit.
- **`flagReachChain`, every suit, on the root and chest of `torsoSkeletonPose` at level aim (zero motion and `bodyMotionTarget`):**
  - Share 0 equals `FK(k_flag_carry)` within 1e-9 mm.
  - Segment lengths are exact.
  - No segment points below horizontal (dz −1500 grips included).
  - At share 1 no axis point is inside the fitted head.
  - A grip behind (bearing 180) tilts segment 1 toward it.
  - Light and medium, a grip at 45° left or right: segment 1's lateral offset has the grip's side, and `|j1 − root|` projected on the chest's horizontal plane equals `l1 sin(min(45°, 90° − e))` within 1e-6 mm.
  - Within the fade, with the grip's azimuth from the root 5° from `flagLeanBand(...).centre` (computed through the public `flagLeanFitted` and `flagLeanBand`), segment 1's tilt from `chest.up` is half of `min(cap, 90° − e)`, within 1e-6 rad.
  - Mirror symmetry on light and medium.
  - Continuity in share (1/300 vs 1/30 steps, ratio ≤ 1/5) and in distance (1 mm vs 10 mm, bearings 0/±90/180, ratio ≤ 1/5).
  - Bearing continuity (0.1° vs 1°, ratio ≤ 1/5) on light and medium only.
- **`armPose`:**
  - The four-part flag clause on the stated grid.
  - The first-person sentence at ±10° and ±20° on every suit.
  - The approach weight classes with the 5000 mm lead: flags at or beyond 6500 mm give `I` exactly; 4000 mm gives `FK(k_flag_carry)`; 2750 mm gives `Reach(G, 0.5)` and 1500 mm gives `Reach(G, 1)`, at bearings ±90/180 where the stand is whole-mm exact.
  - The pull-in starts at `Reach(G0, 1)` and ends exactly in the carry.
- **Smoke:** a medium with grenades, level aim, the standing motion, walks toward an enemy flag 15° right of ahead from 6400 to 1501 mm in 100 mm steps. It grabs it and pulls it in over 300 ms in 10 ms frames, through `armPose` with flags and flag presentations as the renderer passes them. Every frame keeps clauses (1)–(3). At 1501 mm the hand is inside the first-person frame. There is no step at the grab larger than the largest approach step, and the end equals the carry within 1e-9 mm.
- **Do not test:**
  - the values 45, 10 or 5000 themselves (refer to the constants);
  - exact joint positions other than the documented identities;
  - the measured yoke depths (32.70/33.62);
  - the heavy's measured bearing steps;
  - visibility fractions.

## Playtest steps

P-ARM-61. Setup: `./play`, local CTF match, each suit with a grenade arm, 3D first person at the default FOV 90, then third person. Enemy flag at home.

1. Walk toward the flag straight on. The arm starts rising about 6.5 m out, the hand still behind the head.
2. Stop about 2 m from the flag and turn the view slowly left and right across it. The claw comes into view on the flag's side, past the helmet, pointing at the flag, while the flag is up to about 20° off centre (heavy: up to about 40° on its left). As the flag leaves the view to the side, the arm moves up and back out of view. As the flag crosses the view centre, the arm passes over the helmet to the other side without a pop.
3. Turn your back to the flag: the arm tips back toward it. Flag on a lower ledge (up to 1.5 m): the arm reaches level toward it, never down through the body.
4. Grab: the flag flies to the claw, which folds back over the head into the carry within 300 ms, with no pop.

What to judge:
- Correct: as above, nothing of the arm fills the screen.
- Wrong: the arm passes through the helmet front or the face; a pop at the grab or in the middle of a turn on light and medium; the arm flips sides while the flag is clearly on one side.
- Over-corrected: the arm stays upright behind the head; the claw sweeps across the face; the arm lies flat sideways.
- Known and accepted:
  - From behind, on light and medium the base of segment 1 sinks into the yoke while it tilts out.
  - On the heavy, at the grab radius, the arm jumps briefly for a flag about 5° and 110° to its left.
  - Dead ahead, the light's and medium's arm is above the view.
  - Third person: `bazel build //tools/scene_viewer && tools/scene_viewer/scenes/rig_f_flag_reach.sh`. In `side` segment 1 tilts out beside the helmet. In `first_l15` and `first_r15` the claw shows on the flag's side.

## Sequencing

1. `arm_reach.hpp/.cpp`:
   - add `k_flag_reach_tilt_cap_deg`, `k_flag_reach_fade_deg`, `LeanBand`, `flagLeanFitted` (move the anonymous one out and keep its body), `flagLeanBand`, `flagReachSweep` and `flagReachChain`;
   - set `k_flag_reach_lead_mm = 5000`.
   - Old functions stay; `armPose` is untouched.
   - Retarget only the tests that pin the lead through distances: `arm_pose_test.cc` `ArmPoseFlagReachTest.*` (`leadEdgeMm` is symbolic and stays) and `arm_pose_flag_clearance_test.cc` (the d = 3000 → carry smoke check becomes 4000; the weight-class distances become 6500/4000/2750/1500; approach loops start at 6400).
   - Builds green.
2. `arm_pose.cpp`: `lean_pose` becomes `detail::flagReachChain(root, grip, lengths, chest, detail::flagLeanHead(state, torso), share)`, and `root_side` goes.
   - Rewrite `armPose`'s flag Doxygen as specified.
   - In `arm_pose_flag_clearance_test.cc` and `arm_pose_test.cc`, retarget the `leanPose`/`reachPose` helpers to `flagReachChain`.
   - Change the clause tests to the four-part thresholds (head − 0.5 mm, neck `min(0, carry)`, yoke+chest only on the heavy).
   - Delete `ArmPoseFlagLeanTest.TheLeanBringsTheHandNearerTheFlag` and the left-lean assertion "segment 1 leans left" in the 60°-left smoke (it now holds only beside the fade; keep the clauses).
   - List them in the report.
3. Delete `flagReachJoints`, `FlagLean`, `flagLean`, `flagLeanJoints`, `k_flag_reach_hand_floor_deg` and `k_flag_reach_lean_cap_deg`, and their tests in `arm_reach_test.cc` (`FlagReachJointsTest.*`, `FlagLeanTest.*`, `FlagLeanJointsTest.*`).
   - Move the 26-11-14-06 `\todo`.
   - Rewrap the two briefs (26-11-08-03) and the `flagReach`/`armPose` weight text (26-11-08-04).
   - Delete both issue files and their links.
4. `tools/scene_viewer/scenes/rig_f_flag_reach.sh`: rewrite the header comment and add the two shots.

Steps 1–3 touch `:pose` and its tests, step 4 only the script. Not parallel with another plan that edits `src/unbound/animation/arm_reach.*` or `arm_pose.*`.

## Out of scope / follow-ups

- File, after merge: "Flag reach: segment 1 grazes the yoke on light and medium (up to 32.70 / 33.62 mm below min(10, carry))". The cause is the root's seat on the yoke behind the neck; a root higher or further out, or a yoke shape with a notch, would remove it. It touches arm-root relations (`armRootRelationsHold`) and the hold tables, so it is a separate plan.
- File, after merge: "Flag reach: the heavy's pose steps at full reach (85 mm at about 5.5° left, 105 mm at about 110° left)". The cause is that a sweep stops on a helmet it only touches side-on. Fix by a sweep that slides around the contact (2D search on the direction sphere).
- ISSUE 26-11-14-06: the heavy's left-side reach now crosses the front of the helmet. Re-judge it with P-ARM-61 and decide whether the large arm must become an obstacle.
- The arm's reach follows the chest, not the drawn view (the head pitches with the look). A view-tracking reach is not asked for.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (`generated/probe/flag-reach-around-1..5/`, BASE 5da7d67) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
