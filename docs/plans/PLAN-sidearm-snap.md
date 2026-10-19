# PLAN-sidearm-snap: the side arm rests snug under the right forearm on a hinged link; it swings down, forward and up, level, beside the open hand, seats sideways onto the grip and the hand closes (and back), all within the existing 20 ms draw

Status: ready (third design: the rest is a rule and the pin is computed from it, so the search and the tuned rows go away; tube-transit gun clearance is reported). The coder continues on branch `worktree-agent-a3a8267f0b23c458c` (worktree `.claude/worktrees/agent-a3a8267f0b23c458c`; main d70ade6 already merged).
High pair: no (presentation only; the geometry is closed-form, the model checks it)
Backlog source: the player-model redesign draft, "Step 5" ("the correct animation of the real arms ..."). That file has left `docs/backlog/`, so the developer's design below is the source. Plan 5e, the last of step 5.
Concept sources: `guidance/unbound - armors - public summary.csv` row ",side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time"; `guidance/unbound - weapons - public summary.csv` row ",general,"in this category there are quite some unique choices, ...; side arms are mounted to the right arm, always ready"". No `guidance/deviation-*.md` touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions

- S1 (2026-10-05) The sequence, quoted: "the arm animation is simply moving the arm forward, open the hand, weapon snaps in, close hand, done."
- S2 (2026-10-05) "Keep 15 ms, slow-mo only." The side-arm draw keeps the sim duration `slotSwitchDuration` gives it: the suit's 150 ms / `k_sidearm_switch_divisor` (10), rounded up to the 10 ms granule, so **20 ms** on every suit. The put-away takes the suit's 150 ms. No sim change.
- S4 (2026-10-05) Side arms in the utility arm's end effector come later; not here.
- S5 (2026-10-19) Drawing the side arm from a tube-stowed gun: **the right hand lets go of the outgoing tube gun at once**. The left hand carries the gun alone, as now. The tube path and the `Holder` labels are unchanged.
- S7 (2026-10-19) The rest, quoted: "below the arm (as seen when the arm is pointed forward). This position should never block anything since it is on the outside and a gun longer does not cause any problem (can point out past the elbow ...). The direction of the gun would be pointing forward, the hinge (at roughly the middle of the forearm) does a simple rotation to place the gun into the open hand from below." Clarified: "Pinky side ... moving the gun in a circular motion in the plane of Elle and Speiche (so downwards when arm is stretched out front, thumb upwards). There shall be no clipping with the hand ... the grip is at the rear end of the sidearm, pointing down (which it always should)."
- S8 (2026-10-19) Seating: the gun rises beside the open palm, offset from its grip by the gun's overlap with the palm plus 2 mm. At the top it slides that distance sideways onto the grip, then the hand closes. No clipping on any side arm. The draw's 20 ms split as reach 10, swing 6, seat 2, close 2.
- S9 (2026-10-19) Obstacles: the drawn helmet in every phase, and a first-person view rule for the rest.
- S10 (2026-10-19) Strap and hinge: adapted to the mechanism, steel grey, "small and unobtrusive".
- S11 (2026-10-19) The snap is judged from sub-tick scene-viewer shots: `--at` renders any millisecond (landed on the branch).
- S12 (2026-10-19, third design) **The rest is a rule; the pin is computed.** The rested gun lies snug under the forearm: its front 5 mm behind the wrist, its top 5 mm below the drawn forearm's thickest radius. The pin sits on the pinky side just outside the drawn forearm, wherever the link carries the in-hand gun to that rest. For a pistol that is about mid-forearm, with a swing of about 200° under the arm. There is no search and there are no tuned rows.
- S13 (2026-10-19) **Tube transit is reported, not asserted.** In every case (rest, draw, put-away), a side-arm or strap sample inside a numbered-slot gun box while that gun is mid tube switch (switch progress strictly inside (0, 1)) is reported, logged, and does not block. Settled and stowed guns, the body, the head, the hands and the view stay asserted.
- S14 (2026-10-19) **Steep pitches stop.** The draw's reach gets the turning hand blend the put-away has. If `k_limits` or `k_uneven` entries remain at pitch ≥ 60 after that, the coder stops and reports (stop condition 2).
- Inherited: D-5-2 (relative speed rule), D-5-3 (test-time promises only, joint-limit table with greenlight, no runtime check).

## Why the second design dangled

The link attaches at the gun's rear bottom edge, which sits near the wrist when the gun is in hand. A pin about 150 mm behind the wrist and 55 mm below the axis, turning about 200° under the arm, rests a pistol snug under the forearm. The searched rows instead ran to the range edges (`pivot_back` 200, `pivot_below` 115–120). About 975 of the 1143 entries deeper than 5 mm were the rested gun or strap against an impaler S/M in tube transit, and the descent pushed the gun away from the arm to dodge them. S12 removes the freedom the descent abused. S13 removes the cases that drove it.

## Planner decisions for this plan

Notation for the right arm `arm` (`W` the wrist, `E` the elbow):
- Forearm frame: `f_a = unit(W − E)`; `u_a` is `arm.hand_up` made orthogonal to `f_a` and normalised; `t_a = cross(u_a, f_a)` is the thumb side across the forearm, so `−t_a` is the pinky side ("below" with the thumb up).
- Hand frame: `f_h = arm.hand_forward`, `u_h = arm.hand_up`, `t_h = cross(u_h, f_h)`. This is the in-hand gun's `up`. The palm faces `−u_h`.
- `dot(u_h, t_a) = 0` exactly: `t_a` is normal to `span(f_a, u_a)`, which contains `u_h`.
- `r_f = max(forearm_radius.start, forearm_radius.end) + drawnInflation(k_forearm, inflation)` of `suitGeometry(suit).body_proportions`. That is the drawn forearm's thickest radius: light 50, medium 66, heavy 88 mm.

- N1 **The link lives in the hand frame.** It turns about `k = −u_h`, so a swing never changes any gun point's `u_h` coordinate. Hence at seat 0 the gun clears the open hand's slab by `k_sidearm_seat_gap` at every angle: `handPose`'s open digits lie within the palm slab. This replaces the branch's `u_a` frame, in which a bent wrist let the gun drift into the hand (the thumper's and shotgun's `k_gun_hand` at swing progress 0.70–0.78). With a straight wrist both frames coincide, so the turn is in the plane of ulna and radius (S7).
  - `B`: the in-hand box, as on the branch. Axes `forward = f_h`, `right = u_h`, `up = t_h`; half extents `weaponFrameVec(weaponFoldedHalfExtents(w))`; centred so that `gripPalmPoint(B, w, suit, k_right) == palmCenter(suit, arm)`.
  - `δ_w = sidearmSeatOffset(w)`, unchanged: `weaponFoldedHalfExtents(w).right − k_weapon_trigger_half_extents.right + k_sidearm_seat_gap`.
  - `A0`: the centre of `B`'s bottom face's rear edge. `A0' = A0 − u_h·δ_w` (seat 0).
  - Rest translation `D = a·f_h + b·t_h`, the unique solution of the two rest equalities (S12, rule `ρ`):
    - front: `max_c dot(c − W, f_a) + dot(D, f_a) = −ρ.behind_wrist`;
    - top: `max_c dot(c − W, t_a) + dot(D, t_a) = −(r_f + ρ.under_forearm)`;
    - `c` runs over the 8 corners of `B` translated by `−u_h·δ_w`. The 2×2 system has matrix `[[dot(f_h, f_a), dot(t_h, f_a)], [dot(f_h, t_a), dot(t_h, t_a)]]`, with determinant `det`.
  - `Ar = A0' + D`.
  - Pin at seat 0, `H = A0' + D/2 + n·h`:
    - `n = ±unit(cross(u_h, D))`, with the sign that makes `dot(n, t_a) < 0`;
    - `h` is chosen so that `dot(H − W, t_a) = −(r_f + k_sidearm_hinge_radius)`. The pin sphere then just touches the drawn forearm's thickest radius line, on the pinky side.
  - Pin at seat 1: `P = H + u_h·δ_w`. It is at the same `t_a` depth, because `dot(u_h, t_a) = 0`.
  - `Θ` (the rest angle) in `[0, 2π)`: the angle by which the rotation about `k` (positive turns `f_h` toward `−t_h`) takes `A0' − H` to `Ar − H`.
  - Link state `{swing σ ∈ [0, 1], seat s ∈ [0, 1]}`:
    - `hinge = P − u_h·δ_w·(1 − s)` and `A = hinge + R_k(σ·Θ)(A0 − P)`;
    - `gun` is `B` translated by `A − A0`;
    - `{0, 1}` is `B`, and `{1, 0}` is `B` translated by `D` (the rest).
  - Everything is recomputed from `arm` each call, so the rest is snug in every pose the arm takes (ready, every hold, every switch).
- N2 **The rest rides the forearm and the hand's orientation.** With the thumb up (a gun held) it hangs under the forearm, muzzle forward, front just behind the wrist. Its rear passes the elbow on light by about 50 mm (accepted, S7). In the ready pose (melee current: palm down, thumb inward) it lies along the outer side of the forearm.
- N3 **Hands** (kept from the branch): `HumanArmPose::open_share`, `blendedDigitCurl`, `handPose(.., open_share)`. During the reach the right hand keeps `R0`'s grip, then switches to `k_trigger` at the reach end, where it is fully open.
- N3a **Hand-over to the hold** (kept): while `t_d < 1` the drawn box is the link gun; at `t_d = 1` it is `heldWeaponPose` exactly. `k_handover` stays reported.
- N4 **Schedules** (bounds kept from the branch; the angle is now a share). Each phase is eased with `armReadyEase`.
  - Draw (`t_d = slotSwitchProgress`, 20 ms):
    - reach `[0, 1/2]`: `{1, 0}`, the hand `R0 → grip(B)`, `open_share` 0 → 1;
    - swing `[1/2, 4/5]`: σ 1 → 0, s 0;
    - seat `[4/5, 9/10]`: s 0 → 1;
    - close `[9/10, 1]`: `open_share` 1 → 0.
  - Put-away (`t_s = slotStowProgress`, 150 ms):
    - open `[0, 1/15]`: `{0, 1}`, the hand on `grip(B')`, `open_share` 0 → 1;
    - unseat `[1/15, 2/15]`: s 1 → 0;
    - swing back `[2/15, 1/3]`: σ 0 → 1;
    - the hand leaves `grip(B')` at 2/15 by `detail::slerpedHand` and arrives at `e` (as on the branch).
  - An interrupted switch restarts from its schedule's start (an accepted jump).
- N5 **The reach turns, it does not lerp (S14).** The draw's reach target is `detail::slerpedHand(start, T_right, armReadyEase(t_d / (1/2)), K.right)`, with grip `start.grip` while `t_d < 1/2`. That is the side vector the put-away passes. It replaces `blend(start, T_right, ..)`. The put-away's slerp stays.
- N6 **Strap and hinge draw** (kept from the branch): one oriented box from `hinge` to `A`, section 12 × 4 mm, its flat normal `k` made orthogonal to the strap; a sphere of radius 6 mm at `hinge`; `k_sidearm_harness_color`. At rest the strap runs from the pin through the rested gun's body to its rear bottom edge, so it is mostly hidden; this is accepted.
- N7 (kept from the branch) On a side-arm draw from a tube gun, the outgoing-tube rule's right-hand part is skipped. Its left-hand part stands.
- N8 **Clearance model** (kept from the branch, three changes):
  - The model takes the rest rule (`ρ`) instead of a harness row, and builds the link with `sidearmLink(suit, w, arm, ρ)`.
  - New reported kind `k_gun_transit` (S13). In a sample where a numbered slot is mid tube switch (`tubeSwitchPoses`' `incoming` or `outgoing` engaged, that slot's progress strictly inside (0, 1)), a gun or strap sample inside that slot's posed box is `k_gun_transit` instead of `k_gun_gun` or `k_strap`. Every other partner stays asserted.
  - Its link states use the share form: `sidearmDrawHarness(t)`, `sidearmPutAwayHarness(t)`, and the rest `{1, 0}`.
- N9 **Rest-rule fallback without stopping.** `k_sidearm_rest` ships as `{5 mm, 5 mm}`. If asserted entries remain with it, the coder evaluates the pairs `(behind_wrist, under_forearm)` in {5, 10, 15, 20} mm², in order of their sum and then of `behind_wrist`. The first pair with zero asserted entries on every suit ships. If none clears, `{5, 5}` ships and stop condition 1 applies.
- N10 **The tool reports; it does not search.** `search --sidearm [--suit S] [--verbose]` prints per suit `<suit>: <a> asserted, <r> reported, <s> s`. Then it prints one line per side arm with the link on the settled side-arm hold at pitch 0: `  <sidearm> pin_back <mm> pin_below <mm> rest <deg>`, with `pin_back = −dot(P − W, f_a)`, `pin_below = −dot(P − W, t_a)` and `rest = Θ` in degrees, each `%.0f`. With `--verbose` it prints every violation as on the branch. `sidearm_search.*` is deleted.

## Goal

The side arm visibly hangs snug under the right forearm, muzzle forward, on a small steel link from about mid-forearm. Drawing it follows the developer's sequence: the arm comes forward and the hand opens; the gun swings down, forward and up, level, beside the open palm; it slides onto the grip and the hand closes. Putting it away is the reverse. At full speed it stays the instant 20 ms snap ("always ready"); in slow motion it reads as a mechanism. The gun never clips the hand, the arms, the body, the helmet, a settled or stowed gun, or the first-person view's centre.

## Scope

- In:
  - `unbound/modelling/suit/sidearm_harness.hpp` rewritten: `SidearmRestRule`, `k_sidearm_rest`; seat gap, strap section and hinge radius kept. `SidearmHarness`, `sidearmHarnessAdmissible`, `k_sidearm_harness_rows` and `sidearmHarness` are deleted.
  - In `human_arm_pose.hpp`:
    - `SidearmLink` and `sidearmLink` (N1);
    - `sidearmHarnessPose` in the hand frame, with both overloads;
    - `SidearmHarnessState {swing, seat}`, and `sidearmDrawHarness(t)` / `sidearmPutAwayHarness(t)` without the rest argument;
    - `sidearmRestAngle` deleted;
    - the draw's reach slerp (N5).
  - `weapon_motion.hpp` callers: `sidearmHarnessState`, `idleWeaponPose`, `weaponBoxPoses`.
  - `sidearm_model`: the rule parameter and `k_gun_transit`.
  - The tool report (N10); `sidearm_search.*` and its tests deleted.
  - The A3 test per suit; the scene script re-run.
  - Issues:
    - delete high-26-10-19-07 (branch) and low-26-10-12-10;
    - trim 26-09-19-12: item (d) and the first sentence of (b);
    - the branch's trims stand: 26-10-13-02 (f), 26-09-16-02 (f), nit-26-09-15-09 (b)'s side-arm clause, 26-10-18-12 (a)'s model line.
- Out:
  - Any sim value (S2), the hold table, `firingWeaponPose`, `heldWeaponPose`, fire points.
  - Tube paths and keys, the left hand's tube rules.
  - The melee rest (`detail::forearmRestPose`, melee-only).
  - Side arms in the utility arm (S4). A side-arm weapon on a small or medium carrier stays tube-stowed.
  - The 2D view's strap.
  - Rendering every viewer tick (26-09-19-12 (a), (c)).
  - Moving the side arm out of a tube gun's way during a switch (S13 reports it instead).

## Current state

On the branch (green, 425 tests; `.handover/sidearm-snap.md` is stale and describes the first design):
- The second design is implemented as planned:
  - `unbound/modelling/suit/sidearm_harness.hpp`: `SidearmHarness {pivot_back, pivot_below, rest_angle}` with the searched rows (light 200/120/185, medium 200/115/180, heavy 180/120/180); `StrapSection`, `k_sidearm_seat_gap`, `k_sidearm_strap_section`, `k_sidearm_hinge_radius`; `\todo ISSUE 26-10-19-07`.
  - `src/unbound/animation/human_arm_pose.hpp`:
    - `SidearmHarnessState {angle, seat}`, `sidearmSeatOffset(w)`, `SidearmHarnessPose`, `sidearmHarnessPose(suit, w, arm, hs[, harness])` (pin in the `u_a` frame);
    - `sidearmRestAngle`;
    - the bound constants `k_sidearm_reach_end` … `k_sidearm_swing_back_end`;
    - `sidearmDrawHarness(rest, t)`, `sidearmPutAwayHarness(rest, t)`, `sidearmDrawOpenShare`, `sidearmPutAwayOpenShare`;
    - `detail::slerpedHand`, used by the put-away only; the reach uses `blend` (around line 1620);
    - N7.
  - `src/unbound/animation/weapon_motion.hpp`: `sidearmHarnessState` (uses `sidearmRestAngle`), `idleWeaponPose` and `weaponBoxPoses` side-arm branches.
  - `src/unbound/render/entity_effects.hpp/.cpp`: `SidearmHarnessDraw`, `sidearmHarnessDraw`, `addSidearmHarness`; `k_sidearm_harness_color` in `entity_visual_tuning.hpp`.
  - `src/unbound/animation/sidearm_model.hpp/.cpp`: `sidearmViolations(table, harness, suit)` with the kinds `k_gun_body` … `k_gun_tube`.
  - `tools/arm_layout/sidearm_search.hpp/.cpp` (`:sidearm_search`), `search_main.cpp` `runSidearm`.
  - The scene viewer's sub-tick shots (`sceneShotsInTick`, `<m>.png`); `tools/scene_viewer/scenes/sidearm_a_snap.sh`.
  - Tests: `sidearm_harness_pose_test.cc`, `sidearm_model_test.cc`, `weapon_motion_test.cc`, `hand_pose_test.cc`, `human_arm_pose_test.cc`, `large_arm_pose_test.cc`, and the search's tests in `tools/arm_layout`.
- The search log is `.handover/sidearm-snap-search-run-2.txt`: 529 / 636 / 658 asserted. The groups by (case, partner, kind) are under "Why the second design dangled". The ~170 entries deeper than 5 mm without an impaler partner are:
  - `k_uneven` in the draw's reach (t 0.30, up to 18) and the put-away's hand blend (t 0.48, up to 9.6), at pitch ≥ 60;
  - `k_limits` at pitch 75 and 89 (reach t 0.25–0.30; put-away t 0.35–0.40);
  - `k_gun_hand` in the swing (thumper up to 12 mm, shotgun 4 mm);
  - `k_gun_body` and `k_strap` at swing t 0.68–0.70 (up to 66 mm, every side arm, one pitch per suit).
- Elsewhere:
  - `suitGeometry(suit).body_proportions` (`forearm_radius` light 40 → 28, medium 46 → 32, heavy 58 → 38; `inflation` 20, 40, 60);
  - `drawnInflation(kind, inflation)` in `unbound/modelling/suit/body.hpp` (`inflation / 2` for the forearm);
  - `handPose`'s `k_open` contract: every digit within `|up| ≤ t` of the palm centre, inside the palm slab.

## Design

### 1. Data (`unbound/modelling/suit/sidearm_harness.hpp`, rewritten)

- `SidearmRestRule { MilliMeterI32 behind_wrist; MilliMeterI32 under_forearm; }` and `k_sidearm_rest = {5 mm, 5 mm}` (S12; N9 may raise either to 20 mm).
- `k_sidearm_seat_gap`, `StrapSection`, `k_sidearm_strap_section`, `k_sidearm_hinge_radius` are unchanged.
- Delete `SidearmHarness`, `sidearmHarnessAdmissible`, `k_sidearm_harness_rows`, `sidearmHarness`, their static_asserts and the issue link.
- The file comment describes the rule and the computed pin (N1), not a row.

### 2. Link and pose (`human_arm_pose.hpp`)

- `SidearmLink { Vec3<Length> pin; double rest_angle; }`: `P` and `Θ` of N1.
- `sidearmLink(suit, w, arm, rule = k_sidearm_rest)` per N1.
- `sidearmHarnessPose(suit, w, arm, hs, link)` and `sidearmHarnessPose(suit, w, arm, hs)` (the latter with `sidearmLink(suit, w, arm)`). The strap is as on the branch, with `k = −u_h`.
- `SidearmHarnessState { double swing = 0; double seat = 1; }`.
- `sidearmDrawHarness(t)` and `sidearmPutAwayHarness(t)` return the share form of N4. Delete `sidearmRestAngle`.
- `humanArmPoses`: the reach uses `detail::slerpedHand` (N5); the Doxygen says so.

### 3. Weapon motion (`weapon_motion.hpp`)

- `sidearmHarnessState`: as on the branch with the share form. The draw is `sidearmDrawHarness(t)`, settled is `{0, 1}`, the put-away is `sidearmPutAwayHarness(t_out)`, otherwise `{1, 0}`.
- `idleWeaponPose` (`k_side_arm`): `sidearmHarnessPose(.., humanArmPoses(..).right, {1, 0}).gun`.
- `weaponBoxPoses`: the side-arm branch uses the share form.

### 4. Model (`sidearm_model.hpp/.cpp`)

- `sidearmViolations(table, suit, rule = k_sidearm_rest)`.
- The cases, kinds, sampling and phases are as on the branch, plus `k_gun_transit` (N8), placed before `k_handover` in the enum.
- `sidearmViolationAsserted` is false exactly for `k_gun_transit`, `k_handover` and `k_gun_tube`.

### 5. Tool (`tools/arm_layout`)

- `runSidearm` per N10. Delete `sidearm_search.hpp/.cpp`, the `:sidearm_search` target and its tests.
- `search_main`'s deps lose `:sidearm_search` and `//unbound/modelling:sidearm_harness` if unused (`scripts/unused_deps.py --check`). The usage text says "report".

### 6. Scene script

`sidearm_a_snap.sh` is unchanged except its header. The header states, from N4's ms (the scripted switch at 300 takes effect at 310):
- 310–320 the arm comes forward and the hand opens; the pistol lies snug under the forearm;
- 320–326 it swings down, forward and up beside the palm;
- 326–328 it slides onto the grip;
- 328–330 the hand closes.

Wrong: a gun hanging below the forearm on a long strap at rest, the link stretching, a gun through the fingers.

### Public API sketch

```cpp
// unbound/modelling/suit/sidearm_harness.hpp  (//unbound/modelling:sidearm_harness, leaf)
/// \brief Where the rested side arm lies, relative to the right forearm: its front `behind_wrist`
///   behind the wrist along the forearm, its top `under_forearm` below the drawn forearm's
///   thickest radius on the pinky side. Negative values move it forward or into the forearm (the
///   model's hand-made breaks).
struct SidearmRestRule { MilliMeterI32 behind_wrist; MilliMeterI32 under_forearm;
    constexpr bool operator==(SidearmRestRule const&) const = default; };
/// \brief The shipped rest: 5 mm behind the wrist, 5 mm under the forearm (or the pair the
///   clearance fallback picked, each in {5, 10, 15, 20} mm).
inline constexpr SidearmRestRule k_sidearm_rest{.behind_wrist = 5 * mm, .under_forearm = 5 * mm};
// k_sidearm_seat_gap (2 mm), StrapSection, k_sidearm_strap_section (12 x 4 mm),
// k_sidearm_hinge_radius (6 mm): unchanged.

// src/unbound/animation/human_arm_pose.hpp
/// \brief A side arm's place on its link: `swing` in [0, 1] the link's turn from the in-hand pose
///   (0) to the rest (1), as a share of the link's rest angle; `seat` in [0, 1] how far the link
///   has slid along its pin onto the grip (1 seated, 0 offset beside the palm). In hand `{0, 1}`;
///   at rest `{1, 0}`.
struct SidearmHarnessState { double swing = 0.0; double seat = 1.0;
    constexpr bool operator==(SidearmHarnessState const&) const = default; };

/// \brief (unchanged) How far the side arm `w` rises beside the palm before it seats:
///   `weaponFoldedHalfExtents(w).right - k_weapon_trigger_half_extents.right + k_sidearm_seat_gap`.
///   Pure. \pre `weapon::describe(w).category == k_side_arm`.
[[nodiscard]] Length sidearmSeatOffset(weapon::WeaponType w);

/// \brief The side arm's link on one arm pose: `pin` the pin's centre with the gun seated,
///   `rest_angle` (radians, in [0, 2 pi)) the turn from the in-hand pose to the rest.
struct SidearmLink { Vec3<Length> pin; double rest_angle; };

/// \brief The link that carries the side arm `w` from `suit`'s right hand on `arm` to the rest
///   `rule` describes.
/// \pre `arm`'s hand axes unit and orthogonal; `arm.wrist != arm.elbow`; `arm.hand_up` not
///   parallel to `wrist - elbow`; `weapon::describe(w).category == k_side_arm`; `suit` valid;
///   `det >= 1/4` (below: the hand bent more than about 75 degrees off the forearm; undefined).
/// \detail Frames: forearm `f_a = unit(wrist - elbow)`, `u_a` = `arm.hand_up` made orthogonal to
///   `f_a`, normalised, `t_a = cross(u_a, f_a)` (thumb side; `-t_a` the pinky side); hand `f_h =
///   arm.hand_forward`, `u_h = arm.hand_up`, `t_h = cross(u_h, f_h)`. `r_f = max(forearm_radius.start,
///   forearm_radius.end) + drawnInflation(k_forearm, inflation)` of
///   `suitGeometry(suit).body_proportions`. `B` is the in-hand box of `sidearmHarnessPose`,
///   `delta = sidearmSeatOffset(w)`, `A0` the centre of `B`'s bottom face's rear edge, `A0s = A0 -
///   u_h * delta`.
///   - `D = a f_h + b t_h` solves, with `c` over the 8 corners of `B` translated by `-u_h * delta`:
///     `max_c dot(c - wrist, f_a) + dot(D, f_a) = -rule.behind_wrist` and `max_c dot(c - wrist,
///     t_a) + dot(D, t_a) = -(r_f + rule.under_forearm)`; `det` is the determinant of
///     `[[dot(f_h, f_a), dot(t_h, f_a)], [dot(f_h, t_a), dot(t_h, t_a)]]`.
///   - `n = unit(cross(u_h, D))`, negated when `dot(n, t_a) > 0`; `H = A0s + D / 2 + n h` with `h`
///     such that `dot(H - wrist, t_a) = -(r_f + k_sidearm_hinge_radius)`; `pin = H + u_h * delta`.
///   - `rest_angle`: the angle in [0, 2 pi) of the rotation about `k = -u_h` (positive turns `f_h`
///     toward `-t_h`) that takes `A0s - H` to `A0s + D - H`.
///   Consequences: `dot(pin - wrist, t_a) == -(r_f + k_sidearm_hinge_radius)`; `|A0s - H| == |A0s +
///   D - H|`; `dot(pin - A0, u_h) == 0`; moving `arm` rigidly moves `pin` rigidly and keeps
///   `rest_angle`. Pure, deterministic.
[[nodiscard]] SidearmLink sidearmLink(suit::SuitType suit, weapon::WeaponType w,
    HumanArmPose const& arm, SidearmRestRule const& rule = k_sidearm_rest);

/// \brief The side arm `w` on `link` (overload without it: `sidearmLink(suit, w, arm)`) on `suit`'s
///   right arm `arm` at `hs`.
/// \pre as `sidearmLink` (the overload with `link`: without `det`); `hs.swing`, `hs.seat` in [0, 1].
/// \detail With the hand frame, `B`, `delta`, `A0` as in `sidearmLink` and `k = -u_h`:
///   - `hinge = link.pin - u_h * delta * (1 - hs.seat)`;
///   - `A = hinge + R(A0 - link.pin)`, `R` the rotation by `hs.swing * link.rest_angle` about `k`
///     (`R(v) = v cos + cross(k, v) sin + k dot(k, v) (1 - cos)`);
///   - `gun`: `B` translated by `A - A0` (axes and half extents of `B`);
///   - `strap`: `forward = unit(A - hinge)`, `up` = `k` made orthogonal to `forward`, normalised,
///     `right = cross(forward, up)`, centre `(hinge + A) / 2`, half extents
///     (`k_sidearm_strap_section.width / 2`, `.thickness / 2`, `|A - hinge| / 2`).
///   Consequences: `{0, 1}` gives `gun == B`; with `sidearmLink`'s link, `{1, 0}` gives `B`
///   translated by `sidearmLink`'s `D`, so the gun's corners meet both rest equalities;
///   `|A - hinge| == |A0 - link.pin|` for every `hs`; the gun's axes equal `B`'s for every `hs`;
///   `dot(gun.center - B.center, u_h) == -delta * (1 - hs.seat)` for every `hs`; with the seat
///   fixed, `gun.center` moves on a circle in a plane normal to `u_h`; moving `arm` rigidly moves
///   the result rigidly. Pure.
struct SidearmHarnessPose { WeaponBoxPose gun; WeaponBoxPose strap; Vec3<Length> hinge; };
[[nodiscard]] SidearmHarnessPose sidearmHarnessPose(suit::SuitType suit, weapon::WeaponType w,
    HumanArmPose const& arm, SidearmHarnessState hs, SidearmLink const& link);
[[nodiscard]] SidearmHarnessPose sidearmHarnessPose(suit::SuitType suit, weapon::WeaponType w,
    HumanArmPose const& arm, SidearmHarnessState hs);

// Bound constants unchanged: k_sidearm_reach_end 1/2, k_sidearm_swing_end 4/5,
// k_sidearm_seat_end 9/10, k_sidearm_open_end 1/15, k_sidearm_unseat_end 2/15,
// k_sidearm_swing_back_end = k_tube_in_end (1/3).

/// \brief The link during the draw at progress `t` (`ease = armReadyEase`): `{1, 0}` for `t <=
///   1/2`; `{1 - ease((t - 1/2) / (3/10)), 0}` up to 4/5; `{0, ease((t - 4/5) / (1/10))}` up to
///   9/10; `{0, 1}` after. Continuous; swing non-increasing, seat non-decreasing; zero slope at
///   every bound. Pure.
[[nodiscard]] SidearmHarnessState sidearmDrawHarness(double t);
/// \brief The link during the put-away at progress `t`: `{0, 1}` for `t <= 1/15`; `{0, 1 -
///   ease((t - 1/15) / (1/15))}` up to 2/15; `{ease((t - 2/15) / (1/3 - 2/15)), 0}` up to 1/3;
///   `{1, 0}` after. Continuous; swing non-decreasing, seat non-increasing; zero slope at every
///   bound. Pure.
[[nodiscard]] SidearmHarnessState sidearmPutAwayHarness(double t);
// sidearmDrawOpenShare, sidearmPutAwayOpenShare, detail::slerpedHand: unchanged.

// humanArmPoses (changed \detail): on a side-arm draw with t = slotSwitchProgress < 1/2 the right
//   hand's target is detail::slerpedHand(start, T_right, armReadyEase(t / (1/2)), K.right) with
//   grip start.grip (start: the ready right hand, or grip(O(0), w', right) from a tube gun); from
//   1/2 it is T_right with k_trigger. Everything else as on the branch.

// src/unbound/animation/weapon_motion.hpp
/// \brief The link state of `state`'s side arm (`sidearmSlot`): nullopt without one; current with
///   `t = slotSwitchProgress < 1` -> `sidearmDrawHarness(t)`; current and settled -> `{0, 1}`; the
///   just-left previous slot with `t_out = slotStowProgress < 1` -> `sidearmPutAwayHarness(t_out)`;
///   otherwise `{1, 0}`. Pure. \pre as `weaponBoxPoses`.
[[nodiscard]] std::optional<SidearmHarnessState> sidearmHarnessState(PlayerState const& state,
    AgentPresentation const& presentation, TickPoint now);
// idleWeaponPose (k_side_arm): sidearmHarnessPose(.., right arm of humanArmPoses, {1, 0}).gun.
// weaponBoxPoses (side-arm slot): the link gun at sidearmHarnessState's value while it is not
//   {0, 1} on the current slot; heldWeaponPose when settled.

// src/unbound/render/entity_effects.hpp: SidearmHarnessDraw, sidearmHarnessDraw,
//   addSidearmHarness unchanged in contract (they read sidearmHarnessPose's 4-argument overload).

// src/unbound/animation/sidearm_model.hpp
enum class SidearmViolationKind : U8 { k_gun_body, k_gun_head, k_gun_arm, k_gun_hand, k_gun_gun,
    k_gun_view, k_strap, k_limits, k_limb, k_reach, k_uneven, k_long, k_gun_transit, k_handover,
    k_gun_tube };
/// \brief (changed) Every violation of the side arm on links built by `sidearmLink(suit, w, arm,
///   rule)` over the branch's rest, draw and put-away cases. Link states: rest `{1, 0}`, draw
///   `sidearmDrawHarness(t)`, put-away `sidearmPutAwayHarness(t)`. Kinds as on the branch, and:
///   `k_gun_transit` (reported): in a sample where a numbered slot's box is `tubeSwitchPoses`'
///   `incoming` or `outgoing` and that switch's progress is strictly inside (0, 1), a gun sample
///   strictly inside that box, or a strap sample strictly inside it; such a sample gives no
///   `k_gun_gun` or `k_strap` entry for that box. Every other numbered-slot box keeps `k_gun_gun`
///   and `k_strap`. Sorted; one entry per (case, partner, sidearm, pitch, kind), the worst. Pure,
///   deterministic.
/// \pre `table.suit == suit`; `suit` valid.
[[nodiscard]] std::vector<SidearmViolation> sidearmViolations(JointLimitTable const& table,
    suit::SuitType suit, SidearmRestRule const& rule = k_sidearm_rest);
/// \brief false exactly for `k_gun_transit`, `k_handover` and `k_gun_tube`. Pure.
[[nodiscard]] constexpr bool sidearmViolationAsserted(SidearmViolation const& v);
```

## Acceptance criteria

For every suit, every side-arm weapon on the side-arm carrier, and every pitch of `k_arm_ready_pitches`:

- A1 The rest is S12's rule (`k_sidearm_rest`, or the N9 pair). No tuned link row and no search remain.
- A2 The schedules are N4's at every bound (share form). At draw 1, the right arm is `settledHoldArms`' right arm with `open_share` 0 and the box is `heldWeaponPose`.
- A3 Every asserted `sidearmViolations(table, suit)` entry is absent, guarded by one `size = "large"` test per suit. The `k_gun_transit`, `k_handover` and `k_gun_tube` entries are logged one line each.
- A4 The link is rigid, the gun keeps `B`'s axes, the seat offset runs along `−u_h`, and the rest meets both rest equalities.
- A5 No sim value or kernel hash changes. The 20 ms and 150 ms durations and the snapshot format stay.
- A6 With `open_share` 0 every hand pose equals the pre-branch pose (branch tests stand).
- A7 On a side-arm draw from a tube gun:
  - the tube boxes are `tubeSwitchPoses`';
  - the left palm follows the tube rule's documented targets;
  - `held_arm_model`'s asserted cases and `tube_layout`'s promised gun clearances still pass.
- A8 Issues: high-26-10-19-07 and low-26-10-12-10 are deleted with every code link; 26-09-19-12 loses (d) and the first sentence of (b); the branch's trims stand.
- A9 The scene script runs at 1280×720. In `rest_small` the pistol's top is within 15 mm of the forearm's drawn surface (by eye; no visible gap of a hand's width). Frames 312–328 differ from one another.
- A10 `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

Never pin `k_sidearm_rest`'s values, pin positions, rest angles, colours or the strap section. Pin the relations, the phase bounds (documented) and the seat-offset formula.

- `sidearmLink`, for every suit and side arm, on the ready right arm, the settled side-arm hold's right arm (at pitches −45, 0, 45) and a rigidly rotated copy:
  - `dot(pin − wrist, t_a) == −(r_f + k_sidearm_hinge_radius)` (1e-6 mm); `dot(pin − A0, u_h) == 0`;
  - `rest_angle` in [0, 2π);
  - rigid motion moves `pin` rigidly and keeps `rest_angle`; deterministic;
  - `det ≥ 1/4` holds on every one of these arms (a guard that the precondition is met in practice);
  - a larger `rule.under_forearm` moves the rested gun (via `sidearmHarnessPose` at `{1, 0}`) further toward `−t_a`; a larger `rule.behind_wrist` moves it further toward `−f_a`.
- `sidearmHarnessPose` with the computed link, on the same arms:
  - `{0, 1}`: `gun` equals `B`, and its grip palm point equals `palmCenter` (1e-9 mm);
  - `{1, 0}`: `max_c dot(c − wrist, f_a) == −rule.behind_wrist` and `max_c dot(c − wrist, t_a) == −(r_f + rule.under_forearm)` over the gun's 8 corners (1e-6 mm), for `k_sidearm_rest` and one other rule;
  - the gun's axes equal `B`'s for every `hs`; the strap's are orthonormal and right-handed;
  - `|A − hinge|` is constant over `hs` (1e-6 mm), where `A` is the gun's bottom rear edge centre;
  - `dot(gun.center − B.center, u_h) == −sidearmSeatOffset(w)·(1 − seat)`;
  - with the seat fixed, the gun centre stays on a circle in a plane normal to `u_h`;
  - for the settled hold at pitch 0, the gun centre at `{1/2, 0}` lies further toward `−t_a` than at both `{0, 0}` and `{1, 0}` (the swing passes under the arm).
  - Precondition violations are undefined: not tested.
- `sidearmDrawHarness`, `sidearmPutAwayHarness`: values at and outside every bound; monotone within each phase; zero slope at the bounds (finite difference); values in [0, 1].
- `humanArmPoses`, `weaponBoxPoses`:
  - A2 at the bounds;
  - the branch's continuity bound at every phase bound;
  - on a draw from melee at pitch 89, the right hand's forward never turns by more than 10° per 1/100 of progress in `[0, 1/2]` (as the put-away's test);
  - A7's relations.
- `sidearmHarnessState`, `idleWeaponPose`, `sidearmHarnessDraw`: as on the branch, with `{1, 0}` for the rest.
- `sidearmViolations`:
  - A3 per suit with `k_sidearm_rest` (`size = "large"`);
  - hand-made breaks: `{behind_wrist = −150 mm, under_forearm = 5 mm}` gives a `k_gun_hand` or `k_gun_gun` entry on the settled-`S` rest; `{5 mm, −60 mm}` gives a `k_gun_arm` entry;
  - `k_gun_transit` appears only in samples with a tube switch strictly in progress;
  - sorted, deterministic; `sidearmViolationAsserted` false exactly for the three reported kinds.
- Smoke (as on the branch): draw and put away from and to the melee slot and a small gun, sampling every 2 ms. Every box is finite. While the side arm is not settled, its box equals the link gun of `sidearmHarnessState`.
- Must not be tested: rule values, pin numbers, rest angles, reported depths, colours, the tool's printout.

## Playtest steps

Each suit, 1280×720, third person (side, front) and first person, `./play` local. Loadout: pistol and a small gun. Slow to 5 % with Keypad − (`bind_time_slower`; Keypad * resets, Keypad / pauses), then watch at full speed.

1. With the small gun drawn, look at the right forearm.
   - Correct: the pistol lies snug under the forearm, muzzle forward and just behind the wrist, with a small grey pin at about mid-forearm. It does not cross the held gun, the tubes or the helmet. In first person it is out of the view's centre.
   - Wrong: the pistol hanging a hand's width or more below the arm.
2. From the melee slot, draw the pistol (slowed).
   - Correct: the arm comes forward and the hand opens. The pistol swings down, forward and up beside the palm, slides onto the grip, and the hand closes.
   - At full speed: an instant snap, no visible pop.
   - Wrong: the pistol through the fingers or the forearm; the link stretching; the hand closing before the pistol is seated.
3. From the small gun, draw the pistol (slowed).
   - Correct: the right hand leaves the small gun at once and runs step 2. The left hand takes the small gun to the left tube, as before. A brief touch between the pistol and the small gun on its way to the tube is accepted (S13).
4. Put the pistol away to the small gun (slowed), at pitch 0 and looking straight up.
   - Correct: the hand opens, the pistol slides off the grip and swings back under the forearm, and the hand turns smoothly to take the incoming gun. Drawing at pitch 89: the hand turns, it does not flip.
5. Fire right after drawing (full speed; then F5 freelook from the side, slowed).
   - Correct: the first shot leaves the drawn pistol's muzzle.
6. Repeat 1–2 with the shotgun, the thumper and the ball launcher.
   - Correct: each rests snug under the forearm, and the offset beside the palm reads as a slide, not a jump.

## Sequencing

On the branch. Each step builds and passes on its own.

1. **Rule and link.** Rewrite `sidearm_harness.hpp` (§1). Add `SidearmLink` and `sidearmLink`; move `sidearmHarnessPose` to the hand frame with the link overload. Change `SidearmHarnessState` to `{swing, seat}` and the two schedules to the share form, and delete `sidearmRestAngle`. Update every caller (`weapon_motion.hpp`, `entity_effects.cpp`, `sidearm_model.cpp`). `sidearmViolations` takes the rule now; `k_gun_transit` comes in step 3. Make `runSidearm` the N10 report, and delete `sidearm_search.*`, its target and its tests. Rewrite `sidearm_harness_pose_test.cc` to the contract and adapt `weapon_motion_test.cc` and `sidearm_model_test.cc` (the breaks use rules).
2. **Reach slerp.** N5 in `humanArmPoses`, its Doxygen and the pitch-89 draw test.
3. **Transit kind.** `k_gun_transit` in the model; `sidearmViolationAsserted`; its tests.
4. **Measure.** Run `bazel run -c opt //tools/arm_layout:search -- --sidearm --verbose` and keep the log in `.handover/sidearm-snap-report.txt`. If asserted entries remain, apply N9 and record the pair in `k_sidearm_rest`. Add the A3 test per suit. Re-run the `held_arm_model` and `tube_layout` tests. Replace `.handover/sidearm-snap.md` with the current state.
5. **Issues and picture.** A8: delete high-26-10-19-07 and its links. Update the script header (§6), re-run `sidearm_a_snap.sh`, and check A9.

Not parallel with any plan touching `src/unbound/animation/{human_arm_pose,hand_pose,weapon_motion,tube_switch,sidearm_model}`, `render/entity_effects.*`, `unbound/modelling/suit/`, `tools/arm_layout` or `tools/scene_viewer`.

Stop conditions:
- (1) Asserted entries remain after N9 (other than those of condition 2). Ship `{5, 5}`, keep issue 26-10-19-07 with the counts grouped by (case, partner, kind), and report.
- (2) `k_limits` or `k_uneven` entries remain at pitch ≥ 60 after N5 (S14). Report them with their phase and progress.
- (3) `k_handover` exceeds 20 mm or 20°. Report it.
- (4) A `held_arm_model` or `tube_layout` test fails (A7). Report the case.
- (5) The `det ≥ 1/4` guard fails on any tested arm. Report the arm; do not widen the precondition.
- (6) Any other test outside this plan's families fails.

## Out of scope / follow-ups

- Side arms in the utility arm's end effector (S4).
- Tucking the side arm out of a tube gun's way during a switch (S13's reported entries are the measure).
- A sound cue for the snap.
- A modelled link and pin mesh (two bars, a real pin).
- Measuring trunk and legs against the drawn body (issue 26-10-18-12).
- Rendering every viewer tick (26-09-19-12 (a), (c)).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: the sequence; 20 and 150 ms; pinky side, plane of ulna and radius, gun level; seat offset = overlap + 2 mm; the 10/6/2/2 split; steel grey; the rest 5 mm behind the wrist and 5 mm under the forearm; tube transit reported; steep-pitch stop;
  - engineering: the pin depth (hinge radius outside `r_f`), the hand frame for the turn, the N9 grid {5..20} mm, `det ≥ 1/4`, the 10°-per-1/100 bound, A9's 15 mm by eye; the branch's model thresholds;
  - inherited: `armReadyEase`, R5, `k_arm_ready_pitches`, `k_tube_in_end`, `k_weapon_trigger_half_extents`, `drawnInflation`.
- [x] No new dependency edge: `:human_arm` already includes `body.hpp`, `suit_geometry.hpp` and `sidearm_harness.hpp`; `tools/arm_layout` loses `:sidearm_search`.
- [x] Simulation invariants hold: presentation and tools only; no sim reader of any new symbol.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner:
- Whether zero asserted entries remain on every suit. The pin estimate (about 150 mm back, about 55 mm below, about 200°) is hand arithmetic for the light pistol, not a model run. Two groups may survive: the `k_gun_body` / `k_strap` entries at swing t 0.68–0.70 (the swing's lowest point, one pitch per suit), and the rested gun against the body while the forearm comes in during a tube switch (S13 does not cover the body). Stop condition 1 catches both.
- Whether the slerp alone clears the steep-pitch `k_limits` (stop condition 2).
- Whether the light suit's rear overhang past the elbow (about 50 mm for the pistol and shotgun) meets the upper arm at high elbow bend (`k_gun_arm` would say).
- The strap's pixel width at 1080p.
