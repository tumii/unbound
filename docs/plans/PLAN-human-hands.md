# PLAN-human-hands: a flat palm and three digit groups in front of a real wrist

Status: ready (start only after PLAN-human-proportions is merged; paths and numbers below are post-merge)
High pair: yes (it rewrites the target logic of `humanArmPoses` and the wrist laser's placement, both of which took fix rounds before; ten existing suites change)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "improve fidelity (esp. hands w/ fingers, arm with grippers) to prepare for more movements"
- "3 groups are fine for hands"
- Hand build, asked and answered 2026-09-30: "Flat palm in front of the wrist": "Replace the ball with a palm box ahead of the wrist plus the three digit groups. ... the wrist and the palm centre become different points, so every grip target in the arm posing (trigger grip, steady hand, hand-over catch, reload, melee) and the laser clearance promise must be re-derived and re-tested. ... I would split robotic grippers into their own plan."
Concept sources: `csvs/unbound - armors - public summary.csv` rows "side arm": "is attached to right arm with some mechanic that can snap it into the right hand at any time"; "targeting laser": "wrist mounted on left arm, thus also available at any time, even when holding any weapon"; "melee weapon": "is attached to left arm such that it can be drawn at any time".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Each human hand becomes a palm box with a thumb, an index finger and one block for the other three fingers, two segments each, in front of a wrist joint, and it closes, opens and points according to what the arm is doing.
Today a hand is one ball centred on the wrist point, which is the most visible "toy" element in first person and in every weapon hand-over.
The arm's wrist becomes a true joint: grips place the palm, and the wrist follows from the palm and the hand's direction.

## Scope

- In:
  - `unbound/modelling/suit/hand.hpp`: hand geometry in integer mm, derived from `BodyProportions`; `SuitGeometry::hand`, `suitHand`.
  - `BodyPartKind::k_hand` becomes `k_wrist_joint` (a joint ball like the elbow's).
  - `HumanArmPose` gains the hand's direction and grip; `humanArmPoses` places the palm on every target and solves the wrist behind it.
  - `src/unbound/animation/hand_pose.hpp` (`:hand`): the seven posed boxes of a hand, the grips, `humanHandPoses`.
  - `posedSkeleton`: the hand bone takes the hand's axes.
  - The wrist laser box moves onto the back of the left hand; its clearance promise is restated against the hand parts.
  - `pistolMagazinePose` restated against the hand parts.
  - Both renderers draw the hand parts (third person, first-person arms, 2D slice).
- Out (non-goals and follow-ups):
  - Robotic grippers on the utility arm, the large arm and the carrier pairs: the next plan (PLAN-robot-grippers). `armPose`, `carrierArmPoses` and their hand sphere are not touched.
  - No wrist angle limit: the angle between forearm and hand is whatever the hold gives.
  - No per-finger animation beyond the four grips; no finger on the actual trigger box geometry.
  - No change to `firingWeaponPose`, the firing mounts, or anything in `physics/`.
  - The switch, hand-over and reload schedules (who holds what at which progress) keep their timing exactly.
  - `derivedHandover`'s formula is not changed unless fallback 1 applies.

## Current state

- `unbound/modelling/suit/body.hpp`: the body's `k_hand` part is a sphere at the wrist joint, radius `arm_radius * 6 / 5`.
- `unbound/modelling/suit/suit_geometry.hpp`: a `static_assert` that the hand sphere is larger than the weapon trigger box's half diagonal; `detail::bodyHolds` exempts `k_forearm` and `k_hand` from the capsule-radius bound and checks the wrist is forward of the elbow through the `k_hand` part.
- `src/unbound/animation/human_arm_pose.hpp`: `HandHold`, `HumanArmPose {shoulder, elbow, wrist, hold}`, `humanArmPoses` (every non-ready arm is `solveTwoBone` to a wrist target), `fistGripPoint`, `leftSteadyPoint`, `meleeHandPoint`, `wristLaserBox`, `wristLaserPoint`, `detail::handRadius`, `detail::loweredBox`, `detail::clampedToReach`.
  The wrist targets today, per hold: `k_grip` `fistGripPoint(X, weapon, h)` for a gun pose `X` (the firing pose, a hand-over key, a blend, an unequip pose); `k_steady` `leftSteadyPoint(B lowered by h, left shoulder, 0.95 R)`; `k_laser` `left shoulder + aim.frame * 0.98 R`; `k_melee` `meleeHandPoint`; `k_reload` the magazine centre or the breech point, clamped to reach; `k_ready` the rest wrist. `h` is the hand sphere radius, `R = upper_arm_length + forearm_length`.
- `src/unbound/animation/skeleton_pose.hpp` (PLAN-skeleton-joint-tree): `posedSkeleton`; the hand bone's axes equal its forearm's.
- `src/unbound/animation/weapon_motion.hpp`: `pistolMagazinePose` keeps the loose magazine outside the hand spheres; `idleWeaponPose`'s forearm rests read elbow and wrist only.
- `src/unbound/animation/body_pose.hpp`: `posedBodyPartPoses`.
- Renderers: `render/entity_effects.cpp` `addSuitBody`, `addFirstPersonArms` (elbow joint, forearm, hand, plus the wrist laser box); `render/renderer.cpp` (2D) draws the posed body and the wrist laser box; `render/entity_visual_tuning.hpp` `bodyPartTone` darkens joints and hands.
- Consumers of `wristLaserPoint`: `render/entity_effects.cpp` (`wristAnchoredBeam`), `app/preview_overlays.cpp`.
- ISSUES.md "Laser-beam-glow leftovers" (the fist-clip fix, decisions D21 and D22) describes the promise this plan restates. STATUS.md sections "PLAN-held-weapon-poses", "PLAN-laser-beam-glow", "PLAN-reload-and-flag-reach".

## Design

### Hand frame and geometry (modelling, integer)

The hand frame has its origin at the palm centre, `forward` from the wrist toward the knuckles, `up` out of the back of the hand, `right = cross(forward, up)`.
Offsets are `FrameOffsetMm` `(right, forward, up)`.
The table describes the right hand; the left hand is its mirror (`mirroredAcrossRight` of every knuckle).
The thumb is on the right hand's `-right` side.

With `Lh = forearm_length * 18 / 25` (hand length, palm plus fingers):

| Quantity | Formula | Light / medium / heavy (mm) |
|---|---|---|
| `palm_half.right` (`a`) | `Lh * 11 / 50` | 41 / 46 / 51 |
| `palm_half.forward` (`b`) | `Lh / 4` | 47 / 53 / 58 |
| `palm_half.up` (`c`) | `Lh / 12` | 15 / 17 / 19 |
| digit half thickness (`t`), every digit | `Lh / 16` | 11 / 13 / 14 |
| finger lengths, proximal / distal (index and mitt) | `Lh * 3 / 10`, `Lh / 5` | 57, 38 / 63, 42 / 70, 46 |
| thumb lengths, proximal / distal | `Lh / 4`, `Lh / 5` | 47, 38 / 53, 42 / 58, 46 |
| index: knuckle, half width | `(-(a * 3 / 4), b, 0)`, `a / 4` | |
| mitt: knuckle, half width | `(a / 4, b, 0)`, `a * 3 / 4` | |
| thumb: knuckle, half width | `(-a, 0, 0)`, `t` | |
| `wrist_to_palm` (`o`) | `b + arm_radius * 9 / 10` | 92 / 111 / 134 |
| `grip_span` | `a + t` | 52 / 59 / 65 |

(`Lh` = 190, 212, 234 for forearms 265, 295, 325; every `/` truncates.)

`o` puts the palm's rear edge on the far end of the forearm capsule's round cap, so the cap reads as the wrist and the palm is never inside the forearm.
`grip_span` is how far a closed hand reaches from the palm centre toward its thumb side (the palm edge plus the folded thumb's half thickness).

The body's `k_hand` sphere becomes `k_wrist_joint`: same place (the wrist joint), radius `arm_radius` (as the elbow joint), same `bodyPartBones` (`{hand, hand}`), same position in the part order. The part count stays 26.

### Grips (animation)

`HandGrip`: `k_open`, `k_relaxed`, `k_fist`, `k_trigger`. Each digit segment turns about its hinge toward the palm side (`-up`) by a curl angle:

| Grip | Thumb (proximal, distal) | Index | Mitt |
|---|---|---|---|
| `k_open` | 0, 0 | 0, 0 | 0, 0 |
| `k_relaxed` | 30, 30 | 30, 30 | 30, 30 |
| `k_fist` | 90, 90 | 90, 90 | 90, 90 |
| `k_trigger` | 90, 90 | 45, 45 | 90, 90 |

Degrees. `k_open` and the 90-degree curls of `k_fist` are structural (the bounds below rely on them); the 30 and 45 degree values are engineering choices to be judged in pictures and must not be pinned by tests.

### Hand targets

`humanArmPoses` no longer computes wrist targets. For each arm it computes a hand target: a palm point `P`, the hand's `forward` `f` and `up` `u` (unit, orthogonal), and a grip. The wrist target is `P - f * o`, and the arm is `solveTwoBone(shoulder, wrist target, upper_arm_length, forearm_length, hint)` as today. `s` is +1 for the right hand and -1 for the left.

| Hold | Palm point `P` | `f` | `u` | Grip |
|---|---|---|---|---|
| `k_ready` | rest wrist `+ f * o` (the wrist stays the rest wrist, the arm is exactly the ready pose) | unit(rest wrist - rest elbow) | `levelUp(f, heading.right)` | `k_relaxed` |
| `k_grip` on a gun pose `X` of weapon `w` | `gripPalmPoint(X, w, side)` = `fistGripPoint(X, w, grip_span) + X.right * s * (k_weapon_trigger_half_extents.right + c)` | `X.forward` | `X.right * s` | right hand `k_trigger`, left hand `k_fist` |
| `k_steady` on the grip box `B` | `W + f * o` with `W = leftSteadyPoint(B', left shoulder, 0.95 R)` and `B'` = `B` moved by `-B.up * c - B.forward * o` | `B.forward` | `-B.up` | `k_open` |
| `k_laser` | `W + f * o` with `W = left shoulder + aim.frame * 0.98 R` (the wrist target is unchanged) | `aim.frame` | `levelUp(f, heading.right)` | `k_fist` |
| `k_melee` | `W + f * o` with `W = meleeHandPoint(state, q)` (unchanged) | the swing direction `meleeSwingDirection(yaw, pitch, sweep)` of that progress | `levelUp(f, heading.right)` | `k_fist` |
| `k_reload` | the plan point `X(p)` (magazine centre or breech point), then the wrist `P - f * o` clamped to reach `R` from the shoulder and `P` moved with it | `G.forward` (`G` the held gun's firing pose) | `-G.up` | `k_fist` |

`levelUp(f, side)`: world up made orthogonal to `f` and normalised; when that is shorter than 1e-6, `side` made orthogonal to `f` and normalised (the rule `wristLaserBox` uses today).

In `k_grip` the back of the hand faces outward and the thumb is on top: the hand's thumb side reaches `grip_span` above the palm centre, and `fistGripPoint(X, w, grip_span)` puts the palm centre exactly that far below the gun's bottom face, so nothing of the hand rises into the gun. The palm's inner face lies on the trigger box's outer side face.
In `k_steady` the palm lies flat under the gun's bottom-left edge, its top face on the bottom face; `leftSteadyPoint` is called on a box shifted back by `o`, so the point it returns is the wrist and the reach test stays a test on the wrist.

Blends. Wherever today's `\detail` blends two wrist targets linearly (`A + (B - A) * s`: the switch blend from the ready wrist, the catch schedule, the outgoing gun's release, the reload's hand-in and hand-out windows), the new rule blends the two hand targets with the same parameter: `P = P_A + (P_B - P_A) * s`; `f` = `f_A + (f_B - f_A) * s` normalised (`f_A` when shorter than 1e-6); `u` = `u_A + (u_B - u_A) * s` made orthogonal to `f` and normalised (`levelUp(f, heading.right)` when shorter than 1e-6); the grip is `B`'s from `s >= 1/2`, else `A`'s. The schedules, parameters and thresholds are untouched. The reload's elbow blend toward the ready elbow stays as it is.

The wrist is always `P - f * o` of the blended target, solved by the two-bone solve, so `|elbow - shoulder|` and `|wrist - elbow|` keep the suit's lengths for every non-ready arm, and `palm centre == wrist + hand_forward * o` for every arm.

### Wrist laser

The box moves from "on top of the fist ball, along the forearm" to the back of the left hand, along the hand.
With the left hand's palm centre `P`, axes `f`, `u`, `r = cross(f, u)`, `ar` the suit's `arm_radius`: `forward = f`, `up = u`, `right = r`; half extents `(ar * 3/10, ar / 5, ar / 2)` (unchanged ratios); centre `P + u * (c + ar / 5) + f * (b + t - ar / 2)`.
Its bottom face lies on the palm's top face and its front face is in the plane `b + t` ahead of the palm centre, which is the closed hand's foremost plane. The beam leaves the front face centre.
While the left arm is the pointed laser arm the hand is `k_fist` with `f = aim.frame`, so every hand part is behind the beam's start plane and below the box, and a beam whose direction has a positive `f` component cannot enter the hand. This replaces the sphere clearance promise of decision D22.

### Pistol magazine

`pistolMagazinePose` keeps its schedule. Two placements change:
- sliding out (`p < 0.2`): the travel is `max(k_pistol_magazine_out_mm, 2 * grip_span - k_weapon_trigger_half_extents.up + e)` (the right hand now reaches `2 * grip_span` below the gun's bottom face);
- in the left hand (`0.2 <= p < 0.8`): centre `P + f * (b + t + e)` with `P`, `f` the left hand's palm centre and forward, `e` the magazine box's half diagonal: just ahead of the closed hand.

### Rendering

- `addSuitBody` (`k_body` model): after the body parts, the seven boxes of each hand of `humanHandPoses(state, aim, now)` through `addOrientedBox`, in the tone `bodyPartTone` gives `k_wrist_joint` (the darkened body colour, as the hand ball had). The wrist laser box is drawn as before, from `wristLaserBox`.
- `addFirstPersonArms`: the `k_elbow_joint`, `k_forearm` and `k_wrist_joint` parts, both hands' seven boxes, the wrist laser box.
- 2D (`render/renderer.cpp`): both hands' boxes through the routine that draws weapon box rectangles, left side before right side as the body parts are ordered.
- Cost: 14 more opaque box draws per drawn suit. The capsule model draws none of them.

### Files and dependency direction

- New `unbound/modelling/suit/hand.hpp` in `//unbound/modelling:suit` (includes `body_proportions.hpp`, `frame_offset.hpp`, `weapon/weapon_geometry.hpp` for the trigger box; `:suit -> :weapon` exists). `suit_geometry.hpp` includes it.
- `human_arm_pose.hpp` (`:human_arm`): `HandGrip`, the new `HumanArmPose` fields, `gripPalmPoint`, `palmCenter`; `detail::handRadius` is deleted.
- New `src/unbound/animation/hand_pose.hpp`, target `:hand` (header-only; deps `:human_arm`, `:skeleton`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/modelling:suit`, `//unbound/modelling:frame_offset`). `:weapon` (for `pistolMagazinePose`) and the render targets that draw bodies gain the dep `:hand`.
- No new package edge (`render -> animation`, `animation -> modelling` exist).
- `:human_arm` still must not include `body_pose.hpp` or `weapon_motion.hpp`; `:hand` must not be included by `:human_arm` or `:skeleton`.

No thread, config, binding, wire or map change. The simulation reads none of this.

### Numbers

Every ratio in the geometry table is an engineering choice (a hand 18/25 of the forearm long, as wide as 44 % of its length, split half palm and half fingers), first values to be judged in pictures; they live in `buildHand`. `o` and `grip_span` are derived as stated. The curl angles live in `digitCurl`. The laser box ratios are PLAN-laser-beam-glow's.

### Fallbacks

1. `HumanArmReachTest.TheRightHandReachesEverySmallCarrierGunAtTheHandOverKey` (now a relation on the wrist, `gripPalmPoint(H) - H.forward * o`) fails on a suit: re-derive `derivedHandover` by its documented rule (the smallest move of the anchor among the landmark heights and depths for which the wrist is within `upper_arm_length + forearm_length` on every suit), update its Doxygen, report the margins.
2. `HumanArmReachTest.TheRightShoulderReachesTheGripOfEveryHandHeldWeaponAtEveryPitch` fails: stop and report the suit, weapon and pitch. Do not move a firing mount in this plan.
3. `static_assert` "the palm covers the grip" fails for a suit: raise the `11 / 50` width ratio to the next `k / 50` that holds for every suit and report it.

### Public API sketch

```cpp
// unbound/modelling/suit/hand.hpp

/// \brief The digit groups of a hand: the thumb, the index finger, and the other three fingers as
///   one block.
enum class Digit : U8 { k_thumb, k_index, k_mitt, k_count };

/// \brief One digit of the right hand, in the hand frame (origin at the palm centre, `forward`
///   from the wrist toward the knuckles, `up` out of the back of the hand, `right = cross(forward,
///   up)`): `knuckle` is the centre of its hinge on the palm; two segments of `proximal_length` and
///   `distal_length`; `half_width` along its hinge axis; `half_thickness` across.
struct DigitGeometry {
    FrameOffsetMm knuckle;
    MilliMeterI32 proximal_length;
    MilliMeterI32 distal_length;
    MilliMeterI32 half_width;
    MilliMeterI32 half_thickness;
    constexpr bool operator==(DigitGeometry const&) const = default;
};

/// \brief A suit's right hand; the left hand is its mirror (`mirroredAcrossRight` of every
///   knuckle). `wrist_to_palm` is the distance from the wrist joint to the palm centre along the
///   hand's `forward`. `palm_half` is the palm box's half extents. `digits` is indexed by `Digit`.
///   `grip_span` is how far a closed hand reaches from the palm centre toward its thumb side.
struct HandGeometry {
    MilliMeterI32 wrist_to_palm;
    FrameOffsetMm palm_half;
    std::array<DigitGeometry, 3> digits;
    MilliMeterI32 grip_span;
    constexpr bool operator==(HandGeometry const&) const = default;
};

/// \brief The hand of proportions `p`. Pure, constexpr, integer arithmetic (`/` truncates).
/// \detail With `Lh = forearm_length * 18 / 25`, `a = Lh * 11 / 50`, `b = Lh / 4`, `c = Lh / 12`,
///   `t = Lh / 16`: `palm_half = (a, b, c)`; `wrist_to_palm = b + arm_radius * 9 / 10`; `grip_span
///   = a + t`; thumb: knuckle `(-a, 0, 0)`, lengths `Lh / 4` and `Lh / 5`, half width `t`; index:
///   knuckle `(-(a * 3 / 4), b, 0)`, lengths `Lh * 3 / 10` and `Lh / 5`, half width `a / 4`; mitt:
///   knuckle `(a / 4, b, 0)`, the index's lengths, half width `a * 3 / 4`; every half thickness
///   `t`.
///   Relations that follow: the index and the mitt sit side by side on the palm's front edge
///   within its width; `t < c`; the thumb's knuckle is on the palm's thumb-side edge.
[[nodiscard]] constexpr HandGeometry buildHand(BodyProportions const& p);

// unbound/modelling/suit/suit_geometry.hpp

/// \brief `suitGeometry(t).hand`: `buildHand(body_proportions)` of `t`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted): `palm_half.right >= k_weapon_trigger_half_extents.up` (the
///   palm covers the grip's height); the mitt's `proximal_length >= 2 *
///   k_weapon_trigger_half_extents.right + half_thickness` (the fingers reach around the grip);
///   every length, half width and half thickness is > 0; `wrist_to_palm > palm_half.forward`.
[[nodiscard]] constexpr HandGeometry const& suitHand(suit::SuitType t);
```

```cpp
// src/unbound/animation/human_arm_pose.hpp

/// \brief How a hand is closed: `k_open` flat; `k_relaxed` slightly curled (the ready hand);
///   `k_fist` closed; `k_trigger` closed with the index finger half curled.
enum class HandGrip : std::uint8_t { k_open, k_relaxed, k_fist, k_trigger };

/// \brief One posed human arm in world space: shoulder joint centre, elbow, wrist joint; the
///   hand's axes `hand_forward` (wrist toward knuckles) and `hand_up` (out of the back of the
///   hand), unit and orthogonal; what it holds and how the hand is closed. The palm centre is
///   `wrist + hand_forward * suitHand(suit).wrist_to_palm` (`palmCenter`).
struct HumanArmPose {
    Vec3<Length> shoulder;
    Vec3<Length> elbow;
    Vec3<Length> wrist;
    Vec3<double> hand_forward{};
    Vec3<double> hand_up{};
    HandHold hold = HandHold::k_ready;
    HandGrip grip = HandGrip::k_relaxed;
};

/// \brief `arm.wrist + arm.hand_forward * suitHand(suit).wrist_to_palm`.
/// \pre `suit` valid.
[[nodiscard]] inline Vec3<Length> palmCenter(suit::SuitType suit, HumanArmPose const& arm);

/// \brief Where the palm centre of the hand on `side` sits to grip `type` posed as `box`:
///   `fistGripPoint(box, type, grip_span) + box.right * s * (k_weapon_trigger_half_extents.right
///   + palm_half.up)` with `s = +1` for `k_right`, `-1` for `k_left` and `grip_span`, `palm_half`
///   of `suitHand(suit)`.
/// \pre `weaponTriggerBox(type)` engaged; `box`'s axes unit and orthogonal; `side` is `k_left` or
///   `k_right`; `suit` valid.
/// \detail The palm centre is `grip_span` below the gun's bottom face (the top face of the trigger
///   box) and beside the trigger box on the hand's own side, the palm's inner face on the trigger
///   box's side face. Reads only `box`'s centre and axes; moves with `box` under translation and
///   rotation.
[[nodiscard]] inline Vec3<Length> gripPalmPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                                suit::SuitType suit, BodySide side);
```

`fistGripPoint` keeps its signature and formula; its `\brief` says "the point `hand_radius` below the grip box's bottom face straight under the trigger box's centre" and drops the hand-sphere sentences.

`humanArmPoses` keeps its signature. Its `\detail` is rewritten from the "Hand targets" table and the "Blends" rule above; the statements it must carry, which the tester reads:
- per hold, the palm point, `hand_forward`, `hand_up` and grip of the table, with `wrist == palm point - hand_forward * wrist_to_palm` whenever the wrist target is within reach;
- a `k_ready` arm: shoulder, elbow and wrist exactly the `suitBody` ready pose, `hand_forward = unit(wrist - elbow)`, grip `k_relaxed`;
- every arm: `hand_forward` and `hand_up` unit and orthogonal (1e-9); every non-ready arm outside the reload's elbow-blend windows: `|elbow - shoulder| == upper_arm_length`, `|wrist - elbow| == forearm_length`;
- `k_grip`: no point of the hand (`humanHandPoses`) lies above the gripped box's bottom face plane, and the gripped weapon's trigger box centre lies between the palm's inner face and the distal segment of the mitt;
- `k_steady`: the palm's top face lies in the gripped box's bottom face plane;
- the unchanged schedule text (which hand holds which gun at which switch progress, the reload windows, the melee and laser overrides).

`wristLaserBox` and `wristLaserPoint` keep their signatures:

```cpp
/// \brief The laser box on the back of `state`'s left hand, built into the suit and drawn for
///   every agent.
/// \pre as `humanArmPoses`.
/// \detail With `L = humanArmPoses(state, aim, now).left`, `P = palmCenter(state.suit_type, L)`,
///   `f = L.hand_forward`, `u = L.hand_up`, `(a, b, c) = suitHand(suit).palm_half`, `t` the hand's
///   digit half thickness and `ar` the suit's `arm_radius`: `forward = f`, `up = u`, `right =
///   cross(f, u)`; half extents `(ar * 3/10, ar / 5, ar / 2)` (right, up, forward); centre `P + u
///   * (c + ar / 5) + f * (b + t - ar / 2)`. So its bottom face lies on the palm's top face and
///   its front face centre is `P + u * (c + ar / 5) + f * (b + t)`.
///   Clearance promise: while the left arm is the pointed laser arm (hold `k_laser` at its final
///   target: `slotSwitchProgress(state, now) == 1` and `meleeSwingProgress(state)` not a value
///   `< 1`) and `aim.target` is at least 0.5 m from `eyePoint(state)`, the segment from
///   `wristLaserPoint` to `aim.target` enters no box of the left hand (`humanHandPoses`), for
///   every suit, every carrier and every pitch in [-45, 45] degrees. No promise in the transient
///   states (a switch in progress, a melee swing), for a closer target, or with the laser not
///   shown. Heading covariance and translation as `humanArmPoses`. Pure.
[[nodiscard]] inline WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now);

/// \brief Where the laser beam leaves: the front face centre of `wristLaserBox(state, aim, now)`.
/// \pre as `humanArmPoses`.
[[nodiscard]] inline Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now);
```

```cpp
// src/unbound/animation/hand_pose.hpp

/// \brief The boxes of one hand, in this order.
enum class HandPart : std::uint8_t {
    k_palm,
    k_thumb_proximal,
    k_thumb_distal,
    k_index_proximal,
    k_index_distal,
    k_mitt_proximal,
    k_mitt_distal,
    k_count
};

/// \brief Number of boxes per hand.
inline constexpr std::size_t k_hand_part_count = 7;

/// \brief One posed hand: `parts[p]` for `HandPart p`, world space, in the `WeaponBoxPose`
///   convention (`half_extents` x = right, y = up, z = forward; axes unit, orthogonal, `up ==
///   cross(right, forward)`).
struct HandPose {
    std::array<WeaponBoxPose, k_hand_part_count> parts{};
};

/// \brief Both hands.
struct HumanHandPoses {
    HandPose left;
    HandPose right;
};

/// \brief The curl of `digit`'s two segments in `grip`, in radians, each in [0, pi/2].
/// \detail `k_open`: 0 and 0 for every digit. `k_fist`: pi/2 and pi/2 for every digit.
///   `k_trigger`: pi/2 and pi/2 for the thumb and the mitt; the index less than pi/2 on both
///   segments and more than `k_relaxed`'s. `k_relaxed`: strictly between 0 and pi/2 on both
///   segments of every digit.
/// \pre `digit != Digit::k_count`.
struct DigitCurl {
    double proximal;
    double distal;
};
[[nodiscard]] constexpr DigitCurl digitCurl(HandGrip grip, Digit digit);

/// \brief The seven boxes of the hand on `side` of a `suit`, placed on the hand bone `hand` (its
///   `origin` the wrist joint, its axes the hand's) and closed as `grip`.
/// \pre `suit` valid; `side` is `k_left` or `k_right`; `hand` orthonormal.
/// \detail With `g = suitHand(suit)`, `(a, b, c) = g.palm_half`, `P = hand.origin + hand.forward
///   * g.wrist_to_palm`, `s = +1` right hand, `-1` left hand:
///   - palm: centre `P`, axes `hand`'s, half extents `(a, c, b)` (right, up, forward).
///   - a finger (`k_index`, `k_mitt`) with knuckle `k` (its `right` multiplied by `s`), lengths
///     `l1`, `l2`, half width `w`, half thickness `t` and curl `(x, y) = digitCurl(grip, digit)`:
///     `K = P + hand.right * k.right + hand.forward * k.forward + hand.up * k.up`; `e =
///     hand.forward`, `n = -hand.up`; `d1 = e cos x + n sin x`, `d2 = e cos(x + y) + n sin(x +
///     y)`. Proximal box: centre `K + d1 * l1/2`, `forward = d1`, `right = hand.right`, `up =
///     cross(right, forward)`, half extents `(w, t, l1/2)`. Distal box: centre `K + d1 * l1 + d2
///     * l2/2`, `forward = d2`, same `right`, half extents `(w, t, l2/2)`.
///   - the thumb: the same construction with `e = -hand.right * s` (pointing away from the palm on
///     the thumb side), `n = -hand.up` and `right = hand.forward`.
///   Consequences, for the closed grips `k_fist` and `k_trigger`, in the hand's own coordinates
///   about `P` (`right` multiplied by `s`): no corner of any part is above `up = c`; no corner is
///   beyond `right = -(g.grip_span)` on the thumb side or `right = a` on the other. For `k_fist`
///   also no corner is beyond `forward = b + t`. For `k_open` every digit box has the hand's axes
///   (within 1e-12) and lies within `|up| <= t`.
///   The boxes move rigidly with `hand`. Pure.
[[nodiscard]] inline HandPose handPose(suit::SuitType suit, BodySide side, BoneFrame const& hand,
                                       HandGrip grip);

/// \brief Both hands of `state` for `aim` at `now`: `handPose(state.suit_type, side,
///   posedSkeleton(state, aim, now).bones[that side's hand bone], humanArmPoses(state, aim,
///   now).<side>.grip)`.
/// \pre as `humanArmPoses`.
[[nodiscard]] inline HumanHandPoses humanHandPoses(PlayerState const& state, WeaponAim const& aim,
                                                   TickPoint now);
```

`posedSkeleton` (skeleton_pose.hpp): the sentence "The hand's axes equal its forearm's" becomes "The hand's axes are that arm's `hand_forward`, `hand_up` and `right = cross(hand_forward, hand_up)`"; the upper arm and forearm rules are unchanged.

`pistolMagazinePose` keeps its signature; its `\detail` states: sliding out, travel `D = max(k_pistol_magazine_out_mm, 2 * grip_span - k_weapon_trigger_half_extents.up + e)`; in the left hand, centre `palmCenter(left) + left.hand_forward * (b + t + e)`; promise: while it rides in the left hand no point of the magazine box lies inside a box of the left hand.

`BodyPartKind::k_hand` is renamed `k_wrist_joint` everywhere; `buildBody` documents "wrist joint: sphere at `wrist`, `arm_radius`".

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. `suitHand(t)` exists and its `static_assert`ed relations hold; `unbound/modelling` gains no dependency and no floating point.
2. No occurrence of `k_hand` as a `BodyPartKind`, of `detail::handRadius`, or of "hand sphere" remains under `src/` or `unbound/` (the utility arm's hand sphere in `armPose`'s drawing, `k_arm_hand_radius_scale`, is the one exception and stays until PLAN-robot-grippers).
3. For every hold, `humanArmPoses` returns unit orthogonal hand axes and `palmCenter == wrist + hand_forward * wrist_to_palm`.
4. With a side arm, a small gun and a medium gun drawn and settled, at pitches -45 to +45 in 15-degree steps: no corner of a gripping hand is above the gun's bottom face plane; the steadying palm's top face is in that plane.
5. The laser promise of `wristLaserBox` holds at the same pitches for every carrier class.
6. The switch, catch, release and reload schedules are unchanged: the existing schedule tests pass with only their target expressions updated (wrist target replaced by palm target), no threshold or progress value edited.
7. `HumanArmReachTest.*` pass as relations on the wrist, or fallback 1 was applied and is listed.
8. Both renderers draw 14 hand boxes per body-model suit and no hand ball; the capsule model draws none.
9. Nothing under `src/unbound/physics/` is modified; `replay_test` passes.
10. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; no edge line is added to `scripts/dependency_rules.txt`.
11. Pictures at 1280x720 and 1920x1080: third person side and front with a sidearm, a small gun, a medium gun, the laser on, a melee swing mid-way, a pistol reload at progress 0.5; first person with a small gun and with the laser on. In each: the hand is attached to the forearm's end, fingers are on the grip side, the thumb is on top of a gripped gun, the laser box is on the back of the left hand and the beam does not cross the hand.

## Test contract

Relations only; no hand dimension or curl angle as a literal.

- `buildHand` / `suitHand` (`//unbound/modelling:hand_test`, deps `//unbound/modelling` and `//unbound/common` only): the documented formulas recomputed from each suit's `body_proportions`; the side-by-side relation of index and mitt; `t < c`; the `static_assert`ed relations; constant-expression use.
- `digitCurl`: `k_open` all zero; `k_fist` all pi/2; `k_trigger` thumb and mitt pi/2 and the index strictly between `k_relaxed`'s and pi/2; `k_relaxed` strictly between 0 and pi/2. `Digit::k_count` undefined, not tested.
- `handPose`, per suit, side and grip, on an identity frame and on a rotated and translated frame:
  - the palm as documented; every box orthonormal with `up == cross(right, forward)`;
  - proximal and distal boxes meet at the hinge (the proximal's far end centre is the distal's near end centre);
  - the closed-grip bounds (up, thumb side, far side; `k_fist` forward);
  - `k_open`: digits carry the hand's axes and lie within `|up| <= t`;
  - the left hand is the mirror image of the right on an identity frame;
  - rigid motion: transforming the frame transforms every box alike.
- `palmCenter`, `gripPalmPoint`: the formulas; `gripPalmPoint` moves with the box under translation and rotation; left and right differ by the documented side offset.
- `humanArmPoses`: for each hold class (ready; grip with a side arm; grip plus steady with a small and with a medium gun; laser with every carrier; melee mid-swing; pistol reload and shotgun reload inside `0.2 <= p < 0.8`), on every suit:
  - the table's `hand_forward`, `hand_up`, grip;
  - `wrist == palm point - hand_forward * wrist_to_palm` when within reach;
  - segment lengths;
  - the `k_grip` and `k_steady` plane relations through `humanHandPoses`.
  - Blend points: at switch progress 0 the arm is the ready arm; at 1 the settled hold; at an interior value the palm point lies on the segment between the two palm points and the axes are unit and orthogonal.
  - Boundaries: each schedule threshold already tested (1/12, 1/2, 3/4; reload 0.2, 0.8) on both sides.
  - Precondition violations (non-unit `aim.frame`, slot out of range) are undefined, not tested.
- `wristLaserBox` / `wristLaserPoint`: the placement formula; axes orthonormal; the clearance promise as a segment-against-seven-boxes test over suits, carriers and pitches, target distances 0.5 m and 10 m; heading covariance; translation.
- `posedSkeleton`: the hand bone's axes equal the arm's hand axes; origins unchanged.
- `pistolMagazinePose`: the two placements; the no-overlap promise against the left hand's boxes in the hand phase.
- `humanHandPoses`: equals `handPose` on the skeleton's hand bone with the arm's grip.
- Existing suites the coder rewrites and lists for the tester's audit: `animation/human_arm_pose_test.cc`, `animation/weapon_motion_test.cc`, `animation/reload_motion_test.cc`, `animation/weapon_clearance_test.cc`, `animation/carrier_arm_pose_test.cc`, `animation/carrier_rest_clearance_test.cc`, `animation/skeleton_pose_test.cc`, `render/entity_effects_test.cc`, `render/entity_visual_tuning_test.cc`, `app/preview_overlays_test.cc`, `unbound/modelling/suit/body_test.cc`, `unbound/modelling/suit/suit_geometry_test.cc`. `physics/projectile_test.cc` and `physics/weapon_pose_test.cc` mention a hand in names or comments only and must not need a logic change.
- Smoke scenario: for each suit, a world from `testing/map_fixtures.hpp`, one agent with its default loadout stepped through `stepWorld`: switch to a pair-carried gun, fire, turn the laser on, reload where the gun reloads. At every tick: 14 hand boxes, all orthonormal; after the switch the right hand's boxes are below the gun's bottom face and the trigger box centre is inside the right hand's bounding box; with the laser on and settled the beam segment enters no left-hand box.
- Must not be tested: the hand ratios, the 30 and 45 degree curls, `wrist_to_palm` as a number, the wrist angle, tones and colours, picture content, `detail::` helpers.

## Playtest steps

1. `./play`, first person, each suit with its default loadout. Draw each hand-held gun.
   - Correct: a hand closes around the grip under the gun, thumb on top; the left palm lies flat under the fore-end.
   - Wrong: a hand above or inside the gun; the hand detached from the forearm; fingers on the outside of the grip; the hand flipping over during the draw.
   - Over-corrected: the hands cover more of the view than the old balls did; note the suit and gun.
2. Turn the laser on (V) and sweep up and down: the box sits on the back of the left hand, the beam starts at its front and never crosses the fingers.
3. Third person (Z): watch a small and a medium hand-over in slow motion (numpad minus, time scale): the hand is open or relaxed before the catch and closed on the gun after; no frame shows the wrist bent backward through the forearm.
4. Pistol reload and shotgun reload: the left hand carries the magazine in front of its fist and works the breech.
5. Melee swing: the left fist is on the sword's hilt.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit, except where stated.

1. `hand.hpp`, `SuitGeometry::hand`, `suitHand`, the new `static_assert`s; `:hand_test`.
2. Rename `k_hand` to `k_wrist_joint` with radius `arm_radius`; replace the hand-sphere `static_assert`; update `bodyPartTone` and every user of the kind. `detail::handRadius` stays for this step, reading `arm_radius * 6 / 5` from the proportions.
3. `HandGrip`, the new `HumanArmPose` fields, `palmCenter`, `gripPalmPoint`; `humanArmPoses` on hand targets; `wristLaserBox` on the hand; `posedSkeleton`'s hand axes; `pistolMagazinePose`; delete `detail::handRadius`. These depend on each other and land as one commit with the rewritten suites.
4. `hand_pose.hpp`, target `:hand`, its tests.
5. Renderers draw the hands (3D body, first-person arms, 2D).
6. Fallbacks if needed; gates; pictures.

Between steps 2 and 5 the body shows a small wrist ball and no hand; that is an intermediate state of the branch, never merged.
Not parallel with any plan that edits `human_arm_pose.hpp`, `weapon_motion.hpp`, `body.hpp`, `suit_geometry.hpp` or `render/entity_effects.cpp`.
The art critic judges criterion 11's pictures after the reviewer.

Orchestrator write-back: MAP.md (`modelling`: `hand.hpp`, `suitHand`; `animation`: `:hand`), STATUS.md, PLAYTEST.md (the five steps), ISSUES.md ("Laser-beam-glow leftovers": the D21/D22 promise is replaced; "Weapon-presentation leftovers" (h) "held non-arm weapons float ... with nothing connecting them" is eased).

## Out of scope / follow-ups

- PLAN-robot-grippers, next: the utility arm and the heavy's large arm end in two fingers plus an opposing thumb, two segments each; the small and medium carrier pairs end in a two-jaw clamp (developer, 2026-09-30). It removes `k_arm_hand_radius_scale`.
- Wrist angle limits and a forearm twist bone, if pictures show a broken-looking wrist.
- A real trigger finger position and a grip shape per weapon, with the weapon meshes.
- Hand size follows the forearm length only; a bulk factor for the heavy's gauntlet is a mesh-plan decision.
- `fistGripPoint`'s name still says "fist"; rename with the next touch of the grip code.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`hand_pose.hpp` -> `human_arm_pose.hpp`, `skeleton_pose.hpp`; neither includes it back).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
