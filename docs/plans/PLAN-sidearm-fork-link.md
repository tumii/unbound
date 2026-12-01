# PLAN-sidearm-fork-link: the side arm's link as a fork straddling the forearm, drawn at rest and on the arc

Status: ready
Pair: normal (art critic after the reviewer)
Backlog source: docs/plans/PLAN-RUNWAY-sidearms.md, SA-6b "A ring that reads at rest" (developer's design and decisions of 2026-12-01 recorded there)
Concept sources: guidance/unbound - weapons - public summary.csv row "side arms ... side arms are mounted to the right arm, always ready"; guidance/unbound - armors - public summary.csv (side arm). No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The side arm hangs on the right forearm on a link that swings it into the hand. Today the link is a 14 mm ring from a pin inside the forearm. It is drawn only during the roughly three frames of the arc, because at rest it would run through the gun.
The developer's design is a mechanism with two legs, one on each side of the forearm. Each leg is carried by a hidden joint on its side of the arm, and both meet at a small round end at the grip that lets the link yaw with the wrist.
This plan builds that mechanism as a fork whose legs pass outside the arm and outside the gun at rest. The fork is drawn at rest and on the arc, so the player always sees what holds the gun.

## Scope

- In:
  - The link's shape becomes a knee fork. A back bar between two joints on the forearm armour, one per side. Legs parallel to the link, past the gun body. A short turn-in to today's 14 mm round end through today's attach point.
  - Its width rule from the armour.
  - Drawing it at rest (hand share 0) and on the arc (0 < share < 1).
  - It stays hidden in the hand (share 1).
- Out:
  - Moving the pin or the attach point (the developer keeps both).
  - The hand contacts still listed in ISSUE 26-11-29-06: the thumb against the shotgun and thumper at the hand-over, the leaving palm, the small-tube hold against the resting side arm, and the impaler XS hand clearance. They stay in that issue for a later plan.
  - Any change to the arc's motion or timing.
  - The 2D renderer (it draws no link).
  - Drawing the hidden joints.

## Current state

- `unbound/modelling/suit/forearm_mounts.hpp` (target `//unbound/modelling:forearm_mounts`, 196 dependents): `k_sidearm_ring_width = 14 mm` (the back bar's length and the round end's diameter) and `k_sidearm_ring_bar_radius = 3 mm`.
- `src/unbound/animation/sidearm_hand.hpp` / `.cpp` (target `//src/unbound/animation:human_arm`, 193 dependents):
  - `sidearmPivot` (the pin on the forearm's dorsal line at half the core radius). Its Doxygen relation says both back-bar ends, at `P0 +- k0 * k_sidearm_ring_width / 2`, lie inside the core right forearm capsule.
  - `k_sidearm_ring_arc_segments = 6`.
  - `struct SidearmRing { std::array<Vec3<Length>, k_sidearm_ring_arc_segments + 3> points; }`.
  - `sidearmRing(pivot, attach, axle)`, a stadium (`sidearm_hand.cpp` lines 70-85).
  - `sidearmSnapPose` builds `ring = sidearmRing(P, sidearmAttachPoint(gun, w), k)` with `k` the arc's axle (lines 86-130).
- `src/unbound/render/entity_effects.hpp` / `.cpp` (target `//src/unbound/render:entity_effects`, 26 dependents): `sidearmHarnessDraw` is engaged only for `0 < share < 1` (`entity_effects.cpp` line 1506). `addSidearmHarness` draws the closed loop of `ring.points` as cylinders plus spheres (lines 1516-1535). Carries `/// \todo ISSUE 26-11-29-06`.
- `forearmMountPoint` (`animation/forearm_mount.hpp` line 26) maps a hull rest-frame point to the world: `forearm.origin + forearm.right * (p - hull.elbow).x + forearm.forward * (.).y + forearm.up * (.).z`.
- `forearmHull` (`modelling/suit/forearm_hull.hpp`): `elbow`, `axis`, `front_along`, `elbow_outer_radius`, `front_outer_radius` (the outer surface is linear in the axial distance between the two).
- Tests that pin today's ring:
  - `src/unbound/animation/sidearm_snap_test.cc`: the ring layout around line 757, the back-bar-in-forearm relation around line 724, and the snap ring around line 870.
  - `src/unbound/render/entity_effects_test.cc`: the harness is engaged only on the arc, around lines 2576-2670 and 2807-2816.

## Design

### Probe results this design rests on

Probes `generated/probe/sidearm-ring-5/`, `-6/` and `-7/`, all BASE 0a2fd06; patches cumulative, sanity lines held. They swept every suit and side arm (pistol, revolver, shotgun, thumper, ball launcher, impaler XS, imploder XS) through these states:
- rest, with each other slot current (pitch -60..60);
- the draw and put-away from the melee slot and slot 2 (pitch -45, 0, 45, every 4 ms);
- settled in hand (pitch -60..60).

Each fork sample was measured, with the 3 mm bar radius, against: the side arm's parts (folded as drawn, excluding 20 mm around the attach point), both hands' boxes, the right forearm's armour, the rest of the core body, and the gun held in hand.

- **Straight legs.** A fork centred on the pin with straight converging legs cuts the gun at rest at every back width from 60 to 160 mm, by 9 to 20 mm. At rest the gun hangs with its top on the forearm and the link runs through it to the grip's bottom (ring-5).
- **Pin position.** Along the axle, the armour surface is 22 to 32 mm from the pin on one side and 54 to 80 mm on the other (light about 22/54, heavy about 30/80). So the joints sit on the two armour surfaces, not symmetric about the pin.
- **Knee legs** (ring-6, ring-7):
  - **At rest** the chosen shape (each leg at least 55 mm from the centre line, turn-in 10 mm, round end 14 mm) clears everything except:
    - the turn-in grazes the grip by at most 0.5 mm at the moment the gun lands or leaves, 0.1 mm or less on settled poses;
    - the impaler and imploder XS limbs are cut by 7.8 mm while still unfolded at rest during a put-away. The developer accepts this.
  - The legs stay 1.7 to 2.0 mm outside the armour, and 2.5 mm or more from the held gun.
  - **Leg distance.** At 40 mm the turn-in cuts the grip 2.3 mm; at 70 mm the legs touch the held small gun on the light (4.8 mm).
  - **Taper length.** A longer taper (20 to 100 mm) cuts the grip more (1.4 to 8 mm).
  - **On the arc** no shape clears: the leg cuts the thumper up to 18 mm and the shotgun up to 14 mm, the other side arms 4 to 8 mm. The developer accepts this (the arc lasts about three frames).
  - **In hand** every shape crosses the right hand by 14 to 21 mm and the wrist by 14 to 40 mm, so the fork stays hidden there.

### Shape (all in the plane of `q` and `u` through the pin)

With `P` the pin, `A` the attach point, `u = unit(A - P)`, `q` the arc's axle minus its `u` component, normalised, `h = k_sidearm_ring_width / 2` and `C = A - u * h`:
- Joints `J+ = P + q * w+` and `J- = P - q * w-`.
- Knees `K+- = J+- + u * max(0, |A - P| - k_sidearm_fork_knee)`.
- Round end `C + (q cos a + u sin a) * h` for `a` from 0 to pi, through `A` at `a = pi/2`.
- `w+- = max(exit(+-q) + k_sidearm_ring_bar_radius + k_sidearm_fork_joint_gap, k_sidearm_fork_half_width_min)`, with `exit(d)` the distance from `P` along `d` to the armour's outer surface.
- On the narrow side the minimum (55 mm) wins, so the back bar shows a stub of about 20 to 30 mm between the armour and the leg. That stub is the hidden joint's axle; the playtest judges it.

### Numbers (all in `forearm_mounts.hpp`)

| Constant | Value | Source |
|---|---|---|
| `k_sidearm_ring_width` | 14 mm (unchanged) | now only the round end's diameter |
| `k_sidearm_ring_bar_radius` | 3 mm (unchanged) | |
| `k_sidearm_fork_half_width_min` (new) | 55 mm | ring-7: the smallest leg distance whose rest cut stays at or below 0.5 mm |
| `k_sidearm_fork_joint_gap` (new) | 2 mm | engineering: the leg's surface clear of the armour |
| `k_sidearm_fork_knee` (new) | 10 mm | ring-7: the shortest taper tried, the least grip cut |

### Public API sketch

```cpp
// unbound/modelling/suit/forearm_mounts.hpp

/// \brief The diameter of the side arm's link's round front end, through the grip's attach
///   point: 14 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_width = 14 * mm;

/// \brief The least distance of each leg of the side arm's link from the link's centre line:
///   55 mm, so the legs pass outside every side arm's body at rest.
inline constexpr MilliMeterI32 k_sidearm_fork_half_width_min = 55 * mm;

/// \brief The gap between a leg's surface and the right forearm armour at its joint: 2 mm.
inline constexpr MilliMeterI32 k_sidearm_fork_joint_gap = 2 * mm;

/// \brief How far before the attach point, along the link, each leg turns in to the round end:
///   10 mm.
inline constexpr MilliMeterI32 k_sidearm_fork_knee = 10 * mm;

// src/unbound/animation/sidearm_hand.hpp

/// \brief Points of the link's centreline loop: back bar, two legs, two turn-ins and the round
///   end's `k_sidearm_ring_arc_segments + 1` points: `k_sidearm_ring_arc_segments + 5`.
inline constexpr std::size_t k_sidearm_ring_point_count = k_sidearm_ring_arc_segments + 5;

/// \brief The link's centreline as a closed loop: `points[0]` the joint J-, `points[1]` the joint
///   J+ (`points[0] -> points[1]` the back bar), `points[1] -> points[2]` the leg to the knee K+,
///   `points[2] -> points[3]` the turn-in, `points[3] .. points[3 + N]` the round end (`N =
///   k_sidearm_ring_arc_segments`), `points[3 + N] -> points[4 + N]` the turn-in to the knee K-,
///   `points[4 + N] -> points[0]` the leg back to J-.
struct SidearmRing {
    std::array<Vec3<Length>, k_sidearm_ring_point_count> points;
};

/// \brief How far each joint of the link sits from the pin along the back bar.
struct SidearmForkWidths {
    Length plus;
    Length minus;
};

/// \brief The distance from `from` along `dir` to the right forearm armour's outer surface, the
///   armour carried by `right_forearm`.
/// \pre `suit` valid; `right_forearm` orthonormal; `dir` unit; `from` strictly inside the armour
///   cone below (true for `sidearmPivot` on every pose); otherwise undefined.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)`: `x0 = H.elbow + (dot(from - O,
///   F.right), dot(from - O, F.forward), dot(from - O, F.up))` and `v = (dot(dir, F.right),
///   dot(dir, F.forward), dot(dir, F.up))`, `O`/`F` the origin and axes of `right_forearm` (the
///   inverse of `forearmMountPoint`). The armour is the cone about `H.axis` through `H.elbow`
///   with radius `R(t) = H.elbow_outer_radius + (H.front_outer_radius - H.elbow_outer_radius) *
///   t / H.front_along` at axial distance `t = dot(x - H.elbow, H.axis)` (unclamped). Returns the
///   larger root `d` of `|x(d) - H.elbow - H.axis * t(d)|^2 = R(t(d))^2`, `x(d) = x0 + v * d`:
///   the point `from + dir * d` lies on the cone, every point between `from` and it inside. Moving
///   `right_forearm`, `from` and `dir` by one rigid motion leaves the result unchanged. Pure.
[[nodiscard]] Length sidearmArmourExit(suit::SuitType suit, BoneFrame const& right_forearm,
                                       Vec3<Length> const& from, Vec3<double> const& dir);

/// \brief The joints of the link from the pin `pivot` along `q` (plus) and `-q` (minus):
///   `plus = max(sidearmArmourExit(suit, right_forearm, pivot, q) + k_sidearm_ring_bar_radius +
///   k_sidearm_fork_joint_gap, k_sidearm_fork_half_width_min)`, `minus` the same with `-q`. So
///   each joint's bar clears the armour by at least `k_sidearm_fork_joint_gap`, and each leg lies
///   at least `k_sidearm_fork_half_width_min` from the centre line. Pure.
/// \pre as `sidearmArmourExit` with `from = pivot`, for `q` and `-q`.
[[nodiscard]] SidearmForkWidths sidearmForkWidths(suit::SuitType suit,
                                                  BoneFrame const& right_forearm,
                                                  Vec3<Length> const& pivot, Vec3<double> const& q);

/// \brief The link from the pin `pivot` to the attach point `attach`, its back bar along `axle`,
///   its joints at `widths`.
/// \pre `|attach - pivot| > k_sidearm_fork_knee + k_sidearm_ring_width`; `axle` unit and
///   `|cross(axle, unit(attach - pivot))| >= 1e-3`; `widths.plus` and `widths.minus` positive
///   (otherwise undefined).
/// \detail `u = unit(attach - pivot)`; `q` = `axle` minus its `u` component, normalised; `h =
///   k_sidearm_ring_width / 2`; `C = attach - u * h`; `r = max(0, |attach - pivot| -
///   k_sidearm_fork_knee)`. `points[0] = pivot - q * widths.minus`, `points[1] = pivot + q *
///   widths.plus`, `points[2] = points[1] + u * r`, `points[3 + j] = C + (q * cos(pi * j / N) + u *
///   sin(pi * j / N)) * h` for `j = 0 .. N` (`N = k_sidearm_ring_arc_segments`), `points[4 + N] =
///   points[0] + u * r`. So `points[3 + N / 2] == attach`; both legs are parallel to `u` and `r`
///   long; every point lies in the plane through `pivot` spanned by `q` and `u`; the back bar is
///   `widths.plus + widths.minus` long. Pure.
[[nodiscard]] SidearmRing sidearmRing(Vec3<Length> const& pivot, Vec3<Length> const& attach,
                                      Vec3<double> const& axle, SidearmForkWidths const& widths);

/// sidearmSnapPose \detail: its `ring` line becomes
///   - `ring = sidearmRing(P, A', k, sidearmForkWidths(suit, right_forearm, P, q))` with `A' =
///     sidearmAttachPoint(gun, w)` and `q` = `k` minus its `unit(A' - P)` component, normalised;
///     `pivot = P`.
/// sidearmPivot \detail: the relation "both back-bar ends `P0 +- k0 * k_sidearm_ring_width / 2` lie
///   inside the core right forearm capsule" is replaced by: `P0` lies strictly inside the armour
///   cone of `sidearmArmourExit` (radial distance from `H.axis` below `R(t)`).

// src/unbound/render/entity_effects.hpp

/// \brief The side arm's link at rest and on its arc: when `s = sidearmHandShare(state,
///   presentation, now)` is engaged with `s < 1` and `sidearmSnapPoseOf(state, aim, now, motion,
///   presentation)` is engaged (`p`): `{p.ring, k_sidearm_ring_bar_radius,
///   k_forearm_mount_color}`; nullopt otherwise: no side arm, or the gun in the hand (`s == 1`,
///   the round end and legs would cross the hand and wrist). On the arc the legs may cross a wide
///   side arm's body, and at rest they cross an impaler or imploder XS whose limbs are still
///   unfolded; both are accepted. From state alone, so a joined client draws the same. Pure.
/// \pre `aim.frame` unit; as `humanArmPoses`.
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(...);  // signature unchanged
```

`addSidearmHarness` keeps its loop over `ring.points` (now `k_sidearm_ring_point_count` points); its Doxygen's `n` becomes `k_sidearm_ring_point_count`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `forearm_mounts.hpp` | `//unbound/modelling:forearm_mounts` | 196 |
| `sidearm_hand.hpp` | `//src/unbound/animation:human_arm` | 193 |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 26 |

Seven files in three packages: modelling, animation and render. The constants step is its own commit. About 60 to 80 coder turns.

### Derived data

None of the sim's: presentation only, no kernel hash, snapshot, hold table or layout change. ISSUE 26-11-29-06 loses its "ring that reads at rest" and "held ring crosses the right hand" items. The orchestrator trims it; the hand-contact items stay, and so does its link.

## Acceptance criteria

- `forearm_mounts.hpp` declares `k_sidearm_fork_half_width_min` (55 mm), `k_sidearm_fork_joint_gap` (2 mm) and `k_sidearm_fork_knee` (10 mm). `k_sidearm_ring_width` stays 14 mm with the new Doxygen.
- `sidearm_hand.hpp` declares `k_sidearm_ring_point_count`, `SidearmForkWidths`, `sidearmArmourExit`, `sidearmForkWidths` and the four-argument `sidearmRing`, with the Doxygen above. The three-argument `sidearmRing` is gone.
- `sidearmHarnessDraw` is engaged at rest and on the arc, and nullopt in the hand and without a side arm (entity_effects tests).
- A test in the animation package asserts the rest clearance of the test contract on every suit and side arm.
- Every changed test is listed in the coder's report under "Tests I rewrote or deleted".
- Stills exist under `generated/sv/sidearm-fork-link/` for every shot in "Stills for the art critic".
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `sidearmArmourExit`:
  - From a point on the hull axis with `dir` perpendicular to it, the result equals `R(t)` at that point (1e-6 mm).
  - From `sidearmPivot` along `+q` and `-q` of a snap pose, the returned point lies on the cone (radial distance equals `R(t)` within 1e-6 mm), and the point 0.1 mm before it lies inside.
  - One rigid motion of `right_forearm`, `from` and `dir` leaves the result unchanged (1e-6 mm).
  - `from` outside the cone is undefined; do not test it.
- `sidearmForkWidths`:
  - Each width is at least `k_sidearm_fork_half_width_min`.
  - Each equals `max(exit + k_sidearm_ring_bar_radius + k_sidearm_fork_joint_gap, k_sidearm_fork_half_width_min)` for its side.
  - Which side is wider is not part of the contract; do not pin it.
- `sidearmRing`, for any valid input:
  - The point count.
  - `points[1] - pivot == q * widths.plus` and `points[0] - pivot == -q * widths.minus`.
  - Both legs are parallel to `u` with length `max(0, |attach - pivot| - k_sidearm_fork_knee)`.
  - `points[3 + N / 2] == attach`, and the round end's points are `h` from `C`.
  - Every point lies in the `q`, `u` plane through `pivot`.
  - Swapping `widths.plus` and `widths.minus` mirrors the loop across the `u` line.
  - Precondition violations are undefined.
- `sidearmSnapPose`: its `ring` equals `sidearmRing(P, sidearmAttachPoint(gun, w), k, sidearmForkWidths(suit, right_forearm, P, q))` for `s` in `{0, 0.5, 1}` (1e-6 mm), `q` as stated.
- `sidearmHarnessDraw`:
  - Classes: no side arm (nullopt); settled on another slot, `s == 0` (engaged, ring equals the snap pose's); mid-draw, `0 < s < 1` (engaged); settled on the side arm, `s == 1` (nullopt).
  - `bar_radius == k_sidearm_ring_bar_radius`.
- Rest clearance, the relation the design needs:
  - Poses: every suit and side arm settled with each other occupied slot current (melee, slot 2, slot 3 where the suit has it), view pitch -60, -30, 0, 30, 60, zero motion.
  - Samples: every 1 mm along the legs, turn-ins and round end (not the back bar), excluding those within 20 mm of the attach point for the gun.
  - Each sample, with the 3 mm bar radius, lies:
    - no more than 1 mm inside the side arm's parts (`weaponPartPoses(gun, w, 0, fold, 0, k_side_arm)`, `fold = 1 - weaponOpenFraction` of its slot);
    - no more than 1 mm inside either hand's boxes (`humanHandPoses`), any core body part other than the right forearm and the hands (`posedBodyPartPoses` with `posedBodyPartOutsideMm`, `k_core`), or the held gun's box;
    - and the legs lie outside the right forearm armour: radial distance at least `R(t)` plus the bar radius, over the hull's axial range.
  - The probes measured at most 0.1 mm on these settled poses.
- Must not be tested: the values 55, 10 and 2 mm; arc clearance (the cuts are accepted); the in-hand pose (hidden).
- Smoke: `//:smoke` passes. The scene stills below show the fork at rest and on the arc.

## Playtest steps

P-ARM-82 The side arm's fork link.
- Setup: `./play`, `suit_model = mesh`, flat map, third person and first person at 1280x720 and 1920x1080. Each suit with the pistol, then the thumper, then the impaler XS as side arm, sword and small gun in the other slots.
- At rest (sword drawn, then the small gun drawn): orbit the right forearm.
- Then draw and put away the side arm several times, at level look and at 45 degrees up and down.
- Correct: at rest a grey fork straddles the forearm armour, one leg on each side. The legs run parallel past the gun's body and turn in under the grip to a small round end at its back. On the arc the fork swings with the gun about the joints, and it disappears once the gun is in the hand.
- Wrong:
  - a leg through the armour or the gun at rest;
  - the fork visible in the hand;
  - the fork jumping in width during the arc.
- Over-corrected: legs so far out that they read as a cage around the arm.
- Judge the stub of the back bar between the armour and the leg on the outer (narrow) side; it is the hidden joint's axle.
- Known and accepted: on the arc the legs pass through the thumper and shotgun for about three frames, and through the impaler XS limbs while they fold after a put-away.

## Stills for the art critic

From a worktree build outside the sandbox: `bazel build //tools/scene_viewer`, then for suit in light, medium and heavy, `--suit-model mesh --size 1280x720`, each into `generated/sv/sidearm-fork-link/<shot>/<suit>/<camera>/`:
- `rest_melee`: `--weapons sword,pistol --do switch:0@0 --at 300`, cameras `side front`.
- `rest_small`: `--weapons sword,pistol,chaingun_s --do switch:2@0 --at 300`, cameras `side front first`.
- `rest_thumper`: `--weapons sword,thumper --do switch:0@0 --at 300`, cameras `side front`.
- `rest_impaler_xs`: `--weapons sword,impaler_xs --do switch:0@0 --at 300`, cameras `side front`.
- `draw_melee`: `--weapons sword,pistol --do switch:0@0,switch:1@300 --at 310,320,330,340,350,360`, cameras `side front`.
- `put_away`: `--weapons sword,pistol --do switch:1@0,switch:0@300 --at 310,320,330,340,350,360,400,460`, cameras `side front`.

Every shot time is a multiple of 10 ms.

## Sequencing

1. **Constants.** Add the three constants to `forearm_mounts.hpp` and update `k_sidearm_ring_width`'s Doxygen. One commit (196 dependents).
2. **Shape.** In `sidearm_hand.hpp`/`.cpp`:
   - Add `k_sidearm_ring_point_count`, `SidearmForkWidths`, `sidearmArmourExit` and `sidearmForkWidths`.
   - Change `SidearmRing` and `sidearmRing` to the four-argument fork.
   - Build the snap pose's ring with the widths, and replace `sidearmPivot`'s back-bar relation.
   - Retarget `sidearm_snap_test.cc` to the new layout and the new pivot relation, keeping each test's intent.
   - `entity_effects.cpp` compiles unchanged, because it only loops over `ring.points`.
   - One commit.
3. **Draw.** In `entity_effects.hpp`/`.cpp`, `sidearmHarnessDraw` becomes engaged for `s < 1`, with the Doxygen above and `addSidearmHarness`'s `n`. Retarget the harness tests in `entity_effects_test.cc` from "only on the arc" to "at rest and on the arc, hidden in hand". Render the stills. One commit.

This plan cannot run beside a plan that edits `sidearm_hand.*`, `forearm_mounts.hpp` or `entity_effects.*`. It can run beside `PLAN-heavy-bullet-sound.md`. `PLAN-weapon-drawn-parts-split.md` touches neither file set, but both rebuild animation: run them one after the other for build cost, not correctness.

## Out of scope / follow-ups

- The hand contacts left in ISSUE 26-11-29-06 (thumb against shotgun and thumper at the hand-over, the leaving palm, the small-tube hold against the resting side arm, the impaler XS hand clearance), probe first.
- If the playtest finds the narrow-side stub too long, a second leg distance per side is the knob. The probes show 40 mm on that side cuts the grip 2.3 mm.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes ring-5/6/7, BASE 0a2fd06; engineering for the gap).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometry rests on probe results with passed sanity lines (ring-5's sanity line 2 failed by a definition slip in the probe; the comparable value reproduced, and rounds 6 and 7 passed all theirs).
- [x] P-ARM-82 is the next free ID; ISSUE 26-11-29-06 exists; every shot time is a 10 ms multiple; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the constants step is its own commit; seven files.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
