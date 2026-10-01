# PLAN-large-weapon-rail: large weapons ride a rail in static claws

Status: ready
High pair: yes (geometry contracts on `weaponPartPoses`, `carrierArmPoses` and `carrierGripperPoses` with reach and clearance promises; art rounds expected)
Backlog source: none. The developer's playtest note from the planning session 2026-10-01 is the draft, quoted: "heavy weapons do not need a grip, they get a flat rail at the bottom, the heavy arm gripper is replaced form them with a visually static set of broader claws around the rail -> the model can then move along this rail."
Concept sources: `csvs/unbound - armors - public summary.csv` row "arm array,in pairs of two, orthogonal to spine. … when active the gun is held such that the human arms can aim it and pull the trigger." The large weapons are the exception the developer now makes; the carrier comment's draft line is "heavy slot assumes a rail attached to the weapons bottom" (`animation/carrier_arm_pose.hpp`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decision (2026-10-01, this session):
- D1 With a large weapon drawn, **both human hands are free**. The left arm points the laser when `laserShown` (as today), and otherwise both arms are in the ready pose. This is already what `humanArmPoses` does for `k_large` ("both `k_ready`" + left `k_laser`). The plan keeps it and only removes the grip the hands never used.

Planner decisions (from the note, stated so the coder does not choose):
- "Heavy weapons" means weapons of **category `k_large`** (`weapon::describe(t).category`). A smaller gun that `carrierClass` puts on the large carrier keeps its trigger box and the large arm's hand gripper as today.
- The claws are the large arm's effector **whenever its slot holds a `k_large` weapon**: at rest, during the draw and drawn. They never curl or open ("visually static"). They are posed in the weapon's own axes and slide along the rail with the existing draw slide.
- The rail is a flat box under the gun along its whole grip length. It replaces the trigger box, and it is a drawn weapon part (both backends draw it like the trigger box).

## Goal

Large weapons stop pretending to have a pistol grip nobody holds. They carry a flat rail underneath, and the heavy's large arm holds them with a broad, fixed claw set clamped around that rail. The gun visibly slides through the claws as it is drawn. This is the mechanical read the Deep heavy's design is heading for, and it frees the gun to move along the rail later.

## Scope

- In:
  1. `k_large` weapons have no trigger box and have a rail part.
  2. A rail-claw geometry (modelling, suit side) and its pose.
  3. The large arm's effector targets the rail through the claws (rest: front of the rail; drawn: the rail's rear third, where the trigger was).
  4. `carrierGripperPoses` returns the claw set for the large arm holding a `k_large` weapon.
  5. Reach promise re-measured and re-documented.
  6. Clearance tests kept green with the rail.
  7. Scene-viewer pictures for the art critic.
- Out:
  - Any change for side-arm, small and medium weapons, the railgun, or smaller guns on the large carrier.
  - Human hands on large weapons (D1).
  - Moving the gun along the rail while drawn (aim, recoil, reload). The note's "can then move along this rail" is enabled, not used, beyond the existing draw slide.
  - New rail or claw colours (they take the weapon's and the arm's existing tones).
  - The Deep heavy shell (PLAN-deep-heavy-shell).
  - 2D-specific drawing (2D draws weapon parts as it does today; see PLAN-2d-capsule-world).

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp`:
  - `weaponTriggerBox(type)` (~720-755): engaged for side arm, small, medium, large and the railgun, at offset `(0, -g.forward*2/3, -(g.up + k_weapon_trigger_half_extents.up))`, where `g = weaponGripHalfExtents(type)` (the envelope, or the spine for impalers, or the cone rear for the ball launcher). `k_weapon_trigger_half_extents = (15, 25, 40)`.
  - Envelope class targets: large `(130, 300, 120)` (right, forward, up), `weaponBoxHalfExtents`.
- `src/unbound/animation/weapon_motion.hpp`: `weaponPartPoses(envelope, type, spin, fold, break)` (~95-160) appends the trigger box as the last part.
- `src/unbound/animation/human_arm_pose.hpp`:
  - `triggerGripPoint`, `fistGripPoint` and `gripPalmPoint` (~335-380), with precondition "`weaponTriggerBox(type)` engaged"
  - `humanArmPoses`: `k_large` → both `k_ready`, left `k_laser` when `laserShown`
  - `leftSteadyPoint`/`k_steady` read `weaponTriggerBox(weapon)->offset` (small/medium only)
- `src/unbound/animation/carrier_arm_pose.hpp:148-160`, large arm. `G = A + (J - A)·τ` with:
  - `A = armGripPoint(B, +z)` (front of the bottom face)
  - `J = triggerGripPoint(B, weapon)`
  - `τ` the draw progress

  The reach is measured and documented there (all L weapons at level aim; impalers, disc and shuriken L at ≥ 0°; grenade launcher L and chaingun L at ≥ −15°; mortar at ≥ −30°).
- `src/unbound/animation/arm_rig.hpp:290-300`: `armGripPoint(box, g)` (bottom-face centre line) and `nearestGripParameter`.
- `src/unbound/animation/gripper_pose.hpp`: `GripperPose{hub_center, hub_radius, parts[6], count, grip}` and `carrierGripperPoses` (~250-305). The large arm `holding` → `k_closed` hand with axis `B.forward`, not holding → `k_cradle`. Geometry `carrierGripper(suit, k_large)` = `handGripper(k_utility_arm_segment_radius)` (35 mm).
- `unbound/modelling/suit/gripper.hpp`: `GripperGeometry`, `handGripper`, `clampGripper`. `unbound/modelling/suit/suit_geometry.hpp`: `k_utility_arm_segment_radius = 35 mm`, `derivedCarrierArms` (large arm radius = that).
- Drawing:
  - weapon parts: `render/entity_effects.cpp` (`addWeaponBoxes`, ~470) and `render/renderer.cpp` (2D `drawWeaponBoxes`)
  - grippers: `render/entity_effects.cpp:676` (`carrierGripperPoses`); 2D draws no carrier arms
- `physics/weapon_pose.hpp:449-462`: the clearance contract excludes "its trigger box (the last part when `weaponTriggerBox(w)` is engaged; it sits in the fist)". `k_large` is checked at pitches [0, +45].
- Tests: `animation/carrier_arm_pose_test.cc`, `carrier_rest_clearance_test.cc`, `weapon_clearance_test.cc`, `gripper_pose_test.cc`, `weapon_parts_test.cc`, `human_arm_pose_test.cc`, `physics/weapon_pose_test.cc`, `modelling/weapon/weapon_geometry_test.cc`.
- ISSUES: "Weapon-carrier-arms leftovers", "Held-weapon audit", "Utility-arm-rig leftovers", "Robot-grippers" entries. STATUS "Weapon-models", "Weapon-stow-and-equip".

## Design

### Numbers (all engineering choices, integer mm; `r = k_utility_arm_segment_radius` = 35 mm, the large arm's radius)

| Name | Value | Rule |
|---|---|---|
| `k_weapon_rail_half_section` | right 40, up 10 (forward unused, 0) | a flat rail: about 60 % of the large envelope's 130 mm half width; thin |
| rail part | half `(40, g.forward, 10)`, offset `(0, 0, -(g.up + 10))` | full grip length; top face on the grip box's bottom face |
| claw saddle (hub plate under the rail) | half `(rail.right + 2·jaw.right, 2r, r·2/5)` = `(50, 70, 14)` | wider than the rail ("broader claws") |
| claw jaw (4: two per side, front and rear) | half `(r/6, r·2/5, rail.up + r·2/5)` = `(5, 14, 24)` | from the saddle's bottom to the rail's top face |
| jaw centres | `(±(rail.right + jaw.right), ±(saddle.forward − jaw.forward), rail.up − saddle.up)` = `(±45, ±56, −4)` | jaws touch the rail's side faces |
| claw hub sphere | radius `2·saddle.up` = 28, centred `2·saddle.up` below the rail's bottom face | the arm's end; its top touches the rail |
| draw slide, rest end | grip parameter `g.forward − saddle.forward` | the whole saddle on the rail's front end |
| draw slide, drawn end | grip parameter `−(g.forward·2/3)` | where the trigger box was (rear third) |

Claw frame: origin on the rail's bottom face centre line at the grip parameter; axes the weapon box's (`right`, `up`, `forward`); "up" positive toward the gun. All offsets above are in that frame.

### Modules and files

- `unbound/modelling/weapon/weapon_geometry.hpp`:
  - `weaponTriggerBox(type)` returns `nullopt` for category `k_large`.
  - **New** `k_weapon_rail_half_section` and `weaponRail(type)`: engaged exactly for category `k_large`.

  For every gun type exactly one of the two is engaged (side arm, small, medium and the railgun: trigger; large: rail), and neither for every other type.
- `src/unbound/animation/weapon_motion.hpp`, `weaponPartPoses`: appends the engaged one of trigger box or rail as the last part, posed the same way (non-spinning, non-folding, roll 0, unaffected by `break_rad`). `count` stays `max(1, parts) + 1` for every gun. Callers need no change; both backends draw the rail as they drew the trigger box.
- **New** `unbound/modelling/suit/rail_claw.hpp` in the `//unbound/modelling:suit` target: `RailClawGeometry` and `railClaw(segment_radius, rail_half_section)`, integer data in the claw frame.
- `src/unbound/animation/gripper_pose.hpp`:
  - **new** `railClawPose(geometry, anchor, box)`, which fills a `GripperPose` (hub sphere + 5 boxes, `grip = k_closed`)
  - **new** `railClawAnchor(box, type, g)`, the hub centre on a posed gun
  - `carrierGripperPoses`: the large arm whose carrier slot holds a `k_large` weapon gets `railClawPose(railClaw(r, k_weapon_rail_half_section), joint[n], B)`; every other case unchanged.

  A pose header in `animation` reading modelling data, as `gripper_pose.hpp` already does; no new edge.
- `src/unbound/animation/carrier_arm_pose.hpp/.cpp`, large arm: for a `k_large` weapon, `A = railClawAnchor(B, weapon, g.forward − saddle.forward)` and `J = railClawAnchor(B, weapon, −(g.forward·2/3))`. A smaller gun on the large carrier keeps `armGripPoint`/`triggerGripPoint`. `G = A + (J − A)·τ` is unchanged. So at rest the claws sit at the rail's front, and while drawn the gun slides back through them until they sit at the rear third. Re-measure the reach (throwaway probe, every `k_large` weapon, yaw 0, pitches −45..+45 in 15° steps) and replace the documented ranges with the new ones. The **promise** stays: every `k_large` weapon's drawn anchor is reached (effector within 1e-6 mm) at level aim.
- `human_arm_pose.hpp`: `triggerGripPoint`/`fistGripPoint`/`gripPalmPoint` keep their precondition. Confirm no path calls them for a `k_large` weapon (`k_large` → `k_ready`); a `k_large` weapon on a non-large carrier cannot occur for an admitted loadout. If the coder finds a reachable call, they guard it and report it in the handover.
- `physics/weapon_pose.hpp` clearance contract wording: "except its trigger box (…)" becomes "except its trigger box when engaged". The rail is **not** excepted, so for `c = k_large` at [0, +45] it must clear the body like every other part. If the existing clearance test fails because of the rail, that is the stop condition below. The sim does not use parts; muzzles and rounds are unchanged (kernel hash unchanged).
- No wire, sim, config or key change.

Stop condition: if the rail or the claws make a clearance test fail (rest, hanging, drawn, any suit with a large carrier) or the level-aim reach promise fails for any `k_large` weapon, stop and report the failing weapon, pitch and overlap depth. Do not shrink the numbers, move mounts or loosen a test without a developer decision.

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief The large weapons' rail cross-section: half width `right` 40 mm and half thickness `up`
///   10 mm (`forward` unused, 0). Engineering (developer 2026-10-01: "heavy weapons ... get a flat
///   rail at the bottom").
inline constexpr FrameOffsetMm k_weapon_rail_half_section{.right = 40 * mm, .forward = 0 * mm,
                                                          .up = 10 * mm};

/// \brief (changed) The trigger box ... Engaged for every weapon of category side arm, small and
///   medium and for `k_railgun`; `nullopt` for category `k_large` (large weapons ride a rail,
///   `weaponRail`) and every other type.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponTriggerBox(weapon::WeaponType type);

/// \brief The rail under a large weapon as a `k_box` part in the weapon frame: engaged exactly
///   for category `k_large`, `nullopt` otherwise. With `g = weaponGripHalfExtents(type)` and
///   `q = k_weapon_rail_half_section`: `half_extents = (q.right, g.forward, q.up)`, `offset = (0,
///   0, -(g.up + q.up))`, so its top face lies on the grip box's bottom face and it runs the grip
///   box's whole length. `spins`, `folds`, `breaks` false, `roll` 0. Not part of `weaponParts`.
///   For every type at most one of `weaponTriggerBox` and `weaponRail` is engaged, and one is for
///   every weapon of category side arm, small, medium, large and the railgun. Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponRail(weapon::WeaponType type);

// src/unbound/animation/weapon_motion.hpp
/// \brief (changed wording) ... Then, when `weaponTriggerBox(type)` or `weaponRail(type)` is
///   engaged (never both), one more `k_box` part, the last: that part posed like a non-spinning,
///   non-folding part with roll 0 whatever `spin_rad`, `fold` and `break_rad` (centre
///   `envelope.center + right*o.x + up*o.y + forward*o.z` with `o = weaponFrameVec(part.offset)`,
///   the envelope's own axes, `half_extents = weaponFrameVec(part.half_extents)`). `count` is
///   `max(1, weaponParts(type).size()) + (either engaged ? 1 : 0)`.
[[nodiscard]] WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope,
                                              weapon::WeaponType type, double spin_rad,
                                              double fold, double break_rad);

// unbound/modelling/suit/rail_claw.hpp  (new; //unbound/modelling:suit)
/// \brief The static claw set the heavy's large arm ends in while it carries a large weapon,
///   in the claw frame: origin on the rail's bottom-face centre line, the weapon's right/up/
///   forward axes, `up` toward the gun. `saddle_half`/`saddle_offset`: the plate under the rail;
///   `jaw_half` and the four `jaw_offset`s (right-front, right-rear, left-front, left-rear): the
///   jaws along the rail's side faces; `hub_radius`/`hub_offset`: the sphere the arm's last
///   segment ends in.
struct RailClawGeometry {
    FrameOffsetMm saddle_half;
    FrameOffsetMm saddle_offset;
    FrameOffsetMm jaw_half;
    std::array<FrameOffsetMm, 4> jaw_offset;
    MilliMeterI32 hub_radius;
    FrameOffsetMm hub_offset;
    constexpr bool operator==(RailClawGeometry const&) const = default;
};

/// \brief The claw set for an arm of `segment_radius` (`r`) on a rail of half section `q`:
///   `jaw_half = (r/6, r*2/5, q.up + r*2/5)`; `saddle_half = (q.right + 2*jaw_half.right, 2*r,
///   r*2/5)`; `saddle_offset = (0, 0, -saddle_half.up)`; `jaw_offset = (±(q.right +
///   jaw_half.right), ±(saddle_half.forward - jaw_half.forward), q.up - saddle_half.up)` in the
///   order right-front, right-rear, left-front, left-rear; `hub_radius = 2*saddle_half.up`;
///   `hub_offset = (0, 0, -2*saddle_half.up)`. Integer arithmetic, quotients truncated in the order
///   written.
/// \detail Consequences (static_asserted for r = 35, q = k_weapon_rail_half_section): every jaw's
///   inner face lies on a rail side face (`|jaw_offset.right| - jaw_half.right == q.right`); the
///   jaws span from the saddle's bottom face to the rail's top face (`jaw_offset.up ± jaw_half.up
///   == {-2*saddle_half.up, 2*q.up}`); the saddle's top face is the rail's bottom face; the
///   hub sphere's top touches the rail's bottom face; the saddle is wider than the rail
///   (`saddle_half.right > q.right`) and wider than `handGripper(r)`'s hub (`saddle_half.right >
///   handGripper(r).hub_radius`). Pure, constexpr.
/// \pre `segment_radius > 0`; `q.right > 0`, `q.up > 0`.
[[nodiscard]] constexpr RailClawGeometry railClaw(MilliMeterI32 segment_radius,
                                                  FrameOffsetMm const& q);

// src/unbound/animation/gripper_pose.hpp
/// \brief The claw hub centre on a `k_large` weapon of `type` posed as `box`, at grip parameter
///   `g` along the rail: `box.center + box.forward * clamp(g, -g_max, g_max) + box.up *
///   (-(G.up + 2 * q.up) + c.hub_offset.up)` with `G = weaponGripHalfExtents(type)`, `q =
///   k_weapon_rail_half_section` (so `-(G.up + 2 q.up)` is the rail's bottom face), `c =
///   railClaw(k_utility_arm_segment_radius, q)` and `g_max = G.forward - c.saddle_half.forward`
///   (the saddle never leaves the rail); mm converted with `weaponFrameVec`'s convention. Reads
///   only `box`'s centre and axes. Pure.
/// \pre `weaponRail(type)` engaged; `box`'s axes unit and orthogonal.
[[nodiscard]] Vec3<Length> railClawAnchor(WeaponBoxPose const& box, weapon::WeaponType type,
                                          Length g);

/// \brief `geometry` posed with its hub centre on `anchor`, in `box`'s axes: `hub_center =
///   anchor`, `hub_radius = geometry.hub_radius`; `parts[0]` the saddle, `parts[1..4]` the jaws
///   in `jaw_offset` order, each a box with `box`'s forward/right/up and centre `anchor +
///   frame(offset - hub_offset)` (frame: right/up/forward of `box`); `count = 5`; `grip =
///   k_closed`. Independent of time and of the arm's segment directions: the claws are rigid in
///   the weapon's frame. Pure.
/// \pre `box`'s axes unit and orthogonal.
[[nodiscard]] GripperPose railClawPose(RailClawGeometry const& geometry,
                                       Vec3<Length> const& anchor, WeaponBoxPose const& box);

/// \brief (changed) ... the large arm: when the large carrier's slot holds a weapon of category
///   `k_large` (with a box `B` in `weaponBoxPoses`), `railClawPose(railClaw(
///   k_utility_arm_segment_radius, k_weapon_rail_half_section), joint[n], B)` whether or not
///   `holding` -- the claws never change shape; otherwise as before (hand, `k_closed` along
///   `B.forward` holding, `k_cradle` not holding).
[[nodiscard]] CarrierGripperPoses carrierGripperPoses(PlayerState const& state,
                                                      WeaponAim const& aim, TickPoint now,
                                                      BodyMotion const& motion = {});

// src/unbound/animation/carrier_arm_pose.hpp -- large-arm paragraph (changed):
///   ... with `G = A + (J - A) * τ`: for a weapon of category `k_large`, `A = railClawAnchor(B,
///   weapon, g - s)` (the rail's front end, `g = weaponGripHalfExtents(weapon).forward`, `s` the
///   claw saddle's half length) and `J = railClawAnchor(B, weapon, -(g * 2 / 3))` (the rail's
///   rear third); for any other weapon on the large carrier `A = armGripPoint(B, +z)`, `J =
///   triggerGripPoint(B, weapon)` as before. Reach (promise): for every weapon of category
///   `k_large` the drawn anchor `J` is reached (effector within 1e-6 mm) at yaw 0, pitch 0, on
///   every suit with a large carrier. Measured ranges at other pitches: <re-measured list>.
```

## Acceptance criteria

1. Every `k_large` weapon has a rail part and no trigger box. Every side-arm, small and medium weapon and the railgun has its trigger box and no rail (iterate the catalogue).
2. In 3D third person, every `k_large` weapon shows a flat rail along its underside, full grip length, at rest (hanging), mid-draw and drawn. 2D draws it as a weapon part too.
3. The heavy's large arm ends in the static claw set, never the three-digit hand, whenever it carries a `k_large` weapon. The claws keep one shape at rest, mid-draw and drawn, and stay aligned with the rail.
4. During the draw the gun slides back through the claws: at rest the saddle sits at the rail's front end, drawn at its rear third. The saddle never leaves the rail.
5. A smaller gun on the large carrier and an empty large carrier look exactly as before (hand gripper, trigger box).
6. Both human hands do not touch a drawn `k_large` weapon. The left points the laser when it is shown, and both rest in the ready pose with the laser off (dumb fire).
7. Reach: at level aim the large arm's effector is on the drawn anchor for every `k_large` weapon on every suit with a large carrier. The other-pitch ranges are re-measured and written into the Doxygen.
8. All existing clearance tests pass unchanged with the rail included: rest, hanging, `k_large` at [0, +45], and other stows not entered.
9. No sim, wire or kernel hash change. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` pass.
10. The art critic's pictures (below) show rail and claws reading as one clamp mechanism on every `k_large` weapon.

## Test contract

- `weaponTriggerBox` / `weaponRail` (modelling): for every `WeaponType` in the catalogue, exactly one is engaged iff the type is side arm, small, medium, large or the railgun, and the rail iff `k_large`.
  - Rail: top face at the grip box's bottom face (`offset.up + half.up == -g.up`), length equals the grip length, half section equals `k_weapon_rail_half_section`.
  - Do not pin mm literals beyond the named constant.
- `railClaw` (modelling): the consequences in its `\detail` as relations, for r = 35 and the rail constant, plus one other radius (e.g. 50) to show they are not tuned to 35. `segment_radius ≤ 0` is a precondition violation, not tested.
- `weaponPartPoses`: for a `k_large` weapon the last part is the rail box with the envelope's axes, the centre per the formula, unaffected by spin, fold and break. `count` relation per type class. The existing trigger-box classes are unchanged.
- `railClawAnchor`:
  - moves rigidly with `box` (translate and rotate the box, the anchor follows)
  - `g` beyond `±g_max` clamps
  - the anchor lies `hub_offset.up` below the rail's bottom face on the centre line
  - precondition: `weaponRail` engaged (a non-large type is a violation, untested)
- `railClawPose`:
  - `count == 5`, `grip == k_closed`, `hub_center == anchor`
  - every part has `box`'s axes
  - the jaws' inner faces lie on the rail side planes of the rail posed by `weaponPartPoses` on the same `box` (within 1e-6 mm)
  - the saddle's top face lies on the rail's bottom face
  - rigid under box motion
- `carrierGripperPoses`: heavy with a `k_large` weapon in its large slot. The large-arm entry is a claw pose (count 5) at rest, at switch progress ¼, ½, ¾ and settled, and its hub equals the arm's last joint. Heavy with a medium weapon on the large carrier → hand gripper as before. Pair grippers unchanged.
- `carrierArmPoses`:
  - the large arm's effector at rest equals `railClawAnchor(B, w, g − s)` and when settled-drawn `railClawAnchor(B, w, −2g/3)`, for every `k_large` weapon at level aim (within 1e-6 mm), heavy suit
  - mid-draw the effector lies on the segment between them
  - existing relations for non-large guns unchanged
- Clearance and reach tests: the existing suites, unchanged in their assertions, now see the rail through `weaponPartPoses`.
- Smoke: the scene-viewer scenes below render without error (`tools/scene_viewer`), which exercises the 3D draw path end to end.
- Do not test: colours, the 35 mm radius literal, the re-measured pitch ranges (they are documentation), pixels.

## Art critic

Scene viewer, heavy suit, `suit_model = mesh`, each `k_large` weapon of the catalogue in turn (today: chaingun L, disc launcher L, shuriken launcher L, impaler L, ex-tip impaler L, grenade launcher L, mortar):

- at rest (hanging), three-quarter rear view
- mid-draw (switch progress ½), side view
- drawn, side view and from below-front
- a close orbit of the claws at 0.6 m

Also the heavy with chaingun M on its large carrier (must look as before) and the empty large carrier. Question for the critic: do rail and claws read as one clamp, broad and fixed, with the gun visibly able to slide? Pictures under `/tmp/unbound_sv/large-weapon-rail/`.

## Playtest steps

Settings: 3D, third person, `suit_model = mesh`, heavy.

1. **Rail and claws.** With each large weapon, orbit (F5 fly) the suit at rest and drawn.
   - Correct: a flat rail under the gun; the arm ends in a broad fixed clamp around it.
   - Wrong: a pistol grip under a large weapon; the hand gripper on a large weapon; claws floating off the rail.
2. **Draw.** Switch to and from the large weapon slowly (`time_scale` 25 %).
   - Correct: the gun slides back through the clamp as it comes forward; the clamp does not open or curl.
   - Over-corrected: the clamp jitters or turns against the gun.
3. **Hands.** Drawn large weapon with the laser on: the left arm points, the right rests. V (dumb fire): both rest. Neither hand reaches for the gun.
4. **Medium on the large carrier.** Heavy with chaingun M in the large slot: the hand gripper and the trigger box as before.

## Sequencing

Each step builds and passes the tests on its own.

1. Modelling: `k_weapon_rail_half_section`, `weaponRail`, `weaponTriggerBox` returning `nullopt` for `k_large`, `rail_claw.hpp` (+ BUILD hdrs), tests. Then `weaponPartPoses` appending the rail, and `weapon_parts_test`. The clearance suites run here; if one fails, apply the stop condition.
2. Animation: `railClawAnchor`, `railClawPose`, `carrierGripperPoses` (claws for `k_large`), `carrierArmPoses` (A and J from the rail), tests. Throwaway reach probe (not committed); update the Doxygen ranges.
3. Wording: `physics/weapon_pose.hpp` clearance contract ("trigger box when engaged"); human-arm check (no `k_large` trigger calls). Scene-viewer pictures for the art critic.

Parallelism: shares `animation/weapon_motion.hpp` with PLAN-weapon-warmup (`chaingunSpinAngle` there, `weaponPartPoses` here); run after it or expect a trivial merge. Disjoint from PLAN-respawn-flow and PLAN-2d-capsule-world (the 2D backend draws weapon parts through `weaponPartPoses` and needs no change).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering choices stated, derived from the arm radius and the rail section).
- [x] No new dependency edge violates MAP.md (modelling ← animation already exists); no include cycle.
- [x] Simulation invariants hold (presentation only; muzzles and the sim untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
