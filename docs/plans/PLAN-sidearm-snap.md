# PLAN-sidearm-snap: the side arm rests under the right forearm on a hinged link from mid-forearm; it swings forward and up, level, into the open hand, seats sideways onto the grip and the hand closes (and back), all within the existing 20 ms draw

Status: parked (second re-plan with the planner: the searched link rows still leave asserted clashes, mostly against a held impaler S/M, and sit at the range edges). The coder continues on branch `worktree-agent-a3a8267f0b23c458c` (worktree `.claude/worktrees/agent-a3a8267f0b23c458c`), merging main first. The rigid wrist flip of the parked revision is replaced (S7). Kept from the branch: hands (`open_share`, `blendedDigitCurl`), the draw and put-away scaffolding in `weaponBoxPoses` and `humanArmPoses`, N7, the melee-only forearm rest, the model and search skeletons, the render hook, the issue trims. Rewritten: the harness row, the pose, the schedules, the model's kinds, the search's parameters, the strap draw, the scene script. New: sub-tick scene-viewer shots.
High pair: no (presentation only; the geometry is decided below, the search tunes three numbers)
Backlog source: the player-model redesign draft, "Step 5" ("the correct animation of the real arms ..."). That file has left `docs/backlog/`, so the developer's design below is the source. Plan 5e, the last of step 5.
Concept sources: `guidance/unbound - armors - public summary.csv` row ",side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time"; `guidance/unbound - weapons - public summary.csv` row ",general,"in this category there are quite some unique choices, ...; side arms are mounted to the right arm, always ready"". No `guidance/deviation-*.md` touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions

- S1 (2026-10-05) The sequence, quoted: "the arm animation is simply moving the arm forward, open the hand, weapon snaps in, close hand, done."
- S2 (2026-10-05) "Keep 15 ms, slow-mo only." The side-arm draw keeps its sim duration as `slotSwitchDuration` gives it: the suit's 150 ms / `k_sidearm_switch_divisor` (10), rounded up to the 10 ms granule, so **20 ms** on every suit. The put-away is the suit's 150 ms. No sim change.
- S4 (2026-10-05) Side arms in the utility arm's end effector come later; not here.
- S5 (2026-10-19) Drawing the side arm from a tube-stowed gun: **the right hand lets go of the outgoing tube gun at once**. The left hand carries the gun alone, as now; the tube path and `Holder` labels are unchanged.
- S7 (2026-10-19, replaces S3 "top of forearm, flip about wrist") The rest, quoted: "below the arm (as seen when the arm is pointed forward). This position should never block anything since it is on the outside and a gun longer does not cause any problem (can point out past the elbow ...). The direction of the gun would be pointing forward, the hinge (at roughly the middle of the forearm) does a simple rotation to place the gun into the open hand from below." Clarified: "Pinky side ... if the gun remains facing forward and the hinge is in the middle of the arm, moving the gun in a circular motion in the plane of Elle and Speiche (so downwards when arm is stretched out front, thumb upwards). There shall be no clipping with the hand ... the grip is at the rear end of the sidearm, pointing down (which it always should)."
- S8 (2026-10-19) Seating: the gun rises beside the open palm, offset from its grip by the gun's overlap with the palm plus 2 mm. At the top it slides that distance sideways onto the grip, then the hand closes. No clipping on any side arm. The draw's 20 ms are: reach 10, swing 6, seat 2, close 2.
- S9 (2026-10-19) Obstacles: the drawn helmet in every phase, and a first-person view rule for the rest.
- S10 (2026-10-19) Strap and hinge: adapted to the new mechanism, steel grey, "small and unobtrusive".
- S11 (2026-10-19) The snap is judged from sub-tick scene-viewer shots: `--at` renders any millisecond.
- Inherited: D-5-2 (relative speed rule), D-5-3 (test-time promises only, joint-limit table with greenlight, no runtime check).

## Planner decisions for this plan

Notation, right arm `arm`: `E` elbow, `W` wrist; the forearm frame `f_a = unit(W − E)`, `u_a` = `arm.hand_up` made orthogonal to `f_a` and normalised, `t_a = cross(u_a, f_a)` (the thumb side across the forearm; `−t_a` is the pinky side, "below" with the thumb up). The plane of ulna and radius is `span(f_a, t_a)`. The palm faces `−u_a`.

- N1 **One hinged parallel link.** The gun keeps the in-hand orientation at every angle; only its position moves.
  - `B_hand` (as on the branch): the side arm's box with `forward = hand_forward`, `right = hand_up`, `up = cross(right, forward)`, half extents `weaponFrameVec(weaponFoldedHalfExtents(w))`, placed so `gripPalmPoint(B_hand, w, suit, k_right) == palmCenter(suit, arm)`. Its trigger box (the grip) hangs from the bottom face at the rear, pointing down (`−up`, the pinky side).
  - Pin `H0 = W − f_a·pivot_back − t_a·pivot_below` (on the pinky side, `pivot_back` behind the wrist along the forearm). Pin axis `k = −u_a`, normal to the ulna–radius plane, so a positive angle turns `f_a` toward `−t_a` (down).
  - Attach point `A_hand`: the centre of `B_hand`'s bottom face's rear edge, `B.center − B.up·B.half.y − B.forward·B.half.z`.
  - Seat offset `δ_w = weaponFoldedHalfExtents(w).right − k_weapon_trigger_half_extents.right + k_sidearm_seat_gap` (2 mm). The palm's inner face lies on the trigger box's side face, so shifted by `δ_w` toward the palm side the whole envelope clears the palm slab by 2 mm. Pistol 11, shotgun 23, thumper 62, ball launcher 127 mm.
  - At angle `φ` and seat share `s` (both from the schedule): the pin end `H(s) = H0 − u_a·δ_w·(1 − s)` (the link slides along its pin), the attach point `A = H(s) + R_k(φ)(A_hand − H0)`, and the gun is `B_hand` translated by `A − A_hand`. `(φ, s) = (0, 1)` is `B_hand` itself; `(Θ, 0)` is the rest, with `Θ = rest_angle`.
  - `|A − H(s)| = |A_hand − H0|` at every `(φ, s)`: the link is rigid.
  - Searched per suit: `pivot_back`, `pivot_below`, `rest_angle`.
- N2 **The rest rides the forearm and the hand's orientation.** With the thumb up (a gun held) it hangs under the forearm, muzzle forward. In the ready pose (melee current: palm down, thumb inward) it sits on the outer side of the forearm. It follows the arm in every hold.
- N3 **Hands** (kept from the branch): `HumanArmPose::open_share`, `blendedDigitCurl`, `handPose(.., open_share)`. During the draw's reach the right hand keeps `R0`'s grip and switches to the side arm's grip (`k_trigger`) at the reach end, where it is fully open. So the curl never pops.
- N3a **Hand-over to the hold.** While `t_d < 1` the drawn box is the link gun. At `t_d = 1` it is `heldWeaponPose` exactly, as today. Fire points and the hold table are untouched. The step between `B_hand` on the settled right arm and `heldWeaponPose` is reported as `k_handover`; the branch's run measured it below 5 mm / 5° on every suit.
- N4 **Schedules.** Each phase is eased with `armReadyEase`. Bounds are fractions of the side arm's own progress; the ms figures are for the 20 ms draw and the 150 ms put-away.
  - Draw (`t_d = slotSwitchProgress`):
    - reach `[0, 1/2]` (0–10 ms): hand `R0 → grip(B)`, `open_share` 0 → 1, gun at `(Θ, 0)`;
    - swing `[1/2, 4/5]` (10–16 ms): `φ` Θ → 0, `s = 0`;
    - seat `[4/5, 9/10]` (16–18 ms): `s` 0 → 1;
    - close `[9/10, 1]` (18–20 ms): `open_share` 1 → 0;
    - at 1 the right arm is `settledHoldArms`' right arm exactly and the box is `heldWeaponPose`.
  - Put-away (`t_s = slotStowProgress`):
    - open `[0, 1/15]` (0–10 ms): `open_share` 0 → 1, hand on `grip(B')`, `(0, 1)`;
    - unseat `[1/15, 2/15]` (10–20 ms): `s` 1 → 0;
    - swing back `[2/15, 1/3]` (20–50 ms): `φ` 0 → Θ.
    - The hand stays on `grip(B')` until `r = 2/15`, then blends to its incoming target `T_in` and arrives at `e`. `e = k_tube_in_end` for an incoming tube gun, else 1. It closes over the last fifth of the blend, as on the branch.
  - Engineering: the order and the 10/6/2/2 ms split are the developer's (S1, S8). The put-away's split mirrors the draw's at the slower stow; the swing back ends at `k_tube_in_end`, so the gun is down before the hand takes an incoming tube gun.
  - An interrupted switch restarts from its schedule's start, as on the tubes (an accepted jump).
- N5 **The put-away hand turns, it does not lerp.** The right hand's blend from `grip(B')` to `T_in` uses `detail::slerpedHand`. The palm is linear; `forward` is `slerpUnit(a.forward, b.forward, s, side)`; `up` is `slerpUnit(a.up, b.up, s, side)` made orthogonal to that forward (fallback `levelUp(forward, side)`); the grip is as in `blendedHand`. `blendedHand` passes a near-zero forward at pitch ≥ 75° on a put-away to a tube gun and flips the hand. No other caller changes.
- N6 **Strap and hinge draw (S10).**
  - The strap is one oriented box from `H(s)` to `A`, section `k_sidearm_strap_section` 12 × 4 mm. Its flat normal is the pin axis made orthogonal to the strap's forward.
  - The hinge is a sphere of radius `k_sidearm_hinge_radius` 6 mm at `H(s)`.
  - Both use `k_sidearm_harness_color` (light steel grey `{0.62, 0.64, 0.67, 1}`), distinct from the dark body and the gold guns.
  - They draw whenever the side-arm carrier's slot is occupied, in every 3D suit model, for remote agents and the ego, first person included. With the gun seated, most of the strap lies inside the wrist and hand by design.
  - Engineering: 12 × 4 and 6 are about 3 px at 1280×720 at the default third-person distance (the parked 8 × 3 read as 1–2 px).
- N7 **The right hand on a side-arm draw from a tube gun (S5)**, kept from the branch: the outgoing-tube rule's right-hand part is skipped whenever the current slot is on the side-arm carrier. Its left-hand part stands. `R0 = grip(O(0), w', right)`.
- N8 **Clearance model** (S9; branch model, kinds revised):
  - `k_gun_body`: core trunk (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) and leg parts.
  - New `k_gun_head`: a gun or strap sample inside the **drawn** `k_head` or `k_jaw` part, in every case.
  - New `k_gun_view`, rest cases at pitches −45..45: a gun sample's angle off the aim axis, seen from `eyePoint`, is smaller than the bound `min(30°, α(right palm centre), α of every other posed numbered-slot gun's samples)`. So the rested gun is never nearer the view centre than the hand or a held gun, and never inside the central 30°.
  - `k_gun_hand` (asserted): any gun part, the trigger box included, inside a right-hand box while `φ > 0`. While `φ = 0` and `s < 1`, a depth greater than the same part's depth at `s = 1` on the same arm and open share. At `(0, 1)` the grip contract governs.
  - `k_gun_gun` partners are the numbered slots only (`k_weapon_1`..`k_weapon_4`); the melee and arm slots are not gun partners.
  - The other kinds stay as on the branch, with the evenness phases from N4.
- N9 **Sub-tick shots (S11).** `--at m` for any non-negative integer `m` renders after the sim has stepped tick `⌊m/10⌋`, with the frame's render time `now_ns = m · 10^6`. The snapshot time stays the tick's, so it is the frame the client draws `m mod 10` ms into that tick. The file is `<m>.png`. Off-tick shots are no longer skipped.

## Goal

The side arm visibly hangs under the right forearm, muzzle forward, on a small steel link from mid-forearm. Drawing it follows the developer's sequence. The arm comes forward and the hand opens. The gun swings down, forward and up, level, beside the open palm. It slides onto the grip and the hand closes. Putting it away is the reverse. At full speed it stays the instant 20 ms snap ("always ready"); in slow motion it reads as a mechanism. The gun never clips the hand, the arms, the body, the helmet, another gun, or the first-person view's centre.

## Scope

- In:
  - `SidearmHarness` rows `{pivot_back, pivot_below, rest_angle}`, `k_sidearm_seat_gap`, the new strap section and hinge radius (modelling leaf, branch file rewritten).
  - `sidearmHarnessPose(.., angle, seat)`, `sidearmSeatOffset`, `SidearmHarnessState`, the draw and put-away schedules, `sidearmHarnessState(state, presentation, now)` replacing `sidearmHarnessAngle`, and the new rest in `idleWeaponPose`.
  - The right hand's rules (N3, N4, N5, N7) in `humanArmPoses`; `detail::slerpedHand`.
  - The strap and hinge draw: `sidearmHarnessDraw` (pure) and `addSidearmHarness`; `k_sidearm_harness_color`.
  - The model's revised kinds and cases, the search's new parameters, the rows, and the A3 regression test.
  - Sub-tick `--at` in the scene viewer (`sceneShotsInTick`); the scene script rewritten.
  - Issues:
    - closed here: high-26-10-19-07 (on the branch; deleted with its links once A3 holds) and low-26-10-12-10;
    - trimmed: 26-09-19-12 item (d) and the first sentence of (b);
    - the branch's trims stand: 26-10-13-02 (f), 26-09-16-02 (f), nit-26-09-15-09 (b)'s side-arm clause, 26-10-18-12 (a)'s model line.
- Out:
  - Any sim value (S2), the hold table, `firingWeaponPose`, `heldWeaponPose`, fire points.
  - Tube paths and keys, the left hand's tube rules.
  - The melee rest (left forearm, `detail::forearmRestPose`, melee-only on the branch).
  - Side arms in the utility arm (S4). A side-arm weapon on a small or medium carrier stays tube-stowed.
  - The 2D view's strap (2D draws boxes only, so the gun box moves and the strap is 3D only).
  - Rendering every tick in the viewer (26-09-19-12 (a), (c)).

## Current state

On main (152388f): the side arm rests along the outside of the right forearm (`detail::forearmRestPose`, muzzle toward the hand). The draw is `blendWeaponPose(idle, heldWeaponPose, t)`. The right hand stays on an outgoing tube gun until 20 ms (issue 26-10-13-02 (f)).

On the branch (green, 12 commits; read its `.handover/sidearm-snap.md`):
- `unbound/modelling/suit/sidearm_harness.hpp`: `SidearmHarness {pivot_forward, pivot_up, rest_angle}`, `sidearmHarnessAdmissible`, searched rows that fail, `StrapSection`, `k_sidearm_strap_section` 8 × 3, `k_sidearm_hinge_radius` 4; `\todo ISSUE 26-10-19-07`.
- `src/unbound/animation/human_arm_pose.hpp`:
  - `HumanArmPose::open_share`; `sidearmRestAngle`, `SidearmHarnessPose {gun, strap, hinge}`, `sidearmHarnessPose(suit, w, arm, phi[, harness])` (rigid flip about `hand_up`);
  - `k_sidearm_reach_end` 1/2, `k_sidearm_snap_end` 17/20, `k_sidearm_open_end` 1/10, `k_sidearm_snap_back_end`;
  - `sidearmDrawAngle`, `sidearmPutAwayAngle`, `sidearmDrawOpenShare`, `sidearmPutAwayOpenShare(t, e)`; `HoldTargets::right_open_share`;
  - the draw and put-away rules in `humanArmPoses` (`drawing_sidearm`, `putting_away_sidearm`, the elbow hint easing from the side-arm pole to the incoming hint, the outgoing-tube right-hand skip). Its Doxygen states them.
- `src/unbound/animation/hand_pose.hpp`: `blendedDigitCurl`, `handPose(.., open_share)`.
- `src/unbound/animation/weapon_motion.hpp`: `sidearmSlot`, `sidearmHarnessAngle`, the harness branch in `weaponBoxPoses`, the side-arm rest in `idleWeaponPose`; `detail::forearmRestPose` melee-only.
- `src/unbound/animation/sidearm_model.hpp/.cpp` (`:sidearm_model`), `tools/arm_layout/sidearm_search.hpp/.cpp` (`:sidearm_search`, `--sidearm`, `sidearmSearchStart`, `sidearmAssertedCount`, `searchSidearmHarness`). One model evaluation takes 10–20 s in `-c opt`; a full search takes 990–2075 s per suit.
- `src/unbound/render/entity_effects.hpp/.cpp`: `addSidearmHarness` (body colour darkened), called first in `addCarrierArms`.
- Tests: `sidearm_harness_pose_test.cc`, `sidearm_model_test.cc` (`size = "large"`, 36 s), `weapon_motion_test.cc`, `hand_pose_test.cc`, `human_arm_pose_test.cc`, `large_arm_pose_test.cc`.
- `tools/scene_viewer/scenes/sidearm_a_snap.sh`; `docs/issues/high-26-10-19-07-sidearm-harness-clearance.md`.

Elsewhere:
- `src/unbound/animation/arm_chain.hpp`: `slerpUnit(a, b, t, antiparallel_axis)`.
- `unbound/modelling/weapon/weapon_geometry.hpp`: `k_weapon_trigger_half_extents` (15, 25, 40); side-arm envelopes: pistol (24, 156, 24), shotgun (36, 156, 24), thumper (75, 130, 75), ball launcher (140, 100, 140).
- `src/unbound/animation/body_pose.hpp`: `BodyLayer {k_drawn, k_core}`; `bodyPartPosesOn`.
- `unbound/kinematics/weapon_pose.hpp`: `eyePoint`, `aimDirFromViewAngles`.
- Forearm: light 255 mm (radius 40 → 28, inflation 20), medium 280 (46 → 32, 40), heavy 305 (58 → 38, 60).
- Scene viewer: `scene_viewer.cpp` renders only when `tick * 10` is in `shots_ms` (`now_ns = tick * k_physics_tick_ns`); `scene_script.cpp` `--at` carries `// ISSUE 26-10-12-10`; `scene_script.hpp` `shots_ms` carries `\todo ISSUE 26-09-19-12`. `scene_runner.hpp` has `lastSceneTick`.

## Design

### 1. Data (`unbound/modelling/suit/sidearm_harness.hpp`, rewritten)

- `SidearmHarness { MilliMeterI32 pivot_back; MilliMeterI32 pivot_below; DegreeI32 rest_angle; }`.
- Ranges, static_asserted through `sidearmHarnessAdmissible`: multiples of 5, `pivot_back` in [80, 200] (inside every forearm; the middle is 128–153), `pivot_below` in [0, 120], `rest_angle` in [90, 210].
- Start row (`sidearmSearchStart`): `{round5(forearm_length / 2), round5((forearm_radius.start + forearm_radius.end) / 2), 180}`. That is the pin on the core forearm's underside at mid-length, and a half turn. The first commit pastes these literals: light {130, 35, 180}, medium {140, 40, 180}, heavy {155, 50, 180}. Step 6 replaces them with the search's output.
- `k_sidearm_seat_gap = 2 mm`, `k_sidearm_strap_section {12 mm, 4 mm}`, `k_sidearm_hinge_radius = 6 mm`.
- The file comment describes the link (N1), not the flip.

### 2. Pose (`human_arm_pose.hpp`)

- `SidearmHarnessState { double angle; double seat; }`.
- `sidearmSeatOffset(w)` → `Length`, the `δ_w` of N1.
- `sidearmHarnessPose(suit, w, arm, harness_state[, harness])` → `{gun, strap, hinge}` per N1 and N6. The `hinge` is `H(s)`. The strap: `forward = unit(A − H)`, `up` = `k` made orthogonal to `forward`, `right = cross(forward, up)`, centre the midpoint, half extents (width/2, thickness/2, `|A − H|`/2).
- The rest: `idleWeaponPose` for the `k_side_arm` carrier is `sidearmHarnessPose(.., humanArmPoses(..).right, {Θ, 0}).gun`.

### 3. Schedules (`human_arm_pose.hpp`, `weapon_motion.hpp`)

- Constants: `k_sidearm_reach_end` 1/2, `k_sidearm_swing_end` 4/5, `k_sidearm_seat_end` 9/10; `k_sidearm_open_end` 1/15, `k_sidearm_unseat_end` 2/15, `k_sidearm_swing_back_end = k_tube_in_end`. `k_sidearm_snap_end` and `k_sidearm_snap_back_end` go.
- `sidearmDrawHarness(rest, t)` and `sidearmPutAwayHarness(rest, t)` → `SidearmHarnessState` per N4. They replace `sidearmDrawAngle` and `sidearmPutAwayAngle`.
- `sidearmDrawOpenShare(t)`: `ease(t / (1/2))` below 1/2, 1 up to 9/10, `1 − ease((t − 9/10)/(1/10))` below 1, 0 from 1.
- `sidearmPutAwayOpenShare(t, e)`: as on the branch with `r = k_sidearm_unseat_end`. The opening ramp is over `[0, k_sidearm_open_end]`, 1 from there until the close.
- `sidearmHarnessState(state, presentation, now)` replaces `sidearmHarnessAngle`:
  - nullopt without a side-arm-carrier slot;
  - current and `t_d < 1`: `sidearmDrawHarness`;
  - current and settled: `{0, 1}`;
  - the just-left previous slot with `t_s < 1`: `sidearmPutAwayHarness`;
  - otherwise `{Θ, 0}`.
- `weaponBoxPoses`: the side-arm branch uses `sidearmHarnessPose(.., right arm, the state)` where it used the angle.
- `humanArmPoses`, right arm:
  - Draw: as on the branch. `R0 → grip(B)` over `[0, 1/2]` with `R0`'s grip, then `grip(B)` with `k_trigger`; `open_share = sidearmDrawOpenShare`; the settled hint.
  - Put-away: as on the branch, with `r = k_sidearm_unseat_end`. The blend is `detail::slerpedHand(grip(B'), T_in, ease((t_s − r)/(e − r)), chest.right)` (N5). The elbow hint eases from the side-arm pole to the incoming hint by the same share.
  - N7 unchanged. Every other arm has `open_share` 0.

### 4. Render (`render/entity_effects.hpp/.cpp`, `entity_visual_tuning.hpp`)

- `k_sidearm_harness_color` in `entity_visual_tuning.hpp`.
- `SidearmHarnessDraw { WeaponBoxPose strap; Vec3<Length> hinge; Length hinge_radius; SDL_FColor color; }`.
- `sidearmHarnessDraw(state, presentation, aim, now, motion)` → `std::optional<SidearmHarnessDraw>`. It is pure, so the tester has a seam.
- `addSidearmHarness(entity_renderer, state, presentation, aim, now, motion)` emits exactly that: one `addOrientedBox` and one `addSphere`. The `body_color` parameter goes. `addCarrierArms` still calls it first.

### 5. Model (`src/unbound/animation/sidearm_model.hpp/.cpp`)

- Cases as on the branch (rest: ready, settled `S`/`M`, `S`'s tube switches at `k/40`; draw from and put-away to melee, `S`, the arm slot's railgun at `k/40`). The poses come from `sidearmHarnessPose(.., state, harness)` and the schedules.
- Kinds: `k_gun_body`, `k_gun_head` (new), `k_gun_arm`, `k_gun_hand` (N8 rule), `k_gun_gun` (numbered slots), `k_gun_view` (new), `k_strap`, `k_limits`, `k_limb`, `k_reach`, `k_uneven`, `k_long`, `k_handover`, `k_gun_tube`.
  - `k_gun_arm` exempts samples within 10 mm of `H(s)`.
  - `k_strap` exempts the right `k_hand` and `k_forearm`, as before.
- Evenness phases: draw `[0, 1/2]`, `[1/2, 4/5]`, `[4/5, 9/10]`, `[9/10, 1]`; put-away `[0, 1/15]`, `[1/15, 2/15]`, `[2/15, 1/3]`, `[1/3, 1]`. 101 samples each.
- `sidearmViolationAsserted` is false exactly for `k_handover` and `k_gun_tube`.
- Known limit, unchanged: trunk and legs are core-layer (issue 26-10-18-12 (a), already naming this model).

### 6. Search (`tools/arm_layout/sidearm_search.*`)

- Parameters `pivot_back`, `pivot_below`, `rest_angle`. Moves in this order: −5, +5, −10, +10, −20, +20 mm on `pivot_back`, the same on `pivot_below`, then −5, +5, −15, +15 degrees on `rest_angle`.
- Objective: (asserted count, `|rest_angle − 180| + |pivot_back − start.pivot_back| + |pivot_below − start.pivot_below|`). Admissible rows only. Ties go to the earliest move; a move applies only when strictly better.
- Output line per suit: `{.pivot_back = .. * mm, .pivot_below = .. * mm, .rest_angle = .. * deg}`, the asserted count, the seconds. With `--verbose`, every violation as `case partner sidearm pitch t kind depth`.
- Run with `bazel run -c opt //tools/arm_layout:search -- --sidearm --verbose`.

### 7. Scene viewer (`tools/scene_viewer`)

- `scene_runner.hpp`: `sceneShotsInTick(script, tick)` is the shots `m` of `script.shots_ms` with `⌊m/10⌋ == tick`, ascending.
- `scene_viewer.cpp`: after stepping `tick`, render each of them with `now_ns = m · 10^6`; the snapshot time stays `tick · k_physics_tick_ns`. `render_tick` gains the shot ms and names the file `<m>.png`.
- `lastSceneTick` uses `⌊m/10⌋` for shots (check; no change if it already floors).
- Remove the `// ISSUE 26-10-12-10` line. The `shots_ms` comment says off-tick times render inside their tick; its `\todo ISSUE 26-09-19-12` link stays for (a) and (c).

### 8. Scene script (`tools/scene_viewer/scenes/sidearm_a_snap.sh`, rewritten header and shots; 1280×720)

- `body` and `mesh`, every suit; cameras `side` and `front`, plus `first` for `draw_small` and `rest_small`.
- `draw_melee` (`melee,pistol`, `switch:0@0,switch:1@300`) and `draw_small` (`melee,pistol,chaingun_s`, `switch:2@0,switch:1@300`): `--at 300,302,...,320`.
- `put_away` (`melee,pistol`, `switch:1@0,switch:0@300`): `--at 300,305,310,315,320,330,340,350,375,400,450`.
- `rest_small` (`melee,pistol,chaingun_s`, `switch:2@0`): `--at 300`.
- `rest_melee` (`melee,pistol`, `switch:0@0`): `--at 300`.
- Header states correct and wrong, from N4's ms:
  - 300–310 the arm comes forward, the hand opens;
  - 310–316 the pistol swings down, forward and up beside the palm;
  - 316–318 it slides onto the grip;
  - 318–320 the hand closes.

### Public API sketch

```cpp
// unbound/modelling/suit/sidearm_harness.hpp  (//unbound/modelling:sidearm_harness, leaf)
/// \brief The side arm's link: a pin `pivot_back` behind the right wrist along the forearm and
///   `pivot_below` from the forearm's axis toward its pinky side, its axis normal to the plane of
///   ulna and radius; `rest_angle` the link's turn from the in-hand pose down and back to the rest
///   under the forearm. Every row: multiples of 5, `pivot_back` in [80, 200] mm, `pivot_below` in
///   [0, 120] mm, `rest_angle` in [90, 210] degrees (static_asserted).
struct SidearmHarness { MilliMeterI32 pivot_back; MilliMeterI32 pivot_below; DegreeI32 rest_angle;
    constexpr bool operator==(SidearmHarness const&) const = default; };
/// \brief Whether `h` lies in the ranges of `SidearmHarness`. Pure.
[[nodiscard]] constexpr bool sidearmHarnessAdmissible(SidearmHarness const& h);
/// \brief `suit`'s row (`k_sidearm_harness_rows[suit]`, the search's output). \pre `suit` valid.
[[nodiscard]] constexpr SidearmHarness sidearmHarness(suit::SuitType suit);
/// \brief The clearance between a rising side arm and the palm slab beside it, 2 mm.
inline constexpr MilliMeterI32 k_sidearm_seat_gap = 2 * mm;
/// \brief The link strap's section, 12 x 4 mm.  (StrapSection as on the branch)
inline constexpr StrapSection k_sidearm_strap_section{.width = 12 * mm, .thickness = 4 * mm};
/// \brief The drawn pin sphere's radius, 6 mm.
inline constexpr MilliMeterI32 k_sidearm_hinge_radius = 6 * mm;

// src/unbound/animation/human_arm_pose.hpp
/// \brief A side arm's place on its link: `angle` (radians) the link's turn from the in-hand
///   pose (0) toward the rest; `seat` in [0, 1] how far the link has slid along its pin onto the
///   grip (1 seated, 0 offset beside the palm).
struct SidearmHarnessState { double angle = 0.0; double seat = 1.0;
    constexpr bool operator==(SidearmHarnessState const&) const = default; };

/// \brief How far the side arm `w` rises beside the palm before it seats:
///   `weaponFoldedHalfExtents(w).right - k_weapon_trigger_half_extents.right + k_sidearm_seat_gap`
///   (the palm's inner face lies on the trigger box's side face, so the offset envelope clears the
///   palm slab by the gap). Pure.
/// \pre `weapon::describe(w).category == k_side_arm`.
[[nodiscard]] Length sidearmSeatOffset(weapon::WeaponType w);

/// \brief The side arm `w` on `harness` (overload without it: `sidearmHarness(suit)`) on the right
///   arm `arm` at `hs`.
/// \pre `arm`'s hand axes unit and orthogonal; `arm.wrist != arm.elbow`; `arm.hand_up` not
///   parallel to `wrist - elbow`; `weapon::describe(w).category == k_side_arm`; `suit` valid;
///   `hs.seat` in [0, 1].
/// \detail With `f_a = unit(wrist - elbow)`, `u_a` = `arm.hand_up` made orthogonal to `f_a`,
///   normalised, `t_a = cross(u_a, f_a)` and `k = -u_a`:
///   - `B`: the in-hand box, axes `forward = arm.hand_forward`, `right = arm.hand_up`, `up =
///     cross(right, forward)`, half extents `weaponFrameVec(weaponFoldedHalfExtents(w))`, centre
///     so that `gripPalmPoint(B, w, suit, k_right) == palmCenter(suit, arm)`;
///   - `H0 = wrist - f_a * pivot_back - t_a * pivot_below`; `hinge = H0 - u_a * sidearmSeatOffset(w)
///     * (1 - hs.seat)`;
///   - `A0` = `B.center - B.up * B.half_extents.y - B.forward * B.half_extents.z` (bottom face,
///     rear edge, centre); `A = hinge + R(A0 - H0)` with `R` the rotation by `hs.angle` about `k`
///     (`R(v) = v cos + cross(k, v) sin + k dot(k, v) (1 - cos)`; a positive angle turns `f_a`
///     toward `-t_a`);
///   - `gun`: `B` translated by `A - A0` (axes and half extents of `B`);
///   - `strap`: `forward = unit(A - hinge)`, `up` = `k` made orthogonal to `forward`, normalised,
///     `right = cross(forward, up)`, centre `(hinge + A) / 2`, half extents
///     (`k_sidearm_strap_section.width / 2`, `.thickness / 2`, `|A - hinge| / 2`).
///   Consequences: `{0, 1}` gives `gun == B`; `|A - hinge| == |A0 - H0|` for every `hs`; the gun's
///   axes equal `B`'s for every `hs`; `dot(gun.center - B.center, u_a) == -sidearmSeatOffset(w) *
///   (1 - hs.seat)`; for `hs.seat` fixed, `gun.center` moves on a circle about the pin line,
///   in a plane normal to `u_a`; moving `arm` rigidly moves the result rigidly. Pure.
struct SidearmHarnessPose { WeaponBoxPose gun; WeaponBoxPose strap; Vec3<Length> hinge; };
[[nodiscard]] SidearmHarnessPose sidearmHarnessPose(suit::SuitType suit, weapon::WeaponType w,
    HumanArmPose const& arm, SidearmHarnessState hs, SidearmHarness const& harness);
[[nodiscard]] SidearmHarnessPose sidearmHarnessPose(suit::SuitType suit, weapon::WeaponType w,
    HumanArmPose const& arm, SidearmHarnessState hs);

/// \brief Draw phase bounds (fractions of `slotSwitchProgress`): reach ends 1/2, swing 4/5,
///   seat 9/10 (close to 1). Put-away bounds (fractions of `slotStowProgress`): open ends 1/15,
///   unseat 2/15, swing back `k_tube_in_end` (1/3).
inline constexpr double k_sidearm_reach_end = 1.0 / 2.0, k_sidearm_swing_end = 4.0 / 5.0,
    k_sidearm_seat_end = 9.0 / 10.0, k_sidearm_open_end = 1.0 / 15.0,
    k_sidearm_unseat_end = 2.0 / 15.0, k_sidearm_swing_back_end = k_tube_in_end;
  // (one declaration each in code)

/// \brief The link during the draw at progress `t` (`ease = armReadyEase`): `{rest, 0}` for `t <=
///   1/2`; `{rest * (1 - ease((t - 1/2) / (3/10))), 0}` up to 4/5; `{0, ease((t - 4/5) / (1/10))}`
///   up to 9/10; `{0, 1}` after. Continuous; angle non-increasing, seat non-decreasing; zero
///   slope at every bound. Pure.
[[nodiscard]] SidearmHarnessState sidearmDrawHarness(double rest, double t);
/// \brief The link during the put-away at progress `t`: `{0, 1}` for `t <= 1/15`; `{0, 1 -
///   ease((t - 1/15) / (1/15))}` up to 2/15; `{rest * ease((t - 2/15) / (1/3 - 2/15)), 0}` up to
///   1/3; `{rest, 0}` after. Continuous; angle non-decreasing, seat non-increasing; zero slope at
///   every bound. Pure.
[[nodiscard]] SidearmHarnessState sidearmPutAwayHarness(double rest, double t);
/// \brief The right hand's open share in the draw: `ease(t / (1/2))` below 1/2, 1 on [1/2, 9/10),
///   `1 - ease((t - 9/10) / (1/10))` on [9/10, 1), 0 from 1. In [0, 1]; continuous on [0, 1];
///   0 at 0 and 1. Pure.
[[nodiscard]] double sidearmDrawOpenShare(double t);
/// \brief The right hand's open share in the put-away, its blend ending at `e`: with `r =
///   k_sidearm_unseat_end` and `c = e - (e - r) / 5`: `ease(t / (1/15))` below 1/15, 1 on [1/15,
///   c), `1 - ease((t - c) / (e - c))` on [c, e), 0 from `e`. In [0, 1]; continuous; 0 at 0 and
///   `e`. Pure.
/// \pre `e > k_sidearm_unseat_end`.
[[nodiscard]] double sidearmPutAwayOpenShare(double t, double e);

namespace detail {
/// \brief `a` turned toward `b` by `s` in [0, 1]: palm `a.palm + (b.palm - a.palm) * s`;
///   `forward = slerpUnit(a.forward, b.forward, s, side)`; `up` = `slerpUnit(a.up, b.up, s, side)`
///   made orthogonal to `forward`, normalised (`levelUp(forward, side)` when shorter than 1e-6);
///   grip `b.grip` from `s >= 1/2`, else `a.grip`. Unit, orthogonal axes for every `s`; `a` at 0,
///   `b`'s palm and forward at 1. Pure.
/// \pre `a`, `b` axes unit; `side` non-zero.
[[nodiscard]] HandTarget slerpedHand(HandTarget const& a, HandTarget const& b, double s,
                                     Vec3<double> const& side);
}  // namespace detail

// humanArmPoses: (changed) \detail states Design §3's right-hand rules with the new bounds and
//   detail::slerpedHand for the put-away blend; at slotSwitchProgress == 1 the right arm is
//   settledHoldArms' right arm with open_share 0.

// src/unbound/animation/weapon_motion.hpp
/// \brief The link state of `state`'s side arm (`sidearmSlot`): nullopt without one; current with
///   `t = slotSwitchProgress < 1` -> `sidearmDrawHarness(rest, t)`; current and settled -> `{0, 1}`;
///   the just-left previous slot with `t_out = slotStowProgress < 1` ->
///   `sidearmPutAwayHarness(rest, t_out)`; otherwise `{rest, 0}`. `rest` = `sidearmRestAngle(suit)`.
///   Pure. \pre as `weaponBoxPoses`.
[[nodiscard]] std::optional<SidearmHarnessState> sidearmHarnessState(PlayerState const& state,
    AgentPresentation const& presentation, TickPoint now);
// idleWeaponPose (k_side_arm): sidearmHarnessPose(.., right arm of humanArmPoses, {rest, 0}).gun.
// weaponBoxPoses (side-arm slot): current, t < 1 -> sidearmHarnessPose(.., right arm,
//   sidearmDrawHarness(rest, t)).gun; settled -> heldWeaponPose; previous, t_out < 1 ->
//   sidearmHarnessPose(.., right arm, sidearmPutAwayHarness(rest, t_out)).gun; else the rest.

// src/unbound/render/entity_visual_tuning.hpp
/// \brief The side arm's link and pin colour: light steel grey.
constexpr SDL_FColor k_sidearm_harness_color{0.62f, 0.64f, 0.67f, 1.0f};

// src/unbound/render/entity_effects.hpp
/// \brief What `addSidearmHarness` draws.
struct SidearmHarnessDraw { unbound::WeaponBoxPose strap; unbound::Vec3<unbound::Length> hinge;
    unbound::Length hinge_radius; SDL_FColor color; };
/// \brief The side arm's link: when `sidearmHarnessState(state, presentation, now)` is engaged
///   (`hs`), with `p = sidearmHarnessPose(suit, w, humanArmPoses(state, aim, now, motion,
///   presentation).right, hs)` (`w` the weapon in `sidearmSlot(state)`): `{p.strap, p.hinge,
///   k_sidearm_hinge_radius, k_sidearm_harness_color}`; nullopt otherwise. From state alone. Pure.
/// \pre `aim.frame` unit; as `humanArmPoses`.
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);
/// \brief Emits `sidearmHarnessDraw(..)` when engaged: one `addOrientedBox` (the strap's centre,
///   half extents, axes, colour) and one `addSphere` (hinge, radius, colour); nothing otherwise.
///   The 2D renderer draws no link.
void addSidearmHarness(unbound::render3d::EntityRenderer& entity_renderer,
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);
// addCarrierArms: (changed) calls addSidearmHarness first (no body colour).

// src/unbound/animation/sidearm_model.hpp
enum class SidearmViolationKind : U8 { k_gun_body, k_gun_head, k_gun_arm, k_gun_hand, k_gun_gun,
    k_gun_view, k_strap, k_limits, k_limb, k_reach, k_uneven, k_long, k_handover, k_gun_tube };
// SidearmCaseKind, SidearmViolation: as on the branch.
/// \brief (changed) Every violation of `harness` on `suit` (cases as on the branch). Kinds, at
///   every sample unless named: `k_gun_body` a gun sample inside a core trunk part (`k_neck`,
///   `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) or leg part; `k_gun_head` a gun or strap sample
///   inside the drawn (`BodyLayer::k_drawn`) `k_head` or `k_jaw`; `k_gun_arm` a gun sample farther
///   than 10 mm from the hinge inside the right upper arm, elbow or forearm or any left-arm part;
///   `k_gun_hand` any gun part (trigger box included) inside a right-hand box (`handPose(..,
///   open_share)`) while the angle is above 0, or, while the angle is 0 and the seat below 1,
///   deeper than the same part at seat 1 on the same arm; `k_gun_gun` a gun sample inside the posed
///   box of another numbered slot (`k_weapon_1`..`k_weapon_4`); `k_gun_view` (rest cases, pitches
///   -45..45) a gun sample whose angle off `aimDirFromViewAngles(state)` seen from
///   `eyePoint(state)` is below `min(30 deg, that angle of the right palm centre, that angle of
///   every sample of every other posed numbered-slot box)`, depth the shortfall in degrees;
///   `k_strap` a strap sample within half its thickness of a core part other than the right hand
///   and forearm, or inside another posed gun box; `k_limits`, `k_limb`, `k_reach` as
///   held_arm_model's for the right arm (draw and put-away); `k_uneven`, `k_long` arm_layout's R5
///   per phase (draw [0, 1/2], [1/2, 4/5], [4/5, 9/10], [9/10, 1]; put-away [0, 1/15], [1/15,
///   2/15], [2/15, 1/3], [1/3, 1]; 101 samples) for the gun centre and axes, the right palm centre
///   and the right arm directions (floors 1 mm, 0.5 degrees); `k_handover` (reported) link gun at
///   `{0, 1}` on the settled right arm vs `heldWeaponPose`, over 5 mm or 5 degrees; `k_gun_tube`
///   (reported) a gun or strap sample within a tube's radius. Sorted; one entry per (case, partner,
///   sidearm, pitch, kind), the worst. Pure, deterministic.
/// \pre `table.suit == suit`; `suit` valid.
[[nodiscard]] std::vector<SidearmViolation> sidearmViolations(JointLimitTable const& table,
    SidearmHarness const& harness, suit::SuitType suit);
// sidearmViolationAsserted: unchanged (false exactly for k_handover and k_gun_tube).

// tools/arm_layout/sidearm_search.hpp
/// \brief (changed) `{round5(forearm_length / 2), round5((forearm_radius.start +
///   forearm_radius.end) / 2), 180}` of the suit's body proportions (`round5`: nearest multiple of
///   5, halves away from zero). Admissible. Pure. \pre `type` valid.
[[nodiscard]] SidearmHarness sidearmSearchStart(suit::SuitType type);
// sidearmAssertedCount: unchanged. searchSidearmHarness: (changed) Design §6's moves and objective.

// tools/scene_viewer/scene_runner.hpp
/// \brief The shot times of `script` that fall in `tick`: every `m` in `script.shots_ms` with
///   `m / 10 == tick` (integer division, `m >= 0`), ascending. A shot `m` renders after the sim has
///   stepped `tick`, with render time `m` ms (the snapshot time stays the tick's), to `<m>.png`.
///   Pure.
[[nodiscard]] std::vector<std::int64_t> sceneShotsInTick(SceneScript const& script,
                                                         std::int64_t tick);
```

## Acceptance criteria

For every suit, every side-arm weapon on the side-arm carrier, and every pitch of `k_arm_ready_pitches`:

- A1 `k_sidearm_harness_rows` are the search's output, ranges static_asserted.
- A2 The schedules are N4's:
  - draw: at 0, `{Θ, 0}` with the hand at `R0`, closed; at 1/2, `{Θ, 0}` with the hand at `grip(B)`, open; at 4/5, `{0, 0}`; at 9/10, `{0, 1}`, open; at 1, `settledHoldArms`' right arm with `open_share` 0, and the box `heldWeaponPose`;
  - put-away: at 0, `{0, 1}` with the hand closed at `grip(B')`; at 1/15, open; at 2/15, `{0, 0}`, the hand still at `grip(B')`; from 1/3, `{Θ, 0}`; at `e`, the hand at `T_in`, closed.
- A3 Every asserted `sidearmViolations(table, sidearmHarness(suit), suit)` entry is absent, guarded by a test. `k_handover` and `k_gun_tube` entries are logged one line each.
- A4 The link is rigid (`|A − hinge|` constant over `hs`), the gun keeps `B`'s axes over `hs`, and the seat offset is `sidearmSeatOffset(w)` along `−u_a`.
- A5 No sim value or kernel hash changes. The 20 ms and 150 ms durations stay, and so does the snapshot format.
- A6 With `open_share` 0, every hand pose equals the pre-branch pose. Existing hand tests pass; edits only add the `open_share` argument or field.
- A7 On a side-arm draw from a tube gun:
  - the tube boxes are `tubeSwitchPoses`' (unchanged function);
  - the left palm follows the tube rule's documented targets (`frontAttachTarget` of the outgoing box from `k_take_over_end` to `k_hand_back_end`);
  - `held_arm_model`'s asserted cases and `tube_layout`'s promised gun clearances still pass.
- A8 Issues: high-26-10-19-07 and low-26-10-12-10 are deleted with every code link; 26-09-19-12 loses (d) and (b)'s first sentence; the branch's trims stand.
- A9 `--at` with an off-tick ms writes `<m>.png`. The scene script runs at 1280×720 and its frames 302–318 differ from one another (the snap is visible).
- A10 `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

Never pin harness values, colours or the strap section. Pin the phase bounds (documented), the seat-offset relation, and the rigidity and orientation relations. Do not test `searchSidearmHarness` end to end (tens of minutes); test `sidearmSearchStart` and `sidearmAssertedCount`.

- `sidearmHarness` / `sidearmHarnessAdmissible`: one row per suit, admissible. Rows just outside each range bound and off the 5-grid are inadmissible.
- `sidearmSeatOffset`: equals the documented relation for each side-arm weapon; it grows with the envelope's `right`.
- `sidearmHarnessPose`, for every suit and side arm, on a few arms (ready, settled side-arm hold, a rotated copy):
  - `{0, 1}`: `gun` equals `B`, and its grip palm point equals `palmCenter` (1e-9 mm);
  - the gun's axes equal `B`'s for every `hs`; the strap's are orthonormal and right-handed;
  - `|A − hinge|` is constant over `hs` (1e-6 mm);
  - the gun centre's `u_a` component relative to `B` is `−sidearmSeatOffset(w)·(1 − seat)`;
  - with the seat fixed, the gun centre stays on a circle about the pin line in a plane normal to `u_a`;
  - a small positive angle from `{0, 0}` moves the gun centre toward `−t_a` (down);
  - a rigid motion of `arm` moves the result rigidly; deterministic.
  - Precondition violations (degenerate forearm, non-side-arm weapon) are undefined: not tested.
- `sidearmDrawHarness`, `sidearmPutAwayHarness`, `sidearmDrawOpenShare`, `sidearmPutAwayOpenShare`: values at and outside every bound; monotone within each phase; zero slope at the bounds (finite difference); values in range.
- `detail::slerpedHand`: unit, orthogonal axes for `s` in [0, 1], including opposite forwards; `a` at 0; `b`'s palm and forward at 1; grip switches at 1/2.
- `blendedDigitCurl`, `handPose`: as on the branch.
- `sidearmHarnessState`: nullopt without a side-arm-carrier slot; `{Θ, 0}` with another slot settled; the schedule values at sample progresses; `{0, 1}` when the side arm is settled.
- `idleWeaponPose` (side arm): equals the link gun at `{Θ, 0}` on `humanArmPoses(..).right`, and follows the hand when another gun is drawn. The melee rest's tests stay.
- `weaponBoxPoses`, `humanArmPoses`:
  - A2 at the bounds;
  - `open_share` in [0, 1];
  - the right palm has no jump at any phase bound `b`: `|P(b + ε) − P(b − ε)| ≤ 3·|P(b − ε) − P(b − 3ε)| + 1e-6 mm`, with `ε = 1e-6`. The same holds at the switch start of a draw from a tube gun;
  - on a put-away to a tube gun at pitch 89, the right hand's forward never turns by more than 10° per 1/100 of progress;
  - A7's relations.
- `sidearmViolations`:
  - A3 per suit, with the shipped row (one test per suit, `size = "large"`);
  - hand-made breaks: `pivot_below` 0 with `rest_angle` 90 puts the gun into the forearm or hand (`k_gun_arm` or `k_gun_hand`); `pivot_back` 200 with `rest_angle` 210 puts it toward the shoulder or chest (`k_gun_body`, `k_gun_arm` or `k_gun_head`);
  - sorted, deterministic; `sidearmViolationAsserted` false exactly for the two reported kinds.
- `sidearmSearchStart`: admissible; the documented relation. `sidearmAssertedCount` equals a count of the model's asserted entries.
- `sidearmHarnessDraw`: nullopt without a side-arm slot. Otherwise the strap and hinge equal `sidearmHarnessPose`'s for `sidearmHarnessState`, the radius is `k_sidearm_hinge_radius`, and the colour is `k_sidearm_harness_color`.
- `sceneShotsInTick`: shots 300, 302, 309 fall in tick 30; 310 falls in 31; an empty tick gives an empty vector; the result is ascending. `--at 5` (smoke) writes `<out>/5.png`.
- Smoke (`stepWorld`, one suit per test, pitches −45, 0, 45, standing): draw and put away the side arm from and to the melee slot and a small gun, sampling every 2 ms. Every box is finite. While the side arm is not settled, its box equals the link gun of `sidearmHarnessState`. `open_share` stays in [0, 1].
- Must not be tested: harness values, exact paths beyond the formulas, sim timing, reported depths, colours.

## Playtest steps

Each suit, 1280×720, third person (side, front) and first person, `./play` local. Loadout: pistol and a small gun. Slow to 5 % with Keypad − (`bind_time_slower`; Keypad * resets, Keypad / pauses), then watch at full speed.

1. With the small gun drawn, look at the right forearm.
   - Correct: the pistol hangs under the forearm, muzzle forward, on a small grey link from mid-forearm. It does not cross the held gun, the tubes or the helmet. In first person it is out of the view's centre.
2. From the melee slot, draw the pistol (slowed).
   - Correct: the arm comes forward and the hand opens. The pistol swings down, forward and up beside the palm, slides onto the grip, and the hand closes.
   - At full speed: an instant snap, no visible pop.
   - Wrong: the pistol through the fingers or the forearm; the link stretching; the hand closing before the pistol is seated.
3. From the small gun, draw the pistol (slowed).
   - Correct: the right hand leaves the small gun at once and runs step 2. The left hand takes the small gun to the left tube, as before.
4. Put the pistol away to the small gun (slowed), at pitch 0 and looking straight up.
   - Correct: the hand opens, the pistol slides off the grip and swings back under the forearm, and the hand turns smoothly to take the incoming gun.
   - Wrong: the hand flipping over looking up.
5. Fire right after drawing (full speed; then F5 freelook from the side, slowed).
   - Correct: the first shot leaves the drawn pistol's muzzle.
6. Repeat 1–2 with the thumper and the ball launcher.
   - Correct: the larger offset beside the palm reads as a slide, not a jump.

## Sequencing

The coder merges main into the branch first (boom-blaster lands in between). Each step builds and passes on its own.

1. **Viewer sub-tick shots.** `sceneShotsInTick`, the render loop, the `--at` comment; its tests. Delete low-26-10-12-10 and trim 26-09-19-12. Independent of the rest.
2. **Data and pose.** Rewrite `sidearm_harness.hpp` (new fields, ranges, start literals, seat gap, section, radius). Add `SidearmHarnessState`, `sidearmSeatOffset` and the new `sidearmHarnessPose`; switch every caller to `{angle, seat}` (the rest `{Θ, 0}`). The schedules temporarily return `{angle, 0 or 1}` so the tree stays green. Update the pose tests.
3. **Schedules and hands.** The new bounds, `sidearmDrawHarness`, `sidearmPutAwayHarness`, the open shares, `sidearmHarnessState` (replacing `sidearmHarnessAngle`), `detail::slerpedHand` in the put-away; the Doxygen; tests (A2, A7, continuity, the pitch-89 turn).
4. **Render.** `k_sidearm_harness_color`, `sidearmHarnessDraw`, `addSidearmHarness` without the body colour; tests.
5. **Model.** The new kinds and phases; consistency with `weaponBoxPoses` and `humanArmPoses` at `t = k/10` (1e-6 mm); breaks; a `[measured]` log.
6. **Search, rows, assertion.** New parameters and start. Run every suit with `-c opt --verbose` and keep the log in `.handover/`. Paste the rows. Add the A3 test per suit. Re-run the `held_arm_model` and `tube_layout` tests.
7. **Issues and picture.** Delete high-26-10-19-07 and its links (A8). Rewrite `sidearm_a_snap.sh`, run it, and check A9's frames.

Not parallel with any plan touching `src/unbound/animation/{human_arm_pose,hand_pose,weapon_motion,tube_switch}`, `render/entity_effects.*`, `unbound/modelling/suit/`, `tools/arm_layout` or `tools/scene_viewer/scene_viewer.cpp`.

Stop conditions:
- (1) Asserted violations remain after the search. Paste the best row anyway, keep the issue with the counts grouped by (case, partner, kind), and report. The developer decides between a per-weapon link (expected only for the thumper or ball launcher) and an exemption.
- (2) `k_handover` exceeds 20 mm or 20°. Report it; the developer decides between blending over the close phase and accepting it.
- (3) A `held_arm_model` or `tube_layout` test fails (A7). Report the case.
- (4) `k_gun_view` remains only for the ready rest at |pitch| 45: report it rather than widening the rule.
- (5) Any other test outside this plan's families fails.

## Out of scope / follow-ups

- Side arms in the utility arm's end effector (S4).
- A sound cue for the snap.
- A modelled link and pin mesh (two bars, a real pin).
- Measuring trunk and legs against the drawn body (issue 26-10-18-12).
- Rendering every viewer tick (26-09-19-12 (a), (c)).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: the sequence; the 20 ms and 150 ms durations; pinky side, mid-forearm pin, plane of ulna and radius, gun level; seat offset = overlap + 2 mm; reach/swing/seat/close 10/6/2/2 ms; steel grey; sub-tick shots; helmet and view rule;
  - engineering: the put-away split, the ranges, the start row, the moves, the strap 12 × 4 and pin 6 mm, the colour value, the 30° view cap and the −45..45 view pitches, the 10 mm hinge exemption, the 5 mm / 5° and 20 mm / 20° handover thresholds, the 10°-per-1/100 turn bound, the continuity factor 3;
  - inherited: `armReadyEase`, R5, `k_arm_ready_pitches`, `k_take_over_end`, `k_tube_in_end`, `k_weapon_trigger_half_extents`.
- [x] No new dependency edge violates MAP.md. `:human_arm` → `:arm_chain` already exists; `:sidearm_model` → body_pose and kinematics (already deps of `:human_arm`); render → animation as today; `tools/scene_viewer` unchanged.
- [x] Simulation invariants hold: presentation and tools only; no sim reader of any new symbol.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner:
- Whether the search reaches zero asserted violations on every suit. The geometry removes the parked revision's root causes (muzzle toward the elbow and head; the body crossing the palm), but the ball launcher's 280 mm cone and the thumper's 150 mm section hang far below the forearm and may meet the tube guns' paths or the left arm (stop condition 1).
- The strap's pixel width at 1080p.
- Whether `lastSceneTick` already floors shot times.
