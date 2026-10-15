# PLAN-weapon-handover: the hand-held switch as two eased legs per gun (pair to key, hand to aim; hand to key, pair to stow) on searched paths, with the pairs and both human arms following; always held, clip-free, within the joint limits and even at 150 ms

Status: superseded (developer 2026-10-14, docs/backlog/intervention.md: the carrier pairs are removed; PLAN-core-tube-arms replaces them. Its worktree is abandoned. Do not implement.)
High pair: yes (a new motion rule replaces the switch blends in four animation headers; searched paths pasted into the suit table; a promise model over every switch kind)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5: Animate the weapon handover". This is plan 5c, the last of step 5 (5a PLAN-held-arm-reach, 5b PLAN-carrier-pairs).
Concept sources:
- `csvs/unbound - gunplay.csv` row ",time-to-switch-weapons,really short" and `csvs/unbound - numbers - weapons.csv` "Weapon switching will be almost instantaneously" (the switch stays 150 ms, D-5-2).
- `csvs/unbound - armors - public summary.csv` row ",arm array,""... when weapon is inactive they hold it on the armors back ... when active the gun is held such that the human arms can aim it and pull the trigger.""" (some holder always has the gun, R-c4).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted:
- "Anything that can hand them over (right arm always handing them down) and catching them/taking them fromt the left arm) is fine."
- "More important is the correct animation of the real arms that shall not clip and move with reasonable speed to human-reachable positions."

## Developer decisions

- Inherited (recorded in PLAN-carrier-pairs, "Inherited for step 5"): D-5-2 (150 ms; "reasonable speed" is PLAN-arm-weapon-ready's R5 relative rule), D-5-3 (test-time promises only, no runtime collision check; the anatomy greenlight), D-5-4 (choreography kept).
- Inherited (PLAN-carrier-pairs): D-5b-2 (one return key `k_hand_back`, the mirror of `k_hand_over`).
- D-5c-1 (2026-10-05) Each leg is eased on its own. The gun comes to rest for an instant at the key (the "catch"), and the key poses 5b proves are hit exactly.
- D-5c-2 (2026-10-05) Reload and melee arm motion are a follow-up plan, not part of 5c. 5a's report already measures them.
- D-5c-3 (2026-10-13) Every leg turns the gun forward over the top about the chest's right axis first, then the small remainder (as the utility arm's ready rule does), so no leg relies on a near-180° single rotation; A6 holds per part (each under 170°). This applies to the medium carrier's stow-key legs and to the key-aim legs at steep pitch.
- D-5c-4 (2026-10-13) Exempt from the promise model: the stowed gun's end touching the pack at the stow (stows are virtual), the side-arm draw's unheld instant where its pair cannot reach in 20 ms, and pair members sweeping through pack, body and orbs while unfolding (until the link meshes). Everything else the model reports is fixed in the schedule or vias.
- D-5c-5 (2026-10-13) The switch residual the promise model still reports after the search (guns through the body on the draw and stow legs, forearms against the moving gun, joint-limit and reach misses, unheld instants outside D-5c-4) is accepted as measured for now and filed as its own issue; the draw/stow sweep and the holders are fixed in a later plan.
- D-5c-6 (2026-10-13) The left hand catches the outgoing gun behind the right fist and slides onto its grip, with the pass at 1/4 of the stow; a palm counts as a holder only where its catch point lies on the gun.

## Planner decisions for this plan

- R-c1 **Two legs per gun, each eased.** One ease for everything, `s = armReadyEase(τ) = 3τ² − 2τ³` (PLAN-arm-weapon-ready R2).
  - Equip (current slot, `t` = `slotSwitchProgress`): leg E1 `τ = 2t` carries the gun from the stow `S` to `H = k_hand_over` in the pair's hold; leg E2 `τ = 2t − 1` carries it from `H` to the firing pose `G` in the right hand.
  - Unequip (just-left slot, `t` = `slotStowProgress`): leg U1 carries `G'` to its key `K` in a human hand; leg U2 carries `K` to `S` in the pair's hold.
  - Leg bounds: U1 is `τ = 2t` and U2 `τ = 2t − 1`, except under the side-arm compressed rule (`a` = the side-arm draw's share), where U1 is `τ = t/a` and U2 `τ = (t − a)/(1 − a)`.
- R-c2 **The gun's path in a leg.**
  - Centre: a quadratic Bézier from the leg's start centre through a via `V` to its end centre.
  - Axes: the eased slerp from the start axes to the end axes (unit quaternion of the relative rotation with `w >= 0`, `D^s`), re-orthonormalised as in PLAN-arm-weapon-ready.
  - Every leg's relative rotation is below 170° (asserted per gun, A6), so the slerp never meets the 180° ambiguity.
  - The vias are body-attached and searched per suit (the key legs E1 and U2 per carrier class, because the stows differ). Hand legs (E2, U1) add a part linear in the aim elevation, as PLAN-arm-weapon-ready R4.
- R-c3 **Who moves how.** All targets are evaluated on the current gun box, so hands and claws ride the moving gun.
  - The gun's holder is on the gun at every instant (R-c4).
  - A free hand blends with the ease from where it was to where it is going.
  - A pair member that lets go or takes over moves its links by an eased per-link direction slerp between its two poses (FK from the waypoint). A holding member solves its chain onto the moving end with the stand-off direction slerped from `rest_standoff`'s to `key_standoff`'s.
- R-c4 **Always held** (closes "the side-arm pistol floats unheld at the start of a slot switch", ISSUES "Weapon-arm-rails leftovers" (g)). The schedule:
  - E1: the pair's right member on its end. The right hand reaches `grip(H)` exactly at the key; both hold it at `τ = 1`.
  - E2: the right hand on `grip(gun)`. The left hand blends in to the steady or laser target on the moving gun, weighted by `steadyWeight` (5a).
  - U1: the right hand on `grip(gun)` until `k_outgoing_hand_pass` (the left-return case). The left hand blends onto `grip(gun, left)` by then and carries it to `K`. Own-flank returns stay in the right hand.
  - U2: the pair's key-side member (5b P3) on its end from `τ = 0`. The hand releases at `τ = 0` and blends to its incoming target.
  - Side-arm draw: the pair's right member from `t_out = 0`, as today.
- R-c5 **Speed (D-5-2).** Within each leg, sampled at `τ = k/100`, every quantity's step is at most `2 · total / 100 + f`, and its path is at most `2 · straight + 200 mm` (PLAN-arm-weapon-ready R5's numbers):
  - the gun's centre, `forward` and `up`;
  - each human hand's palm, upper-arm and forearm directions;
  - each pair link's direction.
  - Floors `f`: 0.5° and 1 mm.
- R-c6 **Pair motion around the legs.**
  - E1: the left (non-holding) member folds from its rest pose over E1.
  - E2: the right member folds from its key pose over E2.
  - U1: the key-side member unfolds from folded to its key-hold pose over U1, arriving on the gun's end at `τ = 1`.
  - U2: the other member unfolds from folded to its rest end over U2, arriving at `τ = 1`.
  - At a direct switch between two guns of the same pair (two small slots), the pair's members are each in one gun's schedule: the right member holds the incoming gun in E1 while the left member takes the outgoing gun only from U2. Their legs coincide in time (both 150 ms) and do not share a member at the same instant.

## Goal

Drawing a hand-held gun reads as a catch and a swing. The pair lowers the gun to the right hip, the right hand takes it there, and it swings up to the aim while the left hand comes in under it. Putting it away is the mirror: the left hand takes it down to the left hip, and the pair lifts it onto the back. At every frame some holder has the gun. No gun, hand, arm or pair link passes through the body, the pack, the orbs, the robot arms, another gun or each other. The motion is even and stays inside human joint ranges within the 150 ms switch. This finishes the step 5 brief and the player-model redesign.

## Scope

- In:
  - The leg rule (`handoverLegBox`), the paths data (`HandoverPaths` per suit), and their wiring:
    - `weaponBoxPoses` (equip), `unequipSwingPose` (unequip);
    - `humanArmPoses` (switch rules: both hands per R-c4);
    - `carrierArmPoses` (pair members per R-c3, R-c6);
    - `carrierGripperPoses` (the claws follow the holder).
  - The promise model `animation:handover_layout` (switch cases, violation kinds, consistency); the search stage `--handover` in `tools/arm_layout`; the searched rows; the assertions.
  - The closure of the measured switch items (A9).
  - Two scene scripts at 720p.
- Out (do not add):
  - Reload and melee arm motion (D-5c-2).
  - Robot-arm draws (`k_arm`, `k_large`; PLAN-arm-weapon-ready), except that the human arms of a switch to or from them follow this plan's free-hand blends.
  - Switch timing (sim): no sim value changes, and the hash is unchanged.
  - Key poses, pair layouts, mounts, stows (5a, 5b, steps 1 to 4).
  - Runtime checks (D-5-3).
  - High-detail meshes of the pairs.

## Current state (after PLAN-carrier-pairs)

- `src/unbound/animation/handover_pose.hpp`:
  - `SwingKey { k_stow, k_hand_over, k_hand_back }`, `swingKeyframe`, `blendWeaponPose`;
  - `unequipSwingPose` (`G' → K → S` in halves; the side-arm rule `blend(G', H, t/a)` then `blend(H, S, (t − a)/(1 − a))`);
  - `currentSlotNeedsHand`, `returnsBesideOwnFlank`.
- `src/unbound/animation/weapon_motion.hpp` `weaponBoxPoses`: pair-carried equip `S → H → G` in halves as `blendWeaponPose` (PLAN-utility-arm-layout, 5b).
- `src/unbound/animation/human_arm_pose.hpp` `humanArmPoses`:
  - the switch rules (`blend(ready_T, grip(H), 2t)`, then `grip(C)`; the left target `blend(ready_T, T, 2t − 1)`; the outgoing pass at `k_outgoing_hand_pass` = 1/12; the release blend to the incoming target with arrival `e`);
  - `settledHoldArms`, `steadyWeight`, `steadyMargin` (5a);
  - the inner-reach turn (`innerReachForward`).
- `src/unbound/animation/carrier_arm_pose.hpp`: 5b's pair rules (waypoint, stacked fold, holder rule, stored stand-offs). `CarrierArmPose::link_normal`.
- `src/unbound/animation/arm_ready_pose.hpp` (PLAN-arm-weapon-ready): `armReadyEase`, the Bézier and slerp construction of `armReadySolve`.
- `src/unbound/animation/{held_arm_model,carrier_layout,arm_layout}.hpp`: the 5a and 5b predicates and solids; `k_arm_ready_pitches` (13 values).
- `unbound/game/loadout.hpp`: `slotSwitchDuration` (hand-held 150 ms; side arm `/ k_sidearm_switch_divisor` = 15 ms; robot 400 ms). `animation/weapon_progress.hpp`: `slotSwitchProgress`, `slotStowProgress`.
- ISSUES "Mannequin-skeleton leftovers" (f)(c) "medium outgoing turn 18.62 deg" (the inner-reach turn mid-switch); the `humanArmPoses` inner-reach paragraph (15.5° promised, medium measured); ISSUES "Weapon-arm-rails leftovers" (g) "the side-arm pistol floats unheld at the start of a slot switch".

## Design

### 1. Paths data (modelling, `suit_geometry.hpp`)

```
struct HandoverVia { FrameOffsetMm level; FrameOffsetMm pitch; };   // pitch part zero for key legs
struct HandoverPaths {
    std::array<FrameOffsetMm, 2> equip_key;      // E1 via per carrier class (small, medium), chest frame
    HandoverVia equip_hand;                      // E2 via, chest frame, + pitch part
    HandoverVia return_hand;                     // U1 via to k_hand_back
    HandoverVia return_hand_own;                 // U1 via to k_hand_over (own flank)
    std::array<FrameOffsetMm, 2> return_key;     // U2 via from k_hand_back per class
    std::array<FrameOffsetMm, 2> return_key_own; // U2 via from k_hand_over per class
};
```

- `SuitGeometryInputs::handover_paths`; `SuitGeometry::handover_paths`.
- A class the suit lacks has zero entries.
- Static_asserted: every component is a multiple of 10 mm, with magnitude at most 1500 mm.
- The via of a hand leg at aim elevation `e` (degrees, clamped to ±89) is `level + pitch · e / 89`, rounded to whole mm per component (as `armReadyVia`).

### 2. Leg rule (animation, `handover_pose.hpp`; dep `:arm_ready` for `armReadyEase`)

- `handoverLegBox(from, to, via, τ)`:
  - `τ <= 0` gives `from` exactly, and `τ >= 1` gives `to` exactly.
  - Otherwise, with `s = armReadyEase(τ)`:
    - centre `(1−s)² from.c + 2s(1−s) via + s² to.c`;
    - axes: the relative rotation `D` from `from`'s axes to `to`'s (unit quaternion, `w >= 0`), and the result is `D^s` applied to `from`'s axes, re-orthonormalised (`forward`, then `right`, then `up = cross(right, forward)`);
    - half extents `to`'s.
- `handoverVia(state, aim, leg, carrier)` is the world via: `restPointOn(suit, torso, k_chest, offset)`, with `offset` from §1 for the leg and class (plus the pitch part for hand legs).
- Wiring:
  - `weaponBoxPoses` (pair-carried current slot): E1 `handoverLegBox(S, H, V_E1, 2t)` for `t <= 1/2`, E2 `handoverLegBox(H, G, V_E2, 2t − 1)` after, exactly `G` from `t = 1`.
  - `unequipSwingPose`: U1 `handoverLegBox(G', K, V_U1, τ1)`, then U2 `handoverLegBox(K, S, V_U2, τ2)`, with the leg bounds of R-c1. The vias are the own-flank ones when `K = k_hand_over`.
  - The side-arm compressed rule uses the own-flank vias (its key is `k_hand_over`).
  - `blendWeaponPose` stays for its other callers.
- Body motion: `S`, `H`, `K` and the vias are body-attached (chest or pelvis as their keys); `G`, `G'` are world-referenced (as before).

### 3. Human arms (animation, `human_arm_pose.hpp`)

With `X(t)` the gun's box of the leg in progress, `grip(X, w, side)` as before, and `ease` = `armReadyEase`:
- Equip:
  - Right hand: E1 `blendedHand(R0, grip(H, w, right), ease(2t))`, where `R0` is the right hand's target at the switch's start (the ready target, or its release target when it held the outgoing gun, below); E2 `grip(X(t), w, right)`.
  - Left hand:
    - E1: as the incoming rule's start (ready or laser, or the outgoing-gun rule);
    - E2: `blendedHand(L0, Lf(X(t)), ease(2t − 1))`, where `Lf(X)` is `settledHoldArms`' left target on box `X` (steady weighted by `steadyWeight`, or laser) and `L0` its target at `t = 1/2`.
- Unequip (outgoing pair-carried slot, `t_out`), left return:
  - Right hand: `grip(X, w, right)` until `k_outgoing_hand_pass`.
  - Left hand: `blendedHand(L_start, grip(X, w, left), ease(t_out / k_outgoing_hand_pass))` until then, `grip(X, w, left)` until the end of U1.
  - Own-flank return: the right hand holds until the end of U1.
  - After its release time `r`, a hand moves `blendedHand(grip(X(r)), T_incoming(t), ease((t − r)/(e − r)))` with the arrival `e` of today's rule.
- The inner-reach rule and the elbow hints are unchanged. Every arm is still a `solveTwoBone` of its target.
- The Doxygen's switch paragraphs are rewritten to this. The inner-reach "Measurement" and "medium measured" sentences are replaced by A3's promise.

### 4. Pairs (animation, `carrier_arm_pose.hpp/.cpp`)

- Holding member (E1 right member, U2 key-side member, the side-arm draw's holder):
  - `T` = its end of `X(t)`; the chain is solved to the pin-shifted `T'` as in PLAN-carrier-pairs Design §3;
  - the stand-off direction is `slerpUnit(n_rest, n_key, ...)` along the leg: in E1 from `n_rest` (at `τ = 0`) to `n_key` (at `τ = 1`) with `ease(τ)`; in U2 the reverse; both use 5b's candidate construction at the two indices;
  - `solveChain` as 5b.
- Transitioning member (R-c6): free link `i`'s polyline direction is `slerpUnit(d_from[i], d_to[i], ease(τ), c·Q.right)`, with the polyline by FK from the waypoint (`P_{k+1} = P_k + L · dir[k]`). The chain normal is `ĉ = slerpUnit(ĉ_from, ĉ_to, ease(τ), c·Q.right)`, and the links and pins are placed from the polyline and `ĉ` exactly as PLAN-carrier-pairs Design §3 (eccentric pins).
  - "From" and "to" are the member's pose at the leg's start and end, each computed by 5b's rules on that leg's end box.
  - At `τ = 1` an unfolding member is exactly on its target pose. So the takeover at the start of U2, and the rest at the end of U2, are continuous.
- `carrierGripperPoses` reads the same holder and targets (no rule change beyond following the arm).

### 5. Promise model (animation, new `src/unbound/animation/handover_layout.hpp/.cpp`, target `:handover_layout`)

Model frame, solids and predicates as 5a, 5b and `arm_layout`, at zero body motion and the pitches of `k_arm_ready_pitches`.

Switch cases per suit:
- Single equip: every gun of each pair's reach set (ball launcher exempt), from the melee slot.
- Single unequip: each such gun to the melee slot (left return).
- Own-flank unequip: each such gun to the arm slot with a railgun (`currentSlotNeedsHand(left)`).
- Side-arm draw: each such gun to the pistol.
- Direct pairs: the largest small and the largest medium gun both ways (medium, heavy); two small slots on suits whose `capacity.small >= 2`, the largest and the smallest small gun both ways.

Samples:
- Clip: `t = k/40`, `k = 0..40`, over the switch (both legs of both guns, and the side-arm schedule).
- Evenness: `τ = k/100` per leg.

Violations `HandoverViolationKind`, one per `(case, pitch, leg, subject, kind)` with the first obstacle:
- Gun subjects (each moving gun):
  - `k_gun_body` (drawn layer, human arm kinds excluded);
  - `k_gun_orb`;
  - `k_gun_stow` (other slots' stows, zero margin);
  - `k_gun_arm` (robot arms and their hanging guns, within the segment radius);
  - `k_gun_gun` (the other moving gun).
- Pair subjects: 5b's `k_link_*` kinds at each sample, against the moving guns too (own gun excepted near the effector).
- Human subjects (each arm that is not `k_ready`):
  - `k_hand_limits` (table or greenlight);
  - `k_hand_limb`;
  - `k_hand_gun` (upper arm, elbow, forearm vs both moving guns; hands exempt as 5a);
  - `k_hand_reach`: a gripping hand's wrist target beyond `k_hold_reach_fraction · R`.
- `k_unheld`: at a clip sample, neither a gripping hand's palm is on its grip target (1e-6 mm, within reach) nor a holding member's effector on its end (`k_arm_chain_target_tolerance_mm`).
- `k_uneven` and `k_long`: R-c5 per leg and quantity.

Results and consistency:
- `handoverViolations(table, paths, suit)` → sorted vector, pure, deterministic.
- Consistency: for the table's paths, the model's boxes, arms and pairs at `t = k/10` equal `weaponBoxPoses`, `unequipSwingPose`, `humanArmPoses` and `carrierArmPoses` of the model state (zero motion) within 1e-6 mm.

### 6. Search (`tools/arm_layout --handover`)

- `searchHandoverPaths(type, table)`: the vias in the order E1 (small, medium), U2 (small, medium, then own), E2, U1, U1-own.
  - Each via is descended on its components (level, then pitch for hand legs) with moves ±10, ±20, ±40, ±80 (minus first), admissible within ±1500 mm.
  - Objective (lexicographic): (`handoverViolations` count over the cases using that via, then the sum of the gun centre's path lengths in those cases).
  - Take the best move (earliest on ties) if strictly better; repeat until no move improves. Then one more sweep over all vias in the same order, until no via improves.
- Starts per via: (s1) the midpoint of the leg's end centres at level aim, moved up by 100 mm; (s2) the midpoint moved outward (`c·right`, the key's side) by 150 mm; (s3) the midpoint. All run; the best by (count, length, start order).
- Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --handover [--verbose]`. It prints `.handover_paths = {...}` to paste, the count and the length, and with `--verbose` every violation as `case pitch leg subject kind obstacle`.
- `HandoverSearchResult { HandoverPaths paths; std::size_t violations; I64 length; }`. Deterministic.

### 7. Scene shots (art critic; `--size 1280x720` only)

Output `generated/sv/weapon-handover/<script>/<suit>/`, `--suit-model body`. The loadout is the suit's fullest hand-held loadout (the coder writes the gun names, the largest small and medium guns, as 5b).

| Script | What | Settings |
|---|---|---|
| `handover_a_draw_stow.sh` | Equip of slot 1 from the melee slot, then its stow back, at pitch 0 and −45 | `--do "switch:0@0,look:0,<p>@0,switch:1@300,switch:0@600"`, `--at 300,315,330,345,360,375,390,405,420,435,450` (the draw, every 15 ms) and `--at 600,615,...,750` (the stow); cameras `front`, `side`, `back` |
| `handover_b_direct.sh` | Direct small↔medium switch (medium, heavy) and the pistol draw while a small gun leaves | `--do "switch:1@0,switch:2@300"` `--at 300,315,...,450`; `--do "switch:1@0,switch:<pistol slot>@300"` `--at 300,303,306,309,312,315,330,...,450`; cameras `front`, `side` |

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp
/// \brief A hand leg's via: chest-frame offset `level` plus `pitch * e / 89` for an aim of
///   elevation `e` degrees (clamped to +-89), rounded per component. PLAN-weapon-handover R-c2.
struct HandoverVia { FrameOffsetMm level; FrameOffsetMm pitch;
                     constexpr bool operator==(HandoverVia const&) const = default; };
/// \brief The searched vias of a suit's hand-held switch legs (PLAN-weapon-handover Design §1),
///   chest frame, indexed by carrier class (0 small, 1 medium) where a leg depends on the stow.
///   Every component a multiple of 10 mm, `|.| <= 1500`; zero for a class the suit lacks.
struct HandoverPaths { std::array<FrameOffsetMm, 2> equip_key; HandoverVia equip_hand;
    HandoverVia return_hand; HandoverVia return_hand_own; std::array<FrameOffsetMm, 2> return_key;
    std::array<FrameOffsetMm, 2> return_key_own;
    constexpr bool operator==(HandoverPaths const&) const = default; };

// src/unbound/animation/handover_pose.hpp
/// \brief The gun's box along one switch leg (PLAN-weapon-handover R-c2): `from` exactly at
///   `tau <= 0`, `to` exactly at `tau >= 1`; between, with `s = armReadyEase(tau)`, the centre on
///   the quadratic Bezier `from.center -> via -> to.center` at `s` and the axes `D^s` applied to
///   `from`'s (`D` the rotation from `from`'s axes to `to`'s as a unit quaternion with `w >= 0`;
///   identity slerp), re-orthonormalised (`forward`, `right` orthogonal to it, `up = cross(right,
///   forward)`); half extents `to`'s. Continuous in `tau`; axes unit, orthogonal, right-handed.
///   Pure. \pre both boxes' axes unit, orthogonal and right-handed; the rotation from `from` to
///   `to` below 179 degrees.
[[nodiscard]] WeaponBoxPose handoverLegBox(WeaponBoxPose const& from, WeaponBoxPose const& to,
                                           Vec3<Length> const& via, double tau);

/// \brief Which switch leg (R-c1).
enum class HandoverLeg : std::uint8_t { k_equip_key, k_equip_hand, k_return_hand,
                                        k_return_key };

/// \brief The world via of `leg` for `slot`'s gun of `state` at `aim`: `restPointOn(suit, torso,
///   k_chest, o)` with `o` the leg's offset of `suitGeometry(suit).handover_paths` for the slot's
///   carrier class (the own-flank entry when `own_flank`), plus the pitch part for the hand legs
///   (`e` the aim frame's elevation clamped to +-89). Body-attached. Pure.
/// \pre `aim.frame` unit; `slot` pair-carried (`k_small` or `k_medium`); `motion` finite.
[[nodiscard]] Vec3<Length> handoverVia(PlayerState const& state, WeaponAim const& aim,
    InventorySlot slot, HandoverLeg leg, bool own_flank, BodyMotion const& motion = {});

/// \brief (changed) The just-left pair-carried slot's box at stow progress `t`: U1
///   `handoverLegBox(G', K, handoverVia(.., k_return_hand, own), tau1)` then U2
///   `handoverLegBox(K, S, handoverVia(.., k_return_key, own), tau2)`, `K` and `own` as
///   PLAN-carrier-pairs (`returnsBesideOwnFlank`), leg bounds halves, or `a` under the side-arm
///   compressed rule (own-flank vias). Exactly `S` at `t = 1`. \pre as before.
[[nodiscard]] WeaponBoxPose unequipSwingPose(PlayerState const& state, WeaponAim const& aim,
    InventorySlot slot, double t, BodyMotion const& motion = {});

// src/unbound/animation/weapon_motion.hpp
/// \brief (changed) ... a pair-carried current slot: E1 `handoverLegBox(S, H, V_E1, 2t)` for `t
///   <= 1/2`, E2 `handoverLegBox(H, G, V_E2, 2t - 1)` after, exactly `G` from `t = 1` ...
[[nodiscard]] std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count>
weaponBoxPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
               BodyMotion const& motion = {});

// src/unbound/animation/human_arm_pose.hpp, carrier_arm_pose.hpp
// humanArmPoses, carrierArmPoses: (changed) Doxygen states Design §3 and §4 per leg; every
// promise of the switch is A3's (handoverViolations empty).

// src/unbound/animation/handover_layout.hpp  (new target :handover_layout)
/// \brief A switch case of the promise set (Design §5): suit, outgoing and incoming slot
///   contents, pitch.
struct HandoverCase { suit::SuitType suit; SlotWeapons weapons; InventorySlot from;
                      InventorySlot to; I32 pitch_deg; };
/// \brief Every case of Design §5 for `suit`, deterministic order. \pre `suit` valid.
[[nodiscard]] std::vector<HandoverCase> handoverCases(suit::SuitType suit);
enum class HandoverSubject : std::uint8_t { k_gun_in, k_gun_out, k_pair_small_left,
    k_pair_small_right, k_pair_medium_left, k_pair_medium_right, k_hand_left, k_hand_right };
enum class HandoverViolationKind : std::uint8_t { k_gun_body, k_gun_orb, k_gun_stow, k_gun_arm,
    k_gun_gun, k_link_body, k_link_pack, k_link_orb, k_link_stow, k_link_arm, k_link_pair,
    k_link_human, k_hand_limits, k_hand_limb, k_hand_gun, k_hand_reach, k_unheld, k_uneven,
    k_long };
/// \brief One violation: case index, leg (`HandoverLeg`), subject, kind, first obstacle. Totally
///   ordered by these fields.
struct HandoverViolation { std::size_t case_index; HandoverLeg leg; HandoverSubject subject;
    HandoverViolationKind kind; std::size_t obstacle;
    auto operator<=>(HandoverViolation const&) const = default; };
/// \brief Every violation of `paths` over `handoverCases(suit)` (Design §5), one per (case, leg,
///   subject, kind) with the first obstacle, sorted. Empty means every hand-held switch keeps the
///   gun held, clip-free, within the joint limits (or greenlit), in comfortable reach and even
///   (A3). Pure, deterministic. \pre `table.suit == suit`.
[[nodiscard]] std::vector<HandoverViolation> handoverViolations(JointLimitTable const& table,
    HandoverPaths const& paths, suit::SuitType suit);

// tools/arm_layout/layout_search.hpp  (addition)
struct HandoverSearchResult { HandoverPaths paths; std::size_t violations; I64 length; };
/// \brief Design §6; deterministic; `violations == handoverViolations(table, paths,
///   type).size()`. \pre `type` valid; `table.suit == type`.
[[nodiscard]] HandoverSearchResult searchHandoverPaths(suit::SuitType type, JointLimitTable const& table);
```

## Acceptance criteria

Each holds for every suit and carrier class, at every pitch of `k_arm_ready_pitches`.

- A1 The rows' `handover_paths` are the tool's output (or a logged hand edit), with the §1 relations static_asserted.
- A2 The ends are exact: the equip box is `S` at `t = 0`, `H` at `t = 1/2` and `G` at `t = 1`; the unequip box is `G'`, `K`, `S` likewise. The pair and hand poses at the keys equal 5b's proven key poses.
- A3 `handoverViolations(table, suit paths, suit)` is empty: asserted. That covers always held, no clip, the joint limits, comfortable reach, and even motion without detours.
- A4 Consistency (Design §5).
- A5 No sim value changes; the hash is unchanged. No runtime check is added (the reviewer checks the diff).
- A6 Every leg's rotation from start to end axes is below 170°, for every gun (asserted; R-c2's precondition margin).
- A7 5a's A4 and A5 and 5b's A3 still hold.
- A8 Smoke (Test contract) passes.
- A9 ISSUES items closed: "Mannequin-skeleton leftovers" (f)(c) "medium outgoing turn"; "Weapon-arm-rails leftovers" (g) "the side-arm pistol floats unheld"; the inner-reach "measured" wording in `humanArmPoses`.
- A10 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The two scripts run at 1280×720.

## Test contract

Never pin via values, path lengths or the search's start order. Pin `armReadyEase`, the leg bounds, the R-c5 factors (documented contracts) and `k_outgoing_hand_pass` as a relation (the pass happens before the end of U1).

- `handoverLegBox`:
  - exact ends; Bézier centre at `τ` = 1/4, 1/2, 3/4;
  - for a pure rotation about one axis, the axes are that rotation eased (no roll);
  - axes orthonormal and right-handed;
  - continuity near 0 and 1 (1e-6 in `τ` moves at most 1e-3 mm);
  - deterministic.
- `handoverVia`: equals its formula at `e` = −89, 0, 89, clamped beyond; the class index follows the slot's carrier; own-flank selection; follows the chest under motion.
- `weaponBoxPoses`, `unequipSwingPose`: the leg schedule (A2), the side-arm compressed bounds, own-flank selection.
- `humanArmPoses` (switch): the right palm on `grip(H)` at `t = 1/2`; on `grip(X(t))` in E2; the left hand on `grip(X)` from `k_outgoing_hand_pass` to the end of U1 (left return); release continuity (no palm jump between `t` and `t + 1e-6`).
- `carrierArmPoses` (switch): the holder's effector on its end of `X(t)` in its legs; transitioning members exactly on their end poses at leg ends; link lengths exact; `link_normal` unit.
- `handoverViolations`:
  - A3, A4;
  - hand-made breaks:
    - an E2 via 1500 mm in front gives `k_long` or `k_uneven`;
    - an E1 via inside the pelvis gives `k_gun_body`;
    - a U1 via behind the pack (through it) gives `k_gun_body` or `k_gun_stow`;
    - a schedule mutation in the model's test seam (the right hand released at `t = 0` of E2) gives `k_unheld`;
  - sorted, deterministic.
- `searchHandoverPaths`: determinism, recount, admissibility; the light run required (may be `size = "large"`).
- Smoke: a `stepWorld` scenario per suit with the fullest hand-held loadout, cycling through every slot pair both ways while standing, then while walking at 3 m/s, at pitches −45, 0, 45.
  - Every frame: finite poses; at least one holder on each moving gun (palm on grip, or effector on end, as A3's `k_unheld`); exact segment and link lengths.
  - The gun centre's step between consecutive ticks is at most `3 · S / N + 1 mm`, with `S` the leg's path and `N` its tick count, at the tick rate (PLAN-arm-weapon-ready's smoke bound).
- Must not be tested: via values; the exact shape of paths beyond the formula; reload and melee; robot-arm draws.

## Playtest steps

Settings: each suit, 1280×720, third person (front and side) and first person, the fullest hand-held loadout. To see the motion, slow the local session to 10 % with the development time scale (Keypad − eighteen times from 100 %, KEYS.md `bind_time_slower`; Keypad * resets), then judge at full speed.

1. Draw a small gun, then a medium gun (medium, heavy), from the melee slot, at level aim and at −45°.
   - Correct (slow):
     - the pair lowers the gun to the right hip, muzzle down;
     - the right hand meets it there; a brief catch;
     - the gun swings up to the aim in the right hand while the left hand comes in under the fore-end;
     - the right pair arm folds onto the pack's side.
   - Full speed: a crisp, readable draw, no pop.
   - Wrong: the gun through the hip or thigh; the hand arriving after the gun has left; an elbow flipping; a pair link through the hand.
   - Over-corrected: a wide or slow arc that makes 150 ms feel sluggish.
2. Put the gun away by switching to the melee slot.
   - Correct (slow): the right hand passes the gun to the left hand at once; the left hand brings it to the left hip; the left pair arm takes it and lifts it onto the back.
3. Direct switch small↔medium (medium, heavy), and to the pistol.
   - Correct: the two guns pass on opposite sides without touching; the pistol draw is instant, and the old gun is never left floating.
4. First person at level aim: the draw enters from the lower right, and the gun never covers the crosshair before it settles.

## Sequencing

1. **Data and leg rule with placeholder vias (green; presentation).** `HandoverVia`, `HandoverPaths` with each via at its leg's start (s3, the midpoint), `handoverLegBox`, `handoverVia`, the wiring in `weaponBoxPoses` and `unequipSwingPose`; their tests.
2. **Arms and pairs (green).** Design §3 and §4 in `humanArmPoses`, `carrierArmPoses`, `carrierGripperPoses`; their tests.
3. **Model (green).** `:handover_layout` (deps `:held_arm_model`, `:carrier_layout`, `:arm_layout`, `:handover`, `:human_arm`, `:carrier_arm`, `:weapon`, `:joint_limits`, modelling), consistency A4, breaks, a `[measured]` log of the placeholder counts.
4. **Search (green).** `searchHandoverPaths`, `--handover`, the library test; run all suits with `--verbose`; save the outputs in the run log.
5. **Rows (green).** Paste `.handover_paths`.
6. **Assertions (green).** A3, A6 and the smoke; A9's closures for the write-back.
7. **Pictures.** The two scripts.

The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/{handover_*,weapon_motion,human_arm_pose,carrier_*,gripper_pose,held_arm_model}` or `tools/arm_layout`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards it to the developer):
- (1) The best paths leave violations on some suit. Paste them anyway, mark A3 as measured for that suit, and report the `--verbose` list grouped by (case kind, leg, subject, kind).
  - If they are all `k_uneven` on the 15 ms side-arm U1 leg: the developer decides whether that leg may be exempt (no hand holds the gun then).
  - If they are all `k_hand_*` at the keys: 5b's key proof is not holding mid-leg near the key; report the `τ`.
- (2) A6 fails for some gun (a leg rotation of 170° or more). Report the gun and leg; a via cannot fix a rotation, so the key or stow orientation is the developer's call.
- (3) Any test outside this plan's families fails, including 5a's or 5b's assertions.

## Out of scope / follow-ups

- Reload and melee arm motion under the same predicates (D-5c-2), from 5a's report.
- A sound cue for the catch at the key (sound design pass).
- High-detail pair meshes (5b follow-up).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: 150 ms, the per-leg ease;
  - inherited: the ease, R5's factors and floors, 13 pitches, the 1/40 and 1/100 samples, ±1500 mm, the search moves, `k_outgoing_hand_pass`, the smoke bound;
  - engineering: the 170° margin, the starts (+100 up, 150 out), the scene times.
- [x] No new dependency edge violates MAP.md:
  - `animation:handover` → `:arm_ready` (no cycle: `:arm_ready` includes nothing of `:handover`);
  - `animation:handover_layout` → animation targets and modelling;
  - `tools/arm_layout` → `:handover_layout`.
- [x] Simulation invariants hold: presentation only, hash unchanged, no runtime check.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
