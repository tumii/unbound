# PLAN-small-7-steady-hand-roll: the left hand turns naturally onto and off the launcher

Status: ready
Pair: normal (one new blend with a direction rule, five call sites and one start rule in one `.cpp`, relation tests whose replicated blend changes)
Backlog source: docs/backlog/list-of-small-changes.md, line 9: "hand rotation when grapping/leaving disc launcher while looking down rotates unnaturally (see screenshots screenshot_20261104_233310 (11, 12))" (also docs/backlog/playtest-findings-11-04.md)
Concept sources: none (presentation pose).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

When the left hand moves onto a small- or medium-carrier gun's steady or off it, it turns the way a forearm turns: one even half turn, the back of the hand passing the outside (thumb up). Today the turn happens within one or two milliseconds at the middle of the blend, in whichever direction rounding favours. On the put-away the hand also jumps from the steady to the ready pose on the first tick. Screenshot 11 (palm toward the camera, fingers up) is that snap caught mid-way.

## Scope

- In:
  - a new hand blend `detail::turnedHand` (`hand_target.{hpp,cpp}`): even swing and roll, the roll's direction chosen by an `outward` vector;
  - the left hand's blends whose one end is the steady or the outgoing gun's front attach use it: `settledHoldTargets`' eased steady, the incoming tube gun's left blend, the outgoing tube gun's two left legs, the carry lowering's left blend;
  - the outgoing tube gun's left hand starts from the left target the put-away gun showed before the switch (its steady) instead of the new slot's;
  - the listed view-cover residual values that the left hand's turn moves (`k_hold_cover_residuals`), re-measured by the existing report tool.
- Out:
  - the right hand, the reload hand, the melee hand, the side-arm rules (they keep `blendedHand` / `slerpedHand`);
  - the non-tube switch's left blend (`human_arm_pose.cpp:243`): small and medium carriers always run the tube path (`human_arm_pose.hpp:321-323`), so no steady passes through it. A non-tube carrier's laser draw keeps it; a small or medium gun's laser draw runs the incoming tube rule and so turns with `turnedHand` (site 3);
  - `blendedHand` and `slerpedHand` themselves;
  - the steady's position, reach margin, pitch interval and band;
  - the heavy's guns without a steady (probe: guns 20, 23, 26 never steady on the heavy).

## Current state (read on `main` d43ef32; probe on 0635680)

- Hand frame: `HandTarget{palm, forward, up, grip}` (`human_arm_types.hpp:70-77`). `up` points out of the back of the hand and the palm faces `-up`; `right = cross(forward, up)` (`unbound/modelling/suit/hand.hpp:22`). `HumanArmPose::hand_forward` / `hand_up` carry the same axes (`human_arm_types.hpp:44-58`). `solvedArmPose` keeps the target's `up`, made orthogonal to the (reach-corrected) forward (`hand_target.cpp:148-158`).
- The three ends:
  - ready hand: `readyHand(suit, readyArmPose(torso, left))` (`hand_target.hpp:133`), `up = levelUp(forward, chest.right, chest.up)` (`hand_target.cpp:116`), palm down;
  - steady: `settledHoldTargets` (`human_arm_pose.cpp:41-47`), `up = grip.forward sin(tilt) - grip.up cos(tilt)`, about `-grip.up`, palm up under the gun, `k_cradle`;
  - front attach: `frontAttachTarget(box, weapon, suit)` (`hand_target.hpp:203`, Doxygen line 200: `up = box.up`, the back of the hand up).
  So ready to steady and steady to front attach are each about a half turn.
- `detail::blendedHand` (`hand_target.hpp:111`, body `hand_target.cpp:76-88`) lerps `forward` and `up` component by component and orthogonalises. Between nearly opposite `up`s the lerped `up` passes near zero at `s = 1/2`, so the whole roll happens there and its direction depends on rounding. `detail::slerpedHand` (`hand_target.cpp:90-100`) slerps the axes separately.
- Left-hand blend sites in `human_arm_pose.cpp`:
  - line 53, `settledHoldTargets`: `blendedHand(targets.left, steady_target, weight, chest.right)`;
  - line 169-171: `auto const blend = [&](from, to, s) { return detail::blendedHand(from, to, s, chest.right); }` in `humanArmPoses`;
  - line 239, incoming tube gun: `left = blend(ready_left_hand, left, share_of(switch_progress, k_tube_in_end, 1.0))`;
  - lines 277-281, outgoing tube gun, first leg: `left = blend(left, detail::frontAttachTarget(box, outgoing_weapon, suit), outgoing_progress / k_take_over_end)`. Here `left` is the new current slot's target `T_left`;
  - lines 285-288, outgoing return leg: `left = blend(detail::frontAttachTarget(outgoing_at(k_hand_back_end), ...), left, share_of(outgoing_progress, k_hand_back_end, 1.0))`;
  - lines 343-357, carry lowering: `as_held` with `live.slots.current = presentation.previous_slot`, `own = detail::settledHoldTargets(as_held, aim, firingWeaponPose(state, aim, previous), torso, steadyPitchInterval(suit, previous_weapon), holdElbowPole(as_held, aim.frame, holdClassForSlot(suit, previous, weapons)))`, then `left = blend(own.left, left, stow_progress)` (line 357).
- Doxygen stating them (`human_arm_pose.hpp`):
  - line 161 (`settledHoldTargets`: `detail::blendedHand(ready_T, steady_T, w, K.right)`);
  - line 296 (the end of `humanArmPoses`' `blend(A, B, s)` definition);
  - line 305 (settled hold: `blend(ready_T, steady target, w)`);
  - lines 330-333 (incoming tube gun's left: `blend(ready_T, T, share(t, k_tube_in_end, 1))`);
  - lines 361-368 (outgoing tube gun's left: `blend(T_left, F(O), ...)`, `blend(F(O(k_hand_back_end)), T_left, ...)`);
  - lines 426-433 (carry lowering's left: `blend(S, T, t_out')`).
- `steady_hold.hpp:26-41`: the steady eases in over `k_steady_release_pitch_band = 5` degrees of view pitch by `e(s) = 3 s^2 - 2 s^3` (largest slope 1.5 per band). The reach-margin ease `steadyWeight` spans "about the pitch the reach band `k_steady_release_band` spans at a 0.6 m reach" (lines 26-28), the same 5 degrees.
- Tests that replicate today's left blend: `app/human_arm_pose_test.cc` `blendHand` (line 178, "The blend rule of humanArmPoses' \detail"), used for the eased steady (line 542), the incoming tube gun's left (lines 738, 799), a small gun's laser draw through the incoming tube rule (lines 1556, 1566), and a non-tube switch (line 747, unchanged by this plan).
- `unbound/modelling/suit/hold_table.hpp` `k_hold_cover_residuals` (Doxygen lines 570-581): the measured view-cover residuals of the shipped hold curves, "as `search --hold --report` prints them", each rounded to thousandths. `tools/arm_layout:hold_search_test` (`HoldMatrixTest`, line 142) asserts each listed value equals the report's. Some medium-suit samples at view pitch -85 (and one at -80) are inside the steady's pitch ease, so the mid-blend left hand counts toward their cover. `search_main.cpp:431-489`: `--hold --report` reports the shipped curves without searching, then prints the curves table and the `k_hold_cover_residuals` array as C++. `//unbound/modelling:hold_table` has 402 dependents.
- Blast radius: `hand_target.hpp` and `human_arm_pose.hpp` are in `//src/unbound/animation:human_arm`, 131 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:human_arm)' | wc -l` on d43ef32).

## Probe (ran on `main` 0635680; result)

`generated/probe/small-7-probe-output.txt` (the source was this plan's earlier probe section: `humanArmPoses` with `bodyMotionTarget`, every suit, small and medium slot and their guns, drawn from and put away to melee at pitches -80..+60, 1 ms samples; a pitch sweep -89..+60 in 0.25-degree steps with the gun held):

- Draw onto the steady: on every suit and every gun that steadies, the largest step is 83.9 to 85.0 degrees in 1 ms, at pitch 0, switch progress 0.667. That is the left leg's midpoint (`share(t, 1/3, 1) = 1/2`), 45 times the even share, total 185 degrees. Net roll -180 to +180 over pitches: the direction flips with pitch.
- Put-away: 179.8 degrees in the first tick (steady to ready) at pitch 0 on every gun that steadies, 0.0 on the heavy's guns 20, 23, 26 (no steady). The largest later step is 48.6 to 49.2 degrees in 1 ms at pitch -80, progress 0.840 (the return leg's midpoint), 16 times even.
- Pitch sweep: on the light, 100.8 to 150.5 degrees in one 0.25-degree step at pitch -78.25 to -82.75 (the steady's pitch ease). On the medium and heavy at most 3.4 degrees per step.
- Decision rule outcome: every transition is defective (peak over 3 times even; start step over 10 degrees; sweep step over 2 degrees). So all five sites get `turnedHand`, and the put-away gets the start rule.
- Threshold: the largest `|net roll|` of the transitions that are not near half turns is 115 degrees (light sweep, gun 11; medium and heavy at most 95). The light's 124 and 126 are whole sweeps that contain its snap, not one blend's roll. So `T` = 120 degrees.
- `k_disc_launcher_s` is gun 14 (`weapon_type.hpp:25`, `k_chaingun_s` = 11), a small-slot gun on every suit.

## Design

One module, `//src/unbound/animation`, target `:human_arm`. No new target, no new edge, no BUILD change. No config, binding, wire or map change.

### `turnedHand` (hand_target)

`hand_target.hpp`, after `slerpedHand` (line 121), in `namespace detail`: the constant `k_hand_turn_long_way` and the declaration below. Body in `hand_target.cpp` after `slerpedHand`'s (line 100). `R(k, x)` below is Rodrigues' rotation of a vector by angle `x` about unit axis `k`, right-hand rule: `v cos x + cross(k, v) sin x + k dot(k, v) (1 - cos x)`. Write it as a file-local helper in `hand_target.cpp` (anonymous namespace).

### Call sites (human_arm_pose.cpp)

1. Line 53: `targets.left = turnedHand(targets.left, steady_target, weight, chest.right, -chest.right);`
2. In `humanArmPoses`, beside `blend` (line 169): `auto const turn = [&](HandTarget const& from, HandTarget const& to, double s) { return detail::turnedHand(from, to, s, chest.right, -chest.right); };`. The left hand's outside is `-chest.right`; with the thumb on the hand's `right`, rolling `up` toward `-right` lifts the thumb.
3. Line 239: `left = turn(ready_left_hand, left, share_of(switch_progress, k_tube_in_end, 1.0));`
4. A local lambda `own_targets(InventorySlot slot)` returns `detail::settledHoldTargets` for `state` with `live.slots.current = slot`, `held = firingWeaponPose(state, aim, slot)`, `steadyPitchInterval(suit, that slot's weapon)` and `holdElbowPole(that state, aim.frame, holdClassForSlot(suit, slot, state.spawn.loadout.weapons))`. This is exactly the computation of lines 346-352, which then call it with `previous`. `live.slots.current` is a `std::uint8_t`: assign `static_cast<std::uint8_t>(slot)`.
5. Outgoing first leg (lines 277-281): `HandTarget const from = tube.outgoing->slot == previous ? own_targets(previous).left : left;` then `left = turn(from, detail::frontAttachTarget(box, outgoing_weapon, suit), outgoing_progress / k_take_over_end);`. Hold and hint handling are unchanged.
6. Outgoing return leg (lines 285-288): `blend(` becomes `turn(`.
7. Carry lowering (line 357): `left = turn(own.left, left, stow_progress);`

Every other `blend` and `blendedHand` call stays.

### Doxygen (human_arm_pose.hpp)

- Line 161: `detail::blendedHand(ready_T, steady_T, w, K.right)` becomes `detail::turnedHand(ready_T, steady_T, w, K.right, -K.right)`.
- After the `blend(A, B, s)` definition (ending line 296), add: "`turn(A, B, s) = detail::turnedHand(A, B, s, K.right, -K.right)`: the left hand's turn between the ready pose, the steady and a front attach (one even swing and roll; a near half turn passes the back of the hand outward, `-K.right`)."
- Line 305: `blend(ready_T, steady target, w)` becomes `turn(ready_T, steady target, w)`.
- Line 333: the left `blend(ready_T, T, share(t, k_tube_in_end, 1))` becomes `turn(...)`.
- Lines 361-368: the left hand moves from `S_out` onto the front attach, `turn(S_out, F(O), t_out / k_take_over_end)`, where `S_out` is the left target `settledHoldArms` gives for the same state with `live.slots.current = P.outgoing.slot` and `held = firingWeaponPose(state, aim, P.outgoing.slot)` (what the hand showed before the switch: the eased steady, ready or laser) when `P.outgoing.slot == presentation.previous_slot`, else `T_left`; the return is `turn(F(O(k_hand_back_end)), T_left, share(t_out, k_hand_back_end, 1))`. Add: "so the left hand's first tick of a put-away is the settled hold's left target of the gun put away".
- Lines 427-428: `blend(S, T, t_out')` becomes `turn(S, T, t_out')`.

### Numbers

- `k_hand_turn_long_way = 2π/3` (120 degrees). Engineering, from the probe: above the largest roll of a single even ease (115 degrees, the light's pitch sweep; 95 on the medium and heavy), below the half turns onto and off the steady (about 180). Lives in `hand_target.hpp`. Its comment states the reason without the plan's name.
- Bounds the tests use, derived:
  - The pitch ease: weight slope at most 1.5 per 5 degrees, so `Δw <= 0.075` per 0.25-degree step. Roll `|φ| <= 2π - T` = 240 degrees, so the roll is at most 18 degrees per step. The swing `Θ <= 90` degrees (forearm to gun axis) adds at most 6.75, and the gun following the view at most 0.25. That totals at most 25 degrees per 0.25-degree step, so the criterion is 30.
  - The legs: roll and swing are linear in the leg's share, which is linear in time. So the per-1 ms rotation within a leg is even, apart from the moving front attach in the outgoing first leg; the criterion allows 3 times the leg's mean.

### Public API sketch

```cpp
/// \brief The roll beyond which `turnedHand` turns the long way when the short way's half-way
///   `up` faces away from its `outward`: 120 degrees, in radians. Engineering: above the largest
///   roll of an even steady ease (about 115 degrees), below the half turns onto and off the
///   steady (about 180).
inline constexpr double k_hand_turn_long_way = 2.0 * std::numbers::pi / 3.0;

/// \brief `a` turned toward `b` by `s` as one forearm turn: the hand's `forward` swings along the
///   great circle from `a.forward` to `b.forward`, carrying `a.up` with it, and the hand rolls
///   about its `forward` at an even rate; a roll of more than `k_hand_turn_long_way` passes the
///   back of the hand (`up`) toward `outward`. Pure.
/// \pre `a.forward`, `a.up`, `b.forward`, `b.up` unit, each pair orthogonal (within 1e-9);
///   `side` and `outward` non-zero; when `a.forward` and `b.forward` are antiparallel, `side` not
///   parallel to `a.forward`.
/// \detail `s <= 0` returns `a` and `s >= 1` returns `b`, exactly. Otherwise, with `R(k, x)` the
///   rotation by angle `x` about the unit axis `k` (right-hand rule):
///   - `Θ = acos(clamp(dot(a.forward, b.forward), -1, 1))`; `n = unit(cross(a.forward,
///     b.forward))`, or `unit(side - a.forward * dot(side, a.forward))` when that cross product is
///     shorter than 1e-9;
///   - `forward = R(n, s Θ) a.forward`, equal to `slerpUnit(a.forward, b.forward, s, side)` within
///     1e-9; the carried up `c(s) = R(n, s Θ) a.up`;
///   - `φ0` in (-π, π], the signed angle about `b.forward` from `c(1)` to `b.up`:
///     `atan2(dot(cross(c(1), b.up), b.forward), dot(c(1), b.up))`;
///   - `φ = φ0`, except when `|φ0| > k_hand_turn_long_way` and `dot(R(b.forward, φ0 / 2) c(1),
///     outward) < 0`: then `φ = φ0 - 2π sign(φ0)` (the long way, whose half-way `up` faces
///     `outward`);
///   - `up = R(forward, s φ) c(s)`; `palm = a.palm + (b.palm - a.palm) * s`; `grip` is `b.grip`
///     for `s >= 1/2`, else `a.grip`.
///   So `forward` and `up` are unit and orthogonal (within 1e-9) for every `s`, continuous in `s`
///   and reach `b`'s axes as `s -> 1`; the swing angle is `s Θ` and the roll about `forward`
///   relative to `c(s)` is `s φ`, both linear in `s`. With equal forwards the result is `a.up`
///   rolled by `s φ` about `a.forward`. An exact half turn (`b.up = -c(1)`) with `outward`
///   orthogonal to `b.forward` and `c(1)` has the half-way `up` equal to `outward`, normalised.
///   The direction is chosen per pair `(a, b)`, so inputs that cross `|φ0| =
///   k_hand_turn_long_way`, or move `R(b.forward, φ0 / 2) c(1)` across the plane orthogonal to
///   `outward`, switch it.
[[nodiscard]] HandTarget turnedHand(HandTarget const& a, HandTarget const& b, double s,
                                    Vec3<double> const& side, Vec3<double> const& outward);
```

`hand_target.hpp` already includes `<numbers>` (line 3). `humanArmPoses` and `settledHoldTargets` keep their signatures; only the Doxygen lines listed above change.

### Blast radius

- `hand_target.hpp` (new declaration and constant) and `human_arm_pose.hpp` (Doxygen): `//src/unbound/animation:human_arm`, 131 dependents each. Both edits sit in their own commit, so each recompiles the 131 once.
- `unbound/modelling/suit/hold_table.hpp` (step 3, `.value` numbers only): `//unbound/modelling:hold_table`, 402 dependents; its own commit.
- Files: `hand_target.hpp`, `hand_target.cpp`, `human_arm_pose.cpp`, `human_arm_pose.hpp`, `hold_table.hpp` (values only). Two modules (animation, modelling data), about 40 to 60 coder turns.

### Derived data

- Hold curves (`k_hold_curves`), steady intervals (`k_steady_pitch_intervals`), tube rows: unchanged and not regenerated. `turnedHand` keeps the palm path; only the axes between the ends, and through them the mid-blend wrist, change. The searches read settled holds and positions at keys (`tube_layout.hpp:63-68`).
- View-cover residual values (`k_hold_cover_residuals` in `hold_table.hpp`): in scope, refreshed in step 3. With step 2, `hold_search_test` finds 20 listed `cover` values on the medium suit (classes small and medium, pitch -85, one at -80) 0.001 to 0.003 above the report's, because the eased steady's mid-blend left hand now covers slightly less of the view. These are measurements of the shipped curves, not promises; the residual set and the curves stay.
- Relation tests that must stay green: `tools/arm_layout:hold_search_test` (after step 3), `animation:tube_switch_test`, `animation:tube_hold_test`, `animation:held_arm_model_test`, `animation:held_arm_report_test`, `app:hand_carry_test`, `app:motion_relations_test`.
- Kernel hash, snapshot version, maps: untouched (presentation only).

## Acceptance criteria

1. `hand_target.hpp` declares `detail::turnedHand` and `k_hand_turn_long_way` with the sketch's Doxygen; `hand_target.cpp` defines `turnedHand`; `blendedHand` and `slerpedHand` are byte-identical to `BASE` (`git diff BASE -- src/unbound/animation/hand_target.cpp` touches no line of their bodies).
2. In `human_arm_pose.cpp` the left hand uses `turnedHand` (directly or through `turn`) with `side = chest.right`, `outward = -chest.right` at exactly these sites:
   - `settledHoldTargets`' eased steady;
   - the incoming tube gun's left blend;
   - the outgoing tube gun's two left legs;
   - the carry lowering's left blend.
   No other `blend` or `blendedHand` call changes (reviewer reads the diff).
3. The outgoing first leg starts from `own_targets(previous).left` when `tube.outgoing->slot == previous`, else from `left`; the carry lowering computes `own` through the same `own_targets` lambda.
4. `human_arm_pose.hpp`'s Doxygen carries every edit listed under "Doxygen" and states no `blend(` for those five left-hand transitions.
5. The tester's relations below hold on every suit for every small- or medium-slot gun `tubeLayoutState` returns (they fail on `BASE`, per the probe).
6. `git diff BASE -- unbound/modelling/suit/hold_table.hpp` changes only `.value = ` numbers inside `k_hold_cover_residuals`: the array size, every `(suit, cls, weapon, pitch_deg, kind)` and `k_hold_curves` are unchanged, and each new value is the one `search --hold --report` prints.
7. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`detail::turnedHand` (hand frames built by the test from unit vectors; `outward` chosen per case):
- `s` classes: `s < 0` (-1) and `s = 0` give `a` exactly; `s = 1` and `s > 1` (2) give `b` exactly.
- Palm and grip: palm `a.palm + (b.palm - a.palm) s` at `s` = 0.25, 0.5, 0.75; grip `a.grip` at `s = 0.5 - 1e-9`, `b.grip` at `s = 0.5`.
- Pure roll (equal forwards `F`, `b.up = R(F, x) a.up`):
  - for `x` = 90 degrees, -90, and `k_hand_turn_long_way - 1e-6` (whatever `outward`): `up(s) = R(F, s x) a.up` within 1e-9 at `s` = 0.25, 0.5, 0.75;
  - for `x = k_hand_turn_long_way + 1e-6` with `outward = -R(F, x/2) a.up` (the short way's half-way faces away): `up(1/2) = R(F, (x - 2π)/2) a.up`, and its dot with `outward` is positive;
  - the same `x` with `outward = +R(F, x/2) a.up`: the short way.
- Exact half turn: `b.up = -a.up`, equal forwards, `outward` orthogonal to both: `up(1/2)` equals `outward` normalised within 1e-9; with `outward` negated, it equals the negated one.
- Pure swing (`b` = `a` rotated rigidly by angle 70 degrees about an axis orthogonal to `a.forward`): `up(s) = c(s)` (no roll) and `forward(s) = slerpUnit(a.forward, b.forward, s, side)` within 1e-9.
- Antiparallel forwards (`b.forward = -a.forward`): `forward(s)` equals `slerpUnit(a.forward, b.forward, s, side)` within 1e-9.
- Invariants over 200 pseudo-random valid pairs and `s` on a 0.01 grid: `forward`, `up` unit and orthogonal within 1e-9; consecutive grid steps change `forward` by at most `0.01 Θ + 1e-9` and the roll relative to `c(s)` by `0.01 |φ|` within 1e-9 (even).
- Not tested: the value of `k_hand_turn_long_way` (tests use the constant), behaviour with non-unit or non-orthogonal axes (undefined).

`humanArmPoses` relations (fixtures as `tube_switch_test`'s `incomingSwitch` / `outgoingSwitch`: `tubeLayoutState(suit, slot, gun)`, the switch stamped at a tick, previous slot melee or the gun; aim from yaw 90 degrees and the pitch; motion `bodyMotionTarget(state, aim, presentation)`; 1 ms samples; the left hand's rotation between samples is the angle of the rotation between the frames `(hand_forward, hand_up, cross)`):
- Draw, pitches 0, -45, -80: over `slotSwitchProgress` in `[k_tube_in_end, 1)` the largest 1 ms rotation is at most 3 times the mean 1 ms rotation over that leg.
- Put-away, pitches 0, -45, -80: over `tubeOutgoingProgress` in `[0, k_take_over_end)` and in `[k_hand_back_end, 1)`, each leg's largest 1 ms rotation is at most 3 times that leg's mean.
- Put-away start, pitches 0, -45, -80: the left hand at the switch's first tick equals the left hand of the same state without a switch, with the gun current: rotation at most 0.5 degrees, palm within 1 mm.
- Direction, pitch 0, guns whose settled left hold at pitch 0 is `k_steady`:
  - at the draw's leg midpoint (`slotSwitchProgress` = 2/3), `dot(left.hand_up, -K.right) > 0`;
  - at the put-away's first-leg midpoint (`tubeOutgoingProgress = k_take_over_end / 2`), the same.
  - `K` is the chest bone of `torsoSkeletonPose(state, aim.frame, motion)`.
- Pitch sweep, gun held, no switch, pitch -89 to +60 in 0.25-degree steps: no step turns the left hand by more than 30 degrees.
- Smoke: light suit, `k_disc_launcher_s` (small slot), pitch 0. Draw it from melee, then put it away to melee:
  - the left hand ends the draw at hold `k_steady` and the put-away at hold `k_ready`;
  - no 1 ms rotation exceeds 3 times its leg's mean;
  - the put-away's first tick continues the settled frame.
- Replicated rule: `human_arm_pose_test.cc`'s `blendHand` stays for the right hand and the non-tube switch (line 747). The left-hand expectations at lines 542, 738, 799, 1556 and 1566 use `detail::turnedHand(..., K.right, -K.right)`.
- Not tested: exact roll angles of the shipped poses, the threshold's value, the right hand.

## Playtest steps

P-ARM-49 (next free in `docs/PLAYTEST.md`; P-ARM-48 is the last used):
- Light suit, disc launcher S, first person, view 45 degrees down. Switch to melee and back, three times; then the same at a level view; then on the medium suit with a medium-slot gun.
  - Correct: the left hand turns over once, evenly, thumb up, onto the underside of the launcher, and back the same way when it leaves; no jump when the switch starts.
  - Wrong: a quick quarter roll with the palm toward the camera and the fingers up, or a jump on the first frame of the put-away.
  - Over-corrected: the hand turns more than half a turn, or keeps turning after it has arrived.
- Light suit, disc launcher S held, sweep the view slowly from level to straight down and back: the hand eases off the steady around -80 degrees without a flip.

## Sequencing

1. `hand_target.hpp` / `.cpp`: `k_hand_turn_long_way`, `turnedHand` (declaration, Doxygen, body, the file-local `R` helper). Builds alone; nothing calls it yet. Commit `animation: turnedHand, a hand turn with an even roll and a chosen side`.
2. `human_arm_pose.cpp`: the `turn` lambda, the `own_targets` lambda (the carry branch switched to it), the five call sites, the outgoing start; `human_arm_pose.hpp` Doxygen edits. Builds on step 1. Commit `animation: the left hand turns onto and off the steady with turnedHand`.

3. `unbound/modelling/suit/hold_table.hpp`: refresh the listed residual values.
   - Run `bazel run //tools/arm_layout:search -- --hold --report > "$TMPDIR/hold_report.txt"`. This is report only, no search; it reads the shipped `k_hold_curves`.
   - Check the output: every `summary` line says `hard 0`, and the printed array is `k_hold_cover_residuals` with the same size as the shipped one and the same `(suit, cls, weapon, pitch_deg, kind)` entries in the same order.
   - If so, replace the shipped array's entries with the printed ones. Do not paste the printed `k_hold_curves` table.
   - If a hard failure appears, or an entry appears or disappears, stop and report to the planner; do not edit the file.
   - Commit `modelling: hold cover residuals re-measured with the left hand's turn`.

`tools/run_tests.sh` after step 3. Disjoint from `PLAN-small-6` (no shared file).

## Out of scope / follow-ups

- The right hand's tube hand-overs and the reload hand still use `blendedHand`; no report of a visible roll there. A probe like this one would tell.
- `turnedHand`'s direction switches when the inputs cross the threshold (stated in its Doxygen). If a moving view during a switch ever shows it, the follow-up is to latch the direction at the blend's start.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe, `steady_hold.hpp`), and the 30-degree and 3x bounds are recomputed from them.
- [x] Every "Current state" claim is cited from code read on d43ef32 (files and lines above).
- [x] The orientation premise carries a probe result (`generated/probe/small-7-probe-output.txt`); derived data listed.
- [x] P-ARM-49 is free (`grep -c P-ARM-49 docs/PLAYTEST.md` = 0); no issue IDs; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edits (`hand_target.hpp`, `human_arm_pose.hpp`, `hold_table.hpp`) are in three separate commits; 5 files, animation plus one modelling data file.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
